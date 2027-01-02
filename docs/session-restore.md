# Cross-Reboot Session Save & Restore

Save your 2D Karta workspaces, multi-monitor bindings, card stacks, fullsize states, floating windows, named marks, terminal working directories, and supported app sessions before rebooting (for example after an Arch Linux kernel upgrade), and restore them after login.

For the full Chinese guide, see [`session-restore-cn.md`](./session-restore-cn.md).

## Architecture

1. **Karta plugin (`src/core/session_snapshot.*`, `src/layout/karta/session_controller.*`, `src/plugin/dispatch/session_commands.cpp`)**:
   - `hl.plugin.karta.export_session(path)` exports monitor connector names, 2D Karta topology, per-workspace `Lane -> Stack -> Window` ordering/widths/fullsize flags, floating/special windows, and named marks as JSON.
   - `hl.plugin.karta.begin_session_restore(plan_path)` remaps Karta members by monitor connector name (resilient to DRM monitor ID swaps across reboots), holds empty kartas open during restore, matches incoming windows via `KARTA_RESTORE_TOKEN` / exact title / title hints / `appId` (ignoring generic app-name/error placeholders and immediately re-homing windows that map with final titles), and dynamically re-sorts multi-window singleton apps (such as Firefox or Electron IDEs) as titles settle.
   - `hl.plugin.karta.finish_session_restore()`, `hl.plugin.karta.cancel_session_restore()`, `hl.plugin.karta.session_restore_status([path])`.
2. **Companion CLI (`scripts/karta-session`)**:
   - Inspects `/proc` for live shell working directories, AI CLI sessions (`agy` conversation UUID via presence lock fd, `pi`, `codex`, `claude`), KiCad `.kicad_pro/.kicad_sch/.kicad_pcb` targets, WPS recent documents, and generic commands (stripping `(deleted)` suffixes from upgraded binaries).
   - Provides `save`, `restore`, `prompt` (`notify-send --action`, `rofi`, `fuzzel`, `yad`), `inspect`, `list`, and `reboot`.
   - Tolerates transient Hyprland IPC read timeouts (e.g. `hyprctl` exit 6 during cold-boot launch storms) without cancelling active restores; verifies `karta` plugin availability before prompting/restoring (waiting briefly for startup `hyprpm reload`, or failing fast with an actionable `hyprpm update -f && hyprpm reload` diagnostic when a Hyprland/`hyprgraphics` ABI mismatch is detected); and skips `--auto` saves cleanly when no Hyprland instance is running, `karta` is unloaded, or a restore is in progress.
   - Includes shrinkage/empty-desktop protection for automatic timer/shutdown saves and rotated snapshot history under `~/.local/state/karta/history/`.
   - Logs any unseen or failed-to-restore apps to `~/.local/state/karta/restore-failures.log` (with `[class_commands]` hints) and alerts via native Hyprland overlay notifications (`hyprctl notify`).

## Setup

```sh
./examples/session/install-session-hooks.sh
```

Optionally copy [`examples/session/karta-session.lua`](../examples/session/karta-session.lua) to `~/.config/hypr/lua/karta-session.lua` and load it from `~/.config/hypr/hyprland.lua`:

```lua
dofile(os.getenv("HOME") .. "/.config/hypr/lua/karta-session.lua")
```

## Verification

```sh
cmake -S . -B Debug -DCMAKE_BUILD_TYPE=Debug
cmake --build Debug -j
ctest --test-dir Debug --output-on-failure
python3 tests/test_karta_session_cli.py -v
python3 scripts/repro-session-restore.py --plugin Debug/karta.so
```
