{
  lib,
  pkgs,
  hyprland ? pkgs.hyprland,
  src ? ../.,
  version ? "0.1.0",
}:
let
  # Use Hyprland's exact compiler stdenv and dependency tree to preserve C++ ABI
  # compatibility with the running compositor.
  stdenv = hyprland.stdenv or pkgs.gccStdenv;
  hyprlandInputs = hyprland.buildInputs or [ ];
  hasLua = lib.any (p: lib.isDerivation p && (p.pname or "") == "lua") hyprlandInputs;

  karta = stdenv.mkDerivation {
    pname = "karta";
    inherit version src;

    nativeBuildInputs = [
      pkgs.cmake
      pkgs.pkg-config
    ];

    buildInputs = [
      hyprland
      pkgs.spdlog
      pkgs.fmt
      pkgs.pixman
      pkgs.libdrm
    ]
    ++ hyprlandInputs
    ++ lib.optional (!hasLua) pkgs.lua5_4;

    cmakeFlags = [
      "-DCMAKE_BUILD_TYPE=Release"
      "-DBUILD_TESTING=OFF"
    ];

    installPhase = ''
      runHook preInstall

      # Install as lib/libkarta.so to match Home Manager's Hyprland plugin
      # convention (`lib/lib<pname>.so`), and keep lib/karta.so as a symlink
      # for direct Lua `hl.plugin.load(...)` references.
      install -Dm755 karta.so "$out/lib/libkarta.so"
      ln -s libkarta.so "$out/lib/karta.so"

      if [ -f ../examples/karta-preset.lua ]; then
        install -Dm644 ../examples/karta-preset.lua "$out/share/karta/lua/karta-preset.lua"
      fi
      install -Dm644 ../examples/karta-layout.lua "$out/share/karta/lua/karta-layout.lua"
      install -Dm644 ../scripts/completions/hsctl.fish "$out/share/fish/vendor_completions.d/hsctl.fish"
      install -Dm644 ../LICENSE "$out/share/licenses/karta/LICENSE"

      runHook postInstall
    '';

    meta = {
      description = "Scrolling, card-stacking, 2D multi-monitor layout plugin for Hyprland";
      homepage = "https://github.com/86kkd/Karta";
      license = lib.licenses.mit;
      platforms = lib.platforms.linux;
    };
  };

  karta-session = pkgs.stdenvNoCC.mkDerivation {
    pname = "karta-session";
    inherit version src;

    nativeBuildInputs = [ pkgs.makeWrapper ];
    buildInputs = [ pkgs.python3 ];

    dontConfigure = true;
    dontBuild = true;

    installPhase = ''
      runHook preInstall

      install -Dm755 scripts/karta-session "$out/bin/karta-session"
      patchShebangs "$out/bin/karta-session"
      wrapProgram "$out/bin/karta-session" \
        --suffix PATH : "${
          lib.makeBinPath [
            hyprland
            pkgs.libnotify
            pkgs.systemd
          ]
        }"

      install -Dm644 examples/session/session-rules.toml \
        "$out/share/karta/session-rules.toml"

      install -Dm644 examples/session/karta-session.lua \
        "$out/share/karta/lua/karta-session.lua"
      substituteInPlace "$out/share/karta/lua/karta-session.lua" \
        --replace-fail 'os.getenv("HOME") .. "/.local/bin/karta-session"' "\"$out/bin/karta-session\""

      install -Dm644 examples/session/karta-session-autosave.service \
        "$out/lib/systemd/user/karta-session-autosave.service"
      substituteInPlace "$out/lib/systemd/user/karta-session-autosave.service" \
        --replace-fail "%h/.local/bin/karta-session" "$out/bin/karta-session"

      install -Dm644 examples/session/karta-session-autosave.timer \
        "$out/lib/systemd/user/karta-session-autosave.timer"

      install -Dm644 examples/session/karta-session-pre-shutdown.service \
        "$out/lib/systemd/user/karta-session-pre-shutdown.service"
      substituteInPlace "$out/lib/systemd/user/karta-session-pre-shutdown.service" \
        --replace-fail "%h/.local/bin/karta-session" "$out/bin/karta-session" \
        --replace-fail "/usr/bin/true" "${pkgs.coreutils}/bin/true"

      install -Dm644 LICENSE "$out/share/licenses/karta-session/LICENSE"

      runHook postInstall
    '';

    meta = {
      description = "Cross-reboot session save and restore CLI for Karta (Hyprland)";
      homepage = "https://github.com/86kkd/Karta";
      license = lib.licenses.mit;
      platforms = lib.platforms.linux;
      mainProgram = "karta-session";
    };
  };

  karta-try = pkgs.stdenvNoCC.mkDerivation {
    pname = "karta-try";
    inherit version src;

    buildInputs = [
      pkgs.bash
      pkgs.python3
    ];

    dontConfigure = true;
    dontBuild = true;

    installPhase = ''
      runHook preInstall

      mkdir -p \
        "$out/bin" \
        "$out/libexec/karta/scripts" \
        "$out/libexec/karta/examples" \
        "$out/libexec/karta/Release"

      ln -s "${karta}/lib/libkarta.so" "$out/libexec/karta/Release/karta.so"
      if [ -f "${karta}/share/karta/lua/karta-preset.lua" ]; then
        ln -s "${karta}/share/karta/lua/karta-preset.lua" "$out/libexec/karta/examples/karta-preset.lua"
      fi
      ln -s "${karta}/share/karta/lua/karta-layout.lua" "$out/libexec/karta/examples/karta-layout.lua"

      if [ -f scripts/karta-try ]; then
        install -Dm755 scripts/karta-try "$out/libexec/karta/scripts/karta-try"
        patchShebangs "$out/libexec/karta/scripts/karta-try"
      else
        printf '#!%s\necho %s >&2\nexit 1\n' \
          "${pkgs.bash}/bin/bash" \
          '"karta-try: scripts/karta-try is not present in this source revision."' \
          > "$out/libexec/karta/scripts/karta-try"
        chmod 755 "$out/libexec/karta/scripts/karta-try"
      fi

      cat > "$out/bin/karta-try" <<'EOF'
      #!${pkgs.bash}/bin/bash
      set -euo pipefail
      export PATH="$PATH:${
        lib.makeBinPath [
          hyprland
          pkgs.kitty
          pkgs.coreutils
          pkgs.gnused
          pkgs.gnugrep
          pkgs.gawk
          pkgs.findutils
          pkgs.jq
          pkgs.python3
        ]
      }"
      export KARTA_PLUGIN="''${KARTA_PLUGIN:-${karta}/lib/libkarta.so}"
      export KARTA_PRESET="''${KARTA_PRESET:-${karta}/share/karta/lua/karta-preset.lua}"

      has_plugin_or_help=0
      for arg in "$@"; do
        case "$arg" in
          --plugin|--plugin=*|-h|--help)
            has_plugin_or_help=1
            break
            ;;
        esac
      done

      if [ "$has_plugin_or_help" -eq 0 ]; then
        exec "@out@/libexec/karta/scripts/karta-try" --plugin "${karta}/lib/libkarta.so" "$@"
      else
        exec "@out@/libexec/karta/scripts/karta-try" "$@"
      fi
      EOF
      chmod 755 "$out/bin/karta-try"
      substituteInPlace "$out/bin/karta-try" \
        --replace-fail "@out@" "$out"

      install -Dm644 LICENSE "$out/share/licenses/karta-try/LICENSE"

      runHook postInstall
    '';

    meta = {
      description = "Zero-intrusion nested Hyprland 0.57 sandbox launcher for Karta";
      homepage = "https://github.com/86kkd/Karta";
      license = lib.licenses.mit;
      platforms = lib.platforms.linux;
      mainProgram = "karta-try";
    };
  };
in
{
  inherit
    karta
    karta-session
    karta-try
    ;
}
