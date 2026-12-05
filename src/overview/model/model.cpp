/**
 * @file model.cpp
 * @brief Overview model construction from read-only karta snapshots.
 *
 * The model is the central queryable snapshot used by overview session code:
 * it groups targets by monitor/workspace for layout and rendering, and also
 * flattens those targets into a graph-friendly list for navigation logic.
 */
#include "overview/model/model.h"

#include <algorithm>
#include <unordered_map>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>

#include "core/hyprland_runtime.h"
#include "layout/karta/internal.h"
#include "overview/navigation/logic.h"
#include "overview/model/layout.h"
#include "overview/scene/layout.h"

namespace Overview {
namespace {

// Overview intentionally ignores floating/unmapped windows so navigation and
// rendering only deal with tiled content produced by the karta layout.
bool is_tiled_overview_window(PHLWINDOW window) {
    return window && window->mapped() && !window->isFloating();
}

MonitorRegion make_monitor_region(PHLMONITOR monitor) {
    // Overview regions use the same karta bounds as the layout itself so the
    // rendered overview tiles line up with normal workspace geometry.
    const auto bounds = KartaLayoutInternal::compute_karta_bounds(monitor);
    return {
        .monitorId = static_cast<int>(monitor->m_id),
        .monitor = monitor,
        .box = bounds.max,
        .workspaces = {},
    };
}

const KartaLayoutState::KartaWorkspaceMember* find_member(const KartaLayoutState::KartaWorkspaceRecord& karta, int monitorId) {
    const auto memberIt = std::find_if(karta.members.begin(), karta.members.end(), [&](const auto& member) {
        return member.monitorId == monitorId;
    });
    return memberIt == karta.members.end() ? nullptr : &*memberIt;
}

bool is_synthetic_karta(const std::vector<KartaLayoutState::SyntheticKartaWorkspace>& synthetics, int kartaId) {
    return std::any_of(synthetics.begin(), synthetics.end(), [&](const auto& synthetic) {
        return synthetic.karta.kartaId == kartaId;
    });
}

const KartaLayoutState::KartaWorkspaceRecord* find_karta_record(const std::vector<KartaLayoutState::KartaWorkspaceRecord>& kartas, int kartaId) {
    const auto kartaIt = std::find_if(kartas.begin(), kartas.end(), [&](const auto& karta) {
        return karta.kartaId == kartaId;
    });
    return kartaIt == kartas.end() ? nullptr : &*kartaIt;
}

WorkspaceNode build_workspace_node(const KartaLayoutState::KartaWorkspaceRecord& karta,
                                   int monitorId,
                                   const KartaLayoutState::KartaWorkspaceMember* member,
                                   const KartaOverviewSnapshot* snapshot,
                                   bool synthetic) {
    WorkspaceNode node;
    node.kartaId = karta.kartaId;
    node.tileX = karta.tileX;
    node.tileY = karta.tileY;
    node.workspaceId = member ? member->workspaceId : INVALID_WORKSPACE_ID;
    node.monitorId = monitorId;
    node.specialWorkspace = member ? member->special : false;
    node.synthetic = synthetic;

    if (!snapshot)
        return node;

    // Snapshot windows are already laid out by the karta layer. Model building
    // only filters and rewraps them into overview targets.
    for (const auto& snapshotWindow : snapshot->windows) {
        if (!is_tiled_overview_window(snapshotWindow.window))
            continue;

        node.targets.push_back({
            .type = TargetType::Window,
            .kartaId = karta.kartaId,
            .workspaceId = node.workspaceId,
            .monitorId = monitorId,
            .specialWorkspace = node.specialWorkspace,
            .window = snapshotWindow.window,
            .box = snapshotWindow.box,
            .sourceBox = snapshotWindow.box,
            .synthetic = synthetic,
            .stackActiveWindow = snapshotWindow.stackActiveWindow,
        });
    }

    return node;
}

void project_workspace_targets(PHLMONITOR monitor, WorkspaceNode& workspace) {
    if (!monitor || workspace.targets.empty())
        return;

    const auto contentBox = workspace.box;
    std::vector<size_t> windowIndexes;
    std::vector<KartaCore::Box> sourceBoxes;
    windowIndexes.reserve(workspace.targets.size());
    sourceBoxes.reserve(workspace.targets.size());

    // Keep the original logical window box alongside the projected preview box.
    // Overview rendering/animation needs both:
    // - `sourceBox` for "where the real layout says this window is"
    // - `box` for "where the preview card should end up"
    for (size_t index = 0; index < workspace.targets.size(); ++index) {
        const auto& target = workspace.targets[index];
        if (target.type != TargetType::Window || !target.window)
            continue;

        windowIndexes.push_back(index);
        sourceBoxes.push_back(target.sourceBox);
    }

    if (windowIndexes.empty()) {
        for (auto& target : workspace.targets)
            target.box = contentBox;
        return;
    }

    const auto projectedBoxes = projectGlobalBoxesToContent(sourceBoxes,
                                                            contentBox,
                                                            monitor->m_position.x,
                                                            monitor->m_position.y);
    for (size_t index = 0; index < windowIndexes.size() && index < projectedBoxes.size(); ++index)
        workspace.targets[windowIndexes[index]].box = projectedBoxes[index];
}

} // namespace

void Model::clear() {
    // `clear()` resets both structured monitor/workspace data and all derived
    // navigation helpers so the object returns to a fully empty state.
    origin_ = {};
    monitors_.clear();
    targetGraph_.clear();
    kartaGraph_.clear();
    selectionRef_.reset();
    syntheticSelection_.reset();
    viewportKartaId_ = INVALID_KARTA_ID;
}

void Model::setOrigin(int monitorId, WORKSPACEID workspaceId, PHLWINDOW window) {
    origin_ = {
        .monitorId = monitorId,
        .workspaceId = workspaceId,
        .window = window,
    };
}

const OriginState& Model::origin() const {
    return origin_;
}

const std::vector<MonitorRegion>& Model::monitors() const {
    return monitors_;
}

const std::vector<TargetGraphNode>& Model::targetGraph() const {
    return targetGraph_;
}

const std::vector<KartaGraphNode>& Model::kartaGraph() const {
    return kartaGraph_;
}

int Model::viewportKartaId() const {
    return viewportKartaId_;
}

const std::optional<TargetRef>& Model::selectionRef() const {
    return selectionRef_;
}

const Target* Model::selection() const {
    if (!selectionRef_)
        return nullptr;

    return resolve(*selectionRef_);
}

std::optional<int> Model::selectionKartaId() const {
    const auto* selected = selection();
    if (!selected)
        return std::nullopt;

    return selected->kartaId;
}

void Model::setSelection(const TargetRef& ref) {
    selectionRef_ = ref;
}

void Model::clearSelection() {
    selectionRef_.reset();
}

void Model::setSyntheticSelection(Target target) {
    // Synthetic selections represent temporary "new empty workspace" targets
    // that do not live inside the persistent monitor/workspace tree.
    syntheticSelection_ = std::move(target);
    selectionRef_ = TargetRef{.synthetic = true};
    rebuildTargetGraph();
}

void Model::clearSyntheticSelection() {
    syntheticSelection_.reset();
    if (selectionRef_ && selectionRef_->synthetic)
        selectionRef_.reset();
    rebuildTargetGraph();
}

const std::optional<Target>& Model::syntheticSelection() const {
    return syntheticSelection_;
}

const MonitorRegion* Model::regionForMonitor(int monitorId) const {
    for (const auto& region : monitors_) {
        if (region.monitorId == monitorId)
            return &region;
    }

    return nullptr;
}

const Target* Model::resolve(const TargetRef& ref) const {
    // TargetRef stores indexes back into the structured monitor/workspace tree.
    // Synthetic targets bypass that tree and point to a dedicated side slot.
    if (ref.synthetic)
        return syntheticSelection_ ? &*syntheticSelection_ : nullptr;

    if (ref.monitorIndex >= monitors_.size())
        return nullptr;

    const auto& monitor = monitors_[ref.monitorIndex];
    if (ref.workspaceIndex >= monitor.workspaces.size())
        return nullptr;

    const auto& workspace = monitor.workspaces[ref.workspaceIndex];
    if (ref.targetIndex >= workspace.targets.size())
        return nullptr;

    return &workspace.targets[ref.targetIndex];
}

std::optional<TargetRef> Model::findByWindow(PHLWINDOW window, int kartaId) const {
    if (!window)
        return std::nullopt;

    // Lookups are served from the flattened target graph because callers usually
    // care about "all selectable things", not the nested storage shape.
    for (const auto& node : targetGraph_) {
        const auto* target = resolve(node.ref);
        if (target && (kartaId == INVALID_KARTA_ID || target->kartaId == kartaId) && target->type == TargetType::Window && target->window == window)
            return node.ref;
    }

    return std::nullopt;
}

std::optional<TargetRef> Model::findByWorkspace(WORKSPACEID workspaceId, int kartaId) const {
    // Workspace-level lookup returns the first selectable target belonging to
    // that workspace, which may be a real window or the empty-workspace target.
    for (const auto& node : targetGraph_) {
        const auto* target = resolve(node.ref);
        if (target && (kartaId == INVALID_KARTA_ID || target->kartaId == kartaId) && target->workspaceId == workspaceId)
            return node.ref;
    }

    return std::nullopt;
}

std::optional<TargetRef> Model::firstTargetInKarta(int kartaId, std::optional<int> preferredMonitorId) const {
    std::optional<TargetRef> preferredWindow;
    std::optional<TargetRef> preferredTarget;
    std::optional<TargetRef> firstWindow;
    std::optional<TargetRef> firstTargetInKartaRef;

    for (const auto& node : targetGraph_) {
        const auto* target = resolve(node.ref);
        if (!target || target->kartaId != kartaId)
            continue;

        if (!firstTargetInKartaRef)
            firstTargetInKartaRef = node.ref;
        if (target->type == TargetType::Window && !firstWindow)
            firstWindow = node.ref;

        if (preferredMonitorId && target->monitorId == *preferredMonitorId) {
            if (!preferredTarget)
                preferredTarget = node.ref;
            if (target->type == TargetType::Window && !preferredWindow)
                preferredWindow = node.ref;
        }
    }

    if (preferredWindow)
        return preferredWindow;
    if (preferredTarget)
        return preferredTarget;
    if (firstWindow)
        return firstWindow;
    return firstTargetInKartaRef;
}

std::optional<int> Model::findAdjacentKarta(int kartaId, Direction direction) const {
    if (kartaGraph_.empty())
        return std::nullopt;

    std::vector<OverviewLogic::TargetCandidate> candidates;
    candidates.reserve(kartaGraph_.size());
    auto currentIndex = std::optional<size_t>{};
    for (size_t index = 0; index < kartaGraph_.size(); ++index) {
        const auto& karta = kartaGraph_[index];
        candidates.push_back({
            .monitorId = 0,
            .box = karta.box,
        });
        if (karta.kartaId == kartaId)
            currentIndex = index;
    }

    if (!currentIndex)
        return std::nullopt;

    const auto nextIndex = OverviewLogic::pickTargetIndex(candidates, *currentIndex, direction);
    if (!nextIndex)
        return std::nullopt;

    return kartaGraph_[*nextIndex].kartaId;
}

std::optional<TargetRef> Model::firstTarget() const {
    if (targetGraph_.empty())
        return std::nullopt;

    return targetGraph_.front().ref;
}

void Model::rebuildKartaGraph() {
    kartaGraph_.clear();

    for (const auto& region : monitors_) {
        for (const auto& workspace : region.workspaces) {
            const auto exists = std::any_of(kartaGraph_.begin(), kartaGraph_.end(), [&](const auto& karta) {
                return karta.kartaId == workspace.kartaId;
            });
            if (exists)
                continue;

            kartaGraph_.push_back({
                .kartaId = workspace.kartaId,
                .tileX = workspace.tileX,
                .tileY = workspace.tileY,
                .box = {
                    static_cast<double>(workspace.tileX) * 128.0,
                    static_cast<double>(workspace.tileY) * 128.0,
                    96.0,
                    96.0,
                },
                .synthetic = workspace.synthetic,
            });
        }
    }

    std::sort(kartaGraph_.begin(), kartaGraph_.end(), [](const auto& lhs, const auto& rhs) {
        if (lhs.tileY != rhs.tileY)
            return lhs.tileY < rhs.tileY;
        if (lhs.tileX != rhs.tileX)
            return lhs.tileX < rhs.tileX;
        return lhs.kartaId < rhs.kartaId;
    });
}

void Model::rebuildTargetGraph() {
    targetGraph_.clear();

    // The nested monitor/workspace tree is convenient for rendering and layout.
    // The target graph is the complementary flat view used by navigation logic.
    for (std::size_t monitorIndex = 0; monitorIndex < monitors_.size(); ++monitorIndex) {
        const auto& monitor = monitors_[monitorIndex];
        for (std::size_t workspaceIndex = 0; workspaceIndex < monitor.workspaces.size(); ++workspaceIndex) {
            const auto& workspace = monitor.workspaces[workspaceIndex];
            for (std::size_t targetIndex = 0; targetIndex < workspace.targets.size(); ++targetIndex) {
                const auto& target = workspace.targets[targetIndex];
                targetGraph_.push_back({
                    .ref = TargetRef{
                        .synthetic = false,
                        .monitorIndex = monitorIndex,
                        .workspaceIndex = workspaceIndex,
                        .targetIndex = targetIndex,
                    },
                    .kartaId = target.kartaId,
                    .monitorId = target.monitorId,
                    .workspaceId = target.workspaceId,
                    .box = target.box,
                });
            }
        }
    }

    // Keep the temporary synthetic target navigable by appending it to the same
    // flat graph rather than teaching every caller a second lookup path.
    if (syntheticSelection_) {
        targetGraph_.push_back({
            .ref = TargetRef{.synthetic = true},
            .kartaId = syntheticSelection_->kartaId,
            .monitorId = syntheticSelection_->monitorId,
            .workspaceId = syntheticSelection_->workspaceId,
            .box = syntheticSelection_->box,
        });
    }
}

void Model::rebuild(const std::vector<KartaLayoutState::SyntheticKartaWorkspace>& synthetics, int viewportKartaId) {
    // Rebuild is a full snapshot refresh:
    // 1. enumerate current monitors into empty regions
    // 2. ask the persistent karta repository for the karta-workspace graph
    // 3. attach one monitor-local workspace node per karta
    // 4. lay out those nodes by karta tile coordinates
    // 5. project targets into final preview geometry
    // 6. flatten the result into both target and karta navigation graphs
    monitors_.clear();
    selectionRef_.reset();
    syntheticSelection_.reset();
    targetGraph_.clear();
    kartaGraph_.clear();
    viewportKartaId_ = INVALID_KARTA_ID;

    if (!g_pCompositor)
        return;

    auto& kartaRepo = KartaLayoutState::kartaRepository();
    kartaRepo.initialize();
    const auto activeKartaId = kartaRepo.ensureCurrentVisibleKarta();
    const auto previewKartas = kartaRepo.previewKartas(synthetics);
    const auto requestedViewportKartaId = viewportKartaId != INVALID_KARTA_ID ? viewportKartaId : activeKartaId;
    const auto* anchorKarta = find_karta_record(previewKartas, requestedViewportKartaId);
    viewportKartaId_ = anchorKarta ? anchorKarta->kartaId : requestedViewportKartaId;
    const auto anchorTileX = anchorKarta ? anchorKarta->tileX : 0;
    const auto anchorTileY = anchorKarta ? anchorKarta->tileY : 0;

    for (const auto& monitor : KartaCore::HyprlandRuntime::monitors()) {
        if (!monitor)
            continue;

        monitors_.push_back(make_monitor_region(monitor));
    }

    std::unordered_map<WORKSPACEID, KartaOverviewSnapshot> workspaceSnapshots;
    if (anchorKarta) {
        for (const auto& member : anchorKarta->members) {
            if (member.workspaceId == INVALID_WORKSPACE_ID || workspaceSnapshots.contains(member.workspaceId))
                continue;

            if (auto* layout = KartaLayoutInternal::get_karta_for_workspace(member.workspaceId)) {
                layout->prepareForOverviewSnapshot();
                workspaceSnapshots.emplace(member.workspaceId, layout->buildOverviewSnapshot());
            }
        }
    }

    for (auto& region : monitors_) {
        region.workspaces.reserve(previewKartas.size());
        for (const auto& karta : previewKartas) {
            const auto* member = find_member(karta, region.monitorId);
            const auto isViewport = karta.kartaId == viewportKartaId_;
            const auto snapshotIt = (isViewport && member) ? workspaceSnapshots.find(member->workspaceId) : workspaceSnapshots.end();
            region.workspaces.push_back(build_workspace_node(karta,
                                                             region.monitorId,
                                                             member,
                                                             snapshotIt == workspaceSnapshots.end() ? nullptr : &snapshotIt->second,
                                                             is_synthetic_karta(synthetics, karta.kartaId)));
        }

        layoutWorkspaceGrid(region, anchorTileX, anchorTileY);
        for (auto& workspace : region.workspaces)
            project_workspace_targets(region.monitor, workspace);
    }

    rebuildKartaGraph();
    rebuildTargetGraph();
}

} // namespace Overview
