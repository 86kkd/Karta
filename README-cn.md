<div align="center">

# Karta

**面向 Hyprland 的滚动轨道、卡片堆叠与多屏二维工作区布局插件。**

让窗口沿无限轨道舒适排列，3 个以上窗口自动折扇式卡片堆叠，一键联动所有显示器在二维地图上切换整套桌面。

[English](README.md) · **简体中文**

[30 秒看懂原理](#30-秒看懂-karta-怎么工作) · [5 分钟快速上手](#5-分钟快速上手) · [上手前 2 分钟演练](#上手前-2-分钟演练) · [完整使用指南](docs/user-guide-cn.md) · [中文架构说明](docs/architecture-cn.md)

<br>

<img src="videos/karta-showcase.gif" alt="Karta 双屏新手演示" width="100%">

<sub>横屏（<code>auto row</code>）+ 竖屏（<code>auto col</code>）双屏 6 步新手演示：自动方向滚动轨道、3 窗以上重叠卡片栈、原地交换与栈展开、跨屏直达搬窗、二维多屏 Karta 工作区与居中实时缩略图 HUD、交互式 Overview 与跟随焦点的紧凑小地图。高清 1080p60 完整录像：<a href="videos/karta-showcase.mp4"><code>videos/karta-showcase.mp4</code></a>。</sub>

</div>

---

## 30 秒看懂 Karta 怎么工作

传统平铺窗口管理器（如 dwindle / master）打开越多窗口，每个窗口就越挤越小。**Karta**（灵感来自 PaperWM 等滚动式布局，基于 [hyprscroller](https://github.com/dawsers/hyprscroller) 演化而来）把整个桌面拆成**三层非常直观的结构**：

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

| 核心概念 | 大白话解释 |
| --- | --- |
| **滚动轨道（Lane）** | 新窗口会按舒适尺寸（默认同屏显示 2 个栈）排在当前窗口旁边，超出屏幕自然左右/上下滚动，不再越开越小。**横屏自动横向滚动（`row`），竖屏自动纵向滚动（`col`）。** |
| **卡片堆叠（Card Stack）** | 把相关窗口合并进同一个栈。1–2 个窗口正常均分；**一旦达到 3 个及以上窗口，自动展开为重叠卡片**：当前窗口居中突出（占 61.8%），其余卡片露出边缘与标题标签。 |
| **二维 Karta 工作区** | 一个 **Karta**（源自“地图/图卡”）把每台显示器的各一个工作区打包成整套桌面，并按二维横行排布：左右切同行、上下跨行，**所有显示器同步滑动切换**，屏幕中央自动弹出实时缩略图地图 HUD。 |
| **交互式 Overview** | 一键进入只读全局预览，不改变真实窗口大小；可用键盘或直接点击底部紧凑小地图浏览各个栈与工作区，确认即直达，取消即无痕返回。 |

---

## 兼容性与名称说明

- **目标版本：** **Hyprland 0.57（Lua 配置）**，本地 Release 构建与逻辑测试已在 Arch Linux Hyprland 0.57.2 下验证。
- Hyprland 插件依赖合成器内部 ABI，升级 Hyprland 后请使用 `hyprpm update` 重新编译插件。
- 本版本不再支持旧式 `karta:movefocus` 字符串 dispatcher，统一在 Lua 中调用 `hl.plugin.karta.*`。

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

### 第 1 步 — 通过 `hyprpm` 安装

在 Hyprland 会话中以普通用户身份运行（如提示验证 `sudo` 密码请按提示输入）：

```sh
hyprpm update
hyprpm add https://github.com/86kkd/karta.git
hyprpm enable karta
```

> **提示：** 首次运行 `hyprpm update` 时，`hyprpm` 会准备自己独立的 Hyprland 头文件缓存（即使系统已经装了开发头文件也可能自动拉取一次源码），耐心等待完成即可。

### 第 2 步 — 配置开机加载与默认布局

将以下配置添加到 `~/.config/hypr/hyprland.lua`（请把 `layout = "karta"` 放在其他设置默认布局的模块之后）：

```lua
hl.permission("/usr/(bin|local/bin)/hyprpm", "plugin", "allow")

hl.on("hyprland.start", function()
    hl.exec_cmd("hyprpm reload -n")
end)

hl.config({
    general = { layout = "karta" },
    plugin = {
        karta = {
            column_default_width = "2", -- 同屏并排显示的栈数量（"1"–"8"）
            focus_wrap = 0,             -- 0 = 到边界停止/跨屏，1 = 循环回绕
            karta_map = 1,              -- 1 = 开启实时 Karta 地图 HUD 与小地图
        },
    },
})
```

### 第 3 步 — 配置快捷键

Karta 推荐的键位遵循 **4 条非常简单的规律**，记住规律就不用死记硬背几十个组合键：

| 修饰键 | 统一含义 | 上排 `H / J / K / L`（当前 Karta 内部） | 下排 `N / M / , / .`（跨二维 Karta 空间） |
| --- | --- | --- | --- |
| **`Super`** | **移动焦点 / 导航** | 切换窗口焦点（`← ↓ ↑ →`） | 四方向切换二维 Karta 工作区（`← ↓ ↑ →`） |
| **`Super + Alt`** | **带着窗口一起走** | 搬动 / 合并 / 拆分窗口 | 带着当前窗口切到相邻 Karta |
| **`Super + Ctrl`** | **升级到显示器级别** | 切换物理显示器焦点（再加 `Alt` 直接跨屏搬窗） | — |
| **`Super + Shift`** | **原地交换** | 与相邻栈原地交换当前窗口 | — |

再加 2 个单键：**`Super + I`** = 打开/确认 Overview，**`Super + F`** = 展开/恢复当前栈。

下面两种配置方式**任选其一**即可：

#### 方式 A — 精简起步配置（直接复制到 `~/.config/hypr/hyprland.lua`）

复制即用，覆盖全部核心功能，且与上方演示视频中的快捷键完全一致：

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

*（如果习惯方向键，把上面的 `H / J / K / L` 替换成 `LEFT / DOWN / UP / RIGHT` 即可。）*

#### 方式 B — 完整布局模块（支持与 `master` / `dwindle` 无缝切换）

如果你希望同时拥有数字直达（`Super + 1..0`）、`Super + Tab` / 滚轮切页，以及切回 `master`/`dwindle` 布局时自动恢复原生快捷键，可以把 [`examples/karta-layout.lua`](examples/karta-layout.lua) 复制到 `~/.config/hypr/lua/karta-layout.lua`，并在普通快捷键模块**之后**加载：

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

确认 `hyprpm list` 中 `karta` 已启用、`hyprctl plugin list` 中显示 `Plugin karta`、且当前布局为 `karta` 即可。

---

## 上手前 2 分钟演练

装好之后，按顺序试一下这 5 个动作，立刻就能建立完整手感：

1. **打开 3–4 个窗口并滚动：** 连续开几个终端，按 `Super + H / L`（竖屏按 `Super + J / K`）。感受窗口始终保持舒适宽度、沿轨道平滑滚动。
2. **叠出你的第一副卡片栈：** 切到第 2 个窗口按 `Super + Alt + H`，它会并入第 1 个栈形成上下平分；再切到下一个窗口按 `Super + Alt + H` —— **第 3 个窗口加入后，整个栈自动变成折扇式重叠卡片**！按 `Super + J / K` 在卡片间切换。
3. **原地交换与栈展开：** 按 `Super + Shift + L` 与右侧栈原地互换窗口；按 `Super + F` 把当前栈撑满屏幕（仍然可以继续滚动！），再按一次 `Super + F` 恢复原宽。
4. **切到新的二维 Karta 工作区：** 按 `Super + .`（向右）或 `Super + M`（向下），所有显示器一起滑到新建的临时空白页（带 `*` 标记），屏幕中央会弹出 1.5 秒的**实时缩略图 Karta Map HUD**。打开一个窗口即可保留该页；如果空着离开（或关掉最后一个窗口后离开），Karta 会自动回收空页。
5. **用 Overview 全局预览：** 按 `Super + I` 打开 Overview，用 `Super + H / J / K / L` 选栈、用 `Super + N / M / , / .`（或直接鼠标点击底部小地图）预览其他工作区；再按 `Super + I`（或导航后松开 `Super`）直接跳转，按 `Super + Escape` 可无痕取消。

---

## 更新、管理与常见问题

更新插件前请先保存手头工作：替换布局插件会触发重新加载并可能重新排布当前窗口。

| 常见操作 | 命令 |
| --- | --- |
| 更新所有已注册插件（升级 Hyprland 后也用此命令） | `hyprpm update` |
| 启用 / 禁用 Karta | `hyprpm enable karta` / `hyprpm disable karta` |
| 在当前会话重新加载已启用插件 | `hyprpm reload -n` |
| 查看已安装插件 / 当前会话已加载插件 | `hyprpm list` / `hyprctl plugin list` |

> **`hyprpm`** 负责下载、编译和管理插件；**`hyprctl`** 负责控制正在运行的合成器。使用 `hyprpm` 安装后无需执行 `make install` 或手动 `hyprctl plugin load`。

<details>
<summary>新手常见问题与排错清单</summary>

- **为什么我新建的空白工作区切走之后不见了？**
  这是刻意设计的防杂乱机制：新建的空白 Karta 初始为临时页（地图上显示虚线与 `*`），只要在里面打开或移入任意窗口就会转正保留；如果保持空白就切走（或后续关闭了其中最后一个窗口并离开），Karta 会自动回收空页并紧凑排列剩余页面。
- **为什么旧教程里的 `karta:movefocus` 不生效？**
  Hyprland 0.57 已全面使用 Lua 回调（`hl.plugin.karta.move_focus("r")`），不再使用字符串 dispatcher。
- **怎么调整同屏并排显示几个窗口？**
  在 `hyprland.lua` 中设置 `plugin.karta.column_default_width = "3"`（`"1"`–`"8"` 均可），或在运行时调用 `hl.plugin.karta.set_window_size(3)`。
- **`hyprpm add` 报 `Headers missing`**
  在可交互终端里执行 `hyprpm update` 并完成 `sudo` 授权，让 `hyprpm` 生成自己的头文件缓存。
- **报 `Failed to write plugin state`**
  检查前一条权限或 `sudo` 报错，在可正常输密码的终端中重试。
- **已安装但未加载**
  检查 `hyprpm list`，执行 `hyprpm enable karta`，再用 `hyprctl plugin list` 验证。
- **仍然显示旧名 `hyprscroller`**
  请按[迁移说明](docs/user-guide-cn.md#迁移旧安装)清理旧记录，并将配置中的 `scroller` 全部替换为 `karta`。
- **版本或 ABI 不匹配**
  确保当前正在运行的 Hyprland 会话与系统已安装的 Hyprland 包版本一致，运行 `hyprpm update` 后重启会话。

</details>

---

## 深入阅读

完整 [**简体中文使用指南**](docs/user-guide-cn.md)（[English User Guide](docs/user-guide.md)）涵盖：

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

开发调试请在[嵌套 Hyprland 会话](docs/hyprland-testing.md)中进行，切勿在正在运行的桌面会话中直接对已加载的 `.so` 执行 `make install`。

| 文档 | 用途 |
| --- | --- |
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
