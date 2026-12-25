#!/usr/bin/env bash
# Install karta-session CLI, systemd periodic autosave timer, pre-shutdown hook,
# and optional user config template.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BIN_DIR="${HOME}/.local/bin"
SYSTEMD_USER_DIR="${XDG_CONFIG_HOME:-${HOME}/.config}/systemd/user"
CONFIG_DIR="${XDG_CONFIG_HOME:-${HOME}/.config}/karta"

mkdir -p "$BIN_DIR" "$SYSTEMD_USER_DIR" "$CONFIG_DIR"

ln -sf "${REPO_ROOT}/scripts/karta-session" "${BIN_DIR}/karta-session"
chmod +x "${REPO_ROOT}/scripts/karta-session"

cp "${REPO_ROOT}/examples/session/karta-session-autosave.service" "${SYSTEMD_USER_DIR}/"
cp "${REPO_ROOT}/examples/session/karta-session-autosave.timer" "${SYSTEMD_USER_DIR}/"
cp "${REPO_ROOT}/examples/session/karta-session-pre-shutdown.service" "${SYSTEMD_USER_DIR}/"

if [[ ! -f "${CONFIG_DIR}/session-rules.toml" ]]; then
    cp "${REPO_ROOT}/examples/session/session-rules.toml" "${CONFIG_DIR}/session-rules.toml"
fi

systemctl --user daemon-reload
systemctl --user enable --now karta-session-autosave.timer
systemctl --user enable --now karta-session-pre-shutdown.service

cat <<EOF
Installed karta-session hooks:
  CLI:     ${BIN_DIR}/karta-session
  Config:  ${CONFIG_DIR}/session-rules.toml
  Timer:   karta-session-autosave.timer (every 5 min)
  Hook:    karta-session-pre-shutdown.service

Optional Hyprland Lua integration (~/.config/hypr/hyprland.lua):
  cp ${REPO_ROOT}/examples/session/karta-session.lua ~/.config/hypr/lua/karta-session.lua
  dofile(os.getenv("HOME") .. "/.config/hypr/lua/karta-session.lua")

Recommended before Arch kernel upgrade reboot:
  karta-session reboot
EOF
