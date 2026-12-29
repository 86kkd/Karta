# Karta Packaging & Distribution Guide

This directory and the repository root contain native packaging for **Arch Linux (AUR)**, **Nix Flakes / Home Manager**, and **upstream Hyprland ABI tracking** (`hyprpm.toml` + daily CI).

- **Target compositor:** Hyprland 0.57+ with Lua configuration (`~/.config/hypr/hyprland.lua`, `hl.plugin.karta.*`)
- **Project home:** <https://github.com/86kkd/Karta> · [Showcase](https://86kkd.github.io/Karta/) · [Live ISO](../iso/README.md) · [Session Restore Docs](../docs/session-restore.md)

---

## 1. Arch Linux / AUR (`hyprland-karta-git`)

Packaging files live in [`packaging/aur/`](./aur/):

| File | Purpose |
| --- | --- |
| [`packaging/aur/PKGBUILD`](./aur/PKGBUILD) | Builds Release `karta.so` (`-DBUILD_TESTING=OFF`), runs `karta_logic_tests` in `check()`, and installs binaries, Lua presets, systemd user units, fish completions, and license |
| [`packaging/aur/.SRCINFO`](./aur/.SRCINFO) | Generated AUR metadata (`makepkg --printsrcinfo > .SRCINFO`) |
| [`packaging/aur/hyprland-karta-git.install`](./aur/hyprland-karta-git.install) | Post-install / post-upgrade Hyprland 0.57 Lua & ABI rebuild instructions |

### Install from AUR

Using `yay` or `paru`:

```sh
yay -S hyprland-karta-git
# or
paru -S hyprland-karta-git
```

### Build and install locally with `makepkg`

```sh
cd packaging/aur
makepkg -si
```

Skip `karta_logic_tests` during local builds if desired:

```sh
makepkg -si --nocheck
```

### What gets installed

| Path | Description |
| --- | --- |
| `/usr/lib/hyprland/plugins/karta.so` | Compiled Hyprland 0.57 layout plugin |
| `/usr/bin/karta-session` | Cross-reboot session save/restore CLI |
| `/usr/bin/karta-try` | Zero-intrusion nested Hyprland sandbox launcher |
| `/usr/share/karta/lua/karta-preset.lua` | Portable configurable Lua keybind/config preset |
| `/usr/share/karta/lua/karta-layout.lua` | Multi-layout toggle reference module |
| `/usr/share/karta/lua/karta-session.lua` | Drop-in session keybinds + login prompt hook (pre-wired to `/usr/bin/karta-session`) |
| `/usr/share/karta/session-rules.toml` | Configuration template for `~/.config/karta/session-rules.toml` |
| `/usr/lib/systemd/user/karta-session-autosave.{service,timer}` | Periodic 5-minute session snapshot units (using `/usr/bin/karta-session`) |
| `/usr/lib/systemd/user/karta-session-pre-shutdown.service` | Pre-shutdown session snapshot hook (using `/usr/bin/karta-session`) |
| `/usr/share/fish/vendor_completions.d/hsctl.fish` | Fish completions for `hsctl` |
| `/usr/share/licenses/hyprland-karta-git/LICENSE` | MIT License |

### Post-install Hyprland 0.57 Lua setup

Add to `~/.config/hypr/hyprland.lua`:

```lua
hl.plugin.load("/usr/lib/hyprland/plugins/karta.so")

dofile("/usr/share/karta/lua/karta-preset.lua").setup({
    nav = "hjkl", -- or "arrows"
})
```

To enable cross-reboot session save & restore:

```sh
systemctl --user daemon-reload
systemctl --user enable --now karta-session-autosave.timer
systemctl --user enable --now karta-session-pre-shutdown.service
```

### Rebuilding after Arch `hyprland` upgrades

Because Hyprland plugins compile against internal compositor headers, rebuild `hyprland-karta-git` whenever `pacman -Syu` upgrades `hyprland`:

```sh
yay -S --rebuild hyprland-karta-git
# or locally:
cd packaging/aur && makepkg -sif
```

### AUR Maintainer Workflow

Before pushing updates to AUR (`ssh://aur@aur.archlinux.org/hyprland-karta-git.git`):

```sh
cd packaging/aur
bash -n PKGBUILD hyprland-karta-git.install
makepkg --printsrcinfo > .SRCINFO
# Optional: test in a clean build or verify with namcap
namcap PKGBUILD
```

---

## 2. Nix Flake & Home Manager (`github:86kkd/Karta`)

Nix packaging files:

| File | Purpose |
| --- | --- |
| [`flake.nix`](../flake.nix) | Flake exposing `packages`, `apps`, `checks`, `devShells`, `homeManagerModules`, and `overlays` |
| [`nix/package.nix`](../nix/package.nix) | Derivations for `karta`, `karta-session` (wrapped Python + systemd units), and `karta-try` (wrapped sandbox pre-wired to `$karta`) |
| [`nix/hm-module.nix`](../nix/hm-module.nix) | Home Manager module (`programs.karta`) generating `~/.config/hypr/lua/karta.lua`, `~/.config/karta/session-rules.toml`, and systemd user units |

### Exposed Flake Outputs

