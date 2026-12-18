# PNB

Suomalaista pesäpalloa tietokoneella, selaimessa ja mobiililaitteilla vuodesta 2013. Pelaa yksittäisiä otteluita tekoälyä tai kaveria vastaan näppäimistöllä, peliohjaimella tai kosketusnäytöllä, vie seurasi Superpesis-tyylisen sarjan läpi pudotuspeleihin tai ratkaise voittaja kotiutuskilpailussa. Seurojen peliasuja ja kokoonpanoja voi muokata pelin sisällä.

**Pelaa selaimessa: <https://pesis.suvannossa.fi/>**

## Pelaaminen

- **Windows:** Lataa [uusin julkaisu](https://github.com/teekuningas/PNB/releases/latest), pura paketti ja käynnistä `PNB.exe`.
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

Näppäimet voi vaihtaa päävalikon **Ohjaimet**-näkymässä. Valikoissa 1. toiminto valitsee, 2. toiminto tai `Esc` palaa takaisin.

### Joukkueet ja pelaajat

Pelissä esiintyvät hahmot eivät koskaan perustu yksittäisiin todellisiin pelaajiin, mutta nimissä saattaa esiintyä kaikuja paikallisista pesäpallolegendoista.

---

## English

PNB ("Not Baseball") is a pesäpallo (Finnish baseball) game for desktop, browser, and mobile, in development since 2013. Play single matches against the AI or a friend on keyboard, gamepad, or touch screen, take your club through a Superpesis-style season and playoffs, or settle it in the home-run contest. Club kits and rosters can be edited in the game. The interface is available in Finnish and English.

**Play in your browser: <https://pesis.suvannossa.fi/>**

### Playing

- **Windows:** Download the [latest release](https://github.com/teekuningas/PNB/releases/latest), unzip it, and run `PNB.exe`.
- **Linux / NixOS (Nix flakes):** Run directly with `nix run github:teekuningas/PNB`, or install into your profile with `nix profile install github:teekuningas/PNB` (then run `pnb`).

Full instructions for batting, running, pitching, and fielding are built into the **Help** menu.

### Default controls

| Action | Player 1 | Player 2 |
|---|---|---|
| Directions / bases | Arrow keys | `W`, `A`, `S`, `D` |
| Action 1 | `Enter` | `Space` |
| Action 2 | `Right Shift` | `Left Shift` |
| Strafe (batting aim) | `,` / `.` | `Q` / `E` |
| Pause | `Esc` | `Esc` |

Keys can be rebound in the **Controls** menu. In menus, Action 1 selects and Action 2 or `Esc` goes back.

### Teams and players

The characters in the game are never based on specific real players, though their names may echo local pesäpallo legends.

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
