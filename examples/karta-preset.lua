-- Karta portable Lua preset for Hyprland 0.57+
-- https://github.com/86kkd/Karta
--
-- 3-line setup in ~/.config/hypr/hyprland.lua:
--   hl.on("hyprland.start", function() hl.exec_cmd("hyprpm reload -n") end)
--   local karta = dofile(os.getenv("HOME") .. "/.config/hypr/lua/karta-preset.lua")
--   karta.setup({ nav = "hjkl" }) -- or { nav = "arrows" }; AUR path: /usr/share/karta/lua/karta-preset.lua
--
-- Calling require("karta-preset") or dofile(...) returns the module table M
-- without side effects; invoke M.setup(opts) (or M.setup() for defaults) to
-- apply configuration and keybindings.

local M = {}

M.defaults = {
  mod = "SUPER",
  nav = "hjkl", -- "hjkl" | "arrows" | { left = ..., down = ..., up = ..., right = ... }
  spaces = "nm", -- "nm" | { left = ..., down = ..., up = ..., right = ... }
  column_default_width = "2",
  focus_wrap = 0,
  karta_map = 1,
  apply_config = true,
  enable_numbered_workspaces = true,
  enable_tab_and_wheel = true,
  enable_session_binds = false,
  session_bin = "karta-session",
  session_prompt_ui = "auto",
  layout_guard = false,
  unbind_conflicts = true,
}

local NAV_PRESETS = {
  hjkl = {
    { "H", "l", "left" },
    { "J", "d", "down" },
    { "K", "u", "up" },
    { "L", "r", "right" },
  },
  arrows = {
    { "LEFT", "l", "left" },
    { "DOWN", "d", "down" },
    { "UP", "u", "up" },
    { "RIGHT", "r", "right" },
  },
}

local SPACE_PRESETS = {
  nm = {
    { "N", "l", "left" },
    { "M", "d", "down" },
    { "comma", "u", "up" },
    { "period", "r", "right" },
  },
}

local function trim(value)
  return (value:gsub("^%s+", ""):gsub("%s+$", ""))
end

