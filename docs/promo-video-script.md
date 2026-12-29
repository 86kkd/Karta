# Karta Promo Video & Launch Campaign Playbook (EN / 简体中文)

Ready-to-shoot bilingual production scripts, beat-by-beat capture directions, community launch copy, and `scripts/record-showcase.py` extension notes for **Karta** — the Hyprland 0.57+ Lua scrolling, card-stacking, 2D multi-monitor workspace & cross-reboot session restore plugin.

- **Showcase Website:** `https://86kkd.github.io/Karta/`
- **Repository:** `https://github.com/86kkd/Karta`
- **Zero-Config Tryout:** `./scripts/karta-try` (and `--monitors dual`) · `nix run github:86kkd/Karta#try`
- **Live Showcase ISO:** GitHub Releases (`karta-live-showcase-*-x86_64.iso`, docs at `iso/README.md`)
- **Packages:** `hyprpm` · AUR `hyprland-karta-git` · Nix Flake `github:86kkd/Karta`
- **Target Runtime:** Hyprland 0.57+ Lua configuration (`hyprland.lua`, `hl.plugin.karta.*`, `examples/karta-preset.lua`)

---

## 0. Shared Visual Identity & Production Spec

Keep every teaser, walkthrough, thumbnail, and GitHub Pages clip visually unified with `scripts/record-showcase.py`:

| Parameter | Spec |
| --- | --- |
| **Canvas & Framerate** | `1920×1080 @ 60fps` (H.264 `yuv420p`, `-movflags +faststart`, CRF 18–19) |
| **Dual-Monitor Stage** | Landscape `DEMO-L` (`1280×720`, `auto row ← →`) at `(56, 152)` + Portrait `DEMO-P` (`492×800`, `auto col ↑ ↓`) at `(1372, 122)` |
| **Dark-Aurora Palette** | Base `#0b0e17` · Dot Grid `36px` · Blue `#89b4fa` (`Super` / Lanes) · Purple `#cba6f7` (`Ctrl` / Card Stacks / Portrait) · Teal `#94e2d5` (`Alt` / 2D Karta) · Green `#a6e3a1` (`karta-session` / Pass) · Peach `#fab387` (`Shift` / Swap) · Gold `#f9e2af` (Active Karta / Spine) |
| **Typography** | UI Headings: `Noto Sans Bold` / `Noto Sans CJK SC Bold` · Code & Keycaps: `JetBrains Mono Bold` |
| **Sound Design** | Video A: designed to be **100% legible muted** (burned-in keycap pill + concise 2-line captions) with crisp subtle UI clicks + 115–122 BPM lo-fi synth bed. Video B: clean vocal track (`-14 LUFS`) + subtle ambient synth ducked `-18 dB` under speech. |

---

## 1. Video A — 35-Second High-Hook Social Teaser

**Target channels:** Reddit (`r/hyprland`, `r/unixporn`), X/Twitter, Hacker News, Hyprland Discord (`#showcase`), short-form Bilibili/YouTube Shorts preview.

**Rule #1 (First 3 Seconds):** No slow logo fade-in! Open directly on dual-monitor motion so muted autoplay hooks technical viewers immediately.

### Beat-by-Beat Production Table (0:00 – 0:35)

