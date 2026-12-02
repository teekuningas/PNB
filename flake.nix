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
        runtimeLibs = with pkgs; [
          glfw3
          glew
          libx11
          libGL
          alsa-lib
        ];
        audioDlopenLibs = with pkgs; [
          alsa-lib
          libpulseaudio
        ];
        pnb = pkgs.stdenv.mkDerivation {
          pname = "pnb";
          version = "1.5";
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
              --prefix LD_LIBRARY_PATH : "${pkgs.lib.makeLibraryPath (runtimeLibs ++ audioDlopenLibs)}"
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
