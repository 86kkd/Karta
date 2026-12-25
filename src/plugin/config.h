#pragma once

#include <string>
#include <utility>

#include <hyprland/src/config/shared/complex/ComplexDataTypes.hpp>
#include <hyprland/src/config/values/ConfigValues.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <spdlog/spdlog.h>

namespace karta::plugin_config {

inline constexpr const char*     kDefaultColumnWidth = "2";
inline constexpr Config::INTEGER kDefaultFocusWrap = 0;
inline constexpr Config::INTEGER kDefaultKartaMap = 1;

// Plugin options live under `plugin:karta:*`.
inline SP<Config::Values::CStringValue> columnDefaultWidthValue;
inline SP<Config::Values::CIntValue>    focusWrapValue;
inline SP<Config::Values::CIntValue>    kartaMapValue;

namespace detail {

template <typename ConfigValuePtr, typename ValueType>
ValueType resolveOption(const ConfigValuePtr& option,
                        const ValueType& defaultValue) {
    if (option)
        return option->value();
    return defaultValue;
}

template <typename ConfigValuePtr>
void registerOption(HANDLE handle, const char* name, ConfigValuePtr& slot, ConfigValuePtr value) {
    slot = std::move(value);
    if (!HyprlandAPI::addConfigValueV2(handle, slot)) {
        slot.reset();
        spdlog::warn("plugin_config: failed to register config value '{}'; using default", name);
    }
}

} // namespace detail

inline void registerConfigValues(HANDLE handle) {
    const auto widthDescription = "How many stacks a new stack's span should share the workarea with (1-8), or floating.";
    const auto focusWrapDescription = "Whether karta focus wraps at lane and stack edges.";
    const auto kartaMapDescription = "Show the karta map after switches and during overview.";

    detail::registerOption(
        handle,
        "plugin:karta:karta_map",
        kartaMapValue,
        Config::Values::makeConfigValue<Config::Values::CIntValue>(
            "plugin:karta:karta_map",
            kartaMapDescription,
            kDefaultKartaMap,
            Config::Values::SIntValueOptions{.min = Config::INTEGER{0}, .max = Config::INTEGER{1}}));
    detail::registerOption(
        handle,
        "plugin:karta:column_default_width",
        columnDefaultWidthValue,
        Config::Values::makeConfigValue<Config::Values::CStringValue>(
            "plugin:karta:column_default_width",
            widthDescription,
            Config::STRING{kDefaultColumnWidth},
            {}));
    detail::registerOption(
        handle,
        "plugin:karta:focus_wrap",
        focusWrapValue,
        Config::Values::makeConfigValue<Config::Values::CIntValue>(
            "plugin:karta:focus_wrap",
            focusWrapDescription,
            kDefaultFocusWrap,
            Config::Values::SIntValueOptions{
                .min = Config::INTEGER{0},
                .max = Config::INTEGER{1},
            }));
}

inline void resetConfigValues() {
    columnDefaultWidthValue.reset();
    focusWrapValue.reset();
    kartaMapValue.reset();
}

inline std::string columnDefaultWidth() {
    return detail::resolveOption(columnDefaultWidthValue, std::string{kDefaultColumnWidth});
}

inline bool kartaMap() {
    return detail::resolveOption(kartaMapValue, kDefaultKartaMap) != 0;
}

inline bool focusWrap() {
    return detail::resolveOption(focusWrapValue, kDefaultFocusWrap) != 0;
}

} // namespace karta::plugin_config
