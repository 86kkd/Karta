# Karta 完整使用指南

[返回首页](../README-cn.md) · [5 分钟快速上手](../README-cn.md#5-分钟快速上手) · [English](user-guide.md) · **简体中文**

本指南面向 **Hyprland 0.57（Lua 配置）**。插件名、布局名、配置项前缀和 Lua 命名空间均统一为 `karta`。本版本不支持旧式 `karta:movefocus` 字符串 dispatcher，请统一通过 `hl.plugin.karta.*` 调用。

## 目录

1. [核心概念与心智模型](#1-核心概念与心智模型)
2. [键位体系与现成配置模块](#2-键位体系与现成配置模块)
3. [滚动轨道、尺寸控制、卡片栈与栈展开](#3-滚动轨道尺寸控制卡片栈与栈展开)
4. [搬动、合并、拆分、交换与跨屏搬运](#4-搬动合并拆分交换与跨屏搬运)
5. [二维 Karta 工作区](#5-二维-karta-工作区)
6. [实时 Karta 地图 HUD 与 Overview 小地图](#6-实时-karta-地图-hud-与-overview-小地图)
7. [交互式 Overview 与窗口书签（Marks）](#7-交互式-overview-与窗口书签marks)
8. [Lua API 与配置项速查](#8-lua-api-与配置项速查)
9. [迁移旧安装](#迁移旧安装)

---

## 1. 核心概念与心智模型

理解 Karta 只需要记住四个词：

- **窗口（Window）：** 普通的 Hyprland 平铺窗口（浮动窗口和特殊 scratchpad 叠加层仍保持独立）。
- **栈（Stack）：** 把若干相关窗口叠在一起的槽位（横屏下纵向堆叠，竖屏下横向堆叠）。
  - **1–2 个窗口：** 在栈内常规均分。
  - **3 个及以上窗口：** 自动切换为**折扇式重叠卡片栈**，焦点窗口置顶放大，其余卡片露边显示标题。
- **滚动轨道（Lane）：** 每台显示器当前工作区上的一条无限滚动轨道，顺序排列各个栈。
  - **横屏显示器（`宽 >= 高`）** 自动采用 `row` 模式（左右滚动轨道）。
  - **竖屏显示器（`宽 < 高`）** 自动采用 `col` 模式（上下滚动轨道）。
- **Karta 工作区（Karta Workspace）：** 一组跨所有已连接显示器的同步工作区集合（每台显示器各占一个原生 Hyprland 工作区）。多个 Karta 按**二维横行**组织，切换 Karta 时全部显示器同步联动切换。

---

## 2. 键位体系与现成配置模块

### 一套好记的“修饰键代数”

仓库自带的推荐配置 [`examples/karta-layout.lua`](../examples/karta-layout.lua) 将所有桌面控制统一收在 `Super`（Win）命名空间内（把 `Ctrl + Shift + H/J/K/L` 完整还给终端、浏览器和编辑器），并遵循 **4 条正交规律**：

1. **上下两排方向键均按“左 / 下 / 上 / 右”排列：**
   - **上排 `H / J / K / L`：** 负责**当前可见 Karta 内部**（窗口与物理显示器）。
   - **下排 `N / M / , / .`：** 负责**跨二维 Karta 工作区**（切页与带窗跨页）。
2. **单按 `Super`：** 导航（切换窗口焦点或切换 Karta 工作区）。
3. **叠加 `+ Alt`：** **携带当前窗口一起移动**（窗口、显示器、Karta 三层语义完全统一）。
4. **上排叠加 `+ Ctrl`：** 从窗口粒度升级到**物理显示器粒度**；**上排叠加 `+ Shift`：** **原地交换**相邻栈窗口。

指法小技巧：左手小指锚定 `Super` 即可顺滑浏览窗口；无名指轻按 `Alt` 就能带着窗口搬动，松开 `Alt` 立刻继续浏览，全程无需换指。

### 使用 `examples/karta-layout.lua`

将 [`examples/karta-layout.lua`](../examples/karta-layout.lua) 复制到 `~/.config/hypr/lua/karta-layout.lua`，并在 `~/.config/hypr/hyprland.lua` 的普通快捷键模块**之后**加载：

```lua
dofile(os.getenv("HOME") .. "/.config/hypr/lua/karta-layout.lua")
```

当 `general.layout == "karta"` 时，该模块会安装以下完整映射：

| 快捷键 | 功能说明 | 对应 Lua 接口 |
| --- | --- | --- |
| `Super + H / J / K / L` | 移动窗口焦点（到轨道边缘自动跨屏） | `move_focus` |
| `Super + Alt + H / J / K / L` | 搬动窗口（栈内重排、合并进栈、拆出新栈、边缘跨屏） | `move_window` |
| `Super + Shift + H / J / K / L` | 与相邻栈原地交换当前窗口 | `swap_window` |
| `Super + Ctrl + H / J / K / L` | 直接切换物理显示器焦点（鼠标指针同步跟随） | `focus_monitor` |
| `Super + Ctrl + Alt + H / J / K / L` | 直接把当前窗口搬到相邻物理显示器 | `move_window_to_monitor` |
| `Super + N / M / , / .` | 四方向切换二维 Karta 工作区（`← ↓ ↑ →`） | `switch_workspace` |
| `Super + Alt + N / M / , / .` | 携带当前窗口到相邻 Karta（所有显示器跟随切换） | `move_window_to_workspace` |
| `Super + Tab` / `Super + Shift + Tab` | 在当前行切换到右 / 左相邻 Karta | `switch_workspace("r" / "l")` |
| `Super + 滚轮下 / 上` | 在当前行切换到右 / 左相邻 Karta | `switch_workspace("r" / "l")` |
| `Super + 1` … `Super + 0` | 按创建顺序跳转到第 1–10 个 Karta | `switch_workspace("1"…"10")` |
| `Super + I` | 打开 Overview，或在打开时确认选择并退出 | `toggle_overview` |
| `Super + F` | 展开或恢复当前栈 | `toggle_fullscreen` |

> **安装前请先浏览一遍 `examples/karta-layout.lua` 的原生回退项：**
>
> - 在 `karta` 模式下，它会释放 `Ctrl + Shift + H/J/K/L` 给应用程序，禁用会破坏多屏成员关系的原生数字移窗（`Super + Shift/Ctrl + 1..0`）和整工作区移屏（`Super + Ctrl + F9..F12`），并解绑未使用的 `Super + Shift/Ctrl + N/M/,/.`。
> - 切出 `karta`（回到 `master` 或 `dwindle`）时，会自动移除 Karta 专用快捷键，并恢复原生焦点/移动/交换快捷键以及维护者本机习惯（`Super + N` 护眼、`Super + M` 分割比例、`Super + ,/.` 工作区切换、`Super + Shift + K` 快捷键搜索、`Ctrl + Shift + H/L` 跨工作区移窗）。如与你本机配置不同，按需微调即可。
> - 由于 `Super + 1..0` 用于切换 Karta，建议在 Lua 配置里用 `plugin.karta.column_default_width` 设置默认栈宽，或为 `set_window_size` 绑定其他键位。

[`examples/ChangeLayout.sh`](../examples/ChangeLayout.sh) 支持在 `master`、`dwindle`、`karta` 之间一键循环切换，并自动重新加载 `~/.config/hypr/lua/karta-layout.lua`，避免重复叠加绑定。

---

## 3. 滚动轨道、尺寸控制、卡片栈与栈展开

### 自动横竖屏方向（`row` / `col`）

Karta 会根据每台显示器的逻辑分辨率自动选择最顺手的滚动方向：

| 显示器形态 | 默认模式 | 轨道滚动方向 | 单个栈内窗口排列 |
| --- | --- | --- | --- |
| 横屏（`width >= height`） | `row` | 左右水平滚动（`← →`） | 上下纵向排列（`↑ ↓`） |
| 竖屏（`width < height`） | `col` | 上下垂直滚动（`↑ ↓`） | 左右横向排列（`← →`） |

日常几乎不需要手动干预；如需对当前工作区强制切换，可调用 `hl.plugin.karta.set_mode("row")` 或 `set_mode("col")`。

### 尺寸控制（`set_window_size`）

`hl.plugin.karta.set_window_size(n)` 用于设定沿滚动轨道方向**同屏同时容纳几个栈**（`1` 到 `8`）：

- 常见 16:9 / 16:10 显示器：推荐 **`2`**（默认值），左右并排最舒适。
- 带鱼屏 / 超宽屏：推荐 **`3`** 或 **`4`**。
- 调用后会在当前会话内跨工作区统一生效（作用于已有与新建栈）；首次调用前由 `plugin:karta:column_default_width` 提供初始值。
- 当某条轨道里**只有 1 个窗口**时，会自动撑满整个工作区。
- 鼠标自由拖拽缩放会临时覆盖当前栈的宽度，直到下次调用 `set_window_size`。

### 重叠卡片栈（3 个及以上窗口）

当同一个栈里的窗口数量达到 **3 个或更多**时，Karta 会自动切换为折扇式重叠卡片排布：

- **栈轴比例：** 当前焦点窗口占 **61.8%**，上一个聚焦窗口（无历史时取相邻窗口）占 **19.1%**，其余所有背景卡片平分剩余的 **19.1%**。
- **交叉轴景深缩放：** 主卡片占满 **100%** 交叉轴宽度/高度，次卡片为 **95%**，再向外每层按 **`0.9` 倍**居中递减。
- **顺序稳定与精准点击：** 窗口原始顺序保持不变；背景卡片边缘会自动绘制**标题标签**，鼠标悬停与点击仅识别实际露出的可见区域，不会误触被遮挡部分。
- **自动回退：** 当窗口数减少回 1 或 2 个时，自动恢复普通平铺比例。卡片移动动画复用 Hyprland 原生动画曲线与速度设置。

### 栈展开（`toggle_fullscreen`）

`hl.plugin.karta.toggle_fullscreen()` 在 Karta 布局模型内部将当前栈展开至整屏尺寸：

- 与 Hyprland 原生全屏/最大化独立，展开后**依然可以继续滚动浏览其他栈、切换卡片或跨屏跳转**。
- **多窗口展开栈比例：** 当前窗口占栈轴 **90%**；2 窗栈时另一窗占 **10%**；3 窗及以上栈时次卡片占 **5%**，其余卡片平分 **5%**（保持交叉轴景深缩放）。
- 在展开栈内切换焦点，90% 的大视野会自动交给新聚焦窗口；再次调用 `toggle_fullscreen()` 即可平滑恢复展开前的宽度与比例。

### 鼠标聚焦与键盘视口滚动

- **鼠标移动与点击不会拖动轨道视口：** 鼠标悬停（`follow_mouse`）或点击仍照常激活光标下的窗口（在重叠卡片栈中也会将对应卡片翻到前景），但不会移动显示器的可视滚动范围。
- **键盘 `move_focus` 优先完整显示溢出栈：** 若鼠标聚焦到了部分露出屏幕的栈（例如仅露出半边的全屏展开栈），沿溢出方向按下 `move_focus` 会先将该栈完整滚入可视范围，而不会直接跳过它切到隔壁栈；再按一次同方向 `move_focus` 才会切往相邻栈，向未溢出的反方向按 `move_focus` 则直接切走。

---

## 4. 搬动、合并、拆分、交换与跨屏搬运

新手最容易混淆的 4 种窗口移动动作，在 Karta 中职责非常清晰：

| 操作 | Lua 接口 | 作用范围与效果 |
| --- | --- | --- |
| **布局内搬动** | `move_window(dir)` | 栈内换序、沿轨道合并/拆分栈；到达屏幕边缘时跨到相邻显示器。 |
| **原地交换** | `swap_window(dir)` | 与相邻栈的当前窗口原地互换位置，不改变各自栈宽与卡片数。 |
| **直达跨屏** | `move_window_to_monitor(dir)` | 跳过中间本地窗口，直接把当前平铺窗口送到相邻物理显示器。 |
| **带窗跨页** | `move_window_to_workspace(dir)` | 把当前平铺窗口带到相邻 Karta（保持在同一台显示器上），全部显示器同步切过去。 |

### `move_window(dir)` 的具体行为

| 方向 | 行为 |
| --- | --- |
| **沿栈内方向**（横屏 `u`/`d`，竖屏 `l`/`r`） | 与栈内相邻窗口交换顺序；到达栈边缘时移出栈，不循环回绕。 |
| **沿轨道方向**（横屏 `l`/`r`，竖屏 `u`/`d`） | **单窗栈**向邻居移动时会**并入相邻栈**（即使目标栈已展开，也会保持展开卡片栈形态平稳合入）；**多窗栈**中的窗口沿轨道移动时会**拆出成为一列新栈**。 |

在轨道最边缘继续按 `move_focus` 或 `move_window`，会自然跨越到当前 Karta 内的相邻物理显示器。

### `swap_window(dir)`

与同一轨道相邻栈的当前窗口互换位置。焦点跟随被移动的原窗口，双方栈的尺寸、成员数量和展开状态都原样保留。不会循环回绕，不作用于同一栈内，在 Overview 或原生全屏下不生效。

```lua
hl.bind("SUPER + SHIFT + H", function() hl.plugin.karta.swap_window("l") end)
hl.bind("SUPER + SHIFT + L", function() hl.plugin.karta.swap_window("r") end)
```

### `focus_monitor(dir)` 与 `move_window_to_monitor(dir)`

- `focus_monitor(dir)`：直接将焦点切到相邻物理显示器，并将鼠标指针自动同步到目标显示器的活跃窗口中心（空屏则同步到显示器中心）。
- `move_window_to_monitor(dir)`：即便同方向还有其他本地窗口，也会把当前平铺窗口**一步直送**到相邻物理显示器的当前可见工作区，焦点与光标同步跟随。仅接受四方向（`"l"` / `"r"` / `"u"` / `"d"`），目标方向无显示器或处于 Overview 时无操作。

```lua
hl.bind("SUPER + CTRL + L", function() hl.plugin.karta.focus_monitor("r") end)
hl.bind("SUPER + CTRL + ALT + L", function() hl.plugin.karta.move_window_to_monitor("r") end)
```

### `move_window_to_workspace(dir)`

将当前平铺窗口转移到相邻 Karta 中**同一物理显示器**对应的成员工作区，同时所有显示器一起切到目标 Karta，焦点跟随窗口。如果目标方向尚无 Karta，会按与 `switch_workspace` 完全相同的行模型规则自动新建。切回源 Karta 时会恢复其剩余窗口的焦点记忆，其他显示器的焦点记忆不受干扰。对浮动窗口、特殊工作区窗口或 Overview 期间调用自动忽略。

```lua
hl.bind("SUPER + ALT + N", function() hl.plugin.karta.move_window_to_workspace("l") end)
hl.bind("SUPER + ALT + period", function() hl.plugin.karta.move_window_to_workspace("r") end)
```

---

## 5. 二维 Karta 工作区

每个 **Karta 工作区**将所有已连接显示器各自的 1 个原生工作区绑定成整体，切换 Karta 时整套桌面同步切换。特殊 scratchpad 依然作为独立浮层存在。

> **建议：** 日常工作区切换统一通过 `hl.plugin.karta.switch_workspace(...)` 完成，避免直接调用原生单屏工作区指令导致多屏脱节。

### 工作区行模型（Workspace Lane）

Karta 工作区采用与窗口完全一致的“轨道行”心智模型：

- **按横行组织：** 工作区排布在若干水平行中（第 1 行、第 2 行……），例如第 1 行放开发任务、第 2 行放运维与文档。
- **左 / 右（`"l"` / `"r"`）：** 严格在**当前行内**左右切换；到达行首或行尾继续按左/右，会直接在该端新建一个临时空白 Karta（不会斜向跳到别的行）。
- **上 / 下（`"u"` / `"d"`）：** 在**相邻行**之间切换，自动落回目标行**最近一次激活的 Karta**（若未访问过则选水平距离最近的）；在最顶行继续按上或在最底行继续按下，会直接新建一行。

### 活跃主轴对齐与方向切屏动画

为了保证不同长度的多行之间始终有清晰的空间感：

- 无论是 Karta 地图渲染还是切屏滑动动画，每一行当前激活的 Karta 都会在视觉上对齐到同一条**中央竖轴（Active Spine）**。
- 因此：同行左右切换永远是**纯水平滑动**，跨行上下切换永远是**纯垂直滑动**，不会出现违和的斜向漂移。
- 所有显示器共享同一滑动方向并按各自逻辑尺寸缩放，同时完整尊重 Hyprland 原生的工作区动画速度与开关配置。

### 数字直达（`"1"`–`"10"`）

数字 `"1"` 到 `"10"` 对应 Karta 的**创建顺序**，**不是原生 Hyprland workspace ID**：

```lua
hl.bind("SUPER + 1", function() hl.plugin.karta.switch_workspace("1") end)
hl.bind("SUPER + TAB", function() hl.plugin.karta.switch_workspace("r") end)
hl.bind("SUPER + SHIFT + TAB", function() hl.plugin.karta.switch_workspace("l") end)
```

按数字跳转最多只能创建紧邻的下一个空白页（`当前数量 + 1`），直接跳更靠后的编号不会凭空生出一串空页。

### 临时页与空页自动回收

- 新建的空白 Karta 初始处于**临时状态**（在地图中以虚线框和 `*` 标记）。处于临时空白页时不能继续向外延伸创建新页。
- 只要在该 Karta 的任意显示器中打开或移入一个窗口（包括浮动窗口），它就会立即转正为常规 Karta。
- **自动回收与紧凑重排：** 离开未使用的临时空白页，或某个 Karta 的**最后一个窗口被关闭/移出并在你切走后**，Karta 会自动回收该空页（始终至少保留 1 个 Karta），并自动压缩整理剩余页面的相对坐标，防止地图留下空洞或断连。

---

## 6. 实时 Karta 地图 HUD 与 Overview 小地图

Karta 提供两种共享同一套实时缩略图引擎的地图视图（由 `plugin:karta:karta_map` 统一控制，默认 `1` 开启）：

### 1. 桌面直切居中 HUD（`KARTA WORKSPACES`）

- 在桌面直接切换 Karta 或带窗跨 Karta 时，在**所有启用的显示器正中央同时弹出**，持续 **1.5 秒**后平滑淡出；若暂留期间触发 `move_focus`，会在 **160ms** 内提前平滑淡出至完全隐藏。
- 每块显示器以**大尺寸实时窗口缩略图卡片**仅展示绑定到自身显示器的 Hyprland 工作区内的窗口排布（不再把横屏与竖屏窗口拼在同一个缩略图里），并附带创建编号及当前显示器的应用摘要。
- 金色选框沿实际移动方向**平滑滑动**到目标页。
- 桌面 HUD 默认鼠标穿透，不会挡住点击操作。

### 2. Overview 动态视觉权重双屏同步小地图（`KARTA MAP` / `KARTA WORKSPACES`）

- 打开 Overview 时，**所有启用的显示器会同时渲染同步的 Karta 小地图**，且每块显示器上的小地图只显示绑定到自身显示器的 Hyprland 工作区内的窗口：当前聚焦显示器保持全对比度，其余副屏在窗口浏览态略微柔和，进入地图聚焦态时所有屏幕同步提升到全亮度。
- **按操作层动态切换视觉权重（不影响同 Karta 内窗口相对排布）：**
  - **初始停靠态（刚打开 Overview）：** 小地图停靠在每块显示器的**右上角**，不压暗背后窗口，当前 Karta 内所有窗口预览保持 100% 亮度与原始相对位置。
  - **窗口浏览态（使用 `move_focus` 移动窗口选框）：** 小地图自动平滑**隐藏**并取消一切背景压暗，让出整屏视野以专注比较同 Karta 内的窗口相对位置。
  - **地图聚焦态（使用 `switch_workspace` / `focus_monitor` 跨 Karta 预览，或点击右上角小地图卡片/`+`）：** 小地图立即出现（若先前隐藏）并平滑放大移动至**屏幕正中央**，同时对背后的 Overview 窗口层施加柔和的半透明压暗，将视觉注意力瞬间聚焦到 2D Karta 地图上；鼠标悬停在居中展开的地图上时会保持展开不自动收起。
  - 停止跨 Karta 操作约 1 秒后（且鼠标不在居中地图区域内），小地图平滑回落到右上角停靠态并恢复窗口 100% 亮度；期间一旦按下 `move_focus` 切回窗口导航，则立即平滑隐藏并恢复窗口 100% 亮度。
- **自适应高分屏与竖屏尺寸：** 根据显示器逻辑短边自动缩放卡片、边框与字体，在 4K 与竖屏显示器上同样清晰易读。
- 确认或取消 Overview 时所有显示器上的小地图立即收起，退出 Overview 不会再重复弹出桌面 HUD。
- **支持任意屏幕鼠标交互：** 悬停在任意显示器的小地图上会保持地图聚焦展开；点击任意卡片可立即切换预览，点击虚线 `+` 槽位可预览新建工作区。

### 地图图例速览

- **实底卡片 + 右上角圆点：** 当前桌面所在的 Karta。
- **金色高亮边框：** 当前选中/预览目标（切换时平滑滑动）。
- **编号徽章（`1`、`2`、`3`…）：** 创建顺序编号，与 `switch_workspace("1"…"10")` 对应。
- **虚线卡片 + `*`：** 临时空白 Karta（若保持为空，离开即自动回收）。
- **虚线 `+` 卡片：** 与键盘方向导航完全一致的即时新建槽位。
- **大地图视野：** 超过 5×5 时自动以当前选页为中心展示局部 5×5 区域，并在底部用 `<` `^` `v` `>` 提示边界外仍有更多 Karta。

如需关闭这两套地图，在配置中设置 `plugin:karta:karta_map = 0` 即可。

---

## 7. 交互式 Overview 与窗口书签（Marks）

### 交互式 Overview

Overview 是一个**只读全局导航层**，直接渲染各窗口的实时画面预览，全程不会改动真实平铺窗口的几何尺寸。

- **按“栈”粒度导航：** `move_focus(dir)` 会干净利落地在整列栈之间跳转（支持跨物理显示器），金色选框框住整个栈并平滑滑动；选中某个栈后会自动落到该栈记住的活跃窗口。空工作区同样可选中。
- **Overview 打开时的操作：**
  - `move_focus(dir)`：移动栈/显示器选框，并自动平滑**隐藏**小地图与压暗遮罩，让整屏专注于当前 Karta 内的窗口。
  - `switch_workspace(dir / "1"–"10")` 或 `focus_monitor(dir)`：切换预览的 Karta 并把小地图放大移动至**屏幕正中央**（若先前因 `move_focus` 隐藏则立刻唤出），同时柔和压暗背景窗口；也可点击任意屏幕上的小地图卡片与 `+`。
  - `toggle_overview()` / `toggle_overview("accept")`：确认当前目标并直接跳转。
  - **按住修饰键松手即确认：** 如果你按住修饰键（如 `Super`）在 Overview 中完成方向浏览，**松开最后一个修饰键时会自动确认**当前选中的目标。
  - `cancel_overview()` / `toggle_overview("cancel")`：取消 Overview，原封不动返回打开前的 Karta 与窗口。

### 窗口书签（Marks）

书签让你为任意窗口（包括特殊工作区里的窗口）起一个名字，随时跨工作区一键直达：

```lua
hl.bind("SUPER + SHIFT + M", function() hl.plugin.karta.marks_add("main") end)
hl.bind("SUPER + apostrophe", function() hl.plugin.karta.marks_visit("main") end)
```

访问书签时若窗口在其他 Karta/工作区会自动切过去。`marks_delete(name)` 删除单个书签，`marks_reset()` 清空全部书签。

---

## 8. Lua API 与配置项速查

### Lua 接口（`hl.plugin.karta.*`）

请在按键回调函数中调用，确保在插件加载完成后再解析函数：

| 函数 | 参数 | 功能 |
| --- | --- | --- |
| `move_focus(dir)` | `"l"`, `"r"`, `"u"`, `"d"`, `"begin"`, `"end"` | 移动窗口焦点（边缘跨屏）或移动 Overview 选框。 |
| `move_window(dir)` | `"l"`, `"r"`, `"u"`, `"d"`, `"begin"`, `"end"` | 栈内换序、沿轨道合并/拆分栈，或在边缘跨屏。 |
| `swap_window(dir)` | `"l"`, `"r"`, `"u"`, `"d"` | 与同轨道相邻栈原地交换当前窗口。 |
| `focus_monitor(dir)` | `"l"`, `"r"`, `"u"`, `"d"` | 切换相邻物理显示器焦点（光标同步），或在 Overview 中切换预览页。 |
| `move_window_to_monitor(dir)` | `"l"`, `"r"`, `"u"`, `"d"` | 直接把当前平铺窗口搬到相邻物理显示器并跟随焦点。 |
| `switch_workspace(target)` | `"l"`, `"r"`, `"u"`, `"d"` 或 `"1"`–`"10"` | 全显示器联动切换 Karta（或在 Overview 中切换预览）。 |
| `move_window_to_workspace(dir)` | `"l"`, `"r"`, `"u"`, `"d"` | 将当前平铺窗口带到相邻 Karta 的同一物理显示器，所有显示器跟随切换。 |
| `set_mode(mode)` | `"row"` 或 `"col"` | 手动切换当前工作区的轨道方向。 |
| `set_window_size(n)` | `1`–`8`（数字或字符串） | 设置当前会话中单屏沿轨道方向容纳的栈数量。 |
| `toggle_fullscreen()` | *（无）* | 在布局模型内部展开或恢复当前栈。 |
| `toggle_overview([action])` | *（无）*、`"accept"` 或 `"cancel"` | 打开 Overview、确认选中或取消。 |
| `cancel_overview()` | *（无）* | 取消 Overview 并返回原状态。 |
| `marks_add(name)` | 字符串 | 将当前聚焦窗口记录为命名书签。 |
| `marks_visit(name)` | 字符串 | 跳转并聚焦指定书签窗口。 |
| `marks_delete(name)` | 字符串 | 删除指定书签。 |
| `marks_reset()` | *（无）* | 清空所有书签。 |

**方向别名：** `"l"` / `"left"`、`"r"` / `"right"`、`"u"` / `"up"`、`"d"` / `"dn"` / `"down"`；支持的命令还识别 `"b"` / `"begin"` / `"beginning"` 与 `"e"` / `"end"`。

### 配置选项（`plugin:karta:*`）

| 选项 | 默认值 | 可选值与说明 |
| --- | --- | --- |
| `column_default_width` | `"2"` | 字符串 `"1"`–`"8"`（沿轨道方向并排的栈数），或 `"floating"`（沿用上次浮动尺寸）。旧名如 `onehalf` / `onethird` 已废弃并回退为 `"2"`。 |
| `focus_wrap` | `0` | `0` 关闭边界回绕（多屏推荐）；`1` 开启轨道/栈边缘循环回绕。 |
| `karta_map` | `1` | `1` 开启桌面居中 HUD 与 Overview 小地图；`0` 同时关闭两者。 |

`~/.config/hypr/hyprland.lua` 配置示例：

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

## 迁移旧安装

修改插件加载方式前请先保存工作：切换布局插件可能卸载当前布局并导致窗口位置重排。

### 从手动加载 `.so` 迁移

删除配置中针对 `hyprscroller.so` 或 `karta.so` 的 `hl.plugin.load(...)` 以及开机 `hyprctl plugin load` 命令，改用[首页的 `hyprpm` 启动配置](../README-cn.md#第-2-步--配置开机加载与默认布局)。建议先卸载手动加载的旧副本，或在新 Hyprland 会话中启用 `hyprpm` 版本；验证稳定前可保留旧 `.so` 文件以便回滚。

### 从旧版 `hyprscroller` / `hyprpm` 迁移

插件标识已更名为 `karta`。如果 `hyprpm update` 已经构建出新插件，先卸载旧版再启用：

```sh
hyprpm enable karta
```

若希望一并更新仓库记录名称，可以移除旧记录后重新添加：

```sh
hyprpm remove https://github.com/86kkd/karta.git
hyprpm add https://github.com/86kkd/karta.git
hyprpm enable karta
```

*（如旧安装使用过其他仓库 URL，请按 `hyprpm list` 显示的实际地址移除。）* 启用 `karta` 前请先卸载 `hyprscroller`，把配置中残留的 `scroller` 布局、选项和 Lua 调用统一改为 `karta`，最后用 `hyprpm list` 和 `hyprctl plugin list` 确认结果。