| Timecode | Beat & Visual Action | Exact Keystrokes / Commands / Lua Calls | On-Screen Caption (EN) | 画面字幕（简体中文） |
| --- | --- | --- | --- | --- |
| **0:00 – 0:05** | **Hook — Auto Row + Auto Col Lanes**<br>Cold open on dual-monitor studio frame. 4 windows glide smoothly across `DEMO-L` (landscape `auto row`) without shrinking, then focus hops to `DEMO-P` (portrait `auto col`) and glides vertically. Subtle quick split-tag top-left: *"Stop squeezing windows."* | `Super + L` × 3 (`hl.plugin.karta.move_focus("r")`)<br>`Super + Ctrl + L` (`focus_monitor("r")`)<br>`Super + J / K` (`move_focus("d" / "u")`) | **Stop squeezing windows into slivers.**<br>Landscape auto-scrolls ← → · Portrait auto-scrolls ↑ ↓ | **别再把窗口挤成纸片了。**<br>横屏自动横向滚动 ← → · 竖屏自动纵向滚动 ↑ ↓ |
| **0:05 – 0:13** | **3+ Window Fanned Card Stack**<br>Focus returns to `DEMO-L`. Merge window #2 into Stack 1 (clean 50/50 split). Immediately merge window #3 — **snap!** Stack fans into golden-ratio overlapping cards (`61.8%` active, `19.1%` previous, `19.1%` others with peeking edge labels). Cycle cards up/down twice so viewers watch the active card pop forward cleanly. | `Super + Alt + H` (`move_window("l")`) × 2<br>`Super + K` × 2 (`move_focus("u")`)<br>`Super + J` (`move_focus("d")`) | **3+ windows → automatic fanned card deck.**<br>Active card takes 61.8% · peeking tabs stay clickable | **3 个以上窗口 → 自动展开折扇卡片栈。**<br>主卡稳占 61.8% · 背景卡片露出边缘标题 |
| **0:13 – 0:21** | **Dual-Monitor 2D Karta + Live HUD**<br>Switch right to Row 1 Page 2 (`K2 Tests`), then drop straight down into Row 2 (`K3 Ops`), then back up & carry a window across pages. Both monitors glide in lockstep while the centered **live-thumbnail Karta Map HUD** pops up showing vertical active-spine alignment. | `Super + .` (`switch_workspace("r")`)<br>`Super + M` (`switch_workspace("d")`)<br>`Super + ,` (`switch_workspace("u")`)<br>`Super + Alt + .` (`move_window_to_workspace("r")`) | **2D Karta workspaces sync every monitor.**<br>Centered live-thumbnail HUD · empty pages auto-recycle | **多屏联动二维 Karta 工作区。**<br>居中实时缩略图 HUD · 空白临时页自动回收 |
| **0:21 – 0:27** | **Interactive Overview & Smart Minimap**<br>Tap `Super + I` to enter read-only Overview (real windows untouched). Glide focus right across Landscape right onto Portrait — viewers clearly see the compact bottom-center minimap hop onto the active monitor! Preview Row 2, then press `Super + I` to land directly. | `Super + I` (`toggle_overview()`)<br>`Super + L` × 2 (crosses Landscape → Portrait)<br>`Super + M` (`switch_workspace("d")`)<br>`Super + I` (accept & jump) | **Read-only Overview + monitor-following minimap.**<br>Browse live previews · click or tap to land, Esc to cancel | **只读交互式 Overview + 跟随焦点小地图。**<br>零变形预览全局 · 点击直达，按 Esc 无痕返回 |
| **0:27 – 0:32** | **`karta-session` Cross-Reboot Restore Reveal**<br>Fast terminal overlay: `karta-session reboot` → crisp 0.4s black flash stamped `ARCH KERNEL UPGRADE · DRM ID SWAP (DP-2 ↔ DP-3)` → instant timelapse as `begin_session_restore()` remaps by connector name, rebuilds the 3-card stack skeleton, re-homes Firefox windows on title load, and restores terminal `cwd` + AI CLI (`agy`/`codex`). Native `hyprctl notify` toast confirms completion. | `$ karta-session reboot`<br>`hl.plugin.karta.begin_session_restore(...)`<br>`hl.plugin.karta.finish_session_restore()` | **Survives Arch kernel-upgrade reboots.**<br>Connector remap · card stacks · Firefox titles · shell cwd & AI CLI | **Arch 升级内核重启也不丢现场。**<br>按接口名重映射 · 卡片栈 · Firefox 归位 · 终端与 AI CLI 续接 |
| **0:32 – 0:35** | **End Card & Zero-Config CTA**<br>Clean dark-aurora end card (2.5s hold + 0.5s fade) with 3 instant paths + URL. | *(Static crisp overlay — no motion clutter)*<br>`./scripts/karta-try --monitors dual`<br>`nix run github:86kkd/Karta#try`<br>`Live ISO · AUR · hyprpm` | **Try Karta in 30s — zero config changes.**<br>`./scripts/karta-try` · `nix run github:86kkd/Karta#try` · Live ISO<br>`86kkd.github.io/Karta` | **30 秒零侵入试玩，绝不改动现有配置。**<br>`./scripts/karta-try` · `nix run github:86kkd/Karta#try` · Live ISO<br>`86kkd.github.io/Karta` |

