{ pkgs ? import <nixpkgs> { } }:

pkgs.mkShell {
  nativeBuildInputs = [
    pkgs.cmake
    pkgs.pkg-config
  ];

  buildInputs =
    pkgs.lib.optionals pkgs.stdenv.hostPlatform.isDarwin [ pkgs.libao ]
    ++ pkgs.lib.optionals pkgs.stdenv.hostPlatform.isLinux [ pkgs.libpulseaudio ];
}
