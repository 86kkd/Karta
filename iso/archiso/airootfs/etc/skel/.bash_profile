#!/usr/bin/env bash
# Auto-start Karta Live Showcase (Hyprland 0.57 + Karta) on tty1 login.

if [[ -f "${HOME}/.bashrc" ]]; then
    # shellcheck source=/dev/null
    source "${HOME}/.bashrc"
fi

if [[ -z "${WAYLAND_DISPLAY:-}" && -z "${DISPLAY:-}" && "${XDG_VTNR:-}" == "1" ]]; then
    if [[ -x /usr/local/bin/karta-live-session ]]; then
        exec /usr/local/bin/karta-live-session
    fi
fi