---

## 2. Video B — 2.5-Minute Deep Walkthrough (Bilibili & YouTube)

**Target length:** `2:30` – `2:40` (150–160 seconds).
**Tone:** Calm, technical, developer-to-developer. Zero hype clichés — explain *why* each design choice exists and show real behavior at 60fps.

### Chapter 1 (`0:00 – 0:16`) — The Problem & 3-Layer Mental Model

- **Visual / B-Roll:** Quick 3-second montage of a traditional binary dwindle desktop with 6 tiny squished terminals, crossfading directly into Karta's clean 3-layer diagram (`2D Karta → Scrolling Lane → Card Stack`) over the live dual-monitor desktop.
- **Narration (EN):**
  > Most tiling window managers shrink your windows every time you open a new one. Karta takes a different approach for Hyprland 0.57: it organizes your desktop into scrolling lanes, automatic card stacks, synchronized 2D multi-monitor workspaces — and adds cross-reboot session restore built for rolling-release Linux.
- **配音/字幕（简体中文）：**
  > 传统平铺窗口管理器有一个通病：窗口越开越多，每个窗口越挤越小。Karta 是面向 Hyprland 0.57 Lua 配置的新一代布局插件，它把桌面组织成滚动轨道、自动折扇卡片栈、多屏联动二维工作区，还自带专为滚动发行版打造的跨内核重启会话恢复。

### Chapter 2 (`0:16 – 0:42`) — Auto Landscape / Portrait Lanes & 4-Rule Keybinding Algebra

- **Visual / B-Roll:** Live dual-monitor demo scrolling `DEMO-L` left/right (`Super + H / L`), jumping to `DEMO-P` (`Super + Ctrl + L`) and scrolling up/down (`Super + J / K`). Overlay compact 4-rule modifier strip (`Super` / `+Alt` / `+Ctrl` / `+Shift`) and `Super + F` stack expansion.
- **Narration (EN):**
  > New windows open at a readable width — by default two stacks per screen — and scroll smoothly along the track. Landscape monitors automatically run horizontal rows; portrait monitors automatically flip to vertical columns. Need full width? `Super + F` expands the stack in place without kicking it out of your lane. And you don't memorize 40 random shortcuts: four modifiers pair cleanly with `H J K L` inside a page and `N M , .` right underneath for 2D workspaces.
- **配音/字幕（简体中文）：**
  > 新窗口会按舒适尺寸（默认同屏两个栈）排在当前窗口旁边，不再互相挤压。横屏自动横向滚动，竖屏自动纵向滚动；想临时全宽专注，按 `Super + F` 就能在轨道内撑满整屏。键位也无需死记硬背：四组语义一致的修饰键搭配右手 `H J K L`（当前页内）与正下方的 `N M , .`（跨二维工作区），一分钟就能形成肌肉记忆。

### Chapter 3 (`0:42 – 1:06`) — 3+ Window Fanned Card Stacks (`61.8% / 19.1% / 19.1%`)

- **Visual / B-Roll:** Start with 1 window → merge 2nd window (`Super + Alt + H`) showing clean 50/50 split → merge 3rd and 4th windows showing instant transition into golden-ratio fanned cards. Briefly flash a clean geometric overlay (`61.8%` main, `19.1%` secondary at `95%` width, `19.1%` background cards decaying `0.9×`). Show `Super + Shift + L` in-place swap across stacks.
- **Narration (EN):**
  > Here's where Karta diverges from standard scrolling managers. Press `Super + Alt + H` to merge related windows into one stack. One or two windows split evenly. Add a third, and the stack automatically fans into overlapping cards: the active window claims 61.8% at full width, your previously focused window keeps 19.1% right behind it, and every remaining card peeks out with a readable title edge so you never tab blindly.
