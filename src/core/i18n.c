#include "i18n.h"

#include <ctype.h>
#include <stddef.h>

#define ROSTER_NAMES_NOTE_FI                                                                                           \
    "Pelissä esiintyvät hahmot eivät koskaan perustu yksittäisiin todellisiin pelaajiin, "                             \
    "mutta nimissä saattaa esiintyä kaikuja paikallisista pesäpallolegendoista."
#define ROSTER_NAMES_NOTE_EN                                                                                           \
    "The characters in the game are never based on specific real players, "                                            \
    "though their names may echo local pesäpallo legends."

static const char* const STRINGS[LANG_COUNT][STR_COUNT] =
    {
        [LANG_FI] =
            {
                [STR_LOADING_TITLE] = "Ladataan resursseja...",
                [STR_LOADING_SUBTITLE] = "Odota hetki",
                [STR_LOADING_CREDIT] = "Erkka Heinilä 2013",

                [STR_GAME_TITLE] = "P N B",
                [STR_MENU_PLAY] = "Pikapeli",
                [STR_MENU_HOMERUN_CONTEST] = "Kotiutuskilpailu",
                [STR_MENU_SEASON] = "Sarja",
                [STR_MENU_CLUBS] = "Seurat",
                [STR_MENU_CONTROLS] = "Ohjaimet",
                [STR_MENU_HELP] = "Ohjeet",
                [STR_MENU_LANGUAGE] = "Kieli: Suomi",
                [STR_MENU_QUIT] = "Lopeta",

                [STR_SETUP_TITLE] = "Pikapeli",
                [STR_SETUP_CONTEST_TITLE] = "Kotiutuskilpailu",
                [STR_TEAM_1] = "Joukkue 1",
                [STR_TEAM_2] = "Joukkue 2",
                [STR_TOUCH_CONTROLS] = "Kosketusohjaus",
                [STR_AI] = "Tekoäly",
                [STR_INNINGS_PER_PERIOD] = "Vuoropareja jaksossa",
                [STR_PAIRS_PER_ROUND] = "Pareja kierroksella",
                [STR_SETUP_RANDOM] = "Arvo",
                [STR_SETUP_CHOOSE_SIDES] = "Valitse puolet >",
                [STR_SIDE_SELECT_TITLE] = "Puolten valinta",
                [STR_SIDE_SELECT_CONTROLLERS] = "Ohjaimet",
                [STR_SIDE_SELECT_HINT] = "Vasen / Oikea: siirrä ohjain joukkueelle",
                [STR_CHOOSE_CONTROLLER] = "Valitse ohjain",
                [STR_CHOOSE_CONTROLLER_HINT] = "Paina 1. toimintanäppäintä tai valitse ohjain listasta.",
                [STR_SIDE_SELECT_CONTINUE_LINEUP] = "Lyöntijärjestykseen >",
                [STR_SIDE_SELECT_CONTINUE_CONTEST] = "Valitse parit >",
                [STR_SIDE_SELECT_SUMMARY_NORMAL_FMT] = "%d vp / jakso",
                [STR_SIDE_SELECT_SUMMARY_CONTEST_FMT] = "%d paria / kierros",
                [STR_INPUT_SRC_KB_FMT] = "Näppäimistö %d (%s)",
                [STR_INPUT_SRC_GAMEPAD_FMT] = "Peliohjain %d",

                [STR_BATTING_ORDER_TITLE] = "Lyöntijärjestys",
                [STR_HOMERUN_CONTEST_TITLE] = "Kotiutuskilpailu",
                [STR_COL_NAME] = "Nimi",
                [STR_COL_SPEED] = "Nopeus",
                [STR_COL_POWER] = "Voima",
                [STR_COL_ROLE] = "Rooli",
                [STR_ROLE_BATTER] = "Lyöjä",
                [STR_ROLE_RUNNER] = "Etenijä",
                [STR_CONTINUE] = "Jatka",
                [STR_JOKER_SHORT] = "J",

                [STR_HUTUNKEITTO_WHO_BATS_FIRST] = "Kumpi aloittaa sisällä?",
                [STR_HUTUNKEITTO_WINNER_CHOOSES_FMT] = "%s voitti ottelun alun hutunkeiton ja valitsee.",

                [STR_GAME_OVER_TEAM_WINS_FMT] = "%s voitti!",
                [STR_GAME_OVER_MATCHUP_FMT] = "%s  -  %s",

                [STR_TEAM_MIRROR_FMT] = "%s (Joukkue %d)",

                [STR_PHASE_FIRST_PERIOD] = "1. jakso",
                [STR_PHASE_SECOND_PERIOD] = "2. jakso",
                [STR_PHASE_SUPER_INNING] = "Supervuoropari",
                [STR_PHASE_HOMERUN_CONTEST] = "Kotiutuskilpailu",
                [STR_PHASE_SCORE_FMT] = "%s   %d - %d",

                [STR_PERIOD_SUMMARY_P1_TITLE] = "1. jakso päättyi",
                [STR_PERIOD_SUMMARY_SUPER_TITLE] = "Supervuoropari!",
                [STR_PERIOD_SUMMARY_CONTEST_TITLE] = "Kotiutuskilpailu!",
                [STR_PERIOD_SUMMARY_CONTEST_ROUND_TITLE_FMT] = "Kotiutuskilpailu, %d. kierros!",

                [STR_SEASON_TITLE] = "Sarja",
                [STR_SEASON_RESUME] = "Jatka sarjaa",
                [STR_SEASON_NEW] = "Uusi sarja",
                [STR_SEASON_LOAD] = "Lataa sarja",
                [STR_SEASON_CHAMPIONS] = "Mestarit",
                [STR_HALL_EMPTY] = "Mestareita ei vielä ole. Pelaa sarja loppuun, niin sen voittajat kirjataan tänne.",
                [STR_HALL_LOAD_FAILED] = "Mestariluetteloa ei voi lukea. Tiedostoa ei ole muutettu.",
                [STR_HALL_SEASON_FMT] = "%d. kausi",
                [STR_HALL_FINAL_FMT] = "Finaali %d-%d,  hopea %s",
                [STR_HALL_BEST_FMT] = "Paras pelaaja %s  %d+%d+%d",
                [STR_HALL_OWN_CLUB] = "Oma seura",
                [STR_SEASON_KEEP_COPY] = "Tallenna kopio",
                [STR_SEASON_LOAD_TITLE] = "Lataa sarja",
                [STR_SEASON_NO_SAVES] = "Ei tallennettuja kausia.",
                [STR_SEASON_DELETE] = "Poista",
                [STR_SEASON_SAVE_FAILED] = "Tallennus epäonnistui. Yritä uudelleen.",
                [STR_SAVING] = "Tallennetaan...",
                [STR_SAVE_FAILED] = "Tallennus epäonnistui.",
                [STR_SEASON_LOAD_FAILED] = "Tallennusta ei voi lukea.",
                [STR_SEASON_SAVE_INCOMPATIBLE] = "Tallennus on eri peliversiosta.",
                [STR_SEASON_PRESET_SHORT] = "Lyhyt",
                [STR_SEASON_PRESET_LONG] = "Pitkä",
                [STR_SEASON_PRESET_PLAYOFFS] = "Pudotuspelit",
                [STR_SEASON_PRESET_CUSTOM] = "Mukautettu",
                [STR_SEASON_YOUR_CLUB] = "Oma seura",
                [STR_SEASON_FORMAT_LABEL] = "Sarjamuoto",
                [STR_SEASON_FMT_FULL] = "Runkosarja ja pudotuspelit",
                [STR_SEASON_FMT_PLAYOFFS] = "Vain pudotuspelit",
                [STR_SEASON_ROUNDS_LABEL] = "Runkosarja",
                [STR_SEASON_ROUNDS_ONCE] = "Kerran",
                [STR_SEASON_ROUNDS_TWICE] = "Kahdesti",
                [STR_SEASON_ROUNDS_SHORTENED] = "Lyhennetty",
                [STR_SEASON_MATCHES_PER_CLUB] = "Ottelua per joukkue",
                [STR_SEASON_CLUBS_LABEL] = "Joukkueita",
                [STR_SEASON_CLUB_COUNT_FMT] = "%d joukkuetta",
                [STR_SEASON_PLAYOFF_CLUBS_LABEL] = "Pudotuspeleihin",
                [STR_SEASON_SERIES_LABEL] = "Pudotuspelisarja",
                [STR_SEASON_BO1] = "Yksi ottelu",
                [STR_SEASON_BO3] = "2 voittoa",
                [STR_SEASON_BO5] = "3 voittoa",
                [STR_SEASON_START] = "Aloita sarja >",
                [STR_SEASON_PICK_CLUBS] = "Valitse seurat >",
                [STR_SEASON_PICK_CLUBS_TITLE] = "Valitse seurat",
                [STR_SEASON_PICK_COUNT_FMT] = "Valittu %d / %d",
                [STR_SEASON_TAB_STANDINGS] = "Sarjataulukko",
                [STR_SEASON_TAB_SCHEDULE] = "Otteluohjelma",
                [STR_SEASON_TAB_PLAYOFFS] = "Pudotuspelit",
                [STR_SEASON_TAB_STATS] = "Tilastot",
                [STR_SEASON_TAB_SETTINGS] = "Asetukset",
                [STR_SEASON_PLAY_MATCH] = "Pelaa ottelu >",
                [STR_SEASON_SIM_ROUND] = "Simuloi kierros >",
                [STR_SEASON_CEREMONY_BTN] = "Palkintojuhla >",
                [STR_SEASON_ROUND_FMT] = "Kierros %d / %d",
                [STR_SEASON_PLAYOFF_DAY_FMT] = "%s · %d. ottelu",
                [STR_SEASON_SCORE_LEGEND] = "s = supervuoropari · k = kotiutuskilpailu",
                [STR_SEASON_PHASE_QF] = "Puolivälierät",
                [STR_SEASON_PHASE_SF] = "Välierät",
                [STR_SEASON_PHASE_FINAL] = "Finaali",
                [STR_SEASON_PHASE_BRONZE] = "Pronssiottelu",
                [STR_SEASON_PHASE_FINALS_DAY] = "Finaali & pronssiottelu",
                [STR_SEASON_BYE_DAY] = "Lepovuoro tällä kierroksella",
                [STR_SEASON_ELIMINATED_DAY] = "Pudotuspelit jatkuvat",
                [STR_SEASON_FINISHED_BANNER_FMT] = "Mestari: %s",
                [STR_SEASON_RESEED_NOTE] = "Välierissä paras jatkoonmenijä kohtaa heikoimman",
                [STR_SEASON_PLAYOFFS_PENDING] = "Pudotuspeliparit selviävät runkosarjan jälkeen.",
                [STR_SEASON_STATS_BATTERS] = "Lyöjät",
                [STR_SEASON_STATS_RUNNERS] = "Etenijät",
                [STR_SEASON_COL_O] = "O",
                [STR_SEASON_COL_CLUB] = "Seura",
                [STR_SEASON_COL_V] = "V",
                [STR_SEASON_COL_H] = "H",
                [STR_SEASON_COL_J] = "J",
                [STR_SEASON_COL_P] = "P",
                [STR_SEASON_COL_KL] = "K+L",
                [STR_SEASON_COL_YHT] = "Yht",
                [STR_SEASON_COL_TUODUT] = "Tuodut",
                [STR_SEASON_CEREMONY_TITLE] = "SUOMEN MESTARI",
                [STR_SEASON_NO_STATS_YET] = "Tilastoja kertyy otteluiden edetessä.",
                [STR_SEASON_SLOT_REG_FMT] = "Runkosarja · Kierros %d / %d",
                [STR_SEASON_SLOT_PO_FMT] = "Pudotuspelit · %s",
                [STR_SEASON_SLOT_DONE_FMT] = "Päättynyt · Mestari: %s",
                [STR_SEASON_CREDITS] =
                    "ERITYISKIITOKSET: JUUSO HEINILÄ, PEKKA HEINILÄ, PETRI ANTTILA, MATTI PITKÄNEN, SAMI UUSITALO, "
                    "MATIAS YLI-JUUTI, VILLE VILJANMAA, PETRI MIKOLA, TUOMAS NURMELA, MIKKO SYRJÄNEN, ANTTI NIEMI, "
                    "TAHKO PIHKALA JA KOKO SUOMEN "
                    "KANSA!",

                [STR_CONTROLS_KB1] = "Näppäimistö 1",
                [STR_CONTROLS_KB2] = "Näppäimistö 2",
                [STR_CONTROLS_ROW_UP] = "Ylös (3-pesä)",
                [STR_CONTROLS_ROW_DOWN] = "Alas (kotipesä)",
                [STR_CONTROLS_ROW_LEFT] = "Vasen (1-pesä)",
                [STR_CONTROLS_ROW_RIGHT] = "Oikea (2-pesä)",
                [STR_CONTROLS_ROW_ACTION] = "1. toimintanäppäin",
                [STR_CONTROLS_ROW_SECOND] = "2. toimintanäppäin",
                [STR_CONTROLS_ROW_STRAFE_L] = "Sivuaskel vasen",
                [STR_CONTROLS_ROW_STRAFE_R] = "Sivuaskel oikea",
                [STR_CONTROLS_ROW_PAUSE] = "Tauko",
                [STR_CONTROLS_PRESS_KEY] = "Paina näppäintä...",
                [STR_CONTROLS_RESET] = "Palauta oletukset",
                [STR_CONTROLS_SAVED] = "Tallennettu",
                [STR_CONTROLS_TAB_KEYBOARD] = "Näppäimistö",
                [STR_CONTROLS_TAB_GAMEPAD] = "Peliohjain",
                [STR_CONTROLS_TAB_TOUCH] = "Kosketus",
                [STR_CONTROLS_TAB_DIAGNOSTICS] = "Diagnostiikka",
                [STR_CONTROLS_DIAG_NOTE] =
                    "Vie profiiliton laiteraportti vianmääritystä varten. Raportti ei sisällä seuroja tai "
                    "kausitallennuksia.",
                [STR_CONTROLS_DIAG_VERSION] = "Versio",
                [STR_CONTROLS_DIAG_PLATFORM] = "Alusta",
                [STR_CONTROLS_DIAG_DISPLAY] = "Näyttö",
                [STR_CONTROLS_DIAG_INPUT] = "Aktiivinen ohjain",
                [STR_CONTROLS_DIAG_STORAGE] = "Tallennuskansio",
                [STR_CONTROLS_DIAG_BROWSER_STORAGE] = "Selaimen muisti",
                [STR_DIAGNOSTICS_EXPORT] = "Vie diagnostiikka",
                [STR_DIAGNOSTICS_SAVED_FMT] = "Diagnostiikka viety: %s",
                [STR_CONTROLS_REBIND_HINT] = "Valitse rivi ja paina uutta näppäintä",
                [STR_CONTROLS_LISTEN_HINT] = "Paina uutta näppäintä  ·  Esc tai 2. toimintanäppäin peruu",
                [STR_CONTROLS_ROLE_DIRECTIONS] = "Suunnat",
                [STR_CONTROLS_ROLE_STRAFE] = "Sivuaskel",
                [STR_CONTROLS_GP_DIRECTIONS] = "Vasen tatti tai ristiohjain",
                [STR_CONTROLS_GP_ACTION] = "A tai X",
                [STR_CONTROLS_GP_SECOND] = "B tai Y",
                [STR_CONTROLS_GP_STRAFE] = "LB / RB tai oikea tatti",
                [STR_CONTROLS_GP_PAUSE] = "Start tai Select",
                [STR_CONTROLS_GP_LAYOUT_NOTE] = "PlayStation: risti = A, ympyrä = B, neliö = X, kolmio = Y",
                [STR_CONTROLS_GP_CONNECTED] = "Yhdistetyt peliohjaimet",
                [STR_CONTROLS_GP_SLOT_ON] = "Yhdistetty",
                [STR_CONTROLS_GP_SLOT_OFF] = "Ei yhdistetty",
                [STR_CONTROLS_TOUCH_DIRECTIONS] = "Ohjausristi (liu'uta peukaloa)",
                [STR_CONTROLS_TOUCH_ACTION] = "Pääpainike (esim. Lyö)",
                [STR_CONTROLS_TOUCH_SECOND] = "Toinen painike (esim. Peru)",
                [STR_CONTROLS_TOUCH_STRAFE] = "Suuntaus: < ja >",
                [STR_CONTROLS_TOUCH_PAUSE] = "Tauko-painike",
                [STR_CONTROLS_TOUCH_NOTE] =
                    "Napauta valikon painikkeita ja vieritä listoja vetämällä. Kentällä ohjausristi sekä pää- ja "
                    "toinen painike hoitavat myös valinnat, kuten lyöjän valinnan ja vapaataipaleen.",
                [STR_CONTROLS_MENU_NOTE] =
                    "Valikoissa 1. toimintanäppäin valitsee, 2. toimintanäppäin palaa ja sivuaskel vaihtaa välilehteä.",

                [STR_CLUBS_TITLE] = "Seurat",
                [STR_CLUBS_TAB_KIT] = "Seura & peliasu",
                [STR_CLUBS_TAB_ROSTER] = "Kokoonpano (12)",
                [STR_CLUBS_COPY] = "Kopioi seura",
                [STR_CLUBS_DELETE] = "Poista seura",
                [STR_CLUBS_CONFIRM_DELETE] = "Vahvista?",
                [STR_CLUBS_CONFIRM_RESET] = "Vahvista palautus?",
                [STR_CLUBS_NAME_LABEL] = "Seuran nimi",
                [STR_CLUBS_PATTERN_LABEL] = "Kuvio",
                [STR_CLUBS_PAT_SOLID] = "Yksivärinen",
                [STR_CLUBS_PAT_PINSTRIPE] = "Liituraita",
                [STR_CLUBS_PAT_HOOPS] = "Vaakaraita",
                [STR_CLUBS_PAT_WIDE] = "Leveä raita",
                [STR_CLUBS_PANTS_STRIPE] = "Housuraidat",
                [STR_CLUBS_RANDOM_COLORS] = "Satunnaiset värit",
                [STR_CLUBS_PART_JERSEY] = "Paita",
                [STR_CLUBS_PART_STRIPE] = "Raita",
                [STR_CLUBS_PART_SLEEVES] = "Hihat",
                [STR_CLUBS_PART_PANTS] = "Housut",
                [STR_CLUBS_PART_PANEL] = "Sivupaneeli",
                [STR_CLUBS_PART_HELMET] = "Kypärä",
                [STR_CLUBS_PREVIEW_PRIMARY] = "Ensisijainen asu",
                [STR_CLUBS_PREVIEW_ALTERNATE] = "Vaihtoasu",
                [STR_CLUBS_KIT_CLASH] = "Valitse selvemmin erottuvat paidat.",
                [STR_ROSTER_NAMES_NOTE] = ROSTER_NAMES_NOTE_FI,
                [STR_KEYBOARD_SPACE] = "välilyönti",
                [STR_KEYBOARD_ERASE] = "Pyyhi",
                [STR_KEYBOARD_DONE] = "Valmis",
                [STR_KEYBOARD_CANCEL] = "Peru",
                [STR_CLUBS_RESET_EDITS] = "Palauta seurat",
                [STR_CLUBS_RETRY_SAVE] = "Yritä uudelleen",
                [STR_CLUBS_EXPORT] = "Vie",
                [STR_CLUBS_IMPORT] = "Tuo",
                [STR_CLUBS_EXPORTED_FMT] = "Viety: %s",
                [STR_CLUBS_IMPORTED_FMT] = "Tuotu: %s",
                [STR_CLUBS_IMPORT_NONE] = "Ei tuotavia seuroja kansiossa export/",
                [STR_CLUBS_IMPORT_FAILED] = "Tuonti epäonnistui.",
                [STR_CLUBS_IMPORT_TITLE] = "Tuo seura",
                [STR_CLUBS_IMPORT_FOLDER_FMT] = "Kansio: %s",
                [STR_CLUBS_IMPORT_EMPTY_HINT] =
                    "Kansiossa ei ole seura-XML-tiedostoja. Vie seura tai kopioi .xml-tiedosto yllä olevaan "
                    "kansioon ja paina Päivitä.",
                [STR_CLUBS_IMPORT_REFRESH] = "Päivitä",
                [STR_CLUBS_IMPORT_CLOSE] = "Sulje",

                [STR_HELP_CONTROLS_TITLE] = "Ohjaus",
                [STR_HELP_CONTROLS_BODY] =
                    "Valitse joukkueellesi ohjain Puolten valinta -ruudussa: näppäimistö, peliohjain tai "
                    "kosketusohjain.\n\n"
                    "Liiku valikoissa näppäimistöllä tai peliohjaimella. 1. toimintanäppäin valitsee ja "
                    "2. toimintanäppäin palaa edelliseen näkymään.\n\n"
                    "Voit myös klikata tai napauttaa valikon painikkeita. Pelin kosketusohjain ei näy valikoissa.",
                [STR_HELP_BATTING_TITLE] = "Lyöminen",
                [STR_HELP_BATTING_BODY] =
                    "Voimamittari käynnistyy, kun lukkari aloittaa syöttöliikkeen. Paina 1. toimintanäppäintä "
                    "(Lyö), kun mittari näyttää haluamaasi voimaa. Pienellä voimalla lyöt näpyn, suurella "
                    "kovemman lyönnin. Jos et paina ajoissa, lyöjä ei lyö.\n\n"
                    "Kun pallo on ilmassa, merkki liikkuu mittarissa takaisin vasemmalle. Aseta lyönnin "
                    "korkeuskulma painamalla uudelleen vihreällä alueella.\n\n"
                    "Suuntaa lyöntiä sivuaskelilla (< ja >). Voit perua lyönnin ennen osumaa painamalla "
                    "2. toimintanäppäintä (Peru).\n\n"
                    "Kun lyöntipaikka on vapaa, selaa lyöjiä ja jokereita 2. toimintanäppäimellä (Vaihda). "
                    "Valitse lyöjä 1. toimintanäppäimellä (Valitse).",
                [STR_HELP_RUNNING_TITLE] = "Eteneminen",
                [STR_HELP_RUNNING_BODY] =
                    "Jokainen suunta vastaa yhtä pesää: alas on kotipesä, vasemmalle ykköspesä, "
                    "oikealle kakkospesä ja ylös kolmospesä.\n\n"
                    "Paina etenijän lähtöpesän suuntaa kerran. Pesällä odottava etenijä lähtee, kun pallo "
                    "irtoaa lukkarin kädestä; lyöjä lähtee vasta lyönnin jälkeen. Jos painat vasta syötön "
                    "ollessa ilmassa, myös pesällä odottava etenijä lähtee lyönnistä. Kaksi nopeaa "
                    "painallusta lähettää etenijän heti. Lyöjä voi lähteä aikaisintaan, kun vuoron "
                    "ensimmäinen syöttö on ilmassa.\n\n"
                    "Pidä 2. toimintanäppäintä pohjassa ja pidä ykkös- tai kakkospesän suuntaa pohjassa "
                    "ennen syöttöä asettaaksesi kärkkymismatkan; napauta suuntaa 2. toimintanäppäimen "
                    "kanssa kutsuaksesi kyseisen etenijän takaisin pesälle. Kärkkyvä etenijä juoksee "
                    "pesälle aina pallon lähtiessä kotipesästä ja palaa asettamaasi kärkkyyn rauhan "
                    "tullen. Kutsu etenijä pesän suunnalla takaisin jo heittoliikkeen aikana tai "
                    "juoksun kesken, jos hänellä on vielä turva lähtöpesällä.\n\n"
                    "Kun vapaataival tarjotaan, hyväksy se 1. toimintanäppäimellä (Ota) tai hylkää se "
                    "2. toimintanäppäimellä (Ei).",
                [STR_HELP_PITCHING_TITLE] = "Syöttäminen",
                [STR_HELP_PITCHING_BODY] =
                    "Napauta 1. toimintanäppäintä (Syötä) lautasen vieressä: voimamittari käynnistyy, kun vapautat "
                    "näppäimen. Seuraava painallus asettaa syötön korkeuden ja aloittaa syöttöliikkeen: matala syöttö "
                    "lähtee mittarin alkupäästä ja korkea tolppa oikeasta reunasta. Jos et valitse korkeutta ajoissa, "
                    "syöttö peruuntuu.\n\n"
                    "Syöttöliikkeen aikana tähtäysmerkki liikkuu oikealta vasemmalle. Paina kolmannen kerran "
                    "vihreällä alueella, niin pallo putoaa lautaselle. Korkea tolppa on vaikeampi lyödä ja vaikeampi "
                    "pitää lautasella.\n\n"
                    "Jos et pysäytä tähtäysmerkkiä ajoissa, syöttö lähtee vääränä vasempaan reunaan lyöjää kohti.\n\n"
                    "Kun lyöjästä on tullut etenijä, saat syöttöoikeuden takaisin kierrättämällä pallon "
                    "kotipesästä minkä tahansa kenttäpesän kautta takaisin kotipesään. Kotiutuskilpailussa "
                    "syöttöoikeus on aina voimassa.",
                [STR_HELP_FIELDING_TITLE] = "Ulkopeli",
                [STR_HELP_FIELDING_BODY] =
                    "Ulkopelaajat hakevat pallon ja menevät pesille itsestään. Kun pallo on kiinniottajalla, voit "
                    "liikuttaa häntä suuntanäppäimillä.\n\n"
                    "Kun lyönti on vielä ilmassa, paina 1. toimintanäppäintä (Jätä) antaaksesi pallon pudota maahan, "
                    "esimerkiksi laittomaksi. Jos pallo putoaa kenttään, ulkopelaajat hakevat sen heti pompusta. "
                    "Uusi painallus ennen osumaa peruu komennon.\n\n"
                    "Pidä pesän suuntaa ja 1. toimintanäppäintä pohjassa. Vapauta toimintanäppäin, niin pelaaja "
                    "heittää pesälle. Alas on kotipesä, vasemmalle ykköspesä, oikealle kakkospesä ja ylös "
                    "kolmospesä.\n\n"
                    "Napauta 1. toimintanäppäintä ilman suuntaa, niin pelaaja pudottaa pallon. Lautasen "
                    "vieressä näppäin on lukkarilla varattu syöttämiseen.\n\n"
                    "Heti ilmasta kiinnioton jälkeen kaikilla ulkopelaajilla, myös lukkarilla lautasen vieressä, "
                    "on puoli sekuntia aikaa tehdä taktinen pudotus (Pudota). Silloin kiinniottoa ei lasketa "
                    "kopiksi.\n\n"
                    "Ulkokenttä ryhmittyy automaattisesti pesätilanteen mukaan. Napauta 2. toimintanäppäintä (Kuvio) "
                    "siirtääksesi miehet rajoille (Reunat) tai palataksesi automaattiseen. Pidä 2. toimintanäppäintä "
                    "ja suuntaa pohjassa painottaaksesi kenttää vasemmalle (Vasen), oikealle (Oikea), eteen (Lyhyt) "
                    "tai taakse (Syvä).",
                [STR_HELP_ABOUT_TITLE] = "Tietoja",
                [STR_HELP_ABOUT_BODY] =
                    "PNB (Not Baseball) on videopeli suomalaisesta pesäpallosta. Vuoden 2012 ensiversioiden "
                    "jälkeen peli on nyt kirjoitushetkellä jo lähestulkoon 15 vuotta vanha, ja se näin juhlan "
                    "kunniaksi julkaistaan uudestaan perinteitä kunnioittaen mutta nykyaikaan "
                    "tuotuna.\n\n" ROSTER_NAMES_NOTE_FI "\n\n"
                    "Tuokoon peli iloa niin vanhoille kuin uusille pesäpallon ystäville!",

                [STR_PAUSE_TITLE] = "TAUKO",
                [STR_PAUSE_RESUME] = "Jatka",
                [STR_MAIN_MENU] = "Päävalikko",

                [STR_UI_BACK] = "< Takaisin",
                [STR_UI_PREV] = "< Edellinen",
                [STR_UI_NEXT] = "Seuraava >",
                [STR_UI_READY] = "Valmis",
                [STR_UI_SCOUT_FASTEST_FMT] = "Nopein: %s (%d)",
                [STR_UI_SCOUT_STRONGEST_FMT] = "Vahvin: %s (%d)",
                [STR_UI_TOUCH_SWAP_HINT] = "Valitse kaksi pelaajaa vaihtaaksesi järjestystä",
                [STR_CONTEST_LINE_UP_HINT] = "Valitse pelaaja vapauttaaksesi paikan ja sitten tilalle tuleva",

                [STR_HUD_OUT] = "PALO",
                [STR_HUD_WOUNDED] = "HAAVA",
                [STR_HUD_RUN] = "JUOKSU!",
                [STR_HUD_FOUL] = "LAITON",
                [STR_HUD_STRIKE] = "OIKEA",
                [STR_HUD_BALL] = "VÄÄRÄ",
                [STR_HUD_DELAY_WARNING] = "HUOMAUTUS",
                [STR_HUD_INNING_ENDING] = "VUORONVAIHTO",
                [STR_HUD_NEXT_PAIR] = "SEURAAVA PARI",
                [STR_HUD_TWO_RUNS] = "KAKSI JUOKSUA!",
                [STR_HUD_DECISIVE_RUN] = "RATKAISUJUOKSU!",
                [STR_HUD_MATCH_ENDING] = "PELI PÄÄTTYY!",
                [STR_HUD_FREE_WALK_PROMPT] = "Vapaataival?",
                [STR_HUD_HOME_SHORT] = "K",
                [STR_HUD_P1_SHORT] = "P1",
                [STR_HUD_P2_SHORT] = "P2",
                [STR_HUD_METER_SWING] = "Lyönti",
                [STR_HUD_METER_PITCH] = "Syöttö",
                [STR_HUD_METER_THROW] = "Heitto",
                [STR_HUD_FORMATION_EDGES] = "Reunat",
                [STR_HUD_FORMATION_LEFT] = "Vasen",
                [STR_HUD_FORMATION_RIGHT] = "Oikea",
                [STR_HUD_FORMATION_SHORT] = "Lyhyt",
                [STR_HUD_FORMATION_DEEP] = "Syvä",
                [STR_HUD_OFFER_TAKE] = "Ota",
                [STR_HUD_OFFER_DECLINE] = "Ei",
                [STR_HUD_OFFER_SELECT] = "Valitse",
                [STR_HUD_OFFER_NEXT] = "Vaihda",
                [STR_HUD_SKIP_RETURN] = "Ohita",
                [STR_DECK_SWING] = "Lyö",
                [STR_DECK_CANCEL] = "Peru",
                [STR_DECK_PITCH] = "Syötä",
                [STR_DECK_THROW] = "Heitä",
                [STR_DECK_DROP] = "Pudota",
                [STR_DECK_LEAVE] = "Jätä",
                [STR_DECK_FORMATION] = "Kuvio",
                [STR_DECK_AIM] = "Suuntaus",
                [STR_HINT_PITCH_RIGHTS] = "Käytä pallo pesällä",
                [STR_HINT_PITCHER_OFF_PLATE] = "Palaa lautaselle syöttämään",
                [STR_HINT_WAIT_FREE_WALK] = "Odota vapaataivalpäätöstä",
                [STR_HINT_WAIT_BATTER] = "Odota lyöjää",
                [STR_HINT_BATTER_FIRST_PITCH] = "Lyöjä ei voi edetä ennen ensisyöttöä",
                [STR_HINT_THROW_TOO_CLOSE] = "Olet jo sillä pesällä",
                [STR_HINT_DROP_KOPPI] = "Pudota koppi?",
                [STR_HINT_LEAVE_BALL] = "Jätä!",
            },
        [LANG_EN] = {
            [STR_LOADING_TITLE] = "Loading resources...",
            [STR_LOADING_SUBTITLE] = "Your patience is appreciated",
            [STR_LOADING_CREDIT] = "Erkka Heinilä 2013",

            [STR_GAME_TITLE] = "P N B",
            [STR_MENU_PLAY] = "Quick Match",
            [STR_MENU_HOMERUN_CONTEST] = "Home-Run Contest",
            [STR_MENU_SEASON] = "Season",
            [STR_MENU_CLUBS] = "Clubs",
            [STR_MENU_CONTROLS] = "Controls",
            [STR_MENU_HELP] = "Help",
            [STR_MENU_LANGUAGE] = "Language: English",
            [STR_MENU_QUIT] = "Quit",

            [STR_SETUP_TITLE] = "Quick Match",
            [STR_SETUP_CONTEST_TITLE] = "Home-Run Contest",
            [STR_TEAM_1] = "Team 1",
            [STR_TEAM_2] = "Team 2",
            [STR_TOUCH_CONTROLS] = "Touch controls",
            [STR_AI] = "AI",
            [STR_INNINGS_PER_PERIOD] = "Innings per period",
            [STR_PAIRS_PER_ROUND] = "Pairs per round",
            [STR_SETUP_RANDOM] = "Random",
            [STR_SETUP_CHOOSE_SIDES] = "Choose Sides >",
            [STR_SIDE_SELECT_TITLE] = "Choose Sides",
            [STR_SIDE_SELECT_CONTROLLERS] = "Controllers",
            [STR_SIDE_SELECT_HINT] = "Left / Right: slide a controller onto a team",
            [STR_CHOOSE_CONTROLLER] = "Choose Controller",
            [STR_CHOOSE_CONTROLLER_HINT] = "Press Action 1 or choose a controller from the list.",
            [STR_SIDE_SELECT_CONTINUE_LINEUP] = "Batting Order >",
            [STR_SIDE_SELECT_CONTINUE_CONTEST] = "Pick Pairs >",
            [STR_SIDE_SELECT_SUMMARY_NORMAL_FMT] = "%d inn / period",
            [STR_SIDE_SELECT_SUMMARY_CONTEST_FMT] = "%d pairs / round",
            [STR_INPUT_SRC_KB_FMT] = "Keyboard %d (%s)",
            [STR_INPUT_SRC_GAMEPAD_FMT] = "Gamepad %d",

            [STR_BATTING_ORDER_TITLE] = "Batting Order",
            [STR_HOMERUN_CONTEST_TITLE] = "Home-Run Contest",
            [STR_COL_NAME] = "Name",
            [STR_COL_SPEED] = "Speed",
            [STR_COL_POWER] = "Power",
            [STR_COL_ROLE] = "Role",
            [STR_ROLE_BATTER] = "Batter",
            [STR_ROLE_RUNNER] = "Runner",
            [STR_CONTINUE] = "Continue",
            [STR_JOKER_SHORT] = "J",

            [STR_HUTUNKEITTO_WHO_BATS_FIRST] = "Who bats first?",
            [STR_HUTUNKEITTO_WINNER_CHOOSES_FMT] = "%s won the opening hutunkeitto and chooses.",

            [STR_GAME_OVER_TEAM_WINS_FMT] = "%s wins!",
            [STR_GAME_OVER_MATCHUP_FMT] = "%s  -  %s",

            [STR_TEAM_MIRROR_FMT] = "%s (Team %d)",

            [STR_PHASE_FIRST_PERIOD] = "First period",
            [STR_PHASE_SECOND_PERIOD] = "Second period",
            [STR_PHASE_SUPER_INNING] = "Super inning",
            [STR_PHASE_HOMERUN_CONTEST] = "Home-run contest",
            [STR_PHASE_SCORE_FMT] = "%s   %d - %d",

            [STR_PERIOD_SUMMARY_P1_TITLE] = "First period complete",
            [STR_PERIOD_SUMMARY_SUPER_TITLE] = "Super inning!",
            [STR_PERIOD_SUMMARY_CONTEST_TITLE] = "Home-run contest!",
            [STR_PERIOD_SUMMARY_CONTEST_ROUND_TITLE_FMT] = "Home-run contest · round %d!",

            [STR_SEASON_TITLE] = "Season",
            [STR_SEASON_RESUME] = "Resume Season",
            [STR_SEASON_NEW] = "New Season",
            [STR_SEASON_LOAD] = "Load Season",
            [STR_SEASON_CHAMPIONS] = "Champions",
            [STR_HALL_EMPTY] = "No champions yet. Play a season to its end and its winners are written here.",
            [STR_HALL_LOAD_FAILED] = "The champions list could not be read. The file has not been changed.",
            [STR_HALL_SEASON_FMT] = "Season %d",
            [STR_HALL_FINAL_FMT] = "Final %d-%d,  silver %s",
            [STR_HALL_BEST_FMT] = "Best player %s  %d+%d+%d",
            [STR_HALL_OWN_CLUB] = "Your club",
            [STR_SEASON_KEEP_COPY] = "Keep a copy",
            [STR_SEASON_LOAD_TITLE] = "Load Season",
            [STR_SEASON_NO_SAVES] = "No saved seasons yet.",
            [STR_SEASON_DELETE] = "Delete",
            [STR_SEASON_SAVE_FAILED] = "Save failed. Try again.",
            [STR_SAVING] = "Saving...",
            [STR_SAVE_FAILED] = "Save failed.",
            [STR_SEASON_LOAD_FAILED] = "This save could not be read.",
            [STR_SEASON_SAVE_INCOMPATIBLE] = "This save is from an incompatible game version.",
            [STR_SEASON_PRESET_SHORT] = "Short",
            [STR_SEASON_PRESET_LONG] = "Long",
            [STR_SEASON_PRESET_PLAYOFFS] = "Playoffs",
            [STR_SEASON_PRESET_CUSTOM] = "Custom",
            [STR_SEASON_YOUR_CLUB] = "Your Club",
            [STR_SEASON_FORMAT_LABEL] = "Format",
            [STR_SEASON_FMT_FULL] = "Regular season + playoffs",
            [STR_SEASON_FMT_PLAYOFFS] = "Playoffs only",
            [STR_SEASON_ROUNDS_LABEL] = "Regular season",
            [STR_SEASON_ROUNDS_ONCE] = "Once",
            [STR_SEASON_ROUNDS_TWICE] = "Twice",
            [STR_SEASON_ROUNDS_SHORTENED] = "Shortened",
            [STR_SEASON_MATCHES_PER_CLUB] = "Matches per team",
            [STR_SEASON_CLUBS_LABEL] = "Teams",
            [STR_SEASON_CLUB_COUNT_FMT] = "%d teams",
            [STR_SEASON_PLAYOFF_CLUBS_LABEL] = "Teams advancing",
            [STR_SEASON_SERIES_LABEL] = "Playoff series",
            [STR_SEASON_BO1] = "One match",
            [STR_SEASON_BO3] = "Best of 3",
            [STR_SEASON_BO5] = "Best of 5",
            [STR_SEASON_START] = "Start Season >",
            [STR_SEASON_PICK_CLUBS] = "Pick Clubs >",
            [STR_SEASON_PICK_CLUBS_TITLE] = "Pick Clubs",
            [STR_SEASON_PICK_COUNT_FMT] = "Selected %d / %d",
            [STR_SEASON_TAB_STANDINGS] = "Standings",
            [STR_SEASON_TAB_SCHEDULE] = "Schedule",
            [STR_SEASON_TAB_PLAYOFFS] = "Playoffs",
            [STR_SEASON_TAB_STATS] = "Stats",
            [STR_SEASON_TAB_SETTINGS] = "Settings",
            [STR_SEASON_PLAY_MATCH] = "Play Match >",
            [STR_SEASON_SIM_ROUND] = "Simulate Round >",
            [STR_SEASON_CEREMONY_BTN] = "Award Ceremony >",
            [STR_SEASON_ROUND_FMT] = "Round %d / %d",
            [STR_SEASON_PLAYOFF_DAY_FMT] = "%s · Game %d",
            [STR_SEASON_SCORE_LEGEND] = "s = super inning · k = home-run contest",
            [STR_SEASON_PHASE_QF] = "Quarterfinals",
            [STR_SEASON_PHASE_SF] = "Semifinals",
            [STR_SEASON_PHASE_FINAL] = "Final",
            [STR_SEASON_PHASE_BRONZE] = "Bronze Match",
            [STR_SEASON_PHASE_FINALS_DAY] = "Final & Bronze",
            [STR_SEASON_BYE_DAY] = "Bye this round",
            [STR_SEASON_ELIMINATED_DAY] = "Playoffs in progress",
            [STR_SEASON_FINISHED_BANNER_FMT] = "Champion: %s",
            [STR_SEASON_RESEED_NOTE] = "Semifinals re-seed: highest remaining vs lowest",
            [STR_SEASON_PLAYOFFS_PENDING] = "Matchups are set after the regular season.",
            [STR_SEASON_STATS_BATTERS] = "Batters",
            [STR_SEASON_STATS_RUNNERS] = "Runners",
            [STR_SEASON_COL_O] = "GP",
            [STR_SEASON_COL_CLUB] = "Club",
            [STR_SEASON_COL_V] = "W",
            [STR_SEASON_COL_H] = "L",
            [STR_SEASON_COL_J] = "R",
            [STR_SEASON_COL_P] = "PTS",
            [STR_SEASON_COL_KL] = "HR + RBI",
            [STR_SEASON_COL_YHT] = "TOT",
            [STR_SEASON_COL_TUODUT] = "RUNS",
            [STR_SEASON_CEREMONY_TITLE] = "FINNISH CHAMPIONS",
            [STR_SEASON_NO_STATS_YET] = "Player stats will appear once matches are played.",
            [STR_SEASON_SLOT_REG_FMT] = "Regular Season · Round %d / %d",
            [STR_SEASON_SLOT_PO_FMT] = "Playoffs · %s",
            [STR_SEASON_SLOT_DONE_FMT] = "Finished · Champion: %s",
            [STR_SEASON_CREDITS] =
                "SPECIAL THANKS TO JUUSO HEINILÄ, PEKKA HEINILÄ, PETRI ANTTILA, MATTI PITKÄNEN, SAMI UUSITALO, "
                "MATIAS YLI-JUUTI, VILLE VILJANMAA, PETRI MIKOLA, TUOMAS NURMELA, MIKKO SYRJÄNEN, ANTTI NIEMI, TAHKO "
                "PIHKALA AND ALL OF "
                "FINLAND!",

            [STR_CONTROLS_KB1] = "Keyboard 1",
            [STR_CONTROLS_KB2] = "Keyboard 2",
            [STR_CONTROLS_ROW_UP] = "Up (3rd base)",
            [STR_CONTROLS_ROW_DOWN] = "Down (Home)",
            [STR_CONTROLS_ROW_LEFT] = "Left (1st base)",
            [STR_CONTROLS_ROW_RIGHT] = "Right (2nd base)",
            [STR_CONTROLS_ROW_ACTION] = "Action 1",
            [STR_CONTROLS_ROW_SECOND] = "Action 2",
            [STR_CONTROLS_ROW_STRAFE_L] = "Strafe Left",
            [STR_CONTROLS_ROW_STRAFE_R] = "Strafe Right",
            [STR_CONTROLS_ROW_PAUSE] = "Pause",
            [STR_CONTROLS_PRESS_KEY] = "Press a key...",
            [STR_CONTROLS_RESET] = "Reset Defaults",
            [STR_CONTROLS_SAVED] = "Saved",
            [STR_CONTROLS_TAB_KEYBOARD] = "Keyboard",
            [STR_CONTROLS_TAB_GAMEPAD] = "Gamepad",
            [STR_CONTROLS_TAB_TOUCH] = "Touch",
            [STR_CONTROLS_TAB_DIAGNOSTICS] = "Diagnostics",
            [STR_CONTROLS_DIAG_NOTE] =
                "Export a profile-free device report for troubleshooting. No clubs or season saves are included.",
            [STR_CONTROLS_DIAG_VERSION] = "Version",
            [STR_CONTROLS_DIAG_PLATFORM] = "Platform",
            [STR_CONTROLS_DIAG_DISPLAY] = "Display",
            [STR_CONTROLS_DIAG_INPUT] = "Active input",
            [STR_CONTROLS_DIAG_STORAGE] = "Data folder",
            [STR_CONTROLS_DIAG_BROWSER_STORAGE] = "Browser storage",
            [STR_DIAGNOSTICS_EXPORT] = "Export diagnostics",
            [STR_DIAGNOSTICS_SAVED_FMT] = "Diagnostics exported: %s",
            [STR_CONTROLS_REBIND_HINT] = "Choose a row, then press the new key",
            [STR_CONTROLS_LISTEN_HINT] = "Press the new key  ·  Esc or Action 2 cancels",
            [STR_CONTROLS_ROLE_DIRECTIONS] = "Directions",
            [STR_CONTROLS_ROLE_STRAFE] = "Strafe",
            [STR_CONTROLS_GP_DIRECTIONS] = "Left stick or D-pad",
            [STR_CONTROLS_GP_ACTION] = "A or X",
            [STR_CONTROLS_GP_SECOND] = "B or Y",
            [STR_CONTROLS_GP_STRAFE] = "LB / RB or right stick",
            [STR_CONTROLS_GP_PAUSE] = "Start or Select",
            [STR_CONTROLS_GP_LAYOUT_NOTE] = "PlayStation: Cross = A, Circle = B, Square = X, Triangle = Y",
            [STR_CONTROLS_GP_CONNECTED] = "Connected gamepads",
            [STR_CONTROLS_GP_SLOT_ON] = "Connected",
            [STR_CONTROLS_GP_SLOT_OFF] = "Not connected",
            [STR_CONTROLS_TOUCH_DIRECTIONS] = "D-pad (slide your thumb)",
            [STR_CONTROLS_TOUCH_ACTION] = "Main button (e.g. Swing)",
            [STR_CONTROLS_TOUCH_SECOND] = "Second button (e.g. Cancel)",
            [STR_CONTROLS_TOUCH_STRAFE] = "Aim: < and >",
            [STR_CONTROLS_TOUCH_PAUSE] = "Pause button",
            [STR_CONTROLS_TOUCH_NOTE] =
                "Tap menu buttons and drag lists to scroll. On the field, the D-pad and the main and second "
                "buttons also handle choices like batter select and free walk.",
            [STR_CONTROLS_MENU_NOTE] = "In menus, Action 1 selects, Action 2 goes back, and Strafe switches tabs.",

            [STR_CLUBS_TITLE] = "Clubs",
            [STR_CLUBS_TAB_KIT] = "Club & Kit",
            [STR_CLUBS_TAB_ROSTER] = "Roster (12)",
            [STR_CLUBS_COPY] = "Copy club",
            [STR_CLUBS_DELETE] = "Delete club",
            [STR_CLUBS_CONFIRM_DELETE] = "Confirm?",
            [STR_CLUBS_CONFIRM_RESET] = "Confirm Reset?",
            [STR_CLUBS_NAME_LABEL] = "Club Name",
            [STR_CLUBS_PATTERN_LABEL] = "Pattern",
            [STR_CLUBS_PAT_SOLID] = "Solid",
            [STR_CLUBS_PAT_PINSTRIPE] = "Pinstripe",
            [STR_CLUBS_PAT_HOOPS] = "Hoops",
            [STR_CLUBS_PAT_WIDE] = "Wide Stripe",
            [STR_CLUBS_PANTS_STRIPE] = "Pants Pinstripes",
            [STR_CLUBS_RANDOM_COLORS] = "Random Colors",
            [STR_CLUBS_PART_JERSEY] = "Jersey",
            [STR_CLUBS_PART_STRIPE] = "Stripe",
            [STR_CLUBS_PART_SLEEVES] = "Sleeves",
            [STR_CLUBS_PART_PANTS] = "Pants",
            [STR_CLUBS_PART_PANEL] = "Side Panel",
            [STR_CLUBS_PART_HELMET] = "Helmet",
            [STR_CLUBS_PREVIEW_PRIMARY] = "Primary Kit",
            [STR_CLUBS_PREVIEW_ALTERNATE] = "Alternate Kit",
            [STR_CLUBS_KIT_CLASH] = "Choose more distinct jersey colors.",
            [STR_ROSTER_NAMES_NOTE] = ROSTER_NAMES_NOTE_EN,
            [STR_KEYBOARD_SPACE] = "space",
            [STR_KEYBOARD_ERASE] = "Erase",
            [STR_KEYBOARD_DONE] = "Done",
            [STR_KEYBOARD_CANCEL] = "Cancel",
            [STR_CLUBS_RESET_EDITS] = "Reset Edits",
            [STR_CLUBS_RETRY_SAVE] = "Try Again",
            [STR_CLUBS_EXPORT] = "Export",
            [STR_CLUBS_IMPORT] = "Import",
            [STR_CLUBS_EXPORTED_FMT] = "Exported: %s",
            [STR_CLUBS_IMPORTED_FMT] = "Imported: %s",
            [STR_CLUBS_IMPORT_NONE] = "No club files found in export/",
            [STR_CLUBS_IMPORT_FAILED] = "Import failed.",
            [STR_CLUBS_IMPORT_TITLE] = "Import Club",
            [STR_CLUBS_IMPORT_FOLDER_FMT] = "Folder: %s",
            [STR_CLUBS_IMPORT_EMPTY_HINT] =
                "No club XML files in this folder yet. Export a club or copy a .xml file into the folder above, "
                "then choose Refresh.",
            [STR_CLUBS_IMPORT_REFRESH] = "Refresh",
            [STR_CLUBS_IMPORT_CLOSE] = "Close",

            [STR_HELP_CONTROLS_TITLE] = "Controls",
            [STR_HELP_CONTROLS_BODY] =
                "On the Choose Sides screen, assign a keyboard, gamepad or touch controller to your team.\n\n"
                "Navigate menus with a keyboard or gamepad. Action 1 selects and Action 2 goes back.\n\n"
                "You can also click or tap menu buttons. The in-game touch controls stay hidden in menus.",
            [STR_HELP_BATTING_TITLE] = "Batting",
            [STR_HELP_BATTING_BODY] =
                "The power meter starts as the pitcher winds up. Press Action 1 (Swing) at the power you want. "
                "Low power produces a bunt; higher power hits the ball harder. If you don't press in time, "
                "the batter won't swing.\n\n"
                "Once the ball is in the air, the marker moves back to the left. Press again in the green "
                "target zone to set the angle of the hit.\n\n"
                "Use Strafe (< and >) to aim left or right. Press Action 2 (Cancel) to stop the swing "
                "before contact.\n\n"
                "When the batting spot is empty, browse batters and jokers with Action 2 (Next). "
                "Choose a batter with Action 1 (Pick).",
            [STR_HELP_RUNNING_TITLE] = "Running",
            [STR_HELP_RUNNING_BODY] =
                "Each direction corresponds to a base: down is home, left is first, right is second, "
                "and up is third.\n\n"
                "Press the direction for a runner's starting base once. A runner waiting on base leaves "
                "when the pitch leaves the pitcher's hand; the batter waits until they hit the ball. "
                "If you press while the pitch is in the air, a runner on base waits for the hit too. "
                "Press twice quickly to send a runner immediately. The batter can't leave before the "
                "first pitch of their turn is in the air.\n\n"
                "Hold Action 2 and hold first or second base before the pitch to set a standing lead; "
                "hold Action 2 and tap the base direction to pull that runner back to base. Leading "
                "runners run back whenever the ball leaves home and return to your set lead when calm. "
                "Tap the base direction during a pickoff windup or mid-run to duck back immediately "
                "while they still hold the base.\n\n"
                "When offered a free walk, press Action 1 (Take) to accept or Action 2 (No) to decline.",
            [STR_HELP_PITCHING_TITLE] = "Pitching",
            [STR_HELP_PITCHING_BODY] =
                "Tap Action 1 (Pitch) beside the plate. The power meter starts when you release. "
                "The next press sets the pitch height and starts the windup: early for a low pitch, "
                "or toward the right for a high tolppa. If you don't set the height in time, the pitch is "
                "cancelled.\n\n"
                "During the windup, the aim marker moves from right to left. Press a third time in the "
                "green target zone to land the ball on the plate. A high tolppa is harder to hit and harder "
                "to place on the plate.\n\n"
                "If you don't stop the aim marker in time, the pitch still releases wide to the left toward the "
                "batter.\n\n"
                "After a batter becomes a runner, regain the right to pitch by taking the ball from "
                "home to any field base and back to home. In the home-run contest, you always have "
                "the right to pitch.",
            [STR_HELP_FIELDING_TITLE] = "Fielding",
            [STR_HELP_FIELDING_BODY] =
                "Your fielders fetch the ball and cover the bases by themselves. Once a fielder has the ball, "
                "hold a direction to move him.\n\n"
                "While a hit is still in the air, press Action 1 (Leave) to let it drop, for example to let a "
                "foul ball land outside. If it lands fair, your fielders wake up and field the bounce at once. "
                "Press again before it lands to cancel.\n\n"
                "Hold a direction and Action 1 to charge a throw. Release Action 1 to throw to that base. "
                "Down is home, left is first, right is second, and up is third.\n\n"
                "Tap Action 1 without a direction to drop the ball. For the pitcher next to the plate, "
                "that button is normally reserved for pitching.\n\n"
                "After catching a hit in the air, any fielder, including the pitcher at the plate, has "
                "half a second to make a tactical drop (Drop). The play then doesn't count as a fly catch.\n\n"
                "Your defence shifts automatically by who is on base. Tap Action 2 (Shift) to guard the "
                "sidelines and back line (Edges), or to return to automatic. Hold Action 2 and a direction "
                "to lean left, right, short (down), or deep (up).",
            [STR_HELP_ABOUT_TITLE] = "About",
            [STR_HELP_ABOUT_BODY] =
                "PNB (Not Baseball) is a video game about pesäpallo, also known as Finnish baseball. The first "
                "versions date back to 2012, and as I write this, the game is nearly 15 years old. To mark the "
                "occasion, it's being released again, brought up to date while staying true to its "
                "roots.\n\n" ROSTER_NAMES_NOTE_EN "\n\n"
                "May the game bring joy to pesäpallo fans old and new!",

            [STR_PAUSE_TITLE] = "PAUSED",
            [STR_PAUSE_RESUME] = "Resume",
            [STR_MAIN_MENU] = "Main menu",

            [STR_UI_BACK] = "< Back",
            [STR_UI_PREV] = "< Previous",
            [STR_UI_NEXT] = "Next >",
            [STR_UI_READY] = "Ready",
            [STR_UI_SCOUT_FASTEST_FMT] = "Fastest: %s (%d)",
            [STR_UI_SCOUT_STRONGEST_FMT] = "Strongest: %s (%d)",
            [STR_UI_TOUCH_SWAP_HINT] = "Select two players to swap batting order",
            [STR_CONTEST_LINE_UP_HINT] = "Select a chosen player to free the slot, then pick who takes it",

            [STR_HUD_OUT] = "OUT",
            [STR_HUD_WOUNDED] = "WOUNDED",
            [STR_HUD_RUN] = "RUN!",
            [STR_HUD_FOUL] = "FOUL",
            [STR_HUD_STRIKE] = "STRIKE",
            [STR_HUD_BALL] = "BALL",
            [STR_HUD_DELAY_WARNING] = "DELAY WARNING",
            [STR_HUD_INNING_ENDING] = "HALF-INNING ENDS",
            [STR_HUD_NEXT_PAIR] = "NEXT PAIR",
            [STR_HUD_TWO_RUNS] = "TWO RUNS!",
            [STR_HUD_DECISIVE_RUN] = "DECISIVE RUN!",
            [STR_HUD_MATCH_ENDING] = "MATCH OVER!",
            [STR_HUD_FREE_WALK_PROMPT] = "Free walk?",
            [STR_HUD_HOME_SHORT] = "H",
            [STR_HUD_P1_SHORT] = "P1",
            [STR_HUD_P2_SHORT] = "P2",
            [STR_HUD_METER_SWING] = "Swing",
            [STR_HUD_METER_PITCH] = "Pitch",
            [STR_HUD_METER_THROW] = "Throw",
            [STR_HUD_FORMATION_EDGES] = "Edges",
            [STR_HUD_FORMATION_LEFT] = "Left",
            [STR_HUD_FORMATION_RIGHT] = "Right",
            [STR_HUD_FORMATION_SHORT] = "Short",
            [STR_HUD_FORMATION_DEEP] = "Deep",
            [STR_HUD_OFFER_TAKE] = "Take",
            [STR_HUD_OFFER_DECLINE] = "No",
            [STR_HUD_OFFER_SELECT] = "Pick",
            [STR_HUD_OFFER_NEXT] = "Next",
            [STR_HUD_SKIP_RETURN] = "Skip",
            [STR_DECK_SWING] = "Swing",
            [STR_DECK_CANCEL] = "Cancel",
            [STR_DECK_PITCH] = "Pitch",
            [STR_DECK_THROW] = "Throw",
            [STR_DECK_DROP] = "Drop",
            [STR_DECK_LEAVE] = "Leave",
            [STR_DECK_FORMATION] = "Shift",
            [STR_DECK_AIM] = "Aim",
            [STR_HINT_PITCH_RIGHTS] = "Throw to a base first",
            [STR_HINT_PITCHER_OFF_PLATE] = "Step onto the plate to pitch",
            [STR_HINT_WAIT_FREE_WALK] = "Waiting for free walk decision",
            [STR_HINT_WAIT_BATTER] = "Wait for the batter",
            [STR_HINT_BATTER_FIRST_PITCH] = "Batter cannot leave before first pitch",
            [STR_HINT_THROW_TOO_CLOSE] = "Already on that base",
            [STR_HINT_DROP_KOPPI] = "Drop the fly ball?",
            [STR_HINT_LEAVE_BALL] = "Leave it!",
        },
};

Language i18n_next_language(Language lang)
{
    if (lang < 0 || lang >= LANG_COUNT) return LANG_FI;
    return (Language)((lang + 1) % LANG_COUNT);
}

int i18n_parse_language(const char* code, Language* out_lang)
{
    if (!code || !out_lang || code[0] == '\0' || code[1] == '\0' || code[2] != '\0') return 0;
    char c0 = (char)tolower((unsigned char)code[0]);
    char c1 = (char)tolower((unsigned char)code[1]);
    if (c0 == 'f' && c1 == 'i') {
        *out_lang = LANG_FI;
        return 1;
    }
    if (c0 == 'e' && c1 == 'n') {
        *out_lang = LANG_EN;
        return 1;
    }
    return 0;
}

const char* i18n_get(Language lang, StringId id)
{
    if (lang < 0 || lang >= LANG_COUNT || id < 0 || id >= STR_COUNT) {
        return "";
    }
    return STRINGS[lang][id] ? STRINGS[lang][id] : "";
}
