#!/usr/bin/env bash
# Convenient QEMU/KVM launcher for testing the Karta Live Showcase ISO
# (supports single-monitor, dual-monitor landscape+portrait, UEFI/OVMF, and GL toggles).

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"

ISO_PATH=""
DUAL_MONITOR=0
USE_UEFI=0
RAM="4G"
CPUS="4"
GL_MODE="on"
DISPLAY_BACKEND="gtk"
NO_KVM=0
DRY_RUN=0

usage() {
    cat <<'EOF'
Usage: test-iso-qemu.sh [OPTIONS]

Boot the Karta Live Showcase ISO in QEMU/KVM.

Options:
  --iso <path>            Path to karta-live-showcase-*.iso (auto-detects iso/out/ if omitted)
  --dual-monitor          Attach two VirtIO displays (Landscape 1280x720 + Portrait 720x1080)
                          to experience Karta's dual-monitor synced 2D workspaces & auto row/col!
  --uefi                  Boot with UEFI firmware (auto-detects OVMF)
  --ram <size>            VM memory size (default: 4G)
  --cpus <count>          vCPU count (default: 4)
  --gl <on|off>           Enable or disable VirtIO-GL 3D acceleration (default: on)
  --display <backend>     QEMU display backend: gtk, sdl, spice, vnc (default: gtk)
  --no-kvm                Disable KVM acceleration (use TCG software CPU)
  --dry-run               Print the assembled qemu-system-x86_64 command and exit 0
  -h, --help              Show this help message
EOF
}

die() {
    printf '[test-iso-qemu] ERROR: %s\n' "$*" >&2
    exit 1
}

warn() {
    printf '[test-iso-qemu] WARNING: %s\n' "$*" >&2
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --iso)
            [[ $# -ge 2 ]] || die "--iso requires a file path"
            ISO_PATH="$2"
            shift 2
            ;;
        --dual-monitor)
            DUAL_MONITOR=1
            shift
            ;;
        --uefi)
            USE_UEFI=1
            shift
            ;;
        --ram)
            [[ $# -ge 2 ]] || die "--ram requires a size (e.g. 4G)"
            RAM="$2"
            shift 2
            ;;
        --cpus)
            [[ $# -ge 2 ]] || die "--cpus requires an integer"
            CPUS="$2"
            shift 2
            ;;
        --gl)
            [[ $# -ge 2 ]] || die "--gl requires 'on' or 'off'"
            GL_MODE="$2"
            shift 2
            ;;
        --display)
            [[ $# -ge 2 ]] || die "--display requires gtk, sdl, spice, or vnc"
            DISPLAY_BACKEND="$2"
            shift 2
            ;;
        --no-kvm)
            NO_KVM=1
            shift
            ;;
        --dry-run)
            DRY_RUN=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            die "Unknown option: $1 (use --help for usage)"
            ;;
    esac
done

case "${GL_MODE}" in
    on|off) ;;
    *) die "--gl must be 'on' or 'off' (got '${GL_MODE}')" ;;
esac

case "${DISPLAY_BACKEND}" in
    gtk|sdl|spice|vnc) ;;
    *) die "--display must be one of gtk, sdl, spice, vnc (got '${DISPLAY_BACKEND}')" ;;
esac

if [[ -z "${ISO_PATH}" ]]; then
    if [[ -d "${REPO_ROOT}/iso/out" ]]; then
        ISO_PATH="$(find "${REPO_ROOT}/iso/out" -maxdepth 1 -type f -name 'karta-live-showcase-*.iso' | sort | tail -n 1 || true)"
    fi
fi

if [[ -z "${ISO_PATH}" ]]; then
    if [[ "${DRY_RUN}" -eq 1 ]]; then
        ISO_PATH="${REPO_ROOT}/iso/out/karta-live-showcase-x86_64.iso"
    else
        die "No ISO specified. Pass --iso /path/to/karta-live-showcase-<version>-x86_64.iso"
    fi
fi

if [[ "${DRY_RUN}" -eq 0 ]]; then
    [[ -f "${ISO_PATH}" ]] || die "ISO file not found: ${ISO_PATH}"
    command -v qemu-system-x86_64 >/dev/null 2>&1 || die "qemu-system-x86_64 not found in PATH"
fi

# Detect KVM availability
USE_KVM=0
if [[ "${NO_KVM}" -eq 0 && -r /dev/kvm && -w /dev/kvm ]]; then
    USE_KVM=1
fi

TMP_VARS=""
cleanup() {
    if [[ -n "${TMP_VARS}" && -f "${TMP_VARS}" ]]; then
        rm -f "${TMP_VARS}"
    fi
}
trap cleanup EXIT

