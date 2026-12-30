<div align="center">

# Karta

**面向 Hyprland 的滚动轨道、卡片堆叠、多屏二维工作区布局与跨重启会话恢复插件。**

横竖屏自动滚动轨道 · 3 窗以上折扇卡片栈 · 多屏联动二维地图与实时 HUD · 跨内核升级重启完整会话恢复。

[English](README.md) · **简体中文**

[展示官网](https://86kkd.github.io/Karta/) · [30 秒零侵入体验](#30-秒零侵入体验不改本机配置) · [四大核心能力](#30-秒看懂-karta-的四大核心能力) · [跨重启会话恢复](#跨重启会话保存与恢复karta-session) · [5 分钟快速上手](#5-分钟快速上手) · [上手前 2 分钟](#上手前-2-分钟演练) · [完整使用指南](docs/user-guide-cn.md)

<br>

<img src="videos/karta-showcase.gif" alt="Karta 双屏新手演示" width="100%">

<sub>横屏（<code>auto row</code>）+ 竖屏（<code>auto col</code>）双屏 6 步新手演示：自动方向滚动轨道、3 窗以上重叠卡片栈、原地交换与栈展开、跨屏直达搬窗、二维多屏 Karta 工作区与居中实时缩略图 HUD、交互式 Overview 与跟随焦点的紧凑小地图。高清 1080p60 完整录像：<a href="videos/karta-showcase.mp4"><code>videos/karta-showcase.mp4</code></a> · 交互式展示官网：<a href="https://86kkd.github.io/Karta/"><code>86kkd.github.io/Karta</code></a>。</sub>

</div>

---

## 30 秒零侵入体验（不改本机配置）

无需修改 `~/.config/hypr/`，按你的环境任选一种方式立刻体验：

| 适用人群 | 体验方式 | 实际效果 |
| --- | --- | --- |
| **已在用 Hyprland 0.57+** | `./scripts/karta-try` | 在独立临时目录中启动隔离的嵌套 Hyprland 沙盒（退出自动清理），自带**零快捷键冲突的交互命令台**（`1`–`5` / `h j k l` / `:` 命令）与 `./scripts/karta-try ctl <cmd>` 远程控制。 |
| **Nix / NixOS 用户** | `nix run github:86kkd/Karta#try` | 直接通过 Flake 运行同一套零侵入嵌套沙盒，已预装绑定好 `karta.so`。 |
| **暂未安装 Hyprland / 虚拟机 / U 盘** | **Karta Live Showcase ISO** | 从 [GitHub Releases](https://github.com/86kkd/Karta/releases) 下载 `karta-live-showcase-*-x86_64.iso`，直接在 QEMU/KVM、VirtualBox/VMware 或 Ventoy 启动盘中开机即玩（不写硬盘）。 |

**零快捷键冲突体验与常用 `karta-try` 参数**（终端交互命令台全部使用无修饰键单键与 `:` 命令，彻底避开宿主机快捷键拦截；嵌套窗口内的 `Ctrl + Alt` 快捷键也保留为可选兜底）：

```sh
./scripts/karta-try                    # 交互命令台（1-5 一键演示 / a 自动播放 / h j k l 自由试玩 / : 命令）
./scripts/karta-try --monitors dual    # 横屏（auto row）+ 竖屏（auto col）双屏沙盒
./scripts/karta-try --no-cli           # 经典嵌套窗口焦点模式（可配 --mod ALT / --nav arrows）
./scripts/karta-try ctl step 2         # 在任意终端用命令驱动运行中的沙盒（ctl help / status / focus / quit）
```

虚拟机与 Ventoy U 盘启动指南（含双屏 QEMU 测试命令）见 [`iso/README.md`](iso/README.md)。如果只想在浏览器里先看看交互演示，请访问 **[https://86kkd.github.io/Karta/](https://86kkd.github.io/Karta/)**。

---

## 30 秒看懂 Karta 的四大核心能力

传统平铺窗口管理器（如 dwindle / master）打开越多窗口，每个窗口就越挤越小。**Karta**（灵感来自 PaperWM 等滚动式布局，基于 [hyprscroller](https://github.com/dawsers/hyprscroller) 演化而来）以**三层直观桌面结构**搭配**跨重启会话持久化**解决多窗口与多屏痛点：

```text
┌─────────────────────────────────────────────────────────────────────────┐
│  第 3 层：二维 Karta 工作区（整套桌面 —— 所有显示器同步联动切换）          │
│                                                                         │
│   第 1 行：[ Karta 1：写代码 ] ◄──► [ Karta 2：跑测试 ] ◄──► [ + 新建 ]  │
│                    ▲                                                    │
│                    ▼                                                    │
│   第 2 行：[ Karta 3：运维   ] ◄──► [ + 新建 ]                           │
└───────────────────────────────┬─────────────────────────────────────────┘
                                │ 每个 Karta 为每台显示器绑定一条独立轨道
              ┌─────────────────┴─────────────────┐
              ▼                                   ▼
┌───────────────────────────────┐   ┌──────────────────────────┐
│ 第 2 层：滚动轨道（Lane）      │   │ 竖屏显示器               │
│ 横屏 → 自动横向 ROW (◄ ── ►)  │   │ 自动纵向 COL (▲ / ▼)     │
│                               │   │                          │
│ ┌──────────┐  ┌──────────┐ ┌──│   │ ┌──────────────────────┐ │
│ │ 栈 1     │  │ 栈 2     │ │栈│   │ │ 栈 1（文档）          │ │
│ │ ┌──────┐ │  │ （单窗口）│ │3 │   │ ├──────────────────────┤ │
│ │ │卡片 1│ │  │          │ │  │   │ │ 栈 2（日志）          │ │
│ │ ├──────┤ │  │          │ │  │   │ └──────────────────────┘ │
│ │ │ 当前 │ │  │          │ │  │   │         ▲ / ▼            │
│ │ │卡片 2│ │  │          │ │  │   └──────────────────────────┘
│ │ ├──────┤ │  │          │ │  │
│ │ │卡片 3│ │  │          │ │  │   第 1 层：窗口栈（Stack）
│ │ └──────┘ │  └──────────┘ └──│   • 1–2 个窗口 → 常规均分
│ └──────────┘                  │   • 3+ 个窗口  → 折扇重叠卡片
└───────────────────────────────┘
```

| 核心能力 | 大白话解释 |
| --- | --- |
| **1. 横竖屏自动滚动轨道（`row` / `col`）** | 新窗口按舒适尺寸（默认同屏 2 个栈）排在当前窗口旁边，不再越开越小。**横屏自动横向滚动（`row`），竖屏自动纵向滚动（`col`）。** |
| **2. 3 窗以上自动折扇卡片栈** | 把相关窗口合并进同一个栈。**达到 3 个及以上窗口时自动展开为重叠卡片**：焦点窗口居中突出（占 **61.8%**），其余卡片露出**边缘标题标签**与景深缩放。 |
| **3. 二维多屏同步工作区 + 实时 HUD 与 Overview 小地图** | 一个 **Karta** 将所有显示器的工作区打包成整套桌面并按二维横行排布，**所有显示器同步联动切换**并弹出居中实时缩略图 **Karta Map HUD**；一键进入只读 **Interactive Overview**，多屏同步展示随焦点动态显隐的小地图。 |
| **4. 跨重启会话保存与恢复（`karta-session`）** | 专为滚动更新的 Arch / Hyprland 打造：按显示器连接器名防错屏重建二维 Karta 与卡片栈，按标题自动归位 Firefox 多窗口，并还原终端 `cwd` 与 AI 编程 CLI（`agy` / `codex` / `claude` / `pi`）会话。 |

---

## 跨重启会话保存与恢复（`karta-session`）

Arch Linux 与 Hyprland 滚动升级内核后必须重启 —— 而 Linux 休眠无法跨越内核版本，CRIU 也无法恢复 Wayland/DRM/Vulkan 句柄。**`karta-session`** 通过 Karta C++ 插件层（`hl.plugin.karta.export_session` / `begin_session_restore`）与零第三方依赖的 Python 伴生工具（`scripts/karta-session`）协同，让整套桌面在重启后近乎无感续接：

- **按连接器名重映射显示器：** 以 `DP-2`、`DP-3` 等物理连接器名对齐多屏 Karta 成员，即使内核升级后 DRM `monitorId` 顺序反转也不会错屏。
- **完整还原布局与折扇卡片栈：** 精确重建 `Lane → Stack → 窗口` 顺序、3+ 窗重叠卡片栈、栈宽、fullsize 展开态、浮动/special 窗口与命名书签，恢复期间自动暂停空页回收。
- **Firefox 等单进程多窗标题重排：** 单实例启动浏览器（配合 Firefox「打开先前的窗口和标签页」），待各窗口页面标题加载完成后，自动将其移动/互换回原本所属的 Karta 工作区与卡片栈。
- **终端目录与 AI 编程 CLI 续接：** 扫描 `/proc` 还原真实 shell `cwd`（默认不盲目重跑未知命令，防误触发破坏性操作），并自动续接 **`agy`**、**`codex`**（保留精确线程 UUID 并内置冷启动重试）、**`claude`**、**`pi`**，以及 KiCad 项目与 WPS 最近文档。
- **防覆盖保护与原生告警：** 内置 5 分钟定时自动快照 + 关机前钩子，带空桌面/缩水防覆盖保护、历史备份轮转、`restore-failures.log` 诊断日志与 Hyprland 原生通知（`hyprctl notify`）。

### 30 秒启用与内核升级重启流程

```sh
# 安装 CLI（~/.local/bin/karta-session）、5 分钟定时自动快照与关机前钩子
# （通过下方 AUR `hyprland-karta-git` 或 Nix `homeManagerModules.default` 安装时已自动打包内置）
./examples/session/install-session-hooks.sh

# Arch 升级内核后的推荐重启方式（先落盘快照，确认成功后再重启）：
karta-session reboot
```

如需登录后自动弹窗询问恢复（支持 `notify-send` / `rofi` / `fuzzel` / `yad`）及 `Super + Ctrl + S / R` 快捷键，可在 `hyprland.lua` 中加载 [`examples/session/karta-session.lua`](examples/session/karta-session.lua)（若只需快捷键，在 `examples/karta-preset.lua` 中设置 `enable_session_binds = true` 即可）。

完整原理、命令清单与 Firefox 多窗口配置建议见 [**跨重启会话恢复指南**](docs/session-restore-cn.md)（[English Guide](docs/session-restore.md)）。

---

## 兼容性与名称说明

- **目标版本：** **Hyprland 0.57+（Lua 配置：`hyprland.lua`、`hl.plugin.karta.*`）**，已在 Arch Linux Hyprland 0.57.2 下验证。
- Hyprland 插件依赖合成器内部 ABI，升级 Hyprland 后请重新编译插件（`hyprpm update`、重编 AUR 包或更新 Nix Flake 输入）。
- 本版本不使用旧式 `.conf` 或 `karta:movefocus` 字符串 dispatcher，统一在 Lua 中调用 `hl.plugin.karta.*`。

| 使用位置 | 名称 |
| --- | --- |
| `hyprpm` 插件名 | `karta` |
| 动态库文件名 | `karta.so` |
| Hyprland 布局名（`general.layout`） | `karta` |
| Lua 函数命名空间 | `hl.plugin.karta.*` |
| 插件配置项前缀 | `plugin:karta:*` |

---

## 5 分钟快速上手

> **正在从旧版 `hyprscroller` 或手动加载 `.so` 迁移？** 请先阅读
> [迁移说明](docs/user-guide-cn.md#迁移旧安装)。

### 第 1 步 — 安装 Karta

按你的发行版与习惯任选一种安装渠道：

#### 渠道 1 — `hyprpm`（上游 Hyprland 推荐）

在 Hyprland 会话中以普通用户身份运行（如提示 `sudo` 密码请按提示输入）：

```sh
hyprpm update
hyprpm add https://github.com/86kkd/karta.git && hyprpm enable karta
```

> **提示：** 首次运行 `hyprpm update` 时，`hyprpm` 会准备自己独立的 Hyprland 头文件缓存（即使系统已装开发头文件也可能拉取一次源码），耐心等待完成即可。

#### 渠道 2 — AUR（Arch Linux）

使用 AUR 助手安装 [`hyprland-karta-git`](packaging/aur/PKGBUILD)：

```sh
yay -S hyprland-karta-git
# 或：paru -S hyprland-karta-git
```

会自动安装 `/usr/lib/hyprland/plugins/karta.so`、`/usr/bin/karta-session`、`/usr/bin/karta-try`、`/usr/share/karta/lua/` 下的 Lua 预设以及会话自动保存 systemd 用户单元。

#### 渠道 3 — Nix Flake 与 Home Manager

在 Flake 输入中添加 `github:86kkd/Karta`（`flake.nix`），并导入 `homeManagerModules.default`：

```nix
# flake.nix inputs:
karta.url = "github:86kkd/Karta";

# Home Manager 模块：
imports = [ inputs.karta.homeManagerModules.default ];
programs.karta = {
  enable = true;
  sessionRestore.enable = true;
};
```

完整 AUR、Nix Flake（`packages.<system>.karta`、`homeManagerModules.default`）与 `hyprpm.toml` ABI 固定说明见 [`packaging/README.md`](packaging/README.md)。

### 第 2 步 — 配置开机加载与默认布局

使用 **`hyprpm`** 安装时，将以下配置添加到 `~/.config/hypr/hyprland.lua`（请把 `layout = "karta"` 放在其他设置默认布局的模块之后）：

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
                column_default_width = "2", -- 同屏并排显示的栈数量（"1"–"8"）
                focus_wrap = 0,             -- 0 = 到边界停止/跨屏，1 = 循环回绕
                karta_map = 1,              -- 1 = 开启实时 Karta 地图 HUD 与小地图
            },
        },
    })
end
```

- **AUR（`hyprland-karta-git`）用户：** 将 `hyprpm reload -n` 替换为 `hl.exec_cmd("hyprctl plugin load /usr/lib/hyprland/plugins/karta.so")` 即可。
- **Nix Home Manager 用户：** `homeManagerModules.default` 会自动生成插件加载、`hyprland.lua` 与会话单元配置。

### 第 3 步 — 配置快捷键

Karta 推荐的键位遵循 **4 条非常简单的规律**，记住规律就不用死记硬背几十个组合键：

| 修饰键 | 统一含义 | 上排 `H / J / K / L`（当前 Karta 内部） | 下排 `N / M / , / .`（跨二维 Karta 空间） |
| --- | --- | --- | --- |
| **`Super`** | **移动焦点 / 导航** | 切换窗口焦点（`← ↓ ↑ →`） | 四方向切换二维 Karta 工作区（`← ↓ ↑ →`） |
| **`Super + Alt`** | **带着窗口一起走** | 搬动 / 合并 / 拆分窗口 | 带着当前窗口切到相邻 Karta |
| **`Super + Ctrl`** | **升级到显示器级别** | 切换物理显示器焦点（再加 `Alt` 直接跨屏搬窗） | — |
| **`Super + Shift`** | **原地交换** | 与相邻栈原地交换当前窗口 | — |

再加 2 个单键：**`Super + I`** = 打开/确认 Overview，**`Super + F`** = 展开/恢复当前栈。

以下三种 Lua 配置方式**任选其一**：

#### 方式 A — 3 行清爽预设（`examples/karta-preset.lua`，推荐）

零个人脚本依赖、可按需定制。将 [`examples/karta-preset.lua`](examples/karta-preset.lua) 复制到 `~/.config/hypr/lua/karta-preset.lua`（AUR 用户可直接加载 `/usr/share/karta/lua/karta-preset.lua`），在 `~/.config/hypr/hyprland.lua` 中调用 `.setup(...)`：

```lua
dofile(os.getenv("HOME") .. "/.config/hypr/lua/karta-preset.lua").setup({
    nav = "hjkl", -- 或 "arrows"；可选 enable_session_binds = true, layout_guard = true
})
```

`.setup()` 默认会一并写入 `general.layout = "karta"` 与 `plugin.karta.*` 配置，并启用数字直达（`Super + 1..0`）及 `Super + Tab` / 滚轮切页。

<details>
<summary>方式 B — 精简起步配置（直接复制进 <code>hyprland.lua</code>，无需额外文件）</summary>

复制即用，覆盖全部核心功能，与上方演示视频快捷键完全一致*（习惯方向键的话，将 `H / J / K / L` 替换为 `LEFT / DOWN / UP / RIGHT` 即可）*：

```lua
-- 1. 窗口与显示器控制：H / J / K / L（左 / 下 / 上 / 右）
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

-- 2. 二维 Karta 工作区控制：N / M / 逗号 / 句号（左 / 下 / 上 / 右）
for _, spec in ipairs({
    { "N", "l" }, { "M", "d" }, { "comma", "u" }, { "period", "r" },
}) do
    local key, dir = spec[1], spec[2]
    hl.bind("SUPER + " .. key, function() hl.plugin.karta.switch_workspace(dir) end)
    hl.bind("SUPER + ALT + " .. key, function() hl.plugin.karta.move_window_to_workspace(dir) end)
end

-- 3. Overview 与栈展开
hl.bind("SUPER + I", function() hl.plugin.karta.toggle_overview() end)
hl.bind("SUPER + ESCAPE", function() hl.plugin.karta.cancel_overview() end)
hl.bind("SUPER + F", function() hl.plugin.karta.toggle_fullscreen() end)
```

</details>

#### 方式 C — 进阶多布局切换模块（`examples/karta-layout.lua`）

如果你经常在 `karta`、`master`、`dwindle` 之间切换（例如搭配 [`examples/ChangeLayout.sh`](examples/ChangeLayout.sh)），并希望切出 Karta 时自动恢复原生快捷键，可将 [`examples/karta-layout.lua`](examples/karta-layout.lua) 复制到 `~/.config/hypr/lua/karta-layout.lua` 并在普通快捷键模块**之后**加载：

```lua
dofile(os.getenv("HOME") .. "/.config/hypr/lua/karta-layout.lua")
```

使用前建议先看一眼[完整使用指南中的键位说明](docs/user-guide-cn.md#2-键位体系与现成配置模块)，确认切出 Karta 时的默认恢复项是否符合你的本机配置。

### 第 4 步 — 验证安装结果

```sh
hyprpm list
hyprctl plugin list
hyprctl getoption general:layout
```

确认 `hyprctl plugin list` 中显示 `Plugin karta`、当前布局为 `str: karta`（如通过 `hyprpm` 安装，确认 `hyprpm list` 中 `karta` 已启用）。

---

## 上手前 2 分钟演练

装好之后（或直接运行 `./scripts/karta-try` —— 在启动终端的交互命令台里按单键 `1`–`5`、`a` 或 `h/j/k/l` 即可零冲突控制，也可在任意终端执行 `./scripts/karta-try ctl <cmd>`），按顺序试一下这 6 个动作，立刻建立完整手感：

1. **打开 3–4 个窗口并滚动：** 连续开几个终端，按 `Super + H / L`（竖屏按 `Super + J / K`）。窗口始终保持舒适宽度并沿轨道平滑滚动。
2. **叠出你的第一副卡片栈：** 切到第 2 个窗口按 `Super + Alt + H`，它会并入第 1 个栈形成上下平分；再切到下一个窗口按 `Super + Alt + H` —— **第 3 个窗口加入后，整个栈自动变成折扇式重叠卡片**！按 `Super + J / K` 在卡片间切换。
3. **原地交换与栈展开：** 按 `Super + Shift + L` 与右侧栈原地互换窗口；按 `Super + F` 把当前栈撑满屏幕（仍然可以继续滚动！），再按一次 `Super + F` 恢复原宽。
4. **切到新的二维 Karta 工作区：** 按 `Super + .`（向右）或 `Super + M`（向下），所有显示器一起滑到新建的临时空白页（带 `*` 标记），屏幕中央会弹出 1.5 秒的**实时缩略图 Karta Map HUD**。打开一个窗口即可保留该页；空着离开则自动回收。
5. **用 Overview 全局预览：** 按 `Super + I` 打开 Overview，用 `Super + H / J / K / L` 选栈、用 `Super + N / M / , / .`（或直接鼠标点击小地图）预览其他工作区；再按 `Super + I`（或导航后松开 `Super`）直接跳转，按 `Super + Escape` 可无痕取消。
6. **拍摄一次会话快照：** 运行 `karta-session save && karta-session inspect`，查看已记录的二维 Karta、卡片栈与终端目录 —— 下次升级内核即可直接 `karta-session reboot`。

---

## 更新、管理与常见问题

更新插件前请先保存手头工作：替换布局插件会触发重新加载并可能重新排布当前窗口。

| 常见操作 | 命令 |
| --- | --- |
| 更新所有已注册 `hyprpm` 插件（升级 Hyprland 后也用此命令） | `hyprpm update` |
| 启用 / 禁用 Karta（`hyprpm`） | `hyprpm enable karta` / `hyprpm disable karta` |
| 在当前会话重新加载已启用插件 | `hyprpm reload -n` |
| 查看已安装插件 / 当前会话已加载插件 | `hyprpm list` / `hyprctl plugin list` |
| 升级 Hyprland 后重编 AUR 包 | `yay -S --rebuild hyprland-karta-git` |

> **`hyprpm`** 负责下载、编译和管理插件；**`hyprctl`** 负责控制正在运行的合成器。使用 `hyprpm` 安装后无需执行 `make install` 或手动 `hyprctl plugin load`。

<details>
<summary>新手常见问题与排错清单</summary>

- **为什么我新建的空白工作区切走之后不见了？**
  这是刻意设计的防杂乱机制：新建的空白 Karta 初始为临时页（地图上显示虚线与 `*`），只要在里面打开或移入任意窗口就会转正保留；如果保持空白就切走（或后续关闭了其中最后一个窗口并离开），Karta 会自动回收空页并紧凑排列剩余页面。
- **嵌套试玩时宿主机快捷键拦截怎么办？`./scripts/karta-try` 如何做到零冲突？**
  在嵌套 Hyprland 窗口中，外层桌面可能会抢占 `Super` 或 `Ctrl + Alt` 组合键。`./scripts/karta-try` 默认在启动终端提供**无修饰键的交互命令台**（单键 `1`–`5`、`a`、`h/j/k/l` 及 `:` 命令），也支持在任意 shell 运行 `./scripts/karta-try ctl <cmd>`；嵌套窗口内的 `Ctrl + Alt` 快捷键保留为可选兜底（可按需传 `--no-cli`、`--mod ALT` 或 `--mod SUPER`）。
- **如何让 Firefox 多个窗口在重启后精准回到各自的 Karta？**
  在 Firefox 的 **Settings → General → Startup** 勾选 **「Open previous windows and tabs / 打开先前的窗口和标签页」**（`browser.startup.page = 3`）。重启后 Firefox 会自动还原全部窗口和标签页，`karta-session` 则在页面标题加载完成后将它们自动重排归位。
- **为什么旧教程里的 `karta:movefocus` 不生效？**
  Hyprland 0.57+ 已全面使用 Lua 回调（`hl.plugin.karta.move_focus("r")`），不再使用字符串 dispatcher。
- **怎么调整同屏并排显示几个窗口？**
  在 `hyprland.lua` 中设置 `plugin.karta.column_default_width = "3"`（`"1"`–`"8"` 均可，或传给 `karta-preset.lua`），或在运行时调用 `hl.plugin.karta.set_window_size(3)`。
- **`hyprpm add` 报 `Headers missing`**
  在可交互终端里执行 `hyprpm update` 并完成 `sudo` 授权，让 `hyprpm` 生成自己的头文件缓存。
- **报 `Failed to write plugin state`**
  检查前一条权限或 `sudo` 报错，在可正常输密码的终端中重试。
- **已安装但未加载**
  检查 `hyprpm list`，执行 `hyprpm enable karta`，再用 `hyprctl plugin list` 验证。
- **仍然显示旧名 `hyprscroller`**
  请按[迁移说明](docs/user-guide-cn.md#迁移旧安装)清理旧记录，并将配置中的 `scroller` 全部替换为 `karta`。
- **版本或 ABI 不匹配**
  确保当前正在运行的 Hyprland 会话与系统已安装的 Hyprland 包版本一致，运行 `hyprpm update`（或重编 `hyprland-karta-git`）后重启会话。

</details>

---

## 深入阅读

完整 [**简体中文使用指南**](docs/user-guide-cn.md)（[English User Guide](docs/user-guide.md)）、[**跨重启会话恢复指南**](docs/session-restore-cn.md)（[English](docs/session-restore.md)）与 [**交互式展示官网**](https://86kkd.github.io/Karta/)：

- [核心概念与三层心智模型](docs/user-guide-cn.md#1-核心概念与心智模型)
- [键位体系与 `karta-layout.lua` 完整对照](docs/user-guide-cn.md#2-键位体系与现成配置模块)
- [自动横竖屏、尺寸控制、重叠卡片栈与栈展开](docs/user-guide-cn.md#3-滚动轨道尺寸控制卡片栈与栈展开)
- [搬动、合并、拆分、交换与跨屏/跨页搬窗的区别](docs/user-guide-cn.md#4-搬动合并拆分交换与跨屏搬运)
- [二维 Karta 工作区、行对齐主轴与空页自动回收](docs/user-guide-cn.md#5-二维-karta-工作区)
- [居中实时缩略图 HUD 与跟随焦点的 Overview 小地图](docs/user-guide-cn.md#6-实时-karta-地图-hud-与-overview-小地图)
- [交互式 Overview 与命名窗口书签（Marks）](docs/user-guide-cn.md#7-交互式-overview-与窗口书签marks)
- [完整 Lua API 与配置项速查表](docs/user-guide-cn.md#8-lua-api-与配置项速查)

---

## 本地构建与开发

基于系统已安装的 Hyprland 开发文件本地编译：

```sh
make release
# 输出：Release/karta.so
```

构建 Debug 版本并运行逻辑单元测试：

```sh
cmake -S . -B Debug -DCMAKE_BUILD_TYPE=Debug
cmake --build Debug -j
ctest --test-dir Debug --output-on-failure
```

开发调试请在[嵌套 Hyprland 会话](docs/hyprland-testing.md)中进行（或运行 `./scripts/karta-try --plugin Debug/karta.so`），切勿在正在运行的桌面会话中直接对已加载的 `.so` 执行 `make install`。

| 文档 / 资源 | 用途 |
| --- | --- |
| [交互式展示官网](https://86kkd.github.io/Karta/)（`site/`） | 四大核心能力交互预览与多渠道安装命令面板 |
| [跨重启会话恢复指南](docs/session-restore-cn.md) · [Session Restore](docs/session-restore.md) | 跨重启保存/恢复原理、配置与命令行手册 |
| [多渠道打包指南](packaging/README.md) | AUR（`hyprland-karta-git`）、Nix Flake / Home Manager 与 `hyprpm` ABI 固定 |
| [Live Showcase ISO 指南](iso/README.md) | `karta-live-showcase-*-x86_64.iso` 虚拟机 / Ventoy U 盘启动与本地构建 |
| [宣传视频与发布剧本](docs/promo-video-script.md) | 中英双语 35 秒短视频 / 2.5 分钟深度演示脚本与社区发布清单 |
| [中文架构说明](docs/architecture-cn.md) · [Architecture](docs/architecture.md) | 运行时链路、所有权与源码导览 |
| [Hyprland 测试说明](docs/hyprland-testing.md) | 嵌套会话与可复现回归脚本 |
| [快捷键设计说明](docs/keybinding-requirements.md) | 指法与修饰键代数设计原理 |
| [冒烟测试清单](docs/smoke-test-checklist.md) | 合成器级回归检查项 |
| [Feature / Debug 工作流](docs/feature-debug-workflow.md) | 排障与特性开发流程 |
| [提交规范](docs/commit-convention.md) | Commit 类型、作用域与验证记录 |

源码推荐阅读起点：[`src/plugin/entry.cpp`](src/plugin/entry.cpp) → [`src/plugin/dispatch/`](src/plugin/dispatch/) → [`src/layout/karta/`](src/layout/karta/)。

## 致谢与许可

Karta 基于 [dawsers/hyprscroller](https://github.com/dawsers/hyprscroller) 演化，灵感来源于 [PaperWM](https://github.com/paperwm/PaperWM)，并参考了 [hyprslidr](https://gitlab.com/magus/hyprslidr) 的部分思路。

基于 [MIT License](LICENSE) 开源。
