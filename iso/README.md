# Karta Live Showcase ISO

**Zero-install, 5-minute live test drive of [Karta](https://github.com/86kkd/Karta) on Hyprland 0.57 (Lua config).**

> **简体中文提示**：这是一个**纯内存运行的零安装 Live 体验镜像**（基于 Archiso，内置与系统 Hyprland 0.57 同版本编译的 `karta.so`、`karta-session` 与暗色极光引导桌面），专为 5 分钟上手体验滚动轨道、折扇卡片栈、双屏二维工作区和会话恢复设计 —— **不是**持久化 Linux 发行版或系统安装器，重启后一切自动清空。

---

## What It Is (and Isn't)

- **What it is:** A lean, bootable Arch Linux live ISO (`karta-live-showcase-<version>-x86_64.iso`) that auto-logs into a curated dark-aurora **Hyprland 0.57 + Karta** desktop with:
  - `karta.so` compiled against the exact `hyprland` package inside the ISO (zero ABI mismatch)
  - Pre-configured pure **Hyprland 0.57 Lua** (`~/.config/hypr/hyprland.lua` using `hl.config`, `hl.bind`, `hl.on`, `hl.plugin.karta.*`)
  - An interactive terminal **Guided Tour** + 2 lightweight live demo panels pre-opened on boot so you can immediately feel horizontal scrolling and fold 3 windows into a fanned card stack
  - Built-in `karta-session` demo (`save`, `inspect`, `restore --dry-run`)
  - Hybrid **UEFI (GRUB + `loopback.cfg`) + BIOS (Syslinux)** boot support for QEMU/KVM, VirtualBox, VMware, and Ventoy USB
  - Automatic VM / software-GPU fallback (`llvmpipe` + software cursors) plus an explicit **Safe Software GPU** boot menu entry
- **What it is NOT:** A general-purpose Linux distribution or OS installer. Nothing is written to your disk.

---

## Download & Verify

Download `karta-live-showcase-<version>-x86_64.iso` and `SHA256SUMS` from [GitHub Releases](https://github.com/86kkd/Karta/releases), then verify integrity:

```bash
sha256sum -c SHA256SUMS
```

---

## Booting the Live ISO

### 1. QEMU / KVM (Recommended — Supports Single & Dual Monitor!)

Use the helper script in this repository:

```bash
# Single monitor (VirtIO-GL 3D accelerated, 4 GiB RAM, 4 vCPUs)
./iso/scripts/test-iso-qemu.sh \
  --iso ./karta-live-showcase-<version>-x86_64.iso \
  --uefi

# Dual monitor (Landscape 1280x720 + Portrait 720x1080) to try
# Karta's auto-row / auto-col lanes & synced 2D multi-monitor workspaces!
./iso/scripts/test-iso-qemu.sh \
  --iso ./karta-live-showcase-<version>-x86_64.iso \
  --dual-monitor --uefi

# Host without OpenGL/VirGL passthrough (uses software llvmpipe fallback)
./iso/scripts/test-iso-qemu.sh \
  --iso ./karta-live-showcase-<version>-x86_64.iso \
  --gl off --ram 4G --cpus 4

# Preview the assembled QEMU command without booting
./iso/scripts/test-iso-qemu.sh --iso ./karta-live-showcase-demo-x86_64.iso --dual-monitor --uefi --dry-run
```

> **Tip:** In QEMU GTK display, press `Ctrl + Alt + G` to release/grab keyboard focus so `Super` shortcuts go straight to the VM.

### 2. VirtualBox & VMware

1. Create a **Linux → Arch Linux (64-bit)** VM with at least **4 GB RAM** and **2–4 vCPUs**.
2. Enable **EFI** (optional — both UEFI and Legacy BIOS work) and **3D Acceleration** (`VMSVGA` in VirtualBox; Accelerated 3D Graphics in VMware) with **128 MB+ video memory**.
3. Attach `karta-live-showcase-<version>-x86_64.iso` as the optical drive and boot.
4. If the host GPU driver causes flicker or blank output in a VM, pick **"Karta Live Showcase — Safe Software GPU (VM / llvmpipe)"** in the boot menu.

### 3. Ventoy USB / Bare Metal

- **Ventoy:** Simply copy `karta-live-showcase-<version>-x86_64.iso` onto your Ventoy USB partition and boot. Both `grub/loopback.cfg` and `archiso_loop_mnt` are built in.
- **Direct USB flash (`dd`):**
  ```bash
  sudo dd bs=4M if=karta-live-showcase-<version>-x86_64.iso of=/dev/sdX status=progress oflag=sync
  ```

---

## Live Account & Default Shortcuts

- **Auto-login user:** `karta` (passwordless `sudo`; empty password on TTY2+ if needed)
- **Navigation works with both `H/J/K/L` and Arrow keys!**

| Shortcut | Action |
| --- | --- |
| `Super + H / J / K / L` (or `← ↓ ↑ →`) | Move focus / scroll lane |
| `Super + Alt + H / J / K / L` (or arrows) | Carry window / merge into stack (**3+ windows auto-fan into cards!**) |
| `Super + Shift + H / J / K / L` | Swap focused window across neighbor stacks in place |
| `Super + Ctrl + H / J / K / L` | Focus physical monitor (`+ Alt` moves window directly to monitor) |
| `Super + N / M / , / .` | Switch 2D Karta workspace (all monitors sync + live thumbnail HUD) |
| `Super + Alt + N / M / , / .` | Carry focused window to adjacent 2D Karta |
| `Super + I` / `Super + Escape` | Open / accept or cancel Interactive Overview + compact minimap |
| `Super + F` | Expand / restore focused stack |
| `Super + Alt + 1..4` | Fit 1–4 visible stacks per lane |
| `Super + Ctrl + S` / `Super + Ctrl + R` | Save / restore session (`karta-session`) |
| `Super + T` | Re-open the Interactive Guided Tour |
| `Super + Return` / `Super + D` / `Super + Q` | New Kitty terminal / Fuzzel launcher / Close window |
| `Super + Shift + E` | Exit Hyprland session |

---

## Building the ISO Yourself

### Option A — GitHub Actions (Recommended)

Trigger [`.github/workflows/build-live-iso.yml`](../.github/workflows/build-live-iso.yml):
- Manually via **Actions → Build Karta Live Showcase ISO → Run workflow** (with optional `iso_version`), or
- Automatically by pushing a release tag matching `iso-*` or `v*` (attaches `karta-live-showcase-<version>-x86_64.iso` and `SHA256SUMS` to the GitHub Release).

### Option B — Local Arch Linux Build

Install prerequisites on Arch Linux:

```bash
sudo pacman -S --needed archiso grub base-devel cmake pkgconf hyprland spdlog lua pixman libdrm python
```

Run the builder:

```bash
sudo ./iso/scripts/build-iso.sh --version 2026.12.30
# Output:
#   iso/out/karta-live-showcase-2026.12.30-x86_64.iso
#   iso/out/SHA256SUMS
```

### Option C — Non-Root Stage & Validation Test (CI / Local Dev)

Test staging, wallpaper generation, plugin compilation, and Lua validation without `root` or `mkarchiso`:

```bash
./iso/scripts/build-iso.sh --stage-only /tmp/karta-iso-stage
python3 tests/test_iso_profile.py -v
```

---

## Ready to Install Karta on Your Real Machine?

- **30-second nested Hyprland sandbox (zero config changes):** `./scripts/karta-try` (or `nix run github:86kkd/Karta#try`)
- **`hyprpm`:** `hyprpm update && hyprpm add https://github.com/86kkd/karta.git && hyprpm enable karta`
- **Arch Linux (AUR):** `yay -S hyprland-karta-git`
- **Nix Flake / Home Manager:** `github:86kkd/Karta` (`homeManagerModules.default`)
- **Showcase & Docs:** [https://86kkd.github.io/Karta/](https://86kkd.github.io/Karta/) · [GitHub](https://github.com/86kkd/Karta)
