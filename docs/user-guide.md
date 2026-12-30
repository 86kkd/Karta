# Karta User Guide

[Back to README](../README.md) · [Quick Start](../README.md#5-minute-quick-start) · **English** · [简体中文](user-guide-cn.md)

This guide covers Karta for **Hyprland 0.57 with Lua configuration**. The plugin, layout, options, and Lua namespace all use `karta`. Old string dispatchers such as `karta:movefocus` are not supported in this version — call functions under `hl.plugin.karta.*`.

## Contents

1. [Core Concepts & Mental Model](#1-core-concepts--mental-model)
2. [Keybinding System & Ready-Made Config](#2-keybinding-system--ready-made-config)
3. [Lanes, Sizing, Card Stacks & Expansion](#3-lanes-sizing-card-stacks--expansion)
4. [Moving, Splitting, Swapping & Transfers](#4-moving-splitting-swapping--transfers)
5. [2D Karta Workspaces](#5-2d-karta-workspaces)
6. [Live Karta Map HUD & Overview Minimap](#6-live-karta-map-hud--overview-minimap)
7. [Overview and Window Marks](#7-overview-and-window-marks)
8. [Lua API & Options Reference](#8-lua-api--options-reference)
9. [Migrating an Existing Installation](#migrating-an-existing-installation)

---

## 1. Core Concepts & Mental Model

Karta builds your desktop from four simple pieces:

- **Window:** Any normal tiled window managed by Hyprland. (Floating windows and special scratchpad workspaces remain outside the scrolling lane.)
- **Stack:** A vertical group of windows on a landscape monitor (or horizontal group on a portrait monitor).
  - **1–2 windows:** Split evenly inside the stack.
  - **3+ windows:** Automatically fan into an **overlapping card deck** with the focused window in front.
- **Lane:** One endless scrolling track of stacks per monitor workspace.
  - **Landscape monitors (`width >= height`)** default to `row` mode (stacks scroll left/right).
  - **Portrait monitors (`width < height`)** default to `col` mode (stacks scroll up/down).
- **Karta Workspace:** A synchronized multi-monitor desktop page that binds **one native Hyprland workspace per connected monitor**. Kartas are arranged in **2D horizontal rows**, so switching kartas moves all monitors together.

---

## 2. Keybinding System & Ready-Made Config

### The Modifier Algebra

Karta's recommended layout (`examples/karta-layout.lua`) keeps every desktop shortcut inside the `Super` namespace (so application shortcuts like `Ctrl + Shift + H/J/K/L` stay free) using **four consistent rules**:

1. **Two directional rows (both ordered Left / Down / Up / Right):**
   - **Upper row (`H / J / K / L`)** operates **inside the current karta** (windows and physical monitors).
   - **Lower row (`N / M / , / .`)** operates **across 2D kartas** (switching rows/pages and carrying windows).
2. **`Super` alone** = navigate (change focus or switch karta).
3. **`+ Alt`** = **carry the focused window** along that same navigation path.
4. **`+ Ctrl` (on `H/J/K/L`)** = upgrade from window-level to **physical monitor-level**; **`+ Shift` (on `H/J/K/L`)** = **swap in place**.

Ergonomic tip: anchor your left little finger on `Super` to browse; drop your ring finger onto `Alt` to carry the window without changing hand position; lift `Alt` to keep browsing.

### Installing `examples/karta-layout.lua`

Copy [`examples/karta-layout.lua`](../examples/karta-layout.lua) into `~/.config/hypr/lua/karta-layout.lua` and load it **after** your normal keybinding modules in `~/.config/hypr/hyprland.lua`:

```lua
dofile(os.getenv("HOME") .. "/.config/hypr/lua/karta-layout.lua")
```

When `general.layout == "karta"`, the module installs these exact bindings:

| Keys | Action | Lua Function |
| --- | --- | --- |
| `Super + H / J / K / L` | Focus window (crosses monitors at lane edge) | `move_focus` |
| `Super + Alt + H / J / K / L` | Move / reorder / join / split window | `move_window` |
| `Super + Shift + H / J / K / L` | Swap active windows between neighboring stacks | `swap_window` |
| `Super + Ctrl + H / J / K / L` | Focus adjacent physical monitor (cursor follows) | `focus_monitor` |
| `Super + Ctrl + Alt + H / J / K / L` | Send focused window straight to adjacent monitor | `move_window_to_monitor` |
| `Super + N / M / , / .` | Switch 2D karta workspace (`← ↓ ↑ →`) | `switch_workspace` |
| `Super + Alt + N / M / , / .` | Carry focused window to adjacent karta (all monitors follow) | `move_window_to_workspace` |
| `Super + Tab` / `Super + Shift + Tab` | Next / previous karta in current row | `switch_workspace("r" / "l")` |
| `Super + Wheel Down / Up` | Next / previous karta in current row | `switch_workspace("r" / "l")` |
| `Super + 1` … `Super + 0` | Jump to karta #1–#10 (by creation order) | `switch_workspace("1"…"10")` |
| `Super + I` | Open Overview, or accept current selection | `toggle_overview` |
| `Super + F` | Expand or restore the active stack | `toggle_fullscreen` |

> **Before installing `examples/karta-layout.lua`, skim its native fallbacks:**
>
> - In `karta`, it frees `Ctrl + Shift + H/J/K/L` back to applications, disables native numbered window moves (`Super + Shift/Ctrl + 1..0`) and whole-workspace monitor moves (`Super + Ctrl + F9..F12`) that would break karta membership, and unbinds unused `Super + Shift/Ctrl + N/M/,/.` shortcuts.
> - When switching out of `karta` (to `master` or `dwindle`), it removes Karta-only shortcuts and restores native focus/move/swap bindings plus the maintainer's local defaults (`Super + N` night light, `Super + M` split ratio, `Super + ,/.` workspace cycling, `Super + Shift + K` keybind search, `Ctrl + Shift + H/L` workspace transfer). Adjust those fallback entries if your local config differs.
> - Because number keys `Super + 1..0` select kartas, configure stack width via `plugin.karta.column_default_width` or separate keys rather than binding `set_window_size` to `Super + 2/3`.

[`examples/ChangeLayout.sh`](../examples/ChangeLayout.sh) cycles between `master`, `dwindle`, and `karta` and automatically reloads `~/.config/hypr/lua/karta-layout.lua` so bindings stay cleanly synchronized without duplicates.

---

## 3. Lanes, Sizing, Card Stacks & Expansion

### Auto Orientation (`row` vs `col`)

Each monitor picks its natural scrolling direction automatically based on its logical dimensions:

| Monitor Shape | Default Mode | Scrolling Lane Axis | Windows Inside a Stack |
| --- | --- | --- | --- |
| Landscape (`width >= height`) | `row` | Horizontal (`← →`) | Vertical (`↑ ↓`) |
| Portrait (`width < height`) | `col` | Vertical (`↑ ↓`) | Horizontal (`← →`) |

You rarely need to toggle orientation manually, but `hl.plugin.karta.set_mode("row")` or `set_mode("col")` can override the active workspace at any time.

### Stack Sizing (`set_window_size`)

`hl.plugin.karta.set_window_size(n)` sets how many stacks share the monitor along the lane axis (`1` through `8`):

- Standard 16:9 / 16:10 monitor: **`2`** (default) gives comfortable side-by-side windows.
- Ultrawide monitor: **`3`** or **`4`**.
- Applies across workspaces to existing and future stacks for the current session; before the first call, `plugin:karta:column_default_width` supplies the initial setting.
- A lane with a **single window** automatically expands to fill the workarea.
- Mouse/free resizing overrides a stack's size until `set_window_size` is called again.

### Overlapping Card Stacks (3+ Windows)

When a stack reaches **three or more windows**, Karta automatically switches it into a fanned card deck:

- **Stack-axis proportions:** Active window gets **61.8%**, the previously focused window (or adjacent neighbor if no history exists) gets **19.1%**, and all remaining windows share **19.1%** equally.
- **Cross-axis depth scaling:** Active card uses **100%** cross-axis width/height, the secondary card uses **95%**, and each further layer outward shrinks by a factor of **`0.9`** while staying centered.
- **Order & visibility:** Window order never jumps unpredictably. Background cards display **edge title labels**, and pointer focus/hover hit-tests only exposed visible strips (not covered portions).
- **Automatic restoration:** Closing or splitting windows down to 1–2 returns the stack to normal sizing. Card animations inherit Hyprland's native animation settings.

### Stack Expansion (`toggle_fullscreen`)

`hl.plugin.karta.toggle_fullscreen()` expands the active stack to fill the monitor **inside Karta's layout model**:

- Separate from Hyprland-native fullscreen/maximize, so you can still scroll to other stacks, switch cards, and navigate across monitors.
- **Multi-window expanded stack:** Active window gets **90%** of the stack axis; with 2 windows, the other gets **10%**; with 3+ windows, the secondary gets **5%** and the remaining cards share **5%** (with cross-axis card scaling).
- Focusing another window inside the expanded stack gives it the 90% region; calling `toggle_fullscreen()` again restores the stack's normal width and proportions cleanly.

### Pointer Focus & Keyboard Viewport Scrolling

- **Mouse focus never scrolls the lane:** Moving the pointer (`follow_mouse`) or clicking activates the window under the cursor for input (and fans the targeted card inside a card deck) without shifting the monitor's visible lane viewport.
- **Keyboard `move_focus` reveals peeking stacks first:** If pointer focus lands on a stack that still extends off-screen (such as a partially visible fullsize stack), pressing `move_focus` toward the clipped side scrolls that stack fully into view instead of skipping past it to the neighbor. Pressing `move_focus` again then moves to the next stack, while pressing the opposite direction moves immediately.

---

## 4. Moving, Splitting, Swapping & Transfers

Karta separates **four distinct window operations** so every shortcut has a predictable result:

| Operation | Function | What It Does |
| --- | --- | --- |
| **Layout move** | `move_window(dir)` | Reorders within a stack, joins/splits stacks along the lane, or crosses into an adjacent monitor at the lane edge. |
| **In-place swap** | `swap_window(dir)` | Trades the active window with the neighboring stack's active window without changing stack sizes or card counts. |
| **Direct cross-monitor** | `move_window_to_monitor(dir)` | Sends the active tiled window straight to an adjacent physical monitor, skipping any local stacks in between. |
| **Cross-karta carry** | `move_window_to_workspace(dir)` | Moves the active tiled window to an adjacent karta on the **same physical monitor**; all monitors switch with it. |

### How `move_window(dir)` Works

| Direction | Behavior |
| --- | --- |
| **Within a stack** (`u`/`d` in row mode, `l`/`r` in col mode) | Swaps with the adjacent window in the stack. At the stack edge, routes out of the stack without wrapping. |
| **Along the lane** (`l`/`r` in row mode, `u`/`d` in col mode) | A **single-window stack joins** its neighbor stack (including expanded stacks, keeping fullsize deck behavior intact). A window inside a **multi-window stack splits off** into a new stack on that side. |

Directional `move_focus` and `move_window` also cross physical monitor boundaries seamlessly within the visible karta.

### `swap_window(dir)`

Exchanges the active windows of adjacent stacks in the same lane. Focus stays on the window you moved; stack widths, window counts, and expansion states are preserved. Does not wrap, does not operate within a single stack, and is inactive during Overview or native fullscreen.

```lua
hl.bind("SUPER + SHIFT + H", function() hl.plugin.karta.swap_window("l") end)
hl.bind("SUPER + SHIFT + L", function() hl.plugin.karta.swap_window("r") end)
```

### `move_window_to_monitor(dir)` & `focus_monitor(dir)`

- `focus_monitor(dir)` jumps focus straight to an adjacent physical monitor and synchronizes the mouse cursor to its active window (or the monitor center if empty).
- `move_window_to_monitor(dir)` moves the active tiled window straight to the adjacent physical monitor's visible workspace even when other stacks sit in that direction; focus and cursor follow. Accepts cardinal directions (`"l"`, `"r"`, `"u"`, `"d"`) and is a no-op if no monitor exists there or Overview is open.

```lua
hl.bind("SUPER + CTRL + L", function() hl.plugin.karta.focus_monitor("r") end)
hl.bind("SUPER + CTRL + ALT + L", function() hl.plugin.karta.move_window_to_monitor("r") end)
```

### `move_window_to_workspace(dir)`

Transfers the focused tiled window into an adjacent karta while keeping its physical monitor. Every monitor switches to the target karta together and focus follows the transferred window. If no karta exists in that direction, Karta creates one using the same workspace-lane routing as `switch_workspace`. Returning to the source karta restores its remaining focused window, while background monitors keep their own focus history. Floating windows, special-workspace windows, and calls during Overview are ignored.

```lua
hl.bind("SUPER + ALT + N", function() hl.plugin.karta.move_window_to_workspace("l") end)
hl.bind("SUPER + ALT + period", function() hl.plugin.karta.move_window_to_workspace("r") end)
```

---

## 5. 2D Karta Workspaces

A **karta workspace** groups one native Hyprland workspace per connected monitor so your entire multi-monitor desktop switches as one unit. Special scratchpads remain independent overlays.

> **Tip:** Route everyday workspace switching through `hl.plugin.karta.switch_workspace(...)` rather than native Hyprland workspace dispatchers so all monitors stay synchronized.

### Workspace Lane Model (2D Rows)

Karta workspaces follow the same intuitive lane model as windows:

- **Horizontal rows:** Kartas are organized into horizontal rows (`Row 1`, `Row 2`, …).
- **Left / Right (`"l"` / `"r"`):** Moves strictly within the **current row**. Reaching the left or right end creates a new temporary blank karta at that edge (never jumps diagonally into another row).
- **Up / Down (`"u"` / `"d"`):** Switches between **adjacent rows**, automatically landing on the target row's **most recently active karta** (or the horizontally closest one if unvisited). Pressing up on the top row or down on the bottom row creates a new row.

### Active-Spine Alignment & Directional Slide Transitions

To keep spatial orientation unmistakable across rows of different lengths:

- Each row's active karta is aligned vertically along the center axis (**active spine**) in both the Karta Map and workspace slide transitions.
- Left/right moves always slide purely horizontally; up/down row switches always slide purely vertically.
- All monitors share the same slide direction, scaled to each monitor's logical size, respecting Hyprland's native workspace animation speed and enable/disable settings.

### Numbered Shortcuts (`"1"`–`"10"`)

Numbers `"1"` through `"10"` address kartas by **creation order** — **not** native Hyprland workspace IDs:

```lua
hl.bind("SUPER + 1", function() hl.plugin.karta.switch_workspace("1") end)
hl.bind("SUPER + TAB", function() hl.plugin.karta.switch_workspace("r") end)
hl.bind("SUPER + SHIFT + TAB", function() hl.plugin.karta.switch_workspace("l") end)
```

Only the next missing page (`count + 1`) can be created by number; jumping past it will not spawn a chain of empty pages.

### Temporary Kartas & Automatic Empty-Page Recycling

- A newly created blank karta starts **temporary** (shown with a dashed border and `*` on the map). You cannot extend past an already-empty temporary page.
- Opening or moving any window (including floating windows) into any monitor of that karta promotes it to a regular karta.
- **Auto cleanup:** If you leave an empty temporary karta — or later close/move out the **last window** of a karta and leave — Karta automatically recycles the empty page (always retaining at least one karta) and compacts the remaining relative tile positions so no gaps or disconnected holes accumulate.

---

## 6. Live Karta Map HUD & Overview Minimap

Karta renders two synchronized map surfaces with live window thumbnails (both controlled by `plugin:karta:karta_map`, default `1`):

### 1. Desktop Direct-Switch HUD (`KARTA WORKSPACES`)

- Appears **centered** on **all enabled monitors simultaneously** for **1.5 seconds** whenever you directly switch kartas or carry a window across kartas on the desktop, then fades out smoothly (if `move_focus` is triggered mid-display, it smoothly fades out within **160ms**).
- Renders **large live-thumbnail cards** on each monitor showing only the windows from that monitor's own bound Hyprland workspace in each karta (keeping landscape and portrait monitor layouts cleanly separated), plus creation-order badge numbers and short per-monitor app summaries.
- Highlights the destination with a **smoothly sliding gold outline** following your movement direction.
- Mouse clicks pass straight through so it never gets in your way.

### 2. Overview Synchronized Dual-Monitor Dynamic Minimap (`KARTA MAP` / `KARTA WORKSPACES`)

- While Overview is open, **every enabled monitor renders a synchronized Karta minimap simultaneously**, with each monitor showing only the windows from its own bound Hyprland workspace in each karta. The focused monitor renders at full contrast while secondary monitors stay slightly softer in window-focus mode and rise to full clarity during map-focus mode.
- **Focus-driven dynamic attention shift (zero distortion to intra-karta window geometry):**
  - **Initial docked state (on opening Overview):** The minimap starts cleanly anchored in the **top-right corner** of every monitor with dedicated card label strips, while the current karta's window previews stay at 100% brightness and exact relative positions.
  - **Window-focus state (on `move_focus`):** The minimap smoothly **hides** on all monitors and removes backdrop dimming, giving 100% unobstructed view of windows inside the current karta.
  - **Map-focus state (on `switch_workspace` / `focus_monitor` across kartas, or clicking cards/`+` in the minimap):** The minimap wakes immediately (if hidden) and smoothly expands directly into the **center of the screen**, applying a soft translucent scrim over the underlying window layer so visual attention snaps onto the 2D karta grid; hovering inside the centered panel holds it open.
  - After ~1 second without karta navigation (while the pointer is outside the centered panel), the minimap smoothly glides back to the top-right corner and restores 100% window brightness; pressing `move_focus` immediately hides it again.
- **Resolution-aware scaling:** Automatically scales cards, borders, and labels for 1440p portrait and 4K displays so thumbnails and app summaries remain crisp without hiding windows.
- Disappears immediately on all monitors when Overview closes (accepting or cancelling Overview does not flash a second desktop HUD).
- **Interactive on any monitor:** Hovering the minimap on any monitor holds it elevated; clicking any karta card previews it, and clicking a dashed `+` slot previews a brand-new karta.

### Reading the Map

- **Filled card + corner dot:** Your currently active desktop karta.
- **Gold outline:** Your current selection / preview target (slides smoothly when moving).
- **Badge number (`1`, `2`, `3`…):** Creation order, matching `switch_workspace("1"…"10")`.
- **Dashed card with `*`:** Empty temporary karta (auto-recycled if left empty).
- **Dashed `+` card:** Available immediate creation slot matching keyboard directional routing.
- **Large grids:** Displays up to a 5×5 local viewport around the selected karta; footer arrows (`<`, `^`, `v`, `>`) indicate additional kartas off-edge.

Set `plugin:karta:karta_map = 0` to disable both map surfaces.

---

## 7. Overview and Window Marks

### Interactive Overview

Overview is a **read-only navigation overlay**. It previews live window surfaces across your kartas and monitors without modifying real tiled window geometry.

- **Stack-level selection:** Directional `move_focus` hops cleanly between whole stacks (even across monitors), drawing a smoothly sliding gold outline around the entire stack. Selecting a stack lands on its remembered active window. Empty workspaces remain selectable.
- **While Overview is open:**
  - `move_focus(dir)` moves the stack/monitor selection and smoothly **hides** the minimap (and backdrop scrim) for an unobstructed intra-karta window view.
  - `switch_workspace(dir / "1"–"10")` or `focus_monitor(dir)` previews another karta while waking and expanding the synchronized minimap directly to **screen center** with a gentle window scrim (or click cells and `+` on any monitor's minimap).
  - `toggle_overview()` / `toggle_overview("accept")` commits the target and switches directly there.
  - **Hold-to-preview shortcut:** If you hold a modifier key (such as `Super`) while navigating inside Overview, **releasing the last modifier key automatically accepts** the highlighted target.
  - `cancel_overview()` / `toggle_overview("cancel")` closes Overview and restores your exact starting karta and window without switching.

### Window Marks

Marks let you bookmark any window across kartas (including special workspaces) by name and jump back in one keystroke:

```lua
hl.bind("SUPER + SHIFT + M", function() hl.plugin.karta.marks_add("main") end)
hl.bind("SUPER + apostrophe", function() hl.plugin.karta.marks_visit("main") end)
```

Visiting a mark automatically switches to its workspace/karta if needed. Use `marks_delete(name)` to remove one mark or `marks_reset()` to clear all marks.

---

## 8. Lua API & Options Reference

### Lua Functions (`hl.plugin.karta.*`)

Call these inside keybinding callbacks so they resolve after the plugin has loaded:

| Function | Arguments | Purpose |
| --- | --- | --- |
| `move_focus(dir)` | `"l"`, `"r"`, `"u"`, `"d"`, `"begin"`, `"end"` | Move layout focus (crosses monitor at edge) or Overview selection. |
| `move_window(dir)` | `"l"`, `"r"`, `"u"`, `"d"`, `"begin"`, `"end"` | Reorder within stack, join/split stacks, or cross monitor at edge. |
| `swap_window(dir)` | `"l"`, `"r"`, `"u"`, `"d"` | Swap active windows between neighboring stacks in the same lane. |
| `focus_monitor(dir)` | `"l"`, `"r"`, `"u"`, `"d"` | Focus adjacent physical monitor (cursor follows), or switch karta preview in Overview. |
| `move_window_to_monitor(dir)` | `"l"`, `"r"`, `"u"`, `"d"` | Send active tiled window straight to adjacent physical monitor and follow focus. |
| `switch_workspace(target)` | `"l"`, `"r"`, `"u"`, `"d"`, or `"1"`–`"10"` | Switch all monitors to another karta (or preview it in Overview). |
| `move_window_to_workspace(dir)` | `"l"`, `"r"`, `"u"`, `"d"` | Carry active tiled window to adjacent karta on the same monitor; all monitors follow. |
| `set_mode(mode)` | `"row"` or `"col"` | Override lane orientation for the active workspace. |
| `set_window_size(n)` | `1`–`8` (number or string) | Set session-wide visible stack count per monitor along the lane axis. |
| `toggle_fullscreen()` | *(none)* | Expand or restore the active stack inside the layout model. |
| `toggle_overview([action])` | *(none)*, `"accept"`, or `"cancel"` | Open Overview, accept selection, or cancel. |
| `cancel_overview()` | *(none)* | Close Overview without switching. |
| `marks_add(name)` | string | Bookmark the focused window under `name`. |
| `marks_visit(name)` | string | Focus and jump to the bookmarked window. |
| `marks_delete(name)` | string | Delete one named mark. |
| `marks_reset()` | *(none)* | Clear all window marks. |

**Direction aliases:** `"l"` / `"left"`, `"r"` / `"right"`, `"u"` / `"up"`, `"d"` / `"dn"` / `"down"`, plus `"b"` / `"begin"` / `"beginning"` and `"e"` / `"end"` where supported.

### Configuration Options (`plugin:karta:*`)

| Option | Default | Values & Meaning |
| --- | --- | --- |
| `column_default_width` | `"2"` | String `"1"`–`"8"` (stacks visible along lane axis), or `"floating"` to inherit the last floating size. Legacy names (`onehalf`, `onethird`, etc.) fall back to `"2"`. |
| `focus_wrap` | `0` | `0` disables wrapping at lane/stack edges (recommended for multi-monitor crossing); `1` wraps around. |
| `karta_map` | `1` | `1` enables the desktop Karta Map HUD and Overview minimap; `0` disables both. |

Example configuration in `~/.config/hypr/hyprland.lua`:

```lua
if hl.plugin and hl.plugin.karta then
    hl.config({
        plugin = {
            karta = {
                column_default_width = "2",
                focus_wrap = 0,
                karta_map = 1,
            },
        },
    })
end
```

---

## Migrating an Existing Installation

Save your work first. Changing plugin configuration can unload the active layout and rearrange open windows.

### From Manual `.so` Loading

Remove any `hl.plugin.load(...)` or startup `hyprctl plugin load` lines referencing `hyprscroller.so` or `karta.so`, and switch to the [hyprpm startup config](../README.md#step-2--enable-karta-on-startup). Unload the old manual copy before enabling the `hyprpm`-managed build (or finish the switch in a fresh Hyprland session). Keep the old `.so` as a rollback copy until verified.

### From an Older `hyprscroller` / `hyprpm` Installation

The plugin identifier is now `karta`. If an update already built it under an old repository entry:

```sh
hyprpm enable karta
```

To cleanly replace the old repository record as well:

```sh
hyprpm remove https://github.com/86kkd/karta.git
hyprpm add https://github.com/86kkd/karta.git
hyprpm enable karta
```

*(If your previous install used a different URL, pass the exact URL listed by `hyprpm list`.)* Unload `hyprscroller` before enabling `karta`, update any remaining `scroller` layout/option/Lua references to `karta`, and verify with `hyprpm list` and `hyprctl plugin list`.
