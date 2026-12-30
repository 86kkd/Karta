#!/usr/bin/env bash
# Stage, validate, and build the Karta Live Showcase Archiso image.
#
# Output artifact convention:
#   karta-live-showcase-<version>-x86_64.iso
#   SHA256SUMS

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
PROFILE_SRC="${REPO_ROOT}/iso/archiso"

ISO_VERSION="${KARTA_ISO_VERSION:-$(date +%Y.%m.%d)}"
OUT_DIR="${REPO_ROOT}/iso/out"
WORK_DIR=""
STAGE_ONLY_DIR=""
PLUGIN_PATH=""
SKIP_BUILD=0
KEEP_WORK=0

usage() {
    cat <<'EOF'
Usage: build-iso.sh [OPTIONS]

Build the Karta Live Showcase ISO using Archiso (mkarchiso), or stage and
validate the complete Archiso profile without requiring root or mkarchiso.

Options:
  --version <ver>      ISO version suffix (default: YYYY.MM.DD or $KARTA_ISO_VERSION)
  --out-dir <dir>      Output directory for ISO and SHA256SUMS (default: iso/out)
  --work-dir <dir>     mkarchiso work directory (default: temporary directory)
  --stage-only <dir>   Stage profile + plugin + assets + validation into <dir> and exit 0
  --plugin <path>      Use prebuilt karta.so instead of compiling from source
  --skip-build         Skip CMake compilation (reuse Release/Debug karta.so if found)
  --keep-work          Keep temporary work/staging directories on exit
  -h, --help           Show this help message
EOF
}

log() {
    printf '[build-iso] %s\n' "$*"
}

warn() {
    printf '[build-iso] WARNING: %s\n' "$*" >&2
}

