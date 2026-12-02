{
  description = "Development environment for PNB";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-26.11";
    flake-utils.url = "github:numtide/flake-utils";
  };

  outputs = { self, nixpkgs, flake-utils }:
    flake-utils.lib.eachDefaultSystem (system:
      let
        pkgs = nixpkgs.legacyPackages.${system};
        runtimeLibs = with pkgs; [
          glfw3
          glew
          libx11
          libGL
          alsa-lib
        ];
      in
      {
        devShells.default = pkgs.mkShell {
          packages = runtimeLibs ++ (with pkgs; [
            clang-tools
            python3
          ]);

          LD_LIBRARY_PATH = pkgs.lib.makeLibraryPath runtimeLibs;
        };

        devShells.wasm = pkgs.mkShellNoCC {
          packages = with pkgs; [
            emscripten
            gnumake
            python3
          ];
        };
      }
    );
}
