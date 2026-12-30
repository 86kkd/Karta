#!/usr/bin/env python3
"""Unit & optional live-Hyprland integration tests for scripts/karta-try."""

from __future__ import annotations

import errno
import json
import os
from pathlib import Path
import pty
import select
import shutil
import stat
import subprocess
import tempfile
import time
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


MOCK_HYPRCTL_SCRIPT = r"""#!/usr/bin/env python3
import json
import os
from pathlib import Path
import sys

log_path = Path(os.environ["MOCK_HYPR_LOG"])
instances_path = Path(os.environ["MOCK_INSTANCES_JSON"])
exit_flag = os.environ.get("MOCK_EXIT_FLAG", "")

args = sys.argv[1:]
inst = None
if len(args) >= 2 and args[0] == "-i":
    inst = args[1]
    args = args[2:]

with log_path.open("a", encoding="utf-8") as fh:
    fh.write(json.dumps({"instance": inst, "args": args}) + "\n")

if args == ["instances", "-j"]:
    if instances_path.is_file():
        sys.stdout.write(instances_path.read_text(encoding="utf-8"))
    else:
        sys.stdout.write("[]\n")
    raise SystemExit(0)

if args == ["monitors", "-j"]:
    dual = os.environ.get("MOCK_DUAL", "0") == "1"
    mons = [
        {"id": 0, "name": "WAYLAND-1", "width": 1440, "height": 900, "x": 0, "y": 0, "scale": 1.0, "focused": True, "activeWorkspace": {"id": 1, "name": "1"}}
    ]
    if dual:
        mons.append(
            {"id": 1, "name": "WAYLAND-2", "width": 580, "height": 900, "x": 1440, "y": 0, "scale": 1.0, "focused": False, "activeWorkspace": {"id": 2, "name": "2"}}
        )
    sys.stdout.write(json.dumps(mons) + "\n")
    raise SystemExit(0)

if args == ["activeworkspace", "-j"]:
    sys.stdout.write(json.dumps({"id": 1, "name": "1", "windows": 4}) + "\n")
    raise SystemExit(0)

if args == ["activewindow", "-j"]:
    sys.stdout.write(json.dumps({
        "address": "0xabc1",
        "title": "Karta Guided Tour",
        "class": "kitty",
        "at": [14, 14],
        "size": [700, 872],
        "workspace": {"id": 1, "name": "1"},
        "floating": False,
    }) + "\n")
    raise SystemExit(0)

if args == ["clients", "-j"]:
    clients = [
        {"address": "0xabc1", "title": "Karta Guided Tour", "class": "kitty", "at": [14, 14], "size": [700, 872], "workspace": {"id": 1}, "floating": False},
        {"address": "0xabc2", "title": "Karta Demo · Card 2 (Editor)", "class": "kitty", "at": [722, 14], "size": [700, 872], "workspace": {"id": 1}, "floating": False},
        {"address": "0xabc3", "title": "Karta Demo · Card 3 (Logs)", "class": "kitty", "at": [1430, 14], "size": [700, 872], "workspace": {"id": 1}, "floating": False},
        {"address": "0xabc4", "title": "Karta Demo · Card 4 (Docs)", "class": "kitty", "at": [2138, 14], "size": [700, 872], "workspace": {"id": 1}, "floating": False},
    ]
    sys.stdout.write(json.dumps(clients) + "\n")
    raise SystemExit(0)

if args == ["plugin", "list"]:
    sys.stdout.write("Plugin karta by 86kkd:\n\tVersion: 1.0\n")
    raise SystemExit(0)

if args and args[0] == "eval":
    expr = args[1] if len(args) > 1 else ""
    if "hl.dsp.exit()" in expr and exit_flag:
        Path(exit_flag).write_text("exit\n", encoding="utf-8")
    sys.stdout.write("ok\n")
    raise SystemExit(0)

sys.stdout.write("ok\n")
"""


def build_minimal_ci_path(target_dir: Path) -> str:
    """Create a clean bin directory without Hyprland, hyprctl, jq, or terminals."""
    target_dir.mkdir(parents=True, exist_ok=True)
    needed = (
        "awk", "bash", "cat", "chmod", "dirname", "env", "grep", "mkdir",
        "mktemp", "mv", "paste", "python3", "readlink", "rm", "sed", "seq",
        "sh", "sleep", "sort", "stty", "tail", "touch", "tr",
    )
    for name in needed:
        found = shutil.which(name)
        if found:
            link = target_dir / name
            if not link.exists():
                link.symlink_to(found)
    return str(target_dir)


def parse_state_env(path: Path) -> dict[str, str]:
    data: dict[str, str] = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if "=" not in line:
            continue
        k, v = line.split("=", 1)
        if len(v) >= 2 and v[0] == "'" and v[-1] == "'":
            v = v[1:-1].replace("'\\''", "'")
        data[k] = v
    return data


