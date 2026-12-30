#!/usr/bin/env python3
"""Validation suite for the Karta Live Showcase Archiso profile, scripts, and CI workflow."""

from __future__ import annotations

import json
import os
from pathlib import Path
import py_compile
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
import zlib

import yaml

REPO_ROOT = Path(__file__).resolve().parents[1]
ISO_ROOT = REPO_ROOT / "iso"
ARCHISO_ROOT = ISO_ROOT / "archiso"
AIROOTFS = ARCHISO_ROOT / "airootfs"
WORKFLOW_PATH = REPO_ROOT / ".github/workflows/build-live-iso.yml"


def strip_jsonc_comments(text: str) -> str:
    """Strip // line comments and /* */ block comments outside JSON strings."""
    out: list[str] = []
    i = 0
    n = len(text)
    in_str = False
    escape = False
    while i < n:
        ch = text[i]
        if in_str:
            out.append(ch)
            if escape:
                escape = False
            elif ch == "\\":
                escape = True
            elif ch == '"':
                in_str = False
            i += 1
            continue

        if ch == '"':
            in_str = True
            out.append(ch)
            i += 1
        elif ch == "/" and i + 1 < n and text[i + 1] == "/":
            i += 2
            while i < n and text[i] != "\n":
                i += 1
        elif ch == "/" and i + 1 < n and text[i + 1] == "*":
            i += 2
            while i + 1 < n and not (text[i] == "*" and text[i + 1] == "/"):
                i += 1
            i += 2
        else:
            out.append(ch)
            i += 1
    return "".join(out)


def find_lua_binary() -> str:
    for candidate in ("lua5.4", "lua"):
        path = shutil.which(candidate)
        if path:
            return path
    raise RuntimeError("lua5.4 or lua interpreter is required for Lua tests")


