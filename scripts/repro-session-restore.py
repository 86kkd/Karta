#!/usr/bin/env python3
"""End-to-end nested Hyprland reboot simulation for Karta session save & restore.

Starts isolated Hyprland instance #1 with two headless monitors (DP-LEFT, DP-RIGHT),
builds two 2D Karta workspaces with a 3-window card deck, a fullsize stack, a mark,
and a floating window, saves via `karta-session save`, shuts down instance #1,
then boots instance #2 with REVERSED monitor creation order (swapped monitor IDs),
restores via `karta-session restore`, and verifies layout, card deck order,
fullsize flag, floating window, terminal working directories, and marks.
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
KARTA_SESSION = REPO_ROOT / "scripts" / "karta-session"


class NestedHyprland:
    def __init__(self, run_dir: Path, plugin: Path | None, name: str) -> None:
        self.run_dir = run_dir
        self.plugin = plugin
        self.name = name
        self.fake_home = run_dir / f"home-{name}"
        self.fake_home.mkdir(parents=True, exist_ok=True)
        self.process: subprocess.Popen[str] | None = None
        self.instance: str | None = None
        self.wl_socket: str | None = None

    def __enter__(self) -> NestedHyprland:
        cfg = self.run_dir / f"hyprland-{self.name}.lua"
        plugin_line = f"hl.plugin.load({json.dumps(str(self.plugin))})\n" if self.plugin is not None else ""
        cfg.write_text(
            plugin_line
            + 'hl.config({general={layout="karta"},input={follow_mouse=0},'
            'animations={enabled=false},misc={disable_hyprland_logo=true,disable_splash_rendering=true}})\n',
            encoding="utf-8",
        )
        env = dict(os.environ)
        env.pop("HYPRLAND_INSTANCE_SIGNATURE", None)
        env["HOME"] = str(self.fake_home)
        log_path = self.run_dir / f"hyprland-{self.name}.log"
        self._log = log_path.open("w", encoding="utf-8")
        self.process = subprocess.Popen(["Hyprland", "-c", str(cfg)], env=env, stdout=self._log, stderr=self._log)

        for _ in range(120):
            try:
                raw = subprocess.check_output(["hyprctl", "instances", "-j"], text=True)
                instances = json.loads(raw)
            except (subprocess.CalledProcessError, ValueError):
                instances = []
            found = next((i for i in instances if i["pid"] == self.process.pid), None)
            if found:
                self.instance = found["instance"]
                self.wl_socket = found.get("wl_socket")
                break
            assert self.process.poll() is None, f"Nested Hyprland ({self.name}) exited early; see {log_path}"
            time.sleep(0.1)
        assert self.instance, f"Nested Hyprland ({self.name}) did not register an instance"
        time.sleep(0.5)
        assert not self.ctl("configerrors").strip(), self.ctl("configerrors")
        return self

    def __exit__(self, *_exc) -> None:
        if self.instance:
            try:
                self.ctl("eval", "hl.dispatch(hl.dsp.exit())")
            except subprocess.CalledProcessError:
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
        assert self.instance and self.instance != os.environ.get("HYPRLAND_INSTANCE_SIGNATURE")
        return subprocess.check_output(["hyprctl", "-i", self.instance, *args], text=True)

    def lua(self, expr: str, sleep_s: float = 0.15) -> str:
        out = self.ctl("eval", expr)
        assert not out.lower().startswith("error"), out
        time.sleep(sleep_s)
        return out

    def karta(self, fn: str, arg: str | None = None) -> None:
        if arg is None:
            self.lua(f"hl.plugin.karta.{fn}()")
        else:
            self.lua(f"hl.plugin.karta.{fn}({json.dumps(arg)})")

    def setup_monitors(self, specs: list[tuple[str, str]]) -> None:
        keep = {name for name, _ in specs}
        for name, pos in specs:
            self.ctl("output", "create", "headless", name)
            self.lua(f'hl.monitor({{output="{name}",mode="800x600@60",position="{pos}",scale=1}})')
        for mon in json.loads(self.ctl("monitors", "-j")):
            if mon["name"] not in keep:
                self.ctl("output", "remove", mon["name"])
        time.sleep(0.2)

    def wait_for_client(self, pred, timeout: float = 10.0) -> dict:
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            for c in json.loads(self.ctl("clients", "-j")):
                if pred(c):
                    return c
            time.sleep(0.1)
        raise AssertionError("Timed out waiting for client")


def read_karta_state(instance: str) -> tuple[int | None, list[tuple[int, int, int, list[tuple[int, int]]]]]:
    path = Path(os.environ.get("XDG_RUNTIME_DIR", "/tmp")) / f"karta-{instance}.state"
    active = None
    kartas: list[tuple[int, int, int, list[tuple[int, int]]]] = []
    for line in path.read_text(encoding="utf-8").splitlines():
        parts = line.split()
        if not parts:
            continue
        if parts[0] == "ACTIVE":
            active = int(parts[1])
        elif parts[0] == "KARTA":
            kartas.append((int(parts[1]), int(parts[2]), int(parts[3]), []))
        elif parts[0] == "MEMBER" and kartas:
            kartas[-1][3].append((int(parts[1]), int(parts[2])))
    return active, kartas


def read_layout_state(instance: str) -> dict[int, list[tuple[int, int, int]]]:
    """Return workspaceId -> list of (width, fullscreened, window_count) per stack."""
    path = Path(os.environ.get("XDG_RUNTIME_DIR", "/tmp")) / f"karta-layout-{instance}.state"
    by_ws: dict[int, list[tuple[int, int, int]]] = {}
    cur_ws = None
    for line in path.read_text(encoding="utf-8").splitlines():
        parts = line.split()
        if not parts:
            continue
        if parts[0] == "WORKSPACE":
            cur_ws = int(parts[1])
            by_ws.setdefault(cur_ws, [])
        elif parts[0] == "STACK" and cur_ws is not None:
            if len(parts) == 13:
                by_ws[cur_ws].append((int(parts[1]), int(parts[2]), int(parts[12])))
            else:
                by_ws[cur_ws].append((int(parts[1]), int(parts[3]), int(parts[14])))
    return by_ws


def find_shell_cwd_for_kitty(kitty_pid: int) -> str | None:
    children: dict[int, list[int]] = {}
    for entry in Path("/proc").iterdir():
        if not entry.name.isdigit():
            continue
        pid = int(entry.name)
        try:
            stat = (entry / "stat").read_text(encoding="utf-8", errors="replace")
            ppid = int(stat[stat.rfind(")") + 2 :].split()[1])
            children.setdefault(ppid, []).append(pid)
        except OSError:
            continue
    for ch in children.get(kitty_pid, []):
        try:
            raw = Path(f"/proc/{ch}/cmdline").read_bytes()
            cmd = [p.decode("utf-8", "replace") for p in raw.split(b"\0") if p]
            if cmd and Path(cmd[0]).name in {"fish", "zsh", "bash", "sh"}:
                return os.readlink(f"/proc/{ch}/cwd")
        except OSError:
            continue
    try:
        return os.readlink(f"/proc/{kitty_pid}/cwd")
    except OSError:
        return None


def check(cond: bool, msg: str) -> None:
    assert cond, f"FAIL: {msg}"
    print(f"PASS {msg}", flush=True)


def read_workspace_active_lanes(instance: str) -> dict[int, int]:
    """Return workspaceId -> activeLaneIndex from karta-layout-<instance>.state."""
    path = Path(os.environ.get("XDG_RUNTIME_DIR", "/tmp")) / f"karta-layout-{instance}.state"
    active_lanes: dict[int, int] = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[0] == "WORKSPACE":
            active_lanes[int(parts[1])] = int(parts[2])
    return active_lanes


def make_slot(
    slot_id: str,
    app_id: str,
    title: str,
    launch: dict,
    *,
    initial_app_id: str | None = None,
    initial_title: str | None = None,
) -> dict:
    return {
        "slotId": slot_id,
        "stableKey": 1000 + abs(hash(slot_id)) % 100000,
        "pid": -1,
        "appId": app_id,
        "initialAppId": initial_app_id if initial_app_id is not None else app_id,
        "title": title,
        "initialTitle": initial_title if initial_title is not None else title,
        "heightMode": 3,
        "geomY": 0,
        "geomH": 600,
        "memY": 0,
        "memH": 600,
        "marks": [],
        "launch": launch,
    }


def run_regression_scenarios(run_dir: Path, plugin: Path) -> None:
    """Live regressions reproducing the exact cross-reboot bugs seen in host logs."""
    # --- Scenario B + C: Transient hyprctl exit-6 IPC read timeout + delayed windows
    #     AND multi-lane background workspace activeLaneIndex preservation ---
    with NestedHyprland(run_dir, plugin, "regressions") as h:
        h.setup_monitors([("DP-LEFT", "0x0"), ("DP-RIGHT", "800x0")])
        time.sleep(0.3)

        reg_state = run_dir / "reg-state"
        reg_cfg = run_dir / "reg-rules.toml"
        reg_cfg.write_text(f'state_dir = {json.dumps(str(reg_state))}\n', encoding="utf-8")

        work_l0_a = run_dir / "reg_l0_a"
        work_l0_b = run_dir / "reg_l0_b"
        work_l1_late = run_dir / "reg_l1_late"
        work_k1_active = run_dir / "reg_k1_active"
        for d in (work_l0_a, work_l0_b, work_l1_late, work_k1_active):
            d.mkdir(exist_ok=True)

        # Build a tiny delayed launcher script that preserves KARTA_RESTORE_TOKEN via exec!
        delayed_launcher = run_dir / "delayed-kitty.sh"
        delayed_launcher.write_text(
            "#!/bin/sh\n"
            'delay="$1"\n'
            'workdir="$2"\n'
            'title="$3"\n'
            'sleep "$delay"\n'
            'exec kitty --directory "$workdir" --title "$title" sh -c "sleep 60"\n',
            encoding="utf-8",
        )
        delayed_launcher.chmod(0o755)

        # Build a hyprctl wrapper that injects TWO realistic exit-6 ("Couldn't read (6)")
        # timeouts on `session_restore_status` while delayed windows are still starting!
        fake_bin = run_dir / "fake-bin"
        fake_bin.mkdir(exist_ok=True)
        real_hyprctl = subprocess.check_output(["which", "hyprctl"], text=True).strip()
        counter_file = run_dir / "status-poll-count.txt"
        counter_file.write_text("0\n", encoding="utf-8")
        hyprctl_wrapper = fake_bin / "hyprctl"
        hyprctl_wrapper.write_text(
            "#!/usr/bin/env python3\n"
            "import os, sys\n"
            f"REAL = {real_hyprctl!r}\n"
            f"COUNTER = {str(counter_file)!r}\n"
            'joined = " ".join(sys.argv[1:])\n'
            'if "session_restore_status" in joined:\n'
            "    with open(COUNTER, 'r+') as fh:\n"
            "        n = int(fh.read().strip() or '0') + 1\n"
            "        fh.seek(0); fh.write(f'{n}\\n'); fh.truncate()\n"
            "    if n in (1, 2):\n"
            '        sys.stderr.write("Couldn\'t read (6)\\n")\n'
            "        sys.exit(6)\n"
            "os.execv(REAL, [REAL, *sys.argv[1:]])\n",
            encoding="utf-8",
        )
        hyprctl_wrapper.chmod(0o755)

        # Karta 0 (ws 1 on DP-LEFT, ws 2 on DP-RIGHT):
        #   ws 2 has 2 lanes, activeLaneIndex = 0 (L0 active: l0_a + l0_b; L1 inactive: l1_late).
        #   l1_late maps LAST (after the two injected exit-6 IPC timeouts!).
        # Karta 1 (ws 3 on DP-LEFT, ws 4 on DP-RIGHT) is activeKartaId = 1 (focused DP-RIGHT ws 4).
        reg_doc = {
            "version": 1,
            "activeKartaId": 1,
            "focusedMonitorName": "DP-RIGHT",
            "focusedWorkspaceId": 4,
            "monitors": [
                {"monitorId": 0, "name": "DP-LEFT", "description": "", "x": 0, "y": 0, "w": 800, "h": 600, "scale": 1.0},
                {"monitorId": 1, "name": "DP-RIGHT", "description": "", "x": 800, "y": 0, "w": 800, "h": 600, "scale": 1.0},
            ],
            "kartas": [
                {
                    "kartaId": 0,
                    "tileX": 0,
                    "tileY": 0,
                    "ephemeral": False,
                    "members": [
                        {"monitorId": 0, "monitorName": "DP-LEFT", "workspaceId": 1, "special": False},
                        {"monitorId": 1, "monitorName": "DP-RIGHT", "workspaceId": 2, "special": False},
                    ],
                },
                {
                    "kartaId": 1,
                    "tileX": 1,
                    "tileY": 0,
                    "ephemeral": False,
                    "members": [
                        {"monitorId": 0, "monitorName": "DP-LEFT", "workspaceId": 3, "special": False},
                        {"monitorId": 1, "monitorName": "DP-RIGHT", "workspaceId": 4, "special": False},
                    ],
                },
            ],
            "workspaces": [
                {
                    "workspaceId": 2,
                    "activeLaneIndex": 0,
                    "lanes": [
                        {
                            "mode": 0,
                            "ephemeral": False,
                            "activeStackIndex": 1,
                            "stacks": [
                                {
                                    "width": 2,
                                    "fullscreened": False,
                                    "maximized": False,
                                    "geom": {"x": 800, "y": 0, "w": 400, "h": 600},
                                    "memGeom": {"x": 800, "y": 0, "w": 400, "h": 600},
                                    "activeWindowIndex": 0,
                                    "windows": [
                                        make_slot(
                                            "t_l0_a",
                                            "kitty",
                                            "L0-A",
                                            {
                                                "mode": "per_window",
                                                "kind": "override",
                                                "argv": [str(delayed_launcher), "0.1", str(work_l0_a), "L0-A"],
                                                "cwd": str(work_l0_a),
                                            },
                                        )
                                    ],
                                },
                                {
                                    "width": 2,
                                    "fullscreened": False,
                                    "maximized": False,
                                    "geom": {"x": 1200, "y": 0, "w": 400, "h": 600},
                                    "memGeom": {"x": 1200, "y": 0, "w": 400, "h": 600},
                                    "activeWindowIndex": 0,
                                    "windows": [
                                        make_slot(
                                            "t_l0_b",
                                            "kitty",
                                            "L0-B",
                                            {
                                                "mode": "per_window",
                                                "kind": "override",
                                                "argv": [str(delayed_launcher), "0.2", str(work_l0_b), "L0-B"],
                                                "cwd": str(work_l0_b),
                                            },
                                        )
                                    ],
                                },
                            ],
                        },
                        {
                            "mode": 0,
                            "ephemeral": False,
                            "activeStackIndex": 0,
                            "stacks": [
                                {
                                    "width": 2,
                                    "fullscreened": False,
                                    "maximized": False,
                                    "geom": {"x": 800, "y": 600, "w": 800, "h": 600},
                                    "memGeom": {"x": 800, "y": 600, "w": 800, "h": 600},
                                    "activeWindowIndex": 0,
                                    "windows": [
                                        make_slot(
                                            "t_l1_late",
                                            "kitty",
                                            "L1-LATE",
                                            {
                                                "mode": "per_window",
                                                "kind": "override",
                                                "argv": [str(delayed_launcher), "2.2", str(work_l1_late), "L1-LATE"],
                                                "cwd": str(work_l1_late),
                                            },
                                        )
                                    ],
                                }
                            ],
                        },
                    ],
                },
                {
                    "workspaceId": 4,
                    "activeLaneIndex": 0,
                    "lanes": [
                        {
                            "mode": 0,
                            "ephemeral": False,
                            "activeStackIndex": 0,
                            "stacks": [
                                {
                                    "width": 2,
                                    "fullscreened": False,
                                    "maximized": False,
                                    "geom": {"x": 800, "y": 0, "w": 800, "h": 600},
                                    "memGeom": {"x": 800, "y": 0, "w": 800, "h": 600},
                                    "activeWindowIndex": 0,
                                    "windows": [
                                        make_slot(
                                            "t_k1_active",
                                            "kitty",
                                            "K1-ACTIVE",
                                            {
                                                "mode": "per_window",
                                                "kind": "override",
                                                "argv": [str(delayed_launcher), "0.3", str(work_k1_active), "K1-ACTIVE"],
                                                "cwd": str(work_k1_active),
                                            },
                                        )
                                    ],
                                }
                            ],
                        }
                    ],
                },
            ],
            "floatingWindows": [],
        }
        reg_session = run_dir / "reg-session.json"
        reg_session.write_text(json.dumps(reg_doc), encoding="utf-8")

        restore_env = dict(os.environ)
        restore_env["PATH"] = f"{fake_bin}:{restore_env.get('PATH', '')}"
        restore_env["HOME"] = str(h.fake_home)
        subprocess.check_call(
            [
                str(KARTA_SESSION),
                "-i",
                h.instance,
                "-c",
                str(reg_cfg),
                "restore",
                "-f",
                str(reg_session),
                "--timeout",
                "12",
                "--no-notify",
            ],
            env=restore_env,
        )
        time.sleep(0.5)

        clients = json.loads(h.ctl("clients", "-j"))
        by_title = {c["title"]: c for c in clients}
        check(
            int(counter_file.read_text(encoding="utf-8").strip()) >= 3,
            "Scenario B: hyprctl wrapper injected exit-6 timeouts and restore retried cleanly",
        )
        check(
            not (reg_state / "restore-failures.log").exists(),
            "Scenario B: no restore-failures.log written after transient exit-6 recovery",
        )
        check(
            by_title.get("L1-LATE", {}).get("workspace", {}).get("id") == 2,
            f"Scenario B: late-mapping window L1-LATE placed on ws 2 (got {by_title.get('L1-LATE', {}).get('workspace')})",
        )
        active_karta, _ = read_karta_state(h.instance)
        check(
            active_karta == 1,
            f"Scenario B: activeKartaId restored to 1 after transient exit-6 (got {active_karta})",
        )

        # Scenario C: switch left to Karta 0 (ws 2) and verify Hyprland focuses L0-B (activeLane 0),
        # NOT the late-arrived L1-LATE (lane 1)!
        h.karta("switch_workspace", "l")
        time.sleep(0.3)
        active_win = json.loads(h.ctl("activewindow", "-j"))
        check(
            active_win.get("title") == "L0-B",
            f"Scenario C: switching to background multi-lane ws 2 focused L0-B, not late L1-LATE (got {active_win.get('title')!r})",
        )
        ws_active_lanes = read_workspace_active_lanes(h.instance)
        check(
            ws_active_lanes.get(2) == 0,
            f"Scenario C: ws 2 preserved activeLaneIndex=0 after switch (got {ws_active_lanes.get(2)})",
        )

    # --- Scenario D: Multi-window singleton with generic startup title == appId ("Antigravity")
    #     where Window 1 opens first with "Antigravity" and later renames to "Beta Project - Antigravity",
    #     while Window 2 opens second ALREADY carrying "Alpha Project - Antigravity" (no title change after map) ---
    with NestedHyprland(run_dir, plugin, "singleton-title") as h:
        h.setup_monitors([("DP-LEFT", "0x0"), ("DP-RIGHT", "800x0")])
        time.sleep(0.3)

        # Script named "Antigravity" so kitty's initialTitle is literally "Antigravity",
        # then after 1.0s it sets a non-matching title ("Offline - Antigravity"),
        # proving Window 2 (which maps already carrying "Alpha Project - Antigravity"
        # and never changes title again) MUST displace Window 1 at open time!
        generic_cmd = run_dir / "Antigravity"
        generic_cmd.write_text(
            "#!/bin/sh\n"
            'printf "\\033]0;Antigravity\\007"\n'
            "sleep 1.0\n"
            'printf "\\033]0;Offline - Antigravity\\007"\n'
            "sleep 60\n",
            encoding="utf-8",
        )
        generic_cmd.chmod(0o755)

        singleton_launcher = run_dir / "launch-antigravity-singleton.sh"
        singleton_launcher.write_text(
            "#!/bin/sh\n"
            # Window 1 (actually Beta) maps FIRST with generic title "Antigravity", then updates to Beta.
            f'kitty --class antigravity {json.dumps(str(generic_cmd))} &\n'
            "sleep 0.6\n"
            # Window 2 (actually Alpha) maps SECOND ALREADY carrying its final title (and never changes title again!).
            'kitty --class antigravity --title "Alpha Project - Antigravity" sh -c "sleep 60" &\n'
            "exit 0\n",
            encoding="utf-8",
        )
        singleton_launcher.chmod(0o755)

        sing_doc = {
            "version": 1,
            "activeKartaId": 0,
            "focusedMonitorName": "DP-LEFT",
            "focusedWorkspaceId": 1,
            "monitors": [
                {"monitorId": 0, "name": "DP-LEFT", "description": "", "x": 0, "y": 0, "w": 800, "h": 600, "scale": 1.0},
                {"monitorId": 1, "name": "DP-RIGHT", "description": "", "x": 800, "y": 0, "w": 800, "h": 600, "scale": 1.0},
            ],
            "kartas": [
                {
                    "kartaId": 0,
                    "tileX": 0,
                    "tileY": 0,
                    "ephemeral": False,
                    "members": [
                        {"monitorId": 0, "monitorName": "DP-LEFT", "workspaceId": 1, "special": False},
                        {"monitorId": 1, "monitorName": "DP-RIGHT", "workspaceId": 2, "special": False},
                    ],
                },
                {
                    "kartaId": 1,
                    "tileX": 1,
                    "tileY": 0,
                    "ephemeral": False,
                    "members": [
                        {"monitorId": 0, "monitorName": "DP-LEFT", "workspaceId": 3, "special": False},
                        {"monitorId": 1, "monitorName": "DP-RIGHT", "workspaceId": 4, "special": False},
                    ],
                },
            ],
            "workspaces": [
                {
                    "workspaceId": 1,
                    "activeLaneIndex": 0,
                    "lanes": [
                        {
                            "mode": 0,
                            "ephemeral": False,
                            "activeStackIndex": 0,
                            "stacks": [
                                {
                                    "width": 2,
                                    "fullscreened": False,
                                    "maximized": False,
                                    "geom": {"x": 0, "y": 0, "w": 800, "h": 600},
                                    "memGeom": {"x": 0, "y": 0, "w": 800, "h": 600},
                                    "activeWindowIndex": 0,
                                    "windows": [
                                        make_slot(
                                            "t_alpha",
                                            "antigravity",
                                            "Alpha Project - Antigravity",
                                            {
                                                "mode": "singleton",
                                                "singleton_key": "antigravity",
                                                "kind": "singleton",
                                                "argv": [str(singleton_launcher)],
                                                "cwd": str(run_dir),
                                            },
                                            initial_title="Antigravity",
                                        )
                                    ],
                                }
                            ],
                        }
                    ],
                },
                {
                    "workspaceId": 4,
                    "activeLaneIndex": 0,
                    "lanes": [
                        {
                            "mode": 0,
                            "ephemeral": False,
                            "activeStackIndex": 0,
                            "stacks": [
                                {
                                    "width": 2,
                                    "fullscreened": False,
                                    "maximized": False,
                                    "geom": {"x": 800, "y": 0, "w": 800, "h": 600},
                                    "memGeom": {"x": 800, "y": 0, "w": 800, "h": 600},
                                    "activeWindowIndex": 0,
                                    "windows": [
                                        make_slot(
                                            "t_beta",
                                            "antigravity",
                                            "Beta Project - Antigravity",
                                            {
                                                "mode": "singleton",
                                                "singleton_key": "antigravity",
                                                "kind": "singleton",
                                                "argv": [str(singleton_launcher)],
                                                "cwd": str(run_dir),
                                            },
                                            initial_title="Antigravity",
                                        )
                                    ],
                                }
                            ],
                        }
                    ],
                },
            ],
            "floatingWindows": [],
        }
        sing_session = run_dir / "singleton-session.json"
        sing_session.write_text(json.dumps(sing_doc), encoding="utf-8")

        sing_env = dict(os.environ)
        sing_env["HOME"] = str(h.fake_home)
        subprocess.check_call(
            [
                str(KARTA_SESSION),
                "-i",
                h.instance,
                "restore",
                "-f",
                str(sing_session),
                "--timeout",
                "12",
                "--no-notify",
            ],
            env=sing_env,
        )
        time.sleep(0.5)

        clients = json.loads(h.ctl("clients", "-j"))
        by_title = {c["title"]: c for c in clients}
        check(
            by_title.get("Alpha Project - Antigravity", {}).get("workspace", {}).get("id") == 1,
            f"Scenario D: Alpha Project - Antigravity landed on ws 1 (got {by_title.get('Alpha Project - Antigravity', {}).get('workspace')})",
        )
        check(
            by_title.get("Offline - Antigravity", {}).get("workspace", {}).get("id") == 4,
            f"Scenario D: displaced generic window landed on ws 4 (got {by_title.get('Offline - Antigravity', {}).get('workspace')})",
        )

        # Scenario E: `karta-session save --auto` must skip without overwriting the snapshot
        # while `begin_session_restore` is active on live Hyprland 0.57.2!
        sentinel_session = run_dir / "autosave-sentinel.json"
        sentinel_payload = '{"sentinel": "preserve-during-restore"}\n'
        sentinel_session.write_text(sentinel_payload, encoding="utf-8")
        probe_plan = run_dir / "probe-active.plan"
        probe_plan.write_text(
            "KARTA_SESSION_PLAN 1\n"
            "ACTIVE_KARTA 0\n"
            "FOCUSED DP-LEFT 1\n"
            "KARTA 0 0 0 0\n"
            "MEMBER 0 DP-LEFT 1 0\n"
            "MEMBER 1 DP-RIGHT 2 0\n",
            encoding="utf-8",
        )
        h.lua(f"hl.plugin.karta.begin_session_restore({json.dumps(str(probe_plan))})")
        try:
            subprocess.check_call(
                [
                    str(KARTA_SESSION),
                    "-i",
                    h.instance,
                    "save",
                    "--auto",
                    "-o",
                    str(sentinel_session),
                ],
                env=sing_env,
            )
            check(
                sentinel_session.read_text(encoding="utf-8") == sentinel_payload,
                "Scenario E: save --auto skipped without overwriting snapshot while session_restore is active",
            )
        finally:
            h.lua("hl.plugin.karta.cancel_session_restore()")

    # Scenario F: Live nested Hyprland WITHOUT karta.so loaded (simulates post-upgrade ABI mismatch).
    # Verify `restore` fails fast cleanly with `plugin_abi_mismatch` (no traceback/exit-7 retry storm),
    # `save --auto` skips cleanly with rc=0, and `prompt` surfaces the ABI error instead of a doomed menu.
    with NestedHyprland(run_dir, None, "no_plugin") as h_no:
        h_no.setup_monitors([("DP-LEFT", "0x0")])
        time.sleep(0.2)

        plugins = json.loads(h_no.ctl("plugin", "list", "-j"))
        check(plugins == [], f"Scenario F: nested Hyprland started with no plugins loaded (got {plugins})")

        ver = json.loads(h_no.ctl("version", "-j"))
        running_abi = str(ver.get("abiHash") or "")
        stale_abi = running_abi.replace("_hg_0.9_", "_hg_0.8_") if "_hg_0.9_" in running_abi else (running_abi + "_stale")

        fake_pm_dir = run_dir / "fake-hyprpm-cache"
        fake_pm_dir.mkdir(parents=True, exist_ok=True)
        (fake_pm_dir / "state.toml").write_text(f"[state]\nhash = '{stale_abi}'\n", encoding="utf-8")

        no_plugin_state = run_dir / "no-plugin-state"
        no_plugin_cfg = run_dir / "no-plugin-rules.toml"
        no_plugin_cfg.write_text(
            f"state_dir = {json.dumps(str(no_plugin_state))}\nplugin_wait_sec = 0.2\n",
            encoding="utf-8",
        )
        no_plugin_session = run_dir / "no-plugin-session.json"
        no_plugin_session.write_text(
            json.dumps(
                {
                    "version": 1,
                    "savedAt": "2027-01-02T13:42:40+08:00",
                    "activeKartaId": 0,
                    "kartas": [{"kartaId": 0, "tileX": 0, "tileY": 0, "ephemeral": False, "members": []}],
                    "workspaces": [
                        {
                            "workspaceId": 1,
                            "activeLaneIndex": 0,
                            "lanes": [
                                {
                                    "mode": 0,
                                    "ephemeral": False,
                                    "activeStackIndex": 0,
                                    "stacks": [
                                        {
                                            "width": 2,
                                            "fullscreened": False,
                                            "maximized": False,
                                            "geom": {"x": 0, "y": 0, "w": 800, "h": 600},
                                            "memGeom": {"x": 0, "y": 0, "w": 800, "h": 600},
                                            "activeWindowIndex": 0,
                                            "windows": [
                                                make_slot(
                                                    "t0",
                                                    "kitty",
                                                    "shell",
                                                    {"mode": "per_window", "kind": "generic", "argv": ["/bin/true"], "cwd": str(run_dir)},
                                                )
                                            ],
                                        }
                                    ],
                                }
                            ],
                        }
                    ],
                    "floatingWindows": [],
                }
            ),
            encoding="utf-8",
        )
        no_plugin_env = dict(os.environ)
        no_plugin_env["HOME"] = str(h_no.fake_home)
        no_plugin_env["KARTA_HYPRPM_CACHE_DIR"] = str(fake_pm_dir)

        res_restore = subprocess.run(
            [
                str(KARTA_SESSION),
                "-i",
                h_no.instance,
                "-c",
                str(no_plugin_cfg),
                "restore",
                "-f",
                str(no_plugin_session),
            ],
            env=no_plugin_env,
            text=True,
            capture_output=True,
        )
        check(res_restore.returncode == 1, f"Scenario F: restore exits 1 cleanly without karta plugin (got {res_restore.returncode})")
        check("Traceback" not in res_restore.stderr, f"Scenario F: no Python traceback on missing plugin ({res_restore.stderr})")
        check("hyprpm update -f && hyprpm reload" in res_restore.stderr, f"Scenario F: actionable hyprpm hint in stderr ({res_restore.stderr})")
        no_plugin_log = (no_plugin_state / "restore-failures.log").read_text(encoding="utf-8")
        check("reason=plugin_abi_mismatch" in no_plugin_log, f"Scenario F: failure log records plugin_abi_mismatch ({no_plugin_log})")

        sentinel_before = no_plugin_session.read_text(encoding="utf-8")
        res_save = subprocess.run(
            [
                str(KARTA_SESSION),
                "-i",
                h_no.instance,
                "-c",
                str(no_plugin_cfg),
                "save",
                "--auto",
                "-o",
                str(no_plugin_session),
            ],
            env=no_plugin_env,
            text=True,
            capture_output=True,
        )
        check(res_save.returncode == 0, f"Scenario F: save --auto skips cleanly with rc=0 (got {res_save.returncode}: {res_save.stderr})")
        check(no_plugin_session.read_text(encoding="utf-8") == sentinel_before, "Scenario F: save --auto did not touch session.json")

        res_prompt = subprocess.run(
            [
                str(KARTA_SESSION),
                "-i",
                h_no.instance,
                "-c",
                str(no_plugin_cfg),
                "prompt",
                "-f",
                str(no_plugin_session),
                "--ui",
                "auto",
            ],
            env=no_plugin_env,
            text=True,
            capture_output=True,
        )
        check(res_prompt.returncode == 1, f"Scenario F: prompt exits 1 cleanly without blocking on ABI mismatch (got {res_prompt.returncode})")
        check("hyprpm update -f && hyprpm reload" in res_prompt.stderr, f"Scenario F: prompt prints ABI fix command ({res_prompt.stderr})")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--plugin", type=Path, default=REPO_ROOT / "Debug" / "karta.so")
    args = parser.parse_args()
    plugin = args.plugin.resolve()
    assert plugin.is_file(), f"Missing plugin: {plugin}"

    run_dir = Path(tempfile.mkdtemp(prefix="karta-session-repro-"))
    print(f"Artifacts: {run_dir}", flush=True)
    session_file = run_dir / "session.json"
    dirs = {}
    for label in ("deck_a", "deck_b", "deck_c", "full_d", "float_e"):
        d = run_dir / f"work_{label}"
        d.mkdir()
        dirs[label] = str(d)

    # --- Phase 1: build rich multi-karta desktop and save session ---
    with NestedHyprland(run_dir, plugin, "before") as h1:
        h1.setup_monitors([("DP-LEFT", "0x0"), ("DP-RIGHT", "800x0")])
        h1.lua('hl.dispatch(hl.dsp.focus({monitor="DP-LEFT"}))')

        # Karta 0 / DP-LEFT: 3-window card deck (deck_a, deck_b, deck_c)
        for idx, label in enumerate(("deck_a", "deck_b", "deck_c"), start=1):
            work_dir = dirs[label]
            h1.lua(
                f'hl.dispatch(hl.dsp.exec_cmd({json.dumps(f"kitty --directory {work_dir}")}))',
                sleep_s=0.2,
            )
            h1.wait_for_client(lambda _c, target=idx: len(json.loads(h1.ctl("clients", "-j"))) >= target)
            if idx > 1:
                h1.karta("move_window", "l")
        ws_deck_before = json.loads(h1.ctl("activeworkspace", "-j"))["id"]
        layout_before = read_layout_state(h1.instance)
        check(
            len(layout_before.get(ws_deck_before, [])) == 1 and layout_before[ws_deck_before][0][2] == 3,
            f"phase 1 built 3-window card stack on ws {ws_deck_before} (got {layout_before.get(ws_deck_before)})",
        )
        # Mark active window in deck as "hero"
        h1.karta("marks_add", "hero")

        # Switch to Karta 1 (right), focus DP-RIGHT, open full_d and expand fullsize!
        h1.karta("switch_workspace", "r")
        h1.lua('hl.dispatch(hl.dsp.focus({monitor="DP-RIGHT"}))')
        full_dir = dirs["full_d"]
        h1.lua(
            f'hl.dispatch(hl.dsp.exec_cmd({json.dumps(f"kitty --directory {full_dir}")}))',
            sleep_s=0.2,
        )
        h1.wait_for_client(lambda _c: len(json.loads(h1.ctl("clients", "-j"))) >= 4)
        h1.karta("toggle_fullscreen")
        ws_full_before = json.loads(h1.ctl("activeworkspace", "-j"))["id"]

        # Also open a floating window on Karta 1 / DP-LEFT
        float_dir = dirs["float_e"]
        h1.lua('hl.dispatch(hl.dsp.focus({monitor="DP-LEFT"}))')
        h1.lua(
            f'hl.dispatch(hl.dsp.exec_cmd({json.dumps(f"kitty --directory {float_dir}")}, {{floating=true}}))',
            sleep_s=0.2,
        )
        h1.wait_for_client(lambda c: c.get("floating") is True)
        # Keep Karta 1 active as the saved active Karta!
        time.sleep(0.3)

        subprocess.check_call(
            [str(KARTA_SESSION), "-i", h1.instance, "save", "-o", str(session_file)],
            env={**os.environ, "HOME": str(h1.fake_home)},
        )
        saved = json.loads(session_file.read_text(encoding="utf-8"))
        check(len(saved["kartas"]) == 2, f"saved 2 kartas (got {len(saved['kartas'])})")
        check(len(saved["floatingWindows"]) == 1, "saved 1 floating window")
        saved_cwds = {
            (w.get("launch") or {}).get("cwd")
            for ws in saved["workspaces"]
            for ln in ws["lanes"]
            for st in ln["stacks"]
            for w in st["windows"]
        } | {(fw.get("launch") or {}).get("cwd") for fw in saved["floatingWindows"]}
        check(set(dirs.values()).issubset(saved_cwds), f"saved all 5 terminal working dirs: {saved_cwds}")

    # --- Phase 2: boot fresh Hyprland with SWAPPED monitor creation order and restore ---
    with NestedHyprland(run_dir, plugin, "after") as h2:
        # Reverse order: DP-RIGHT gets monitor id 0, DP-LEFT gets monitor id 1!
        h2.setup_monitors([("DP-RIGHT", "800x0"), ("DP-LEFT", "0x0")])
        time.sleep(0.3)

        subprocess.check_call(
            [
                str(KARTA_SESSION),
                "-i",
                h2.instance,
                "restore",
                "-f",
                str(session_file),
                "--timeout",
                "15",
                "--no-notify",
            ],
            env={**os.environ, "HOME": str(h2.fake_home)},
        )
        time.sleep(0.5)

        clients = json.loads(h2.ctl("clients", "-j"))
        monitors_by_id = {m["id"]: m["name"] for m in json.loads(h2.ctl("monitors", "-j"))}
        check(len(clients) == 5, f"restored all 5 windows (got {len(clients)})")

        active_karta, kartas_after = read_karta_state(h2.instance)
        check(len(kartas_after) == 2, f"restored 2 kartas (got {len(kartas_after)})")
        check(active_karta == saved["activeKartaId"], f"restored activeKartaId={active_karta}")

        # Verify connector-name remapping: full_d must be on DP-RIGHT even though monitor IDs swapped!
        full_clients = [c for c in clients if c["workspace"]["id"] == ws_full_before and not c["floating"]]
        check(len(full_clients) == 1, "full_d restored to its saved workspace")
        check(
            monitors_by_id.get(full_clients[0]["monitor"]) == "DP-RIGHT",
            f"full_d remapped onto DP-RIGHT despite swapped monitor IDs (got {monitors_by_id.get(full_clients[0]['monitor'])})",
        )

        # Verify 3-window card stack reconstructed on DP-LEFT!
        deck_clients = [c for c in clients if c["workspace"]["id"] == ws_deck_before and not c["floating"]]
        check(len(deck_clients) == 3, f"all 3 deck windows restored to ws {ws_deck_before}")
        check(
            all(monitors_by_id.get(c["monitor"]) == "DP-LEFT" for c in deck_clients),
            "all 3 deck windows live on DP-LEFT despite swapped monitor IDs",
        )
        layout_after = read_layout_state(h2.instance)
        check(
            len(layout_after.get(ws_deck_before, [])) == 1 and layout_after[ws_deck_before][0][2] == 3,
            f"3-window card deck structure preserved on ws {ws_deck_before} (got {layout_after.get(ws_deck_before)})",
        )
        check(
            len(layout_after.get(ws_full_before, [])) == 1 and layout_after[ws_full_before][0][1] == 1,
            f"fullsize stack flag preserved on ws {ws_full_before} (got {layout_after.get(ws_full_before)})",
        )

        # Verify floating window preserved!
        floating_after = [c for c in clients if c["floating"]]
        check(len(floating_after) == 1, "floating window restored as floating")

        # Verify every restored kitty opened in its exact saved cwd!
        restored_cwds = {find_shell_cwd_for_kitty(c["pid"]) for c in clients}
        check(set(dirs.values()).issubset(restored_cwds), f"restored all 5 terminal cwds: {restored_cwds}")

        # Verify Karta mark "hero" visits a deck window on ws_deck_before!
        h2.karta("marks_visit", "hero")
        active_win = json.loads(h2.ctl("activewindow", "-j"))
        check(
            active_win.get("workspace", {}).get("id") == ws_deck_before,
            f"mark 'hero' jumped back to deck workspace {ws_deck_before}",
        )

        # Verify unseen/failing app writes restore-failures.log and triggers native Hyprland notify!
        fail_cfg = run_dir / "fail-rules.toml"
        fail_state_dir = run_dir / "fail-state"
        fail_cfg.write_text(f'state_dir = {json.dumps(str(fail_state_dir))}\n', encoding="utf-8")
        fail_session = run_dir / "fail-session.json"
        fail_doc = json.loads(session_file.read_text(encoding="utf-8"))
        fail_doc["workspaces"] = [
            {
                "workspaceId": 99,
                "activeLaneIndex": 0,
                "lanes": [
                    {
                        "mode": 0,
                        "ephemeral": False,
                        "activeStackIndex": 0,
                        "stacks": [
                            {
                                "width": 2,
                                "fullscreened": False,
                                "maximized": False,
                                "geom": {"x": 0, "y": 0, "w": 400, "h": 600},
                                "memGeom": {"x": 0, "y": 0, "w": 400, "h": 600},
                                "activeWindowIndex": 0,
                                "windows": [
                                    {
                                        "slotId": "t_bad",
                                        "stableKey": 999,
                                        "pid": -1,
                                        "appId": "unseen-demo-app",
                                        "initialAppId": "unseen-demo-app",
                                        "title": "Unseen Demo",
                                        "initialTitle": "Unseen Demo",
                                        "heightMode": 3,
                                        "geomY": 0,
                                        "geomH": 600,
                                        "memY": 0,
                                        "memH": 600,
                                        "marks": [],
                                        "launch": {
                                            "mode": "per_window",
                                            "kind": "generic",
                                            "argv": ["/nonexistent/unseen-demo-app"],
                                            "cwd": str(run_dir),
                                        },
                                    }
                                ],
                            }
                        ],
                    }
                ],
            }
        ]
        fail_doc["floatingWindows"] = []
        fail_session.write_text(json.dumps(fail_doc), encoding="utf-8")
        subprocess.check_call(
            [
                str(KARTA_SESSION),
                "-i",
                h2.instance,
                "-c",
                str(fail_cfg),
                "restore",
                "-f",
                str(fail_session),
                "--timeout",
                "4",
            ]
        )
        fail_log = fail_state_dir / "restore-failures.log"
        check(fail_log.is_file(), "restore-failures.log created for failed unseen app")
        log_text = fail_log.read_text(encoding="utf-8")
        check(
            "[unseen-app]" in log_text and "unseen-demo-app" in log_text and "reason=spawn_failed" in log_text,
            "restore-failures.log records unseen app tag, appId, and spawn_failed reason",
        )
        notify_res = h2.ctl("notify", "0", "3000", "rgb(f5a97f)", "[karta-session] verify native notify").strip()
        check(notify_res == "ok", f"native hyprctl notify accepted (got {notify_res!r})")

    run_regression_scenarios(run_dir, plugin)

    print("ALL SESSION SAVE/RESTORE CHECKS PASSED!", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
