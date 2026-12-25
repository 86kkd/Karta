#pragma once

#include <cstdint>
#include <limits>
#include <vector>

#include <hyprland/src/desktop/state/FocusState.hpp>
#include <hyprland/src/desktop/state/WindowState.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/desktop/view/window/WindowPresentation.hpp>
#include <hyprland/src/managers/fullscreen/FullscreenController.hpp>
#include <hyprland/src/pointer/PointerManager.hpp>
#include <hyprland/src/state/MonitorState.hpp>
#include <hyprland/src/state/WorkspaceState.hpp>

#include "types.h"

namespace KartaCore::HyprlandRuntime {

inline WORKSPACEID workspaceId(const PHLWORKSPACE& workspace) {
    if (!workspace)
        return WORKSPACE_INVALID;

    const auto id = workspace->id();
    if (const auto* numbered = std::get_if<Workspace::SWorkspaceNumberedID>(&id))
        return static_cast<WORKSPACEID>(numbered->value);

    uint64_t hash = 14695981039346656037ULL;
    for (const unsigned char byte : workspace->addressableName()) {
        hash ^= byte;
        hash *= 1099511628211ULL;
    }
    return -2 - static_cast<WORKSPACEID>(hash & 0x3FFFFFFFULL);
}

inline PHLWORKSPACE workspaceById(WORKSPACEID id) {
    if (id == WORKSPACE_INVALID || id == 0 ||
        id > static_cast<WORKSPACEID>(std::numeric_limits<uint32_t>::max()))
        return nullptr;

    const auto& workspaceState = State::workspaceState();
    if (!workspaceState)
        return nullptr;

    if (id > 0)
        return workspaceState->query().numbered(Workspace::SWorkspaceNumberedID(static_cast<Workspace::WorkspaceIDContainer>(id))).run();

    for (const auto& workspaceRef : workspaceState->workspaceRefs()) {
        const auto workspace = workspaceRef.lock();
        if (workspaceId(workspace) == id)
            return workspace;
    }
    return nullptr;
}

inline PHLMONITOR monitorById(MONITORID id) {
    const auto& monitorState = State::monitorState();
    return monitorState ? monitorState->query().id(id).run() : nullptr;
}

inline WORKSPACEID activeWorkspaceId(const PHLMONITOR& monitor) {
    return monitor ? workspaceId(monitor->m_activeWorkspace) : WORKSPACE_INVALID;
}

inline WORKSPACEID activeSpecialWorkspaceId(const PHLMONITOR& monitor) {
    return monitor ? workspaceId(monitor->m_activeSpecialWorkspace) : WORKSPACE_INVALID;
}

inline PHLMONITOR monitorFromCursor() {
    const auto& monitorState = State::monitorState();
    const auto& pointerMgr = Pointer::mgr();
    if (!monitorState || !pointerMgr)
        return nullptr;
    return monitorState->query().vec(pointerMgr->position()).run();
}

// Keyboard focus is independent of pointer position when cursor.no_warps is
// enabled. Use the pointer only before Hyprland has established keyboard focus.
inline PHLMONITOR monitorForKeyboardAction() {
    if (const auto focusState = Desktop::focusState()) {
        if (const auto monitor = focusState->monitor())
            return monitor;
    }
    return monitorFromCursor();
}

inline PHLMONITOR monitorInDirection(const PHLMONITOR& source, Math::eDirection direction) {
    const auto& monitorState = State::monitorState();
    if (!source || !monitorState)
        return nullptr;
    return monitorState->query().inDirection(direction).relativeTo(source).run();
}

inline PHLMONITOR monitorInDirection(Math::eDirection direction) {
    return monitorInDirection(monitorForKeyboardAction(), direction);
}

inline const std::vector<PHLMONITOR>& monitors() {
    static const std::vector<PHLMONITOR> empty;
    const auto& monitorState = State::monitorState();
    return monitorState ? monitorState->monitors() : empty;
}

inline const std::vector<PHLWORKSPACEREF>& workspaces() {
    static const std::vector<PHLWORKSPACEREF> empty;
    const auto& workspaceState = State::workspaceState();
    return workspaceState ? workspaceState->workspaceRefs() : empty;
}

inline const std::vector<PHLWINDOW>& windows() {
    static const std::vector<PHLWINDOW> empty;
    const auto& windowState = Desktop::windowState();
    return windowState ? windowState->windows() : empty;
}

inline bool isWindowActive(const PHLWINDOW& window) {
    const auto focusState = Desktop::focusState();
    return window && focusState && focusState->isWindowActive(window);
}

inline WORKSPACEID windowWorkspaceId(const PHLWINDOW& window) {
    return window ? workspaceId(window->m_workspace) : WORKSPACE_INVALID;
}

inline bool isSpecialWorkspace(const PHLWORKSPACE& workspace) {
    return workspace && workspace->type() == Workspace::eWorkspaceType::SPECIAL;
}

inline Vector2D windowPosition(const PHLWINDOW& window) {
    return window ? window->position(Desktop::View::IGeometric::GEOMETRIC_GOAL) : Vector2D{};
}

inline Vector2D windowSize(const PHLWINDOW& window) {
    return window ? window->size(Desktop::View::IGeometric::GEOMETRIC_GOAL) : Vector2D{};
}

inline double windowBorderSize(const PHLWINDOW& window) {
    return window ? window->presentation().borderSize() : 0.0;
}

inline void setWindowGeometry(const PHLWINDOW& window, const Vector2D& position, const Vector2D& size) {
    if (window)
        window->setBox(CBox{position, size});
}

inline bool workspaceHasFullscreen(const PHLWORKSPACE& workspace) {
    const auto& controller = Fullscreen::controller();
    return workspace && controller && controller->hasFullscreen(workspace);
}

inline bool windowIsFullscreen(const PHLWINDOW& window) {
    const auto& controller = Fullscreen::controller();
    return window && controller && controller->isFullscreen(window);
}

inline Fullscreen::eFullscreenMode workspaceFullscreenMode(const PHLWORKSPACE& workspace) {
    const auto& controller = Fullscreen::controller();
    if (!workspace || !controller)
        return Fullscreen::FSMODE_NONE;
    return controller->getFullscreenModes(workspace).internal;
}

} // namespace KartaCore::HyprlandRuntime
