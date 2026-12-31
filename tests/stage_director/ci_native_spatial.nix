let
  flake = builtins.getFlake (toString ../..);
  pkgs = flake.inputs.nixpkgs.legacyPackages.x86_64-linux;
in {
  compositor = flake.packages.x86_64-linux.swayfx-unwrapped-git.overrideAttrs (old: {
    mesonFlags = (old.mesonFlags or []) ++ [ "-Dsd-ci-native-spatial-observe=true" ];
  });
  client = pkgs.stdenv.mkDerivation {
    pname = "stage-director-native-spatial-client";
    version = "1";
    dontUnpack = true;
    strictDeps = true;
    nativeBuildInputs = [ pkgs.pkg-config pkgs.wayland-scanner ];
    buildInputs = [ pkgs.wayland pkgs.wayland-protocols ];
    buildPhase = ''
      wayland-scanner client-header ${../../protocols/wlr-layer-shell-unstable-v1.xml} wlr-layer-shell-unstable-v1-client-protocol.h
      wayland-scanner private-code ${../../protocols/wlr-layer-shell-unstable-v1.xml} layer-protocol.c
      wayland-scanner private-code ${pkgs.wayland-protocols}/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml xdg-shell-protocol.c
      $CC -std=c11 -Wall -Wextra -Werror -pedantic -I. \
        ${./ci_native_spatial_client.c} layer-protocol.c xdg-shell-protocol.c \
        $(pkg-config --cflags --libs wayland-client) -o sd-native-spatial-client
    '';
    installPhase = ''
      mkdir -p "$out/bin"
      cp sd-native-spatial-client "$out/bin/"
    '';
  };
}