local function parse_mods(mod_str)
  local list, seen = {}, {}
  for token in tostring(mod_str or ""):gmatch("[^+]+") do
    local clean = trim(token):upper()
    if clean ~= "" and not seen[clean] then
      seen[clean] = true
      list[#list + 1] = clean
    end
  end
  return list, seen
end

local function join_mods(...)
  local list, seen = {}, {}
  for i = 1, select("#", ...) do
    local part = select(i, ...)
    if type(part) == "string" and part ~= "" then
      for token in part:gmatch("[^+]+") do
        local clean = trim(token):upper()
        if clean ~= "" and not seen[clean] then
          seen[clean] = true
          list[#list + 1] = clean
        end
      end
    end
  end
  return table.concat(list, " + ")
end

local function chord(mods, key)
  if mods and mods ~= "" then
    return mods .. " + " .. key
  end
  return key
end

local function normalize_chord(spec)
  local parts = {}
  for token in tostring(spec):upper():gmatch("[^+]+") do
    local clean = trim(token)
    if clean ~= "" then
      parts[#parts + 1] = clean
    end
  end
  local key = table.remove(parts) or ""
  table.sort(parts)
  return table.concat(parts, "+") .. ":" .. key
end

local function to_int_flag(value, default_value)
  if value == nil then
    return default_value
  end
  if type(value) == "boolean" then
    return value and 1 or 0
  end
  local num = tonumber(value)
  assert(num == 0 or num == 1, "karta-preset: flag option must be 0, 1, or boolean")
  return num
end

local function shell_quote_bin(bin)
  local value = tostring(bin)
  if value:match("^[%w%._/%-%+:=@]+$") then
    return value
  end
  return "'" .. value:gsub("'", "'\\''") .. "'"
end

local function resolve_directions(spec, presets, label)
  if type(spec) == "string" then
    local preset = presets[spec:lower()]
    if not preset then
      error("karta-preset: unsupported " .. label .. " preset: " .. tostring(spec))
    end
    return preset
  elseif type(spec) == "table" then
    assert(
      type(spec.left) == "string" and spec.left ~= ""
        and type(spec.down) == "string" and spec.down ~= ""
        and type(spec.up) == "string" and spec.up ~= ""
        and type(spec.right) == "string" and spec.right ~= "",
      "karta-preset: custom " .. label .. " table must provide non-empty left, down, up, right keys"
    )
    return {
      { spec.left, "l", "left" },
      { spec.down, "d", "down" },
      { spec.up, "u", "up" },
      { spec.right, "r", "right" },
    }
  end
  error("karta-preset: invalid " .. label .. " option")
end

-- Resolve collision-free modifier tiers for any primary modifier.
-- For the standard mod = "SUPER", this matches Karta's canonical 4-rule algebra:
--   SUPER              -> focus / workspace navigation
--   SUPER + ALT        -> move window / move window to workspace
--   SUPER + SHIFT      -> swap window in place
--   SUPER + CTRL       -> focus monitor / session binds
--   SUPER + CTRL + ALT -> move window to monitor
-- For nested sessions using mod = "CTRL + ALT", tiers adapt automatically so
-- core navigation, card stacking, swapping, and 2D switching never collide with
-- each other or require the outer session's SUPER key.
function M.resolve_modifiers(opts)
  opts = opts or {}
  local base_list, has = parse_mods(opts.mod or M.defaults.mod)
  assert(#base_list > 0, "karta-preset: mod must be a non-empty modifier string")
  local base = table.concat(base_list, " + ")

  local mods
  if has.CTRL and has.ALT then
    mods = {
      base = base,
      move = join_mods(base, "SHIFT"),
      swap = "ALT + SHIFT",
      monitor = join_mods(base, "SUPER"),
      monitor_move = join_mods(base, "SUPER", "SHIFT"),
      space = base,
      space_move = join_mods(base, "SHIFT"),
      tab_prev = join_mods(base, "SHIFT"),
      numbered_move_follow = join_mods(base, "SHIFT"),
      numbered_move_silent = join_mods(base, "SUPER"),
      session = base,
      session_prompt = join_mods(base, "SHIFT"),
    }
  elseif has.ALT then
    mods = {
      base = base,
      move = join_mods(base, "SHIFT"),
      swap = join_mods(base, "SUPER"),
      monitor = join_mods(base, "CTRL"),
      monitor_move = join_mods(base, "CTRL", "SHIFT"),
      space = base,
      space_move = join_mods(base, "SHIFT"),
      tab_prev = join_mods(base, "SHIFT"),
      numbered_move_follow = join_mods(base, "SHIFT"),
      numbered_move_silent = join_mods(base, "CTRL"),
      session = join_mods(base, "CTRL"),
      session_prompt = join_mods(base, "CTRL", "SHIFT"),
    }
  elseif has.CTRL then
    mods = {
      base = base,
      move = join_mods(base, "ALT"),
      swap = join_mods(base, "SHIFT"),
      monitor = join_mods(base, "SUPER"),
      monitor_move = join_mods(base, "SUPER", "ALT"),
      space = base,
      space_move = join_mods(base, "ALT"),
      tab_prev = join_mods(base, "SHIFT"),
      numbered_move_follow = join_mods(base, "SHIFT"),
      numbered_move_silent = join_mods(base, "SUPER"),
      session = join_mods(base, "SUPER"),
      session_prompt = join_mods(base, "SUPER", "SHIFT"),
    }
  elseif has.SHIFT then
    mods = {
      base = base,
      move = join_mods(base, "ALT"),
      swap = join_mods(base, "SUPER"),
      monitor = join_mods(base, "CTRL"),
      monitor_move = join_mods(base, "CTRL", "ALT"),
      space = base,
      space_move = join_mods(base, "ALT"),
      tab_prev = join_mods(base, "ALT"),
      numbered_move_follow = join_mods(base, "ALT"),
      numbered_move_silent = join_mods(base, "CTRL"),
      session = join_mods(base, "CTRL"),
      session_prompt = join_mods(base, "CTRL", "ALT"),
    }
  else
    mods = {
      base = base,
      move = join_mods(base, "ALT"),
      swap = join_mods(base, "SHIFT"),
      monitor = join_mods(base, "CTRL"),
      monitor_move = join_mods(base, "CTRL", "ALT"),
      space = base,
      space_move = join_mods(base, "ALT"),
      tab_prev = join_mods(base, "SHIFT"),
      numbered_move_follow = join_mods(base, "SHIFT"),
      numbered_move_silent = join_mods(base, "CTRL"),
      session = join_mods(base, "CTRL"),
      session_prompt = join_mods(base, "CTRL", "SHIFT"),
    }
  end

  if opts.move_mod then mods.move = join_mods(opts.move_mod) end
  if opts.swap_mod then mods.swap = join_mods(opts.swap_mod) end
  if opts.monitor_mod then mods.monitor = join_mods(opts.monitor_mod) end
  if opts.monitor_move_mod then mods.monitor_move = join_mods(opts.monitor_move_mod) end
  if opts.space_move_mod then mods.space_move = join_mods(opts.space_move_mod) end

  return mods
end

local function merge_options(opts)
  assert(opts == nil or type(opts) == "table", "karta-preset: opts must be a table or nil")
  local cfg = {}
  for k, v in pairs(M.defaults) do
    cfg[k] = v
  end
  if opts then
    for k, v in pairs(opts) do
      cfg[k] = v
    end
  end
  cfg.column_default_width = tostring(cfg.column_default_width)
  cfg.focus_wrap = to_int_flag(cfg.focus_wrap, M.defaults.focus_wrap)
  cfg.karta_map = to_int_flag(cfg.karta_map, M.defaults.karta_map)
  return cfg
end

local function karta_plugin_loaded()
  return type(hl) == "table" and type(hl.plugin) == "table" and type(hl.plugin.karta) == "table"
end

local function call_karta(method, arg)
  local plugin_tbl = hl.plugin and hl.plugin.karta
  local fn = plugin_tbl and plugin_tbl[method]
  if type(fn) ~= "function" then
    if hl.notification and type(hl.notification.create) == "function" then
      hl.notification.create({
        text = "Karta plugin is not loaded (hl.plugin.karta." .. tostring(method) .. " unavailable). Load karta.so or run `hyprpm reload`.",
        timeout = 4000,
      })
    end
    return
  end
  if arg ~= nil then
    return fn(arg)
  end
  return fn()
end

function M.setup(opts)
  assert(
    type(hl) == "table" and type(hl.bind) == "function",
    "karta-preset: Hyprland 0.57 Lua runtime (`hl`) is required"
  )

  local cfg = merge_options(opts)
  local nav_specs = resolve_directions(cfg.nav, NAV_PRESETS, "nav")
  local space_specs = resolve_directions(cfg.spaces, SPACE_PRESETS, "spaces")
  local mods = M.resolve_modifiers(cfg)

  local use_karta = true
  if cfg.layout_guard then
    assert(
      type(hl.get_config) == "function",
      "karta-preset: layout_guard requires hl.get_config"
    )
    use_karta = hl.get_config("general.layout") == "karta"
  end

  if cfg.apply_config and (not cfg.layout_guard or use_karta) then
    assert(type(hl.config) == "function", "karta-preset: apply_config requires hl.config")
    local config_tbl = {
      general = { layout = "karta" },
    }
    -- Hyprland 0.57 registers `plugin:karta:*` keys only after karta.so loads
    -- (then automatically reloads config). Guarding avoids false `unknown config
    -- key` errors during `--verify-config` or before `hyprpm reload -n` runs.
    if karta_plugin_loaded() then
      config_tbl.plugin = {
        karta = {
          column_default_width = cfg.column_default_width,
          focus_wrap = cfg.focus_wrap,
          karta_map = cfg.karta_map,
        },
      }
    end
    hl.config(config_tbl)
  end

  local active_chords = {}

  local function safe_unbind(key)
    if not cfg.unbind_conflicts or type(hl.unbind) ~= "function" then
      return
    end
    local norm = normalize_chord(key)
    if active_chords[norm] then
      return
    end
    hl.unbind(key)
  end

  local function bind_key(key, action, description)
    if cfg.unbind_conflicts and type(hl.unbind) == "function" then
      hl.unbind(key)
    end
    active_chords[normalize_chord(key)] = true
    hl.bind(key, action, { description = description })
  end

  local function layout_bind(key, karta_action, karta_desc, native_action, native_desc)
    if use_karta then
      bind_key(key, karta_action, karta_desc)
    elseif native_action then
      bind_key(key, native_action, native_desc or karta_desc)
    else
      safe_unbind(key)
    end
  end

  -- 1. Window & monitor navigation within the visible Karta.
  for _, spec in ipairs(nav_specs) do
    local key, dir, native = spec[1], spec[2], spec[3]
    layout_bind(
      chord(mods.base, key),
      function() call_karta("move_focus", dir) end,
      "focus window " .. native .. " (karta)",
      hl.dsp and hl.dsp.focus and hl.dsp.focus({ direction = native }) or nil,
      "focus window " .. native
    )
    layout_bind(
      chord(mods.move, key),
      function() call_karta("move_window", dir) end,
      "move window " .. native .. " (karta)",
      hl.dsp and hl.dsp.window and hl.dsp.window.swap and hl.dsp.window.swap({ direction = native }) or nil,
      "swap window " .. native
    )
    layout_bind(
      chord(mods.swap, key),
      function() call_karta("swap_window", dir) end,
      "swap window " .. native .. " (karta)",
      nil,
      nil
    )
    layout_bind(
      chord(mods.monitor, key),
      function() call_karta("focus_monitor", dir) end,
      "focus monitor " .. native .. " (karta)",
      hl.dsp and hl.dsp.window and hl.dsp.window.move and hl.dsp.window.move({ direction = native }) or nil,
      "move window " .. native
    )
    layout_bind(
      chord(mods.monitor_move, key),
      function() call_karta("move_window_to_monitor", dir) end,
      "move window to monitor " .. native .. " (karta)",
      nil,
      nil
    )
  end

  -- 2. 2D multi-monitor Karta workspace navigation.
  local native_space_defaults = {}
  if hl.dsp and hl.dsp.focus then
    native_space_defaults.comma = hl.dsp.focus({ workspace = "e-1" })
    native_space_defaults.period = hl.dsp.focus({ workspace = "e+1" })
  end

  for _, spec in ipairs(space_specs) do
    local key, dir, native = spec[1], spec[2], spec[3]
    layout_bind(
      chord(mods.space, key),
      function() call_karta("switch_workspace", dir) end,
      "switch karta workspace " .. native,
      native_space_defaults[key],
      native_space_defaults[key] and ("switch workspace " .. native) or nil
    )
    layout_bind(
      chord(mods.space_move, key),
      function() call_karta("move_window_to_workspace", dir) end,
      "move window to karta workspace " .. native,
      nil,
      nil
    )
    safe_unbind(chord(mods.swap, key))
    safe_unbind(chord(mods.monitor, key))
    safe_unbind(chord(mods.monitor_move, key))
  end

  -- 3. Overview & stack expand/restore.
  layout_bind(
    chord(mods.base, "I"),
    function() call_karta("toggle_overview") end,
    "toggle overview (karta)",
    nil,
    nil
  )
  layout_bind(
    chord(mods.base, "ESCAPE"),
    function() call_karta("cancel_overview") end,
    "cancel overview (karta)",
    nil,
    nil
  )
  layout_bind(
    chord(mods.base, "F"),
    function() call_karta("toggle_fullscreen") end,
    "expand / restore stack (karta)",
    hl.dsp
      and hl.dsp.window
      and hl.dsp.window.fullscreen_state
      and hl.dsp.window.fullscreen_state({ internal = 2, client = 0, action = "toggle" })
      or nil,
    "toggle fullscreen state"
  )

  -- 4. Tab and scroll-wheel Karta switching.
  if cfg.enable_tab_and_wheel then
    layout_bind(
      chord(mods.base, "tab"),
      function() call_karta("switch_workspace", "r") end,
      "next karta workspace",
      hl.dsp and hl.dsp.focus and hl.dsp.focus({ workspace = "m+1" }) or nil,
      "next workspace on monitor"
    )
    layout_bind(
      chord(mods.tab_prev, "tab"),
      function() call_karta("switch_workspace", "l") end,
      "previous karta workspace",
      hl.dsp and hl.dsp.focus and hl.dsp.focus({ workspace = "m-1" }) or nil,
      "previous workspace on monitor"
    )
    layout_bind(
      chord(mods.base, "mouse_down"),
      function() call_karta("switch_workspace", "r") end,
      "next karta workspace (wheel)",
      hl.dsp and hl.dsp.focus and hl.dsp.focus({ workspace = "e+1" }) or nil,
      "next existing workspace"
    )
    layout_bind(
      chord(mods.base, "mouse_up"),
      function() call_karta("switch_workspace", "l") end,
      "previous karta workspace (wheel)",
      hl.dsp and hl.dsp.focus and hl.dsp.focus({ workspace = "e-1" }) or nil,
      "previous existing workspace"
    )
  end

  -- 5. Numbered workspaces (1..0 via code:10..19).
  if cfg.enable_numbered_workspaces then
    for number = 1, 10 do
      local target = tostring(number)
      local digit = tostring(number % 10)
      local code = "code:" .. tostring(number + 9)
      -- Hyprland 0.57's default config binds `MOD + 1..0` and `MOD + SHIFT + 1..0`,
      -- which `hl.unbind("MOD + code:10..19")` does not remove. Unbind digit chords
      -- explicitly so default numbered bindings never double-fire or bypass Karta.
      safe_unbind(chord(mods.base, digit))
      layout_bind(
        chord(mods.base, code),
        function() call_karta("switch_workspace", target) end,
        "switch to karta workspace " .. target,
        hl.dsp and hl.dsp.focus and hl.dsp.focus({ workspace = target }) or nil,
        "focus workspace " .. target
      )
      -- Numbered native window transfers bypass Karta membership; unbind in
      -- Karta and restore clean native transfers when guarded on other layouts.
      if use_karta then
        safe_unbind(chord(mods.numbered_move_follow, code))
        safe_unbind(chord(mods.numbered_move_follow, digit))
        safe_unbind(chord(mods.numbered_move_silent, code))
        safe_unbind(chord(mods.numbered_move_silent, digit))
      else
        safe_unbind(chord(mods.numbered_move_follow, digit))
        safe_unbind(chord(mods.numbered_move_silent, digit))
        if hl.dsp and hl.dsp.window and hl.dsp.window.move then
          bind_key(
            chord(mods.numbered_move_follow, code),
            hl.dsp.window.move({ workspace = target, follow = true }),
            "move window to workspace " .. target
          )
          bind_key(
            chord(mods.numbered_move_silent, code),
            hl.dsp.window.move({ workspace = target, follow = false }),
            "move window silently to workspace " .. target
          )
        end
      end
    end
  end

  -- 6. Optional karta-session save / restore / interactive prompt bindings.
  if cfg.enable_session_binds then
    local bin = shell_quote_bin(cfg.session_bin)
    local prompt_ui = tostring(cfg.session_prompt_ui or "auto")
    layout_bind(
      chord(mods.session, "S"),
      function() hl.exec_cmd(bin .. " save --notify") end,
      "save karta session",
      nil,
      nil
    )
    layout_bind(
      chord(mods.session, "R"),
      function() hl.exec_cmd(bin .. " restore") end,
      "restore karta session",
      nil,
      nil
    )
    layout_bind(
      chord(mods.session_prompt, "R"),
      function() hl.exec_cmd(bin .. " prompt --ui " .. prompt_ui .. " --force") end,
      "prompt karta session restore",
      nil,
      nil
    )
  end

  return {
    config = cfg,
    modifiers = mods,
    karta_active = use_karta,
  }
end

setmetatable(M, {
  __call = function(_, opts)
    return M.setup(opts)
  end,
})

return M
