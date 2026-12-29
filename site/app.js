'use strict';

(() => {
  const I18N = {
    en: {
      'meta.title': 'Karta — Scrolling Lanes, Fanned Card Stacks & 2D Multi-Monitor Workspaces for Hyprland',
      'meta.description': 'Karta is a Hyprland 0.57+ Lua layout plugin with auto row/col scrolling lanes, 3+ window fanned card stacks (61.8%), 2D synced multi-monitor workspaces + Overview minimap, and cross-reboot session restore.',
      'a11y.skip': 'Skip to main content',
      'nav.showcase': 'Showcase',
      'nav.pillars': '4 Pillars',
      'nav.install': 'Try & Install',
      'nav.keybinds': 'Keybinds',
      'nav.session': 'Session Restore',

      'hero.eyebrow': 'HYPRLAND 0.57+ LUA LAYOUT PLUGIN · MIT OPEN SOURCE',
      'hero.titleStart': 'Scrolling lanes, fanned cards & 2D multi-monitor workspaces',
      'hero.titleAccent': ' — that survive reboots.',
      'hero.sub': 'Line up readable windows along auto-oriented landscape/portrait tracks, fan 3+ stacked windows into golden-ratio overlapping cards, switch every monitor in lockstep on a 2D map with a live Overview minimap, and restore your entire desktop after an Arch kernel reboot.',
      'hero.ctaTry': 'Try in 30s Without Touching Config',
      'hero.ctaIso': 'Download Live ISO',
      'hero.ctaGithub': 'View on GitHub',

      'proof.lanes': 'Landscape scrolls ← →, portrait scrolls ↑ ↓',
      'proof.cards': '3+ windows auto-fan into golden card stacks',
      'proof.map': 'All monitors move together + live Overview',
      'proof.session': 'Connector remap, Firefox re-home & AI CLI resume',

      'showcase.chrome': 'DUAL-MONITOR WALKTHROUGH · LANDSCAPE (AUTO ROW) + PORTRAIT (AUTO COL)',
      'showcase.mp4': 'HD 1080p60 MP4',
      'showcase.gif': 'Preview GIF',
      'showcase.missingTitle': 'Local preview mode — media attaches automatically on GitHub Pages',
      'showcase.watchGithub': 'Watch 1080p60 Video on GitHub',
      'showcase.caption': '6-step dual-monitor recording: auto row/col lanes, 3+ window card stacks, in-place swap & expand, cross-monitor transfer, 2D Karta HUD, and Overview minimap.',

      'pillars.tag': 'INTERACTIVE PLAYGROUND · 4 KILLER PILLARS',
      'pillars.heading': 'Feel how Karta works before installing a single line',
      'pillars.sub': 'Click windows, stack cards, glide across 2D multi-monitor workspaces, or step through a live Arch kernel-upgrade reboot recovery right here in your browser.',

      'p1.tag': '01 · SCROLLING LANES',
      'p1.title': 'Auto Landscape / Portrait Scrolling Lanes',
      'p1.desc': 'Stop letting traditional binary-split tiling crush windows into unreadable slivers. New windows open at a comfortable fraction (default: 2 stacks per screen) and scroll smoothly along the lane.',
      'p1.b1': 'Landscape monitors automatically run horizontal <code>row</code> scrolling (<code>Super + H / L</code>).',
      'p1.b2': 'Portrait monitors automatically switch to vertical <code>col</code> scrolling (<code>Super + J / K</code>).',
      'p1.b3': '<code>Super + F</code> expands a stack to fill the monitor while staying inside your scrolling lane.',
      'p1.expand': 'Expand Stack',
      'p1.restore': 'Restore Width',
      'p1.rowMode': 'AUTO ROW ← →',
      'p1.colMode': 'AUTO COL ↑ ↓',
      'p1.hint': 'Click any window or use H/L & J/K buttons',
      'p1.statusRow': 'Focused: DP-2 Landscape (auto row) · Stack {idx}/{total} · {mode}',
      'p1.statusCol': 'Focused: DP-3 Portrait (auto col) · Stack {idx}/{total} · {mode}',
      'p1.modeExpanded': 'expanded (full monitor inside lane)',
      'p1.modeNormal': 'default width: 2 stacks/screen',

      'p2.tag': '02 · FANNED CARD STACKS',
      'p2.title': '3+ Window Automatic Fanned Card Stacks',
      'p2.desc': 'Group related windows into one stack with <code>Super + Alt + H</code>. With 1–2 windows, Karta splits cleanly. The moment a 3rd window joins, the stack transforms into a golden-ratio fanned deck.',
      'p2.b1': 'Focused card claims <strong>61.8%</strong> height at full width; previous focused card keeps <strong>19.1%</strong> at 95% width.',
      'p2.b2': 'Remaining background cards share <strong>19.1%</strong> with progressive cross-axis fanning and visible title tabs.',
      'p2.b3': 'Cycle cards with <code>Super + J / K</code> or click any peeking card directly — try pressing <code>J</code>/<code>K</code> when focused on the deck!',
      'p2.pop': 'Pop',
      'p2.merge': 'Merge Window',
      'p2.ratiosTitle': 'Exact Stack Geometry',
      'p2.ratioActive': 'Active card',
      'p2.ratioPrev': 'Prev focused',
      'p2.ratioOthers': 'Peeking cards',
      'p2.tip': 'Try popping down to 2 windows to compare even split vs 3+ fanned deck.',
      'p2.kbHint': 'Click any card or press J / K',
      'p2.windowsCount': '{n} windows',
      'p2.windowSingle': '1 window',
      'p2.badgeSingle': '1 Window · Full Stack',
      'p2.badgeSplit': '2 Windows · Even 50/50 Split',
      'p2.badgeFan': '3+ Windows · Fanned Card Deck',
      'p2.pillActive': 'ACTIVE',
      'p2.pillPrev': 'PREV · 19.1%',
      'p2.pillSplit': 'SPLIT · 50%',
      'p2.pillPeek': 'PEEK',
      'p2.statusFan': 'Mode: Card Deck · Active: #{idx} {title} (61.8%) · Secondary: #{prev} (19.1%)',
      'p2.statusSplit': 'Mode: Even Split ({n} win) · Active: #{idx} {title} · Add a 3rd window to fan!',

      'p3.tag': '03 · 2D KARTA WORKSPACES',
      'p3.title': '2D Multi-Monitor Sync + Live HUD & Overview Minimap',
      'p3.desc': 'A <strong>karta</strong> binds one workspace per physical monitor into a single desktop page arranged in 2D rows. Move left/right inside a row or up/down between rows — every monitor glides together.',
      'p3.b1': 'Centered <strong>live-thumbnail Karta Map HUD</strong> flashes on switch with vertical active-spine alignment.',
      'p3.b2': 'Empty temporary kartas (<code>*</code>) recycle automatically when left empty, keeping your map clean.',
      'p3.b3': '<code>Super + I</code> opens read-only <strong>Overview</strong> with a compact minimap following your focused monitor.',
      'p3.overview': 'Overview',
      'p3.accept': 'Accept Jump',
      'p3.cancel': 'Cancel',
      'p3.hopMon': 'Follow Other Monitor',
      'p3.hint': 'Click cells or navigate with N / M / , / .',
      'p3.hudTitle': 'LIVE KARTA MAP HUD · 1.5s',
      'p3.hudRecycled': 'Empty * karta auto-recycled on leave',
      'p3.statusActive': 'Active: Row {r}, Col {c} ({name}) · DP-2 + DP-3 synced',
      'p3.statusTemp': 'Temporary page (*): open a window to keep, or leave to auto-recycle',
      'p3.overviewBar': 'OVERVIEW ({mon} minimap) · Previewing {name} — Accept to jump or Esc to cancel untouched',

      'p4.tag': '04 · CROSS-REBOOT SESSION RESTORE',
      'p4.title': 'Survive Arch Kernel Reboots with <code>karta-session</code>',
      'p4.desc': 'Rolling-release kernel upgrades break Linux hibernation (<code>swsusp</code>/CRIU). Karta combines C++ layout placeholders with a zero-dependency Python <code>/proc</code> companion so your 2D workspace tree returns after reboot.',
      'p4.b1': 'Remaps monitors by <strong>connector name</strong> (<code>DP-2</code>, <code>DP-3</code>) — immune to DRM ID swaps across kernels.',
      'p4.b2': 'Rebuilds 2D kartas, 3+ card stacks, fullsize flags, marks, and pauses empty-karta auto-recycle during restore.',
      'p4.b3': 'Matches terminals via <code>KARTA_RESTORE_TOKEN</code> (with real <code>cwd</code> + <code>agy</code>/<code>codex</code>/<code>claude</code>/<code>pi</code> resume) and dynamically re-homes multi-window Firefox once page titles settle.',
      'p4.play': '▶ Play Reboot Simulation',
      'p4.pause': '❚❚ Pause Simulation',
      'p4.next': 'Next Step →',
      'p4.stepCounter': 'Step {n} / 5',
      'p4.s1Short': 'Snapshot & Reboot',
      'p4.s2Short': 'Kernel Swap IDs',
      'p4.s3Short': 'Connector Remap',
      'p4.s4Short': 'Token & Firefox',
      'p4.s5Short': 'Resumed & Verified',
      'p4.honestNote': '<strong>Honest technical scope:</strong> Linux cannot hibernate GPU/Wayland handles across kernel versions. Karta restores layout topology, card stacks, browser titles, shell cwds, and AI CLI sessions cleanly — and logs any unseen app to <code>~/.local/state/karta/restore-failures.log</code> with native <code>hyprctl notify</code> alerts.',

      'install.tag': 'TRY IN 30 SECONDS · ZERO RISK',
      'install.heading': 'Try without touching your config, or install your way',
      'install.sub': 'Launch an isolated nested Hyprland sandbox in 30 seconds, boot the zero-install Live Showcase ISO in QEMU or Ventoy USB, or install permanently via hyprpm, AUR, or Nix Flakes.',
      'install.tabTry': '30s Sandbox (karta-try)',
      'install.recommended': 'Zero Config',
      'install.tabIso': 'Live Showcase ISO',
      'install.tabAur': 'AUR (Arch)',
      'install.tabNix': 'Nix Flake',

      'install.tryTitle': 'Isolated Nested Hyprland Sandbox — ~/.config/hypr Untouched',
      'install.tryDesc': 'Spins up a temporary Hyprland 0.57 session with dark-aurora defaults, interactive walkthrough terminals, and optional dual-monitor (landscape + portrait) virtual outputs. Defaults to Ctrl+Alt inside nested sessions so it never fights your outer Super key.',
      'install.tryShellLabel': 'From source (single or dual monitor)',
      'install.tryNixLabel': 'One-line Nix Flake tryout (no clone needed)',
      'install.tryNote': 'Supports <code>--monitors single|dual</code>, <code>--nav hjkl|arrows</code>, <code>--mod CTRL_ALT|SUPER</code>, and <code>--dump-config</code>.',

      'install.isoTitle': 'Bootable Archiso Live Showcase — Try Without Hyprland Installed',
      'install.isoDesc': 'Not on Hyprland yet? Boot <code>karta-live-showcase-*-x86_64.iso</code> in QEMU/KVM, VirtualBox, VMware, or Ventoy USB. Ships with a matching ABI-built <code>karta.so</code>, dark-aurora Waybar/Kitty theme, and an auto-launched guided tour including a live <code>karta-session</code> demo.',
      'install.isoReleases': 'Open GitHub Releases',
      'install.isoQemuLabel': 'Boot in QEMU/KVM (supports dual virtual monitors!)',
      'install.isoBuildLabel': 'Or build via GitHub Actions / local Archiso',
      'install.isoNote': 'Zero-install live showcase environment (UEFI & BIOS compatible) — does not modify host disks.',

      'install.hyprpmTitle': 'Official Hyprland Plugin Manager + Clean 3-Line Lua Preset',
      'install.hyprpmDesc': 'Install directly inside Hyprland 0.57+, enable Karta, and load the portable <code>examples/karta-preset.lua</code> module in your <code>~/.config/hypr/hyprland.lua</code>.',
      'install.hyprpmStep1': '1. Install & enable via hyprpm',
      'install.hyprpmStep2': '2. ~/.config/hypr/hyprland.lua (Hyprland 0.57+)',
      'install.hyprpmNote': 'After Hyprland upgrades, run <code>hyprpm update</code> to rebuild against the new compositor ABI.',

      'install.aurTitle': 'Arch Linux AUR Package (<code>hyprland-karta-git</code>)',
      'install.aurDesc': 'Installs <code>karta.so</code>, <code>karta-session</code>, <code>karta-try</code>, portable Lua presets under <code>/usr/share/karta/lua/</code>, and ready-to-enable systemd user units for automatic session snapshots.',
      'install.aurCmdLabel': 'Install package & enable session hooks',
      'install.aurLuaLabel': '~/.config/hypr/hyprland.lua',
      'install.aurNote': 'Rebuild <code>hyprland-karta-git</code> whenever Arch upgrades the <code>hyprland</code> package.',

      'install.nixTitle': 'Nix Flake & Home Manager Module (<code>github:86kkd/Karta</code>)',
      'install.nixDesc': 'Exposes <code>packages.&lt;system&gt;.karta</code>, <code>apps.&lt;system&gt;.try</code>, and <code>homeManagerModules.default</code> with declarative Lua preset generation and optional <code>karta-session</code> systemd timers.',
      'install.nixFlakeLabel': 'flake.nix input & Home Manager',
      'install.nixDirectLabel': 'Direct package or instant sandbox',
      'install.nixNote': 'Tracks upstream Hyprland flake inputs so plugin ABI stays locked to your compositor revision.',

      'common.copy': 'Copy',
      'common.copied': 'Copied!',

      'keys.tag': 'ERGONOMICS · ZERO MEMORIZATION',
      'keys.heading': '4-Rule Keybinding Algebra',
      'keys.sub': 'Instead of dozens of unrelated chords, Karta pairs four consistent modifiers with two adjacent right-hand home rows: upper row stays inside the current karta, lower row glides across 2D kartas.',
      'keys.upperLabel': 'Inside Karta:',
      'keys.lowerLabel': 'Across 2D Kartas:',
      'keys.arrows': 'Arrow Keys',
      'keys.colMod': 'Modifier',
      'keys.colRule': 'Rule',
      'keys.colUpper': 'Upper Row · H / J / K / L (Inside Karta)',
      'keys.colUpperArrows': 'Arrow Keys · ← / ↓ / ↑ / → (Inside Karta)',
      'keys.colLower': 'Lower Row · N / M / , / . (Across 2D Kartas)',
      'keys.r1Rule': 'Navigate',
      'keys.r1Upper': 'Focus window or cycle fanned cards (← ↓ ↑ →)',
      'keys.r1Lower': 'Switch 2D karta workspace across all monitors (← ↓ ↑ →)',
      'keys.r2Rule': 'Carry window',
      'keys.r2Upper': 'Move, merge into 3+ card stack, or split out',
      'keys.r2Lower': 'Carry active window into adjacent 2D karta',
      'keys.r3Rule': 'Physical monitor',
      'keys.r3Upper': 'Focus monitor (+ Alt sends window directly across screens)',
      'keys.r4Rule': 'Swap in place',
      'keys.r4Upper': 'Swap active window with neighboring stack in place',
      'keys.exOverview': 'Toggle interactive Overview & minimap',
      'keys.exExpand': 'Expand / restore current stack width',
      'keys.exCancel': 'Cancel Overview & return untouched',
      'keys.exSession': 'Save / restore session (optional hook)',

      'compat.title': 'Built exclusively for Hyprland 0.57+ Lua configuration',
      'compat.desc': 'Uses native Lua callbacks under <code>hl.plugin.karta.*</code> inside <code>hyprland.lua</code> (no legacy string dispatchers or <code>.conf</code> hacks). Forked from hyprscroller, inspired by PaperWM, MIT licensed.',
      'compat.star': 'Star on GitHub',
      'compat.sessionDoc': 'Session Restore Docs',

      'footer.credit': ' · MIT License · Forked from hyprscroller, inspired by PaperWM.',
      'links.userGuide': 'User Guide',
      'links.isoGuide': 'Live ISO',
      'links.promoKit': 'Promo Playbook',
    },

    zh: {
      'meta.title': 'Karta — Hyprland 滚动轨道、折扇卡片栈与多屏二维工作区布局插件',
      'meta.description': 'Karta 是面向 Hyprland 0.57+ Lua 配置的滚动布局插件：横竖屏自动方向轨道、3+ 窗 61.8% 折扇卡片栈、多屏联动二维 Karta 工作区与 Overview 小地图、以及跨内核重启会话恢复。',
      'a11y.skip': '跳到正文内容',
      'nav.showcase': '实机演示',
      'nav.pillars': '四大特性',
      'nav.install': '30 秒试玩与安装',
      'nav.keybinds': '四规律键位',
      'nav.session': '跨重启恢复',

      'hero.eyebrow': 'HYPRLAND 0.57+ LUA 布局插件 · MIT 开源',
      'hero.titleStart': '滚动轨道、折扇卡片栈与多屏二维工作区',
      'hero.titleAccent': ' —— 且重启不断电续接。',
      'hero.sub': '横屏自动横向滚动、竖屏自动纵向滚动；3 个以上窗口自动展开为 61.8% 黄金比例折扇卡片；多台显示器在二维地图上同步滑动切换并附带实时缩略图 HUD 与 Overview 小地图；Arch 升级内核重启后还能无感还原整套工作现场。',
      'hero.ctaTry': '30 秒零侵入沙盒试玩',
      'hero.ctaIso': '下载 Live 体验镜像 ISO',
      'hero.ctaGithub': '前往 GitHub 仓库',

      'proof.lanes': '横屏自动横向 ← →，竖屏自动纵向 ↑ ↓',
      'proof.cards': '3+ 窗自动折扇卡片栈，主卡稳占 61.8%',
      'proof.map': '全显示器二维同步切换 + 实时 HUD 与小地图',
      'proof.session': '按接口名重映射多屏、Firefox 标题归位、AI CLI 续接',

      'showcase.chrome': '双屏实机演示 · 横屏（自动横向 ROW）+ 竖屏（自动纵向 COL）',
      'showcase.mp4': '1080p60 高清 MP4',
      'showcase.gif': '动图预览 GIF',
      'showcase.missingTitle': '本地预览模式 — 部署到 GitHub Pages 时自动打包演示视频',
      'showcase.watchGithub': '前往 GitHub 观看 1080p60 原片',
      'showcase.caption': '6 步双屏演示：横竖屏自动滚动轨道、3+ 窗折扇卡片栈、原地交换与栈展开、跨屏直达搬窗、二维多屏 Karta 实时 HUD、以及跟随焦点的 Overview 小地图。',

      'pillars.tag': '交互式体验区 · 四大杀手级特性',
      'pillars.heading': '一行配置都不用改，直接在网页里上手体验 Karta',
      'pillars.sub': '点击窗口滚动轨道、把第 3 个窗口叠进卡片栈看它自动展成折扇、在多屏二维地图间切换并打开 Overview，或者逐步演练一次 Arch 内核升级后的跨重启现场恢复。',

      'p1.tag': '01 · 滚动轨道',
      'p1.title': '横屏 / 竖屏自动方向滚动轨道',
      'p1.desc': '告别传统二分平铺越开越窄的拥挤感。新窗口始终按舒适宽度（默认同屏 2 个栈）排在当前窗口旁边，超出屏幕自然平滑滚动。',
      'p1.b1': '横屏显示器自动启用横向 <code>row</code> 滚动（<code>Super + H / L</code>）。',
      'p1.b2': '竖屏显示器自动切换纵向 <code>col</code> 滚动（<code>Super + J / K</code>）。',
      'p1.b3': '按 <code>Super + F</code> 把当前栈一键撑满整屏，同时仍留在轨道里可随时滚走。',
      'p1.expand': '展开当前栈',
      'p1.restore': '恢复默认宽度',
      'p1.rowMode': '横向 ROW ← →',
      'p1.colMode': '纵向 COL ↑ ↓',
      'p1.hint': '点击任意窗口，或使用上方 H/L 与 J/K 按钮',
      'p1.statusRow': '当前焦点：DP-2 横屏（auto row）· 第 {idx}/{total} 栈 · {mode}',
      'p1.statusCol': '当前焦点：DP-3 竖屏（auto col）· 第 {idx}/{total} 栈 · {mode}',
      'p1.modeExpanded': '已展开（轨道内撑满全屏）',
      'p1.modeNormal': '默认宽度：同屏 2 栈',

      'p2.tag': '02 · 折扇卡片栈',
      'p2.title': '3+ 窗口自动折扇式卡片堆叠',
      'p2.desc': '用 <code>Super + Alt + H</code> 把相关窗口合并进同一个栈。1–2 个窗口时清爽均分；一旦加入第 3 个窗口，立即自动展开为黄金比例重叠卡片栈。',
      'p2.b1': '当前激活卡片占 <strong>61.8%</strong> 高度且满宽突出；上一激活卡片保留 <strong>19.1%</strong> 与 95% 宽度。',
      'p2.b2': '其余背景卡片均分 <strong>19.1%</strong>，逐层横向微缩并露出边缘与标题标签，永不“盲切”。',
      'p2.b3': '用 <code>Super + J / K</code> 轮换卡片，或直接点击露出边缘的卡片 —— 聚焦下方卡片区即可按 <code>J</code>/<code>K</code> 实测！',
      'p2.pop': '拆出窗口',
      'p2.merge': '并入窗口',
      'p2.ratiosTitle': '真实栈几何比例',
      'p2.ratioActive': '主激活卡片',
      'p2.ratioPrev': '上一聚焦卡',
      'p2.ratioOthers': '其余露边卡',
      'p2.tip': '试试减到 2 个窗口再加回第 3 个，直观对比常规均分与折扇卡片栈！',
      'p2.kbHint': '点击任意卡片，或按 J / K 切换',
      'p2.windowsCount': '{n} 个窗口',
      'p2.windowSingle': '1 个窗口',
      'p2.badgeSingle': '1 个窗口 · 整栈独占',
      'p2.badgeSplit': '2 个窗口 · 50/50 常规均分',
      'p2.badgeFan': '3+ 窗口 · 折扇卡片栈',
      'p2.pillActive': '当前激活',
      'p2.pillPrev': '上次焦点 · 19.1%',
      'p2.pillSplit': '均分 · 50%',
      'p2.pillPeek': '露边',
      'p2.statusFan': '模式：折扇卡片栈 · 激活：#{idx} {title}（61.8%）· 次卡：#{prev}（19.1%）',
      'p2.statusSplit': '模式：常规均分（{n} 窗）· 激活：#{idx} {title} · 再并入 1 个窗口即可触发折扇！',

      'p3.tag': '03 · 二维 Karta 工作区',
      'p3.title': '多屏二维同步切换 + 实时 HUD 与 Overview 小地图',
      'p3.desc': '一个 <strong>Karta</strong> 把每台显示器的各一个工作区打包成整套桌面，按二维横行排布：左右切同行、上下跨行，所有显示器同步联动滑动。',
      'p3.b1': '切页时居中弹出 <strong>1.5 秒实时缩略图 HUD</strong>，各行沿当前活动主轴垂直对齐。',
      'p3.b2': '临时空白页（带 <code>*</code> 虚线）只要空着离开即自动回收，地图永远整洁。',
      'p3.b3': '按 <code>Super + I</code> 打开只读 <strong>Overview 全局预览</strong>，底部紧凑小地图自动跟随焦点显示器。',
      'p3.overview': '进入 Overview',
      'p3.accept': '确认跳转',
      'p3.cancel': '无痕取消',
      'p3.hopMon': '小地图跟随另一块屏',
      'p3.hint': '点击任意格子，或按 N / M / , / . 方向切换',
      'p3.hudTitle': '实时 KARTA 地图 HUD · 1.5 秒',
      'p3.hudRecycled': '空白临时页 * 已在离开时自动回收',
      'p3.statusActive': '当前：第 {r} 行第 {c} 列（{name}）· DP-2 与 DP-3 同步联动',
      'p3.statusTemp': '临时空白页（*）：打开任意窗口即转正保留，直接离开则自动回收',
      'p3.overviewBar': 'OVERVIEW 预览（小地图在 {mon}）· 正在预览 {name} — 确认跳转或按 Esc 无痕返回',

      'p4.tag': '04 · 跨重启会话恢复',
      'p4.title': 'Arch 升级内核重启也不丢桌面：<code>karta-session</code>',
      'p4.desc': '滚动发行版每次升级内核重启，Linux 休眠（<code>swsusp</code>/CRIU）都会失效。Karta 用 C++ 布局占位骨架配合零依赖 Python <code>/proc</code> 伴生工具，重启后一键还你完整桌面现场。',
      'p4.b1': '严格按 <strong>物理接口名</strong>（<code>DP-2</code>、<code>DP-3</code>）重映射多屏，无视内核升级后的 DRM 屏幕 ID 反转。',
      'p4.b2': '恢复期间自动暂停空页回收，精准重建二维 Karta、3+ 卡片栈顺序、展开状态与窗口书签。',
      'p4.b3': '终端凭 <code>KARTA_RESTORE_TOKEN</code> 100% 精准归位（还原真实 <code>cwd</code> 与 <code>agy</code>/<code>codex</code>/<code>claude</code>/<code>pi</code> 会话），Firefox 多窗口待标题加载后自动动态归位！',
      'p4.play': '▶ 播放重启恢复演练',
      'p4.pause': '❚❚ 暂停演练',
      'p4.next': '下一步 →',
      'p4.stepCounter': '第 {n} / 5 步',
      'p4.s1Short': '快照并重启',
      'p4.s2Short': '内核换屏 ID',
      'p4.s3Short': '按接口重映射',
      'p4.s4Short': '令牌与浏览器',
      'p4.s5Short': '原样续接完成',
      'p4.honestNote': '<strong>坦诚的能力边界：</strong>Linux 无法把 GPU/Wayland 显存句柄跨内核版本直接休眠。Karta 通过「布局骨架占位 + 进程目录/标题/原生会话协同」逼近无感续接；遇到未适配应用会记录到 <code>~/.local/state/karta/restore-failures.log</code> 并通过 <code>hyprctl notify</code> 原生弹窗提醒。',

      'install.tag': '30 秒上手 · 零配置风险',
      'install.heading': '不改现有配置先试玩，或按你习惯的方式安装',
      'install.sub': '30 秒在隔离嵌套 Hyprland 里试玩双屏效果、用 QEMU / Ventoy U 盘直启免安装 Live ISO，或通过 hyprpm、Arch AUR、Nix Flake 正式安装。',
      'install.tabTry': '30 秒沙盒 (karta-try)',
      'install.recommended': '零侵入',
      'install.tabIso': 'Live 体验镜像 ISO',
      'install.tabAur': 'AUR (Arch)',
      'install.tabNix': 'Nix Flake',

      'install.tryTitle': '隔离嵌套 Hyprland 沙盒 —— 绝不触碰你的 ~/.config/hypr',
      'install.tryDesc': '在临时目录拉起独立 Hyprland 0.57 嵌套会话，内置极光暗色主题、互动新手引导终端，支持 <code>--monitors dual</code> 模拟横屏 + 竖屏双屏。嵌套内默认使用 Ctrl+Alt 避免与宿主机 Super 键冲突。',
      'install.tryShellLabel': '源码一键试玩（单屏或双屏）',
      'install.tryNixLabel': 'Nix 用户一行直启（免 clone）',
      'install.tryNote': '支持 <code>--monitors single|dual</code>、<code>--nav hjkl|arrows</code>、<code>--mod CTRL_ALT|SUPER</code> 及 <code>--dump-config</code>。',

      'install.isoTitle': '可启动 Archiso Live 展示镜像 —— 没装 Hyprland 也能直接体验',
      'install.isoDesc': '还在观望 Hyprland？直接下载 <code>karta-live-showcase-*-x86_64.iso</code>，用 QEMU/KVM、VirtualBox、VMware 或 Ventoy U 盘启动。镜像预编了 ABI 完全匹配的 <code>karta.so</code>、极光主题桌面与交互式导览（含 <code>karta-session</code> 实操演示）。',
      'install.isoReleases': '前往 GitHub Releases 下载',
      'install.isoQemuLabel': 'QEMU/KVM 一键启动（支持双虚拟显示器！）',
      'install.isoBuildLabel': '或通过 GitHub Actions / 本地 Archiso 构建',
      'install.isoNote': '纯 Live 展示环境（兼容 UEFI 与 BIOS），不会写入或修改你的本地磁盘。',

      'install.hyprpmTitle': '官方 hyprpm 插件管理 + 干净 3 行 Lua 预设',
      'install.hyprpmDesc': '在 Hyprland 0.57+ 会话中通过 <code>hyprpm</code> 安装，并在 <code>~/.config/hypr/hyprland.lua</code> 中加载零私人路径依赖的 <code>examples/karta-preset.lua</code>。',
      'install.hyprpmStep1': '1. 通过 hyprpm 安装并启用',
      'install.hyprpmStep2': '2. ~/.config/hypr/hyprland.lua（Hyprland 0.57+）',
      'install.hyprpmNote': '升级 Hyprland 主程序后，只需运行 <code>hyprpm update</code> 重新编译匹配新 ABI。',

      'install.aurTitle': 'Arch Linux AUR 软件包（<code>hyprland-karta-git</code>）',
      'install.aurDesc': '一站式安装 <code>karta.so</code>、<code>karta-session</code>、<code>karta-try</code>、<code>/usr/share/karta/lua/</code> 下的便携 Lua 预设，以及开箱即用的 systemd 用户级自动快照服务。',
      'install.aurCmdLabel': '安装 AUR 包并启用跨重启自动快照',
      'install.aurLuaLabel': '~/.config/hypr/hyprland.lua',
      'install.aurNote': 'Arch 升级 <code>hyprland</code> 包后请顺手重编一次 <code>hyprland-karta-git</code>。',

      'install.nixTitle': 'Nix Flake 与 Home Manager 模块（<code>github:86kkd/Karta</code>）',
      'install.nixDesc': '完整导出 <code>packages.&lt;system&gt;.karta</code>、<code>apps.&lt;system&gt;.try</code> 与 <code>homeManagerModules.default</code>，声明式生成 Lua 预设及 <code>karta-session</code> 定时快照服务。',
      'install.nixFlakeLabel': 'flake.nix 输入与 Home Manager 模块',
      'install.nixDirectLabel': '一行沙盒试玩或直接引用包',
      'install.nixNote': '跟随上游 Hyprland Flake 输入锁定版本，杜绝插件 ABI 不匹配。',

      'common.copy': '复制',
      'common.copied': '已复制！',

      'keys.tag': '人体工学 · 无需死记硬背',
      'keys.heading': '4 条规律的键位代数',
      'keys.sub': '拒绝几十个毫无关联的杂乱热键：4 组语义一致的修饰键搭配右手上下两排相邻主键 —— 上排管当前 Karta 内部，下排管跨二维 Karta 空间。',
      'keys.upperLabel': '当前 Karta 内部：',
      'keys.lowerLabel': '跨二维 Karta：',
      'keys.arrows': '方向键模式',
      'keys.colMod': '修饰键',
      'keys.colRule': '统一语义',
      'keys.colUpper': '上排 · H / J / K / L（当前 Karta 内部）',
      'keys.colUpperArrows': '方向键 · ← / ↓ / ↑ / →（当前 Karta 内部）',
      'keys.colLower': '下排 · N / M / , / .（跨二维 Karta 空间）',
      'keys.r1Rule': '导航 / 移动焦点',
      'keys.r1Upper': '切换窗口焦点或在折扇卡片间轮换（← ↓ ↑ →）',
      'keys.r1Lower': '四方向切换二维 Karta 工作区，全屏同步联动（← ↓ ↑ →）',
      'keys.r2Rule': '带着窗口一起走',
      'keys.r2Upper': '搬动窗口、并入 3+ 折扇卡片栈，或从栈中拆分出来',
      'keys.r2Lower': '带着当前窗口切到相邻二维 Karta 工作区',
      'keys.r3Rule': '升级到物理显示器',
      'keys.r3Upper': '切换物理显示器焦点（再叠加 Alt 直接跨屏传送窗口）',
      'keys.r4Rule': '原地交换',
      'keys.r4Upper': '与相邻栈的当前窗口原地互换位置，保留各自卡片栈结构',
      'keys.exOverview': '开启 / 确认交互式 Overview 与紧凑小地图',
      'keys.exExpand': '将当前栈一键撑满整屏 / 恢复原宽',
      'keys.exCancel': '无痕取消 Overview 并回到原位',
      'keys.exSession': '手动保存 / 恢复跨重启会话（可选钩子）',

      'compat.title': '专为 Hyprland 0.57+ 原生 Lua 配置打造',
      'compat.desc': '全部基于 <code>hyprland.lua</code> 与 <code>hl.plugin.karta.*</code> 原生 Lua 回调（告别旧式 <code>.conf</code> 与字符串 dispatcher）。基于 hyprscroller 演化，致敬 PaperWM，MIT 协议开源。',
      'compat.star': '去 GitHub 点 Star',
      'compat.sessionDoc': '查看跨重启恢复文档',

      'footer.credit': ' · MIT 开源协议 · 基于 hyprscroller 演化，灵感源自 PaperWM。',
      'links.userGuide': '使用指南',
      'links.isoGuide': 'Live ISO 文档',
      'links.promoKit': '宣传脚本与发布包',
    },
  };

  const SESSION_STAGES = {
    en: [
      {
        badge: 'STAGE 01 · SNAPSHOT BEFORE REBOOT',
        desc: 'Run karta-session reboot (or rely on the 5-minute autosave timer). Karta exports monitor connectors, 2D topology, card stacks, /proc shell cwds, Firefox titles, and AI CLI session IDs.',
        slots: [
          { tone: 'is-blue', title: 'DP-2 · monitorId 0', body: 'K1 [Card Stack: 3] · K2 [Tests]' },
          { tone: 'is-purple', title: 'DP-3 · monitorId 1', body: 'K1 [Docs, Logs] · K3 [Ops]' },
          { tone: 'is-teal', title: '/proc Inspector', body: 'cwd ~/dev/Karta · agy UUID lock' },
          { tone: 'is-green', title: 'Snapshot Rotated', body: '~/.local/state/karta/history/' },
        ],
        log: '$ karta-session reboot\n[save] exported 3 kartas, 2 connectors (DP-2, DP-3)\n[save] captured 4 shells (fish cwd), 2 AI CLIs (agy, codex)\n[save] captured 6 Firefox window titles (browser.startup.page=3)\n[save] snapshot verified -> executing systemctl reboot',
      },
      {
        badge: 'STAGE 02 · ARCH KERNEL UPGRADE & DRM ID SWAP',
        desc: 'System reboots into Linux 6.x+1. DRM enumerates displays in reverse order: DP-2 is now monitorId 1 and DP-3 is monitorId 0. Naive monitor-index scripts put landscape windows on your portrait screen.',
        slots: [
          { tone: 'is-peach', title: 'DP-3 · NEW monitorId 0!', body: 'Portrait enumerated first after boot' },
          { tone: 'is-peach', title: 'DP-2 · NEW monitorId 1!', body: 'Landscape swapped to monitorId 1' },
          { tone: 'is-gold', title: 'Login Prompt Ready', body: 'notify-send / rofi / fuzzel asks to restore' },
          { tone: 'is-blue', title: 'Empty Desktop Safe', body: 'Auto-save shrinkage guard prevents overwrite' },
        ],
        log: ':: Booting Arch Linux (linux 6.13.x -> 6.14.x)\n[drm] connector DP-3 assigned monitorId=0 (was 1)\n[drm] connector DP-2 assigned monitorId=1 (was 0)\n[karta-session] prompt: "Restore previous 3-karta session?"\n> User clicked: [Restore Session Now]',
      },
      {
        badge: 'STAGE 03 · CONNECTOR-NAME REMAP & CARD SKELETON',
        desc: 'hl.plugin.karta.begin_session_restore() ignores raw monitorId and binds every Karta member by connector name (DP-2, DP-3). Empty-karta auto-recycling pauses while placeholder stack slots wait.',
        slots: [
          { tone: 'is-green', title: 'DP-2 Matched ✓', body: 'Landscape K1/K2/K3 skeleton restored' },
          { tone: 'is-green', title: 'DP-3 Matched ✓', body: 'Portrait K1/K2/K3 skeleton restored' },
          { tone: 'is-purple', title: 'Card Deck Slots', body: '3-card stack reserved (61.8% / 19.1%)' },
          { tone: 'is-gold', title: 'Auto-Recycle Held', body: 'Empty kartas stay alive during launch' },
        ],
        log: '[plugin] begin_session_restore(plan.json)\n[remap]  DP-2 -> monitorId 1 (landscape auto row)\n[remap]  DP-3 -> monitorId 0 (portrait auto col)\n[hold]   paused empty-karta auto-recycle\n[layout] allocated 2D Row 1 [K1, K2] + Row 2 [K3] + card slots',
      },
      {
        badge: 'STAGE 04 · TOKEN MATCHING + FIREFOX TITLE RE-HOMING',
        desc: 'Terminals launch with KARTA_RESTORE_TOKEN (Tier 1 exact match) restoring shell cwd and AI CLI resume commands. Singleton Firefox restores all windows in bulk; as each page title loads, Karta dynamically swaps it to its exact Karta & stack.',
        slots: [
          { tone: 'is-green', title: 'Tier 1 · Terminals', body: '100% slot match · cwd + agy/codex resume' },
          { tone: 'is-purple', title: 'Card Deck Filled', body: 'core.cpp + btop + fish fanned automatically' },
          { tone: 'is-blue', title: 'Firefox Re-homing', body: 'PR #42 -> K1 · Grafana -> K3 on title load' },
          { tone: 'is-teal', title: 'Safety Whitelist', body: 'Unknown foreground cmds printed, not blindly run' },
        ],
        log: '[tier1] KARTA_RESTORE_TOKEN=k1-s0-w0 -> DP-2 K1 Stack 1 (cwd ~/Karta)\n[tier1] resumed agy session 9f3c... via presence lock UUID\n[tier2] firefox title settled: "Grafana - Prod" -> moved K1 -> K3\n[tier2] firefox title settled: "Karta Docs" -> moved to DP-3 Portrait',
      },
      {
        badge: 'STAGE 05 · FINISH RESTORE & NATIVE HYPRLAND ALERTS',
        desc: 'finish_session_restore() releases the empty-page lock, restores your pre-reboot active Karta, focus, and named marks. Any unseen app is logged with [class_commands] hints and surfaced via native hyprctl notify.',
        slots: [
          { tone: 'is-green', title: 'All 3 Kartas Live ✓', body: 'Row 1 [K1*, K2] · Row 2 [K3] restored' },
          { tone: 'is-green', title: 'Focus & Marks ✓', body: 'Back on K1 active card + named marks' },
          { tone: 'is-teal', title: 'Failure Diagnostics', body: '~/.local/state/karta/restore-failures.log' },
          { tone: 'is-gold', title: 'Native Notification', body: 'hyprctl notify (zero extra daemon needed)' },
        ],
        log: '[plugin] finish_session_restore() -> released empty-page guard\n[focus]  restored active Karta 1 (DP-2, Card #1 core.cpp)\n[audit]  10/10 windows matched (0 failures)\n[notify] hyprctl notify: "Karta session restored cleanly"',
      },
    ],
    zh: [
      {
        badge: '阶段 01 · 重启前一键快照',
        desc: '执行 karta-session reboot（或依赖每 5 分钟定时自动快照）。Karta 导出物理接口名、二维 Karta 拓扑、折扇卡片栈顺序、/proc 终端目录、Firefox 标题及 AI CLI 会话 ID。',
        slots: [
          { tone: 'is-blue', title: 'DP-2 · monitorId 0', body: 'K1 [3 窗折扇卡片栈] · K2 [测试]' },
          { tone: 'is-purple', title: 'DP-3 · monitorId 1', body: 'K1 [文档, 日志] · K3 [运维]' },
          { tone: 'is-teal', title: '/proc 进程树扫描', body: 'fish 真实 cwd · agy presence 锁 UUID' },
          { tone: 'is-green', title: '历史快照轮转', body: '~/.local/state/karta/history/' },
        ],
        log: '$ karta-session reboot\n[save] 已导出 3 个 Karta、2 个物理接口 (DP-2, DP-3)\n[save] 捕获 4 个终端目录、2 个 AI CLI 会话 (agy, codex)\n[save] 捕获 6 个 Firefox 窗口标题 (browser.startup.page=3)\n[save] 快照校验通过 -> 执行 systemctl reboot',
      },
      {
        badge: '阶段 02 · Arch 内核升级重启，DRM 屏幕 ID 反转',
        desc: '系统重启进入新内核后，DRM 枚举顺序发生变化：DP-2 变成 monitorId 1，DP-3 变成 monitorId 0。普通按编号记录的脚本会把横屏与竖屏窗口全塞错屏幕。',
        slots: [
          { tone: 'is-peach', title: 'DP-3 · 新 monitorId 0！', body: '重启后竖屏被先枚举为 0 号屏' },
          { tone: 'is-peach', title: 'DP-2 · 新 monitorId 1！', body: '横屏主显示器变成 1 号屏' },
          { tone: 'is-gold', title: '登录交互询问', body: 'notify-send / rofi / fuzzel 弹出恢复提示' },
          { tone: 'is-blue', title: '防空桌面覆盖保护', body: '自动快照检测到窗口锐减时拒绝覆盖好快照' },
        ],
        log: ':: 正在启动 Arch Linux (linux 6.13.x -> 6.14.x)\n[drm] 接口 DP-3 被分配 monitorId=0（重启前为 1）\n[drm] 接口 DP-2 被分配 monitorId=1（重启前为 0）\n[karta-session] 弹窗询问：「是否恢复上次 3 页 Karta 会话？」\n> 用户点击：【立即恢复会话】',
      },
      {
        badge: '阶段 03 · 按物理接口名重映射 + 卡片栈骨架占位',
        desc: 'hl.plugin.karta.begin_session_restore() 忽略易变的 monitorId，严格按物理接口名（DP-2、DP-3）重建二维 Karta 骨架，并暂停空页自动回收，等待各窗口槽位就绪。',
        slots: [
          { tone: 'is-green', title: 'DP-2 接口匹配 ✓', body: '横屏 K1/K2/K3 骨架精准挂回横屏' },
          { tone: 'is-green', title: 'DP-3 接口匹配 ✓', body: '竖屏 K1/K2/K3 骨架精准挂回竖屏' },
          { tone: 'is-purple', title: '折扇卡片槽位', body: '预留 3 窗卡片栈（61.8% / 19.1%）' },
          { tone: 'is-gold', title: '暂停空页回收', body: '恢复窗口期内空白 Karta 不会被误回收' },
        ],
        log: '[plugin] begin_session_restore(plan.json)\n[remap]  DP-2 -> monitorId 1（横屏 auto row）\n[remap]  DP-3 -> monitorId 0（竖屏 auto col）\n[hold]   恢复期间已暂停空 Karta 自动回收\n[layout] 已建立二维第 1 行 [K1, K2] + 第 2 行 [K3] 占位骨架',
      },
      {
        badge: '阶段 04 · 令牌精确归位 + Firefox 标题动态重排',
        desc: '终端携带 KARTA_RESTORE_TOKEN 启动（Tier 1 100% 精准归位），自动回到原目录并续接 AI CLI；单进程多窗 Firefox 先批量还原窗口，待网页标题加载完成后自动移回各自 Karta 与卡片栈！',
        slots: [
          { tone: 'is-green', title: 'Tier 1 · 终端精准归位', body: '100% 槽位命中 · 原 cwd + agy/codex 续接' },
          { tone: 'is-purple', title: '折扇卡片自动重聚', body: 'core.cpp + btop + fish 恢复 3 卡折扇' },
          { tone: 'is-blue', title: 'Firefox 动态归位', body: 'PR #42 -> K1 · Grafana -> K3 随标题自动搬移' },
          { tone: 'is-teal', title: '安全白名单机制', body: '未知前台命令默认仅提示，绝不盲目重跑' },
        ],
        log: '[tier1] KARTA_RESTORE_TOKEN=k1-s0-w0 -> DP-2 K1 栈 1 (cwd ~/Karta)\n[tier1] 已凭 presence 锁 UUID 自动续接 agy 会话 9f3c...\n[tier2] Firefox 标题就绪："Grafana - Prod" -> 自动移入 K3\n[tier2] Firefox 标题就绪："Karta Docs" -> 自动归位至 DP-3 竖屏',
      },
      {
        badge: '阶段 05 · 收尾切回原焦点 + Hyprland 原生告警',
        desc: 'finish_session_restore() 释放空页保护、切回重启前的活动 Karta 与焦点卡片、还原命名书签。如有未适配程序，写入 restore-failures.log（附配置建议）并用 hyprctl notify 原生弹窗提醒。',
        slots: [
          { tone: 'is-green', title: '3 页二维 Karta 就绪 ✓', body: '第 1 行 [K1*, K2] · 第 2 行 [K3] 完整回归' },
          { tone: 'is-green', title: '焦点与书签回归 ✓', body: '自动回到 K1 激活卡片及全部命名书签' },
          { tone: 'is-teal', title: '失败诊断日志', body: '~/.local/state/karta/restore-failures.log' },
          { tone: 'is-gold', title: '原生合成器通知', body: 'hyprctl notify（不依赖第三方通知守护进程）' },
        ],
        log: '[plugin] finish_session_restore() -> 释放空页保护\n[focus]  切回重启前激活页 Karta 1（DP-2 卡片 #1 core.cpp）\n[audit]  10/10 窗口匹配归位（0 失败）\n[notify] hyprctl notify：「Karta 会话已完整恢复」',
      },
    ],
  };

  const DECK_WINDOWS = [
    { id: 1, chip: 'CODE', color: '#89b4fa', title: 'core.cpp', sub: 'WorkspaceController::switchTo()', detail: 'src/layout/karta/core.cpp · Ln 150' },
    { id: 2, chip: 'METRICS', color: '#94e2d5', title: 'System Metrics', sub: 'CPU 34% · GPU 42% · 60 Hz', detail: 'Active card takes 61.8% stack height' },
    { id: 3, chip: 'SHELL', color: '#cba6f7', title: 'Fish Shell', sub: '~/dev/Karta · main', detail: 'KARTA_RESTORE_TOKEN preserved across reboot' },
    { id: 4, chip: 'GIT', color: '#fab387', title: 'Git History', sub: 'git log --oneline -n 8', detail: 'Peeking edge title stays clickable' },
    { id: 5, chip: 'DOCS', color: '#f5c2e7', title: 'User Guide', sub: 'docs/user-guide.md', detail: 'Progressive cross-axis fanning (0.9x decay)' },
  ];

  const KARTA_MAP_DATA = [
    [
      {
        id: 'k1',
        nameEn: 'K1 · Code',
        nameZh: 'K1 · 写代码',
        temp: false,
        colorL: 'rgba(137, 180, 250, 0.25)',
        colorP: 'rgba(203, 166, 247, 0.25)',
        tilesL: [
          { title: 'core.cpp', sub: 'Card Stack (3)', bg: 'rgba(137, 180, 250, 0.18)' },
          { title: 'btop · 60Hz', sub: 'Metrics', bg: 'rgba(148, 226, 213, 0.16)' },
        ],
        tilesP: [
          { title: 'user-guide.md', sub: 'Docs', bg: 'rgba(245, 194, 231, 0.16)' },
          { title: 'hyprctl log', sub: 'Events', bg: 'rgba(137, 180, 250, 0.14)' },
        ],
      },
      {
        id: 'k2',
        nameEn: 'K2 · Tests',
        nameZh: 'K2 · 跑测试',
        temp: false,
        colorL: 'rgba(166, 227, 161, 0.25)',
        colorP: 'rgba(249, 226, 175, 0.25)',
        tilesL: [
          { title: 'overview.cpp', sub: 'Renderer', bg: 'rgba(166, 227, 161, 0.18)' },
          { title: 'ctest -V', sub: '100% PASS', bg: 'rgba(148, 226, 213, 0.16)' },
        ],
        tilesP: [
          { title: 'karta_preset', sub: 'lua5.4 OK', bg: 'rgba(249, 226, 175, 0.18)' },
          { title: 'repro.py', sub: 'Nested OK', bg: 'rgba(166, 227, 161, 0.14)' },
        ],
      },
      {
        id: 'k1-new',
        nameEn: '+ New *',
        nameZh: '+ 新建 *',
        temp: true,
        colorL: 'rgba(148, 163, 184, 0.14)',
        colorP: 'rgba(148, 163, 184, 0.12)',
        tilesL: [
          { title: 'Empty slot *', sub: 'Auto-recycles if left empty', bg: 'rgba(148, 163, 184, 0.08)' },
          { title: 'Open app', sub: 'Promotes to permanent', bg: 'rgba(148, 163, 184, 0.06)' },
        ],
        tilesP: [
          { title: 'Portrait empty', sub: 'Synced page', bg: 'rgba(148, 163, 184, 0.08)' },
          { title: 'Auto col', sub: 'Ready', bg: 'rgba(148, 163, 184, 0.06)' },
        ],
      },
    ],
    [
      {
        id: 'k3',
        nameEn: 'K3 · Ops',
        nameZh: 'K3 · 运维',
        temp: false,
        colorL: 'rgba(243, 139, 168, 0.25)',
        colorP: 'rgba(250, 179, 135, 0.25)',
        tilesL: [
          { title: 'Grafana', sub: 'Cluster Live', bg: 'rgba(243, 139, 168, 0.18)' },
          { title: 'journalctl', sub: 'systemd', bg: 'rgba(250, 179, 135, 0.16)' },
        ],
        tilesP: [
          { title: 'Runbook', sub: 'Checklist', bg: 'rgba(250, 179, 135, 0.16)' },
          { title: 'SSH Prod', sub: 'tmux', bg: 'rgba(203, 166, 247, 0.14)' },
        ],
      },
      {
        id: 'k4',
        nameEn: 'K4 · Review',
        nameZh: 'K4 · 评审',
        temp: false,
        colorL: 'rgba(203, 166, 247, 0.25)',
        colorP: 'rgba(148, 226, 213, 0.25)',
        tilesL: [
          { title: 'PR #42 Diff', sub: 'Firefox', bg: 'rgba(203, 166, 247, 0.18)' },
          { title: 'agy CLI', sub: 'AI Review', bg: 'rgba(137, 180, 250, 0.16)' },
        ],
        tilesP: [
          { title: 'CI Logs', sub: 'Arch ASan', bg: 'rgba(148, 226, 213, 0.16)' },
          { title: 'Notes', sub: 'Markdown', bg: 'rgba(249, 226, 175, 0.14)' },
        ],
      },
      {
        id: 'k2-new',
        nameEn: '+ Row *',
        nameZh: '+ 新页 *',
        temp: true,
        colorL: 'rgba(148, 163, 184, 0.14)',
        colorP: 'rgba(148, 163, 184, 0.12)',
        tilesL: [
          { title: 'Row 2 temp *', sub: 'Auto-recycles if left empty', bg: 'rgba(148, 163, 184, 0.08)' },
          { title: 'Active spine', sub: 'Vertical align', bg: 'rgba(148, 163, 184, 0.06)' },
        ],
        tilesP: [
          { title: 'Portrait empty', sub: 'Synced page', bg: 'rgba(148, 163, 184, 0.08)' },
          { title: 'Auto col', sub: 'Ready', bg: 'rgba(148, 163, 184, 0.06)' },
        ],
      },
    ],
  ];

  // Global state
  const state = {
    lang: 'en',
    navStyle: 'hjkl',
    lane: {
      focusedMon: 'row', // 'row' | 'col'
      rowIdx: 0,
      colIdx: 0,
      expanded: false,
    },
    deck: {
      count: 4,
      activeIdx: 1,
      prevIdx: 0,
    },
    karta: {
      row: 0,
      col: 0,
      overview: false,
      savedRow: 0,
      savedCol: 0,
      minimapMon: 'DP-2',
      hudTimer: null,
    },
    session: {
      step: 0,
      playTimer: null,
    },
  };

  function t(key, vars) {
    const dict = I18N[state.lang] || I18N.en;
    let str = Object.prototype.hasOwnProperty.call(dict, key) ? dict[key] : (I18N.en[key] || key);
    if (vars) {
      Object.keys(vars).forEach((k) => {
        str = str.replace(new RegExp(`\\{${k}\\}`, 'g'), String(vars[k]));
      });
    }
    return str;
  }

  function detectInitialLang() {
    try {
      const params = new URLSearchParams(window.location.search);
      const q = (params.get('lang') || '').toLowerCase();
      if (q === 'en' || q === 'zh') return q;
    } catch (_) {
      // ignore URL parsing errors
    }
    try {
      const saved = window.localStorage.getItem('karta-site-lang');
      if (saved === 'en' || saved === 'zh') return saved;
    } catch (_) {
      // ignore storage errors in restricted contexts
    }
    const navLang = (navigator.language || (navigator.languages && navigator.languages[0]) || 'en').toLowerCase();
    return navLang.startsWith('zh') ? 'zh' : 'en';
  }

  function applyI18n() {
    document.documentElement.lang = state.lang === 'zh' ? 'zh-CN' : 'en';
    document.title = t('meta.title');
    const metaDesc = document.querySelector('meta[name="description"]');
    if (metaDesc) metaDesc.setAttribute('content', t('meta.description'));

    document.querySelectorAll('[data-i18n]').forEach((el) => {
      const key = el.getAttribute('data-i18n');
      if (!key) return;
      const val = t(key);
      if (val.includes('<')) {
        el.innerHTML = val;
      } else {
        el.textContent = val;
      }
    });

    document.querySelectorAll('.lang-btn').forEach((btn) => {
      const active = btn.getAttribute('data-lang') === state.lang;
      btn.classList.toggle('is-active', active);
      btn.setAttribute('aria-pressed', active ? 'true' : 'false');
    });

    // Re-render all dynamic playground widgets with translated copy
    renderLanes();
    renderDeck();
    renderKarta2D(false);
    renderSessionStage();
    renderKeybindStyle();
  }

  function setLang(lang) {
    state.lang = lang === 'zh' ? 'zh' : 'en';
    try {
      window.localStorage.setItem('karta-site-lang', state.lang);
    } catch (_) {
      // ignore storage errors
    }
    applyI18n();
  }

  // ---- SHOWCASE PLAYER (MP4 + GIF FALLBACK) ----
  function initShowcasePlayer() {
    const video = document.getElementById('showcase-video');
    const gif = document.getElementById('showcase-gif');
    const fallback = document.getElementById('showcase-fallback');
    const btnMp4 = document.getElementById('media-btn-mp4');
    const btnGif = document.getElementById('media-btn-gif');
    if (!video || !gif || !btnMp4 || !btnGif) return;

    let gifBroken = false;
    let mp4Broken = false;

    function showMode(mode) {
      if (mode === 'mp4' && !mp4Broken) {
        video.classList.remove('is-hidden');
        gif.classList.add('is-hidden');
        fallback.classList.add('is-hidden');
        btnMp4.classList.add('is-active');
        btnGif.classList.remove('is-active');
        btnMp4.setAttribute('aria-pressed', 'true');
        btnGif.setAttribute('aria-pressed', 'false');
      } else if (!gifBroken) {
        video.pause();
        video.classList.add('is-hidden');
        gif.classList.remove('is-hidden');
        fallback.classList.add('is-hidden');
        btnMp4.classList.remove('is-active');
        btnGif.classList.add('is-active');
        btnMp4.setAttribute('aria-pressed', 'false');
        btnGif.setAttribute('aria-pressed', 'true');
      } else {
        video.classList.add('is-hidden');
        gif.classList.add('is-hidden');
        fallback.classList.remove('is-hidden');
      }
    }

    btnMp4.addEventListener('click', () => showMode('mp4'));
    btnGif.addEventListener('click', () => showMode('gif'));

    const srcEl = video.querySelector('source');
    const onVideoErr = () => {
      mp4Broken = true;
      showMode('gif');
    };
    video.addEventListener('error', onVideoErr);
    if (srcEl) srcEl.addEventListener('error', onVideoErr);

    gif.addEventListener('error', () => {
      gifBroken = true;
      if (mp4Broken || !gif.classList.contains('is-hidden')) {
        showMode('fallback');
      }
    });
  }

  // ---- PILLAR 1: AUTO ROW / AUTO COL SCROLLING LANES ----
  function renderLanes() {
    const monL = document.getElementById('mon-landscape');
    const monP = document.getElementById('mon-portrait');
    const trackRow = document.getElementById('lane-track-row');
    const trackCol = document.getElementById('lane-track-col');
    const status = document.getElementById('lane-status');
    const expandBtn = document.getElementById('lane-expand-btn');
    if (!trackRow || !trackCol || !monL || !monP) return;

    const rowWins = Array.from(trackRow.querySelectorAll('.lane-win'));
    const colWins = Array.from(trackCol.querySelectorAll('.lane-win-col'));

    monL.classList.toggle('is-focused-blue', state.lane.focusedMon === 'row');
    monP.classList.toggle('is-focused-purple', state.lane.focusedMon === 'col');

    rowWins.forEach((w, i) => {
      const isActive = i === state.lane.rowIdx;
      w.classList.toggle('is-active', isActive);
      w.classList.toggle('is-expanded', isActive && state.lane.focusedMon === 'row' && state.lane.expanded);
    });

    colWins.forEach((w, i) => {
      const isActive = i === state.lane.colIdx;
      w.classList.toggle('is-active', isActive);
      w.classList.toggle('is-expanded', isActive && state.lane.focusedMon === 'col' && state.lane.expanded);
    });

    // Smooth camera offset keeping active stack cleanly framed
    const rowViewportW = trackRow.parentElement.clientWidth - 20;
    const rowWinW = state.lane.focusedMon === 'row' && state.lane.expanded ? rowViewportW : (rowViewportW - 10) / 2;
    let rowShift = 0;
    if (state.lane.focusedMon === 'row' && state.lane.expanded) {
      rowShift = state.lane.rowIdx * ((rowViewportW - 10) / 2 + 10);
    } else if (state.lane.rowIdx >= 2) {
      rowShift = (state.lane.rowIdx - 1) * (rowWinW + 10);
    }
    trackRow.style.transform = `translateX(${-Math.max(0, Math.round(rowShift))}px)`;

    let colShift = 0;
    if (state.lane.focusedMon === 'col' && state.lane.expanded) {
      colShift = state.lane.colIdx * 101;
    } else if (state.lane.colIdx >= 2) {
      colShift = (state.lane.colIdx - 1) * 101;
    }
    trackCol.style.transform = `translateY(${-Math.max(0, colShift)}px)`;

    if (expandBtn) {
      expandBtn.classList.toggle('is-active', state.lane.expanded);
      const span = expandBtn.querySelector('[data-i18n]');
      if (span) {
        span.textContent = state.lane.expanded ? t('p1.restore') : t('p1.expand');
      }
    }

    if (status) {
      const modeTxt = state.lane.expanded ? t('p1.modeExpanded') : t('p1.modeNormal');
      status.textContent = state.lane.focusedMon === 'row'
        ? t('p1.statusRow', { idx: state.lane.rowIdx + 1, total: rowWins.length, mode: modeTxt })
        : t('p1.statusCol', { idx: state.lane.colIdx + 1, total: colWins.length, mode: modeTxt });
    }
  }

  function initLanes() {
    const prevRow = document.getElementById('lane-prev-row');
    const nextRow = document.getElementById('lane-next-row');
    const prevCol = document.getElementById('lane-prev-col');
    const nextCol = document.getElementById('lane-next-col');
    const expandBtn = document.getElementById('lane-expand-btn');

    if (prevRow) prevRow.addEventListener('click', () => {
      state.lane.focusedMon = 'row';
      state.lane.rowIdx = Math.max(0, state.lane.rowIdx - 1);
      renderLanes();
    });
    if (nextRow) nextRow.addEventListener('click', () => {
      state.lane.focusedMon = 'row';
      state.lane.rowIdx = Math.min(3, state.lane.rowIdx + 1);
      renderLanes();
    });
    if (prevCol) prevCol.addEventListener('click', () => {
      state.lane.focusedMon = 'col';
      state.lane.colIdx = Math.max(0, state.lane.colIdx - 1);
      renderLanes();
    });
    if (nextCol) nextCol.addEventListener('click', () => {
      state.lane.focusedMon = 'col';
      state.lane.colIdx = Math.min(2, state.lane.colIdx + 1);
      renderLanes();
    });
    if (expandBtn) expandBtn.addEventListener('click', () => {
      state.lane.expanded = !state.lane.expanded;
      renderLanes();
    });

    document.querySelectorAll('[data-row-idx]').forEach((btn) => {
      btn.addEventListener('click', () => {
        state.lane.focusedMon = 'row';
        state.lane.rowIdx = Number(btn.getAttribute('data-row-idx')) || 0;
        renderLanes();
      });
    });

    document.querySelectorAll('[data-col-idx]').forEach((btn) => {
      btn.addEventListener('click', () => {
        state.lane.focusedMon = 'col';
        state.lane.colIdx = Number(btn.getAttribute('data-col-idx')) || 0;
        renderLanes();
      });
    });

    window.addEventListener('resize', renderLanes);
  }

  // ---- PILLAR 2: 3+ WINDOW FANNED CARD STACKS (EXACT 61.8 / 19.1 / 19.1 MATH) ----
  function computeDeckLayout(count, activeIdx, prevIdx, stageH) {
    const pad = 12;
    const usableH = stageH - pad * 2;
    const gap = 8;

    if (count === 1) {
      return [{ top: pad, height: usableH, widthPct: 100, z: 10, role: 'active' }];
    }

    if (count === 2) {
      const h = (usableH - gap) / 2;
      return [0, 1].map((i) => ({
        top: pad + i * (h + gap),
        height: h,
        widthPct: 100,
        z: i === activeIdx ? 10 : 5,
        role: i === activeIdx ? 'active' : 'split',
      }));
    }

    // 3+ windows: Authentic Karta ratios from tools/stack-tuner/final-ratios.json
    // main_percent = 61.8, secondary_percent = 19.1, others_total_percent = 19.1
    // cross_axis: main_scale = 1.0, secondary_relative_scale = 0.95, others_decay = 0.9
    let secondaryIdx = prevIdx;
    if (secondaryIdx === activeIdx || secondaryIdx < 0 || secondaryIdx >= count) {
      secondaryIdx = activeIdx > 0 ? activeIdx - 1 : 1;
    }

    const othersCount = Math.max(1, count - 2);
    const otherShare = 0.191 / othersCount;

    const visibleExtents = [];
    for (let i = 0; i < count; i++) {
      if (i === activeIdx) visibleExtents.push(0.618 * usableH);
      else if (i === secondaryIdx) visibleExtents.push(0.191 * usableH);
      else visibleExtents.push(otherShare * usableH);
    }

    // Cards overlap gently like a physical deck while exposing exact visible strips.
    // Cards above active expose their top edge (title at top); cards below active
    // tuck behind the active card and expose their bottom edge (title at bottom)
    // so every single card in a 3..5 window stack stays clearly visible & clickable.
    const cards = [];
    let cursorY = pad;
    for (let i = 0; i < count; i++) {
      const dist = Math.abs(i - activeIdx);
      const isActive = i === activeIdx;
      const isSecondary = i === secondaryIdx;
      const isBelow = i > activeIdx;
      const vis = visibleExtents[i];

      let widthPct = 100;
      if (isActive) widthPct = 100;
      else if (isSecondary) widthPct = 95;
      else widthPct = Math.max(78, Math.round(95 * Math.pow(0.9, Math.max(1, dist - 1)) * 10) / 10);

      let top;
      let cardH;
      if (isActive) {
        top = cursorY;
        cardH = Math.max(vis, 136);
      } else if (!isBelow) {
        // Above active: top edge sits at cursorY, body extends behind active card
        top = cursorY;
        cardH = Math.max(vis + 48, 86);
      } else {
        // Below active: bottom edge sits at cursorY + vis, top tucks behind cards above
        const bottomEdge = Math.min(stageH - pad, cursorY + vis);
        cardH = Math.max(vis + 46, 78);
        top = Math.max(pad, bottomEdge - cardH);
      }

      cards.push({
        top: Math.round(top),
        height: Math.round(cardH),
        widthPct,
        z: isActive ? 30 : Math.max(4, 24 - dist * 4),
        role: isActive ? 'active' : (isSecondary ? 'secondary' : 'peek'),
        belowPeek: isBelow,
      });
      cursorY += vis;
    }
    return cards;
  }

  function selectDeckCard(nextIdx) {
    const clamped = Math.max(0, Math.min(state.deck.count - 1, nextIdx));
    if (clamped !== state.deck.activeIdx) {
      state.deck.prevIdx = state.deck.activeIdx;
      state.deck.activeIdx = clamped;
    }
    renderDeck();
  }

  function renderDeck() {
    const stage = document.getElementById('deck-stage');
    const countPill = document.getElementById('deck-count-pill');
    const modeBadge = document.getElementById('deck-mode-badge');
    const status = document.getElementById('deck-status');
    const addBtn = document.getElementById('deck-add-btn');
    const removeBtn = document.getElementById('deck-remove-btn');
    if (!stage) return;

    const count = state.deck.count;
    if (state.deck.activeIdx >= count) state.deck.activeIdx = count - 1;
    if (state.deck.prevIdx >= count || state.deck.prevIdx === state.deck.activeIdx) {
      state.deck.prevIdx = state.deck.activeIdx > 0 ? state.deck.activeIdx - 1 : (count > 1 ? 1 : 0);
    }

    const stageH = stage.clientHeight || 332;
    const boxes = computeDeckLayout(count, state.deck.activeIdx, state.deck.prevIdx, stageH);

    stage.innerHTML = '';
    for (let i = 0; i < count; i++) {
      const win = DECK_WINDOWS[i];
      const box = boxes[i];
      const card = document.createElement('button');
      card.type = 'button';
      card.className = 'deck-card';
      if (box.role === 'active') card.classList.add('is-active');
      if (box.role === 'secondary') card.classList.add('is-secondary');
      if (box.belowPeek) card.classList.add('is-below-peek');
      card.style.top = `${box.top}px`;
      card.style.height = `${box.height}px`;
      card.style.width = `calc(${box.widthPct}% - 24px)`;
      card.style.transform = 'translateX(-50%)';
      card.style.zIndex = String(box.z);
      card.setAttribute('aria-pressed', box.role === 'active' ? 'true' : 'false');

      let pillClass = 'deck-pill-peek';
      let pillText = t('p2.pillPeek');
      if (box.role === 'active') {
        pillClass = 'deck-pill-active';
        pillText = count >= 3 ? `${t('p2.pillActive')} · 61.8%` : t('p2.pillActive');
      } else if (box.role === 'secondary') {
        pillClass = 'deck-pill-prev';
        pillText = t('p2.pillPrev');
      } else if (box.role === 'split') {
        pillClass = 'deck-pill-prev';
        pillText = t('p2.pillSplit');
      }

      const showBody = box.role === 'active' || count <= 2;
      card.innerHTML = `
        <div class="deck-card-head">
          <span class="deck-card-title">
            <span class="win-chip" style="background: ${win.color};">${win.chip}</span>
            <span>#${win.id} · ${win.title}</span>
          </span>
          <span class="deck-pill ${pillClass}">${pillText}</span>
        </div>
        ${showBody ? `<div class="deck-card-body"><div>${win.sub}</div><div style="color: var(--text-2); margin-top: 3px;">${win.detail}</div></div>` : ''}
        ${box.role === 'active' ? `<div class="deck-card-foot"><span>width: ${box.widthPct}%</span><span>z-index: front</span></div>` : ''}
      `;

      card.addEventListener('click', () => selectDeckCard(i));
      stage.appendChild(card);
    }

    if (countPill) {
      countPill.textContent = count === 1 ? t('p2.windowSingle') : t('p2.windowsCount', { n: count });
    }
    if (addBtn) addBtn.disabled = count >= DECK_WINDOWS.length;
    if (removeBtn) removeBtn.disabled = count <= 1;

    const isFan = count >= 3;
    if (modeBadge) {
      modeBadge.classList.toggle('is-fan', isFan);
      modeBadge.classList.toggle('is-split', !isFan);
      modeBadge.textContent = count === 1 ? t('p2.badgeSingle') : (count === 2 ? t('p2.badgeSplit') : t('p2.badgeFan'));
    }

    const rActive = document.getElementById('ratio-active-val');
    const rPrev = document.getElementById('ratio-prev-val');
    const rOthers = document.getElementById('ratio-others-val');
    const bActive = document.getElementById('ratio-active-bar');
    const bPrev = document.getElementById('ratio-prev-bar');
    const bOthers = document.getElementById('ratio-others-bar');

    const aPct = count === 1 ? 100 : (count === 2 ? 50 : 61.8);
    const pPct = count === 1 ? 0 : (count === 2 ? 50 : 19.1);
    const oPct = count >= 3 ? 19.1 : 0;

    if (rActive) rActive.textContent = `${aPct}%`;
    if (rPrev) rPrev.textContent = `${pPct}%`;
    if (rOthers) rOthers.textContent = `${oPct}%`;
    if (bActive) bActive.style.width = `${aPct}%`;
    if (bPrev) bPrev.style.width = `${pPct}%`;
    if (bOthers) bOthers.style.width = `${oPct}%`;

    if (status) {
      const activeWin = DECK_WINDOWS[state.deck.activeIdx];
      status.textContent = isFan
        ? t('p2.statusFan', { idx: activeWin.id, title: activeWin.title, prev: DECK_WINDOWS[state.deck.prevIdx].id })
        : t('p2.statusSplit', { n: count, idx: activeWin.id, title: activeWin.title });
    }
  }

  function initDeck() {
    const addBtn = document.getElementById('deck-add-btn');
    const removeBtn = document.getElementById('deck-remove-btn');
    const prevBtn = document.getElementById('deck-prev-btn');
    const nextBtn = document.getElementById('deck-next-btn');
    const stage = document.getElementById('deck-stage');

    if (addBtn) addBtn.addEventListener('click', () => {
      if (state.deck.count < DECK_WINDOWS.length) {
        state.deck.count += 1;
        selectDeckCard(state.deck.count - 1);
      }
    });
    if (removeBtn) removeBtn.addEventListener('click', () => {
      if (state.deck.count > 1) {
        state.deck.count -= 1;
        renderDeck();
      }
    });
    if (prevBtn) prevBtn.addEventListener('click', () => {
      selectDeckCard((state.deck.activeIdx - 1 + state.deck.count) % state.deck.count);
    });
    if (nextBtn) nextBtn.addEventListener('click', () => {
      selectDeckCard((state.deck.activeIdx + 1) % state.deck.count);
    });

    if (stage) {
      stage.addEventListener('keydown', (e) => {
        if (e.key === 'j' || e.key === 'J' || e.key === 'ArrowDown') {
          e.preventDefault();
          selectDeckCard((state.deck.activeIdx + 1) % state.deck.count);
        } else if (e.key === 'k' || e.key === 'K' || e.key === 'ArrowUp') {
          e.preventDefault();
          selectDeckCard((state.deck.activeIdx - 1 + state.deck.count) % state.deck.count);
        }
      });
    }
  }

  // ---- PILLAR 3: 2D MULTI-MONITOR KARTA WORKSPACES + HUD & OVERVIEW ----
  function getKartaName(cell) {
    return state.lang === 'zh' ? cell.nameZh : cell.nameEn;
  }

  function flashKartaHud(subtitle) {
    const toast = document.getElementById('karta-hud-toast');
    const titleEl = document.getElementById('karta-hud-title');
    const subEl = document.getElementById('karta-hud-sub');
    if (!toast || !titleEl || !subEl) return;

    titleEl.textContent = t('p3.hudTitle');
    subEl.textContent = subtitle;
    toast.classList.add('is-visible');

    if (state.karta.hudTimer) window.clearTimeout(state.karta.hudTimer);
    state.karta.hudTimer = window.setTimeout(() => {
      toast.classList.remove('is-visible');
    }, 1500);
  }

  function renderKarta2D(showHud, extraNote) {
    const board = document.getElementById('karta-grid-board');
    const preview = document.getElementById('karta-monitors-preview');
    const tilesL = document.getElementById('karta-tiles-l');
    const tilesP = document.getElementById('karta-tiles-p');
    const labelL = document.getElementById('karta-l-ws');
    const labelP = document.getElementById('karta-p-ws');
    const screenL = document.getElementById('karta-screen-l');
    const screenP = document.getElementById('karta-screen-p');
    const status = document.getElementById('karta-status');
    const overviewBtn = document.getElementById('karta-overview-btn');
    const cancelBtn = document.getElementById('karta-cancel-btn');
    const overviewBar = document.getElementById('overview-bar');
    const overviewBarText = document.getElementById('overview-bar-text');
    if (!board || !tilesL || !tilesP) return;

    const current = KARTA_MAP_DATA[state.karta.row][state.karta.col];
    const currentName = getKartaName(current);

    if (labelL) labelL.textContent = currentName;
    if (labelP) labelP.textContent = currentName;

    tilesL.innerHTML = current.tilesL.map((tile) =>
      `<div class="karta-tile" style="background: ${tile.bg};"><div>${tile.title}</div><span>${tile.sub}</span></div>`
    ).join('');
    tilesP.innerHTML = current.tilesP.map((tile) =>
      `<div class="karta-tile" style="background: ${tile.bg};"><div>${tile.title}</div><span>${tile.sub}</span></div>`
    ).join('');

    if (preview) preview.classList.toggle('is-overview', state.karta.overview);
    if (screenL) screenL.classList.toggle('is-mon-focus', state.karta.minimapMon === 'DP-2');
    if (screenP) screenP.classList.toggle('is-mon-focus', state.karta.minimapMon === 'DP-3');

    if (overviewBtn) {
      const span = overviewBtn.querySelector('[data-i18n]');
      if (span) span.textContent = state.karta.overview ? t('p3.accept') : t('p3.overview');
    }
    if (cancelBtn) cancelBtn.classList.toggle('is-hidden', !state.karta.overview);
    if (overviewBar) overviewBar.classList.toggle('is-hidden', !state.karta.overview);
    if (overviewBarText && state.karta.overview) {
      overviewBarText.textContent = t('p3.overviewBar', { mon: state.karta.minimapMon, name: currentName });
    }

    board.innerHTML = '';
    KARTA_MAP_DATA.forEach((rowCells, rIdx) => {
      const rowEl = document.createElement('div');
      rowEl.className = 'karta-grid-row';
      rowEl.setAttribute('role', 'row');

      const rLbl = document.createElement('div');
      rLbl.className = 'karta-row-label';
      rLbl.textContent = `R${rIdx + 1}`;
      rowEl.appendChild(rLbl);

      rowCells.forEach((cell, cIdx) => {
        const btn = document.createElement('button');
        btn.type = 'button';
        btn.className = 'karta-cell';
        if (cell.temp) btn.classList.add('is-temp');
        if (cIdx === state.karta.col) btn.classList.add('is-spine');
        if (rIdx === state.karta.row && cIdx === state.karta.col) btn.classList.add('is-active');
        btn.setAttribute('aria-pressed', (rIdx === state.karta.row && cIdx === state.karta.col) ? 'true' : 'false');

        const cellName = getKartaName(cell);
        btn.innerHTML = `
          <div class="karta-cell-top">
            <span>${cellName}</span>
            ${cIdx === state.karta.col ? '<span style="color: var(--teal); font-size: 0.62rem;">│</span>' : ''}
          </div>
          <div class="karta-cell-thumbs">
            <span style="background: ${cell.colorL};"></span>
            <span style="background: ${cell.colorP};"></span>
          </div>
        `;
        btn.addEventListener('click', () => moveKartaTo(rIdx, cIdx));
        rowEl.appendChild(btn);
      });

      board.appendChild(rowEl);
    });

    if (status) {
      status.textContent = current.temp
        ? t('p3.statusTemp')
        : t('p3.statusActive', { r: state.karta.row + 1, c: state.karta.col + 1, name: currentName });
    }

    if (showHud && !state.karta.overview) {
      const hudMsg = extraNote ? `${currentName} · ${extraNote}` : `${currentName} · DP-2 + DP-3`;
      flashKartaHud(hudMsg);
    }
  }

  function moveKartaTo(nextRow, nextCol) {
    const prevCell = KARTA_MAP_DATA[state.karta.row][state.karta.col];
    const r = Math.max(0, Math.min(KARTA_MAP_DATA.length - 1, nextRow));
    const c = Math.max(0, Math.min(KARTA_MAP_DATA[r].length - 1, nextCol));
    if (r === state.karta.row && c === state.karta.col) return;

    const recycledNote = prevCell.temp ? t('p3.hudRecycled') : '';
    state.karta.row = r;
    state.karta.col = c;
    renderKarta2D(true, recycledNote);
  }

  function initKarta2D() {
    document.querySelectorAll('[data-karta-dir]').forEach((btn) => {
      btn.addEventListener('click', () => {
        const dir = btn.getAttribute('data-karta-dir');
        if (dir === 'l') moveKartaTo(state.karta.row, state.karta.col - 1);
        if (dir === 'r') moveKartaTo(state.karta.row, state.karta.col + 1);
        if (dir === 'u') moveKartaTo(state.karta.row - 1, state.karta.col);
        if (dir === 'd') moveKartaTo(state.karta.row + 1, state.karta.col);
      });
    });

    const overviewBtn = document.getElementById('karta-overview-btn');
    const cancelBtn = document.getElementById('karta-cancel-btn');
    const hopBtn = document.getElementById('overview-hop-mon');

    if (overviewBtn) overviewBtn.addEventListener('click', () => {
      if (!state.karta.overview) {
        state.karta.savedRow = state.karta.row;
        state.karta.savedCol = state.karta.col;
        state.karta.overview = true;
        renderKarta2D(false);
      } else {
        state.karta.overview = false;
        renderKarta2D(true);
      }
    });

    if (cancelBtn) cancelBtn.addEventListener('click', () => {
      state.karta.row = state.karta.savedRow;
      state.karta.col = state.karta.savedCol;
      state.karta.overview = false;
      renderKarta2D(false);
    });

    if (hopBtn) hopBtn.addEventListener('click', () => {
      state.karta.minimapMon = state.karta.minimapMon === 'DP-2' ? 'DP-3' : 'DP-2';
      renderKarta2D(false);
    });
  }

  // ---- PILLAR 4: CROSS-REBOOT SESSION RESTORE FLOW ----
  function renderSessionStage() {
    const stages = SESSION_STAGES[state.lang] || SESSION_STAGES.en;
    const stage = stages[state.session.step] || stages[0];

    const badgeEl = document.getElementById('session-stage-badge');
    const descEl = document.getElementById('session-stage-desc');
    const slotsEl = document.getElementById('session-slots');
    const termEl = document.getElementById('session-terminal');
    const counterEl = document.getElementById('session-step-counter');
    const playBtn = document.getElementById('session-play-btn');

    if (badgeEl) badgeEl.textContent = stage.badge;
    if (descEl) descEl.textContent = stage.desc;
    if (termEl) termEl.textContent = stage.log;
    if (counterEl) counterEl.textContent = t('p4.stepCounter', { n: state.session.step + 1 });

    if (slotsEl) {
      slotsEl.innerHTML = stage.slots.map((s) =>
        `<div class="session-slot ${s.tone}"><strong>${s.title}</strong><span>${s.body}</span></div>`
      ).join('');
    }

    document.querySelectorAll('.session-step-btn').forEach((btn) => {
      const idx = Number(btn.getAttribute('data-step'));
      const active = idx === state.session.step;
      btn.classList.toggle('is-active', active);
      btn.classList.toggle('is-done', idx < state.session.step);
      btn.setAttribute('aria-selected', active ? 'true' : 'false');
    });

    if (playBtn) {
      playBtn.textContent = state.session.playTimer ? t('p4.pause') : t('p4.play');
    }
  }

  function stopSessionAutoplay() {
    if (state.session.playTimer) {
      window.clearInterval(state.session.playTimer);
      state.session.playTimer = null;
    }
  }

  function initSessionFlow() {
    const playBtn = document.getElementById('session-play-btn');
    const nextBtn = document.getElementById('session-next-btn');

    document.querySelectorAll('.session-step-btn').forEach((btn) => {
      btn.addEventListener('click', () => {
        stopSessionAutoplay();
        state.session.step = Number(btn.getAttribute('data-step')) || 0;
        renderSessionStage();
      });
    });

    if (nextBtn) nextBtn.addEventListener('click', () => {
      stopSessionAutoplay();
      state.session.step = (state.session.step + 1) % 5;
      renderSessionStage();
    });

    if (playBtn) playBtn.addEventListener('click', () => {
      if (state.session.playTimer) {
        stopSessionAutoplay();
        renderSessionStage();
        return;
      }
      if (state.session.step === 4) {
        state.session.step = 0;
        renderSessionStage();
      }
      state.session.playTimer = window.setInterval(() => {
        if (state.session.step < 4) {
          state.session.step += 1;
          renderSessionStage();
        } else {
          stopSessionAutoplay();
          renderSessionStage();
        }
      }, 2400);
      renderSessionStage();
    });
  }

  // ---- INSTALL TABS & COPY BUTTONS ----
  function selectInstallTab(tabKey) {
    const tabs = Array.from(document.querySelectorAll('.install-tab'));
    tabs.forEach((tab) => {
      const key = tab.getAttribute('data-tab');
      const active = key === tabKey;
      tab.classList.toggle('is-active', active);
      tab.setAttribute('aria-selected', active ? 'true' : 'false');
      const panelId = tab.getAttribute('aria-controls');
      const panel = panelId ? document.getElementById(panelId) : null;
      if (panel) panel.classList.toggle('is-hidden', !active);
    });
  }

  function copyText(text) {
    if (navigator.clipboard && window.isSecureContext) {
      return navigator.clipboard.writeText(text);
    }
    return new Promise((resolve, reject) => {
      const ta = document.createElement('textarea');
      ta.value = text;
      ta.setAttribute('readonly', '');
      ta.style.position = 'fixed';
      ta.style.opacity = '0';
      document.body.appendChild(ta);
      ta.select();
      try {
        document.execCommand('copy');
        resolve();
      } catch (err) {
        reject(err);
      } finally {
        document.body.removeChild(ta);
      }
    });
  }

  function initInstallTabsAndCopy() {
    const tabs = Array.from(document.querySelectorAll('.install-tab'));
    tabs.forEach((tab, idx) => {
      tab.addEventListener('click', () => {
        selectInstallTab(tab.getAttribute('data-tab'));
      });
      tab.addEventListener('keydown', (e) => {
        let next = null;
        if (e.key === 'ArrowRight') next = (idx + 1) % tabs.length;
        if (e.key === 'ArrowLeft') next = (idx - 1 + tabs.length) % tabs.length;
        if (e.key === 'Home') next = 0;
        if (e.key === 'End') next = tabs.length - 1;
        if (next !== null) {
          e.preventDefault();
          tabs[next].focus();
          selectInstallTab(tabs[next].getAttribute('data-tab'));
        }
      });
    });

    document.querySelectorAll('[data-select-tab]').forEach((link) => {
      link.addEventListener('click', () => {
        const target = link.getAttribute('data-select-tab');
        if (target) selectInstallTab(target);
      });
    });

    document.querySelectorAll('[data-copy-target]').forEach((btn) => {
      btn.addEventListener('click', () => {
        const id = btn.getAttribute('data-copy-target');
        const pre = id ? document.getElementById(id) : null;
        if (!pre) return;
        const text = pre.textContent.trim();
        copyText(text).then(() => {
          btn.classList.add('is-copied');
          btn.textContent = t('common.copied');
          window.setTimeout(() => {
            btn.classList.remove('is-copied');
            btn.textContent = t('common.copy');
          }, 1600);
        }).catch(() => {});
      });
    });
  }

  // ---- KEYBIND ALGEBRA STYLE SWITCH (HJKL <-> ARROWS) ----
  function renderKeybindStyle() {
    const caps = document.getElementById('upper-row-caps');
    const thUpper = document.getElementById('th-upper');
    const btnHjkl = document.getElementById('nav-style-hjkl');
    const btnArrows = document.getElementById('nav-style-arrows');
    if (!caps || !thUpper || !btnHjkl || !btnArrows) return;

    const isArrows = state.navStyle === 'arrows';
    const keys = isArrows ? ['←', '↓', '↑', '→'] : ['H', 'J', 'K', 'L'];
    caps.innerHTML = keys.map((k) => `<span class="kbd kbd-super">${k}</span>`).join('');
    thUpper.textContent = isArrows ? t('keys.colUpperArrows') : t('keys.colUpper');

    btnHjkl.classList.toggle('is-active', !isArrows);
    btnArrows.classList.toggle('is-active', isArrows);
    btnHjkl.setAttribute('aria-pressed', !isArrows ? 'true' : 'false');
    btnArrows.setAttribute('aria-pressed', isArrows ? 'true' : 'false');
  }

  function initKeybindStyle() {
    const btnHjkl = document.getElementById('nav-style-hjkl');
    const btnArrows = document.getElementById('nav-style-arrows');
    if (btnHjkl) btnHjkl.addEventListener('click', () => {
      state.navStyle = 'hjkl';
      renderKeybindStyle();
    });
    if (btnArrows) btnArrows.addEventListener('click', () => {
      state.navStyle = 'arrows';
      renderKeybindStyle();
    });
  }

  // ---- BOOTSTRAP ----
  function init() {
    state.lang = detectInitialLang();
    document.querySelectorAll('.lang-btn').forEach((btn) => {
      btn.addEventListener('click', () => setLang(btn.getAttribute('data-lang')));
    });

    initShowcasePlayer();
    initLanes();
    initDeck();
    initKarta2D();
    initSessionFlow();
    initInstallTabsAndCopy();
    initKeybindStyle();

    applyI18n();
  }

  if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', init);
  } else {
    init();
  }
})();
