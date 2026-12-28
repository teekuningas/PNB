# PNB

Suomalaista pesäpalloa vuodesta 2013. Reaaliaikainen ja taktinen peli, jonka alkuun pääsee helposti.
Ilmainen selaimella, puhelimella ja tietokoneella, yksin tai kaksin.

*Finnish pesäpallo since 2013. A real-time, tactical game that is simple to pick up.
Free and open source, for browser, phone and computer, solo or with a friend.*

[![PNB](https://pesis.suvannossa.fi/screenshot.png)](https://pesis.suvannossa.fi/)

## Play

- **Browser:** <https://pesis.suvannossa.fi/>
- **Windows:** unzip the [latest release](https://github.com/teekuningas/PNB/releases/latest) and run `PNB.exe`
- **Linux (Nix):** `nix run github:teekuningas/PNB`

The game teaches itself under **Ohjeet** (Help), in Finnish and in English.

## Develop

```bash
nix develop --command make main     # build, then ./main --windowed
nix develop --command make check    # every test
nix develop .#wasm --command make -f Makefile.release.wasm serve    # the browser version, on port 7777
```

## License

Code is [GPL-3.0-or-later](COPYING), game assets are CC-BY-NC-SA-4.0. Details are in [LICENSE](LICENSE).
