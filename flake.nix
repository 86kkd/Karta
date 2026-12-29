{
  description = "Karta: scrolling, card-stacking, 2D multi-monitor layout plugin for Hyprland";

  inputs = {
    hyprland.url = "github:hyprwm/Hyprland";
    # Follow Hyprland's pinned nixpkgs by default so the C++ compiler/stdenv ABI
    # matches Hyprland and downstream flakes can reuse hyprland.cachix.org.
    nixpkgs.follows = "hyprland/nixpkgs";
  };

  outputs =
    {
      self,
      nixpkgs,
      hyprland,
    }:
    let
      systems = [
        "x86_64-linux"
        "aarch64-linux"
      ];
      forAllSystems = nixpkgs.lib.genAttrs systems;
      pkgsFor = system: nixpkgs.legacyPackages.${system};
      version = "0.1.0-git+${self.shortRev or self.dirtyShortRev or "dirty"}";
    in
    {
      packages = forAllSystems (
        system:
        let
          pkgs = pkgsFor system;
          kartaPackages = import ./nix/package.nix {
            inherit pkgs version;
            lib = pkgs.lib;
            hyprland = hyprland.packages.${system}.hyprland;
            src = self;
          };
        in
        kartaPackages
        // {
          default = kartaPackages.karta;
        }
      );

      apps = forAllSystems (
        system:
        let
          tryApp = {
            type = "app";
            program = nixpkgs.lib.getExe self.packages.${system}.karta-try;
          };
        in
        {
          try = tryApp;
          karta-session = {
            type = "app";
            program = nixpkgs.lib.getExe self.packages.${system}.karta-session;
          };
          default = tryApp;
        }
      );

      checks = forAllSystems (system: {
        inherit (self.packages.${system})
          karta
          karta-session
          karta-try
          ;
      });

      devShells = forAllSystems (
        system:
        let
          pkgs = pkgsFor system;
          hyprlandPkg = hyprland.packages.${system}.hyprland;
        in
        {
          default = pkgs.mkShell.override { stdenv = hyprlandPkg.stdenv or pkgs.gccStdenv; } {
            inputsFrom = [ self.packages.${system}.karta ];
            packages = [
              pkgs.cmake
              pkgs.pkg-config
              pkgs.gnumake
              pkgs.lua5_4
              pkgs.python3
              pkgs.nodejs
              pkgs.jq
              pkgs.shellcheck
            ];
          };
        }
      );

      homeManagerModules =
        let
          kartaModule = import ./nix/hm-module.nix self;
        in
        {
          karta = kartaModule;
          default = kartaModule;
        };

      overlays.default = final: _prev: {
        inherit (self.packages.${final.stdenv.hostPlatform.system})
          karta
          karta-session
          karta-try
          ;
      };
    };
}