die() {
    printf '[build-iso] ERROR: %s\n' "$*" >&2
    exit 1
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --version)
            [[ $# -ge 2 ]] || die "--version requires an argument"
            ISO_VERSION="$2"
            shift 2
            ;;
        --out-dir)
            [[ $# -ge 2 ]] || die "--out-dir requires an argument"
            OUT_DIR="$2"
            shift 2
            ;;
        --work-dir)
            [[ $# -ge 2 ]] || die "--work-dir requires an argument"
            WORK_DIR="$2"
            shift 2
            ;;
        --stage-only)
            [[ $# -ge 2 ]] || die "--stage-only requires a directory path"
            STAGE_ONLY_DIR="$2"
            shift 2
            ;;
        --plugin)
            [[ $# -ge 2 ]] || die "--plugin requires a file path"
            PLUGIN_PATH="$2"
            shift 2
            ;;
        --skip-build)
            SKIP_BUILD=1
            shift
            ;;
        --keep-work)
            KEEP_WORK=1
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

[[ -d "${PROFILE_SRC}" ]] || die "Archiso profile directory not found: ${PROFILE_SRC}"

TMP_ROOT="$(mktemp -d -t karta-iso-build.XXXXXX)"
cleanup() {
    if [[ "${KEEP_WORK}" -eq 0 && -n "${TMP_ROOT}" && -d "${TMP_ROOT}" ]]; then
        rm -rf "${TMP_ROOT}"
    fi
}
trap cleanup EXIT

if [[ -n "${STAGE_ONLY_DIR}" ]]; then
    STAGE_DIR="${STAGE_ONLY_DIR}"
    rm -rf "${STAGE_DIR}"
    mkdir -p "${STAGE_DIR}"
else
    STAGE_DIR="${TMP_ROOT}/profile"
    mkdir -p "${STAGE_DIR}"
fi

if [[ -z "${WORK_DIR}" ]]; then
    WORK_DIR="${TMP_ROOT}/work"
fi

log "Staging Archiso profile from ${PROFILE_SRC} -> ${STAGE_DIR}"
cp -a "${PROFILE_SRC}/." "${STAGE_DIR}/"

# Ensure airootfs scripts have executable bits on host too (profiledef.sh also enforces them)
chmod 0755 \
    "${STAGE_DIR}/airootfs/usr/local/bin/karta-live-session" \
    "${STAGE_DIR}/airootfs/usr/local/bin/karta-live-tour" \
    "${STAGE_DIR}/airootfs/usr/local/bin/karta-launch-tour-workspace" \
    "${STAGE_DIR}/airootfs/usr/local/bin/karta-demo-panel" \
    "${STAGE_DIR}/airootfs/usr/local/bin/karta-generate-wallpaper"

# 1. Build or locate karta.so
RESOLVED_PLUGIN=""
if [[ -n "${PLUGIN_PATH}" ]]; then
    [[ -f "${PLUGIN_PATH}" ]] || die "Specified --plugin does not exist: ${PLUGIN_PATH}"
    RESOLVED_PLUGIN="${PLUGIN_PATH}"
    log "Using specified plugin: ${RESOLVED_PLUGIN}"
elif [[ "${SKIP_BUILD}" -eq 0 ]]; then
    command -v cmake >/dev/null 2>&1 || die "cmake is required to compile karta.so (or pass --plugin / --skip-build)"
    BUILD_DIR="${TMP_ROOT}/cmake-release"
    JOBS="$(nproc 2>/dev/null || printf '4')"
    log "Compiling Release/karta.so against system Hyprland headers (jobs=${JOBS})..."
    cmake -S "${REPO_ROOT}" -B "${BUILD_DIR}" \
        -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_TESTING=OFF
    cmake --build "${BUILD_DIR}" -j "${JOBS}"
    RESOLVED_PLUGIN="${BUILD_DIR}/karta.so"
    [[ -f "${RESOLVED_PLUGIN}" ]] || die "Expected built plugin at ${RESOLVED_PLUGIN}"
else
    for candidate in "${REPO_ROOT}/Release/karta.so" "${REPO_ROOT}/Debug/karta.so" "${REPO_ROOT}/karta.so"; do
        if [[ -f "${candidate}" ]]; then
            RESOLVED_PLUGIN="${candidate}"
            break
        fi
    done
    if [[ -n "${RESOLVED_PLUGIN}" ]]; then
        log "Reusing existing plugin (--skip-build): ${RESOLVED_PLUGIN}"
    elif [[ -n "${STAGE_ONLY_DIR}" ]]; then
        warn "No prebuilt karta.so found under Release/ or Debug/; staging profile without binary plugin (--stage-only --skip-build)."
    else
        die "No prebuilt karta.so found; omit --skip-build or provide --plugin PATH"
    fi
fi

if [[ -n "${RESOLVED_PLUGIN}" ]]; then
    mkdir -p "${STAGE_DIR}/airootfs/usr/lib/hyprland/plugins"
    install -m 0755 "${RESOLVED_PLUGIN}" "${STAGE_DIR}/airootfs/usr/lib/hyprland/plugins/karta.so"
fi

# 2. Stage repo companion scripts, session rules, and Lua preset
[[ -f "${REPO_ROOT}/scripts/karta-session" ]] || die "Missing scripts/karta-session"
mkdir -p "${STAGE_DIR}/airootfs/usr/local/bin"
install -m 0755 "${REPO_ROOT}/scripts/karta-session" "${STAGE_DIR}/airootfs/usr/local/bin/karta-session"

[[ -f "${REPO_ROOT}/examples/session/session-rules.toml" ]] || die "Missing examples/session/session-rules.toml"
mkdir -p "${STAGE_DIR}/airootfs/usr/share/karta" "${STAGE_DIR}/airootfs/etc/skel/.config/karta"
install -m 0644 "${REPO_ROOT}/examples/session/session-rules.toml" "${STAGE_DIR}/airootfs/usr/share/karta/session-rules.toml"
install -m 0644 "${REPO_ROOT}/examples/session/session-rules.toml" "${STAGE_DIR}/airootfs/etc/skel/.config/karta/session-rules.toml"

mkdir -p "${STAGE_DIR}/airootfs/usr/share/karta/lua"
if [[ -f "${REPO_ROOT}/examples/karta-preset.lua" ]]; then
    log "Staging examples/karta-preset.lua -> /usr/share/karta/lua/karta-preset.lua"
    install -m 0644 "${REPO_ROOT}/examples/karta-preset.lua" "${STAGE_DIR}/airootfs/usr/share/karta/lua/karta-preset.lua"
else
    log "examples/karta-preset.lua not present yet; hyprland.lua will use its built-in inline fallback."
fi

for extra_lua in "${REPO_ROOT}/examples/karta-layout.lua" "${REPO_ROOT}/examples/session/karta-session.lua"; do
    if [[ -f "${extra_lua}" ]]; then
        install -m 0644 "${extra_lua}" "${STAGE_DIR}/airootfs/usr/share/karta/lua/$(basename "${extra_lua}")"
    fi
done

# 3. Generate pre-baked dark-aurora PNG wallpaper
WALLPAPER_OUT="${STAGE_DIR}/airootfs/usr/share/karta/wallpapers/karta-aurora.png"
log "Generating dark-aurora wallpaper -> ${WALLPAPER_OUT}"
python3 "${STAGE_DIR}/airootfs/usr/local/bin/karta-generate-wallpaper" \
    --width 1920 \
    --height 1080 \
    --output "${WALLPAPER_OUT}"

# 4. Validate staged shell profile and Hyprland 0.57 Lua config
log "Validating profiledef.sh syntax..."
bash -n "${STAGE_DIR}/profiledef.sh"

LUA_BIN=""
if command -v lua5.4 >/dev/null 2>&1; then
    LUA_BIN="lua5.4"
elif command -v lua >/dev/null 2>&1; then
    LUA_BIN="lua"
fi

STAGED_HYPR_LUA="${STAGE_DIR}/airootfs/etc/skel/.config/hypr/hyprland.lua"
if [[ -n "${LUA_BIN}" ]]; then
    log "Validating staged hyprland.lua with ${LUA_BIN}..."
    KARTA_LUA_PATH="${STAGED_HYPR_LUA}" "${LUA_BIN}" -e '
local path = assert(os.getenv("KARTA_LUA_PATH"), "missing KARTA_LUA_PATH")
local fn, err = loadfile(path)
assert(fn, "Lua syntax error in " .. path .. ": " .. tostring(err))
local function noop() return {} end
local function dsp(name) return function(a) return { name = name, args = a } end end
hl = {
    plugin = {
        load = noop,
        karta = setmetatable({}, { __index = function() return noop end }),
    },
    monitor = noop,
    env = noop,
    config = noop,
    window_rule = noop,
    get_config = function() return "karta" end,
    curve = noop,
    animation = noop,
    bind = noop,
    unbind = noop,
    on = noop,
    exec_cmd = noop,
    dispatch = noop,
    notification = { create = noop },
    dsp = {
        exec_cmd = dsp("exec_cmd"),
        exit = dsp("exit"),
        focus = dsp("focus"),
        layout = dsp("layout"),
        window = {
            close = dsp("close"),
            float = dsp("float"),
            drag = dsp("drag"),
            resize = dsp("resize"),
            move = dsp("move"),
            swap = dsp("swap"),
            fullscreen_state = dsp("fullscreen_state"),
        },
        workspace = {
            move = dsp("move_workspace"),
        },
    },
}
fn()
'
else
    warn "lua5.4/lua not found on host; skipping Lua execution validation."
fi

if [[ -n "${STAGE_ONLY_DIR}" ]]; then
    log "Stage-only verification succeeded: ${STAGE_DIR}"
    log "  Wallpaper: $(wc -c < "${WALLPAPER_OUT}") bytes"
    log "  Plugin:    ${RESOLVED_PLUGIN:-<not built (--skip-build)>}"
    log "  Session:   ${STAGE_DIR}/airootfs/usr/local/bin/karta-session"
    exit 0
fi

# 5. Build bootable ISO via mkarchiso
[[ "${EUID}" -eq 0 ]] || die "Full ISO build requires root privileges (run with sudo, or use --stage-only DIR)."
command -v mkarchiso >/dev/null 2>&1 || die "mkarchiso not found (install the 'archiso' package on Arch Linux)."
command -v grub-mkstandalone >/dev/null 2>&1 || die "grub-mkstandalone not found (install the 'grub' package for uefi.grub)."

mkdir -p "${OUT_DIR}" "${WORK_DIR}"
OUT_DIR_ABS="$(cd "${OUT_DIR}" && pwd)"

log "Running mkarchiso (version=${ISO_VERSION})..."
KARTA_ISO_VERSION="${ISO_VERSION}" mkarchiso -v -w "${WORK_DIR}" -o "${OUT_DIR_ABS}" "${STAGE_DIR}"

EXPECTED_ISO="karta-live-showcase-${ISO_VERSION}-x86_64.iso"
if [[ ! -f "${OUT_DIR_ABS}/${EXPECTED_ISO}" ]]; then
    BUILT_ISO="$(find "${OUT_DIR_ABS}" -maxdepth 1 -type f -name 'karta-live-showcase-*.iso' | sort | tail -n 1)"
    [[ -n "${BUILT_ISO}" ]] || die "mkarchiso finished but no karta-live-showcase-*.iso found in ${OUT_DIR_ABS}"
    mv -f "${BUILT_ISO}" "${OUT_DIR_ABS}/${EXPECTED_ISO}"
fi

(
    cd "${OUT_DIR_ABS}"
    sha256sum "${EXPECTED_ISO}" > SHA256SUMS
)

log "ISO build complete!"
log "  ISO:       ${OUT_DIR_ABS}/${EXPECTED_ISO}"
log "  Checksums: ${OUT_DIR_ABS}/SHA256SUMS"
cat "${OUT_DIR_ABS}/SHA256SUMS"
