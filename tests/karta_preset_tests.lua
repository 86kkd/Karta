-- Comprehensive Lua 5.4 test suite for examples/karta-preset.lua.

local PRESET_PATH = "examples/karta-preset.lua"

local function normalize(key)
  local parts = {}
  for p in key:upper():gmatch("[^+]+") do
    parts[#parts + 1] = p:match("^%s*(.-)%s*$")
  end
  local last = table.remove(parts) or ""
  table.sort(parts)
  return table.concat(parts, "+") .. ":" .. last
end

local function make_mock_hl(initial_layout)
  local state = {
    layout = initial_layout or "karta",
    bindings = {},
    calls = {},
    config_calls = {},
    exec_calls = {},
    unbind_calls = {},
    notifications = {},
  }

  local function dispatcher(name)
    return function(args)
      return { name = name, args = args }
    end
  end

  local mock = {
    get_config = function(key)
      assert(key == "general.layout", "unexpected get_config key: " .. tostring(key))
      return state.layout
    end,
    config = function(tbl)
      state.config_calls[#state.config_calls + 1] = tbl
      if tbl and tbl.general and tbl.general.layout then
        state.layout = tbl.general.layout
      end
    end,
    unbind = function(key)
      state.unbind_calls[#state.unbind_calls + 1] = key
      state.bindings[normalize(key)] = nil
    end,
    bind = function(key, action, opts)
      local norm = normalize(key)
      state.bindings[norm] = state.bindings[norm] or {}
      table.insert(state.bindings[norm], { raw = key, action = action, opts = opts })
    end,
    dispatch = function(action)
      state.calls[#state.calls + 1] = action
    end,
    exec_cmd = function(cmd)
      state.exec_calls[#state.exec_calls + 1] = cmd
    end,
    notification = {
      create = function(opts)
        state.notifications[#state.notifications + 1] = opts
      end,
    },
    dsp = {
      focus = dispatcher("focus"),
      exec_cmd = dispatcher("exec"),
      layout = dispatcher("layout"),
      window = {
        move = dispatcher("move"),
        swap = dispatcher("swap"),
        fullscreen_state = dispatcher("fullscreen"),
      },
      workspace = {
        move = dispatcher("move_workspace"),
      },
    },
    plugin = {
      karta = setmetatable({}, {
        __index = function(_, name)
          return function(arg)
            state.calls[#state.calls + 1] = { name = name, args = arg }
          end
        end,
      }),
    },
  }

  function state.press(key, expected_name, expected_arg)
    local norm = normalize(key)
    local list = state.bindings[norm]
    assert(list and #list == 1, key .. ": expected exactly 1 binding, got " .. tostring(list and #list or 0))
    state.calls = {}
    state.exec_calls = {}
    local action = list[1].action
    if type(action) == "function" then
      action()
    else
      mock.dispatch(action)
    end
    if expected_name == "exec_cmd" then
      assert(#state.exec_calls == 1, key .. ": expected 1 exec_cmd call, got " .. tostring(#state.exec_calls))
      if expected_arg ~= nil then
        assert(
          state.exec_calls[1] == expected_arg,
          key .. ": expected exec_cmd '" .. tostring(expected_arg) .. "', got '" .. tostring(state.exec_calls[1]) .. "'"
        )
      end
      return state.exec_calls[1]
    end
    assert(
      #state.calls == 1 and state.calls[1].name == expected_name,
      key .. ": expected action '" .. tostring(expected_name) .. "', got " .. tostring(state.calls[1] and state.calls[1].name)
    )
    if expected_arg ~= nil then
      assert(
        state.calls[1].args == expected_arg,
        key .. ": expected arg '" .. tostring(expected_arg) .. "', got '" .. tostring(state.calls[1].args) .. "'"
      )
    end
    return state.calls[1].args
  end

  function state.assert_unbound(key)
    local norm = normalize(key)
    assert(state.bindings[norm] == nil, key .. ": expected unbound, but still bound")
  end

  function state.assert_no_duplicates()
    for norm, list in pairs(state.bindings) do
      assert(#list == 1, norm .. ": duplicate binding count = " .. tostring(#list))
    end
  end

  return mock, state
end

-- 1. Direct load safety without `hl` global (dofile & require compatibility).
do
  hl = nil
  local before_globals = {}
  for k in pairs(_G) do
    before_globals[k] = true
  end

  local preset = dofile(PRESET_PATH)
  assert(type(preset) == "table", "preset must return module table M")
  assert(type(preset.setup) == "function", "preset must expose M.setup")
  assert(type(preset.defaults) == "table", "preset must expose M.defaults")
  assert(type(preset.resolve_modifiers) == "function", "preset must expose M.resolve_modifiers")

  for k in pairs(_G) do
    assert(before_globals[k], "unexpected global leaked by preset module: " .. tostring(k))
  end

  local ok, err = pcall(preset.setup)
  assert(not ok and tostring(err):find("hl", 1, true), "setup without hl should fail clearly")

  -- Also verify require("karta-preset") works cleanly with zero side effects.
  local saved_path = package.path
  package.path = "examples/?.lua;" .. package.path
  package.loaded["karta-preset"] = nil
  local required_preset = require("karta-preset")
  package.loaded["karta-preset"] = nil
  package.path = saved_path
  assert(type(required_preset) == "table" and type(required_preset.setup) == "function")
  print("PASS: direct load safety (dofile & require) & zero global pollution")
end

-- 1b. Lazy plugin loading: setup() succeeds even before hl.plugin.karta exists,
-- skips plugin.karta.* config keys until loaded (avoiding unknown config key errors),
-- notifies cleanly if invoked while unloaded, and applies plugin options on reload.
do
  local mock, st = make_mock_hl("dwindle")
  local saved_karta = mock.plugin.karta
  mock.plugin.karta = nil
  hl = mock

  local preset = dofile(PRESET_PATH)
  preset.setup({ apply_config = true, column_default_width = "3" })
  assert(#st.config_calls == 1)
  assert(st.config_calls[1].general.layout == "karta")
  assert(st.config_calls[1].plugin == nil, "must omit plugin.karta config before plugin loads")

  -- Pressing a shortcut while plugin is unloaded should notify instead of throwing.
  local h_bind = st.bindings[normalize("SUPER + H")][1]
  h_bind.action()
  assert(#st.notifications == 1 and st.notifications[1].text:find("not loaded", 1, true))

  -- Simulate plugin loading later on hyprland.start / Pass 2 reload.
  mock.plugin.karta = saved_karta
  preset.setup({ apply_config = true, column_default_width = "3" })
  assert(#st.config_calls == 2)
  assert(st.config_calls[2].plugin.karta.column_default_width == "3")
  st.press("SUPER + H", "move_focus", "l")
  st.press("SUPER + I", "toggle_overview")
  print("PASS: lazy hl.plugin.karta lookup & unloaded-plugin safety")
end

-- 2. Default setup (hjkl, SUPER, nm, apply_config=true, numbered, tab/wheel, unbind conflicts).
do
  local mock, st = make_mock_hl("dwindle")
  hl = mock

  -- Seed stale conflicting bindings and an unrelated user binding.
  for _, mods in ipairs({ "SUPER", "SUPER + ALT", "SUPER + SHIFT", "SUPER + CTRL", "SUPER + CTRL + ALT" }) do
    for _, key in ipairs({ "H", "J", "K", "L", "N", "M", "comma", "period" }) do
      hl.bind(mods .. " + " .. key, function() error("stale binding") end)
    end
  end
  for number = 1, 10 do
    local code = "code:" .. tostring(number + 9)
    local digit = tostring(number % 10)
    hl.bind("SUPER + " .. digit, function() error("stale default digit") end)
    hl.bind("SUPER + SHIFT + " .. digit, function() error("stale default shift digit") end)
    hl.bind("SUPER + CTRL + " .. digit, function() error("stale default ctrl digit") end)
    hl.bind("SUPER + SHIFT + " .. code, function() error("stale shift move") end)
    hl.bind("SUPER + CTRL + " .. code, function() error("stale ctrl move") end)
  end
  local untouched = function() end
  hl.bind("SUPER + Y", untouched)

  local preset = dofile(PRESET_PATH)
  -- Call twice to verify idempotency.
  local res1 = preset.setup()
  local res2 = preset.setup()
  assert(res1.karta_active and res2.karta_active)
  st.assert_no_duplicates()

  -- Verify hl.config call with exact plugin options.
  assert(#st.config_calls == 2, "expected 2 config calls across 2 setup() invocations")
  local applied = st.config_calls[1]
  assert(applied.general.layout == "karta")
  assert(applied.plugin.karta.column_default_width == "2")
  assert(applied.plugin.karta.focus_wrap == 0)
  assert(applied.plugin.karta.karta_map == 1)

  for _, spec in ipairs({
    { "H", "N", "l" },
    { "J", "M", "d" },
    { "K", "comma", "u" },
    { "L", "period", "r" },
  }) do
    local nav, space, dir = spec[1], spec[2], spec[3]
    st.press("SUPER + " .. nav, "move_focus", dir)
    st.press("SUPER + ALT + " .. nav, "move_window", dir)
    st.press("SUPER + SHIFT + " .. nav, "swap_window", dir)
    st.press("SUPER + CTRL + " .. nav, "focus_monitor", dir)
    st.press("SUPER + CTRL + ALT + " .. nav, "move_window_to_monitor", dir)

    st.press("SUPER + " .. space, "switch_workspace", dir)
    st.press("SUPER + ALT + " .. space, "move_window_to_workspace", dir)
    st.assert_unbound("SUPER + SHIFT + " .. space)
    st.assert_unbound("SUPER + CTRL + " .. space)
    st.assert_unbound("SUPER + CTRL + ALT + " .. space)
  end

  st.press("SUPER + I", "toggle_overview")
  st.press("SUPER + ESCAPE", "cancel_overview")
  st.press("SUPER + F", "toggle_fullscreen")

  st.press("SUPER + tab", "switch_workspace", "r")
  st.press("SUPER + SHIFT + tab", "switch_workspace", "l")
  st.press("SUPER + mouse_down", "switch_workspace", "r")
  st.press("SUPER + mouse_up", "switch_workspace", "l")

  for number = 1, 10 do
    local code = "code:" .. tostring(number + 9)
    local digit = tostring(number % 10)
    st.press("SUPER + " .. code, "switch_workspace", tostring(number))
    st.assert_unbound("SUPER + " .. digit)
    st.assert_unbound("SUPER + SHIFT + " .. code)
    st.assert_unbound("SUPER + SHIFT + " .. digit)
    st.assert_unbound("SUPER + CTRL + " .. code)
    st.assert_unbound("SUPER + CTRL + " .. digit)
  end

  st.assert_unbound("SUPER + CTRL + S")
  st.assert_unbound("SUPER + CTRL + R")
  st.assert_unbound("SUPER + CTRL + SHIFT + R")
  assert(st.bindings[normalize("SUPER + Y")][1].action == untouched)
  print("PASS: default hjkl + SUPER preset")
end

-- 3. Arrows navigation + custom spaces + callable module shorthand.
do
  local mock, st = make_mock_hl("karta")
  hl = mock

  local preset = dofile(PRESET_PATH)
  preset({
    nav = "arrows",
    spaces = { left = "bracketleft", down = "minus", up = "equal", right = "bracketright" },
    column_default_width = "3",
    focus_wrap = 1,
    karta_map = 0,
  })
  st.assert_no_duplicates()

  local applied = st.config_calls[1]
  assert(applied.plugin.karta.column_default_width == "3")
  assert(applied.plugin.karta.focus_wrap == 1)
  assert(applied.plugin.karta.karta_map == 0)

  for _, spec in ipairs({
    { "LEFT", "bracketleft", "l" },
    { "DOWN", "minus", "d" },
    { "UP", "equal", "u" },
    { "RIGHT", "bracketright", "r" },
  }) do
    local nav, space, dir = spec[1], spec[2], spec[3]
    st.press("SUPER + " .. nav, "move_focus", dir)
    st.press("SUPER + ALT + " .. nav, "move_window", dir)
    st.press("SUPER + SHIFT + " .. nav, "swap_window", dir)
    st.press("SUPER + CTRL + " .. nav, "focus_monitor", dir)
    st.press("SUPER + CTRL + ALT + " .. nav, "move_window_to_monitor", dir)
    st.press("SUPER + " .. space, "switch_workspace", dir)
    st.press("SUPER + ALT + " .. space, "move_window_to_workspace", dir)
  end

  st.assert_unbound("SUPER + H")
  st.assert_unbound("SUPER + N")
  print("PASS: arrows nav & custom spaces")
end

-- 4. Custom mod: CTRL + ALT (nested sandbox) and ALT (single modifier).
do
  local mock, st = make_mock_hl("karta")
  hl = mock

  local preset = dofile(PRESET_PATH)
  local res = preset.setup({ mod = "CTRL + ALT", nav = "hjkl", enable_session_binds = true })
  st.assert_no_duplicates()
  assert(res.modifiers.base == "CTRL + ALT")
  assert(res.modifiers.move == "CTRL + ALT + SHIFT")
  assert(res.modifiers.swap == "ALT + SHIFT")
  assert(res.modifiers.monitor == "CTRL + ALT + SUPER")
  assert(res.modifiers.monitor_move == "CTRL + ALT + SUPER + SHIFT")

  for _, spec in ipairs({ { "H", "N", "l" }, { "J", "M", "d" }, { "K", "comma", "u" }, { "L", "period", "r" } }) do
    local nav, space, dir = spec[1], spec[2], spec[3]
    st.press("CTRL + ALT + " .. nav, "move_focus", dir)
    st.press("CTRL + ALT + SHIFT + " .. nav, "move_window", dir)
    st.press("ALT + SHIFT + " .. nav, "swap_window", dir)
    st.press("CTRL + ALT + SUPER + " .. nav, "focus_monitor", dir)
    st.press("CTRL + ALT + SUPER + SHIFT + " .. nav, "move_window_to_monitor", dir)
    st.press("CTRL + ALT + " .. space, "switch_workspace", dir)
    st.press("CTRL + ALT + SHIFT + " .. space, "move_window_to_workspace", dir)
  end

  st.press("CTRL + ALT + I", "toggle_overview")
  st.press("CTRL + ALT + ESCAPE", "cancel_overview")
  st.press("CTRL + ALT + F", "toggle_fullscreen")
  st.press("CTRL + ALT + tab", "switch_workspace", "r")
  st.press("CTRL + ALT + SHIFT + tab", "switch_workspace", "l")
  st.press("CTRL + ALT + mouse_down", "switch_workspace", "r")
  st.press("CTRL + ALT + mouse_up", "switch_workspace", "l")
  for number = 1, 10 do
    st.press("CTRL + ALT + code:" .. tostring(number + 9), "switch_workspace", tostring(number))
  end
  st.press("CTRL + ALT + S", "exec_cmd", "karta-session save --notify")
  st.press("CTRL + ALT + R", "exec_cmd", "karta-session restore")
  st.press("CTRL + ALT + SHIFT + R", "exec_cmd", "karta-session prompt --ui auto --force")

  -- Also test single ALT mod has zero collisions.
  local mock2, st2 = make_mock_hl("karta")
  hl = mock2
  preset.setup({ mod = "ALT", nav = "arrows" })
  st2.assert_no_duplicates()
  st2.press("ALT + LEFT", "move_focus", "l")
  st2.press("ALT + SHIFT + LEFT", "move_window", "l")
  st2.press("ALT + SUPER + LEFT", "swap_window", "l")
  st2.press("ALT + CTRL + LEFT", "focus_monitor", "l")
  st2.press("ALT + CTRL + SHIFT + LEFT", "move_window_to_monitor", "l")
  st2.press("ALT + code:10", "switch_workspace", "1")
  print("PASS: custom mod (CTRL + ALT & ALT) collision-free mapping")
end

-- 5. layout_guard in karta vs master vs dwindle (clean hl.dsp.* defaults, zero personal scripts).
do
  local mock, st = make_mock_hl("karta")
  hl = mock
  local preset = dofile(PRESET_PATH)

  for _, mode in ipairs({ "karta", "master", "dwindle", "karta" }) do
    st.layout = mode
    st.config_calls = {}
    local res = preset.setup({ layout_guard = true, enable_session_binds = true })
    st.assert_no_duplicates()

    if mode == "karta" then
      assert(res.karta_active == true)
      assert(#st.config_calls == 1, "expected config applied when layout_guard sees karta")
      for _, spec in ipairs({ { "H", "N", "l" }, { "J", "M", "d" }, { "K", "comma", "u" }, { "L", "period", "r" } }) do
        st.press("SUPER + " .. spec[1], "move_focus", spec[3])
        st.press("SUPER + ALT + " .. spec[1], "move_window", spec[3])
        st.press("SUPER + SHIFT + " .. spec[1], "swap_window", spec[3])
        st.press("SUPER + CTRL + " .. spec[1], "focus_monitor", spec[3])
        st.press("SUPER + CTRL + ALT + " .. spec[1], "move_window_to_monitor", spec[3])
        st.press("SUPER + " .. spec[2], "switch_workspace", spec[3])
        st.press("SUPER + ALT + " .. spec[2], "move_window_to_workspace", spec[3])
      end
      st.press("SUPER + I", "toggle_overview")
      st.press("SUPER + ESCAPE", "cancel_overview")
      st.press("SUPER + F", "toggle_fullscreen")
      st.press("SUPER + CTRL + S", "exec_cmd", "karta-session save --notify")
    else
      assert(res.karta_active == false)
      assert(#st.config_calls == 0, "layout_guard must NOT overwrite non-karta general.layout")
      assert(st.layout == mode, "layout must remain " .. mode)

      for _, spec in ipairs({ { "H", "left" }, { "J", "down" }, { "K", "up" }, { "L", "right" } }) do
        assert(st.press("SUPER + " .. spec[1], "focus").direction == spec[2])
        assert(st.press("SUPER + ALT + " .. spec[1], "swap").direction == spec[2])
        assert(st.press("SUPER + CTRL + " .. spec[1], "move").direction == spec[2])
        st.assert_unbound("SUPER + SHIFT + " .. spec[1])
        st.assert_unbound("SUPER + CTRL + ALT + " .. spec[1])
      end

      st.assert_unbound("SUPER + N")
      st.assert_unbound("SUPER + M")
      assert(st.press("SUPER + comma", "focus").workspace == "e-1")
      assert(st.press("SUPER + period", "focus").workspace == "e+1")
      for _, space in ipairs({ "N", "M", "comma", "period" }) do
        st.assert_unbound("SUPER + ALT + " .. space)
      end

      st.assert_unbound("SUPER + I")
      st.assert_unbound("SUPER + ESCAPE")
      local fs = st.press("SUPER + F", "fullscreen")
      assert(fs.internal == 2 and fs.client == 0 and fs.action == "toggle")

      assert(st.press("SUPER + tab", "focus").workspace == "m+1")
      assert(st.press("SUPER + SHIFT + tab", "focus").workspace == "m-1")
      assert(st.press("SUPER + mouse_down", "focus").workspace == "e+1")
      assert(st.press("SUPER + mouse_up", "focus").workspace == "e-1")

      for number = 1, 10 do
        local code = "code:" .. tostring(number + 9)
        local target = tostring(number)
        assert(st.press("SUPER + " .. code, "focus").workspace == target)
        local s_move = st.press("SUPER + SHIFT + " .. code, "move")
        assert(s_move.workspace == target and s_move.follow == true)
        local c_move = st.press("SUPER + CTRL + " .. code, "move")
        assert(c_move.workspace == target and c_move.follow == false)
      end

      st.assert_unbound("SUPER + CTRL + S")
      st.assert_unbound("SUPER + CTRL + R")
      st.assert_unbound("SUPER + CTRL + SHIFT + R")

      -- Ensure zero exec dispatchers were installed in fallback mode.
      for norm, list in pairs(st.bindings) do
        local action = list[1].action
        if type(action) == "table" then
          assert(action.name ~= "exec", norm .. ": fallback must not bind personal exec scripts")
        end
      end
    end
  end
  print("PASS: layout_guard across karta / master / dwindle")
end

-- 6. enable_session_binds with custom session_bin (including spaces).
do
  local mock, st = make_mock_hl("karta")
  hl = mock
  local preset = dofile(PRESET_PATH)

  preset.setup({
    enable_session_binds = true,
    session_bin = "/usr/bin/karta-session",
  })
  st.press("SUPER + CTRL + S", "exec_cmd", "/usr/bin/karta-session save --notify")
  st.press("SUPER + CTRL + R", "exec_cmd", "/usr/bin/karta-session restore")
  st.press("SUPER + CTRL + SHIFT + R", "exec_cmd", "/usr/bin/karta-session prompt --ui auto --force")

  preset.setup({
    enable_session_binds = true,
    session_bin = "/opt/my karta/karta-session",
    session_prompt_ui = "fuzzel",
  })
  st.press("SUPER + CTRL + S", "exec_cmd", "'/opt/my karta/karta-session' save --notify")
  st.press("SUPER + CTRL + SHIFT + R", "exec_cmd", "'/opt/my karta/karta-session' prompt --ui fuzzel --force")
  print("PASS: enable_session_binds & custom session_bin")
end

-- 7. apply_config = false, disabled feature toggles, and unbind_conflicts = false.
do
  local mock, st = make_mock_hl("karta")
  hl = mock
  local preset = dofile(PRESET_PATH)

  preset.setup({
    apply_config = false,
    enable_numbered_workspaces = false,
    enable_tab_and_wheel = false,
    unbind_conflicts = false,
  })
  assert(#st.config_calls == 0, "apply_config = false must not call hl.config")
  assert(#st.unbind_calls == 0, "unbind_conflicts = false must not call hl.unbind")
  st.assert_unbound("SUPER + tab")
  st.assert_unbound("SUPER + mouse_down")
  st.assert_unbound("SUPER + code:10")
  st.press("SUPER + H", "move_focus", "l")
  st.press("SUPER + I", "toggle_overview")
  print("PASS: apply_config=false, feature toggles, unbind_conflicts=false")
end

-- 8. Invalid options produce clear errors.
do
  local mock = make_mock_hl("karta")
  hl = mock
  local preset = dofile(PRESET_PATH)

  assert(not pcall(preset.setup, { nav = "wasd" }), "invalid nav must fail")
  assert(not pcall(preset.setup, { spaces = "invalid" }), "invalid spaces must fail")
  assert(not pcall(preset.setup, { spaces = { left = "A" } }), "incomplete spaces table must fail")
  assert(not pcall(preset.setup, { mod = "" }), "empty mod must fail")
  assert(not pcall(preset.setup, { focus_wrap = 2 }), "out-of-range focus_wrap must fail")
  print("PASS: option validation")
end

-- 9. Static source audit: zero personal script paths or legacy Hyprlang dispatchers.
do
  local f = assert(io.open(PRESET_PATH, "r"))
  local src = f:read("*a")
  f:close()

  local forbidden = {
    "KeyBinds.sh",
    "Hyprsunset.sh",
    "ChangeLayout.sh",
    ".config/hypr/scripts/",
    "karta:movefocus",
    "karta:toggleoverview",
    "/home/",
  }
  for _, needle in ipairs(forbidden) do
    assert(not src:find(needle, 1, true), "forbidden personal/legacy reference in preset: " .. needle)
  end
  print("PASS: zero personal script paths or legacy dispatchers")
end

print("ALL KARTA PRESET TESTS PASSED")
