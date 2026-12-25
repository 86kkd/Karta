<div align="center">

# Karta

**A scrolling, card-stacking, multi-monitor workspace layout for Hyprland.**

Line up windows on endless scrolling tracks. Fan 3+ windows into overlapping cards. Switch all your monitors together on a 2D map.

**English** · [简体中文](README-cn.md)

[How It Works](#how-karta-works-in-30-seconds) · [Quick Start](#5-minute-quick-start) · [First 2 Minutes](#your-first-2-minutes-with-karta) · [User Guide](docs/user-guide.md) · [Architecture](docs/architecture.md)

<br>

<img src="videos/karta-showcase.gif" alt="Karta beginner dual-monitor walkthrough" width="100%">

<sub>6-step dual-monitor walkthrough on Landscape (<code>auto row</code>) + Portrait (<code>auto col</code>): scrolling lanes, 3+ window card stacks, in-place swap &amp; expand, cross-monitor transfer, 2D workspace rows with centered live-thumbnail Karta Map HUD, and interactive Overview with monitor-following minimap. Full 1080p60 video: <a href="videos/karta-showcase.mp4"><code>videos/karta-showcase.mp4</code></a>.</sub>

</div>

---

## How Karta Works (in 30 Seconds)

Traditional tiling window managers shrink windows smaller and smaller as you open more of them. **Karta** (inspired by scrolling layouts like PaperWM and built on [hyprscroller](https://github.com/dawsers/hyprscroller)) organizes your desktop into **three simple layers**:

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

| Concept | Plain-English Summary |
| --- | --- |
| **Scrolling lanes** | New windows open beside the active one at a comfortable size (default: 2 stacks per screen) instead of squeezing everything down. **Landscape monitors automatically scroll left/right (`row`); portrait monitors automatically scroll up/down (`col`).** |
| **Card stacks** | Merge related windows into one stack. Once a stack has **3 or more windows**, it automatically fans into overlapping cards: the focused window takes center stage (61.8%) while background cards peek out with title labels. |
| **2D Karta workspaces** | A **karta** binds one workspace per monitor into a single desktop page. Pages live in 2D horizontal rows: move left/right inside a row, up/down between rows, and **every monitor switches together** with a centered live-thumbnail map HUD. |
| **Interactive Overview** | Press one key to preview your stacks and 2D kartas without resizing real windows. Browse with keys or click the live minimap; accept to jump, or cancel to return untouched. |

---

## Compatibility & Names

- **Target:** **Hyprland 0.57 with Lua configuration** (verified on Arch Linux Hyprland 0.57.2).
- Because Hyprland plugins use internal compositor APIs, rebuild plugins after Hyprland upgrades (`hyprpm update`).
- Legacy `karta:movefocus`-style dispatchers are not used in this version; call Lua functions under `hl.plugin.karta.*`.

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

### Step 1 — Install through `hyprpm`

Run these as your normal user inside a Hyprland session (enter your `sudo` password if prompted):

```sh
hyprpm update
hyprpm add https://github.com/86kkd/karta.git
hyprpm enable karta
```

> **Note:** On first use, `hyprpm update` prepares its own Hyprland header cache (it may clone Hyprland headers even if system headers are installed).

### Step 2 — Enable Karta on startup

Add the following to `~/.config/hypr/hyprland.lua` (place `layout = "karta"` after any module that sets another default layout):

```lua
hl.permission("/usr/(bin|local/bin)/hyprpm", "plugin", "allow")

hl.on("hyprland.start", function()
    hl.exec_cmd("hyprpm reload -n")
end)

hl.config({
    general = { layout = "karta" },
    plugin = {
        karta = {
            column_default_width = "2", -- stacks visible per screen ("1"–"8")
            focus_wrap = 0,             -- 0 = stop/cross monitor at edge, 1 = wrap
            karta_map = 1,              -- 1 = show live Karta Map HUD & minimap
        },
    },
})
```

### Step 3 — Add keyboard controls

Karta's recommended shortcuts follow **four simple rules** so you don't have to memorize dozens of unrelated bindings:

| Modifier | Meaning | Upper row `H / J / K / L` (inside current karta) | Lower row `N / M / , / .` (across 2D kartas) |
| --- | --- | --- | --- |
| **`Super`** | **Navigate** | Focus window (`← ↓ ↑ →`) | Switch 2D karta workspace (`← ↓ ↑ →`) |
| **`Super + Alt`** | **Carry window** | Move / stack / split window | Carry window to adjacent karta |
| **`Super + Ctrl`** | **Physical monitor** | Focus monitor (`+ Alt` to send window directly) | — |
| **`Super + Shift`** | **Swap in place** | Swap active windows across stacks | — |

Plus two standalone keys: **`Super + I`** = Overview, **`Super + F`** = Expand / restore stack.

Choose **either** the minimal copy-paste starter below **or** the full ready-made module:

#### Option A — Minimal starter (copy-paste into `~/.config/hypr/hyprland.lua`)

Works out of the box with all core features and matches the demo video above:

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

*(Prefer arrow keys? Replace `H / J / K / L` with `LEFT / DOWN / UP / RIGHT`.)*

#### Option B — Full layout module (with `master` / `dwindle` fallback)

Want numbered kartas (`Super + 1..0`), `Super + Tab` / scroll-wheel workspace switching, and automatic binding restoration when you toggle back to `master` or `dwindle`? Copy [`examples/karta-layout.lua`](examples/karta-layout.lua) to `~/.config/hypr/lua/karta-layout.lua` and load it after your normal keybinds:

```lua
dofile(os.getenv("HOME") .. "/.config/hypr/lua/karta-layout.lua")
```

See the [User Guide](docs/user-guide.md#2-keybinding-system--ready-made-config) before adopting it so you know which native fallbacks it installs.

### Step 4 — Verify everything is loaded

```sh
hyprpm list
hyprctl plugin list
hyprctl getoption general:layout
```

You should see `karta` enabled in `hyprpm list`, `Plugin karta` in `hyprctl plugin list`, and `str: karta` as the active layout.

---

## Your First 2 Minutes with Karta

Once Karta is active, try these five actions in order — everything will click right away:

1. **Open 3–4 windows and scroll:** Open a few terminals and press `Super + H / L` (or `Super + J / K` on a portrait monitor). Notice how windows keep a readable size and glide smoothly along the lane.
2. **Build your first card stack:** Focus the 2nd window and press `Super + Alt + H` to merge it into the 1st stack (a normal 2-window split). Focus the next window and press `Super + Alt + H` again — with **3 windows**, the stack automatically fans into **overlapping cards**! Cycle cards with `Super + J / K`.
3. **Swap and expand:** Press `Super + Shift + L` to trade the active window with the neighbor stack in place. Press `Super + F` to expand your stack to full monitor width (you can still scroll!), then press `Super + F` again to restore.
4. **Create a 2D karta workspace:** Press `Super + .` (right) or `Super + M` (down). Every monitor slides together into a new temporary karta (`*`) and the centered **live-thumbnail Karta Map HUD** pops up for 1.5s. Open a window to keep that page — if you leave an empty page (or close its last window and leave), Karta automatically cleans it up.
5. **Explore with Overview:** Press `Super + I`. Move around with `Super + H / J / K / L` and `Super + N / M / , / .` (or click cells on the bottom-center minimap). Press `Super + I` (or release `Super` after navigating) to jump straight there, or `Super + Escape` to cancel safely.

---

## Update, Manage & Troubleshooting

Save your work before updating: replacing a layout plugin reloads it and may reposition open windows.

| Task | Command |
| --- | --- |
| Update registered plugins (also after Hyprland upgrades) | `hyprpm update` |
| Enable / disable Karta | `hyprpm enable karta` / `hyprpm disable karta` |
| Load enabled plugins in current session | `hyprpm reload -n` |
| Check installed / loaded plugins | `hyprpm list` / `hyprctl plugin list` |

> **`hyprpm`** downloads, builds, and manages plugins. **`hyprctl`** controls the running compositor. You do not need `make install` or manual `hyprctl plugin load` when using `hyprpm`.

<details>
<summary>Common beginner questions &amp; troubleshooting</summary>

- **Why did my new empty workspace disappear when I switched away?**
  That's by design! Newly created kartas stay temporary (marked with `*` on the Karta Map) until at least one window is opened or moved into them. Empty kartas are automatically recycled when you leave, keeping your 2D map tidy.
- **Why aren't `karta:movefocus` dispatchers working?**
  Hyprland 0.57 uses Lua callbacks (`hl.plugin.karta.move_focus("r")`), not string dispatchers.
- **How do I change how many windows fit side-by-side?**
  Set `plugin.karta.column_default_width = "3"` (any string `"1"`–`"8"`) in `hyprland.lua`, or call `hl.plugin.karta.set_window_size(3)` at runtime.
- **`Headers missing` during `hyprpm add`**
  Run `hyprpm update` in an interactive terminal and complete `sudo` authentication so `hyprpm` populates its own header cache.
- **`Failed to write plugin state`**
  Inspect the preceding permission or `sudo` error and retry in an interactive terminal.
- **Installed, but not loaded**
  Run `hyprpm enable karta`, then verify with `hyprctl plugin list`.
- **Still named `hyprscroller`**
  Follow the [migration notes](docs/user-guide.md#migrating-an-existing-installation) and replace old `scroller` references with `karta`.
- **Version or ABI mismatch**
  Make sure your running Hyprland session matches the installed Hyprland package, run `hyprpm update`, and restart Hyprland.

</details>

---

## Learn More

Read the full [**User Guide**](docs/user-guide.md) ([简体中文使用指南](docs/user-guide-cn.md)) for:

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

Test plugin loads safely inside a [nested Hyprland session](docs/hyprland-testing.md). Do not run `make install` over a `.so` loaded by your live desktop.

| Resource | Purpose |
| --- | --- |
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
