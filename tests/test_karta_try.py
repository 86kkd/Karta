#!/usr/bin/env python3
"""Unit tests for scripts/karta-try (no live Hyprland compositor required)."""

from __future__ import annotations

import json
import os
from pathlib import Path
import stat
import subprocess
import tempfile
import unittest


REPO_ROOT = Path(__file__).resolve().parents[1]
SCRIPT_PATH = REPO_ROOT / "scripts" / "karta-try"


LUA_HARNESS = r"""
local target_path = assert(arg[1], "missing lua config path")
local expected_mod = arg[2] or "CTRL + ALT"
local expected_nav = arg[3] or "hjkl"
local expected_monitors = arg[4] or "single"
local expected_tour = (arg[5] or "1") == "1"

local function normalize(key)
  local parts = {}
  for p in tostring(key):upper():gmatch("[^+]+") do
    parts[#parts + 1] = p:match("^%s*(.-)%s*$")
  end
  local last = table.remove(parts) or ""
  table.sort(parts)
  return table.concat(parts, "+") .. ":" .. last
end

local function dispatcher(name)
  return function(args)
    return { name = name, args = args }
  end
end

local state = {
  loaded_plugins = {},
  monitors = {},
  configs = {},
  window_rules = {},
  curves = {},
  animations = {},
  bindings = {},
  events = {},
  calls = {},
  execs = {},
  layout = "dwindle",
}

hl = {
  plugin = {
    load = function(path)
      state.loaded_plugins[#state.loaded_plugins + 1] = path
    end,
    karta = setmetatable({}, {
      __index = function(_, name)
        return function(arg_val)
          state.calls[#state.calls + 1] = { name = name, args = arg_val }
        end
      end,
    }),
  },
  monitor = function(tbl)
    state.monitors[#state.monitors + 1] = tbl
  end,
  config = function(tbl)
    state.configs[#state.configs + 1] = tbl
    if tbl and tbl.general and tbl.general.layout then
      state.layout = tbl.general.layout
    end
  end,
  window_rule = function(spec)
    state.window_rules[#state.window_rules + 1] = spec
  end,
  get_config = function(key)
    if key == "general.layout" then
      return state.layout
    end
    return nil
  end,
  curve = function(name, spec)
    state.curves[#state.curves + 1] = { name = name, spec = spec }
  end,
  animation = function(spec)
    state.animations[#state.animations + 1] = spec
  end,
  unbind = function(key)
    state.bindings[normalize(key)] = nil
  end,
  bind = function(key, action, opts)
    local norm = normalize(key)
    state.bindings[norm] = state.bindings[norm] or {}
    table.insert(state.bindings[norm], { raw = key, action = action, opts = opts })
  end,
  on = function(event, fn)
    state.events[event] = state.events[event] or {}
    table.insert(state.events[event], fn)
  end,
  exec_cmd = function(cmd)
    state.execs[#state.execs + 1] = cmd
  end,
  dispatch = function(action)
    state.calls[#state.calls + 1] = action
  end,
  dsp = {
    exit = dispatcher("exit"),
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
}

-- 1. Syntax check + execute generated config
local chunk, load_err = loadfile(target_path)
assert(chunk, "Lua parse error: " .. tostring(load_err))
chunk()

-- 2. Verify plugin loaded and Karta layout configured
assert(#state.loaded_plugins == 1, "expected exactly 1 hl.plugin.load call")
assert(state.layout == "karta", "expected general.layout = 'karta'")
assert(#state.configs >= 1, "expected hl.config to be called")
assert(state.configs[1].general.col ~= nil and state.configs[1].general.col.active_border ~= nil, "expected dark-aurora active border")
assert(state.configs[1].plugin.karta.column_default_width == "2", "expected karta plugin config")
assert(#state.curves >= 1 and #state.animations >= 1, "expected animation curves & leaves")
for _, anim in ipairs(state.animations) do
  assert(type(anim.enabled) == "boolean", "animation.enabled must be boolean")
end
local has_suppress_max = false
for _, rule in ipairs(state.window_rules) do
  if rule.suppress_event == "maximize" then
    has_suppress_max = true
  end
end
assert(has_suppress_max, "expected suppress-maximize-events window rule")

-- 3. Verify monitor definitions
local by_output = {}
for _, mon in ipairs(state.monitors) do
  by_output[mon.output] = mon
end
assert(by_output["WAYLAND-1"] ~= nil, "expected WAYLAND-1 monitor")
assert(by_output[""] ~= nil, "expected fallback monitor rule")

local function parse_mode(mode)
  local w, h = tostring(mode):match("^(%d+)x(%d+)")
  return tonumber(w), tonumber(h)
end

if expected_monitors == "dual" then
  assert(by_output["WAYLAND-2"] ~= nil, "dual mode must define WAYLAND-2")
  local lw, lh = parse_mode(by_output["WAYLAND-1"].mode)
  local pw, ph = parse_mode(by_output["WAYLAND-2"].mode)
  assert(lw > lh, "WAYLAND-1 must be landscape (auto row)")
  assert(ph > pw, "WAYLAND-2 must be portrait (auto col)")
else
  assert(by_output["WAYLAND-2"] == nil, "single mode must not define WAYLAND-2")
end

-- 4. Ensure no duplicate bindings
for norm, list in pairs(state.bindings) do
  assert(#list == 1, norm .. ": duplicate binding count = " .. tostring(#list))
end

local function press(key)
  local norm = normalize(key)
  local list = state.bindings[norm]
  assert(list and #list == 1, key .. ": missing or duplicate binding")
  state.calls = {}
  state.execs = {}
  local action = list[1].action
  if type(action) == "function" then
    action()
  else
    hl.dispatch(action)
  end
end

-- 5. Exercise core bindings (nav, stack move, swap, 2D karta, overview, fullscreen, terminal, exit)
local left_key = expected_nav == "arrows" and "LEFT" or "H"
local move_mod = expected_mod == "CTRL + ALT" and "CTRL + ALT + SHIFT"
  or (expected_mod == "ALT" and "ALT + SHIFT" or "SUPER + ALT")
local swap_mod = expected_mod == "CTRL + ALT" and "ALT + SHIFT"
  or (expected_mod == "ALT" and "ALT + SUPER" or "SUPER + SHIFT")

press(expected_mod .. " + " .. left_key)
assert(#state.calls == 1 and state.calls[1].name == "move_focus" and state.calls[1].args == "l")

if expected_nav == "hjkl" then
  -- Arrow keys must also work as aliases alongside HJKL.
  press(expected_mod .. " + LEFT")
  assert(#state.calls == 1 and state.calls[1].name == "move_focus" and state.calls[1].args == "l")
  press(expected_mod .. " + RIGHT")
  assert(#state.calls == 1 and state.calls[1].name == "move_focus" and state.calls[1].args == "r")
  press(move_mod .. " + LEFT")
  assert(#state.calls == 1 and state.calls[1].name == "move_window" and state.calls[1].args == "l")
end

press(move_mod .. " + " .. left_key)
assert(#state.calls == 1 and state.calls[1].name == "move_window" and state.calls[1].args == "l")

press(swap_mod .. " + " .. left_key)
assert(#state.calls == 1 and state.calls[1].name == "swap_window" and state.calls[1].args == "l")

press(expected_mod .. " + period")
assert(#state.calls == 1 and state.calls[1].name == "switch_workspace" and state.calls[1].args == "r")

press(expected_mod .. " + I")
assert(#state.calls == 1 and state.calls[1].name == "toggle_overview")

press(expected_mod .. " + ESCAPE")
assert(#state.calls == 1 and state.calls[1].name == "cancel_overview")

press(expected_mod .. " + F")
assert(#state.calls == 1 and state.calls[1].name == "toggle_fullscreen")

press(expected_mod .. " + RETURN")
assert(#state.execs == 1 and #state.execs[1] > 0, "MOD + RETURN must exec terminal")
local term_cmd = state.execs[1]

press(expected_mod .. " + SHIFT + Q")
assert(#state.calls == 1 and state.calls[1].name == "exit", "MOD + SHIFT + Q must exit sandbox")

-- 6. Invoke hyprland.start handlers and capture startup exec commands
state.execs = {}
if state.events["hyprland.start"] then
  for _, fn in ipairs(state.events["hyprland.start"]) do
    fn()
  end
end

if expected_tour then
  local expected_min = expected_monitors == "dual" and 5 or 4
  assert(#state.execs >= expected_min, "expected tour startup execs >= " .. expected_min .. ", got " .. #state.execs)
else
  if expected_monitors == "dual" then
    assert(#state.execs == 1 and state.execs[1]:find("output create wayland", 1, true), "dual + --no-tour should only create wayland output")
  else
    assert(#state.execs == 0, "single + --no-tour must not launch demo windows")
  end
end

-- Emit compact JSON summary for Python assertions
local function esc(s)
  return tostring(s):gsub("\\", "\\\\"):gsub('"', '\\"'):gsub("\n", "\\n")
end
local exec_parts = {}
for i, cmd in ipairs(state.execs) do
  exec_parts[i] = '"' .. esc(cmd) .. '"'
end
io.write('{"plugin":"' .. esc(state.loaded_plugins[1]) .. '","term":"' .. esc(term_cmd) .. '","startup_count":' .. tostring(#state.execs) .. ',"startup_execs":[' .. table.concat(exec_parts, ",") .. ']}\n')
"""