- `packages.<system>.karta` (also `packages.<system>.default`) — installs `$out/lib/libkarta.so` (matching Home Manager's `wayland.windowManager.hyprland.plugins` `lib/lib<pname>.so` convention) plus a `$out/lib/karta.so` symlink and shared Lua modules under `$out/share/karta/lua/`.
- `packages.<system>.karta-session` — wrapped `karta-session` CLI with `hyprctl`, `notify-send`, and `systemctl` on `PATH`, plus Nix-store-rewritten systemd user units under `$out/lib/systemd/user/`.
- `packages.<system>.karta-try` — wrapped nested Hyprland sandbox launcher with runtime deps and `--plugin ${karta}/lib/libkarta.so` pre-wired.
- `apps.<system>.try` (also `apps.<system>.default`) — `nix run github:86kkd/Karta#try`
- `apps.<system>.karta-session` — `nix run github:86kkd/Karta#karta-session -- inspect`
- `devShells.<system>.default` — C++23 / Lua 5.4 / Python / Node development shell using Hyprland's exact `stdenv`.
- `homeManagerModules.default` and `homeManagerModules.karta`
- `overlays.default` — adds `karta`, `karta-session`, and `karta-try` to `pkgs`.

### Zero-Intrusion Tryout & Quick Builds

```sh
# Launch an isolated nested Hyprland 0.57 sandbox (does not touch ~/.config/hypr)
nix run github:86kkd/Karta#try

# Dual-monitor landscape + portrait sandbox
nix run github:86kkd/Karta#try -- --monitors dual

# Build individual packages
nix build github:86kkd/Karta#karta
nix build github:86kkd/Karta#karta-session
nix build github:86kkd/Karta#karta-try

# Enter the C++/Lua/Python development shell
nix develop github:86kkd/Karta
```

### Home Manager Module Example

Always align Karta's `hyprland` input with the `hyprland` flake you actually run so plugin ABI matches and `hyprland.cachix.org` cache hits stay intact:

```nix
# flake.nix
{
  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    hyprland.url = "github:hyprwm/Hyprland";
    home-manager = {
      url = "github:nix-community/home-manager";
      inputs.nixpkgs.follows = "nixpkgs";
    };
    karta = {
      url = "github:86kkd/Karta";
      inputs.hyprland.follows = "hyprland";
    };
  };
}
```

Then in your Home Manager configuration:

```nix
{ inputs, ... }:
{
  imports = [ inputs.karta.homeManagerModules.default ];

  programs.karta = {
    enable = true;

    preset = {
      mod = "SUPER";
      nav = "hjkl"; # or "arrows"
      columnDefaultWidth = "2";
      focusWrap = false;
      kartaMap = true;
      enableSessionBinds = true;
    };

    sessionRestore = {
      enable = true;
      autosaveInterval = "5min";
      loginPrompt = true;
      promptUi = "auto";
      rules = {
        history_limit = 20;
        resume_ai_clis = true;
      };
    };
  };
}
```

Load the generated module from `~/.config/hypr/hyprland.lua`:

```lua
dofile(os.getenv("HOME") .. "/.config/hypr/lua/karta.lua")
```

> **Using `wayland.windowManager.hyprland.plugins` directly?** Because `karta` installs `$out/lib/libkarta.so`, adding `inputs.karta.packages.${pkgs.stdenv.hostPlatform.system}.karta` to `wayland.windowManager.hyprland.plugins` works out of the box. If you load the plugin there instead of in Lua, set `programs.karta.loadPlugin = false;` to prevent double-loading.

---

## 3. `hyprpm.toml` & Hyprland ABI Pin Workflow

Hyprland plugins compile against internal compositor C++ headers (`HYPRLAND_API_VERSION` and ABI hash checks in `PLUGIN_INIT`).

### Automated Daily ABI Watch

[`.github/workflows/hyprland-abi-watch.yml`](../.github/workflows/hyprland-abi-watch.yml) runs every day at `06:00 UTC` (and on manual `workflow_dispatch`) inside a fresh `archlinux:base-devel` container with the latest Arch `hyprland` package:

1. Records installed `hyprland`, `lua`, `spdlog`, `pixman`, and `libdrm` versions into the GitHub Actions job summary.
2. Builds Release `karta.so` (`-DBUILD_TESTING=OFF`) and verifies exported plugin entry symbols (`pluginAPIVersion`, `pluginInit`, `pluginExit`).
3. Builds Debug + ASan/UBSan (`-DKARTA_ENABLE_SANITIZERS=ON`) and runs `karta_logic_tests`.
4. Validates `packaging/aur/PKGBUILD` and `packaging/aur/hyprland-karta-git.install` with `bash -n`.
5. Runs `lua5.4` test suites and Python script/unit checks.

### Updating `hyprpm.toml` Compatibility Pins

When upstream Hyprland introduces a breaking ABI change:

1. Confirm the breakage in `hyprland-abi-watch.yml` or locally on the new Hyprland release.
2. Update Karta's C++ code to build and pass `karta_logic_tests` against the new Hyprland headers.
3. If you want `hyprpm` users on the previous Hyprland release to keep building cleanly, add a verified `commit_pins` entry to `hyprpm.toml` mapping the **last compatible Hyprland commit hash** to the **last verified Karta commit hash**:
   ```toml
   [karta]
   description = "A karta layout plugin for Hyprland"
   authors = ["86kkd"]
   output = "Release/karta.so"
   build = ["make release"]
   commit_pins = [
     ["<hyprland-commit-hash>", "<verified-karta-commit-hash>"],
   ]
   ```
4. Never copy legacy `hyprscroller` pins into `hyprpm.toml` — those commits export a different plugin name and library path.
