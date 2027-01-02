#!/usr/bin/env python3
"""Unit tests for scripts/karta-session pure helpers (no Hyprland needed)."""

from __future__ import annotations

import argparse
from collections import Counter
from importlib.machinery import SourceFileLoader
import json
import os
from pathlib import Path
import sqlite3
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

    @staticmethod
    def _create_mock_codex_home(
        root: Path,
        rows: list[tuple[str, str, str | None, str, int, int, str]],
        index_entries: list[dict[str, str]] | None = None,
    ) -> Path:
        codex_home = root / ".codex"
        codex_home.mkdir(parents=True, exist_ok=True)
        conn = sqlite3.connect(codex_home / "state_5.sqlite")
        conn.execute(
            "CREATE TABLE threads (id TEXT PRIMARY KEY, cwd TEXT, name TEXT, title TEXT, updated_at INTEGER, archived INTEGER, rollout_path TEXT)"
        )
        conn.executemany(
            "INSERT INTO threads (id, cwd, name, title, updated_at, archived, rollout_path) VALUES (?, ?, ?, ?, ?, ?, ?)",
            rows,
        )
        conn.commit()
        conn.close()
        if index_entries:
            (codex_home / "session_index.jsonl").write_text(
                "\n".join(json.dumps(e, ensure_ascii=False) for e in index_entries) + "\n",
                encoding="utf-8",
            )
        return codex_home

    def test_detect_codex_session_id_and_title_parsing(self) -> None:
        self.assertEqual(mod.extract_codex_title_name("提问检验文章理解 | 86kkd.blog"), "提问检验文章理解")
        self.assertEqual(mod.extract_codex_title_name("⠋ ● 排查代理超时 | Karta"), "排查代理超时")
        self.assertEqual(mod.extract_codex_title_name("codex"), "")
        self.assertEqual(mod.extract_codex_title_name("~/Documents/Karta"), "")

        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            work_cv = root / "blog" / "cv"
            work_cv.mkdir(parents=True)
            roll1 = root / "r1.jsonl"
            roll2 = root / "r2.jsonl"
            roll3 = root / "r3.jsonl"
            for r in (roll1, roll2, roll3):
                r.write_text("{}\n", encoding="utf-8")

            uid1 = "01a2846d-585b-76f0-b880-9a8fc443dde0"
            uid2 = "01a29686-1391-70e3-939a-de92a483b444"
            uid3 = "01a28985-bdcf-72d2-9957-51e826af384c"

            codex_home = self._create_mock_codex_home(
                root,
                rows=[
                    (uid1, str(work_cv), "提问检验文章理解", "prompt 1", 2000, 0, str(roll1)),
                    (uid2, str(work_cv), None, "prompt 2", 1500, 0, str(roll2)),
                    (uid3, str(work_cv), None, "unnamed active", 3000, 0, str(roll3)),
                ],
                index_entries=[{"id": uid2, "thread_name": "理解下采样后的特征向量"}],
            )

            # 1. Exact name + cwd match from state_5.sqlite
            self.assertEqual(
                mod.detect_codex_session_id(str(work_cv), "提问检验文章理解 | 86kkd.blog", codex_home=codex_home),
                uid1,
            )

            # 2. Name backfilled from session_index.jsonl when sqlite name is NULL
            self.assertEqual(
                mod.detect_codex_session_id(str(work_cv), "理解下采样后的特征向量 | 86kkd.blog", codex_home=codex_home),
                uid2,
            )

            # 3. Single active daemon thread lock resolves an unnamed session in cwd
            fake_tree = mock.Mock()
            fake_tree.procs = {
                5189: mod.ProcInfo(
                    pid=5189,
                    ppid=1,
                    comm="codex",
                    cmdline=["/opt/codex", "app-server", "--managed-daemon"],
                    exe="/opt/codex",
                    cwd="/",
                )
            }
            with mock.patch.object(
                mod.ProcTree,
                "open_fd_targets",
                return_value=[f"/home/user/.codex/thread-writer-locks/{uid3}.lock"],
            ):
                self.assertEqual(
                    mod.detect_codex_session_id(str(work_cv), "codex", tree=fake_tree, codex_home=codex_home),
                    uid3,
                )

            # 4. Explicit `codex resume <UUID>` cmdline fallback
            self.assertEqual(
                mod.detect_codex_session_id(
                    str(work_cv),
                    "codex",
                    fg_cmd=["codex", "resume", uid1],
                    codex_home=codex_home,
                ),
                uid1,
            )

    def test_inspect_terminal_process_unwraps_resume_ai_and_codex(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            work = root / "proj"
            work.mkdir()
            fake_codex = root / "bin" / "codex"
            fake_codex.parent.mkdir()
            fake_codex.write_text("#!/bin/sh\n", encoding="utf-8")
            fake_codex.chmod(0o755)
            uid = "01a2846d-585b-76f0-b880-9a8fc443dde0"

            class FakeTree:
                def __init__(self, procs: dict[int, mod.ProcInfo], children: dict[int, list[int]]) -> None:
                    self.procs = procs
                    self.children = children

                def get(self, pid: int) -> mod.ProcInfo | None:
                    return self.procs.get(pid)

                def child_procs(self, pid: int) -> list[mod.ProcInfo]:
                    return [self.procs[c] for c in self.children.get(pid, []) if c in self.procs]

            # Case A: mid-retry (`karta-session resume-ai codex --session-id ...` with no child yet)
            procs_retry = {
                100: mod.ProcInfo(100, 1, "kitty", ["kitty"], "/usr/bin/kitty", str(work)),
                101: mod.ProcInfo(101, 100, "fish", ["/usr/bin/fish"], "/usr/bin/fish", str(work)),
                102: mod.ProcInfo(
                    102,
                    101,
                    "python3",
                    [
                        "python3",
                        "/home/linda/.local/bin/karta-session",
                        "resume-ai",
                        "codex",
                        "--session-id",
                        uid,
                        "--fallback-bin",
                        str(fake_codex),
                    ],
                    "/usr/bin/python3",
                    str(work),
                ),
            }
            tree_retry = FakeTree(procs_retry, {100: [101], 101: [102]})
            with mock.patch.object(mod, "detect_codex_session_id", return_value=None):
                info = mod.inspect_terminal_process(tree_retry, 100, "codex")
            self.assertEqual(info["ai_session"]["tool"], "codex")
            self.assertEqual(info["ai_session"]["session_id"], uid)
            self.assertEqual(info["ai_session"]["binary"], str(fake_codex))

            # Case B: `karta-session resume-ai` -> `node codex.js` -> native `codex`
            procs_nested = {
                **procs_retry,
                103: mod.ProcInfo(
                    103,
                    102,
                    "node",
                    ["node", "/opt/node_modules/@openai/codex/bin/codex.js", "resume", uid],
                    "/usr/bin/node",
                    str(work),
                ),
                104: mod.ProcInfo(104, 103, "codex", [str(fake_codex), "resume", uid], str(fake_codex), str(work)),
            }
            tree_nested = FakeTree(procs_nested, {100: [101], 101: [102], 102: [103], 103: [104]})
            with mock.patch.object(mod, "detect_codex_session_id", return_value=uid):
                info2 = mod.inspect_terminal_process(tree_nested, 100, "提问检验文章理解 | 86kkd.blog")
            self.assertEqual(info2["foreground_name"], "codex")
            self.assertEqual(info2["ai_session"]["session_id"], uid)
            self.assertEqual(info2["ai_session"]["binary"], str(fake_codex))

    def test_build_terminal_argv_codex_modes_and_fnm_fallback(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            fake_home = root / "home"
            work = root / "cv"
            work.mkdir(parents=True)
            fnm_codex = fake_home / ".local" / "share" / "fnm" / "aliases" / "default" / "bin" / "codex"
            fnm_codex.parent.mkdir(parents=True)
            fnm_codex.write_text("#!/bin/sh\n", encoding="utf-8")
            fnm_codex.chmod(0o755)

            roll = root / "rollout.jsonl"
            roll.write_text("{}\n", encoding="utf-8")
            uid = "01a2846d-585b-76f0-b880-9a8fc443dde0"
            stale_uid = "99999999-9999-7999-8999-999999999999"
            codex_home = self._create_mock_codex_home(
                root,
                rows=[(uid, str(work), "提问检验文章理解", "prompt", 2000, 0, str(roll))],
            )
            cfg = dict(mod.DEFAULT_CONFIG)

            # 1. Non-interactive PATH lacks codex (`which == None`), but fnm default bin exists;
            #    legacy snapshot without session_id resolves exact UUID from title + state_5.sqlite!
            with mock.patch.object(mod.shutil, "which", return_value=None):
                argv = mod.build_terminal_argv(
                    {
                        "terminal": "kitty",
                        "cwd": str(work),
                        "shell": "/usr/bin/fish",
                        "ai_session": {"tool": "codex", "cwd": str(work), "title": "提问检验文章理解 | 86kkd.blog"},
                    },
                    cfg,
                    Counter(),
                    include_commands=False,
                    resume_ai=True,
                    codex_cwd_counts=Counter({str(work): 1}),
                    slot_id="t13",
                    codex_home=codex_home,
                    home=fake_home,
                )
            shell_cmd = argv[-1]
            self.assertIn("resume-ai codex --session-id " + uid, shell_cmd)
            self.assertIn(f"--fallback-bin {fnm_codex}", shell_cmd)
            self.assertIn("--slot-id t13", shell_cmd)

            # 2. Stale/deleted session_id invalidates and falls back to `--last` when single in cwd
            with mock.patch.object(mod.shutil, "which", return_value=None):
                argv_last = mod.build_terminal_argv(
                    {
                        "terminal": "kitty",
                        "cwd": str(work),
                        "shell": "/usr/bin/fish",
                        "ai_session": {"tool": "codex", "session_id": stale_uid, "cwd": str(work), "title": "codex"},
                    },
                    cfg,
                    Counter(),
                    include_commands=False,
                    resume_ai=True,
                    codex_cwd_counts=Counter({str(work): 1}),
                    codex_home=codex_home,
                    home=fake_home,
                )
            self.assertIn("resume-ai codex --last", argv_last[-1])
            self.assertNotIn(stale_uid, argv_last[-1])

            # 3. Multiple codex windows in same cwd without matching UUID fall back to picker (no --last)
            with mock.patch.object(mod.shutil, "which", return_value=None):
                argv_multi = mod.build_terminal_argv(
                    {
                        "terminal": "kitty",
                        "cwd": str(work),
                        "shell": "/usr/bin/fish",
                        "ai_session": {"tool": "codex", "cwd": str(work), "title": "codex"},
                    },
                    cfg,
                    Counter(),
                    include_commands=False,
                    resume_ai=True,
                    codex_cwd_counts=Counter({str(work): 2}),
                    codex_home=codex_home,
                    home=fake_home,
                )
            self.assertIn("resume-ai codex", argv_multi[-1])
            self.assertNotIn("--last", argv_multi[-1])
            self.assertNotIn("--session-id", argv_multi[-1])

            # 4. Truly absent codex binary (no PATH, no saved bin, empty home) -> opens plain shell
            empty_home = root / "empty_home"
            empty_home.mkdir()
            with mock.patch.object(mod.shutil, "which", return_value=None):
                argv_missing = mod.build_terminal_argv(
                    {
                        "terminal": "kitty",
                        "cwd": str(work),
                        "shell": "/usr/bin/fish",
                        "ai_session": {"tool": "codex", "cwd": str(work), "title": "codex"},
                    },
                    cfg,
                    Counter(),
                    include_commands=False,
                    resume_ai=True,
                    codex_cwd_counts=Counter({str(work): 1}),
                    codex_home=codex_home,
                    home=empty_home,
                )
            self.assertEqual(argv_missing, ["kitty", "--directory", str(work)])

    def test_cmd_resume_ai_retry_cancel_and_failure_reporting(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            cfg = dict(mod.DEFAULT_CONFIG)
            cfg["state_dir"] = str(root / "state")
            uid = "01a2846d-585b-76f0-b880-9a8fc443dde0"

            def make_args(**overrides: object) -> argparse.Namespace:
                base = {
                    "instance": None,
                    "tool": "codex",
                    "session_id": uid,
                    "last": False,
                    "fallback_bin": None,
                    "slot_id": "t13",
                    "max_attempts": 3,
                    "retry_delay": 0.0,
                    "startup_window": 60.0,
                    "no_notify": False,
                }
                base.update(overrides)
                return argparse.Namespace(**base)

            # 1. Cold-boot transient failure on attempt 1, succeeds on attempt 2 -> rc=0, no failure log
            calls: list[list[str]] = []
            rcs = iter([1, 0])

            def fake_popen(cmd: list[str]) -> mock.Mock:
                calls.append(cmd)
                p = mock.Mock()
                p.wait.return_value = next(rcs)
                return p

            with (
                mock.patch.object(mod.shutil, "which", return_value="/usr/bin/codex"),
                mock.patch.object(mod.subprocess, "Popen", side_effect=fake_popen),
                mock.patch.object(mod, "codex_session_exists", return_value=True),
                mock.patch.object(mod, "_record_ai_resume_failure") as rec_fail,
            ):
                rc = mod.cmd_resume_ai(make_args(), cfg)
            self.assertEqual(rc, 0)
            self.assertEqual(calls, [["/usr/bin/codex", "resume", uid], ["/usr/bin/codex", "resume", uid]])
            rec_fail.assert_not_called()

            # 2. User Ctrl+C (rc=130) aborts immediately without retry
            calls.clear()

            def fake_popen_cancel(cmd: list[str]) -> mock.Mock:
                calls.append(cmd)
                p = mock.Mock()
                p.wait.return_value = 130
                return p

            with (
                mock.patch.object(mod.shutil, "which", return_value="/usr/bin/codex"),
                mock.patch.object(mod.subprocess, "Popen", side_effect=fake_popen_cancel),
            ):
                rc = mod.cmd_resume_ai(make_args(), cfg)
            self.assertEqual(rc, 130)
            self.assertEqual(len(calls), 1)

            # 3. Exhausted retries write restore-failures.log and invoke Hyprland notify
            calls.clear()

            def fake_popen_fail(cmd: list[str]) -> mock.Mock:
                calls.append(cmd)
                p = mock.Mock()
                p.wait.return_value = 1
                return p

            fake_hypr = mock.Mock()
            with (
                mock.patch.object(mod.shutil, "which", return_value="/usr/bin/codex"),
                mock.patch.object(mod.subprocess, "Popen", side_effect=fake_popen_fail),
                mock.patch.object(mod, "codex_session_exists", return_value=True),
                mock.patch.object(mod, "HyprClient", return_value=fake_hypr),
            ):
                rc = mod.cmd_resume_ai(make_args(max_attempts=2), cfg)
            self.assertEqual(rc, 1)
            self.assertEqual(len(calls), 2)
            log_file = Path(cfg["state_dir"]) / "restore-failures.log"
            self.assertTrue(log_file.is_file())
            self.assertIn("ai_resume_failed", log_file.read_text(encoding="utf-8"))
            fake_hypr.notify.assert_called_once()

            # 4. Fast exit with missing session_id falls back to `--last` on attempt 2
            calls.clear()
            rcs_fb = iter([1, 0])

            def fake_popen_fb(cmd: list[str]) -> mock.Mock:
                calls.append(cmd)
                p = mock.Mock()
                p.wait.return_value = next(rcs_fb)
                return p

            with (
                mock.patch.object(mod.shutil, "which", return_value="/usr/bin/codex"),
                mock.patch.object(mod.subprocess, "Popen", side_effect=fake_popen_fb),
                mock.patch.object(mod, "codex_session_exists", return_value=False),
            ):
                rc = mod.cmd_resume_ai(make_args(max_attempts=2), cfg)
            self.assertEqual(rc, 0)
            self.assertEqual(calls, [["/usr/bin/codex", "resume", uid], ["/usr/bin/codex", "resume", "--last"]])

            # 5. Exit after running longer than startup_window does NOT auto-retry
            calls.clear()
            times = iter([100.0, 175.0])
            with (
                mock.patch.object(mod.shutil, "which", return_value="/usr/bin/codex"),
                mock.patch.object(mod.subprocess, "Popen", side_effect=fake_popen_fail),
                mock.patch.object(mod.time, "monotonic", side_effect=lambda: next(times)),
            ):
                rc = mod.cmd_resume_ai(make_args(max_attempts=3, startup_window=60.0), cfg)
            self.assertEqual(rc, 1)
            self.assertEqual(len(calls), 1)

    def test_cmd_restore_survives_transient_hyprctl_exit_6_and_finishes(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            cfg = dict(mod.DEFAULT_CONFIG)
            cfg["state_dir"] = str(root / "state")
            cfg["launch_stagger_ms"] = 0
            cfg["title_settle_sec"] = 0.0

            session_file = root / "session.json"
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
                        "members": [{"monitorId": 0, "monitorName": "DP-3", "workspaceId": 2, "special": False}],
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
                                        "fullscreened": False,
                                        "maximized": False,
                                        "geom": {"x": 0, "y": 0, "w": 800, "h": 600},
                                        "memGeom": {"x": 0, "y": 0, "w": 800, "h": 600},
                                        "activeWindowIndex": 0,
                                        "windows": [
                                            {
                                                "slotId": "t0",
                                                "appId": "kitty",
                                                "initialAppId": "kitty",
                                                "title": "shell",
                                                "initialTitle": "kitty",
                                                "marks": [],
                                                "launch": {"mode": "per_window", "kind": "generic", "argv": ["/bin/true"], "cwd": str(root)},
                                            }
                                        ],
                                    }
                                ],
                            }
                        ],
                    }
                ],
                "floatingWindows": [],
            }
            session_file.write_text(json.dumps(doc), encoding="utf-8")

            status_calls = 0
            finish_calls = 0
            cancelled = False

            def fake_eval_lua(expr: str, timeout: float | None = None) -> str:
                nonlocal status_calls, finish_calls, cancelled
                if "cancel_session_restore" in expr:
                    cancelled = True
                    return "true"
                if "begin_session_restore" in expr:
                    return "true"
                if "session_restore_status" in expr:
                    status_calls += 1
                    if status_calls in (1, 2):
                        raise mod.subprocess.CalledProcessError(6, ["hyprctl", "eval", expr])
                    if status_calls == 3:
                        raise mod.subprocess.TimeoutExpired(["hyprctl", "eval", expr], timeout=12.0)
                    # Extract status JSON path inside quotes and write matched=1/1.
                    path_str = expr.split('"', 2)[1]
                    Path(path_str).write_text(
                        json.dumps({"active": True, "matched": 1, "total": 1, "unmatched": []}),
                        encoding="utf-8",
                    )
                    return "active=1 matched=1 total=1"
                if "finish_session_restore" in expr:
                    finish_calls += 1
                    if finish_calls == 1:
                        raise mod.subprocess.CalledProcessError(6, ["hyprctl", "eval", expr])
                    return "true"
                return "ok"

            fake_hypr = mock.Mock()
            fake_hypr.target_env.return_value = {}
            fake_hypr.ctl_json.return_value = []
            fake_hypr.is_karta_plugin_loaded.return_value = True
            fake_hypr.eval_lua.side_effect = fake_eval_lua

            fake_proc = mock.Mock()
            fake_proc.poll.return_value = None

            args = argparse.Namespace(
                instance="fake",
                input=str(session_file),
                dry_run=False,
                timeout=10.0,
                include_commands=False,
                no_ai_resume=True,
                force_relaunch=False,
                no_notify=True,
            )

            with (
                mock.patch.object(mod, "HyprClient", return_value=fake_hypr),
                mock.patch.object(mod, "spawn_detached", return_value=(fake_proc, None)),
                mock.patch.object(mod.time, "sleep", return_value=None),
            ):
                rc = mod.cmd_restore(args, cfg)

            self.assertEqual(rc, 0)
            self.assertFalse(cancelled, "transient exit-6 timeouts must never cancel session restore")
            self.assertGreaterEqual(status_calls, 4)
            self.assertEqual(finish_calls, 2)
            self.assertFalse((Path(cfg["state_dir"]) / "restore-failures.log").exists())

    def test_cmd_restore_fatal_error_logs_actual_matched_count(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            cfg = dict(mod.DEFAULT_CONFIG)
            cfg["state_dir"] = str(root / "state")
            cfg["launch_stagger_ms"] = 0

            session_file = root / "session.json"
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
                        "members": [{"monitorId": 0, "monitorName": "DP-3", "workspaceId": 2, "special": False}],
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
                                        "fullscreened": False,
                                        "maximized": False,
                                        "geom": {"x": 0, "y": 0, "w": 800, "h": 600},
                                        "memGeom": {"x": 0, "y": 0, "w": 800, "h": 600},
                                        "activeWindowIndex": 0,
                                        "windows": [
                                            {
                                                "slotId": f"t{i}",
                                                "appId": "kitty",
                                                "initialAppId": "kitty",
                                                "title": f"s{i}",
                                                "initialTitle": "kitty",
                                                "marks": [],
                                                "launch": {"mode": "per_window", "kind": "generic", "argv": ["/bin/true"], "cwd": str(root)},
                                            }
                                            for i in range(3)
                                        ],
                                    }
                                ],
                            }
                        ],
                    }
                ],
                "floatingWindows": [],
            }
            session_file.write_text(json.dumps(doc), encoding="utf-8")

            def fake_eval_lua(expr: str, timeout: float | None = None) -> str:
                if "session_restore_status" in expr:
                    path_str = expr.split('"', 2)[1]
                    Path(path_str).write_text(
                        json.dumps({"active": True, "matched": 2, "total": 3, "unmatched": ["t2"]}),
                        encoding="utf-8",
                    )
                    return "active=1 matched=2 total=3"
                if "finish_session_restore" in expr:
                    raise mod.subprocess.CalledProcessError(6, ["hyprctl", "eval", expr])
                return "true"

            fake_hypr = mock.Mock()
            fake_hypr.target_env.return_value = {}
            fake_hypr.ctl_json.return_value = []
            fake_hypr.is_karta_plugin_loaded.return_value = True
            fake_hypr.eval_lua.side_effect = fake_eval_lua

            fake_proc = mock.Mock()
            fake_proc.poll.return_value = None

            args = argparse.Namespace(
                instance="fake",
                input=str(session_file),
                dry_run=False,
                timeout=1.0,
                include_commands=False,
                no_ai_resume=True,
                force_relaunch=False,
                no_notify=True,
            )

            # Advance monotonic clock past deadline after first poll so we hit finish_session_restore failure.
            clock = {"t": 100.0}

            def tick() -> float:
                clock["t"] += 0.6
                return clock["t"]

            with (
                mock.patch.object(mod, "HyprClient", return_value=fake_hypr),
                mock.patch.object(mod, "spawn_detached", return_value=(fake_proc, None)),
                mock.patch.object(mod.time, "sleep", return_value=None),
                mock.patch.object(mod.time, "monotonic", side_effect=tick),
            ):
                with self.assertRaises(mod.subprocess.CalledProcessError):
                    mod.cmd_restore(args, cfg)

            log_text = (Path(cfg["state_dir"]) / "restore-failures.log").read_text(encoding="utf-8")
            self.assertIn("matched=2/3", log_text)

    def test_cmd_save_auto_skips_while_session_restore_active(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            cfg = dict(mod.DEFAULT_CONFIG)
            cfg["state_dir"] = str(root / "state")
            out_file = root / "state" / "session.json"
            out_file.parent.mkdir(parents=True)
            out_file.write_text('{"sentinel": true}\n', encoding="utf-8")

            calls: list[str] = []

            def fake_eval_lua(expr: str, timeout: float | None = None) -> str:
                calls.append(expr)
                if "session_restore_status" in expr:
                    path_str = expr.split('"', 2)[1]
                    self.assertTrue(path_str, "probe must pass a status JSON path because hyprctl eval returns 'ok'")
                    Path(path_str).write_text(
                        json.dumps({"active": True, "matched": 12, "total": 49, "unmatched": []}),
                        encoding="utf-8",
                    )
                return "ok"

            fake_hypr = mock.Mock()
            fake_hypr.instance = "fake"
            fake_hypr.is_karta_plugin_loaded.return_value = True
            fake_hypr.eval_lua.side_effect = fake_eval_lua

            args = argparse.Namespace(
                instance="fake",
                output=str(out_file),
                keep=None,
                auto=True,
                allow_empty=False,
                quiet=True,
                notify=False,
            )
            with mock.patch.object(mod, "HyprClient", return_value=fake_hypr):
                rc = mod.cmd_save(args, cfg)
            self.assertEqual(rc, 0)
            self.assertEqual(out_file.read_text(encoding="utf-8"), '{"sentinel": true}\n')
            self.assertEqual(len(calls), 1)
            self.assertIn("session_restore_status(", calls[0])
            self.assertNotIn("export_session", calls[0])

    def test_resolve_instance_handles_empty_output_without_json_crash(self) -> None:
        with (
            mock.patch.dict(os.environ, {}, clear=True),
            mock.patch.object(mod.subprocess, "check_output", return_value="\n"),
        ):
            with self.assertRaises(mod.NoHyprlandInstanceError):
                mod.HyprClient._resolve_instance(None)

        # Explicit target still works even if `hyprctl instances -j` returns blank output.
        with mock.patch.object(mod.subprocess, "check_output", return_value="\n"):
            inst, sock = mod.HyprClient._resolve_instance("explicit_sig")
        self.assertEqual((inst, sock), ("explicit_sig", None))

    def test_eval_lua_exit_7_preserves_output_and_is_not_retried(self) -> None:
        err = mod.subprocess.CalledProcessError(
            7,
            ["hyprctl", "-i", "fake", "eval", "hl.plugin.karta.begin_session_restore(...)"],
            output="error: [string \"...\"]:1: attempt to index a nil value (field 'karta')\n",
        )
        client = object.__new__(mod.HyprClient)
        client.instance = "fake"
        client.wl_socket = None

        with mock.patch.object(client, "ctl", side_effect=err) as ctl_mock:
            with self.assertRaises(mod.HyprLuaError) as ctx:
                mod.eval_lua_with_retry(client, "hl.plugin.karta.begin_session_restore(...)", attempts=4, retry_delay=0.0)
        self.assertEqual(ctl_mock.call_count, 1, "deterministic Lua error (exit 7) must not be retried")
        self.assertIn("attempt to index a nil value (field 'karta')", str(ctx.exception))

    def test_missing_karta_plugin_abi_mismatch_diagnosis_and_fast_fail(self) -> None:
        cached_abi = "11cbc6c577b84ffb1edf4df3fc5b6128c3ae6947_aq_0.16_hu_0.14_hg_0.8_hc_0.1_hlg_0.6"
        running_abi = "11cbc6c577b84ffb1edf4df3fc5b6128c3ae6947_aq_0.16_hu_0.14_hg_0.9_hc_0.1_hlg_0.6"
        self.assertEqual(mod.summarize_abi_diff(cached_abi, running_abi), "hyprgraphics 0.8 -> 0.9")

        with tempfile.TemporaryDirectory() as tmp:
            pm_dir = Path(tmp)
            (pm_dir / "state.toml").write_text(f"[state]\nhash = '{cached_abi}'\n", encoding="utf-8")
            (pm_dir / "karta").mkdir()
            (pm_dir / "karta" / "state.toml").write_text("[karta]\nenabled = true\nfailed = false\n", encoding="utf-8")

            fake_hypr = mock.Mock()
            fake_hypr.is_karta_plugin_loaded.return_value = False
            fake_hypr.version_info.return_value = {"abiHash": running_abi}

            with mock.patch.object(mod.time, "sleep") as sleep_mock:
                with self.assertRaises(mod.KartaPluginNotLoadedError) as ctx:
                    mod.ensure_karta_plugin_loaded(fake_hypr, wait_sec=5.0, hyprpm_cache_dir=pm_dir)

            sleep_mock.assert_not_called()
            self.assertEqual(ctx.exception.reason, "plugin_abi_mismatch")
            self.assertIn("hyprgraphics 0.8 -> 0.9", ctx.exception.detail)
            self.assertIn("hyprpm update -f && hyprpm reload", ctx.exception.detail)
            self.assertIn("hyprgraphics 0.8 -> 0.9", ctx.exception.user_message)

    def test_ensure_karta_plugin_loaded_waits_for_startup_reload_when_abi_matches(self) -> None:
        abi = "11cbc6c577b84ffb1edf4df3fc5b6128c3ae6947_aq_0.16_hu_0.14_hg_0.9_hc_0.1_hlg_0.6"
        with tempfile.TemporaryDirectory() as tmp:
            pm_dir = Path(tmp)
            (pm_dir / "state.toml").write_text(f"[state]\nhash = '{abi}'\n", encoding="utf-8")

            fake_hypr = mock.Mock()
            fake_hypr.is_karta_plugin_loaded.side_effect = [False, False, True]
            fake_hypr.version_info.return_value = {"abiHash": abi}

            clock = {"t": 100.0}

            def fake_mono() -> float:
                clock["t"] += 0.2
                return clock["t"]

            with (
                mock.patch.object(mod.time, "monotonic", side_effect=fake_mono),
                mock.patch.object(mod.time, "sleep", return_value=None) as sleep_mock,
            ):
                mod.ensure_karta_plugin_loaded(fake_hypr, wait_sec=5.0, poll_interval=0.5, hyprpm_cache_dir=pm_dir)

            self.assertEqual(fake_hypr.is_karta_plugin_loaded.call_count, 3)
            self.assertEqual(sleep_mock.call_count, 2)

    def test_cmd_restore_and_prompt_and_save_handle_missing_karta_plugin_cleanly(self) -> None:
        cached_abi = "11cbc6c577b84ffb1edf4df3fc5b6128c3ae6947_aq_0.16_hu_0.14_hg_0.8_hc_0.1_hlg_0.6"
        running_abi = "11cbc6c577b84ffb1edf4df3fc5b6128c3ae6947_aq_0.16_hu_0.14_hg_0.9_hc_0.1_hlg_0.6"
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            pm_dir = root / "hyprpm"
            pm_dir.mkdir()
            (pm_dir / "state.toml").write_text(f"[state]\nhash = '{cached_abi}'\n", encoding="utf-8")

            cfg = dict(mod.DEFAULT_CONFIG)
            cfg["state_dir"] = str(root / "state")
            cfg["plugin_wait_sec"] = 5.0

            session_file = root / "state" / "session.json"
            session_file.parent.mkdir(parents=True)
            doc = {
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
                                            {
                                                "slotId": "t0",
                                                "appId": "kitty",
                                                "initialAppId": "kitty",
                                                "title": "shell",
                                                "initialTitle": "kitty",
                                                "marks": [],
                                                "launch": {"mode": "per_window", "kind": "generic", "argv": ["/bin/true"], "cwd": str(root)},
                                            }
                                        ],
                                    }
                                ],
                            }
                        ],
                    }
                ],
                "floatingWindows": [],
            }
            session_file.write_text(json.dumps(doc), encoding="utf-8")

            fake_hypr = mock.Mock()
            fake_hypr.instance = "fake"
            fake_hypr.is_karta_plugin_loaded.return_value = False
            fake_hypr.version_info.return_value = {"abiHash": running_abi}
            fake_hypr.ctl_json.return_value = []

            with (
                mock.patch.dict(os.environ, {"KARTA_HYPRPM_CACHE_DIR": str(pm_dir)}),
                mock.patch.object(mod, "HyprClient", return_value=fake_hypr),
                mock.patch.object(mod, "prompt_via_notify") as prompt_notify_mock,
            ):
                # 1. `restore` returns 1 cleanly, logs plugin_abi_mismatch, sends Hyprland toast, never calls eval_lua
                restore_args = argparse.Namespace(
                    instance="fake",
                    input=str(session_file),
                    dry_run=False,
                    timeout=10.0,
                    include_commands=False,
                    no_ai_resume=True,
                    force_relaunch=False,
                    no_notify=False,
                )
                rc_restore = mod.cmd_restore(restore_args, cfg)
                self.assertEqual(rc_restore, 1)
                fake_hypr.eval_lua.assert_not_called()
                fake_hypr.notify.assert_called_once()
                self.assertIn("hyprgraphics 0.8 -> 0.9", fake_hypr.notify.call_args.args[3])
                log_text = (root / "state" / "restore-failures.log").read_text(encoding="utf-8")
                self.assertIn("reason=plugin_abi_mismatch", log_text)
                self.assertIn("hyprpm update -f && hyprpm reload", log_text)

                # 2. `prompt` notifies ABI mismatch and does not open a doomed restore prompt
                fake_hypr.notify.reset_mock()
                prompt_args = argparse.Namespace(
                    instance="fake",
                    input=str(session_file),
                    ui="notify",
                    skip_if_windows=3,
                    force=False,
                )
                rc_prompt = mod.cmd_prompt(prompt_args, cfg)
                self.assertEqual(rc_prompt, 1)
                prompt_notify_mock.assert_not_called()
                fake_hypr.notify.assert_called_once()
                self.assertIn("hyprgraphics 0.8 -> 0.9", fake_hypr.notify.call_args.args[3])

                # 3. `save --auto` skips cleanly with rc=0 without clobbering session.json
                save_auto_args = argparse.Namespace(
                    instance="fake",
                    output=str(session_file),
                    keep=None,
                    auto=True,
                    allow_empty=False,
                    quiet=True,
                    notify=False,
                )
                rc_save_auto = mod.cmd_save(save_auto_args, cfg)
                self.assertEqual(rc_save_auto, 0)
                fake_hypr.eval_lua.assert_not_called()

                # 4. manual `save` returns 1 cleanly with diagnostic instead of exit-7 traceback
                save_manual_args = argparse.Namespace(
                    instance="fake",
                    output=str(session_file),
                    keep=None,
                    auto=False,
                    allow_empty=False,
                    quiet=True,
                    notify=False,
                )
                rc_save_manual = mod.cmd_save(save_manual_args, cfg)
                self.assertEqual(rc_save_manual, 1)

            # 5. `save --auto` skips cleanly with rc=0 when no Hyprland instance is running
            with mock.patch.object(mod, "HyprClient", side_effect=mod.NoHyprlandInstanceError("No running Hyprland instance found")):
                rc_no_hypr = mod.cmd_save(save_auto_args, cfg)
                self.assertEqual(rc_no_hypr, 0)


if __name__ == "__main__":
    unittest.main()