class KartaTryTests(unittest.TestCase):
    def run_cli(
        self,
        args: list[str],
        *,
        env: dict[str, str] | None = None,
        cwd: Path | None = None,
    ) -> subprocess.CompletedProcess[str]:
        run_env = os.environ.copy() if env is None else env.copy()
        return subprocess.run(
            [str(SCRIPT_PATH), *args],
            cwd=str(cwd or REPO_ROOT),
            env=run_env,
            text=True,
            capture_output=True,
            check=False,
        )

    def validate_dumped_lua(
        self,
        lua_source: str,
        *,
        expected_mod: str,
        expected_nav: str,
        expected_monitors: str,
        expected_tour: bool,
    ) -> dict[str, object]:
        # Static sanity checks: no legacy Hyprlang dispatchers or personal scripts.
        for forbidden in ("karta:movefocus", "karta:toggleoverview", "KeyBinds.sh", "Hyprsunset.sh"):
            self.assertNotIn(forbidden, lua_source)

        with tempfile.TemporaryDirectory(prefix="karta-try-test-") as tmp:
            tmp_path = Path(tmp)
            cfg_file = tmp_path / "generated.lua"
            harness_file = tmp_path / "harness.lua"
            cfg_file.write_text(lua_source, encoding="utf-8")
            harness_file.write_text(LUA_HARNESS, encoding="utf-8")

            proc = subprocess.run(
                [
                    "lua5.4",
                    str(harness_file),
                    str(cfg_file),
                    expected_mod,
                    expected_nav,
                    expected_monitors,
                    "1" if expected_tour else "0",
                ],
                cwd=str(REPO_ROOT),
                text=True,
                capture_output=True,
                check=False,
            )
            self.assertEqual(
                proc.returncode,
                0,
                f"Lua harness failed:\nSTDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}\nLUA:\n{lua_source}",
            )
            return json.loads(proc.stdout.strip())

    def test_executable_and_bash_syntax(self) -> None:
        mode = SCRIPT_PATH.stat().st_mode
        self.assertTrue(bool(mode & stat.S_IXUSR), "scripts/karta-try must be executable")
        proc = subprocess.run(
            ["bash", "-n", str(SCRIPT_PATH)],
            text=True,
            capture_output=True,
            check=False,
        )
        self.assertEqual(proc.returncode, 0, proc.stderr)

    def test_help_lists_all_cli_options(self) -> None:
        for flag in ("-h", "--help"):
            res = self.run_cli([flag])
            self.assertEqual(res.returncode, 0, res.stderr)
            for opt in (
                "--plugin",
                "--build",
                "--monitors",
                "--nav",
                "--mod",
                "--terminal",
                "--size",
                "--no-tour",
                "--dump-config",
                "--help",
            ):
                self.assertIn(opt, res.stdout)

    def test_invalid_arguments_fail_cleanly(self) -> None:
        bad_cases = [
            ["--monitors", "triple"],
            ["--nav", "wasd"],
            ["--mod", "HYPER"],
            ["--terminal", "xterm"],
            ["--size", "not-a-size"],
            ["--size", "100x100"],
            ["--unknown-flag"],
            ["--plugin"],
        ]
        for argv in bad_cases:
            with self.subTest(argv=argv):
                res = self.run_cli(argv)
                self.assertNotEqual(res.returncode, 0)
                self.assertIn("error:", res.stderr)

    def test_dump_config_matrix_parses_and_executes_against_mock_hl(self) -> None:
        combos = [
            ("single", "hjkl", "CTRL_ALT", "CTRL + ALT", "1440x900", True, "kitty"),
            ("dual", "hjkl", "CTRL_ALT", "CTRL + ALT", "1440x900", True, "kitty"),
            ("single", "hjkl", "ALT", "ALT", "1440x900", True, "kitty"),
            ("dual", "arrows", "ALT", "ALT", "1440x900", True, "foot"),
            ("single", "arrows", "SUPER", "SUPER", "1280x800", True, "alacritty"),
            ("dual", "arrows", "SUPER", "SUPER", "1600x900", True, "foot"),
            ("single", "hjkl", "CTRL_ALT", "CTRL + ALT", "1440x900", False, "ghostty"),
            ("dual", "arrows", "CTRL_ALT", "CTRL + ALT", "1440x900", False, "kitty"),
        ]
        for monitors, nav, mod_arg, mod_lua, size, tour, term in combos:
            with self.subTest(
                monitors=monitors, nav=nav, mod=mod_arg, size=size, tour=tour, term=term
            ):
                argv = [
                    "--dump-config",
                    "--monitors", monitors,
                    "--nav", nav,
                    "--mod", mod_arg,
                    "--size", size,
                    "--terminal", term,
                    "--plugin", "/opt/karta/karta.so",
                ]
                if not tour:
                    argv.append("--no-tour")

                res = self.run_cli(argv)
                self.assertEqual(res.returncode, 0, res.stderr)
                summary = self.validate_dumped_lua(
                    res.stdout,
                    expected_mod=mod_lua,
                    expected_nav=nav,
                    expected_monitors=monitors,
                    expected_tour=tour,
                )
                self.assertEqual(summary["plugin"], "/opt/karta/karta.so")
                self.assertEqual(summary["term"], term)
                # Verify every emitted startup command is syntactically valid POSIX sh.
                for cmd in summary["startup_execs"]:
                    sh_check = subprocess.run(
                        ["sh", "-n", "-c", cmd],
                        text=True,
                        capture_output=True,
                        check=False,
                    )
                    self.assertEqual(sh_check.returncode, 0, f"bad shell syntax in {cmd!r}: {sh_check.stderr}")

    def test_dump_config_standalone_fallback_when_preset_missing(self) -> None:
        # Run from a temp copy of scripts/karta-try outside the repo so preset auto-detect misses
        # and verify the inline fallback Lua still parses and executes cleanly.
        with tempfile.TemporaryDirectory(prefix="karta-try-standalone-") as tmp:
            tmp_path = Path(tmp)
            standalone = tmp_path / "karta-try"
            standalone.write_text(SCRIPT_PATH.read_text(encoding="utf-8"), encoding="utf-8")
            standalone.chmod(0o755)

            env = os.environ.copy()
            env.pop("KARTA_PRESET", None)
            env.pop("KARTA_PLUGIN", None)
            proc = subprocess.run(
                [
                    str(standalone),
                    "--dump-config",
                    "--monitors", "dual",
                    "--nav", "arrows",
                    "--mod", "CTRL_ALT",
                    "--terminal", "kitty",
                ],
                cwd=str(tmp_path),
                env=env,
                text=True,
                capture_output=True,
                check=False,
            )
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.validate_dumped_lua(
                proc.stdout,
                expected_mod="CTRL + ALT",
                expected_nav="arrows",
                expected_monitors="dual",
                expected_tour=True,
            )

    def test_home_hypr_config_never_created_or_modified(self) -> None:
        with tempfile.TemporaryDirectory(prefix="karta-try-home-") as tmp:
            fake_home = Path(tmp) / "home"
            fake_home.mkdir()
            env = os.environ.copy()
            env["HOME"] = str(fake_home)
            env["XDG_CONFIG_HOME"] = str(fake_home / ".config")

            # Case 1: ~/.config/hypr does not exist -> must remain absent.
            for argv in (
                ["--help"],
                ["--dump-config"],
                ["--dump-config", "--monitors", "dual", "--nav", "arrows", "--mod", "SUPER"],
            ):
                res = self.run_cli(argv, env=env)
                self.assertEqual(res.returncode, 0, res.stderr)
                self.assertFalse(
                    (fake_home / ".config" / "hypr").exists(),
                    f"~/.config/hypr must never be created by {argv}",
                )

            # Case 2: pre-existing ~/.config/hypr/hyprland.lua -> must remain untouched.
            hypr_dir = fake_home / ".config" / "hypr"
            hypr_dir.mkdir(parents=True)
            user_cfg = hypr_dir / "hyprland.lua"
            sentinel = "-- user personal hyprland config sentinel\n"
            user_cfg.write_text(sentinel, encoding="utf-8")
            before_stat = user_cfg.stat()

            res = self.run_cli(
                ["--dump-config", "--monitors", "dual", "--mod", "CTRL_ALT"],
                env=env,
            )
            self.assertEqual(res.returncode, 0, res.stderr)
            self.assertEqual(user_cfg.read_text(encoding="utf-8"), sentinel)
            self.assertEqual(user_cfg.stat().st_mtime_ns, before_stat.st_mtime_ns)
            self.assertEqual(list(hypr_dir.iterdir()), [user_cfg])

    def test_missing_plugin_errors_helpfully_without_dump(self) -> None:
        with tempfile.TemporaryDirectory(prefix="karta-try-noplugin-") as tmp:
            tmp_path = Path(tmp)
            standalone = tmp_path / "karta-try"
            standalone.write_text(SCRIPT_PATH.read_text(encoding="utf-8"), encoding="utf-8")
            standalone.chmod(0o755)
            env = os.environ.copy()
            env.pop("KARTA_PLUGIN", None)

            proc = subprocess.run(
                [str(standalone), "--plugin", str(tmp_path / "nonexistent.so"), "--terminal", "kitty"],
                cwd=str(tmp_path),
                env=env,
                text=True,
                capture_output=True,
                check=False,
            )
            self.assertNotEqual(proc.returncode, 0)
            self.assertIn("plugin not found", proc.stderr)

    def test_live_sandbox_generates_valid_assets_and_cleans_up_on_exit(self) -> None:
        with tempfile.TemporaryDirectory(prefix="karta-try-live-") as tmp:
            tmp_path = Path(tmp)
            fake_bin = tmp_path / "bin"
            fake_home = tmp_path / "home"
            fake_bin.mkdir()
            fake_home.mkdir()
            fake_plugin = tmp_path / "karta.so"
            fake_plugin.write_bytes(b"fake-so")
            report_file = tmp_path / "live-report.json"

            # Fake terminal binary in PATH so terminal detection succeeds deterministically.
            fake_kitty = fake_bin / "kitty"
            fake_kitty.write_text("#!/usr/bin/env bash\nexit 0\n", encoding="utf-8")
            fake_kitty.chmod(0o755)

            # Fake start-hyprland that inspects the live sandbox run_dir before exiting.
            harness_path = tmp_path / "harness.lua"
            harness_path.write_text(LUA_HARNESS, encoding="utf-8")

            fake_hypr = fake_bin / "start-hyprland"
            fake_hypr.write_text(
                """#!/usr/bin/env python3
import json, os, pathlib, subprocess, sys

# Expected args: ["--", "-c", "<config_path>"]
assert "-c" in sys.argv, f"missing -c in {sys.argv}"
cfg = pathlib.Path(sys.argv[sys.argv.index("-c") + 1])
run_dir = cfg.parent
assert cfg.is_file(), f"missing config {cfg}"
assert "HYPRLAND_INSTANCE_SIGNATURE" not in os.environ, "must unset HYPRLAND_INSTANCE_SIGNATURE"

# Validate every generated shell script with bash -n.
scripts = ["tour-guide.sh", "demo-card-2.sh", "demo-card-3.sh", "demo-card-4.sh", "start-tour.sh"]
for name in scripts:
    p = run_dir / name
    assert p.is_file(), f"missing sandbox script {name}"
    subprocess.run(["bash", "-n", str(p)], check=True)

# Render tour-guide.sh (feeding 'q' to exit immediately) and verify the 5 quick actions appear.
guide_out = subprocess.run(
    ["bash", str(run_dir / "tour-guide.sh")],
    input="q",
    text=True,
    capture_output=True,
    check=True,
).stdout
for marker in ("Scroll", "Stack 3", "Expand", "2D", "Overview", "Ctrl+Alt"):
    assert marker in guide_out, f"missing {marker!r} in tour guide output"

# Verify kitty.conf disables remember_window_size so kitty never starts maximized.
kitty_conf = (run_dir / "kitty.conf").read_text(encoding="utf-8")
assert "remember_window_size no" in kitty_conf, "kitty.conf must set remember_window_size no"

# Verify start-tour.sh waits for all 4 demo windows before focusing Karta Guided Tour.
start_tour = (run_dir / "start-tour.sh").read_text(encoding="utf-8")
for title_marker in (
    "Karta Guided Tour",
    "Karta Demo · Card 2",
    "Karta Demo · Card 3",
    "Karta Demo · Card 4",
):
    assert f'wait_for_window "{title_marker}"' in start_tour, (
        f"start-tour.sh must wait for {title_marker!r} to avoid initial focus race"
    )

# Validate generated live hyprland.lua syntax and execution against mock hl.
lua_text = cfg.read_text(encoding="utf-8")
lua_env = dict(os.environ, KARTA_CFG=str(cfg))
subprocess.run(
    ["lua5.4", "-e", "assert(loadfile(os.getenv('KARTA_CFG')))"],
    env=lua_env,
    check=True,
)
subprocess.run(
    [
        "lua5.4",
        "-e",
        (
            "local loaded, bound, started, wrules = {}, {}, {}, {} "
            "hl = { "
            "  plugin = { load = function(p) loaded[#loaded+1]=p end, karta = setmetatable({}, {__index=function() return function() end end}) }, "
            "  monitor = function() end, config = function() end, window_rule = function(r) wrules[#wrules+1]=r end, curve = function() end, animation = function() end, "
            "  unbind = function() end, bind = function(k, fn) bound[k]=fn end, "
            "  on = function(ev, fn) if ev=='hyprland.start' then started[#started+1]=fn end end, "
            "  exec_cmd = function(c) started.last_cmd = c end, dispatch = function() end, "
            "  dsp = { exit = function() return {} end }, "
            "} "
            "assert(loadfile(os.getenv('KARTA_CFG')))() "
            "assert(#loaded == 1 and #started == 1 and #wrules >= 1) "
            "started[1]() "
            "assert(started.last_cmd and started.last_cmd:find('start-tour.sh', 1, true))"
        ),
    ],
    env=lua_env,
    check=True,
)
pathlib.Path(__REPORT_FILE__).write_text(
    json.dumps({"run_dir": str(run_dir), "config": str(cfg), "has_start_tour": "start-tour.sh" in lua_text}),
    encoding="utf-8",
)
""".replace("__REPORT_FILE__", repr(str(report_file))),
                encoding="utf-8",
            )
            fake_hypr.chmod(0o755)

            env = os.environ.copy()
            env["PATH"] = f"{fake_bin}:{env.get('PATH', '')}"
            env["HOME"] = str(fake_home)
            env["XDG_CONFIG_HOME"] = str(fake_home / ".config")
            env.pop("HYPRLAND_INSTANCE_SIGNATURE", None)

            res = self.run_cli(
                [
                    "--plugin", str(fake_plugin),
                    "--monitors", "dual",
                    "--nav", "hjkl",
                    "--mod", "CTRL_ALT",
                    "--terminal", "kitty",
                ],
                env=env,
            )
            self.assertEqual(res.returncode, 0, f"STDOUT:\n{res.stdout}\nSTDERR:\n{res.stderr}")
            self.assertIn("CTRL + ALT", res.stdout)
            self.assertIn("~/.config/hypr/ is untouched", res.stdout)

            report = json.loads(report_file.read_text(encoding="utf-8"))
            self.assertTrue(report["has_start_tour"])
            # Runtime mktemp directory must have been cleaned up by trap on exit!
            self.assertFalse(
                Path(report["run_dir"]).exists(),
                f"mktemp run_dir {report['run_dir']} was not cleaned up on exit",
            )
            self.assertFalse((fake_home / ".config" / "hypr").exists())

    def test_real_hyprland_verify_config_when_available(self) -> None:
        import shutil

        if not shutil.which("Hyprland"):
            self.skipTest("Hyprland binary not installed in test environment")

        cases = [
            ["--dump-config", "--monitors", "single", "--nav", "hjkl", "--mod", "CTRL_ALT"],
            ["--dump-config", "--monitors", "dual", "--nav", "arrows", "--mod", "SUPER"],
            ["--dump-config", "--monitors", "single", "--nav", "hjkl", "--mod", "ALT"],
        ]
        with tempfile.TemporaryDirectory(prefix="karta-hv-") as tmp:
            tmp_path = Path(tmp)
            xdg = tmp_path / "x"
            xdg.mkdir(mode=0o700)
            env = os.environ.copy()
            env["XDG_RUNTIME_DIR"] = str(xdg)
            env.pop("HYPRLAND_INSTANCE_SIGNATURE", None)

            for idx, argv in enumerate(cases):
                with self.subTest(argv=argv):
                    dumped = self.run_cli(argv)
                    self.assertEqual(dumped.returncode, 0, dumped.stderr)
                    cfg = tmp_path / f"case_{idx}.lua"
                    cfg.write_text(dumped.stdout, encoding="utf-8")
                    res = subprocess.run(
                        ["Hyprland", "--verify-config", "-c", str(cfg)],
                        env=env,
                        text=True,
                        capture_output=True,
                        check=False,
                    )
                    self.assertEqual(
                        res.returncode,
                        0,
                        f"Hyprland --verify-config failed for {argv}:\n{res.stdout}\n{res.stderr}",
                    )
                    self.assertIn("config ok", res.stdout)

            # Also verify minimal preset configs directly against real Hyprland.
            preset_path = (REPO_ROOT / "examples" / "karta-preset.lua").as_posix()
            for name, body in (
                ("default", f'local k = dofile("{preset_path}")\nk.setup()\n'),
                ("ctrl_alt", f'local k = dofile("{preset_path}")\nk.setup({{ mod = "CTRL + ALT" }})\n'),
                ("arrows", f'local k = dofile("{preset_path}")\nk.setup({{ nav = "arrows" }})\n'),
                ("layout_guard_karta", f'hl.config({{ general = {{ layout = "karta" }} }})\nlocal k = dofile("{preset_path}")\nk.setup({{ layout_guard = true }})\n'),
                ("layout_guard_dwindle", f'hl.config({{ general = {{ layout = "dwindle" }} }})\nlocal k = dofile("{preset_path}")\nk.setup({{ layout_guard = true }})\n'),
                ("session_binds", f'local k = dofile("{preset_path}")\nk.setup({{ enable_session_binds = true }})\n'),
            ):
                with self.subTest(preset=name):
                    cfg = tmp_path / f"preset_{name}.lua"
                    cfg.write_text(body, encoding="utf-8")
                    res = subprocess.run(
                        ["Hyprland", "--verify-config", "-c", str(cfg)],
                        env=env,
                        text=True,
                        capture_output=True,
                        check=False,
                    )
                    self.assertEqual(
                        res.returncode,
                        0,
                        f"Hyprland --verify-config failed for preset {name}:\n{res.stdout}\n{res.stderr}",
                    )
                    self.assertIn("config ok", res.stdout)

            # Verify documented plugin.karta Lua config snippets in README & user guides pass --verify-config.
            import re

            for doc_rel in ("README.md", "README-cn.md", "docs/user-guide.md", "docs/user-guide-cn.md"):
                doc_text = (REPO_ROOT / doc_rel).read_text(encoding="utf-8")
                lua_blocks = re.findall(r"```lua\n(.*?)```", doc_text, flags=re.DOTALL)
                plugin_blocks = [b for b in lua_blocks if "column_default_width" in b]
                self.assertTrue(plugin_blocks, f"expected plugin.karta Lua snippet in {doc_rel}")
                for idx, snippet in enumerate(plugin_blocks):
                    with self.subTest(doc=doc_rel, block=idx):
                        cfg = tmp_path / f"doc_{doc_rel.replace('/', '_')}_{idx}.lua"
                        cfg.write_text(snippet, encoding="utf-8")
                        res = subprocess.run(
                            ["Hyprland", "--verify-config", "-c", str(cfg)],
                            env=env,
                            text=True,
                            capture_output=True,
                            check=False,
                        )
                        self.assertEqual(
                            res.returncode,
                            0,
                            f"Hyprland --verify-config failed for {doc_rel} block {idx}:\n{res.stdout}\n{res.stderr}",
                        )
                        self.assertIn("config ok", res.stdout)


if __name__ == "__main__":
    unittest.main()
