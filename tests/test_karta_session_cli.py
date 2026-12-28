#!/usr/bin/env python3
"""Unit tests for scripts/karta-session pure helpers (no Hyprland needed)."""

from __future__ import annotations

from collections import Counter
from importlib.machinery import SourceFileLoader
import json
from pathlib import Path
import tempfile
import unittest
from unittest import mock


SCRIPT_PATH = Path(__file__).resolve().parents[1] / "scripts" / "karta-session"
mod = SourceFileLoader("karta_session_mod", str(SCRIPT_PATH)).load_module()


class KartaSessionCliTests(unittest.TestCase):
    def test_escape_plan_field(self) -> None:
        self.assertEqual(mod.escape_plan_field(""), "-")
        self.assertEqual(mod.escape_plan_field("-"), "%2D")
        self.assertEqual(mod.escape_plan_field("a b"), "a%20b")
        self.assertEqual(mod.escape_plan_field("100% ok"), "100%25%20ok")
        self.assertEqual(mod.escape_plan_field("Wet Lab · 模型对比"), "Wet%20Lab%20·%20模型对比")

    def test_clean_exe_path(self) -> None:
        self.assertEqual(mod.clean_exe_path("/usr/lib/firefox/firefox (deleted)"), "/usr/lib/firefox/firefox")
        self.assertEqual(mod.clean_exe_path("/usr/bin/kitty"), "/usr/bin/kitty")

    def test_detect_kicad_launch(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "bms_v2.kicad_pro").write_text("{}")
            (root / "bms_v2.kicad_sch").write_text("")
            (root / "bms_v2.kicad_pcb").write_text("")

            proj = mod.detect_kicad_launch(str(root), "bms_v2 — KiCad 10.0")
            self.assertIsNotNone(proj)
            self.assertEqual(proj["argv"], ["kicad", str(root / "bms_v2.kicad_pro")])

            with mock.patch.object(mod.shutil, "which", return_value="/usr/bin/eeschema"):
                sch = mod.detect_kicad_launch(str(root), "bms_v2 — Schematic Editor")
                self.assertEqual(sch["argv"], ["eeschema", str(root / "bms_v2.kicad_sch")])

            with mock.patch.object(mod.shutil, "which", return_value="/usr/bin/pcbnew"):
                pcb = mod.detect_kicad_launch(str(root), "bms_v2 — PCB Editor")
                self.assertEqual(pcb["argv"], ["pcbnew", str(root / "bms_v2.kicad_pcb")])

    def test_detect_kicad_hierarchical_subsheet_prefers_root_schematic(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "HSLink_Iso.kicad_pro").write_text("{}")
            (root / "HSLink_Iso.kicad_sch").write_text("")
            (root / "01_MCU_USB.kicad_sch").write_text("")

            with mock.patch.object(mod.shutil, "which", return_value="/usr/bin/eeschema"):
                sch = mod.detect_kicad_launch(
                    str(root),
                    "*01_MCU_USB [HSLink_Iso/1. MCU & USB Host (HPM5301IEG1)] — Schematic Editor",
                    app_lower="org.kicad.kicad",
                )
                self.assertIsNotNone(sch)
                self.assertEqual(sch["argv"], ["eeschema", str(root / "HSLink_Iso.kicad_sch")])

                # Standalone eeschema stuck on "untitled [Unsaved]" still recovers root schematic from cwd.
                stuck = mod.detect_kicad_launch(
                    str(root),
                    "untitled [Unsaved] — Schematic Editor",
                    app_lower="org.kicad.eeschema",
                )
                self.assertIsNotNone(stuck)
                self.assertEqual(stuck["argv"], ["eeschema", str(root / "HSLink_Iso.kicad_sch")])

            # Legacy polluted argv pointing to a sub-sheet normalizes to root schematic.
            normalized = mod.normalize_kicad_launch_argv(
                ["eeschema", str(root / "01_MCU_USB.kicad_sch")],
                str(root),
            )
            self.assertEqual(normalized, ["eeschema", str(root / "HSLink_Iso.kicad_sch")])

    def test_kicad_transient_dialogs_filtered_and_duplicates_deduped(self) -> None:
        self.assertTrue(mod.is_kicad_transient_dialog("eeschema", "File Open Warning"))
        self.assertTrue(mod.is_kicad_transient_dialog("org.kicad.eeschema", "Auto-Save Recovery"))
        self.assertTrue(mod.is_kicad_transient_dialog("kicad", "Load Schematic"))
        self.assertFalse(mod.is_kicad_transient_dialog("org.kicad.eeschema", "bms_v2 — Schematic Editor"))

        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "HSLink_Iso.kicad_pro").write_text("{}")
            (root / "HSLink_Iso.kicad_sch").write_text("")
            (root / "01_MCU_USB.kicad_sch").write_text("")

            doc = {
                "version": 1,
                "activeKartaId": 0,
                "focusedMonitorName": "DP-3",
                "focusedWorkspaceId": 29,
                "kartas": [
                    {
                        "kartaId": 0,
                        "tileX": 0,
                        "tileY": 0,
                        "ephemeral": False,
                        "members": [{"monitorId": 1, "monitorName": "DP-3", "workspaceId": 29, "special": False}],
                    }
                ],
                "workspaces": [
                    {
                        "workspaceId": 29,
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
                                        "geom": {"x": 0, "y": 0, "w": 1000, "h": 800},
                                        "memGeom": {"x": 0, "y": 0, "w": 500, "h": 800},
                                        "activeWindowIndex": 0,
                                        "windows": [
                                            {
                                                "slotId": "t38",
                                                "appId": "org.kicad.eeschema",
                                                "initialAppId": "org.kicad.eeschema",
                                                "title": "untitled [Unsaved] — Schematic Editor",
                                                "initialTitle": "untitled [Unsaved] — Schematic Editor",
                                                "marks": [],
                                                "launch": {
                                                    "mode": "per_window",
                                                    "argv": ["eeschema", str(root / "01_MCU_USB.kicad_sch")],
                                                    "cwd": str(root),
                                                },
                                            },
                                            {
                                                "slotId": "t40",
                                                "appId": "org.kicad.kicad",
                                                "initialAppId": "org.kicad.kicad",
                                                "title": "HSLink_Iso — Schematic Editor",
                                                "initialTitle": "HSLink_Iso — Schematic Editor",
                                                "marks": [],
                                                "launch": {
                                                    "mode": "per_window",
                                                    "argv": ["eeschema", str(root / "HSLink_Iso.kicad_sch")],
                                                    "cwd": str(root),
                                                },
                                            },
                                            {
                                                "slotId": "t32",
                                                "appId": "kicad",
                                                "initialAppId": "kicad",
                                                "title": "File Open Warning",
                                                "initialTitle": "File Open Warning",
                                                "marks": [],
                                                "launch": {
                                                    "mode": "per_window",
                                                    "argv": ["kicad", str(root / "HSLink_Iso.kicad_pro")],
                                                    "cwd": str(root),
                                                },
                                            },
                                        ],
                                    }
                                ],
                            }
                        ],
                    }
                ],
                "floatingWindows": [
                    {
                        "slotId": "f0",
                        "workspaceId": 1,
                        "special": False,
                        "specialName": "",
                        "appId": "eeschema",
                        "initialAppId": "eeschema",
                        "title": "File Open Warning",
                        "initialTitle": "File Open Warning",
                        "box": {"x": 10, "y": 10, "w": 400, "h": 200},
                        "marks": [],
                        "launch": {"mode": "per_window", "argv": ["eeschema", str(root / "HSLink_Iso.kicad_sch")], "cwd": str(root)},
                    }
                ],
            }

            skipped = mod.collect_skipped_restore_slots(doc)
            self.assertIn("t32", skipped)
            self.assertIn("f0", skipped)
            self.assertIn("t38", skipped)  # duplicate placeholder dropped in favor of real t40
            self.assertNotIn("t40", skipped)

            plan = mod.generate_restore_plan_text(doc, skipped)
            self.assertIn("SLOT t40 ", plan)
            self.assertNotIn("SLOT t38 ", plan)
            self.assertNotIn("SLOT t32 ", plan)
            self.assertNotIn("FLOAT f0 ", plan)

    def test_clean_stale_kicad_lockfiles_safety(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            proj_free = root / "free_proj"
            proj_busy = root / "busy_proj"
            proj_remote = root / "remote_proj"
            for d in (proj_free, proj_busy, proj_remote):
                d.mkdir()

            free_sch = proj_free / "board.kicad_sch"
            free_sch.write_text("")
            free_lck = proj_free / "~board.kicad_sch.lck"
            free_pro_lck = proj_free / "~board.kicad_pro.lck"
            free_lck.write_text(json.dumps({"hostname": "myhost", "username": "alice"}))
            free_pro_lck.write_text(json.dumps({"hostname": "myhost", "username": "alice"}))

            busy_sch = proj_busy / "busy.kicad_sch"
            busy_sch.write_text("")
            busy_lck = proj_busy / "~busy.kicad_sch.lck"
            busy_lck.write_text(json.dumps({"hostname": "myhost", "username": "alice"}))

            remote_sch = proj_remote / "remote.kicad_sch"
            remote_sch.write_text("")
            remote_lck = proj_remote / "~remote.kicad_sch.lck"
            remote_lck.write_text(json.dumps({"hostname": "other-host", "username": "alice"}))

            fake_tree = mock.Mock()
            fake_tree.procs = {
                999: mod.ProcInfo(
                    pid=999,
                    ppid=1,
                    comm="eeschema",
                    cmdline=["eeschema", str(busy_sch)],
                    exe="/usr/bin/eeschema",
                    cwd=str(proj_busy),
                )
            }

            launches = [
                ("t1", ["eeschema", str(free_sch)], str(proj_free)),
                ("t2", ["eeschema", str(busy_sch)], str(proj_busy)),
                ("t3", ["eeschema", str(remote_sch)], str(proj_remote)),
            ]
            removed = mod.clean_stale_kicad_lockfiles(
                launches,
                tree=fake_tree,
                hostname="myhost",
                username="alice",
            )
            self.assertEqual(set(removed), {free_lck.resolve(), free_pro_lck.resolve()})
            self.assertFalse(free_lck.exists())
            self.assertFalse(free_pro_lck.exists())
            self.assertTrue(busy_lck.exists(), "live project lockfile must not be removed")
            self.assertTrue(remote_lck.exists(), "foreign host lockfile must not be removed")

    def test_build_terminal_argv_modes(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            cfg = dict(mod.DEFAULT_CONFIG)
            cfg["auto_run_commands"] = ["pnpm docs:dev"]

            # 1. Plain shell in directory
            argv = mod.build_terminal_argv(
                {"terminal": "kitty", "cwd": tmp, "shell": "/usr/bin/fish"},
                cfg,
                Counter(),
                include_commands=False,
                resume_ai=True,
            )
            self.assertEqual(argv, ["kitty", "--directory", tmp])

            # 2. agy with exact conversation UUID
            with mock.patch.object(mod.shutil, "which", return_value="/usr/bin/agy"):
                argv = mod.build_terminal_argv(
                    {
                        "terminal": "kitty",
                        "cwd": tmp,
                        "shell": "/usr/bin/fish",
                        "ai_session": {"tool": "agy", "conversation_id": "d21c6bd9-aa27-4a8c-916d-44be823884b4"},
                    },
                    cfg,
                    Counter(),
                    include_commands=False,
                    resume_ai=True,
                )
                self.assertIn("agy --resume d21c6bd9-aa27-4a8c-916d-44be823884b4; exec /usr/bin/fish", argv[-1])

            # 3. Single vs multiple pi instances in same cwd
            with mock.patch.object(mod.shutil, "which", return_value="/usr/bin/pi"):
                single = mod.build_terminal_argv(
                    {"terminal": "kitty", "cwd": tmp, "shell": "/usr/bin/fish", "ai_session": {"tool": "pi"}},
                    cfg,
                    Counter({tmp: 1}),
                    include_commands=False,
                    resume_ai=True,
                )
                self.assertIn("pi --continue;", single[-1])

                multi = mod.build_terminal_argv(
                    {"terminal": "kitty", "cwd": tmp, "shell": "/usr/bin/fish", "ai_session": {"tool": "pi"}},
                    cfg,
                    Counter({tmp: 4}),
                    include_commands=False,
                    resume_ai=True,
                )
                self.assertIn("pi --resume;", multi[-1])

            # 4. Allowlisted foreground command vs safe hint-only command
            allowed = mod.build_terminal_argv(
                {"terminal": "kitty", "cwd": tmp, "shell": "/usr/bin/fish", "foreground_cmd": ["pnpm", "docs:dev"]},
                cfg,
                Counter(),
                include_commands=False,
                resume_ai=True,
            )
            self.assertIn("pnpm docs:dev; exec /usr/bin/fish", allowed[-1])

            hint_only = mod.build_terminal_argv(
                {"terminal": "kitty", "cwd": tmp, "shell": "/usr/bin/fish", "foreground_cmd": ["rm", "-rf", "foo"]},
                cfg,
                Counter(),
                include_commands=False,
                resume_ai=True,
            )
            self.assertIn("[karta-session] previous command:", hint_only[-1])
            self.assertNotIn("rm -rf foo;", hint_only[-1])

    def test_generate_restore_plan_skips_ignored_slots(self) -> None:
        doc = {
            "version": 1,
            "activeKartaId": 0,
            "focusedMonitorName": "DP-3",
            "focusedWorkspaceId": 2,
            "kartas": [
                {
                    "kartaId": 0,
                    "tileX": 0,
                    "tileY": 0,
                    "ephemeral": False,
                    "members": [{"monitorId": 1, "monitorName": "DP-3", "workspaceId": 2, "special": False}],
                }
            ],
            "workspaces": [
                {
                    "workspaceId": 2,
                    "activeLaneIndex": 0,
                    "lanes": [
                        {
                            "mode": 0,
                            "ephemeral": False,
                            "activeStackIndex": 0,
                            "stacks": [
                                {
                                    "width": 2,
                                    "fullscreened": True,
                                    "maximized": False,
                                    "geom": {"x": 0, "y": 0, "w": 1000, "h": 800},
                                    "memGeom": {"x": 0, "y": 0, "w": 500, "h": 800},
                                    "activeWindowIndex": 0,
                                    "windows": [
                                        {
                                            "slotId": "t0",
                                            "appId": "kitty",
                                            "initialAppId": "kitty",
                                            "title": "my shell",
                                            "initialTitle": "kitty",
                                            "marks": ["hero"],
                                            "launch": {"mode": "terminal"},
                                        },
                                        {
                                            "slotId": "t1",
                                            "appId": "rofi",
                                            "initialAppId": "rofi",
                                            "title": "rofi",
                                            "initialTitle": "rofi",
                                            "marks": [],
                                            "launch": {"mode": "ignore"},
                                        },
                                    ],
                                }
                            ],
                        }
                    ],
                }
            ],
            "floatingWindows": [],
        }
        plan = mod.generate_restore_plan_text(doc)
        self.assertIn("KARTA_SESSION_PLAN 1", plan)
        self.assertIn("SLOT t0 kitty kitty my%20shell kitty", plan)
        self.assertIn("MARK hero", plan)
        self.assertNotIn("SLOT t1", plan)

    def test_failure_log_and_hyprland_notification_format(self) -> None:
        cfg = dict(mod.DEFAULT_CONFIG)
        unseen_slot = {
            "slotId": "t9",
            "appId": "mystery-cad-app",
            "title": "Untitled",
            "launch": {"mode": "per_window", "kind": "generic", "argv": ["/opt/mystery/cad"]},
        }
        self.assertTrue(mod.is_unseen_app_launch(unseen_slot, cfg))

        known_slot = {
            "slotId": "t1",
            "appId": "firefox",
            "title": "Home",
            "launch": {"mode": "singleton", "kind": "singleton", "argv": ["firefox"]},
        }
        self.assertFalse(mod.is_unseen_app_launch(known_slot, cfg))

        with tempfile.TemporaryDirectory() as tmp:
            log_path = Path(tmp) / "restore-failures.log"
            failures = [
                {
                    "slotId": "t9",
                    "workspaceId": 4,
                    "appId": "mystery-cad-app",
                    "title": "Board v1",
                    "mode": "per_window",
                    "argv": ["/opt/mystery/cad"],
                    "cwd": tmp,
                    "unseen": True,
                    "reason": "spawn_failed",
                    "detail": "FileNotFoundError: No such file",
                }
            ]
            mod.append_restore_failure_log(log_path, Path(tmp) / "session.json", 4, 5, failures)
            content = log_path.read_text(encoding="utf-8")
            self.assertIn("[unseen-app]", content)
            self.assertIn("reason=spawn_failed", content)
            self.assertIn("mystery-cad-app", content)
            self.assertIn("[class_commands]", content)

            msg = mod.build_failure_notify_message(4, 5, failures, log_path)
            self.assertIn("4/5", msg)
            self.assertIn("mystery-cad-app", msg)
            self.assertIn(str(log_path), msg)

        fake_hypr = mock.Mock()
        mod.hypr_notify(fake_hypr, mod.HYPR_ICON_WARNING, 12000, mod.HYPR_COLOR_WARN, "hello")
        fake_hypr.notify.assert_called_once_with(mod.HYPR_ICON_WARNING, 12000, mod.HYPR_COLOR_WARN, "hello")


if __name__ == "__main__":
    unittest.main()