- **配音/字幕（简体中文）：**
  > 这是 Karta 区别于普通滚动式窗口管理器的核心设计。按 `Super + Alt + H` 把相关窗口合并进同一个栈：1 到 2 个窗口清爽均分；只要加入第 3 个窗口，整栈会自动展开为黄金比例折扇卡片——主卡稳占 61.8% 且满宽突出，上一聚焦窗口保留 19.1%，其余背景卡片逐层微缩露出边缘与标题，告别盲目切标签。

### Chapter 4 (`1:06 – 1:32`) — 2D Synced Multi-Monitor Kartas, Live HUD & Interactive Overview

- **Visual / B-Roll:** Press `Super + .`, `Super + M`, `Super + ,` showing both monitors moving together and the centered 1.5s live-thumbnail Karta Map HUD with active-spine vertical alignment. Step into a `*` temporary empty page and leave to show auto-recycling. Press `Super + I` for Overview, pan across Landscape → Portrait showing the bottom-center minimap hopping monitors, then click/accept.
- **Narration (EN):**
  > With multiple monitors, switching workspaces one screen at a time breaks your mental context. In Karta, each desktop page binds one lane per physical monitor and arranges pages in 2D rows. Moving left or right stays in a row; moving up or down jumps rows along an aligned center spine — and every screen slides together with a live-thumbnail HUD. Empty temporary pages clean themselves up automatically. Hit `Super + I` anytime for a read-only Overview with a minimap that follows your focused monitor.
- **配音/字幕（简体中文）：**
  > 多屏用户最怕切工作区时左右屏各自为政。在 Karta 里，一个 Karta 页面把每台显示器的轨道打包成整套桌面，并排成二维行阵：左右切同行，上下跨行，所有屏幕同步滑动，同时居中弹出实时缩略图 HUD；临时空白页离开即自动回收。随时按 `Super + I` 还能进入只读 Overview，底部紧凑小地图会跟着焦点在多屏间自动穿梭。

### Chapter 5 (`1:32 – 2:00`) — Cross-Reboot Session Restore (`karta-session`)

- **Visual / B-Roll:** Terminal running `karta-session reboot` → graphic explaining DRM monitor ID swap (`DP-2` ↔ `DP-3`) across kernel reboot → live restore clip from `scripts/repro-session-restore.py` showing `begin_session_restore()`, card stack slots filling via `KARTA_RESTORE_TOKEN`, Firefox windows hopping into their target Kartas as page titles load, terminal `cwd` + `agy`/`codex` CLI resume, and native `hyprctl notify` toast.
- **Narration (EN):**
  > If you run Arch Linux or any rolling distro, kernel upgrades mean frequent reboots — and standard Linux hibernation can't resume GPU and Wayland state across kernel versions. `karta-session` tackles this pragmatically with zero third-party dependencies: the C++ plugin exports your exact 2D layout, card stacks, and physical connector names while the Python companion captures `/proc` shell working directories, Firefox titles, and AI coding CLI sessions like `agy`, `codex`, `claude`, and `pi`. After reboot — even if DRM swaps your monitor IDs — Karta remaps by connector name, holds empty kartas open, matches terminals by restore token, and dynamically re-homes multi-window Firefox once page titles settle.
- **配音/字幕（简体中文）：**
  > 对 Arch Linux 等滚动发行版用户来说，每次升内核重启都要手动重新摆半小时桌面——因为 Linux 休眠无法跨内核恢复 Wayland 和 GPU 句柄。`karta-session` 用零第三方依赖的方式务实解决这个问题：C++ 插件导出物理接口名、二维拓扑与折扇卡片槽位，Python 伴生工具扫描 `/proc` 提取终端真实工作目录、Firefox 标题以及 `agy`、`codex`、`claude`、`pi` 等 AI CLI 会话。重启后哪怕 DRM 把屏幕 ID 颠倒了，Karta 也能按接口名精准重映射，凭令牌还原终端与卡片栈，并在 Firefox 页面标题加载完的瞬间把十几个窗口自动送回各自工作区。

### Chapter 6 (`2:00 – 2:18`) — Respectful Ecosystem Positioning (PaperWM / niri / dwindle)

