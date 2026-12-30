<div align="center">

# Karta

**A scrolling, card-stacking, multi-monitor workspace layout for Hyprland — with cross-reboot session restore.**

Auto-orienting scrolling lanes. Fanned 3+ window card stacks. Synchronized 2D multi-monitor workspaces with live HUD &amp; Overview. Full session restore across kernel-upgrade reboots.

**English** · [简体中文](README-cn.md)

[Website](https://86kkd.github.io/Karta/) · [Try in 30s](#try-karta-in-30-seconds-zero-config-changes) · [4 Pillars](#how-karta-works-4-signature-pillars) · [Session Restore](#cross-reboot-session-save--restore-karta-session) · [Quick Start](#5-minute-quick-start) · [First 2 Minutes](#your-first-2-minutes-with-karta) · [User Guide](docs/user-guide.md)

<br>

<img src="videos/karta-showcase.gif" alt="Karta beginner dual-monitor walkthrough" width="100%">

<sub>6-step dual-monitor walkthrough on Landscape (<code>auto row</code>) + Portrait (<code>auto col</code>): scrolling lanes, 3+ window card stacks, in-place swap &amp; expand, cross-monitor transfer, 2D workspace rows with centered live-thumbnail Karta Map HUD, and interactive Overview with monitor-following minimap. Full 1080p60 video: <a href="videos/karta-showcase.mp4"><code>videos/karta-showcase.mp4</code></a> · Interactive showcase: <a href="https://86kkd.github.io/Karta/"><code>86kkd.github.io/Karta</code></a>.</sub>

</div>

---

## Try Karta in 30 Seconds (Zero Config Changes)

Test Karta right now without touching `~/.config/hypr/` — pick the path that fits your setup:

| Who you are | How to try | What happens |
| --- | --- | --- |
| **Already on Hyprland 0.57+** | `./scripts/karta-try` | Launches an isolated nested Hyprland sandbox (temporary dir, auto-cleaned on exit) with a zero-hotkey-collision **Interactive Command Deck** (`1`–`5`, `h/j/k/l`, `:` commands) and `./scripts/karta-try ctl <cmd>`. |
| **Nix / NixOS user** | `nix run github:86kkd/Karta#try` | Runs the exact same zero-intrusion nested sandbox directly from the flake with `karta.so` pre-wired. |
| **Not on Hyprland / VM / USB** | **Karta Live Showcase ISO** | Boot `karta-live-showcase-*-x86_64.iso` from [GitHub Releases](https://github.com/86kkd/Karta/releases) in QEMU/KVM, VirtualBox/VMware, or a Ventoy USB (zero disk install). |

**Zero-hotkey-collision controls & useful `karta-try` flags** (the Interactive Command Deck uses plain terminal keys so outer desktop shortcuts never intercept them; nested `Ctrl + Alt` hotkeys remain available as an optional fallback):

```sh
./scripts/karta-try                    # Interactive Command Deck (1-5 demos, a=auto-play, h/j/k/l, :commands)
./scripts/karta-try --monitors dual    # landscape (auto row) + portrait (auto col) dual-monitor sandbox
./scripts/karta-try --no-cli           # classic nested-window focus mode (--mod ALT / --nav arrows)
./scripts/karta-try ctl step 2         # drive the running sandbox from any shell (ctl help / status / focus / quit)
```

For VM / Ventoy USB boot steps (including dual-monitor QEMU testing), see [`iso/README.md`](iso/README.md). Just browsing from another OS? Explore the interactive playground at **[https://86kkd.github.io/Karta/](https://86kkd.github.io/Karta/)**.

---

## How Karta Works (4 Signature Pillars)

Traditional tiling window managers shrink windows smaller and smaller as you open more of them. **Karta** (inspired by scrolling layouts like PaperWM and built on [hyprscroller](https://github.com/dawsers/hyprscroller)) organizes your desktop into **three visual layers** backed by **cross-reboot session persistence**:

```text
┌─────────────────────────────────────────────────────────────────────────┐
│  Layer 3: 2D Karta Workspaces  (Whole desktop — all monitors in sync)  │
│                                                                         │
│   Row 1:   [ Karta 1: Code ] ◄──► [ Karta 2: Tests ] ◄──► [ + New ]     │
│                   ▲                                                     │
│                   ▼                                                     │
│   Row 2:   [ Karta 3: Ops  ] ◄──► [ + New ]                             │
└───────────────────────────────┬─────────────────────────────────────────┘
                                │ Each karta owns one lane per monitor
              ┌─────────────────┴─────────────────┐
              ▼                                   ▼
┌───────────────────────────────┐   ┌──────────────────────────┐
│ Layer 2: Scrolling Lane       │   │ Portrait Monitor         │
│ Landscape → auto ROW (◄ ── ►) │   │ auto COL (▲ / ▼)         │
│                               │   │                          │
│ ┌──────────┐  ┌──────────┐ ┌──│   │ ┌──────────────────────┐ │
│ │ Stack 1  │  │ Stack 2  │ │S │   │ │ Stack 1 (Docs)       │ │
│ │ ┌──────┐ │  │ (Single  │ │t │   │ ├──────────────────────┤ │
│ │ │Card 1│ │  │  window) │ │a │   │ │ Stack 2 (Logs)       │ │
│ │ ├──────┤ │  │          │ │c │   │ └──────────────────────┘ │
│ │ │ACTIVE│ │  │          │ │k │   │         ▲ / ▼            │
│ │ │Card 2│ │  │          │ │3 │   └──────────────────────────┘
│ │ ├──────┤ │  │          │ │  │
│ │ │Card 3│ │  │          │ │  │   Layer 1: Window Stacks
│ │ └──────┘ │  └──────────┘ └──│   • 1–2 windows → split evenly
│ └──────────┘                  │   • 3+ windows  → fanned card deck
└───────────────────────────────┘
```

| Pillar | Plain-English Summary |
| --- | --- |
| **1. Auto Landscape / Portrait Scrolling Lanes (`row` / `col`)** | New windows open beside the active one at a readable size (default: 2 stacks per screen) instead of squeezing everything down. **Landscape monitors automatically scroll left/right (`row`); portrait monitors automatically scroll up/down (`col`).** |
| **2. 3+ Window Automatic Fanned Card Stacks** | Merge related windows into one stack. Once a stack has **3 or more windows**, it automatically fans into overlapping cards: the active window takes **61.8%** center stage while background cards peek out with **edge title labels** and depth scaling. |
| **3. 2D Multi-Monitor Synced Workspaces + Live HUD & Overview Minimap** | A **karta** binds one workspace per monitor into a single desktop page arranged in 2D horizontal rows — **every monitor switches together** with a centered live-thumbnail **Karta Map HUD**. Press one key for read-only **Interactive Overview** with a synchronized, focus-driven minimap across monitors. |
| **4. Cross-Reboot Session Save & Restore (`karta-session`)** | Survive Arch kernel-upgrade reboots without rebuilding your desktop by hand: remaps monitors by connector name, reconstructs 2D kartas and fanned card stacks, re-homes multi-window Firefox sessions by page title, and restores terminal `cwd` + AI coding CLIs (`agy` / `codex` / `claude` / `pi`). |

---

## Cross-Reboot Session Save & Restore (`karta-session`)

Rolling-release Arch Linux and Hyprland users reboot regularly for kernel updates — where Linux hibernation cannot cross kernel versions and CRIU cannot restore Wayland/DRM/Vulkan handles. **`karta-session`** bridges Karta's C++ layout engine (`hl.plugin.karta.export_session` / `begin_session_restore`) with a zero-dependency Python companion CLI (`scripts/karta-session`) so your workspace comes back intact:

- **Monitor-resilient 2D topology:** Remaps multi-monitor kartas by **connector name** (`DP-2`, `DP-3`, etc.), staying accurate even when DRM `monitorId` order flips across kernel upgrades.
- **Exact layout & card stack reconstruction:** Restores `Lane → Stack → Window` ordering, 3+ window fanned card stacks, visible widths, fullsize expansion flags, floating/special windows, and named marks while pausing empty-karta recycling during restore.
- **Firefox & singleton multi-window title re-homing:** Launches single-instance browsers once (with *Open previous windows and tabs* enabled) and dynamically sorts/swaps each window back into its saved karta and card stack as page titles finish loading.
- **Terminals & AI coding CLIs:** Captures live shell `cwd` from `/proc` (opening safely in the saved directory without blindly re-running risky commands unless whitelisted) and resumes **`agy`**, **`codex`** (preserving thread UUID with cold-boot retry), **`claude`**, and **`pi`**, plus KiCad projects and WPS recent documents.
- **Production guardrails:** 5-minute systemd autosave timer + pre-shutdown hook with empty-desktop / shrinkage protection, rotated snapshot history, `restore-failures.log` diagnostics, and native Hyprland overlay alerts (`hyprctl notify`).

### 30-Second Session Restore Setup

```sh
# Install CLI (~/.local/bin/karta-session), 5-min autosave timer, and pre-shutdown hook
# (AUR `hyprland-karta-git` and Nix `homeManagerModules.default` bundle these automatically)
./examples/session/install-session-hooks.sh

# Recommended before an Arch kernel-upgrade reboot:
karta-session reboot
```

For an automatic login restore prompt (`notify-send` / `rofi` / `fuzzel` / `yad`) plus save/restore hotkeys (`Super + Ctrl + S / R`), load [`examples/session/karta-session.lua`](examples/session/karta-session.lua) in `hyprland.lua` (or set `enable_session_binds = true` in `examples/karta-preset.lua` for the hotkeys only).

Read the full architecture, command reference, and Firefox notes in [**Session Restore Guide**](docs/session-restore.md) ([跨重启会话恢复指南](docs/session-restore-cn.md)).

---

## Compatibility & Names

- **Target:** **Hyprland 0.57+ with Lua configuration (`hyprland.lua`, `hl.plugin.karta.*`)** — verified on Arch Linux Hyprland 0.57.2.
- Because Hyprland plugins bind to internal compositor ABIs, rebuild after Hyprland upgrades (`hyprpm update`, rebuild the AUR package, or update your Nix flake input).
- Legacy `.conf` / `karta:movefocus`-style string dispatchers are not used; call Lua functions under `hl.plugin.karta.*`.

| Where | Name |
| --- | --- |
| `hyprpm` plugin | `karta` |
| Shared library | `karta.so` |
| Hyprland layout (`general.layout`) | `karta` |
| Lua API namespace | `hl.plugin.karta.*` |
| Plugin config options | `plugin:karta:*` |

---

## 5-Minute Quick Start

> **Upgrading from `hyprscroller` or a manual `.so` load?** Read the
> [migration notes](docs/user-guide.md#migrating-an-existing-installation) first.

### Step 1 — Install Karta

Choose the installation channel that matches your system:

#### Option 1 — `hyprpm` (Upstream Hyprland)

Run as your normal user inside a Hyprland session (enter your `sudo` password if prompted):

```sh
hyprpm update
hyprpm add https://github.com/86kkd/karta.git && hyprpm enable karta
```

> **Note:** On first use, `hyprpm update` prepares its own Hyprland header cache (it may clone Hyprland headers even if system headers are installed).

#### Option 2 — AUR (Arch Linux)

Install [`hyprland-karta-git`](packaging/aur/PKGBUILD) with your preferred AUR helper:

```sh
yay -S hyprland-karta-git
# or: paru -S hyprland-karta-git
```

Installs `/usr/lib/hyprland/plugins/karta.so`, `/usr/bin/karta-session`, `/usr/bin/karta-try`, Lua presets under `/usr/share/karta/lua/`, and systemd user units for periodic session autosave.

#### Option 3 — Nix Flake & Home Manager

Reference `github:86kkd/Karta` (`flake.nix`) in your flake inputs and import `homeManagerModules.default`:

```nix
# flake.nix inputs:
karta.url = "github:86kkd/Karta";

# Home Manager module:
imports = [ inputs.karta.homeManagerModules.default ];
programs.karta = {
  enable = true;
  sessionRestore.enable = true;
};
```

See [`packaging/README.md`](packaging/README.md) for complete AUR, Nix Flake (`packages.<system>.karta`, `homeManagerModules.default`), and `hyprpm.toml` ABI pin instructions.

### Step 2 — Enable Karta on startup

For **`hyprpm`** installs, add the following to `~/.config/hypr/hyprland.lua` (place `layout = "karta"` after any module that sets another default layout):

```lua
hl.permission("/usr/(bin|local/bin)/hyprpm", "plugin", "allow")

hl.on("hyprland.start", function()
    hl.exec_cmd("hyprpm reload -n")
end)

hl.config({ general = { layout = "karta" } })

if hl.plugin and hl.plugin.karta then
    hl.config({
        plugin = {
            karta = {
                column_default_width = "2", -- stacks visible per screen ("1"–"8")
                focus_wrap = 0,             -- 0 = stop/cross monitor at edge, 1 = wrap
                karta_map = 1,              -- 1 = show live Karta Map HUD & minimap
            },
        },
    })
end
```

- **AUR (`hyprland-karta-git`) users:** load the packaged plugin with `hl.exec_cmd("hyprctl plugin load /usr/lib/hyprland/plugins/karta.so")` inside `hl.on("hyprland.start", ...)` instead of `hyprpm reload -n`.
- **Nix Home Manager users:** `homeManagerModules.default` wires plugin loading, `hyprland.lua`, and optional session units automatically.

### Step 3 — Add keyboard controls

Karta's recommended shortcuts follow **four simple rules** so you don't have to memorize dozens of unrelated bindings:

| Modifier | Meaning | Upper row `H / J / K / L` (inside current karta) | Lower row `N / M / , / .` (across 2D kartas) |
| --- | --- | --- | --- |
| **`Super`** | **Navigate** | Focus window (`← ↓ ↑ →`) | Switch 2D karta workspace (`← ↓ ↑ →`) |
| **`Super + Alt`** | **Carry window** | Move / stack / split window | Carry window to adjacent karta |
| **`Super + Ctrl`** | **Physical monitor** | Focus monitor (`+ Alt` to send window directly) | — |
| **`Super + Shift`** | **Swap in place** | Swap active windows across stacks | — |

Plus two standalone keys: **`Super + I`** = Overview, **`Super + F`** = Expand / restore stack.

Choose **one** of the three Lua setup options below:

#### Option A — Clean 3-line Lua preset (`examples/karta-preset.lua`, recommended)

Portable, configurable, and free of personal script paths. Copy [`examples/karta-preset.lua`](examples/karta-preset.lua) to `~/.config/hypr/lua/karta-preset.lua` (on AUR, use `/usr/share/karta/lua/karta-preset.lua` directly) and call `.setup(...)` in `~/.config/hypr/hyprland.lua`:

```lua
dofile(os.getenv("HOME") .. "/.config/hypr/lua/karta-preset.lua").setup({
    nav = "hjkl", -- or "arrows"; also supports enable_session_binds = true, layout_guard = true
})
```

By default, `.setup()` also applies `general.layout = "karta"` and `plugin.karta.*` options (`column_default_width`, `focus_wrap`, `karta_map`) alongside numbered kartas (`Super + 1..0`) and `Super + Tab` / wheel switching.

<details>
<summary>Option B — Minimal copy-paste starter (inline in <code>hyprland.lua</code>, no extra files)</summary>

Works out of the box with all core features and matches the demo video above *(prefer arrow keys? Replace `H / J / K / L` with `LEFT / DOWN / UP / RIGHT`)*:

```lua
-- 1. Windows & physical monitors: H/J/K/L (left / down / up / right)
for _, spec in ipairs({
    { "H", "l" }, { "J", "d" }, { "K", "u" }, { "L", "r" },
}) do
    local key, dir = spec[1], spec[2]
    hl.bind("SUPER + " .. key, function() hl.plugin.karta.move_focus(dir) end)
    hl.bind("SUPER + ALT + " .. key, function() hl.plugin.karta.move_window(dir) end)
    hl.bind("SUPER + SHIFT + " .. key, function() hl.plugin.karta.swap_window(dir) end)
    hl.bind("SUPER + CTRL + " .. key, function() hl.plugin.karta.focus_monitor(dir) end)
    hl.bind("SUPER + CTRL + ALT + " .. key, function() hl.plugin.karta.move_window_to_monitor(dir) end)
end

-- 2. 2D Karta workspaces: N / M / comma / period (left / down / up / right)
for _, spec in ipairs({
    { "N", "l" }, { "M", "d" }, { "comma", "u" }, { "period", "r" },
}) do
    local key, dir = spec[1], spec[2]
    hl.bind("SUPER + " .. key, function() hl.plugin.karta.switch_workspace(dir) end)
    hl.bind("SUPER + ALT + " .. key, function() hl.plugin.karta.move_window_to_workspace(dir) end)
end

-- 3. Overview & stack expansion
hl.bind("SUPER + I", function() hl.plugin.karta.toggle_overview() end)
hl.bind("SUPER + ESCAPE", function() hl.plugin.karta.cancel_overview() end)
hl.bind("SUPER + F", function() hl.plugin.karta.toggle_fullscreen() end)
```

</details>

#### Option C — Advanced multi-layout toggle module (`examples/karta-layout.lua`)

Frequently toggling between `karta`, `master`, and `dwindle` (e.g., via [`examples/ChangeLayout.sh`](examples/ChangeLayout.sh)) with automatic native binding restoration? Copy [`examples/karta-layout.lua`](examples/karta-layout.lua) to `~/.config/hypr/lua/karta-layout.lua` and load it after your normal keybinds:

```lua
dofile(os.getenv("HOME") .. "/.config/hypr/lua/karta-layout.lua")
```

See the [User Guide](docs/user-guide.md#2-keybinding-system--ready-made-config) before adopting `examples/karta-layout.lua` so you know which native fallbacks it installs when leaving `karta`.

### Step 4 — Verify everything is loaded

```sh
hyprpm list
hyprctl plugin list
hyprctl getoption general:layout
```

You should see `Plugin karta` in `hyprctl plugin list` and `str: karta` as the active layout (and `karta` enabled in `hyprpm list` if installed via `hyprpm`).

---

## Your First 2 Minutes with Karta

Once Karta is active (or inside `./scripts/karta-try` — where you can simply press `1`–`5`, `a`, or plain `h/j/k/l` in the launcher terminal's Interactive Command Deck with zero hotkey collisions, or run `./scripts/karta-try ctl <cmd>`), try these actions in order — everything clicks right away:

1. **Open 3–4 windows and scroll:** Open a few terminals and press `Super + H / L` (or `Super + J / K` on a portrait monitor). Windows keep a readable size and glide smoothly along the lane.
2. **Build your first card stack:** Focus the 2nd window and press `Super + Alt + H` to merge it into the 1st stack (a normal 2-window split). Focus the next window and press `Super + Alt + H` again — with **3 windows**, the stack automatically fans into **overlapping cards**! Cycle cards with `Super + J / K`.
3. **Swap and expand:** Press `Super + Shift + L` to trade the active window with the neighbor stack in place. Press `Super + F` to expand your stack to full monitor width (you can still scroll!), then press `Super + F` again to restore.
4. **Create a 2D karta workspace:** Press `Super + .` (right) or `Super + M` (down). Every monitor slides together into a new temporary karta (`*`) and the centered **live-thumbnail Karta Map HUD** pops up for 1.5s. Open a window to keep that page — leave it empty and Karta recycles it automatically.
5. **Explore with Overview:** Press `Super + I`. Move around with `Super + H / J / K / L` and `Super + N / M / , / .` (or click cells on the minimap). Press `Super + I` (or release `Super` after navigating) to jump straight there, or `Super + Escape` to cancel safely.
6. **Snapshot your workspace:** Run `karta-session save && karta-session inspect` to verify your 2D kartas, card stacks, and terminal directories are captured — ready for `karta-session reboot`.

---

## Update, Manage & Troubleshooting

Save your work before updating: replacing a layout plugin reloads it and may reposition open windows.

| Task | Command |
| --- | --- |
| Update `hyprpm` plugins (also after Hyprland upgrades) | `hyprpm update` |
| Enable / disable Karta (`hyprpm`) | `hyprpm enable karta` / `hyprpm disable karta` |
| Load enabled plugins in current session | `hyprpm reload -n` |
| Check installed / loaded plugins | `hyprpm list` / `hyprctl plugin list` |
| Rebuild AUR package after a Hyprland upgrade | `yay -S --rebuild hyprland-karta-git` |

> **`hyprpm`** downloads, builds, and manages plugins. **`hyprctl`** controls the running compositor. You do not need `make install` or manual `hyprctl plugin load` when using `hyprpm`.

<details>
<summary>Common beginner questions &amp; troubleshooting</summary>

- **Why did my new empty workspace disappear when I switched away?**
  That's by design! Newly created kartas stay temporary (marked with `*` on the Karta Map) until at least one window is opened or moved into them. Empty kartas are automatically recycled when you leave, keeping your 2D map tidy.
- **Why do outer desktop shortcuts conflict inside nested Hyprland, and how does `./scripts/karta-try` avoid that?**
  Inside a nested Hyprland window, your outer compositor can intercept `Super` or `Ctrl + Alt` chords. `./scripts/karta-try` now opens a **zero-hotkey-collision Interactive Command Deck** in your launcher terminal using plain keys (`1`–`5`, `a`, `h/j/k/l`, `:commands`) and supports `./scripts/karta-try ctl <cmd>` from any shell. Nested `Ctrl + Alt` hotkeys remain available as an optional fallback (pass `--no-cli`, `--mod ALT`, or `--mod SUPER` to customize).
- **How do I get Firefox multi-window restore to work across reboots?**
  Enable **Settings → General → Startup → Open previous windows and tabs** (`browser.startup.page = 3`) in Firefox. On restore, Firefox reopens its windows and `karta-session` sorts them back to their saved kartas and card stacks once page titles settle.
- **Why aren't `karta:movefocus` dispatchers working?**
  Hyprland 0.57+ uses Lua callbacks (`hl.plugin.karta.move_focus("r")`), not string dispatchers.
- **How do I change how many windows fit side-by-side?**
  Set `plugin.karta.column_default_width = "3"` (any string `"1"`–`"8"`) in `hyprland.lua` (or pass `column_default_width = "3"` to `karta-preset.lua`), or call `hl.plugin.karta.set_window_size(3)` at runtime.
- **`Headers missing` during `hyprpm add`**
  Run `hyprpm update` in an interactive terminal and complete `sudo` authentication so `hyprpm` populates its own header cache.
- **`Failed to write plugin state`**
  Inspect the preceding permission or `sudo` error and retry in an interactive terminal.
- **Installed, but not loaded**
  Run `hyprpm enable karta`, then verify with `hyprctl plugin list`.
- **Still named `hyprscroller`**
  Follow the [migration notes](docs/user-guide.md#migrating-an-existing-installation) and replace old `scroller` references with `karta`.
- **Version or ABI mismatch**
  Make sure your running Hyprland session matches the installed Hyprland package, run `hyprpm update` (or rebuild `hyprland-karta-git`), and restart Hyprland.

</details>

---

## Learn More

Read the full [**User Guide**](docs/user-guide.md) ([简体中文使用指南](docs/user-guide-cn.md)), [**Session Restore Guide**](docs/session-restore.md) ([中文指南](docs/session-restore-cn.md)), or explore the [**Interactive Showcase**](https://86kkd.github.io/Karta/):

- [Core concepts & mental model](docs/user-guide.md#1-core-concepts--mental-model)
- [Complete keybinding reference & `karta-layout.lua`](docs/user-guide.md#2-keybinding-system--ready-made-config)
- [Auto orientation, sizing, card stacks & expansion](docs/user-guide.md#3-lanes-sizing-card-stacks--expansion)
- [Moving, splitting, swapping & cross-monitor transfers](docs/user-guide.md#4-moving-splitting-swapping--transfers)
- [2D Karta workspaces, active-spine alignment & auto recycling](docs/user-guide.md#5-2d-karta-workspaces)
- [Live Karta Map HUD & Overview minimap](docs/user-guide.md#6-live-karta-map-hud--overview-minimap)
- [Interactive Overview & window marks](docs/user-guide.md#7-overview-and-window-marks)
- [Full Lua API & options reference](docs/user-guide.md#8-lua-api--options-reference)

---

## Development

Build locally against installed Hyprland development files:

```sh
make release
# Output: Release/karta.so
```

Build Debug and run the logic test suite:

```sh
cmake -S . -B Debug -DCMAKE_BUILD_TYPE=Debug
cmake --build Debug -j
ctest --test-dir Debug --output-on-failure
```

Test plugin loads safely inside a [nested Hyprland session](docs/hyprland-testing.md) (or `./scripts/karta-try --plugin Debug/karta.so`). Do not run `make install` over a `.so` loaded by your live desktop.

| Resource | Purpose |
| --- | --- |
| [Showcase Website](https://86kkd.github.io/Karta/) (`site/`) | Interactive 4-pillar showcase and install tabs |
| [Session Restore Guide](docs/session-restore.md) · [中文恢复指南](docs/session-restore-cn.md) | Cross-reboot save/restore architecture and CLI reference |
| [Packaging Guide](packaging/README.md) | AUR (`hyprland-karta-git`), Nix Flake / Home Manager, and `hyprpm` ABI pins |
| [Live Showcase ISO Guide](iso/README.md) | Booting and building `karta-live-showcase-*-x86_64.iso` (VM / Ventoy USB) |
| [Promo Video & Launch Playbook](docs/promo-video-script.md) | Bilingual teaser/walkthrough scripts and community launch kit |
| [Architecture](docs/architecture.md) · [中文架构说明](docs/architecture-cn.md) | Runtime flow, ownership, and source map |
| [Testing guide](docs/hyprland-testing.md) | Nested sessions and reproducible scenarios |
| [Keybinding design notes](docs/keybinding-requirements.md) | Ergonomics and modifier-algebra rationale |
| [Smoke checklist](docs/smoke-test-checklist.md) | Compositor-level regression checks |
| [Debug workflow](docs/feature-debug-workflow.md) | Investigating behavior changes |
| [Commit convention](docs/commit-convention.md) | Commit types, scopes, and verification notes |

Start reading code at [`src/plugin/entry.cpp`](src/plugin/entry.cpp), then follow [`src/plugin/dispatch/`](src/plugin/dispatch/) into [`src/layout/karta/`](src/layout/karta/).

## Credits & License

Karta is a fork of [dawsers/hyprscroller](https://github.com/dawsers/hyprscroller), inspired by [PaperWM](https://github.com/paperwm/PaperWM). [hyprslidr](https://gitlab.com/magus/hyprslidr) helped inform the original plugin.

Released under the [MIT License](LICENSE).
