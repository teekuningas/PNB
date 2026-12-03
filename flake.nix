{
  description = "PNB — Finnish pesäpallo game";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-26.11";
    flake-utils.url = "github:numtide/flake-utils";
  };

  outputs = { self, nixpkgs, flake-utils }:
    flake-utils.lib.eachDefaultSystem (system:
      let
        pkgs = import nixpkgs {
          inherit system;
          # Allow only this package's own CC-BY-NC-SA-4.0 game assets while keeping
          # all nixpkgs build/runtime dependencies strictly free software.
          config.allowUnfreePredicate = pkg: nixpkgs.lib.getName pkg == "pnb";
        };
        # Linked at build time; the binary finds them through its ELF RUNPATH.
        runtimeLibs = with pkgs; [
          glfw3
          glew
          libGL
        ];
        # miniaudio dlopen()s its audio backends at runtime, so RUNPATH cannot carry them.
        audioDlopenLibs = with pkgs; [
          alsa-lib
          libpulseaudio
        ];
        # One home for the release number: src/include/version.h.
        version = builtins.head (
          builtins.match ".*#define PNB_VERSION \"([^\"]+)\".*" (builtins.readFile ./src/include/version.h)
        );
        pnb = pkgs.stdenv.mkDerivation {
          pname = "pnb";
          inherit version;
          src = self;

          nativeBuildInputs = with pkgs; [
            makeWrapper
          ];

          buildInputs = runtimeLibs;

          buildPhase = ''
            runHook preBuild
            make -j$NIX_BUILD_CORES main
            runHook postBuild
          '';

          installPhase = ''
            runHook preInstall
            mkdir -p "$out/bin" "$out/libexec" "$out/share/pnb"
            install -m 755 main "$out/libexec/pnb"
            cp -r data "$out/share/pnb/"
            cp LICENSE COPYING README.md "$out/share/pnb/"
            makeWrapper "$out/libexec/pnb" "$out/bin/pnb" \
              --chdir "$out/share/pnb" \
              --suffix LD_LIBRARY_PATH : "${pkgs.lib.makeLibraryPath audioDlopenLibs}"
            runHook postInstall
          '';

          meta = with pkgs.lib; {
            description = "PNB (\"Not Baseball\") — Finnish pesäpallo game";
            homepage = "https://github.com/teekuningas/PNB";
            license = [ licenses.gpl3Plus licenses.cc-by-nc-sa-40 ];
            platforms = platforms.linux;
            mainProgram = "pnb";
          };
        };
      in
      {
        packages = {
          inherit pnb;
          default = pnb;
        };

        checks = {
          build = pnb;
        };

        devShells.default = pkgs.mkShell {
          packages = runtimeLibs ++ (with pkgs; [
            clang-tools
            python3
          ]);

          LD_LIBRARY_PATH = pkgs.lib.makeLibraryPath (runtimeLibs ++ audioDlopenLibs);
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