- **Visual / B-Roll:** Clean minimal 4-column comparison graphic (no red X marks or trash-talk — calm accent badges showing strengths of each tool).
- **Narration (EN):**
  > Quick note on how Karta fits alongside projects we admire: PaperWM pioneered scrolling workspaces on GNOME, niri offers an awesome standalone scrolling Wayland compositor, and Hyprland's built-in dwindle and master layouts remain great if you want minimal static grids. Karta exists if you already love Hyprland 0.57 — its animations, plugins, shaders, and Lua config — and want scrolling lanes, 3+ fanned card stacks, synced 2D multi-monitor pages, and cross-reboot recovery right inside it.
- **配音/字幕（简体中文）：**
  > 顺便聊聊 Karta 和几个优秀开源项目的关系：PaperWM 在 GNOME 上开创了滚动式工作区理念，niri 是非常出色的独立滚动 Wayland 合成器，而 Hyprland 原生的 dwindle 和 master 依然适合喜欢极简静态平铺的朋友。如果你已经离不开 Hyprland 0.57 的丝滑动画、插件生态与 Lua 配置，同时又想要滚动轨道、折扇卡片栈、多屏二维联动和跨重启恢复，Karta 就是为此而生的。

### Chapter 7 (`2:18 – 2:35`) — Try in 30 Seconds (Zero Risk) & Install

- **Visual / B-Roll:** Split screen showing terminal typing `./scripts/karta-try --monitors dual` launching the nested sandbox immediately, alongside quick cards for `nix run github:86kkd/Karta#try`, Live Showcase ISO (`karta-live-showcase-*-x86_64.iso`), `hyprpm`, AUR `hyprland-karta-git`, and the interactive playground at `https://86kkd.github.io/Karta/`.
- **Narration (EN):**
  > You don't have to risk your config to try it. Run `./scripts/karta-try --monitors dual` or `nix run github:86kkd/Karta#try` for a 30-second nested sandbox that never touches `~/.config/hypr`. Not on Hyprland yet? Boot the zero-install Live Showcase ISO in QEMU or Ventoy USB. Ready to switch? Install via `hyprpm`, AUR `hyprland-karta-git`, or our Nix Flake, and load the 3-line `examples/karta-preset.lua`. Try the interactive playground right now at `86kkd.github.io/Karta`.
- **配音/字幕（简体中文）：**
  > 想尝鲜完全零风险：已有 Hyprland 的用户直接运行 `./scripts/karta-try --monitors dual` 或 `nix run github:86kkd/Karta#try`，30 秒拉起独立嵌套沙盒，绝不碰你的 `~/.config/hypr`；还没装 Hyprland 的朋友可以直接用 QEMU 或 Ventoy U 盘启动免安装 Live Showcase ISO；决定日用时通过 `hyprpm`、AUR `hyprland-karta-git` 或 Nix Flake 安装，只需三行 `examples/karta-preset.lua` 即可起飞。欢迎现在就去 `86kkd.github.io/Karta` 网页交互区亲自试玩！

---

## 3. Platform Launch Kit

### 3.1 Hyprland Discord (`#showcase` / plugin announcements)

- **Format:** Direct upload of **Video A (35s MP4, < 8 MB or < 25 MB Nitro-free friendly)** + short scannable message.
- **Copy:**
  > Built **Karta** — a Hyprland 0.57+ Lua layout plugin combining:
  > - Auto-oriented scrolling lanes (`auto row` on landscape, `auto col` on portrait)
  > - Automatic **3+ window fanned card stacks** (61.8% active window + peeking edge tabs)
  > - **2D synced multi-monitor Karta workspaces** + centered live-thumbnail HUD & Overview minimap
  > - **Cross-reboot session restore (`karta-session`)** with connector-name remap, Firefox multi-window title re-homing, terminal `cwd`, and AI CLI resume
  >
  > Try it in 30s without touching `~/.config/hypr`:
  > `./scripts/karta-try --monitors dual` or `nix run github:86kkd/Karta#try`
  > Interactive web playground: https://86kkd.github.io/Karta/
  > Repo: https://github.com/86kkd/Karta (also on `hyprpm`, AUR `hyprland-karta-git`, Nix Flake, & Live Showcase ISO)

### 3.2 Reddit — `r/hyprland`