def read_pty_until(master_fd: int, needle: str, timeout: float = 10.0) -> str:
    buf = bytearray()
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        remaining = max(0.05, deadline - time.monotonic())
        r, _, _ = select.select([master_fd], [], [], min(0.2, remaining))
        if r:
            try:
                chunk = os.read(master_fd, 4096)
            except OSError as exc:
                if exc.errno == errno.EIO:
                    break
                raise
            if not chunk:
                break
            buf.extend(chunk)
            text = buf.decode("utf-8", errors="replace")
            if needle in text:
                return text
    return buf.decode("utf-8", errors="replace")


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
                "--no-cli",
                "--dump-config",
                "--help",
                "ctl",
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

    def test_ctl_help_and_validation_in_minimal_ci_path(self) -> None:
        with tempfile.TemporaryDirectory(prefix="karta-try-minpath-") as tmp:
            min_path = build_minimal_ci_path(Path(tmp) / "bin")
            env = os.environ.copy()
            env["PATH"] = min_path
            env.pop("HYPRLAND_INSTANCE_SIGNATURE", None)
            env.pop("KARTA_TRY_INSTANCE", None)
            env["KARTA_TRY_STATE_FILE"] = str(Path(tmp) / "nonexistent-state.env")

            for argv in (["ctl", "help"], ["ctl", "-h"], ["ctl", "--help"], ["ctl"]):
                with self.subTest(argv=argv):
                    res = self.run_cli(argv, env=env)
                    self.assertEqual(res.returncode, 0, res.stderr)
                    for token in (
                        "--instance",
                        "status",
                        "focus",
                        "move",
                        "swap",
                        "expand",
                        "karta",
                        "carry",
                        "monitor",
                        "move-monitor",
                        "overview",
                        "cancel",
                        "size",
                        "mode",
                        "new",
                        "step",
                        "auto",
                        "eval",
                        "quit",
                    ):
                        self.assertIn(token, res.stdout)

            bad_ctl_cases = [
                ["ctl", "unknown-cmd"],
                ["ctl", "--bogus-flag", "status"],
                ["ctl", "--instance"],
                ["ctl", "status", "extra"],
                ["ctl", "focus"],
                ["ctl", "focus", "diagonal"],
                ["ctl", "move"],
                ["ctl", "move", "sideways"],
                ["ctl", "swap", "b"],
                ["ctl", "expand", "now"],
                ["ctl", "karta", "0"],
                ["ctl", "karta", "11"],
                ["ctl", "karta", "diagonal"],
                ["ctl", "carry", "1"],
                ["ctl", "monitor", "1"],
                ["ctl", "move-monitor", "center"],
                ["ctl", "overview", "bogus"],
                ["ctl", "cancel", "extra"],
                ["ctl", "size", "0"],
                ["ctl", "size", "9"],
                ["ctl", "mode", "grid"],
                ["ctl", "new", "extra"],
                ["ctl", "step", "0"],
                ["ctl", "step", "6"],
                ["ctl", "auto", "extra"],
                ["ctl", "eval"],
                ["ctl", "quit", "now"],
            ]
            for argv in bad_ctl_cases:
                with self.subTest(bad_ctl=argv):
                    res = self.run_cli(argv, env=env)
                    self.assertNotEqual(res.returncode, 0)
                    self.assertIn("error:", res.stderr)

    def test_ctl_command_mapping_and_state_file_with_mock_hyprctl(self) -> None:
        with tempfile.TemporaryDirectory(prefix="karta-try-ctl-") as tmp:
            tmp_path = Path(tmp)
            min_bin = tmp_path / "bin"
            min_path = build_minimal_ci_path(min_bin)

            mock_hyprctl = min_bin / "hyprctl"
            mock_hyprctl.write_text(MOCK_HYPRCTL_SCRIPT, encoding="utf-8")
            mock_hyprctl.chmod(0o755)

            log_path = tmp_path / "hyprctl.jsonl"
            instances_path = tmp_path / "instances.json"
            state_file = tmp_path / "karta-try-active.env"
            run_dir = tmp_path / "fake-run"
            run_dir.mkdir()
            (run_dir / "kitty.conf").write_text("remember_window_size no\n", encoding="utf-8")

            instances_path.write_text(
                json.dumps([
                    {"instance": "outer-desktop-sig", "pid": 1, "time": 100},
                    {"instance": "nested-sandbox-sig", "pid": os.getpid(), "time": 200},
                ]),
                encoding="utf-8",
            )
            state_file.write_text(
                f"KARTA_TRY_INSTANCE='nested-sandbox-sig'\n"
                f"KARTA_TRY_RUN_DIR='{run_dir}'\n"
                f"KARTA_TRY_PID='999999'\n"
                f"KARTA_TRY_HYPR_PID='999998'\n"
                f"KARTA_TRY_MONITORS='single'\n"
                f"KARTA_TRY_TERMINAL='kitty'\n",
                encoding="utf-8",
            )

            env = os.environ.copy()
            env["PATH"] = min_path
            env["HYPRLAND_INSTANCE_SIGNATURE"] = "outer-desktop-sig"
            env["KARTA_TRY_STATE_FILE"] = str(state_file)
            env["KARTA_TRY_DEMO_DELAY"] = "0"
            env["MOCK_HYPR_LOG"] = str(log_path)
            env["MOCK_INSTANCES_JSON"] = str(instances_path)

            def read_calls() -> list[dict[str, object]]:
                if not log_path.is_file():
                    return []
                lines = [ln for ln in log_path.read_text(encoding="utf-8").splitlines() if ln.strip()]
                return [json.loads(ln) for ln in lines]

            def clear_calls() -> None:
                if log_path.is_file():
                    log_path.unlink()

            # 1. status
            res = self.run_cli(["ctl", "status"], env=env)
            self.assertEqual(res.returncode, 0, res.stderr)
            for marker in ("nested-sandbox-sig", "loaded (karta)", "WAYLAND-1", "Karta Guided Tour", "Clients:    4"):
                self.assertIn(marker, res.stdout)

            # 2. Direct command-to-Lua mapping checks
            expected_mappings = [
                (["ctl", "focus", "r"], 'hl.plugin.karta.move_focus("r")'),
                (["ctl", "focus", "left"], 'hl.plugin.karta.move_focus("l")'),
                (["ctl", "focus", "begin"], 'hl.plugin.karta.move_focus("b")'),
                (["ctl", "move", "l"], 'hl.plugin.karta.move_window("l")'),
                (["ctl", "move", "down"], 'hl.plugin.karta.move_window("d")'),
                (["ctl", "swap", "r"], 'hl.plugin.karta.swap_window("r")'),
                (["ctl", "expand"], "hl.plugin.karta.toggle_fullscreen()"),
                (["ctl", "karta", "r"], 'hl.plugin.karta.switch_workspace("r")'),
                (["ctl", "karta", "10"], 'hl.plugin.karta.switch_workspace("10")'),
                (["ctl", "carry", "d"], 'hl.plugin.karta.move_window_to_workspace("d")'),
                (["ctl", "monitor", "r"], 'hl.plugin.karta.focus_monitor("r")'),
                (["ctl", "move-monitor", "l"], 'hl.plugin.karta.move_window_to_monitor("l")'),
                (["ctl", "overview"], "hl.plugin.karta.toggle_overview()"),
                (["ctl", "overview", "accept"], 'hl.plugin.karta.toggle_overview("accept")'),
                (["ctl", "overview", "cancel"], "hl.plugin.karta.cancel_overview()"),
                (["ctl", "cancel"], "hl.plugin.karta.cancel_overview()"),
                (["ctl", "size", "3"], "hl.plugin.karta.set_window_size(3)"),
                (["ctl", "mode", "col"], 'hl.plugin.karta.set_mode("col")'),
                (["ctl", "mode", "row"], 'hl.plugin.karta.set_mode("row")'),
                (["ctl", "eval", "hl.config({ general = { gaps_in = 4 } })"], "hl.config({ general = { gaps_in = 4 } })"),
                (["ctl", "quit"], "hl.dispatch(hl.dsp.exit())"),
            ]
            for argv, expected_lua in expected_mappings:
                with self.subTest(argv=argv):
                    clear_calls()
                    res = self.run_cli(argv, env=env)
                    self.assertEqual(res.returncode, 0, res.stderr)
                    eval_calls = [c for c in read_calls() if c["args"] and c["args"][0] == "eval"]
                    self.assertEqual(len(eval_calls), 1, f"expected 1 eval call for {argv}, got {eval_calls}")
                    self.assertEqual(eval_calls[0]["instance"], "nested-sandbox-sig")
                    self.assertEqual(eval_calls[0]["args"][1], expected_lua)

            # 3. `ctl new` spawns a terminal using sandbox kitty.conf
            clear_calls()
            res = self.run_cli(["ctl", "new"], env=env)
            self.assertEqual(res.returncode, 0, res.stderr)
            eval_calls = [c for c in read_calls() if c["args"] and c["args"][0] == "eval"]
            self.assertEqual(len(eval_calls), 1)
            self.assertIn("hl.dsp.exec_cmd(", eval_calls[0]["args"][1])
            self.assertIn("kitty.conf", eval_calls[0]["args"][1])

            # 4. `--instance` overrides state file
            clear_calls()
            res = self.run_cli(["ctl", "--instance", "explicit-target-sig", "focus", "u"], env=env)
            self.assertEqual(res.returncode, 0, res.stderr)
            eval_calls = [c for c in read_calls() if c["args"] and c["args"][0] == "eval"]
            self.assertEqual(eval_calls[0]["instance"], "explicit-target-sig")
            self.assertEqual(eval_calls[0]["args"][1], 'hl.plugin.karta.move_focus("u")')

            # 5. Guided steps 1..5 and auto execute cleanly
            for step in ("1", "2", "3", "4", "5"):
                with self.subTest(step=step):
                    clear_calls()
                    res = self.run_cli(["ctl", "step", step], env=env)
                    self.assertEqual(res.returncode, 0, res.stderr)
                    eval_exprs = [c["args"][1] for c in read_calls() if c["args"] and c["args"][0] == "eval"]
                    self.assertTrue(len(eval_exprs) >= 4, f"step {step} emitted too few evals: {eval_exprs}")
            clear_calls()
            res = self.run_cli(["ctl", "auto"], env=env)
            self.assertEqual(res.returncode, 0, res.stderr)
            eval_exprs = [c["args"][1] for c in read_calls() if c["args"] and c["args"][0] == "eval"]
            self.assertIn("hl.plugin.karta.toggle_overview()", eval_exprs)
            self.assertEqual(eval_exprs[-1], "hl.plugin.karta.cancel_overview()")

            # 6. Safety guardrail: NEVER target outer desktop when no nested instance exists!
            state_file.unlink()
            instances_path.write_text(
                json.dumps([{"instance": "outer-desktop-sig", "pid": 1, "time": 100}]),
                encoding="utf-8",
            )
            clear_calls()
            res = self.run_cli(["ctl", "quit"], env=env)
            self.assertNotEqual(res.returncode, 0)
            self.assertIn("no active karta-try sandbox", res.stderr)
            eval_calls = [c for c in read_calls() if c["args"] and c["args"][0] == "eval"]
            self.assertEqual(eval_calls, [], "ctl quit must NEVER dispatch exit to outer desktop!")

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
                ["ctl", "help"],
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
        # Must report missing plugin even on minimal ubuntu-latest PATH with NO kitty/Hyprland!
        with tempfile.TemporaryDirectory(prefix="karta-try-noplugin-") as tmp:
            tmp_path = Path(tmp)
            standalone = tmp_path / "karta-try"
            standalone.write_text(SCRIPT_PATH.read_text(encoding="utf-8"), encoding="utf-8")
            standalone.chmod(0o755)
            min_path = build_minimal_ci_path(tmp_path / "bin")
            env = os.environ.copy()
            env["PATH"] = min_path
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

