#!/usr/bin/env python3
"""Verify that unloading/reloading the Karta plugin and reloading Hyprland config
preserve 100% of Karta <-> Hyprland workspace bindings, tile coordinates,
visible monitor workspaces, per-workspace layouts, and row spine lastActiveOrder.

Runs in a completely isolated nested dual-monitor (portrait + landscape)
Hyprland 0.57 session and never touches the host compositor or user logs.
"""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time


REPO_ROOT = Path(__file__).resolve().parents[1]


class NestedHyprland:
    def __init__(self, run_dir: Path, plugin: Path) -> None:
        self.run_dir = run_dir
        self.plugin = plugin
        self.fake_home = run_dir / "home"
        self.fake_home.mkdir(parents=True, exist_ok=True)
        self.process: subprocess.Popen[str] | None = None
        self.instance: str | None = None
        self.wl_socket: str | None = None
        self.clients: list[subprocess.Popen[bytes]] = []
        self.host_sig = os.environ.get("HYPRLAND_INSTANCE_SIGNATURE")

    @property
    def karta_log(self) -> Path:
        return self.fake_home / ".hyprland" / "plugins" / "karta" / "karta.log"

    def __enter__(self) -> NestedHyprland:
        # Mirror a real user config where base settings set layout="dwindle"
        # and user overrides set layout="karta" with follow_mouse=1.
        # Keep plugin loading out of hyprland.lua after initial load, or load
        # dynamically so `hyprctl plugin unload` / `load` AND `hyprctl reload`
        # can both be tested cleanly without fighting each other.
        cfg = self.run_dir / "hyprland.lua"
        cfg.write_text(
            'hl.config({general={layout="dwindle"},input={follow_mouse=1},'
            'animations={enabled=false},'
            'misc={disable_hyprland_logo=true,disable_splash_rendering=true}})\n'
            'hl.config({general={layout="karta"}})\n'
            'hl.monitor({output="MON-P",mode="1000x700@60",position="0x0",scale=1,transform=3})\n'
            'hl.monitor({output="MON-L",mode="1200x800@60",position="700x0",scale=1,transform=0})\n',
            encoding="utf-8",
        )
        env = dict(os.environ)
        env.pop("HYPRLAND_INSTANCE_SIGNATURE", None)
        env["HOME"] = str(self.fake_home)
        log_path = self.run_dir / "hyprland.log"
        self._log = log_path.open("w", encoding="utf-8")
        self.process = subprocess.Popen(
            ["Hyprland", "-c", str(cfg)],
            env=env,
            stdout=self._log,
            stderr=subprocess.STDOUT,
        )

        for _ in range(120):
            instances = json.loads(
                subprocess.check_output(["hyprctl", "instances", "-j"], text=True)
            )
            found = next((i for i in instances if i["pid"] == self.process.pid), None)
            if found:
                self.instance = found["instance"]
                self.wl_socket = found.get("wl_socket")
                break
            assert (
                self.process.poll() is None
            ), f"Nested Hyprland exited early; inspect {log_path}"
            time.sleep(0.1)
        assert self.instance and self.instance != self.host_sig
        time.sleep(0.4)

        out = self.ctl("plugin", "load", str(self.plugin))
        assert "error" not in out.lower(), out
        time.sleep(0.3)
        assert not self.ctl("configerrors").strip(), self.ctl("configerrors")
        return self

    def __exit__(self, *_exc) -> None:
        for proc in self.clients:
            try:
                proc.terminate()
            except OSError:
                pass
        for proc in self.clients:
            try:
                proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                proc.kill()
        if self.instance:
            try:
                self.ctl("eval", "hl.dispatch(hl.dsp.exit())")
            except (OSError, subprocess.SubprocessError):
                pass
        if self.process:
            try:
                self.process.wait(timeout=8)
            except subprocess.TimeoutExpired:
                self.process.terminate()
                self.process.wait(timeout=5)
        if hasattr(self, "_log"):
            self._log.close()

    def ctl(self, *args: str) -> str:
        assert self.instance and self.instance != self.host_sig
        return subprocess.check_output(
            ["hyprctl", "-i", self.instance, *args], text=True
        )

    def lua(self, expr: str, delay: float = 0.15) -> str:
        out = self.ctl("eval", expr)
        assert not out.lower().startswith("error"), out
        if delay > 0:
            time.sleep(delay)
        return out

    def karta(self, fn: str, arg: str | None = None, delay: float = 0.2) -> None:
        if arg is None:
            self.lua(f"hl.plugin.karta.{fn}()", delay=delay)
        else:
            self.lua(f"hl.plugin.karta.{fn}({json.dumps(arg)})", delay=delay)

    def setup_monitors(self) -> None:
        # Dual monitor: portrait on left (MON-P), landscape on right (MON-L),
        # matching DP-2 (portrait) + DP-3 (landscape).
        for name, mode, pos, transform in (
            ("MON-P", "1000x700@60", "0x0", 3),
            ("MON-L", "1200x800@60", "700x0", 0),
        ):
            self.ctl("output", "create", "headless", name)
            self.lua(
                f'hl.monitor({{output="{name}",mode="{mode}",position="{pos}",scale=1,transform={transform}}})',
                delay=0.2,
            )
        for mon in json.loads(self.ctl("monitors", "-j")):
            if mon["name"] not in ("MON-P", "MON-L"):
                self.ctl("output", "remove", mon["name"])
        time.sleep(0.3)

    def focus_monitor(self, name: str) -> None:
        self.lua(f'hl.dispatch(hl.dsp.focus({{monitor={json.dumps(name)}}}))', delay=0.15)

    def spawn_kitty(self, title: str) -> dict:
        client_env = dict(os.environ)
        client_env["HOME"] = str(self.fake_home)
        client_env["WAYLAND_DISPLAY"] = self.wl_socket or ""
        client_env["HYPRLAND_INSTANCE_SIGNATURE"] = self.instance or ""
        proc = subprocess.Popen(
            [
                "kitty",
                "--class",
                "karta-reload-test",
                "--title",
                title,
                "-o",
                "confirm_os_window_close=0",
                "sh",
                "-c",
                "sleep 180",
            ],
            env=client_env,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        self.clients.append(proc)
        for _ in range(80):
            for c in json.loads(self.ctl("clients", "-j")):
                if c.get("title") == title:
                    time.sleep(0.2)
                    return c
            time.sleep(0.1)
        raise RuntimeError(f"Timed out waiting for kitty window {title}")

    def visible_workspaces(self) -> dict[int, int]:
        return {
            m["id"]: m["activeWorkspace"]["id"]
            for m in json.loads(self.ctl("monitors", "-j"))
        }

    def focused_monitor_id(self) -> int:
        for m in json.loads(self.ctl("monitors", "-j")):
            if m.get("focused"):
                return m["id"]
        return -1

    def active_window_title(self) -> str:
        aw = json.loads(self.ctl("activewindow", "-j"))
        return aw.get("title", "") if isinstance(aw, dict) else ""

    def window_membership(self) -> dict[str, tuple[int, int]]:
        return {
            c["title"]: (c["monitor"], c["workspace"]["id"])
            for c in json.loads(self.ctl("clients", "-j"))
        }

    def read_karta_state(self) -> dict:
        path = (
            Path(os.environ.get("XDG_RUNTIME_DIR", "/tmp"))
            / f"karta-{self.instance}.state"
        )
        assert path.is_file(), f"Missing karta state file: {path}"
        active = None
        kartas = []
        for line in path.read_text(encoding="utf-8").splitlines():
            parts = line.split()
            if not parts:
                continue
            if parts[0] == "ACTIVE":
                active = int(parts[1])
            elif parts[0] == "KARTA":
                kartas.append(
                    {
                        "id": int(parts[1]),
                        "x": int(parts[2]),
                        "y": int(parts[3]),
                        "ephemeral": int(parts[5]) if len(parts) >= 6 else 0,
                        "order": int(parts[6]) if len(parts) >= 7 else 0,
                        "members": [],
                    }
                )
            elif parts[0] == "MEMBER" and kartas:
                kartas[-1]["members"].append((int(parts[1]), int(parts[2]), int(parts[3])))
        return {"active": active, "kartas": kartas}

    def read_layout_state(self) -> dict[int, list[list[tuple[int, int, int]]]]:
        """Map workspaceId -> list of lanes -> list of (width, fullscreened, windowCount)."""
        path = (
            Path(os.environ.get("XDG_RUNTIME_DIR", "/tmp"))
            / f"karta-layout-{self.instance}.state"
        )
        assert path.is_file(), f"Missing layout state file: {path}"
        result: dict[int, list[list[tuple[int, int, int]]]] = {}
        cur_ws = None
        for line in path.read_text(encoding="utf-8").splitlines():
            parts = line.split()
            if not parts:
                continue
            if parts[0] == "WORKSPACE":
                cur_ws = int(parts[1])
                result[cur_ws] = []
            elif parts[0] == "LANE" and cur_ws is not None:
                result[cur_ws].append([])
            elif parts[0] == "STACK" and cur_ws is not None and result[cur_ws]:
                result[cur_ws][-1].append((int(parts[1]), int(parts[2]), int(parts[12])))
        return result

    def unload_and_reload_plugin(self) -> None:
        out_unload = self.ctl("plugin", "unload", str(self.plugin))
        assert "error" not in out_unload.lower(), f"unload failed: {out_unload}"
        time.sleep(0.25)
        out_load = self.ctl("plugin", "load", str(self.plugin))
        assert "error" not in out_load.lower(), f"load failed: {out_load}"
        time.sleep(0.35)


def strip_order(state: dict) -> dict:
    return {
        "active": state["active"],
        "kartas": [
            {k: v for k, v in karta.items() if k != "order"}
            for karta in state["kartas"]
        ],
    }


def check(cond: bool, msg: str, failures: list[str]) -> None:
    print(("PASS " if cond else "FAIL ") + msg, flush=True)
    if not cond:
        failures.append(msg)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--plugin", type=Path, default=REPO_ROOT / "Debug" / "karta.so"
    )
    args = parser.parse_args()
    plugin = args.plugin.resolve()
    assert plugin.is_file(), f"Missing plugin: {plugin}"

    run_dir = Path(tempfile.mkdtemp(prefix="karta-reload-bindings-"))
    print(f"Artifacts: {run_dir}", flush=True)
    failures: list[str] = []

    with NestedHyprland(run_dir, plugin) as h:
        h.setup_monitors()

        # Build a rich 2D dual-monitor topology:
        #   Row -1: K3 (0, -1) -> MON-P has 1 window, MON-L EMPTY
        #   Row  0: K0 (0,  0) -> MON-P has 1 window, MON-L has 2-window card deck
        #           K1 (1,  0) -> MON-P has 1 window, MON-L has 1 fullsize window
        #   Row +1: K2 (0,  1) -> MON-P EMPTY,        MON-L has 2 stacks (2 windows)
        h.focus_monitor("MON-P")
        h.spawn_kitty("k0-p-1")
        h.focus_monitor("MON-L")
        h.spawn_kitty("k0-l-1")
        h.spawn_kitty("k0-l-2")
        h.karta("move_window", "l")  # card deck on K0 MON-L

        # K1 at (1, 0)
        h.karta("switch_workspace", "r")
        h.focus_monitor("MON-P")
        h.spawn_kitty("k1-p-1")
        h.focus_monitor("MON-L")
        h.spawn_kitty("k1-l-full")
        h.karta("toggle_fullscreen")

        # Back to K0 (0, 0), then create K2 at (0, 1) with EMPTY MON-P!
        h.karta("switch_workspace", "l")
        h.karta("switch_workspace", "d")
        h.focus_monitor("MON-L")
        h.spawn_kitty("k2-l-1")
        h.spawn_kitty("k2-l-2")

        # Go up to K0 (0, 0), then create K3 at (0, -1) with EMPTY MON-L!
        h.karta("switch_workspace", "u")
        h.karta("switch_workspace", "u")
        h.focus_monitor("MON-P")
        h.spawn_kitty("k3-p-1")

        # Go back to K0 (0, 0) and focus k0-l-2 on MON-L.
        h.karta("switch_workspace", "d")
        h.focus_monitor("MON-L")
        time.sleep(0.3)

        # ---- Scenario 1: Unload & reload while active on K0 (non-last workspace!) ----
        before_s1_state = h.read_karta_state()
        before_s1_layout = h.read_layout_state()
        before_s1_vis = h.visible_workspaces()
        before_s1_foc_mon = h.focused_monitor_id()
        before_s1_win = h.active_window_title()
        before_s1_mem = h.window_membership()
        print("Scenario 1 BEFORE:", before_s1_state, "vis=", before_s1_vis, "win=", before_s1_win, flush=True)
        check(len(before_s1_state["kartas"]) == 4, f"S1 setup has 4 kartas (got {len(before_s1_state['kartas'])})", failures)

        h.unload_and_reload_plugin()

        after_s1_state = h.read_karta_state()
        after_s1_layout = h.read_layout_state()
        after_s1_vis = h.visible_workspaces()
        after_s1_foc_mon = h.focused_monitor_id()
        after_s1_win = h.active_window_title()
        after_s1_mem = h.window_membership()
        print("Scenario 1 AFTER:", after_s1_state, "vis=", after_s1_vis, "win=", after_s1_win, flush=True)

        check(after_s1_vis == before_s1_vis, f"S1 visible workspaces preserved ({after_s1_vis} vs {before_s1_vis})", failures)
        check(after_s1_state == before_s1_state, f"S1 karta bindings & coords preserved ({after_s1_state} vs {before_s1_state})", failures)
        check(after_s1_layout == before_s1_layout, f"S1 layout snapshots preserved ({after_s1_layout} vs {before_s1_layout})", failures)
        check(after_s1_mem == before_s1_mem, f"S1 window monitor/workspace membership preserved", failures)
        check(after_s1_foc_mon == before_s1_foc_mon, f"S1 focused monitor preserved ({after_s1_foc_mon} vs {before_s1_foc_mon})", failures)
        check(after_s1_win == before_s1_win, f"S1 focused window preserved ({after_s1_win!r} vs {before_s1_win!r})", failures)

        # Trigger ensureCurrentVisibleKarta() via switch_workspace r -> l and verify ZERO Frankenstein kartas!
        h.karta("switch_workspace", "r")
        h.karta("switch_workspace", "l")
        time.sleep(0.25)
        post_nav_s1_state = h.read_karta_state()
        check(
            strip_order(post_nav_s1_state) == strip_order(before_s1_state),
            f"S1 post-reload navigation preserves exact karta bindings ({post_nav_s1_state} vs {before_s1_state})",
            failures,
        )
        check(
            h.visible_workspaces() == before_s1_vis,
            f"S1 post-reload round-trip returns to exact visible workspaces ({h.visible_workspaces()} vs {before_s1_vis})",
            failures,
        )

        # ---- Scenario 2: Unload & reload while active on K2 (EMPTY MON-P!) + non-default Row 0 spine (K1!) ----
        # Visit K1 (1, 0) so Row 0's most-recently-active karta is K1 (not K0!),
        # then switch down to K2 (0, 1) where MON-P is EMPTY.
        h.karta("switch_workspace", "r")  # K1 (1, 0)
        k1_id = h.read_karta_state()["active"]
        h.karta("switch_workspace", "d")  # K2 (0, 1) - MON-P is empty!
        time.sleep(0.25)

        before_s2_state = h.read_karta_state()
        before_s2_vis = h.visible_workspaces()
        print("Scenario 2 BEFORE:", before_s2_state, "vis=", before_s2_vis, flush=True)

        h.unload_and_reload_plugin()

        after_s2_state = h.read_karta_state()
        after_s2_vis = h.visible_workspaces()
        print("Scenario 2 AFTER:", after_s2_state, "vis=", after_s2_vis, flush=True)
        check(after_s2_vis == before_s2_vis, f"S2 empty-monitor K2 visible workspaces preserved ({after_s2_vis} vs {before_s2_vis})", failures)
        check(after_s2_state == before_s2_state, f"S2 karta bindings preserved with empty active monitor ({after_s2_state} vs {before_s2_state})", failures)

        # Switch UP from K2 (0, 1): MUST land on K1 (1, 0) via persisted lastActiveOrder, NOT K0 (0, 0)!
        h.karta("switch_workspace", "u")
        time.sleep(0.25)
        landed_id = h.read_karta_state()["active"]
        check(
            landed_id == k1_id,
            f"S2 row spine lastActiveOrder preserved across reload (up from K2 landed on {landed_id}, expected K1={k1_id})",
            failures,
        )

        # ---- Scenario 3: Unload & reload while active on an EPHEMERAL empty Karta ----
        h.karta("switch_workspace", "r")  # creates ephemeral K4 at (2, 0)
        time.sleep(0.25)
        before_s3_state = h.read_karta_state()
        before_s3_vis = h.visible_workspaces()
        print("Scenario 3 BEFORE:", before_s3_state, "vis=", before_s3_vis, flush=True)
        check(len(before_s3_state["kartas"]) == 5, f"S3 setup created ephemeral 5th karta", failures)

        h.unload_and_reload_plugin()

        after_s3_state = h.read_karta_state()
        after_s3_vis = h.visible_workspaces()
        print("Scenario 3 AFTER:", after_s3_state, "vis=", after_s3_vis, flush=True)
        check(after_s3_vis == before_s3_vis, f"S3 ephemeral karta visible workspaces preserved ({after_s3_vis} vs {before_s3_vis})", failures)
        check(after_s3_state == before_s3_state, f"S3 active ephemeral karta preserved across reload ({after_s3_state} vs {before_s3_state})", failures)

        # Leaving ephemeral K4 should recycle ONLY K4 and restore K1 cleanly.
        h.karta("switch_workspace", "l")
        time.sleep(0.25)
        after_s3_leave = h.read_karta_state()
        check(
            len(after_s3_leave["kartas"]) == 4 and after_s3_leave["active"] == k1_id,
            f"S3 leaving ephemeral karta cleanly recycles it and returns to K1 (active={after_s3_leave['active']}, count={len(after_s3_leave['kartas'])})",
            failures,
        )

        # ---- Scenario 4: Hyprland config reload (`hyprctl reload`) + layout bounce (`dwindle` -> `karta`) ----
        h.karta("switch_workspace", "l")  # K0 (0, 0)
        time.sleep(0.25)
        before_s4_state = h.read_karta_state()
        before_s4_vis = h.visible_workspaces()
        before_s4_layout = h.read_layout_state()

        h.ctl("reload")
        time.sleep(0.4)
        check(h.visible_workspaces() == before_s4_vis, f"S4a hyprctl reload preserves visible workspaces ({h.visible_workspaces()} vs {before_s4_vis})", failures)
        check(h.read_karta_state() == before_s4_state, f"S4a hyprctl reload preserves karta bindings", failures)

        # Explicit layout bounce dwindle -> karta (as happens when toggling layouts or reloading configs)
        h.lua('hl.config({general={layout="dwindle"}})', delay=0.25)
        h.lua('hl.config({general={layout="karta"}})', delay=0.35)
        check(h.visible_workspaces() == before_s4_vis, f"S4b layout bounce dwindle->karta preserves visible workspaces ({h.visible_workspaces()} vs {before_s4_vis})", failures)
        check(h.read_karta_state() == before_s4_state, f"S4b layout bounce dwindle->karta preserves karta bindings", failures)
        check(h.read_layout_state() == before_s4_layout, f"S4b layout bounce dwindle->karta preserves layout snapshots", failures)

        # Verify overview open/close after all reloads still matches bindings cleanly.
        h.karta("toggle_overview", delay=0.4)
        h.karta("toggle_overview", delay=0.4)
        check(strip_order(h.read_karta_state()) == strip_order(before_s4_state), "S4c overview toggle after reloads keeps exact karta bindings", failures)
        check(h.visible_workspaces() == before_s4_vis, "S4c overview toggle after reloads keeps exact visible workspaces", failures)

        # ---- Scenario 5: Back-to-back double plugin unload+reload ----
        before_s5_state = h.read_karta_state()
        before_s5_vis = h.visible_workspaces()
        before_s5_layout = h.read_layout_state()
        h.unload_and_reload_plugin()
        h.unload_and_reload_plugin()
        check(h.visible_workspaces() == before_s5_vis, "S5 back-to-back double reload preserves visible workspaces", failures)
        check(h.read_karta_state() == before_s5_state, "S5 back-to-back double reload preserves exact karta bindings & order", failures)
        check(h.read_layout_state() == before_s5_layout, "S5 back-to-back double reload preserves layout snapshots", failures)

        if failures:
            print(f"\n--- NESTED KARTA LOG ({h.karta_log}) ---")
            if h.karta_log.is_file():
                lines = h.karta_log.read_text(errors="replace").splitlines()
                print("\n".join(lines[-80:]))

    if failures:
        print(f"\nFAILED ({len(failures)} checks):", failures, flush=True)
        return 1
    print("\nALL PLUGIN RELOAD BINDING CHECKS PASSED!", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