- **Post Type:** Native Video Post (upload Video A 35s MP4 directly so it autoplays cleanly in feed).
- **Title Options:**
  1. `I built Karta: auto row/col scrolling lanes, 3+ fanned card stacks, synced 2D multi-monitor workspaces & cross-reboot session restore for Hyprland 0.57 (Lua)`
  2. `[Plugin] Karta for Hyprland 0.57: PaperWM-style scrolling + 61.8% fanned card stacks + 2D multi-monitor HUD + kernel-reboot session restore`
- **Top Comment (post within 60s of publishing):**
  - Link interactive playground (`https://86kkd.github.io/Karta/`), GitHub repo (`https://github.com/86kkd/Karta`), 30-second nested sandbox command (`./scripts/karta-try --monitors dual` / `nix run github:86kkd/Karta#try`), Live Showcase ISO (`iso/README.md`), AUR (`hyprland-karta-git`), and Nix Flake (`github:86kkd/Karta`).
  - Explicitly note Hyprland 0.57+ Lua API (`hl.plugin.karta.*`, clean 3-line `examples/karta-preset.lua`) and fork lineage (`hyprscroller` / PaperWM inspiration).

### 3.3 Reddit — `r/unixporn`

- **Post Type:** Native Video Post (Video A 35s MP4) — verify subreddit rules before posting (must use `[Hyprland]` tag and include a Details comment!).
- **Title:**
  `[Hyprland] Karta — dark-aurora dual-monitor scrolling lanes, 3+ fanned card stacks & live-thumbnail 2D workspace HUD`
- **Mandatory Details Comment Template:**
  ```markdown
  - **Compositor:** Hyprland 0.57+ (Lua config `hyprland.lua`)
  - **Layout Plugin:** [Karta](https://github.com/86kkd/Karta) (scrolling auto row/col lanes, 3+ fanned card stacks, 2D synced workspaces + Overview minimap, cross-reboot `karta-session`)
  - **Interactive Preview:** https://86kkd.github.io/Karta/
  - **Try Without Touching Config:** `./scripts/karta-try --monitors dual` or `nix run github:86kkd/Karta#try` (or boot the [Live Showcase ISO](https://github.com/86kkd/Karta/blob/main/iso/README.md))
  - **Palette:** Dark-aurora Catppuccin-inspired (`#0b0e17`, `#89b4fa`, `#cba6f7`, `#94e2d5`)
  - **Terminal / Font:** Kitty + JetBrainsMono Nerd Font
  ```

### 3.4 Hacker News (`Show HN`)

- **Post Type:** Link post pointing to `https://86kkd.github.io/Karta/` (interactive browser playground works immediately on any OS without installing Linux!) or `https://github.com/86kkd/Karta`.
- **Title (keep under 80 chars, zero marketing hype):**
  `Show HN: Karta – 2D scrolling, card-stacking, reboot-resilient Hyprland layout`
- **Maker First Comment (engineering-first tone):**
  - Explain the 3 specific technical problems solved:
    1. Auto-oriented lanes + 3+ golden-ratio (`61.8% / 19.1% / 19.1%`) fanned card stacks with progressive cross-axis scaling so stacked windows remain legible and clickable.
    2. Synchronized multi-monitor 2D Karta rows with an aligned active spine, live-thumbnail compositor HUD, and read-only Overview minimap.
    3. Pragmatic cross-kernel reboot recovery (`karta-session`): be upfront that Linux cannot hibernate Wayland/GPU handles across kernel versions (`swsusp`/CRIU), and detail the two-layer approach (connector-name remapping immune to DRM ID swaps, empty-karta auto-recycle pause, `KARTA_RESTORE_TOKEN` `/proc` matching, dynamic Firefox title re-homing, and native `hyprctl notify` failure diagnostics).
  - Highlight zero-risk evaluation: interactive browser demo (`86kkd.github.io/Karta`), 30s nested sandbox (`./scripts/karta-try`, `nix run github:86kkd/Karta#try`), and GitHub Actions-built Archiso Live Showcase ISO.

### 3.5 Bilibili（B站）