# Render tour-guide.sh (feeding 'q' to exit immediately) and verify command-deck + 5 quick actions appear.
guide_out = subprocess.run(
    ["bash", str(run_dir / "tour-guide.sh")],
    input="q",
    text=True,
    capture_output=True,
    check=True,
).stdout
for marker in (
    "launcher terminal",
    "karta-try ctl",
    "Scroll",
    "Stack 3",
    "Expand",
    "2D",
    "Overview",
    "Ctrl+Alt",
):
    assert marker in guide_out, f"missing {marker!r} in tour guide output"

# Verify kitty.conf disables remember_window_size so kitty never starts maximized.
kitty_conf = (run_dir / "kitty.conf").read_text(encoding="utf-8")
assert "remember_window_size no" in kitty_conf, "kitty.conf must set remember_window_size no"

# Verify start-tour.sh waits for all 4 demo windows and writes tour.ready.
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
assert "tour.ready" in start_tour, "start-tour.sh must create tour.ready marker"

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
            env["KARTA_TRY_STATE_FILE"] = str(tmp_path / "karta-try-active.env")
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

    def test_no_cli_flag_and_state_file_ownership_with_mock_hyprland(self) -> None:
        with tempfile.TemporaryDirectory(prefix="karta-try-nocli-") as tmp:
            tmp_path = Path(tmp)
            fake_bin = tmp_path / "bin"
            min_path = build_minimal_ci_path(fake_bin)

            fake_plugin = tmp_path / "karta.so"
            fake_plugin.write_bytes(b"fake-so")
            (fake_bin / "kitty").write_text("#!/usr/bin/env bash\nexit 0\n", encoding="utf-8")
            (fake_bin / "kitty").chmod(0o755)
            (fake_bin / "hyprctl").write_text(MOCK_HYPRCTL_SCRIPT, encoding="utf-8")
            (fake_bin / "hyprctl").chmod(0o755)

            instances_path = tmp_path / "instances.json"
            log_path = tmp_path / "hyprctl.jsonl"
            exit_flag = tmp_path / "exit.flag"
            state_file = tmp_path / "karta-try-active.env"

            fake_hypr = fake_bin / "start-hyprland"
            fake_hypr.write_text(
                """#!/usr/bin/env python3
import json, os, pathlib, sys, time

cfg = pathlib.Path(sys.argv[sys.argv.index("-c") + 1])
run_dir = cfg.parent
(run_dir / "tour.ready").write_text("ok\\n", encoding="utf-8")
pathlib.Path(os.environ["MOCK_INSTANCES_JSON"]).write_text(
    json.dumps([{"instance": "mock-nocli-sig", "pid": os.getpid(), "time": 999}]),
    encoding="utf-8",
)
exit_flag = pathlib.Path(os.environ["MOCK_EXIT_FLAG"])
deadline = time.monotonic() + 10.0
while time.monotonic() < deadline and not exit_flag.exists():
    time.sleep(0.05)
""",
                encoding="utf-8",
            )
            fake_hypr.chmod(0o755)

            env = os.environ.copy()
            env["PATH"] = min_path
            env["KARTA_TRY_STATE_FILE"] = str(state_file)
            env["MOCK_HYPR_LOG"] = str(log_path)
            env["MOCK_INSTANCES_JSON"] = str(instances_path)
            env["MOCK_EXIT_FLAG"] = str(exit_flag)
            env.pop("HYPRLAND_INSTANCE_SIGNATURE", None)

            # Case 1: --no-cli over a real PTY suppresses Command Deck and writes/cleans state file.
            master, slave = pty.openpty()
            proc = subprocess.Popen(
                [str(SCRIPT_PATH), "--plugin", str(fake_plugin), "--terminal", "kitty", "--no-cli"],
                stdin=slave,
                stdout=slave,
                stderr=slave,
                env=env,
                close_fds=True,
            )
            os.close(slave)
            try:
                out = read_pty_until(master, "mock-nocli-sig", timeout=8.0)
                self.assertIn("mock-nocli-sig", out)
                self.assertNotIn("Interactive Command Deck", out)
                self.assertTrue(state_file.is_file(), "state file must exist while running")
                st = parse_state_env(state_file)
                self.assertEqual(st["KARTA_TRY_INSTANCE"], "mock-nocli-sig")
                run_dir = Path(st["KARTA_TRY_RUN_DIR"])
                self.assertTrue(run_dir.is_dir())

                # Quit via standalone `ctl quit`
                qres = self.run_cli(["ctl", "quit"], env=env)
                self.assertEqual(qres.returncode, 0, qres.stderr)
                proc.wait(timeout=8)
                self.assertEqual(proc.returncode, 0)
                self.assertFalse(run_dir.exists(), "run_dir must be removed on exit")
                self.assertFalse(state_file.exists(), "owned state file must be removed on exit")
            finally:
                os.close(master)
                if proc.poll() is None:
                    proc.kill()
                    proc.wait()

            # Case 2: If a newer sandbox overwrote state_file, exiting the older one must NOT remove it!
            exit_flag.unlink(missing_ok=True)
            master2, slave2 = pty.openpty()
            proc2 = subprocess.Popen(
                [str(SCRIPT_PATH), "--plugin", str(fake_plugin), "--terminal", "kitty", "--no-cli"],
                stdin=slave2,
                stdout=slave2,
                stderr=slave2,
                env=env,
                close_fds=True,
            )
            os.close(slave2)
            try:
                read_pty_until(master2, "mock-nocli-sig", timeout=8.0)
                self.assertTrue(state_file.is_file())
                # Overwrite state file as if a second sandbox owns it.
                state_file.write_text(
                    "KARTA_TRY_INSTANCE='other-newer-sig'\nKARTA_TRY_PID='424242'\n",
                    encoding="utf-8",
                )
                exit_flag.write_text("done\n", encoding="utf-8")
                proc2.wait(timeout=8)
                self.assertEqual(proc2.returncode, 0)
                self.assertTrue(state_file.is_file(), "must not delete state file owned by another sandbox")
                self.assertEqual(parse_state_env(state_file)["KARTA_TRY_INSTANCE"], "other-newer-sig")
            finally:
                os.close(master2)
                if proc2.poll() is None:
                    proc2.kill()
                    proc2.wait()

    def test_interactive_command_deck_over_pty_with_mock_hyprland(self) -> None:
        with tempfile.TemporaryDirectory(prefix="karta-try-pty-") as tmp:
            tmp_path = Path(tmp)
            fake_bin = tmp_path / "bin"
            min_path = build_minimal_ci_path(fake_bin)

            fake_plugin = tmp_path / "karta.so"
            fake_plugin.write_bytes(b"fake-so")
            (fake_bin / "kitty").write_text("#!/usr/bin/env bash\nexit 0\n", encoding="utf-8")
            (fake_bin / "kitty").chmod(0o755)
            (fake_bin / "hyprctl").write_text(MOCK_HYPRCTL_SCRIPT, encoding="utf-8")
            (fake_bin / "hyprctl").chmod(0o755)

            instances_path = tmp_path / "instances.json"
            log_path = tmp_path / "hyprctl.jsonl"
            exit_flag = tmp_path / "exit.flag"
            state_file = tmp_path / "karta-try-active.env"

            fake_hypr = fake_bin / "start-hyprland"
            fake_hypr.write_text(
                """#!/usr/bin/env python3
import json, os, pathlib, sys, time

cfg = pathlib.Path(sys.argv[sys.argv.index("-c") + 1])
run_dir = cfg.parent
(run_dir / "tour.ready").write_text("ok\\n", encoding="utf-8")
pathlib.Path(os.environ["MOCK_INSTANCES_JSON"]).write_text(
    json.dumps([{"instance": "mock-pty-sig", "pid": os.getpid(), "time": 999}]),
    encoding="utf-8",
)
exit_flag = pathlib.Path(os.environ["MOCK_EXIT_FLAG"])
deadline = time.monotonic() + 20.0
while time.monotonic() < deadline and not exit_flag.exists():
    time.sleep(0.05)
""",
                encoding="utf-8",
            )
            fake_hypr.chmod(0o755)

            env = os.environ.copy()
            env["PATH"] = min_path
            env["KARTA_TRY_STATE_FILE"] = str(state_file)
            env["KARTA_TRY_DEMO_DELAY"] = "0"
            env["MOCK_HYPR_LOG"] = str(log_path)
            env["MOCK_INSTANCES_JSON"] = str(instances_path)
            env["MOCK_EXIT_FLAG"] = str(exit_flag)
            env["MOCK_DUAL"] = "1"
            env.pop("HYPRLAND_INSTANCE_SIGNATURE", None)

            master, slave = pty.openpty()
            proc = subprocess.Popen(
                [str(SCRIPT_PATH), "--plugin", str(fake_plugin), "--terminal", "kitty", "--monitors", "dual"],
                stdin=slave,
                stdout=slave,
                stderr=slave,
                env=env,
                close_fds=True,
            )
            os.close(slave)

            def drain_pty(wait: float = 0.08) -> str:
                buf = bytearray()
                end = time.monotonic() + wait
                while time.monotonic() < end:
                    r, _, _ = select.select([master], [], [], 0.03)
                    if not r:
                        continue
                    try:
                        chunk = os.read(master, 4096)
                    except OSError:
                        break
                    if not chunk:
                        break
                    buf.extend(chunk)
                return buf.decode("utf-8", errors="replace")

            try:
                banner = read_pty_until(master, "Ready — press any key:", timeout=10.0)
                self.assertIn("Interactive Command Deck", banner)
                self.assertTrue(state_file.is_file())
                st = parse_state_env(state_file)
                self.assertEqual(st["KARTA_TRY_INSTANCE"], "mock-pty-sig")
                run_dir = Path(st["KARTA_TRY_RUN_DIR"])

                # Send plain zero-modifier keys: demos, arrows, free-play, Esc, prompt, quit!
                sequence = [
                    (b"1", 0.15),
                    (b"2", 0.15),
                    (b"3", 0.15),
                    (b"4", 0.15),
                    (b"5", 0.15),
                    (b"a", 0.25),
                    (b"h", 0.05),
                    (b"j", 0.05),
                    (b"k", 0.05),
                    (b"l", 0.05),
                    (b"\x1b[A", 0.08),   # Up arrow
                    (b"\x1b[C", 0.08),   # Right arrow
                    (b"H", 0.05),
                    (b"L", 0.05),
                    (b"w", 0.05),
                    (b"W", 0.05),
                    (b"f", 0.05),
                    (b"n", 0.05),
                    (b"m", 0.05),
                    (b",", 0.05),
                    (b".", 0.05),
                    (b"N", 0.05),
                    (b">", 0.05),
                    (b"o", 0.08),
                    (b"O", 0.08),
                    (b"i", 0.05),
                    (b"\r", 0.05),       # Enter accepts overview
                    (b"\x1b", 0.12),     # Standalone Esc cancels overview
                    (b"c", 0.05),
                    (b"t", 0.08),
                    (b"s", 0.10),
                    (b"?", 0.08),
                    (b":size 3\n", 0.12),
                    (b":mode col\n", 0.12),
                    (b":eval hl.config({})\n", 0.12),
                    (b":boguscmd\n", 0.12),  # Must not crash deck!
                    (b"q", 0.15),
                ]
                captured = banner
                for payload, pause in sequence:
                    os.write(master, payload)
                    captured += drain_pty(pause)

                proc.wait(timeout=10)
                captured += drain_pty(0.1)
                self.assertEqual(proc.returncode, 0, f"Deck failed:\n{captured}")
                self.assertIn("Full Legend", captured)
                self.assertIn("loaded (karta)", captured)
                self.assertFalse(run_dir.exists(), "run_dir must be cleaned up after q")
                self.assertFalse(state_file.exists(), "state_file must be cleaned up after q")

                evals = [
                    json.loads(ln)["args"][1]
                    for ln in log_path.read_text(encoding="utf-8").splitlines()
                    if ln.strip() and json.loads(ln)["args"][:1] == ["eval"]
                ]
                for expected in (
                    'hl.plugin.karta.move_focus("l")',
                    'hl.plugin.karta.move_focus("d")',
                    'hl.plugin.karta.move_focus("u")',
                    'hl.plugin.karta.move_focus("r")',
                    'hl.plugin.karta.move_window("l")',
                    'hl.plugin.karta.move_window("r")',
                    'hl.plugin.karta.swap_window("r")',
                    'hl.plugin.karta.swap_window("l")',
                    "hl.plugin.karta.toggle_fullscreen()",
                    'hl.plugin.karta.switch_workspace("l")',
                    'hl.plugin.karta.switch_workspace("d")',
                    'hl.plugin.karta.switch_workspace("u")',
                    'hl.plugin.karta.switch_workspace("r")',
                    'hl.plugin.karta.move_window_to_workspace("l")',
                    'hl.plugin.karta.move_window_to_workspace("r")',
                    'hl.plugin.karta.focus_monitor("r")',
                    'hl.plugin.karta.move_window_to_monitor("r")',
                    "hl.plugin.karta.toggle_overview()",
                    'hl.plugin.karta.toggle_overview("accept")',
                    "hl.plugin.karta.cancel_overview()",
                    "hl.plugin.karta.set_window_size(3)",
                    'hl.plugin.karta.set_mode("col")',
                    "hl.config({})",
                    "hl.dispatch(hl.dsp.exit())",
                ):
                    self.assertIn(expected, evals, f"missing expected Lua call {expected!r}")
            finally:
                os.close(master)
                if proc.poll() is None:
                    proc.kill()
                    proc.wait()

    def test_real_hyprland_verify_config_when_available(self) -> None:
        if not shutil.which("Hyprland"):
            self.skipTest("Hyprland binary not installed in test environment")

        hypr_verify_cmd = ["Hyprland"]
        if hasattr(os, "geteuid") and os.geteuid() == 0:
            hypr_verify_cmd.append("--i-am-really-stupid")
        hypr_verify_cmd.append("--verify-config")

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
                        [*hypr_verify_cmd, "-c", str(cfg)],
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
                        [*hypr_verify_cmd, "-c", str(cfg)],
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
                            [*hypr_verify_cmd, "-c", str(cfg)],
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

    def test_live_nested_hyprland_ctl_and_interactive_when_available(self) -> None:
        if not (shutil.which("Hyprland") and shutil.which("hyprctl")):
            self.skipTest("Hyprland / hyprctl not installed")
        if not any(shutil.which(t) for t in ("kitty", "alacritty", "foot", "ghostty")):
            self.skipTest("No supported terminal emulator installed")
        plugin = next((p for p in (REPO_ROOT / "Release" / "karta.so", REPO_ROOT / "Debug" / "karta.so") if p.is_file()), None)
        if plugin is None:
            self.skipTest("Built karta.so not found in Release/ or Debug/")

        xdg = os.environ.get("XDG_RUNTIME_DIR", "")
        wl = os.environ.get("WAYLAND_DISPLAY", "")
        if not xdg or not wl or not (Path(xdg) / wl).exists():
            self.skipTest("No accessible live Wayland display socket for nested Hyprland")

        with tempfile.TemporaryDirectory(prefix="karta-live-e2e-") as tmp:
            state_file = Path(tmp) / "karta-try-active.env"
            env = os.environ.copy()
            env["KARTA_TRY_STATE_FILE"] = str(state_file)
            env["KARTA_TRY_DEMO_DELAY"] = "0.15"

            def hctl_json(sig: str, *words: str) -> object:
                r = subprocess.run(
                    ["hyprctl", "-i", sig, *words, "-j"],
                    env=env,
                    text=True,
                    capture_output=True,
                    timeout=15,
                    check=True,
                )
                return json.loads(r.stdout)

            def run_ctl(argv: list[str]) -> subprocess.CompletedProcess[str]:
                return subprocess.run(
                    [str(SCRIPT_PATH), *argv],
                    cwd=str(REPO_ROOT),
                    env=env,
                    text=True,
                    capture_output=True,
                    timeout=20,
                    check=False,
                )

            # Part A: Standalone `karta-try --no-cli` driven via `karta-try ctl ...`
            launcher_log = Path(tmp) / "launcher.log"
            with launcher_log.open("w", encoding="utf-8") as log_fh:
                proc = subprocess.Popen(
                    [str(SCRIPT_PATH), "--plugin", str(plugin), "--no-cli"],
                    env=env,
                    stdout=log_fh,
                    stderr=subprocess.STDOUT,
                    text=True,
                )
            run_dir = None
            try:
                deadline = time.monotonic() + 20.0
                while time.monotonic() < deadline and not state_file.is_file():
                    self.assertIsNone(proc.poll(), f"karta-try exited early:\n{launcher_log.read_text(encoding='utf-8', errors='replace')}")
                    time.sleep(0.1)
                self.assertTrue(state_file.is_file(), f"karta-try-active.env did not appear:\n{launcher_log.read_text(encoding='utf-8', errors='replace')}")
                st = parse_state_env(state_file)
                sig = st["KARTA_TRY_INSTANCE"]
                run_dir = Path(st["KARTA_TRY_RUN_DIR"])
                self.assertNotEqual(sig, os.environ.get("HYPRLAND_INSTANCE_SIGNATURE"))
                self.assertTrue(run_dir.is_dir())

                # Verify `ctl status`
                status_res = run_ctl(["ctl", "status"])
                self.assertEqual(status_res.returncode, 0, status_res.stderr)
                self.assertIn("loaded (karta)", status_res.stdout)
                self.assertIn("Clients:    4", status_res.stdout)

                # Determine monitor orientation (row vs col) so focus/move checks are exact.
                mons = hctl_json(sig, "monitors")
                mon = next((m for m in mons if m.get("focused")), mons[0])
                is_row = mon.get("width", 1440) >= mon.get("height", 900)
                next_dir, prev_dir = ("r", "l") if is_row else ("d", "u")

                # `ctl focus` changes active window
                win_before = hctl_json(sig, "activewindow")["address"]
                self.assertEqual(run_ctl(["ctl", "focus", next_dir]).returncode, 0)
                time.sleep(0.18)
                win_after = hctl_json(sig, "activewindow")["address"]
                self.assertNotEqual(win_before, win_after, "ctl focus must move active window")

                # `ctl move` merges focused window into Stack 1
                self.assertEqual(run_ctl(["ctl", "move", prev_dir]).returncode, 0)
                time.sleep(0.18)

                # `ctl expand` widens active stack and second call restores
                w_before_expand = hctl_json(sig, "activewindow")["size"][0 if is_row else 1]
                self.assertEqual(run_ctl(["ctl", "expand"]).returncode, 0)
                time.sleep(0.2)
                w_expanded = hctl_json(sig, "activewindow")["size"][0 if is_row else 1]
                self.assertGreater(w_expanded, w_before_expand, "ctl expand must expand stack size")
                self.assertEqual(run_ctl(["ctl", "expand"]).returncode, 0)
                time.sleep(0.2)

                # `ctl karta r` switches to a new 2D karta workspace, then `ctl karta l` returns
                ws_initial = hctl_json(sig, "activeworkspace")["id"]
                self.assertEqual(run_ctl(["ctl", "karta", "r"]).returncode, 0)
                time.sleep(0.2)
                ws_right = hctl_json(sig, "activeworkspace")["id"]
                self.assertNotEqual(ws_initial, ws_right, "ctl karta r must switch workspace")
                self.assertEqual(run_ctl(["ctl", "karta", "l"]).returncode, 0)
                time.sleep(0.2)
                self.assertEqual(hctl_json(sig, "activeworkspace")["id"], ws_initial)

                # `ctl overview` -> navigate via `ctl focus` & `ctl karta` -> `ctl cancel`
                self.assertEqual(run_ctl(["ctl", "overview"]).returncode, 0)
                time.sleep(0.18)
                self.assertEqual(run_ctl(["ctl", "focus", next_dir]).returncode, 0)
                time.sleep(0.15)
                self.assertEqual(run_ctl(["ctl", "karta", "r"]).returncode, 0)
                time.sleep(0.15)
                self.assertEqual(run_ctl(["ctl", "cancel"]).returncode, 0)
                time.sleep(0.18)
                self.assertEqual(hctl_json(sig, "activeworkspace")["id"], ws_initial)

                # `ctl step 2` builds a 3-window fanned card stack in Stack 1
                step2_res = run_ctl(["ctl", "step", "2"])
                self.assertEqual(step2_res.returncode, 0, step2_res.stderr)
                time.sleep(0.25)
                clients = [c for c in hctl_json(sig, "clients") if not c.get("floating")]
                coord_idx = 0 if is_row else 1
                centers = sorted(c["at"][coord_idx] + c["size"][coord_idx] / 2.0 for c in clients)
                stacked_in_first = sum(1 for v in centers if abs(v - centers[0]) <= 48.0)
                self.assertGreaterEqual(stacked_in_first, 3, f"expected 3 stacked cards in Stack 1, clients={clients}")

                # `ctl quit` exits cleanly and cleans up both run_dir & state_file
                quit_res = run_ctl(["ctl", "quit"])
                self.assertEqual(quit_res.returncode, 0, quit_res.stderr)
                proc.wait(timeout=10)
                self.assertEqual(proc.returncode, 0)
                self.assertFalse(run_dir.exists(), "run_dir must be removed after ctl quit")
                self.assertFalse(state_file.exists(), "state_file must be removed after ctl quit")
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=8)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                        proc.wait()

            # Part B: PTY Interactive Command Deck (plain single keys + :command + q)
            master, slave = pty.openpty()
            proc_pty = subprocess.Popen(
                [str(SCRIPT_PATH), "--plugin", str(plugin)],
                stdin=slave,
                stdout=slave,
                stderr=slave,
                env=env,
                close_fds=True,
            )
            os.close(slave)

            def drain_pty(wait: float = 0.2) -> str:
                buf = bytearray()
                end = time.monotonic() + wait
                while time.monotonic() < end:
                    r, _, _ = select.select([master], [], [], 0.04)
                    if not r:
                        continue
                    try:
                        chunk = os.read(master, 4096)
                    except OSError:
                        break
                    if not chunk:
                        break
                    buf.extend(chunk)
                return buf.decode("utf-8", errors="replace")

            try:
                banner = read_pty_until(master, "Ready — press any key:", timeout=20.0)
                self.assertIn("Interactive Command Deck", banner)
                self.assertTrue(state_file.is_file())
                st_pty = parse_state_env(state_file)
                sig_pty = st_pty["KARTA_TRY_INSTANCE"]
                run_dir_pty = Path(st_pty["KARTA_TRY_RUN_DIR"])

                # Press plain keys over PTY (no modifier keys!)
                os.write(master, b"l")
                drain_pty(0.25)
                os.write(master, b"i")
                drain_pty(0.25)
                os.write(master, b"c")
                drain_pty(0.25)
                os.write(master, b":karta r\n")
                drain_pty(0.35)
                ws_after_colon = hctl_json(sig_pty, "activeworkspace")["id"]
                self.assertNotEqual(ws_after_colon, 1, ":karta r must switch workspace in live nested Hyprland")
                os.write(master, b":karta l\n")
                drain_pty(0.3)
                os.write(master, b"q")
                drain_pty(0.5)
                proc_pty.wait(timeout=12)
                self.assertEqual(proc_pty.returncode, 0)
                self.assertFalse(run_dir_pty.exists(), "PTY run_dir must be removed after q")
                self.assertFalse(state_file.exists(), "PTY state_file must be removed after q")
            finally:
                os.close(master)
                if proc_pty.poll() is None:
                    proc_pty.terminate()
                    try:
                        proc_pty.wait(timeout=8)
                    except subprocess.TimeoutExpired:
                        proc_pty.kill()
                        proc_pty.wait()


if __name__ == "__main__":
    unittest.main()
