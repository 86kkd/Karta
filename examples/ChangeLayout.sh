#!/usr/bin/env bash
# Local Hyprland layout-switch helper tracked in this repository for reference.
# Supports both legacy and Lua config providers.
# Lua keybinds are installed by the Lua config and refreshed after layout changes.
# Load examples/karta-layout.lua after user_keybinds.lua to replace native
# per-monitor workspace shortcuts with global karta switching.
# Source path on the maintainer machine:
#   ~/.config/hypr/scripts/ChangeLayout.sh

set -euo pipefail

notif="$HOME/.config/swaync/images/ja.png"
current_layout=$(hyprctl -j getoption general:layout | jq -r '.str')
show_notification=true

if [ "${1:-}" = "init" ]; then
  show_notification=false
fi

config_provider() {
  hyprctl status 2>/dev/null | awk -F': ' '/configProvider/ {print $2; exit}' || true
}

CONFIG_PROVIDER="$(config_provider)"

# Validate the binding module before changing the live layout. Lua is the
# supported provider for the current karta plugin; the legacy branch below
# remains available for older Hyprland installations.
bindings_path="$HOME/.config/hypr/lua/karta-layout.lua"
if [ "$CONFIG_PROVIDER" = "lua" ] && [ ! -f "$bindings_path" ]; then
  printf 'Missing karta layout bindings: %s\n' "$bindings_path" >&2
  exit 1
fi


is_lua_provider() {
  [ "${CONFIG_PROVIDER:-}" = "lua" ]
}

lua_quote() {
  local value="$1"
  value="${value//\\/\\\\}"
  value="${value//\"/\\\"}"
  value="${value//$'\n'/\\n}"
  printf '"%s"' "$value"
}

unbind_compat() {
  local spec="$1"
  hyprctl keyword unbind "$spec" || true
}

bindd_compat() {
  local spec="$1"
  hyprctl keyword bindd "$spec"
}

set_layout_compat() {
  local layout="$1"

  if is_lua_provider; then
    hyprctl eval "hl.config({ general = { layout = $(lua_quote "$layout") } })" >/dev/null
  else
    hyprctl keyword general:layout "$layout"
  fi
}

set_focus_binds() {
  local layout="${1:-}"

  unbind_compat SUPER,h
  unbind_compat SUPER,j
  unbind_compat SUPER,k
  unbind_compat SUPER,l
  unbind_compat SUPER,n
  unbind_compat SUPER,m
  unbind_compat SUPER,comma
  unbind_compat SUPER,period
  unbind_compat SUPER,F
  unbind_compat SUPER,I

  case "$layout" in
    karta)
      bindd_compat "SUPER,h,focus left (karta),karta:movefocus,l"
      bindd_compat "SUPER,j,focus down (karta),karta:movefocus,d"
      bindd_compat "SUPER,k,focus up (karta),karta:movefocus,u"
      bindd_compat "SUPER,l,focus right (karta),karta:movefocus,r"
      bindd_compat "SUPER,n,monitor left (karta),karta:focusmonitor,l"
      bindd_compat "SUPER,m,monitor down (karta),karta:focusmonitor,d"
      bindd_compat "SUPER,comma,monitor up (karta),karta:focusmonitor,u"
      bindd_compat "SUPER,period,monitor right (karta),karta:focusmonitor,r"
      bindd_compat "SUPER,F,fullscreen (karta),karta:togglefullscreen"
      bindd_compat "SUPER,I,overview (karta),karta:toggleoverview"
      ;;
    *)
      bindd_compat "SUPER,h,focus left,movefocus,l"
      bindd_compat "SUPER,j,focus down,movefocus,d"
      bindd_compat "SUPER,k,focus up,movefocus,u"
      bindd_compat "SUPER,l,focus right,movefocus,r"
      bindd_compat "SUPER,F,special fullscreenstate,fullscreenstate,2 0"
      bindd_compat "SUPER,I,add master,layoutmsg,addmaster"
      ;;
  esac
}

set_move_binds() {
  local layout="${1:-}"

  unbind_compat "SUPER CTRL,h"
  unbind_compat "SUPER CTRL,j"
  unbind_compat "SUPER CTRL,k"
  unbind_compat "SUPER CTRL,l"

  case "$layout" in
    karta)
      bindd_compat "SUPER CTRL,h,move window left (karta),karta:movewindow,l"
      bindd_compat "SUPER CTRL,j,move window down (karta),karta:movewindow,d"
      bindd_compat "SUPER CTRL,k,move window up (karta),karta:movewindow,u"
      bindd_compat "SUPER CTRL,l,move window right (karta),karta:movewindow,r"
      ;;
    *)
      bindd_compat "SUPER CTRL,h,move window left,movewindow,l"
      bindd_compat "SUPER CTRL,j,move window down,movewindow,d"
      bindd_compat "SUPER CTRL,k,move window up,movewindow,u"
      bindd_compat "SUPER CTRL,l,move window right,movewindow,r"
      ;;
  esac
}

if [ "${1:-}" = "init" ]; then
  target_layout="$current_layout"
else
  case "$current_layout" in
    master) target_layout="dwindle" ;;
    dwindle) target_layout="karta" ;;
    karta) target_layout="master" ;;
    *) target_layout="master" ;;
  esac
fi

case "$target_layout" in
  master)
    set_layout_compat master
    if ! is_lua_provider; then
      set_focus_binds master
      set_move_binds master
    fi
    if [ "$show_notification" = true ]; then
      notify-send -e -u low -i "$notif" " Master Layout"
    fi
    ;;
  dwindle)
    set_layout_compat dwindle
    if ! is_lua_provider; then
      set_focus_binds dwindle
      set_move_binds dwindle
    fi
    if [ "$show_notification" = true ]; then
      notify-send -e -u low -i "$notif" " Dwindle Layout"
    fi
    ;;
  karta)
    set_layout_compat karta
    if ! is_lua_provider; then
      set_focus_binds karta
      set_move_binds karta
    fi
    if [ "$show_notification" = true ]; then
      notify-send -e -u low -i "$notif" " Karta Layout"
    fi
    ;;
  *)
    if ! is_lua_provider; then
      set_focus_binds "$target_layout"
      set_move_binds "$target_layout"
    fi
    ;;
esac

# Reinstall after every layout change, including init. The module removes
# conflicting defaults in karta and restores native actions in other layouts.
if is_lua_provider; then
  bindings_result=$(hyprctl eval "dofile($(lua_quote "$bindings_path"))")
  if [ "$bindings_result" != "ok" ]; then
    printf '%s\n' "$bindings_result" >&2
    exit 1
  fi
fi