find_ovmf() {
    local code vars
    local pairs=(
        "/usr/share/edk2/x64/OVMF_CODE.4m.fd:/usr/share/edk2/x64/OVMF_VARS.4m.fd"
        "/usr/share/edk2-ovmf/x64/OVMF_CODE.4m.fd:/usr/share/edk2-ovmf/x64/OVMF_VARS.4m.fd"
        "/usr/share/edk2-ovmf/x64/OVMF_CODE.fd:/usr/share/edk2-ovmf/x64/OVMF_VARS.fd"
        "/usr/share/OVMF/OVMF_CODE_4M.fd:/usr/share/OVMF/OVMF_VARS_4M.fd"
        "/usr/share/OVMF/OVMF_CODE.fd:/usr/share/OVMF/OVMF_VARS.fd"
        "/usr/share/edk2/ovmf/OVMF_CODE.fd:/usr/share/edk2/ovmf/OVMF_VARS.fd"
        "/usr/share/qemu/ovmf-x86_64-code.bin:/usr/share/qemu/ovmf-x86_64-vars.bin"
    )
    for pair in "${pairs[@]}"; do
        code="${pair%%:*}"
        vars="${pair#*:}"
        if [[ -f "${code}" && -f "${vars}" ]]; then
            printf '%s:%s\n' "${code}" "${vars}"
            return 0
        fi
    done
    return 1
}

QEMU_CMD=(
    qemu-system-x86_64
    -name "Karta Live Showcase"
)

if [[ "${USE_KVM}" -eq 1 ]]; then
    QEMU_CMD+=(-machine "type=q35,accel=kvm" -cpu host)
else
    QEMU_CMD+=(-machine "type=q35" -cpu max)
fi

QEMU_CMD+=(
    -smp "${CPUS}"
    -m "${RAM}"
    -cdrom "${ISO_PATH}"
    -boot d
    -nic user,model=virtio-net-pci
    -device virtio-keyboard-pci
    -device virtio-tablet-pci
    -device intel-hda
    -device hda-duplex
)

if [[ "${USE_UEFI}" -eq 1 ]]; then
    OVMF_PAIR="$(find_ovmf || true)"
    if [[ -n "${OVMF_PAIR}" ]]; then
        OVMF_CODE="${OVMF_PAIR%%:*}"
        OVMF_VARS_SRC="${OVMF_PAIR#*:}"
        if [[ "${DRY_RUN}" -eq 1 ]]; then
            OVMF_VARS_USE="/tmp/karta-ovmf-vars.fd"
        else
            TMP_VARS="$(mktemp -t karta-ovmf-vars.XXXXXX.fd)"
            cp "${OVMF_VARS_SRC}" "${TMP_VARS}"
            OVMF_VARS_USE="${TMP_VARS}"
        fi
    else
        if [[ "${DRY_RUN}" -eq 1 ]]; then
            warn "OVMF firmware not installed locally; showing standard Arch path in --dry-run."
            OVMF_CODE="/usr/share/edk2/x64/OVMF_CODE.4m.fd"
            OVMF_VARS_USE="/tmp/karta-ovmf-vars.fd"
        else
            die "OVMF UEFI firmware not found. Install 'edk2-ovmf' (Arch/Fedora) or 'ovmf' (Debian/Ubuntu)."
        fi
    fi
    QEMU_CMD+=(
        -drive "if=pflash,format=raw,readonly=on,file=${OVMF_CODE}"
        -drive "if=pflash,format=raw,file=${OVMF_VARS_USE}"
    )
fi

if [[ "${GL_MODE}" == "on" ]]; then
    QEMU_CMD+=(-device "virtio-vga-gl,xres=1280,yres=720")
    if [[ "${DUAL_MONITOR}" -eq 1 ]]; then
        QEMU_CMD+=(-device "virtio-gpu-gl-pci,xres=720,yres=1080")
    fi
    case "${DISPLAY_BACKEND}" in
        gtk)   QEMU_CMD+=(-display "gtk,gl=on,grab-on-hover=off") ;;
        sdl)   QEMU_CMD+=(-display "sdl,gl=on") ;;
        spice) QEMU_CMD+=(-display "spice-app,gl=on") ;;
        vnc)   QEMU_CMD+=(-vnc ":0") ;;
    esac
else
    QEMU_CMD+=(-device "virtio-vga,xres=1280,yres=720")
    if [[ "${DUAL_MONITOR}" -eq 1 ]]; then
        QEMU_CMD+=(-device "virtio-gpu-pci,xres=720,yres=1080")
    fi
    case "${DISPLAY_BACKEND}" in
        gtk)   QEMU_CMD+=(-display "gtk,gl=off,grab-on-hover=off") ;;
        sdl)   QEMU_CMD+=(-display "sdl,gl=off") ;;
        spice) QEMU_CMD+=(-display "spice-app,gl=off") ;;
        vnc)   QEMU_CMD+=(-vnc ":0") ;;
    esac
fi

if [[ "${DRY_RUN}" -eq 1 ]]; then
    printf '%q ' "${QEMU_CMD[@]}"
    printf '\n'
    exit 0
fi

exec "${QEMU_CMD[@]}"