class TestIsoProfile(unittest.TestCase):
    def test_bash_syntax_all_shell_scripts(self) -> None:
        shell_scripts: list[Path] = [
            ARCHISO_ROOT / "profiledef.sh",
            ISO_ROOT / "scripts/build-iso.sh",
            ISO_ROOT / "scripts/test-iso-qemu.sh",
        ]
        for path in sorted(AIROOTFS.rglob("*")):
            if not path.is_file() or path.is_symlink():
                continue
            try:
                first_line = path.read_text(encoding="utf-8", errors="ignore").splitlines()[0]
            except IndexError:
                continue
            if first_line.startswith("#!") and ("bash" in first_line or first_line.rstrip().endswith("/sh")):
                shell_scripts.append(path)

        self.assertGreaterEqual(len(shell_scripts), 7, "Expected at least 7 shell scripts to validate")
        for script in shell_scripts:
            with self.subTest(script=str(script.relative_to(REPO_ROOT))):
                res = subprocess.run(["bash", "-n", str(script)], capture_output=True, text=True)
                self.assertEqual(res.returncode, 0, f"bash -n failed for {script}:\n{res.stderr}")

    def test_python_scripts_compile(self) -> None:
        py_scripts: list[Path] = []
        for path in sorted(AIROOTFS.rglob("*")):
            if not path.is_file() or path.is_symlink():
                continue
            try:
                first_line = path.read_text(encoding="utf-8", errors="ignore").splitlines()[0]
            except IndexError:
                continue
            if first_line.startswith("#!") and "python" in first_line:
                py_scripts.append(path)

        self.assertGreaterEqual(len(py_scripts), 2, "Expected wallpaper & demo panel Python scripts")
        for script in py_scripts:
            with self.subTest(script=str(script.relative_to(REPO_ROOT))):
                py_compile.compile(str(script), doraise=True)

    def test_hyprland_lua_syntax_and_mock_execution(self) -> None:
        lua_bin = find_lua_binary()
        hypr_lua = AIROOTFS / "etc/skel/.config/hypr/hyprland.lua"
        self.assertTrue(hypr_lua.is_file(), f"Missing {hypr_lua}")

        raw_text = hypr_lua.read_text(encoding="utf-8")
        self.assertNotIn("karta:movefocus", raw_text, "Legacy Hyprlang dispatcher must never appear")
        self.assertIn("hl.plugin.karta.", raw_text)
        self.assertIn('hl.on("hyprland.start"', raw_text)

        harness = r"""
local cfg_path = assert(os.getenv("KARTA_HYPR_LUA"), "missing KARTA_HYPR_LUA")
local fn, err = loadfile(cfg_path)
assert(fn, "loadfile failed: " .. tostring(err))

local loaded_plugins = {}
local configs = {}
local window_rules = {}
local bindings = {}
local starts = {}
local execs = {}
local karta_calls = {}

local function normalize(key)
    local parts = {}
    for p in key:upper():gmatch("[^+]+") do
        parts[#parts + 1] = p:match("^%s*(.-)%s*$")
    end
    local last = table.remove(parts)
    table.sort(parts)
    return table.concat(parts, "+") .. ":" .. last
end

local function make_dsp(name)
    return function(a) return { dsp = name, args = a } end
end

hl = {
    plugin = {
        load = function(p) loaded_plugins[#loaded_plugins + 1] = p end,
        karta = setmetatable({}, {
            __index = function(_, name)
                return function(a) karta_calls[#karta_calls + 1] = { name = name, arg = a } end
            end,
        }),
    },
    monitor = function(_) end,
    env = function(_, _) end,
    config = function(tbl) configs[#configs + 1] = tbl end,
    window_rule = function(spec) window_rules[#window_rules + 1] = spec end,
    get_config = function(_) return "karta" end,
    curve = function(_, _) end,
    animation = function(_) end,
    unbind = function(key) bindings[normalize(key)] = nil end,
    bind = function(key, action, opts)
        bindings[normalize(key)] = { action = action, opts = opts }
    end,
    on = function(ev, cb)
        if ev == "hyprland.start" then starts[#starts + 1] = cb end
    end,
    exec_cmd = function(cmd) execs[#execs + 1] = cmd end,
    dispatch = function(_) end,
    dsp = {
        exec_cmd = make_dsp("exec_cmd"),
        exit = make_dsp("exit"),
        focus = make_dsp("focus"),
        layout = make_dsp("layout"),
        window = {
            close = make_dsp("close"),
            float = make_dsp("float"),
            drag = make_dsp("drag"),
            resize = make_dsp("resize"),
            move = make_dsp("move"),
            swap = make_dsp("swap"),
            fullscreen_state = make_dsp("fullscreen_state"),
        },
        workspace = { move = make_dsp("move_workspace") },
    },
}

fn()

assert(#configs >= 1, "expected hl.config() call")
assert(configs[1].general.layout == "karta", "general.layout must be karta")
assert(configs[1].plugin.karta.column_default_width == "2")
assert(configs[1].plugin.karta.karta_map == 1)
assert(configs[1].plugin.karta.focus_wrap == 0)

local expected_sw = os.getenv("KARTA_LIVE_SWRENDER") == "1"
assert(configs[1].decoration.blur.enabled == (not expected_sw), "blur toggle mismatch for swrender")
assert(configs[1].decoration.shadow.enabled == (not expected_sw), "shadow toggle mismatch for swrender")
local expected_hw = expected_sw and 1 or 2
assert(configs[1].cursor.no_hardware_cursors == expected_hw, "no_hardware_cursors must be 1 in VM/swrender or 2 (auto) on bare metal")
local has_suppress_max = false
for _, rule in ipairs(window_rules) do
    if rule.suppress_event == "maximize" then
        has_suppress_max = true
    end
end
assert(has_suppress_max, "expected suppress-maximize-events window rule in ISO hyprland.lua")

-- Verify core Karta Lua bindings exist and invoke hl.plugin.karta.*
local function trigger(combo, expected_fn, expected_arg)
    local b = bindings[normalize(combo)]
    assert(b, "missing binding: " .. combo)
    assert(type(b.action) == "function", "expected Lua callback for " .. combo)
    karta_calls = {}
    b.action()
    assert(#karta_calls == 1, combo .. " did not invoke hl.plugin.karta")
    assert(karta_calls[1].name == expected_fn, combo .. " invoked " .. tostring(karta_calls[1].name))
    if expected_arg ~= nil then
        assert(karta_calls[1].arg == expected_arg, combo .. " arg mismatch")
    end
end

trigger("SUPER + L", "move_focus", "r")
trigger("SUPER + RIGHT", "move_focus", "r")
trigger("SUPER + ALT + H", "move_window", "l")
trigger("SUPER + SHIFT + L", "swap_window", "r")
trigger("SUPER + CTRL + H", "focus_monitor", "l")
trigger("SUPER + CTRL + ALT + L", "move_window_to_monitor", "r")
trigger("SUPER + period", "switch_workspace", "r")
trigger("SUPER + M", "switch_workspace", "d")
trigger("SUPER + ALT + period", "move_window_to_workspace", "r")
trigger("SUPER + I", "toggle_overview", nil)
trigger("SUPER + ESCAPE", "cancel_overview", nil)
trigger("SUPER + F", "toggle_fullscreen", nil)

-- Verify desktop & tour bindings exist
assert(bindings[normalize("SUPER + RETURN")], "missing terminal binding")
assert(bindings[normalize("SUPER + D")], "missing fuzzel binding")
assert(bindings[normalize("SUPER + T")], "missing tour binding")
assert(bindings[normalize("SUPER + Q")], "missing close binding")
assert(bindings[normalize("SUPER + CTRL + S")], "missing session save binding")

-- Verify hyprland.start launches swaybg, waybar, mako, and tour workspace
assert(#starts == 1, "expected hyprland.start handler")
starts[1]()
local joined = table.concat(execs, "\n")
assert(joined:find("swaybg", 1, true), "autostart missing swaybg")
assert(joined:find("waybar", 1, true), "autostart missing waybar")
assert(joined:find("mako", 1, true), "autostart missing mako")
assert(joined:find("karta-launch-tour-workspace", 1, true), "autostart missing tour workspace")
"""
        for swrender in ("0", "1"):
            with self.subTest(swrender=swrender):
                env = dict(
                    os.environ,
                    KARTA_HYPR_LUA=str(hypr_lua),
                    KARTA_PRESET_PATH="/nonexistent/karta-preset.lua",
                    KARTA_LIVE_SWRENDER=swrender,
                    KARTA_LIVE_IN_VM=swrender,
                )
                res = subprocess.run(
                    [lua_bin, "-e", harness],
                    env=env,
                    capture_output=True,
                    text=True,
                )
                self.assertEqual(res.returncode, 0, f"Lua mock test failed:\n{res.stderr}\n{res.stdout}")

        # Also verify preset-delegated loading when /usr/share/karta/lua/karta-preset.lua exists
        with tempfile.TemporaryDirectory(prefix="karta-preset-mock-") as td:
            mock_preset = Path(td) / "karta-preset.lua"
            mock_preset.write_text(
                "local M = {}\n"
                "function M.setup(opts)\n"
                "  assert(opts.mod == 'SUPER')\n"
                "  assert(opts.nav == 'hjkl')\n"
                "  assert(opts.apply_config == false)\n"
                "  assert(opts.enable_session_binds == true)\n"
                "  hl.bind('SUPER + L', function() hl.plugin.karta.move_focus('r') end)\n"
                "  hl.bind('SUPER + ALT + H', function() hl.plugin.karta.move_window('l') end)\n"
                "  hl.bind('SUPER + SHIFT + L', function() hl.plugin.karta.swap_window('r') end)\n"
                "  hl.bind('SUPER + CTRL + H', function() hl.plugin.karta.focus_monitor('l') end)\n"
                "  hl.bind('SUPER + CTRL + ALT + L', function() hl.plugin.karta.move_window_to_monitor('r') end)\n"
                "  hl.bind('SUPER + period', function() hl.plugin.karta.switch_workspace('r') end)\n"
                "  hl.bind('SUPER + M', function() hl.plugin.karta.switch_workspace('d') end)\n"
                "  hl.bind('SUPER + ALT + period', function() hl.plugin.karta.move_window_to_workspace('r') end)\n"
                "  hl.bind('SUPER + I', function() hl.plugin.karta.toggle_overview() end)\n"
                "  hl.bind('SUPER + F', function() hl.plugin.karta.toggle_fullscreen() end)\n"
                "  hl.bind('SUPER + CTRL + S', function() hl.exec_cmd(opts.session_bin .. ' save --notify') end)\n"
                "end\n"
                "return M\n",
                encoding="utf-8",
            )
            env = dict(
                os.environ,
                KARTA_HYPR_LUA=str(hypr_lua),
                KARTA_PRESET_PATH=str(mock_preset),
                KARTA_LIVE_SWRENDER="0",
                KARTA_LIVE_IN_VM="0",
            )
            res = subprocess.run([lua_bin, "-e", harness], env=env, capture_output=True, text=True)
            self.assertEqual(res.returncode, 0, f"Lua preset-loaded mock test failed:\n{res.stderr}\n{res.stdout}")

        # Verify ISO kitty.conf disables remember_window_size so terminals never start maximized.
        iso_kitty = (AIROOTFS / "etc/skel/.config/kitty/kitty.conf").read_text(encoding="utf-8")
        self.assertIn("remember_window_size no", iso_kitty)

        # If real Hyprland binary is installed, verify ISO hyprland.lua parses with zero errors.
        if shutil.which("Hyprland"):
            with tempfile.TemporaryDirectory(prefix="karta-iso-hv-") as td:
                xdg = Path(td) / "x"
                xdg.mkdir(mode=0o700)
                hv_env = os.environ.copy()
                hv_env["XDG_RUNTIME_DIR"] = str(xdg)
                hv_env["KARTA_PRESET_PATH"] = str(REPO_ROOT / "examples/karta-preset.lua")
                hv_env.pop("HYPRLAND_INSTANCE_SIGNATURE", None)
                hv_cmd = ["Hyprland"]
                if hasattr(os, "geteuid") and os.geteuid() == 0:
                    hv_cmd.append("--i-am-really-stupid")
                hv_cmd.extend(["--verify-config", "-c", str(hypr_lua)])
                hv = subprocess.run(
                    hv_cmd,
                    env=hv_env,
                    capture_output=True,
                    text=True,
                )
                self.assertEqual(hv.returncode, 0, f"Hyprland --verify-config failed on ISO hyprland.lua:\n{hv.stdout}\n{hv.stderr}")
                self.assertIn("config ok", hv.stdout)

    def test_waybar_jsonc_valid(self) -> None:
        waybar_cfg = AIROOTFS / "etc/skel/.config/waybar/config.jsonc"
        self.assertTrue(waybar_cfg.is_file(), f"Missing {waybar_cfg}")
        cleaned = strip_jsonc_comments(waybar_cfg.read_text(encoding="utf-8"))
        data = json.loads(cleaned)
        self.assertEqual(data.get("position"), "top")
        self.assertIn("hyprland/workspaces", data.get("modules-left", []))
        self.assertIn("hyprland/window", data.get("modules-center", []))
        self.assertIn("clock", data.get("modules-right", []))

    def test_profiledef_metadata_and_file_permissions(self) -> None:
        profiledef = ARCHISO_ROOT / "profiledef.sh"
        inspect_cmd = (
            'declare -A file_permissions=(); '
            f'source "{profiledef}"; '
            'printf "ISO_NAME=%s\\n" "${iso_name}"; '
            'printf "ISO_LABEL=%s\\n" "${iso_label}"; '
            'printf "BOOTMODES=%s\\n" "${bootmodes[*]}"; '
            'for k in "${!file_permissions[@]}"; do '
            '  printf "PERM=%s|%s\\n" "$k" "${file_permissions[$k]}"; '
            'done'
        )
        res = subprocess.run(["bash", "-c", inspect_cmd], capture_output=True, text=True, check=True)
        lines = res.stdout.splitlines()

        meta: dict[str, str] = {}
        perms: dict[str, str] = {}
        for line in lines:
            if line.startswith("PERM="):
                key, val = line[len("PERM=") :].split("|", 1)
                perms[key] = val
            elif "=" in line:
                k, v = line.split("=", 1)
                meta[k] = v

        self.assertEqual(meta.get("ISO_NAME"), "karta-live-showcase")
        self.assertEqual(meta.get("ISO_LABEL"), "KARTA_LIVE")

        bootmodes = meta.get("BOOTMODES", "").split()
        self.assertTrue(any(m.startswith("bios.") for m in bootmodes), f"No BIOS bootmode in {bootmodes}")
        uefi_modes = [m for m in bootmodes if m.startswith("uefi.")]
        self.assertEqual(
            len(uefi_modes),
            1,
            f"Archiso requires exactly one UEFI bootmode (mutually exclusive), got {uefi_modes}",
        )

        # Build-staged paths created by build-iso.sh or Arch base packages
        build_staged_paths = {"/root", "/usr/local/bin/karta-session"}
        self.assertIn("/etc/shadow", perms)
        self.assertEqual(perms["/etc/shadow"], "0:0:400")
        self.assertIn("/etc/sudoers.d/karta", perms)
        self.assertEqual(perms["/etc/sudoers.d/karta"], "0:0:440")

        for target, perm_spec in perms.items():
            self.assertRegex(perm_spec, r"^\d+:\d+:[0-7]{3,4}$", f"Invalid permission spec for {target}")
            rel = target.lstrip("/")
            exists_in_repo = (AIROOTFS / rel).exists()
            self.assertTrue(
                exists_in_repo or target in build_staged_paths,
                f"file_permissions entry '{target}' does not exist in airootfs/ or build-staged paths",
            )

    def test_bootloader_configs_have_archiso_placeholders(self) -> None:
        configs = [
            ARCHISO_ROOT / "grub/grub.cfg",
            ARCHISO_ROOT / "grub/loopback.cfg",
            ARCHISO_ROOT / "efiboot/loader/entries/01-archiso-linux.conf",
            ARCHISO_ROOT / "efiboot/loader/entries/02-archiso-linux-safe-gpu.conf",
            ARCHISO_ROOT / "syslinux/archiso_sys-linux.cfg",
        ]
        for cfg in configs:
            with self.subTest(config=str(cfg.relative_to(REPO_ROOT))):
                self.assertTrue(cfg.is_file(), f"Missing {cfg}")
                text = cfg.read_text(encoding="utf-8")
                self.assertIn("%INSTALL_DIR%", text)
                self.assertIn("%ARCHISO_SEARCH_FILENAME%", text)

    def test_wallpaper_generator_outputs_valid_png(self) -> None:
        gen = AIROOTFS / "usr/local/bin/karta-generate-wallpaper"
        self.assertTrue(gen.is_file())
        with tempfile.TemporaryDirectory(prefix="karta-wp-test-") as td:
            out_png = Path(td) / "aurora.png"
            subprocess.run(
                ["python3", str(gen), "--width", "160", "--height", "90", "--output", str(out_png)],
                check=True,
                capture_output=True,
                text=True,
            )
            raw = out_png.read_bytes()
            self.assertTrue(raw.startswith(b"\x89PNG\r\n\x1a\n"), "Missing standard PNG signature")

            # Parse PNG chunks and verify IHDR, IDAT zlib payload, and IEND
            pos = 8
            ihdr_dims = None
            idat_chunks: list[bytes] = []
            saw_iend = False
            while pos < len(raw):
                length = struct.unpack("!I", raw[pos : pos + 4])[0]
                ctype = raw[pos + 4 : pos + 8]
                cdata = raw[pos + 8 : pos + 8 + length]
                crc = struct.unpack("!I", raw[pos + 8 + length : pos + 12 + length])[0]
                self.assertEqual(crc, zlib.crc32(ctype + cdata) & 0xFFFFFFFF, f"Bad CRC in {ctype!r}")
                if ctype == b"IHDR":
                    w, h, bit_depth, color_type = struct.unpack("!IIBB", cdata[:10])
                    ihdr_dims = (w, h, bit_depth, color_type)
                elif ctype == b"IDAT":
                    idat_chunks.append(cdata)
                elif ctype == b"IEND":
                    saw_iend = True
                pos += 12 + length

            self.assertEqual(ihdr_dims, (160, 90, 8, 2))
            self.assertTrue(saw_iend, "Missing IEND chunk")
            decompressed = zlib.decompress(b"".join(idat_chunks))
            # Each scanline is 1 filter byte + 160 * 3 RGB bytes
            self.assertEqual(len(decompressed), 90 * (1 + 160 * 3))

    def test_qemu_launcher_dry_run(self) -> None:
        qemu_script = ISO_ROOT / "scripts/test-iso-qemu.sh"
        self.assertTrue(os.access(qemu_script, os.X_OK), "test-iso-qemu.sh must be executable")

        help_res = subprocess.run([str(qemu_script), "--help"], capture_output=True, text=True, check=True)
        self.assertIn("--dual-monitor", help_res.stdout)
        self.assertIn("--uefi", help_res.stdout)

        dry_dual = subprocess.run(
            [
                str(qemu_script),
                "--iso",
                "/tmp/karta-live-showcase-test-x86_64.iso",
                "--dual-monitor",
                "--uefi",
                "--ram",
                "4G",
                "--cpus",
                "4",
                "--gl",
                "on",
                "--dry-run",
            ],
            capture_output=True,
            text=True,
            check=True,
        )
        cmd_out = dry_dual.stdout
        self.assertIn("qemu-system-x86_64", cmd_out)
        self.assertIn("virtio-vga-gl", cmd_out)
        self.assertIn("virtio-gpu-gl-pci", cmd_out)
        self.assertIn("if=pflash", cmd_out)
        self.assertIn("gl=on", cmd_out)

        dry_nogl = subprocess.run(
            [
                str(qemu_script),
                "--iso",
                "/tmp/karta-live-showcase-test-x86_64.iso",
                "--gl",
                "off",
                "--dry-run",
            ],
            capture_output=True,
            text=True,
            check=True,
        )
        self.assertIn("virtio-vga", dry_nogl.stdout)
        self.assertIn("gl=off", dry_nogl.stdout)

    def test_build_iso_stage_only_integration(self) -> None:
        build_script = ISO_ROOT / "scripts/build-iso.sh"
        self.assertTrue(os.access(build_script, os.X_OK), "build-iso.sh must be executable")

        with tempfile.TemporaryDirectory(prefix="karta-stage-test-") as td:
            stage_dir = Path(td) / "staged"
            res = subprocess.run(
                [str(build_script), "--stage-only", str(stage_dir), "--skip-build"],
                capture_output=True,
                text=True,
            )
            self.assertEqual(res.returncode, 0, f"build-iso.sh --stage-only failed:\n{res.stdout}\n{res.stderr}")
            self.assertTrue((stage_dir / "profiledef.sh").is_file())
            self.assertTrue((stage_dir / "airootfs/usr/local/bin/karta-session").is_file())
            self.assertTrue((stage_dir / "airootfs/usr/share/karta/session-rules.toml").is_file())
            self.assertTrue((stage_dir / "airootfs/etc/skel/.config/karta/session-rules.toml").is_file())
            wp = stage_dir / "airootfs/usr/share/karta/wallpapers/karta-aurora.png"
            self.assertTrue(wp.is_file())
            self.assertTrue(wp.read_bytes().startswith(b"\x89PNG\r\n\x1a\n"))

    def test_github_workflow_yaml_valid(self) -> None:
        self.assertTrue(WORKFLOW_PATH.is_file(), f"Missing {WORKFLOW_PATH}")
        data = yaml.safe_load(WORKFLOW_PATH.read_text(encoding="utf-8"))
        self.assertIsInstance(data, dict)

        # PyYAML parses top-level `on:` as boolean True in YAML 1.1
        triggers = data.get("on") if "on" in data else data.get(True)
        self.assertIsInstance(triggers, dict)
        self.assertIn("workflow_dispatch", triggers)
        self.assertIn("push", triggers)
        tags = triggers["push"].get("tags", [])
        self.assertTrue(any(t.startswith("iso-") for t in tags), f"Expected iso-* tag trigger in {tags}")
        self.assertTrue(any(t.startswith("v") for t in tags), f"Expected v* tag trigger in {tags}")

        raw = WORKFLOW_PATH.read_text(encoding="utf-8")
        self.assertIn("archlinux:latest", raw)
        self.assertIn("--privileged", raw)
        self.assertIn("iso/scripts/build-iso.sh", raw)
        self.assertIn("karta-live-showcase-", raw)
        self.assertIn("SHA256SUMS", raw)
        self.assertIn("action-gh-release", raw)

        jobs = data.get("jobs", {})
        self.assertIn("validate-profile", jobs)
        self.assertIn("build-live-iso", jobs)

    def test_all_github_workflows_yaml_valid(self) -> None:
        wf_dir = REPO_ROOT / ".github/workflows"
        workflow_files = sorted(wf_dir.glob("*.yml"))
        self.assertGreaterEqual(len(workflow_files), 4)
        for wf in workflow_files:
            with self.subTest(workflow=wf.name):
                parsed = yaml.safe_load(wf.read_text(encoding="utf-8"))
                self.assertIsInstance(parsed, dict)
                self.assertIn("jobs", parsed)

        pages_wf = yaml.safe_load((wf_dir / "pages.yml").read_text(encoding="utf-8"))
        build_job = pages_wf["jobs"]["build"]
        deploy_job = pages_wf["jobs"]["deploy"]
        self.assertIn("pages_enabled", build_job.get("outputs", {}))
        self.assertEqual(deploy_job.get("if"), "needs.build.outputs.pages_enabled == 'true'")


if __name__ == "__main__":
    unittest.main()
