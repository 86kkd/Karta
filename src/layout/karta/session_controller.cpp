#include "layout/karta/session_controller.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/desktop/state/GlobalWindowController.hpp>
#include <hyprland/src/desktop/view/window/WindowBackend.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/layout/LayoutManager.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/state/WorkspacePlacementController.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>
#include <spdlog/spdlog.h>

#include "core/core.h"
#include "core/hyprland_runtime.h"
#include "core/window_key.h"
#include "layout/karta/internal.h"
#include "layout/karta/karta_workspace_repository.h"
#include "layout/karta/layout.h"
#include "layout/karta/layout_repository.h"
#include "layout/karta/workspace_controller.h"

namespace KartaLayoutState {
namespace {

bool write_file_atomic(const std::string& path, const std::string& content) {
    namespace fs = std::filesystem;
    if (path.empty())
        return false;

    const fs::path filePath(path);
    const auto parent = filePath.parent_path();
    if (!parent.empty()) {
        std::error_code ec;
        fs::create_directories(parent, ec);
        if (ec) {
            spdlog::warn("session_controller: failed to create dir path={} error={}", parent.string(), ec.message());
            return false;
        }
    }

    const std::string tempPath = path + ".tmp";
    std::ofstream output(tempPath, std::ios::trunc);
    if (!output.is_open()) {
        spdlog::warn("session_controller: failed to open temp file path={} errno={}", tempPath, errno);
        return false;
    }
    output << content;
    output.close();
    if (!output) {
        std::error_code ec;
        fs::remove(tempPath, ec);
        return false;
    }

    std::error_code ec;
    fs::rename(tempPath, path, ec);
    if (ec) {
        spdlog::warn("session_controller: failed to rename path={} error={}", path, ec.message());
        fs::remove(tempPath, ec);
        return false;
    }
    return true;
}

std::vector<KartaSession::MonitorInfo> capture_live_monitors() {
    std::vector<KartaSession::MonitorInfo> monitors;
    if (!g_pCompositor)
        return monitors;

    for (const auto& mon : KartaCore::HyprlandRuntime::monitors()) {
        if (!mon)
            continue;
        monitors.push_back({
            .monitorId = static_cast<int>(mon->m_id),
            .name = mon->m_name,
            .description = mon->m_description,
            .x = static_cast<int>(std::lround(mon->m_position.x)),
            .y = static_cast<int>(std::lround(mon->m_position.y)),
            .w = static_cast<int>(std::lround(mon->m_size.x)),
            .h = static_cast<int>(std::lround(mon->m_size.y)),
            .scale = mon->m_scale,
        });
    }
    std::sort(monitors.begin(), monitors.end(), [](const auto& a, const auto& b) {
        return a.monitorId < b.monitorId;
    });
    return monitors;
}

std::string restore_token_from_window(PHLWINDOW window) {
    if (!window)
        return {};
    try {
        const auto env = window->getEnv();
        if (const auto it = env.find("KARTA_RESTORE_TOKEN"); it != env.end())
            return it->second;
    } catch (...) {
        // Best-effort: process may have exited or denied /proc/<pid>/environ read.
    }
    return {};
}

bool is_transient_or_modal_dialog(const PHLWINDOW& window) {
    if (!window)
        return false;
    const auto traits = window->backend().traits();
    return traits.modal || traits.transient || window->backend().parent() != nullptr;
}

PHLWORKSPACE find_special_workspace(const std::string& specialName) {
    for (const auto& wsRef : KartaCore::HyprlandRuntime::workspaces()) {
        const auto ws = wsRef.lock();
        if (!ws || !KartaCore::HyprlandRuntime::isSpecialWorkspace(ws))
            continue;
        if (ws->addressableName() == specialName || ws->displayName() == specialName)
            return ws;
    }
    return nullptr;
}

} // namespace

KartaCore::ServiceSlot<SessionController>& sessionControllerSlot() {
    static KartaCore::ServiceSlot<SessionController> slot;
    return slot;
}

SessionController& sessionController() {
    return sessionControllerSlot().get();
}

bool SessionController::exportSession(const std::string& outputPath) {
    if (!g_pCompositor || outputPath.empty())
        return false;

    auto& kartaRepo = kartaRepository();
    kartaRepo.initialize();
    (void)kartaRepo.ensureCurrentVisibleKarta();

    KartaSession::SessionDocument doc;
    doc.version = KartaSession::kFormatVersion;
    doc.activeKartaId = kartaRepo.activeKartaId();
    doc.monitors = capture_live_monitors();

    std::unordered_map<int, std::string> monitorNameById;
    for (const auto& mon : doc.monitors)
        monitorNameById[mon.monitorId] = mon.name;

    if (const auto focusedMonitor = KartaCore::HyprlandRuntime::monitorForKeyboardAction()) {
        doc.focusedMonitorName = focusedMonitor->m_name;
        doc.focusedWorkspaceId = static_cast<int>(KartaCore::HyprlandRuntime::activeWorkspaceId(focusedMonitor));
    }

    for (const auto& karta : kartaRepo.kartas()) {
        // Skip inactive empty temporary kartas; keep active or populated ones.
        if (karta.ephemeral && karta.kartaId != doc.activeKartaId && kartaRepo.kartas().size() > 1)
            continue;
        KartaSession::KartaEntry entry;
        entry.kartaId = karta.kartaId;
        entry.tileX = karta.tileX;
        entry.tileY = karta.tileY;
        entry.ephemeral = karta.ephemeral;
        for (const auto& member : karta.members) {
            if (member.special)
                continue;
            const auto nameIt = monitorNameById.find(member.monitorId);
            entry.members.push_back({
                .monitorId = member.monitorId,
                .monitorName = nameIt != monitorNameById.end() ? nameIt->second : std::string{},
                .workspaceId = static_cast<int>(member.workspaceId),
                .special = false,
            });
        }
        doc.kartas.push_back(std::move(entry));
    }

    std::unordered_map<uintptr_t, std::vector<std::string>> marksByKey;
    for (const auto& [markName, key] : KartaCore::marksRegistry().snapshot())
        marksByKey[key].push_back(markName);

    std::unordered_map<uintptr_t, PHLWINDOW> liveByKey;
    for (const auto& window : KartaCore::HyprlandRuntime::windows()) {
        if (!window || !window->mapped() || window->isHidden())
            continue;
        liveByKey.emplace(KartaCore::window_key(window), window);
    }

    // Collect every workspace with a live KartaLayout snapshot in deterministic order.
    std::vector<int> workspaceIds;
    std::unordered_set<int> seenWs;
    for (const auto& wsRef : KartaCore::HyprlandRuntime::workspaces()) {
        const auto ws = wsRef.lock();
        if (!ws || KartaCore::HyprlandRuntime::isSpecialWorkspace(ws))
            continue;
        const int wsId = static_cast<int>(KartaCore::HyprlandRuntime::workspaceId(ws));
        if (wsId > 0 && seenWs.insert(wsId).second)
            workspaceIds.push_back(wsId);
    }
    std::sort(workspaceIds.begin(), workspaceIds.end());

    size_t tiledCounter = 0;
    std::unordered_set<uintptr_t> exportedTiledKeys;

    for (const int wsId : workspaceIds) {
        auto* layout = KartaLayoutInternal::get_karta_for_workspace(wsId);
        if (!layout)
            continue;
        layout->persistCurrentSnapshot();
        const auto snap = layout->captureCurrentSnapshot();
        if (!snap || snap->lanes.empty())
            continue;

        KartaSession::WorkspaceLayoutPlan wsPlan;
        wsPlan.workspaceId = wsId;
        wsPlan.activeLaneIndex = snap->activeLaneIndex;

        for (const auto& laneSnap : snap->lanes) {
            KartaSession::LaneSlot laneSlot;
            laneSlot.mode = laneSnap.mode;
            laneSlot.ephemeral = laneSnap.ephemeral;
            laneSlot.activeStackIndex = laneSnap.activeStackIndex;

            for (const auto& stackSnap : laneSnap.stacks) {
                KartaSession::StackSlot stackSlot;
                stackSlot.width = stackSnap.width;
                stackSlot.fullscreened = stackSnap.fullscreened;
                stackSlot.maximized = false;
                stackSlot.geom = stackSnap.geom;
                stackSlot.memGeom = stackSnap.memGeom;

                size_t activeIdx = 0;
                bool foundActive = false;
                for (const auto& winSnap : stackSnap.windows) {
                    const auto liveIt = liveByKey.find(winSnap.key);
                    if (liveIt == liveByKey.end())
                        continue;
                    const auto& win = liveIt->second;
                    if (is_transient_or_modal_dialog(win))
                        continue;

                    KartaSession::WindowSlot wSlot;
                    wSlot.slotId = "t" + std::to_string(tiledCounter++);
                    wSlot.stableKey = winSnap.key;
                    wSlot.pid = static_cast<int64_t>(win->backend().pid());
                    wSlot.appId = win->metadata().appID();
                    wSlot.initialAppId = win->metadata().initialAppID();
                    wSlot.title = win->metadata().title();
                    wSlot.initialTitle = win->metadata().initialTitle();
                    wSlot.heightMode = 3;
                    wSlot.geomY = winSnap.geomY;
                    wSlot.geomH = winSnap.geomH;
                    wSlot.memY = winSnap.memY;
                    wSlot.memH = winSnap.memH;
                    if (const auto mIt = marksByKey.find(winSnap.key); mIt != marksByKey.end())
                        wSlot.marks = mIt->second;

                    if (winSnap.key == stackSnap.activeWindowKey) {
                        activeIdx = stackSlot.windows.size();
                        foundActive = true;
                    }
                    exportedTiledKeys.insert(winSnap.key);
                    stackSlot.windows.push_back(std::move(wSlot));
                }

                if (stackSlot.windows.empty())
                    continue;
                stackSlot.activeWindowIndex = foundActive ? activeIdx : 0;
                laneSlot.stacks.push_back(std::move(stackSlot));
            }

            if (!laneSlot.stacks.empty())
                wsPlan.lanes.push_back(std::move(laneSlot));
        }

        if (!wsPlan.lanes.empty())
            doc.workspaces.push_back(std::move(wsPlan));
    }

    // Export floating windows and special-workspace windows so nothing is lost.
    size_t floatCounter = 0;
    for (const auto& window : KartaCore::HyprlandRuntime::windows()) {
        if (!window || !window->mapped() || window->isHidden())
            continue;
        const uintptr_t key = KartaCore::window_key(window);
        if (exportedTiledKeys.contains(key))
            continue;

        const auto ws = window->m_workspace;
        const bool isSpecial = KartaCore::HyprlandRuntime::isSpecialWorkspace(ws);
        if (!window->isFloating() && !isSpecial)
            continue;
        if (is_transient_or_modal_dialog(window))
            continue;

        const auto pos = KartaCore::HyprlandRuntime::windowPosition(window);
        const auto sz = KartaCore::HyprlandRuntime::windowSize(window);

        KartaSession::FloatingWindowSlot fSlot;
        fSlot.slotId = "f" + std::to_string(floatCounter++);
        fSlot.stableKey = key;
        fSlot.pid = static_cast<int64_t>(window->backend().pid());
        fSlot.workspaceId = static_cast<int>(KartaCore::HyprlandRuntime::windowWorkspaceId(window));
        fSlot.special = isSpecial;
        fSlot.specialName = isSpecial && ws ? ws->addressableName() : std::string{};
        fSlot.appId = window->metadata().appID();
        fSlot.initialAppId = window->metadata().initialAppID();
        fSlot.title = window->metadata().title();
        fSlot.initialTitle = window->metadata().initialTitle();
        fSlot.box = {pos.x, pos.y, sz.x, sz.y};
        if (const auto mIt = marksByKey.find(key); mIt != marksByKey.end())
            fSlot.marks = mIt->second;
        doc.floatingWindows.push_back(std::move(fSlot));
    }

    const bool ok = write_file_atomic(outputPath, KartaSession::serialize_session_json(doc));
    spdlog::info("session_export: ok={} path={} kartas={} workspaces={} tiled={} floating={}",
                 ok, outputPath, doc.kartas.size(), doc.workspaces.size(), tiledCounter, floatCounter);
    return ok;
}

bool SessionController::beginRestore(const std::string& planPath) {
    if (!g_pCompositor || planPath.empty())
        return false;

    std::ifstream input(planPath);
    if (!input.is_open()) {
        spdlog::warn("session_restore: failed to open plan path={}", planPath);
        return false;
    }

    const std::string content((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    auto parsed = KartaSession::deserialize_restore_plan(content);
    if (!parsed) {
        spdlog::warn("session_restore: failed to parse plan path={}", planPath);
        return false;
    }

    disconnectListeners();
    restoredWorkspaceByPid_.clear();

    const auto liveMonitors = capture_live_monitors();
    auto remapped = KartaSession::remap_kartas_to_monitors(*parsed, liveMonitors);
    focusedMonitorId_ = remapped.focusedMonitorId;

    auto& kartaRepo = kartaRepository();
    kartaRepo.setRestoreHold(true);
    if (!remapped.repository.kartas.empty())
        (void)kartaRepo.applyRestoredRepository(std::move(remapped.repository));

    pending_.start(std::move(*parsed), std::move(remapped.workspaceToMonitorId));

    windowOpen_ = Event::bus()->m_events.window.openLate.listen([this](PHLWINDOW window) {
        handleWindowOpened(window);
    });
    windowTitle_ = Event::bus()->m_events.window.title.listen([this](PHLWINDOW window) {
        handleWindowTitleChanged(window);
    });
    windowClose_ = Event::bus()->m_events.window.close.listen([this](PHLWINDOW window) {
        handleWindowClosed(window);
    });

    const auto prog = pending_.progress();
    spdlog::info("session_restore: begun path={} total_slots={} kartas={}",
                 planPath, prog.totalSlots, pending_.plan().kartas.size());
    return true;
}

bool SessionController::finishRestore() {
    if (!pending_.active())
        return false;

    const auto prog = pending_.progress();
    const int targetKartaId = pending_.plan().activeKartaId;
    const int preferredMonitorId = focusedMonitorId_;
    const auto touched = pending_.touchedWorkspaces();
    const auto wsToMon = pending_.workspaceToMonitorMap();

    disconnectListeners();

    if (g_pCompositor && State::workspacePlacementController()) {
        // Ensure every restored workspace lives on its remapped monitor BEFORE
        // final snapshot projection so lane bounds match the target monitor.
        for (const auto& [wsId, targetMonId] : wsToMon) {
            const auto ws = KartaCore::HyprlandRuntime::workspaceById(wsId);
            const auto mon = KartaCore::HyprlandRuntime::monitorById(targetMonId);
            if (ws && mon && ws->monitorID() != mon->m_id)
                State::workspacePlacementController()->moveWorkspaceToMonitor(ws, mon, true, false, false);
        }
    }

    reprojectWorkspaces(touched);

    auto& kartaRepo = kartaRepository();
    kartaRepo.finishRestoreHold();

    if (g_pCompositor) {
        int activateId = targetKartaId;
        if (!kartaRepo.find(activateId)) {
            const auto all = kartaRepo.kartas();
            activateId = all.empty() ? -1 : all.front().kartaId;
        }
        if (activateId >= 0) {
            const auto& controller = workspaceController();
            WORKSPACEID focusWs = WORKSPACE_INVALID;
            PHLWINDOW focusWin = nullptr;
            if (const auto karta = kartaRepo.find(activateId)) {
                for (const auto& member : karta->members) {
                    if (member.monitorId == preferredMonitorId && !member.special) {
                        focusWs = member.workspaceId;
                        break;
                    }
                }
                if (focusWs == WORKSPACE_INVALID && !karta->members.empty())
                    focusWs = karta->members.front().workspaceId;
                // Capture the intended active window BEFORE activateKarta() so a
                // stale Hyprland workspace focus tracker cannot flip activeLane first.
                if (auto* layout = KartaLayoutInternal::get_karta_for_workspace(focusWs)) {
                    if (const auto candidate = layout->getNextCandidate(nullptr))
                        focusWin = candidate->window();
                }
            }

            (void)controller.activateKarta(activateId, preferredMonitorId, !focusWin, {}, "session_restore_finish");
            kartaRepo.markActive(activateId);
            if (focusWin)
                (void)controller.finalizeKartaTarget(focusWs, focusWin, false);

            // Hyprland's CFocusState::rawWindowFocus() writes the outgoing focused
            // window back into its workspace's rememberFocusedWindow() when focus
            // moves away from a newly opened window that was relocated to a
            // background workspace. Re-sync every touched workspace after live
            // focus settles on the restored active Karta so switching to any
            // background multi-lane workspace preserves its saved active lane.
            syncRememberedWorkspaceFocus(touched);
        }
    }

    pending_.clear();
    restoredWorkspaceByPid_.clear();
    focusedMonitorId_ = -1;
    spdlog::info("session_restore: finished matched={}/{}", prog.matchedSlots, prog.totalSlots);
    return true;
}

void SessionController::cancelRestore() {
    if (!pending_.active())
        return;
    disconnectListeners();
    pending_.clear();
    restoredWorkspaceByPid_.clear();
    focusedMonitorId_ = -1;
    kartaRepository().finishRestoreHold();
    spdlog::info("session_restore: cancelled");
}

void SessionController::shutdown() {
    disconnectListeners();
    pending_.clear();
    restoredWorkspaceByPid_.clear();
    focusedMonitorId_ = -1;
    if (kartaRepositorySlot().hasInstance() && kartaRepository().restoreHold())
        kartaRepository().setRestoreHold(false);
}

std::string SessionController::statusSummary() const {
    const auto prog = pending_.progress();
    std::ostringstream out;
    out << "active=" << (prog.active ? 1 : 0)
        << " matched=" << prog.matchedSlots
        << " total=" << prog.totalSlots;
    return out.str();
}

bool SessionController::writeStatusJson(const std::string& outputPath) const {
    const auto prog = pending_.progress();
    const auto unmatched = pending_.unmatched_slot_ids();
    std::ostringstream out;
    out << "{\"active\":" << (prog.active ? "true" : "false")
        << ",\"matched\":" << prog.matchedSlots
        << ",\"total\":" << prog.totalSlots
        << ",\"unmatched\":[";
    for (size_t i = 0; i < unmatched.size(); ++i) {
        if (i > 0)
            out << ',';
        out << '"';
        for (const char ch : unmatched[i]) {
            if (ch == '"' || ch == '\\')
                out << '\\';
            out << ch;
        }
        out << '"';
    }
    out << "]}\n";
    return write_file_atomic(outputPath, out.str());
}

void SessionController::disconnectListeners() {
    windowOpen_.reset();
    windowTitle_.reset();
    windowClose_.reset();
}

KartaSession::WindowCandidate SessionController::buildCandidate(PHLWINDOW window) const {
    KartaSession::WindowCandidate cand;
    if (!window)
        return cand;
    cand.windowKey = KartaCore::window_key(window);
    cand.restoreToken = restore_token_from_window(window);
    cand.appId = window->metadata().appID();
    cand.initialAppId = window->metadata().initialAppID();
    cand.title = window->metadata().title();
    cand.initialTitle = window->metadata().initialTitle();
    const auto traits = window->backend().traits();
    cand.currentWorkspaceId = static_cast<int>(KartaCore::HyprlandRuntime::windowWorkspaceId(window));
    cand.floating = window->isFloating();
    cand.dialogLike = traits.modal || traits.transient || traits.suggestsFloat ||
                      window->backend().parent() != nullptr || cand.floating;
    return cand;
}

PHLWORKSPACE SessionController::ensureTargetWorkspace(const KartaSession::SlotAssignment& assignment) const {
    PHLMONITOR targetMonitor = assignment.targetMonitorId >= 0
        ? KartaCore::HyprlandRuntime::monitorById(assignment.targetMonitorId)
        : nullptr;
    if (!targetMonitor) {
        const auto& monitors = KartaCore::HyprlandRuntime::monitors();
        if (!monitors.empty())
            targetMonitor = monitors.front();
    }
    if (!targetMonitor)
        return nullptr;

    if (assignment.special && !assignment.specialName.empty()) {
        if (const auto existing = find_special_workspace(assignment.specialName))
            return existing;
        std::string addr = assignment.specialName;
        constexpr std::string_view kPrefix = "special:";
        if (addr.starts_with(kPrefix))
            addr.erase(0, kPrefix.size());
        return State::workspaceState()->createSpecial(addr, targetMonitor, true);
    }

    if (assignment.workspaceId <= 0)
        return nullptr;

    if (const auto existing = KartaCore::HyprlandRuntime::workspaceById(assignment.workspaceId)) {
        if (existing->monitorID() != targetMonitor->m_id && State::workspacePlacementController()) {
            State::workspacePlacementController()->moveWorkspaceToMonitor(
                existing, targetMonitor, true, false, false);
        }
        return existing;
    }

    return State::workspaceState()->createNumbered(
        Workspace::SWorkspaceNumberedID(static_cast<Workspace::WorkspaceIDContainer>(assignment.workspaceId)),
        targetMonitor);
}

void SessionController::applyMarks(PHLWINDOW window, const std::vector<std::string>& marks) const {
    if (!window)
        return;
    for (const auto& mark : marks) {
        if (!mark.empty())
            KartaCore::marksRegistry().add(window, mark);
    }
}

PHLWINDOW SessionController::findLiveWindowByKey(uintptr_t windowKey) const {
    for (const auto& window : KartaCore::HyprlandRuntime::windows()) {
        if (window && window->mapped() && KartaCore::window_key(window) == windowKey)
            return window;
    }
    return nullptr;
}

void SessionController::reprojectWorkspace(int workspaceId) const {
    if (workspaceId <= 0)
        return;
    auto* layout = KartaLayoutInternal::get_karta_for_workspace(workspaceId);
    if (!layout)
        return;

    std::unordered_set<uintptr_t> liveKeys;
    for (const auto& window : KartaCore::HyprlandRuntime::windows()) {
        if (!window || !window->mapped() || window->isHidden() || window->isFloating())
            continue;
        if (static_cast<int>(KartaCore::HyprlandRuntime::windowWorkspaceId(window)) == workspaceId)
            liveKeys.insert(KartaCore::window_key(window));
    }
    if (liveKeys.empty())
        return;

    if (const auto projected = pending_.project_workspace_snapshot(workspaceId, liveKeys))
        (void)layout->restoreSessionSnapshot(*projected);
}

void SessionController::reprojectWorkspaces(const std::unordered_set<int>& workspaceIds) const {
    for (const int wsId : workspaceIds)
        reprojectWorkspace(wsId);
}

void SessionController::syncRememberedWorkspaceFocus(const std::unordered_set<int>& workspaceIds) const {
    for (const int wsId : workspaceIds) {
        if (wsId <= 0)
            continue;
        const auto workspace = KartaCore::HyprlandRuntime::workspaceById(wsId);
        auto* layout = KartaLayoutInternal::get_karta_for_workspace(wsId);
        if (!workspace || !layout)
            continue;
        if (const auto candidate = layout->getNextCandidate(nullptr)) {
            if (const auto win = candidate->window())
                workspace->rememberFocusedWindow(win);
        }
    }
}

void SessionController::applyAssignment(PHLWINDOW window, const KartaSession::SlotAssignment& assignment) {
    if (!window)
        return;

    const auto targetWorkspace = ensureTargetWorkspace(assignment);
    if (targetWorkspace) {
        if (window->m_workspace != targetWorkspace) {
            Desktop::globalWindowController()->moveWindowToWorkspace(window, targetWorkspace);
            if (!assignment.special && assignment.workspaceId > 0)
                kartaRepository().promoteWorkspace(static_cast<WORKSPACEID>(assignment.workspaceId));
        }
        if (const auto pid = window->backend().pid(); pid > 0)
            restoredWorkspaceByPid_[pid] = targetWorkspace;
    }

    if (assignment.floating) {
        if (!window->isFloating() && g_layoutManager && window->layoutTarget())
            g_layoutManager->changeFloatingMode(window->layoutTarget());
        if (assignment.floatingBox.w > 1.0 && assignment.floatingBox.h > 1.0) {
            KartaCore::HyprlandRuntime::setWindowGeometry(
                window,
                Vector2D(assignment.floatingBox.x, assignment.floatingBox.y),
                Vector2D(assignment.floatingBox.w, assignment.floatingBox.h));
        }
    } else if (!assignment.special) {
        if (window->isFloating() && g_layoutManager && window->layoutTarget())
            g_layoutManager->changeFloatingMode(window->layoutTarget());
    }

    applyMarks(window, assignment.marks);
}

void SessionController::handleWindowOpened(PHLWINDOW window) {
    if (handlingEvent_ || !pending_.active() || !window || !window->mapped() || window->isHidden())
        return;

    handlingEvent_ = true;
    const auto cand = buildCandidate(window);
    const auto changes = pending_.match_window_with_rehome(cand);
    if (!changes.empty()) {
        std::unordered_set<int> toProject;
        for (const auto& entry : changes) {
            const auto liveWin = entry.windowKey == cand.windowKey
                ? window
                : findLiveWindowByKey(entry.windowKey);
            if (!liveWin)
                continue;
            applyAssignment(liveWin, entry.assignment);
            if (!entry.assignment.floating && !entry.assignment.special && entry.assignment.workspaceId > 0)
                toProject.insert(entry.assignment.workspaceId);
            if (entry.previousWorkspaceId > 0 && entry.previousWorkspaceId != entry.assignment.workspaceId)
                toProject.insert(entry.previousWorkspaceId);
            spdlog::info("session_restore: matched window={} slot={} ws={} tier={} app='{}'",
                         static_cast<const void*>(liveWin.get()),
                         entry.assignment.slotId,
                         entry.assignment.workspaceId,
                         static_cast<int>(entry.assignment.tier),
                         liveWin->metadata().appID());
        }
        reprojectWorkspaces(toProject);
    } else {
        // Co-locate unmatched modal/transient/child dialogs (e.g. KiCad "File Open Warning"
        // or "Auto-Save Recovery") onto their parent's restored workspace so they are never
        // stranded invisibly on another workspace while blocking their parent window.
        PHLWORKSPACE dialogWs = nullptr;
        if (const auto parent = window->backend().parent(); parent && parent->m_workspace)
            dialogWs = parent->m_workspace;
        if (!dialogWs && !cand.restoreToken.empty()) {
            if (const auto target = pending_.dialog_target_for_token(cand.restoreToken))
                dialogWs = ensureTargetWorkspace(*target);
        }
        if (!dialogWs) {
            if (const auto pid = window->backend().pid(); pid > 0) {
                if (const auto it = restoredWorkspaceByPid_.find(pid); it != restoredWorkspaceByPid_.end())
                    dialogWs = it->second;
            }
        }
        if (dialogWs && window->m_workspace != dialogWs) {
            Desktop::globalWindowController()->moveWindowToWorkspace(window, dialogWs);
            spdlog::info("session_restore: co-located dialog window={} pid={} ws={} app='{}' title='{}'",
                         static_cast<const void*>(window.get()),
                         static_cast<int64_t>(window->backend().pid()),
                         static_cast<int>(KartaCore::HyprlandRuntime::workspaceId(dialogWs)),
                         cand.appId,
                         cand.title);
        }
    }
    handlingEvent_ = false;
}

void SessionController::handleWindowTitleChanged(PHLWINDOW window) {
    if (handlingEvent_ || !pending_.active() || !window || !window->mapped() || window->isHidden())
        return;

    handlingEvent_ = true;
    const auto cand = buildCandidate(window);
    const auto changes = pending_.rematch_on_title_change(cand);
    if (!changes.empty()) {
        std::unordered_set<int> affectedWorkspaces;
        for (const auto& entry : changes) {
            const auto liveWin = entry.windowKey == cand.windowKey
                ? window
                : findLiveWindowByKey(entry.windowKey);
            if (!liveWin)
                continue;
            applyAssignment(liveWin, entry.assignment);
            if (entry.previousWorkspaceId > 0)
                affectedWorkspaces.insert(entry.previousWorkspaceId);
            if (!entry.assignment.floating && !entry.assignment.special && entry.assignment.workspaceId > 0)
                affectedWorkspaces.insert(entry.assignment.workspaceId);
            spdlog::info("session_restore: title-rematched window={} slot={} ws={} tier={} title='{}'",
                         static_cast<const void*>(liveWin.get()),
                         entry.assignment.slotId,
                         entry.assignment.workspaceId,
                         static_cast<int>(entry.assignment.tier),
                         liveWin->metadata().title());
        }
        reprojectWorkspaces(affectedWorkspaces);
    }
    handlingEvent_ = false;
}

void SessionController::handleWindowClosed(PHLWINDOW window) {
    if (!pending_.active() || !window)
        return;
    pending_.forget_window(KartaCore::window_key(window));
}

} // namespace KartaLayoutState
