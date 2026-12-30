-- Karta Live Showcase — Hyprland 0.57 Lua configuration
-- Pure Hyprland 0.57 Lua API (hl.config, hl.bind, hl.on, hl.plugin.karta.*).

local function file_exists(path)
    local f = io.open(path, "r")
    if f then
        f:close()
        return true
    end
    return false
end

local swrender = os.getenv("KARTA_LIVE_SWRENDER") == "1"
local in_vm = os.getenv("KARTA_LIVE_IN_VM") == "1"
local home = os.getenv("HOME") or "/home/karta"

------------------
----  PLUGIN  ----
------------------

local plugin_path = "/usr/lib/hyprland/plugins/karta.so"
if file_exists(plugin_path) then
    hl.plugin.load(plugin_path)
end

------------------
---- MONITORS ----
------------------

-- Auto-configure every attached output (single or dual monitor in QEMU/KVM/bare-metal).
-- Landscape monitors automatically use horizontal ROW lanes; portrait monitors use COL lanes.
hl.monitor({
    output = "",
    mode = "preferred",
    position = "auto",
    scale = 1,
})

---------------------
---- ENVIRONMENT ----
---------------------

hl.env("XCURSOR_SIZE", "24")
hl.env("HYPRCURSOR_SIZE", "24")

-----------------------
---- LOOK AND FEEL ----
-----------------------

-- Dark-Aurora Catppuccin-inspired palette matching Karta's showcase identity.
local live_config = {
    general = {
        layout = "karta",
        gaps_in = 8,
        gaps_out = 14,
        border_size = 2,
        col = {
            active_border = { colors = { "rgba(89b4faee)", "rgba(cba6f7ee)" }, angle = 45 },
            inactive_border = "rgba(45475aaa)",
        },
        resize_on_border = true,
        allow_tearing = false,
    },

    decoration = {
        rounding = 12,
        rounding_power = 2,
        active_opacity = 1.0,
        inactive_opacity = swrender and 1.0 or 0.95,
        shadow = {
            enabled = not swrender,
            range = 18,
            render_power = 3,
            color = "rgba(080a12cc)",
        },
        blur = {
            enabled = not swrender,
            size = 6,
            passes = 2,
            vibrancy = 0.16,
        },
    },

    animations = {
        enabled = true,
    },

    input = {
        kb_layout = "us",
        follow_mouse = 1,
        sensitivity = 0,
        touchpad = {
            natural_scroll = false,
        },
    },

    cursor = {
        -- Use 1 (disable HW cursors) in VM/swrender, or 2 (Hyprland auto) on bare metal
        -- so NVIDIA GPUs do not crash forcing hardware cursors (0/false).
        no_hardware_cursors = (in_vm or swrender) and 1 or 2,
        inactive_timeout = 5,
    },

    misc = {
        disable_hyprland_logo = true,
        disable_splash_rendering = true,
        force_default_wallpaper = 0,
        background_color = "rgb(0d101b)",
    },
}

if hl.plugin and hl.plugin.karta then
    live_config.plugin = {
        karta = {
            column_default_width = "2",
            focus_wrap = 0,
            karta_map = 1,
        },
    }
end

hl.config(live_config)

-- Suppress client maximize requests so tiled apps never enter native maximize
-- (fullscreen: 1) and block Karta layout dispatchers.
hl.window_rule({
    name = "suppress-maximize-events",
    match = { class = ".*" },
    suppress_event = "maximize",
})

hl.curve("smooth", { type = "bezier", points = { { 0.22, 1.0 }, { 0.36, 1.0 } } })
hl.animation({ leaf = "windows",     enabled = true, speed = 5, bezier = "smooth", style = "slide" })
hl.animation({ leaf = "windowsMove", enabled = true, speed = 5, bezier = "smooth", style = "slide" })
hl.animation({ leaf = "workspaces",  enabled = true, speed = 5, bezier = "smooth", style = "slide" })
hl.animation({ leaf = "fade",        enabled = true, speed = 4, bezier = "smooth" })