- **Post Type:** Upload **Video B (2.5-minute 1080p60 MP4)** with crisp Chinese cover (dark-aurora dual-monitor split + 3 fanned cards glow + big readable text: `别再把窗口挤成纸片` / `Hyprland 折扇卡片 + 重启不丢桌面`).
- **Title Options:**
  1. `【开源自研】Hyprland 滚动布局新玩法：3窗自动折扇卡片 + 多屏二维地图 + Arch升内核重启不丢桌面（Karta）`
  2. `告别越开越窄！我给 Hyprland 0.57 做了折扇卡片栈、多屏二维工作区和跨重启现场恢复`
- **Tags:** `Linux`, `Hyprland`, `ArchLinux`, `开源项目`, `桌面美化`, `Wayland`, `NixOS`, `效率工具`
- **Pinned Comment（置顶评论）:**
  - 放完整时间戳目录（`00:00 痛点` / `00:16 横竖屏自动轨道与四规律键位` / `00:42 3窗自动折扇卡片` / `01:06 多屏二维HUD与Overview` / `01:32 Arch升内核重启恢复` / `02:00 与PaperWM/niri定位对比` / `02:18 30秒零配置试玩与安装`）。
  - 附上项目地址 `https://github.com/86kkd/Karta`、交互式网页试玩 `https://86kkd.github.io/Karta/`、30 秒零侵入试玩命令、Live ISO（QEMU/Ventoy 直启）与 AUR `hyprland-karta-git` 说明。

### 3.6 Linux.do

- **Category:** 开发调优 / 开源分享
- **Title:**
  `[开源分享] Karta：面向 Hyprland 0.57 Lua 的滚动轨道 + 3窗折扇卡片栈 + 多屏二维工作区，附带 Arch 升内核重启现场恢复`
- **Opening Hook:**
  - 开篇直击 Arch / Hyprland 日用党的两个真实痛点：① 窗口开多后 dwindle 挤成细条、多屏切工作区各自乱跳；② 每次 `pacman -Syu` 升内核重启后十几个 Firefox 窗口 + 终端目录 + AI CLI 会话全得重摆。
  - 直接贴 `videos/karta-showcase.gif` + 交互网页 `https://86kkd.github.io/Karta/`，重点强调 `./scripts/karta-try --monitors dual` 零配置侵入试玩和 `karta-session` 对 `agy`/`codex`/`claude`/`pi` 的跨重启续接支持。

### 3.7 V2EX

- **Node:** `/go/linux` 或 `/go/share`
- **Title:**
  `开源了一个 Hyprland 0.57 Lua 滚动布局插件 Karta：自动横竖屏轨道、3+ 窗折扇卡片栈、多屏二维联动与跨内核重启会话恢复`
- **Body Structure (V2EX 偏克制极客风，直接给干货):**
  - 3 行简介 + `https://86kkd.github.io/Karta/`（网页可直接互动体验四大特性）+ `https://github.com/86kkd/Karta`。
  - 4 个核心特性精简列表（带真实数字 `61.8%`、物理接口名重映射、Firefox 标题动态归位、零第三方依赖 Python 标准库）。
  - 零侵入试玩命令（`./scripts/karta-try`、`nix run github:86kkd/Karta#try`、Live ISO）与安装渠道（`hyprpm` / AUR `hyprland-karta-git` / Nix Flake）。

### Launch Pre-Flight Checklist

- [ ] GitHub Pages live at `https://86kkd.github.io/Karta/` (verify both EN & 中文, MP4/GIF playback, and all 4 interactive playgrounds on desktop + mobile).
- [ ] Latest Live Showcase ISO (`karta-live-showcase-*-x86_64.iso` + `SHA256SUMS`) published on GitHub Releases and boot-tested in QEMU (`--dual-monitor`).
- [ ] `./scripts/karta-try --monitors dual` tested cleanly on a fresh checkout.
- [ ] `AUR` (`hyprland-karta-git`) `.SRCINFO` & `flake.nix` verified up to date.
- [ ] Video A (`35s` MP4) verified under Discord/Reddit size limits with burned-in captions readable at 720p on mobile.
- [ ] Stagger launch over 48 hours so you can reply thoughtfully to every technical question: Day 1 morning → Hyprland Discord + `r/hyprland` + Linux.do; Day 1 evening → Bilibili + V2EX; Day 2 morning (US ET) → `Show HN` + `r/unixporn`.

