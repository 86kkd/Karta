# 跨重启会话保存与恢复（Karta Session Restore）

用于解决 Arch Linux 升级内核重启（或注销重登）后，需要手动重建所有二维 Karta 工作区、重新找应用与目录、重新叠卡片栈的痛点。

> **能力边界说明**：Linux 无法把进程 RAM / GPU 显存上下文直接跨内核版本休眠恢复（`swsusp` 要求同内核版本，CRIU 无法恢复 Wayland/DRM/Vulkan 句柄）。本功能通过 **Karta 布局占位恢复 + 进程树/工作目录/应用原生会话协同** 达到最接近无感续接的体验。

---

## 工作原理

整体分为两层协同，零第三方依赖：

1. **Karta 插件层（C++）**
   - `hl.plugin.karta.export_session(path)`：导出当前所有显示器连接器名（如 `DP-2`、`DP-3`）、二维 Karta 坐标与多屏绑定、每个工作区的 `Lane → Stack → 窗口槽位`（含 3+ 窗折扇卡片栈顺序、可见宽度 `width`、fullsize 展开标志、焦点槽位）、浮动/special 窗口以及命名书签（Marks）。
   - `hl.plugin.karta.begin_session_restore(plan_path)`：按**显示器连接器名**重映射 Karta 骨架（即使内核升级后 `monitorId` 顺序反转也不会错屏），在恢复窗口期内暂停空 Karta 自动回收；监听新打开窗口与标题变化：
     - **Tier 1**：按启动环境变量 `KARTA_RESTORE_TOKEN` 精确匹配（每个终端/独立进程 100% 精准归位）；
     - **Tier 2–4 + 标题动态重排**：对单进程多窗应用（如 Firefox、Electron/Antigravity 等一次恢复多个窗口），避免用通用启动标题/报错标题错误锁定槽位；先按 `appId` 暂存归位，窗口带最终标题映射或后续标题加载完成后立即按标题精确移动/互换到目标 Karta 工作区与卡片栈。
   - `hl.plugin.karta.finish_session_restore()`：收尾、同步全部后台多泳道工作区的记住焦点、释放空页保护、切回重启前激活的 Karta 工作区与焦点窗口。
   - `hl.plugin.karta.cancel_session_restore()` / `hl.plugin.karta.session_restore_status([path])`。

2. **伴生工具 `scripts/karta-session`（纯 Python 标准库）**
   - 扫描 `/proc` 进程树，提取每个终端里交互式 shell（`fish`/`zsh`/`bash` 等）的真实 `cwd`、识别 `agy`（通过 `/proc/<pid>/fd` 中的 `presence/<UUID>.lock` 精确捕获会话 ID）、`pi`、`codex`、`claude`、`tmux`/`zellij`、KiCad 项目/原理图/PCB 文件、WPS 最近文档及普通应用命令；自动清理 Arch 升级残留的 `(deleted)` 路径后缀。
   - 默认不自动盲目重跑未知前台命令（防误执行破坏性命令），仅打开到原目录并打印提示；可在 `~/.config/karta/session-rules.toml` 的 `auto_run_commands` 中加入白名单（如 `"pnpm docs:dev"`）。
   - 冷启动恢复期间自动容错重试瞬态 `hyprctl` IPC 读取超时（如 exit 6），不会误中断正在进行的恢复；在恢复/登录弹窗前自动检测 `karta` 插件是否已加载（等待开机 `hyprpm reload` 就绪；若因系统升级导致 Hyprland / `hyprgraphics` 等 ABI 不匹配则立即给出精确的 `hyprpm update -f && hyprpm reload` 提示而非报晦涩的 exit 7）；同时定时自动保存（`--auto`）内置**无 Hyprland 实例/插件未加载静默跳过 + 恢复中跳过 + 防空桌面 / 防半关闭覆盖保护**，并在 `~/.local/state/karta/history/` 保留历史备份。
   - **恢复失败日志与 Hyprland 原生通知**：遇到未适配过的程序或启动失败/超时未匹配窗口时，自动把完整诊断信息（含 `[unseen-app]` 标记和 `[class_commands]` 配置建议）追加写入 `~/.local/state/karta/restore-failures.log`，并通过 **Hyprland 内置通知**（`hyprctl notify`，非 Waybar / 桌面通知守护进程）弹出告警提示。

---

## 快速安装与启用

### 1. 安装 CLI、5 分钟定时自动快照与关机前钩子

```sh
./examples/session/install-session-hooks.sh
```

脚本会：
- 软链 `scripts/karta-session` 到 `~/.local/bin/karta-session`
- 复制默认配置模板到 `~/.config/karta/session-rules.toml`
- 安装并启用 `karta-session-autosave.timer`（开机 2 分钟后首次运行，之后每 5 分钟自动快照）
- 安装并启用 `karta-session-pre-shutdown.service`（会话关闭前尝试保存一次最终快照）

### 2. 配置登录弹窗询问 + 手动快捷键

将 [`examples/session/karta-session.lua`](../examples/session/karta-session.lua) 复制到 `~/.config/hypr/lua/karta-session.lua`，并在 `~/.config/hypr/hyprland.lua` 加载：

```lua
dofile(os.getenv("HOME") .. "/.config/hypr/lua/karta-session.lua")
```

默认提供：
- **登录后自动询问**：通过 `notify-send --action`（适配 `swaync`；也支持 `--ui rofi|fuzzel|yad`）弹出通知询问是否恢复上次会话，点击「立即恢复会话」即可开始。
- **`Super + Ctrl + S`**：手动保存当前会话并弹通知。
- **`Super + Ctrl + R`**：手动触发恢复。
- **`Super + Ctrl + Shift + R`**：弹出 `rofi` 确认菜单。

### 3. 推荐的 Arch 升级内核重启方式

```sh
karta-session reboot
```

它会在所有窗口完好时先保存最新快照，确认落盘成功后再执行 `systemctl reboot`（可用 `karta-session reboot --dry-run` 预演）。

---

## 常用命令

```sh
karta-session save                  # 立即保存会话（同时轮转历史快照）
karta-session inspect               # 查看最近一次快照的逐 Karta / 逐窗口明细
karta-session list                  # 列出最新快照与全部历史备份
karta-session restore --dry-run     # 演练启动计划，不改动当前桌面
karta-session restore               # 执行恢复（支持 --no-ai-resume / --include-commands）
karta-session restore -f <历史文件>  # 从指定历史快照恢复
karta-session prompt --ui notify    # 手动触发交互式恢复询问（notify/rofi/fuzzel/yad）
```

---

## Firefox 多窗口恢复建议

如果你同时在多个 Karta 工作区开了很多 Firefox 窗口，请在 Firefox 的 **Settings → General → Startup** 勾选 **「Open previous windows and tabs」**（对应 `browser.startup.page = 3`）。这样重启后 Firefox 会自动还原全部窗口和标签页，Karta 则在窗口标题加载后自动把它们归位到各自的 Karta 工作区与卡片栈。

---

## 验证方式

```sh
# 1. 构建并运行 C++ 纯逻辑测试（含 monitorId 交换、乱序卡片栈重建、Firefox 标题重排）
cmake -S . -B Debug -DCMAKE_BUILD_TYPE=Debug
cmake --build Debug -j
ctest --test-dir Debug --output-on-failure

# 2. 运行 Python CLI 单测
python3 tests/test_karta_session_cli.py -v

# 3. 运行隔离嵌套 Hyprland 跨重启端到端回归（含显示器 ID 反转模拟）
python3 scripts/repro-session-restore.py --plugin Debug/karta.so
```