-----------------------
---- KARTA BINDINGS ---
-----------------------

local session_bin = "/usr/local/bin/karta-session"
local preset_path = os.getenv("KARTA_PRESET_PATH") or "/usr/share/karta/lua/karta-preset.lua"
local preset_loaded = false

if file_exists(preset_path) then
    local ok, mod = pcall(dofile, preset_path)
    if ok and type(mod) == "table" and type(mod.setup) == "function" then
        local setup_ok = pcall(mod.setup, {
            mod = "SUPER",
            nav = "hjkl",
            spaces = "nm",
            column_default_width = "2",
            focus_wrap = 0,
            karta_map = 1,
            apply_config = false,
            enable_numbered_workspaces = true,
            enable_tab_and_wheel = true,
            enable_session_binds = true,
            session_bin = session_bin,
            layout_guard = false,
            unbind_conflicts = true,
        })
        preset_loaded = setup_ok
    end
end

local function bind_nav_keys(specs)
    for _, spec in ipairs(specs) do
        local key, dir = spec[1], spec[2]
        hl.bind("SUPER + " .. key, function()
            hl.plugin.karta.move_focus(dir)
        end, { description = "Karta: focus " .. dir })
        hl.bind("SUPER + ALT + " .. key, function()
            hl.plugin.karta.move_window(dir)
        end, { description = "Karta: move/stack window " .. dir })
        hl.bind("SUPER + SHIFT + " .. key, function()
            hl.plugin.karta.swap_window(dir)
        end, { description = "Karta: swap window " .. dir })
        hl.bind("SUPER + CTRL + " .. key, function()
            hl.plugin.karta.focus_monitor(dir)
        end, { description = "Karta: focus monitor " .. dir })
        hl.bind("SUPER + CTRL + ALT + " .. key, function()
            hl.plugin.karta.move_window_to_monitor(dir)
        end, { description = "Karta: move window to monitor " .. dir })
    end
end

if not preset_loaded then
    -- Portable inline fallback when built standalone without /usr/share/karta/lua/karta-preset.lua.
    bind_nav_keys({
        { "H", "l" }, { "J", "d" }, { "K", "u" }, { "L", "r" },
    })

    for _, spec in ipairs({
        { "N", "l" }, { "M", "d" }, { "comma", "u" }, { "period", "r" },
    }) do
        local key, dir = spec[1], spec[2]
        hl.bind("SUPER + " .. key, function()
            hl.plugin.karta.switch_workspace(dir)
        end, { description = "Karta: switch 2D workspace " .. dir })
        hl.bind("SUPER + ALT + " .. key, function()
            hl.plugin.karta.move_window_to_workspace(dir)
        end, { description = "Karta: carry window to 2D workspace " .. dir })
    end

    hl.bind("SUPER + I", function()
        hl.plugin.karta.toggle_overview()
    end, { description = "Karta: toggle Interactive Overview" })
    hl.bind("SUPER + ESCAPE", function()
        hl.plugin.karta.cancel_overview()
    end, { description = "Karta: cancel Overview" })
    hl.bind("SUPER + F", function()
        hl.plugin.karta.toggle_fullscreen()
    end, { description = "Karta: expand/restore focused stack" })

    hl.bind("SUPER + tab", function()
        hl.plugin.karta.switch_workspace("r")
    end, { description = "Karta: next workspace" })
    hl.bind("SUPER + SHIFT + tab", function()
        hl.plugin.karta.switch_workspace("l")
    end, { description = "Karta: previous workspace" })
    hl.bind("SUPER + mouse_down", function()
        hl.plugin.karta.switch_workspace("r")
    end, { description = "Karta: next workspace (wheel)" })
    hl.bind("SUPER + mouse_up", function()
        hl.plugin.karta.switch_workspace("l")
    end, { description = "Karta: previous workspace (wheel)" })

    for i = 1, 10 do
        local target = tostring(i)
        local code = "code:" .. tostring(i + 9)
        hl.bind("SUPER + " .. code, function()
            hl.plugin.karta.switch_workspace(target)
        end, { description = "Karta: switch to workspace " .. target })
    end

    -- Session save/restore demo shortcuts
    hl.bind("SUPER + CTRL + S", function()
        hl.exec_cmd(session_bin .. " save --notify")
    end, { description = "Karta Session: save snapshot" })
    hl.bind("SUPER + CTRL + R", function()
        hl.exec_cmd(session_bin .. " restore")
    end, { description = "Karta Session: restore snapshot" })
