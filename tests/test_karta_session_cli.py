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
