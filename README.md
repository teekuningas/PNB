# PNB

Suomalaista pesäpalloa tietokoneella vuodesta 2013. Pelissä voi pelata yksittäisiä otteluita tekoälyä tai toista pelaajaa vastaan samalla näppäimistöllä. Pelissä on myös turnausmoodi.

## Pelaaminen

- **Windows:** Lataa uusin julkaisu tämän GitHub-sivun **Releases**-osiosta, pura paketti ja käynnistä `PNB.exe`.
- **Linux / NixOS (Nix flakes):** Aja suoraan komennolla `nix run github:teekuningas/PNB` tai asenna pysyvästi komennolla `nix profile install github:teekuningas/PNB` (käynnistyy komennolla `pnb`).

Pelin päävalikon **Ohjeet**-osiosta löydät ohjeet lyömiseen, etenemiseen, syöttämiseen ja ulkopeliin.

### Oletusnäppäimet

| Toiminto | Pelaaja 1 | Pelaaja 2 |
|---|---|---|
| Suunnat / pesät | Nuolinäppäimet | `W`, `A`, `S`, `D` |
| 1. toimintanäppäin | `Enter` | `Välilyönti` |
| 2. toimintanäppäin | `Oikea Shift` | `Vasen Shift` |
| Sivuaskel (lyönnin suuntaus) | `,` / `.` | `Q` / `E` |
| Tauko | `Esc` | `Esc` |

Näppäimiä voi muokata tiedostossa `data/controls.cfg` ja joukkueita tiedostossa `data/teams.xml`.

### Joukkueet ja pelaajat

Pelaajien sukunimet eivät kuvaa yksittäisiä oikeita henkilöitä, vaan ne kunnioittavat kunkin paikkakunnan ja seuran yhteistä perinnettä ja henkeä.

---

## English

PNB ("Not Baseball") is a pesäpallo (Finnish baseball) game, in development since 2013. Play single matches against the AI or a friend on the same keyboard, or enter an 8-team Cup tournament. The interface is available in Finnish and English.

### Playing

- **Windows:** Download the latest build from the **Releases** section on GitHub (`https://github.com/teekuningas/PNB`), unzip it, and run `PNB.exe`.
- **Linux / NixOS (Nix flakes):** Run directly with `nix run github:teekuningas/PNB`, or install into your profile with `nix profile install github:teekuningas/PNB` (then run `pnb`).

Full instructions for batting, running, pitching, and fielding are built into the **Help** menu.

### Default controls

| Action | Player 1 | Player 2 |
|---|---|---|
| Directions / bases | Arrow keys | `W`, `A`, `S`, `D` |
| Action | `Enter` | `Space` |
| Second action | `Right Shift` | `Left Shift` |
| Strafe (batting aim) | `,` / `.` | `Q` / `E` |
| Pause | `Esc` | `Esc` |

Controls can be customized in `data/controls.cfg` and teams/rosters in `data/teams.xml`.

### Teams and players

Player surnames do not depict specific real people; they honor the shared heritage and spirit of each municipality and club.

---

## Building from source

The build and test toolchain is provided by Nix (`flake.nix`):

```bash
nix develop --command make main                                    # build desktop binary
./main --windowed                                                  # run windowed (--lang fi|en, --no-sound)
nix develop --command make check                                   # build, run all test suites, and check guardrails
nix develop .#wasm --command make -f Makefile.release.wasm         # build WebAssembly browser bundle (dist/web/)
```

See [LICENSE](LICENSE) and [COPYING](COPYING) for licensing details (source code GPL-3.0-or-later, game assets CC-BY-NC-SA-4.0). Source code is available at <https://github.com/teekuningas/PNB>.