end

-- Always guarantee Overview cancel shortcut and Arrow-key navigation alongside HJKL
-- for first-time Live ISO visitors.
hl.unbind("SUPER + ESCAPE")
hl.bind("SUPER + ESCAPE", function()
    hl.plugin.karta.cancel_overview()
end, { description = "Karta: cancel Overview" })

bind_nav_keys({
    { "LEFT", "l" }, { "DOWN", "d" }, { "UP", "u" }, { "RIGHT", "r" },
})

-- Adjust visible stacks per lane (Super + Alt + 1..4)
for count = 1, 4 do
    local n = count
    hl.bind("SUPER + ALT + " .. tostring(n), function()
        hl.plugin.karta.set_window_size(n)
    end, { description = "Karta: fit " .. tostring(n) .. " stacks per lane" })
end

--------------------------
---- DESKTOP SHORTCUTS ---
--------------------------

hl.bind("SUPER + RETURN", hl.dsp.exec_cmd("kitty"), { description = "Open Kitty terminal" })
hl.bind("SUPER + D", hl.dsp.exec_cmd("fuzzel"), { description = "Open Fuzzel app launcher" })
hl.bind("SUPER + SPACE", hl.dsp.exec_cmd("fuzzel"), { description = "Open Fuzzel app launcher" })
hl.bind("SUPER + Q", hl.dsp.window.close(), { description = "Close active window" })
hl.bind("SUPER + C", hl.dsp.window.close(), { description = "Close active window" })
hl.bind("SUPER + V", hl.dsp.window.float({ action = "toggle" }), { description = "Toggle floating window" })
hl.bind(
    "SUPER + T",
    hl.dsp.exec_cmd("kitty --class karta-tour --title 'Karta Live Tour' /usr/local/bin/karta-live-tour"),
    { description = "Open Karta Live Guided Tour" }
)
hl.bind("SUPER + SHIFT + E", hl.dsp.exit(), { description = "Exit Hyprland session" })

hl.bind("SUPER + mouse:272", hl.dsp.window.drag(), { mouse = true })
hl.bind("SUPER + mouse:273", hl.dsp.window.resize(), { mouse = true })

hl.bind("XF86AudioRaiseVolume", hl.dsp.exec_cmd("wpctl set-volume -l 1 @DEFAULT_AUDIO_SINK@ 5%+"), { locked = true, repeating = true })
hl.bind("XF86AudioLowerVolume", hl.dsp.exec_cmd("wpctl set-volume @DEFAULT_AUDIO_SINK@ 5%-"), { locked = true, repeating = true })
hl.bind("XF86AudioMute", hl.dsp.exec_cmd("wpctl set-mute @DEFAULT_AUDIO_SINK@ toggle"), { locked = true, repeating = true })

-------------------
---- AUTOSTART ----
-------------------

local function resolve_wallpaper()
    local prebaked = "/usr/share/karta/wallpapers/karta-aurora.png"
    if file_exists(prebaked) then
        return prebaked
    end
    return home .. "/.cache/karta-aurora.png"
end

hl.on("hyprland.start", function()
    hl.exec_cmd("swaybg -m fill -i " .. resolve_wallpaper())
    hl.exec_cmd("waybar")
    hl.exec_cmd("mako")
    hl.exec_cmd("/usr/local/bin/karta-launch-tour-workspace")
end)
