let
  flake = builtins.getFlake (toString ../../..);
  pkgs = flake.inputs.nixpkgs.legacyPackages.x86_64-linux;
in {
  quickshell = pkgs.quickshell;
  plugin = pkgs.stdenv.mkDerivation {
    pname = "native-spatial-qpa-fixture";
    version = "1";
    src = ./.;
    strictDeps = true;
    nativeBuildInputs = [ pkgs.cmake pkgs.ninja pkgs.pkg-config ];
    buildInputs = [ pkgs.qt6.qtbase pkgs.qt6.qtdeclarative pkgs.qt6.qtwayland pkgs.wayland ];
    dontWrapQtApps = true;
  };
}
