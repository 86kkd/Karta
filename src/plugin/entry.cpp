/**
 * @file plugin/entry.cpp
 * @brief Plugin entrypoints, config registration, and logging bootstrap.
 *
 * This file is intentionally small: it wires Hyprland's plugin ABI to the
 * layout implementation, registers plugin config values and dispatchers, and
 * initializes the dedicated file logger used for debugging layout behavior.
 *
 * Newcomer reading guide:
 * 1. Start at `PLUGIN_INIT` in this file.
 * 2. Follow dispatcher registration into `src/plugin/dispatch/registration.cpp`.
 * 3. Follow tiled-algorithm registration into `KartaLayout` in
 *    `src/layout/karta/layout.h`.
 * That path shows the whole runtime shell before you dive into lane or stack
 * details.
 */
#include <hyprland/src/layout/algorithm/Algorithm.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>
#include <stdexcept>
#include <string>
#include <system_error>
#include <typeinfo>
#include <unistd.h>

#include "core/core.h"
#include "core/focus_pointer_sync.h"
#include "core/hyprland_runtime.h"
#include "layout/karta/internal.h"
#include "layout/karta/karta_workspace_repository.h"
#include "layout/karta/layout.h"
#include "layout/karta/layout_repository.h"
#include "layout/karta/session_controller.h"
#include "layout/karta/workspace_controller.h"
#include "model/stack/pointer.h"
#include "model/stack/width.h"
#include "overview/render/render.h"
#include "overview/render/state.h"
#include "overview/session/session.h"
#include "plugin/config.h"
#include "plugin/dispatch/registration.h"

// Hyprland plugin handle used by config lookups and dispatcher registration.
HANDLE PHANDLE = nullptr;

namespace {
constexpr auto kLogLevel =
#ifndef NDEBUG
    spdlog::level::debug;
#else
    spdlog::level::info;
#endif

// Resolve the dedicated log file used by the plugin across sessions.
std::filesystem::path log_file_path() {
    if (const char* home = std::getenv("HOME"); home && home[0] != '\0')
        return std::filesystem::path(home) / ".hyprland" / "plugins" / "karta" / "karta.log";
    if (const char* xdgRuntime = std::getenv("XDG_RUNTIME_DIR"); xdgRuntime && xdgRuntime[0] != '\0')
        return std::filesystem::path(xdgRuntime) / "karta" / "karta.log";
    return std::filesystem::path("/tmp") / ("karta-" + std::to_string(::geteuid())) / "karta.log";
}

std::shared_ptr<spdlog::logger> make_stderr_logger() {
    auto sink = std::make_shared<spdlog::sinks::stderr_color_sink_mt>();
    return std::make_shared<spdlog::logger>("karta", std::move(sink));
}

// Initialize the plugin logger without letting filesystem setup abort plugin init.
void init_logging() {
    const auto path = log_file_path();
    const auto directory = path.parent_path();

    spdlog::drop("karta");

    std::shared_ptr<spdlog::logger> logger;
    try {
        if (!directory.empty()) {
            std::error_code ec;
            std::filesystem::create_directories(directory, ec);
            if (ec)
                throw std::runtime_error("failed to create log directory: " + directory.string() + " (" + ec.message() + ")");
        }

        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
        logger = std::make_shared<spdlog::logger>("karta", std::move(sink));
    } catch (const std::exception& e) {
        logger = make_stderr_logger();
        spdlog::set_default_logger(logger);
        spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [karta] [%^%l%$] %v");
        spdlog::set_level(kLogLevel);
        spdlog::error("logging fallback to stderr: {}", e.what());
        return;
    }

    spdlog::set_default_logger(std::move(logger));
    spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [karta] [%^%l%$] %v");
    spdlog::set_level(kLogLevel);
    spdlog::flush_on(spdlog::level::debug);
    spdlog::info("logging initialized path={}", path.string());
}
} // namespace

// Report the Hyprland plugin API version this build targets. Hyprland queries
// this symbol before accepting the plugin.
APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