---

## 4. Extending `scripts/record-showcase.py` for the 35s Teaser

`scripts/record-showcase.py` already handles the hardest parts cleanly: spawning an isolated headless Hyprland 0.57 session, creating `DEMO-L` (`1280×720`) + `DEMO-P` (`492×800`) outputs, rendering Catppuccin dark-aurora wallpapers/panels, recording synchronized 60fps `wf-recorder` streams, drawing color-coded keycap HUD overlays (`generate_hud_overlay`), and compositing with `ffmpeg`.

To capture **Video A (35s Teaser)** deterministically alongside the existing walkthrough, extend `scripts/record-showcase.py` along these 5 surgical axes:

### 4.1 Add `--mode` and `--lang` CLI Flags
In `main()`'s `argparse` setup:
- `--mode {full,teaser}` (default `full`):
  - `teaser` sets `INTRO_SEC = 0.0` (cold open directly into Beat 1 scrolling lanes instead of the `2.6s` concept card!) and trims per-action `wait` durations (`0.80s → 0.48s`, `1.55s → 1.05s`) so Beats 1–4 finish right around `27s`.
  - Append a `3.0s` dark-aurora end card (`generate_end_card()`) via `ffmpeg` `xfade` at `32.0s → 35.0s` displaying `./scripts/karta-try`, `nix run github:86kkd/Karta#try`, Live ISO, and `86kkd.github.io/Karta`.
- `--lang {en,zh}` (default `en`):
  - Extend `load_font()` fallback chain with `/usr/share/fonts/noto-cjk/NotoSansCJK-Bold.ttc` and `/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc` so Chinese HUD headlines/details render crisply without tofu glyphs.
  - Select localized `beat()` strings from a small `BEAT_COPY[lang]` table matching Section 1 above.

### 4.2 Add the `karta-session` Reboot-Restore Beat (`27s – 32s`)
Reuse the same isolated headless Hyprland session (inspired by `scripts/repro-session-restore.py`) to record an **authentic** live restore sequence without faking frames:
1. After Beat 4 (`toggle_overview` accept), call `hl.plugin.karta.export_session(str(run / "snap.json"))` and flash a `0.45s` transition card (`ARCH KERNEL UPGRADE · DRM ID SWAP: DP-2 ↔ DP-3`).
2. Close demo windows and **re-create the headless outputs in reversed order** (`DEMO-P` before `DEMO-L`) so Hyprland genuinely assigns swapped `monitorId`s while preserving connector names!
3. Call `hl.plugin.karta.begin_session_restore(str(run / "plan.json"))`, re-launch the panel terminals carrying `KARTA_RESTORE_TOKEN` plus a simulated title-changing window (emulating Firefox title settle), and call `hl.plugin.karta.finish_session_restore()`.
4. Keep `wf-recorder` running (or stitch the post-reboot clip cleanly with a `0.35s` dark flash cut in `ffmpeg`), speeding up the middle launch wait `1.6×` (`setpts=PTS/1.6`) so the full restore reveal lands crisply inside the 5-second window (`27s – 32s`).

### 4.3 Add Social Export Presets (`--preset`)
Add an optional `--preset {studio,reddit,discord,square}` flag controlling the final `ffmpeg` encode:
- `studio` (default): `1920×1080 @ 60fps`, CRF 19 (`videos/karta-showcase.mp4`).
- `reddit` / `discord`: `1280×720 @ 60fps`, CRF 22, `-maxrate 2.2M -bufsize 4.4M` so a 35-second teaser comfortably fits under `8–10 MB` with crisp text legibility.
- `square` (`1080×1080`): optional crop/re-stack placing `DEMO-L` on top and `DEMO-P` + HUD bar beneath for X/mobile feeds.

### 4.4 Keep Keyframe Verification Built In
Keep the existing `review_frames/` keyframe extractor at the bottom of `main()` — inspect `beat00` through `beat_endcard` with `ffmpeg` thumbnails before publishing to confirm zero text clipping (especially on CJK captions) and clean monitor bezel alignment.
