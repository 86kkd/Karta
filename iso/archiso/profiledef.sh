#!/usr/bin/env bash
# shellcheck disable=SC2034

iso_name="karta-live-showcase"
iso_label="KARTA_LIVE"
iso_publisher="Karta Project <https://github.com/86kkd/Karta>"
iso_application="Karta Live Showcase (Hyprland 0.57 + Karta)"
iso_version="${KARTA_ISO_VERSION:-$(date --date="@${SOURCE_DATE_EPOCH:-$(date +%s)}" +%Y.%m.%d)}"
install_dir="arch"
buildmodes=('iso')
bootmodes=(
  'bios.syslinux'
  'uefi.grub'
)
arch="x86_64"
pacman_conf="pacman.conf"
airootfs_image_type="squashfs"
airootfs_image_tool_options=('-comp' 'zstd' '-Xcompression-level' '15' '-b' '1M')
bootstrap_tarball_compression=('zstd' '-c' '-T0' '--auto-threads=logical' '--long' '-19')
file_permissions=(
  ["/etc/shadow"]="0:0:400"
  ["/etc/gshadow"]="0:0:400"
  ["/etc/sudoers.d/karta"]="0:0:440"
  ["/root"]="0:0:750"
  ["/usr/local/bin/karta-live-session"]="0:0:755"
  ["/usr/local/bin/karta-live-tour"]="0:0:755"
  ["/usr/local/bin/karta-launch-tour-workspace"]="0:0:755"
  ["/usr/local/bin/karta-demo-panel"]="0:0:755"
  ["/usr/local/bin/karta-generate-wallpaper"]="0:0:755"
  ["/usr/local/bin/karta-session"]="0:0:755"
)