// Register config values, Lua commands, and the tiled algorithm implementation.
// For code readers, this is the root of the plugin's runtime graph:
// Hyprland loads the plugin -> `PLUGIN_INIT` runs -> Lua commands are registered
// -> `KartaLayout` is registered as the `karta` tiled algorithm.
//
// The returned description tuple is shown by Hyprland/plugin tooling as:
// { name, description, author, version }.
APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    PHANDLE = handle;
    init_logging();
    KartaLayoutState::repository().initialize();
    KartaLayoutState::kartaRepository().initialize();
    spdlog::info("pluginInit handle={} hyprland_abi={}", static_cast<const void*>(handle), __hyprland_api_get_client_hash());

    spdlog::info("pluginInit: registering config values");
    karta::plugin_config::registerConfigValues(PHANDLE);
    spdlog::info("pluginInit: config values registered");

    spdlog::info("pluginInit: registering Lua functions");
    dispatchers::addLuaFunctions();
    spdlog::info("pluginInit: Lua functions registered");

    // Register karta as a custom tiled algorithm only after all config values
    // it may read during initial workspace population have been registered.
    // Hold a repository transition guard across addTiledAlgo() so initial
    // workspace population cannot trigger spurious visible-karta reconciliation.
    spdlog::info("pluginInit: registering tiled algorithm karta");
    {
        const auto initTransition = KartaLayoutState::kartaRepository().beginTransition();
        if (!HyprlandAPI::addTiledAlgo(
                PHANDLE,
                "karta",
                &typeid(KartaLayout),
                []() -> UP<Layout::ITiledAlgorithm> { return makeUnique<KartaLayout>(); })) {
            spdlog::error("pluginInit: failed to register tiled algorithm karta");
        } else {
            spdlog::info("pluginInit: tiled algorithm registered");
        }
    }

    spdlog::info("pluginInit: initializing overview renderer hooks");
    Overview::initializeRendererHooks(PHANDLE);
    KartaCore::FocusPointerSync::initialize();
    KartaModel::set_overview_active_probe([]() {
        return Overview::sessionSlot().hasInstance() && Overview::session().active();
    });
    KartaModel::DeckPointer::initialize();
    spdlog::info("pluginInit: overview renderer hooks initialized");

    // Export the same plugin identifier as the hyprpm manifest.
    return {"karta", "karta window layout", "86kkd", "1.0"};
}

// Plugin shutdown hook: close overview, persist snapshots, remove the tiled
// algorithm before tearing down shared services, and release all plugin state.
APICALL EXPORT void PLUGIN_EXIT() {
    if (Overview::sessionSlot().hasInstance() && Overview::session().active())
        Overview::session().close(false);

    for (const auto& workspaceRef : KartaCore::HyprlandRuntime::workspaces()) {
        const auto workspace = workspaceRef.lock();
        if (!workspace)
            continue;
        if (auto* layout = KartaLayoutInternal::get_karta_for_workspace(KartaCore::HyprlandRuntime::workspaceId(workspace)))
            layout->persistCurrentSnapshot();
    }

    // Disconnect event hooks and flush persisted repositories BEFORE
    // removeAlgo() transitions workspaces back to the fallback layout, so
    // teardown focus/workspace churn cannot mutate or overwrite saved bindings.
    KartaCore::FocusPointerSync::shutdown();
    Overview::shutdownRendererHooks(PHANDLE);
    Overview::sessionSlot().reset();
    Overview::renderStateSlot().reset();
    if (KartaLayoutState::sessionControllerSlot().hasInstance())
        KartaLayoutState::sessionController().shutdown();
    KartaLayoutState::sessionControllerSlot().reset();
    KartaLayoutState::workspaceControllerSlot().reset();
    if (KartaLayoutState::kartaRepositorySlot().hasInstance())
        KartaLayoutState::kartaRepository().shutdown();
    KartaLayoutState::kartaRepositorySlot().reset();
    if (KartaLayoutState::repositorySlot().hasInstance())
        KartaLayoutState::repository().flush();
    KartaLayoutState::repositorySlot().reset();

    if (!HyprlandAPI::removeAlgo(PHANDLE, "karta"))
        spdlog::warn("pluginExit: failed to remove tiled algorithm karta");

    KartaModel::DeckPointer::shutdown();
    KartaModel::reset_visible_stacks_override();
    KartaCore::marksSlot().reset();
    karta::plugin_config::resetConfigValues();
    spdlog::info("pluginExit");
    spdlog::drop("karta");
}
