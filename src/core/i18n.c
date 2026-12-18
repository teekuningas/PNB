#include "i18n.h"

#include <ctype.h>
#include <stddef.h>

static Language current_language = LANG_FI;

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
                [STR_CHOOSE_CONTROLLER_HINT] = "Paina 1. toimintoa tai valitse ohjain listasta.",
                [STR_SIDE_SELECT_CONTINUE_LINEUP] = "Lyöntijärjestykseen >",
                [STR_SIDE_SELECT_CONTINUE_CONTEST] = "Valitse parit >",
                [STR_SIDE_SELECT_SUMMARY_NORMAL_FMT] = "%d vp / jakso",
                [STR_SIDE_SELECT_SUMMARY_CONTEST_FMT] = "Kotiutuskilpailu · %d paria",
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
                [STR_PHASE_CONTEST_ROUND_FMT] = "%d. kierros",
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
                [STR_CLUBS_TITLES_FMT] = "Suomen mestari %dx",
                [STR_SEASON_SAVE] = "Tallenna",
                [STR_SEASON_LOAD_TITLE] = "Lataa sarja",
                [STR_SEASON_SAVE_TITLE] = "Tallenna sarja",
                [STR_SEASON_SAVE_FAILED] = "Tallennus epäonnistui. Yritä uudelleen.",
                [STR_SAVING] = "Tallennetaan...",
                [STR_SAVE_FAILED] = "Tallennus epäonnistui.",
                [STR_SEASON_REPLACE_INCOMPATIBLE] = "Korvaa eri version tallennus",
                [STR_SEASON_REPLACE_INVALID] = "Korvaa vioittunut tallennus",
                [STR_SEASON_LOAD_FAILED] = "Tallennusta ei voi lukea.",
                [STR_SEASON_SAVE_INCOMPATIBLE] = "Tallennus on eri peliversiosta.",
                [STR_SEASON_EMPTY_SLOT] = "Tyhjä paikka",
                [STR_SEASON_PRESET_MINIMAL] = "Minimi",
                [STR_SEASON_PRESET_BALANCED] = "Tasapainoinen",
                [STR_SEASON_PRESET_SUPERPESIS] = "Superpesis",
                [STR_SEASON_PRESET_PLAYOFFS] = "Pudotuspelit",
                [STR_SEASON_PRESET_CUSTOM] = "Mukautettu",
                [STR_SEASON_YOUR_CLUB] = "Oma seura",
                [STR_SEASON_FORMAT_LABEL] = "Sarjamuoto",
                [STR_SEASON_FMT_FULL] = "Runkosarja + pudotuspelit",
                [STR_SEASON_FMT_PLAYOFFS] = "Vain pudotuspelit",
                [STR_SEASON_ROUNDS_LABEL] = "Kierrokset",
                [STR_SEASON_PLAYOFF_CLUBS_LABEL] = "Pudotuspeliseurat",
                [STR_SEASON_SERIES_LABEL] = "Ottelusarja",
                [STR_SEASON_BO1] = "1 voitto",
                [STR_SEASON_BO3] = "2 voittoa",
                [STR_SEASON_BO5] = "3 voittoa",
                [STR_SEASON_START] = "Aloita sarja >",
                [STR_SEASON_PICK_CLUBS] = "Valitse seurat >",
                [STR_SEASON_PICK_CLUBS_TITLE] = "Valitse pudotuspeliseurat",
                [STR_SEASON_PICK_COUNT_FMT] = "Valittu %d / %d",
                [STR_SEASON_TAB_STANDINGS] = "Sarjataulukko",
                [STR_SEASON_TAB_SCHEDULE] = "Otteluohjelma",
                [STR_SEASON_TAB_PLAYOFFS] = "Pudotuspelit",
                [STR_SEASON_TAB_STATS] = "Tilastot",
                [STR_SEASON_PLAY_MATCH] = "Pelaa ottelu >",
                [STR_SEASON_SIM_ROUND] = "Simuloi kierros >",
                [STR_SEASON_CEREMONY_BTN] = "Palkintojuhla >",
                [STR_SEASON_ROUND_FMT] = "Kierros %d / %d",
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
                [STR_SEASON_COL_V] = "V",
                [STR_SEASON_COL_H] = "H",
                [STR_SEASON_COL_J] = "J",
                [STR_SEASON_COL_P] = "P",
                [STR_SEASON_COL_KL] = "K+L",
                [STR_SEASON_COL_YHT] = "Yht",
                [STR_SEASON_COL_TUODUT] = "Tuodut",
                [STR_SEASON_CEREMONY_TITLE] = "SUOMEN MESTARI",
                [STR_SEASON_GOLD] = "KULTA",
                [STR_SEASON_SILVER] = "HOPEA",
                [STR_SEASON_BRONZE] = "PRONSSI",
                [STR_SEASON_AWARD_BATTER] = "Lyöjäkuningas",
                [STR_SEASON_AWARD_RUNNER] = "Etenijäkuningas",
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
                [STR_CONTROLS_ROW_ACTION] = "1. toiminto",
                [STR_CONTROLS_ROW_SECOND] = "2. toiminto",
                [STR_CONTROLS_ROW_STRAFE_L] = "Sivuaskel vasen",
                [STR_CONTROLS_ROW_STRAFE_R] = "Sivuaskel oikea",
                [STR_CONTROLS_ROW_PAUSE] = "Tauko",
                [STR_CONTROLS_PRESS_KEY] = "Paina näppäintä...",
                [STR_CONTROLS_RESET] = "Palauta oletukset",
                [STR_CONTROLS_SAVED] = "Tallennettu",
                [STR_CONTROLS_TAB_KEYBOARD] = "Näppäimistö",
                [STR_CONTROLS_TAB_GAMEPAD] = "Peliohjain",
                [STR_CONTROLS_TAB_TOUCH] = "Kosketus",
                [STR_CONTROLS_REBIND_HINT] = "Valitse rivi ja paina uutta näppäintä",
                [STR_CONTROLS_LISTEN_HINT] = "Paina uutta näppäintä  ·  Esc tai 2. toiminto peruu",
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
                    "Napauta valikon painikkeita ja vieritä listoja vetämällä. Kentällä voit napauttaa myös "
                    "ruudun valintoja, kuten vapaataivalta.",
                [STR_CONTROLS_MENU_NOTE] =
                    "Valikoissa 1. toiminto valitsee, 2. toiminto palaa ja sivuaskel vaihtaa välilehteä.",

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
                [STR_CLUBS_PREVIEW_HOME] = "Kotiasu",
                [STR_CLUBS_PREVIEW_AWAY] = "Vierasasu",
                [STR_CLUBS_KIT_CLASH] = "Valitse selvemmin erottuvat paidat.",
                [STR_CLUBS_EDITING_HINT] = "Kirjoita nimi  ·  Enter: vahvista  ·  Esc: peru",
                [STR_ROSTER_NAMES_NOTE] =
                    "Sukunimet kunnioittavat paikkakuntien pesisperinnettä eivätkä kuvaa yksittäisiä oikeita pelaajia.",
                [STR_KEYBOARD_SPACE] = "välilyönti",
                [STR_KEYBOARD_ERASE] = "Pyyhi",
                [STR_KEYBOARD_DONE] = "Valmis",
                [STR_KEYBOARD_CANCEL] = "Peru",
                [STR_CLUBS_RESET_EDITS] = "Palauta seurat",
                [STR_CLUBS_RETRY_SAVE] = "Yritä uudelleen",

                [STR_HELP_PAGE_NUM_FMT] = "%d / %d",
                [STR_HELP_CONTROLS_TITLE] = "Ohjaus",
                [STR_HELP_CONTROLS_BODY] =
                    "Peli: valitse Puolten valinta -ruudussa näppäimistö, peliohjain tai kosketusohjain.\n\n"
                    "Valikot: liiku näppäimistöllä tai peliohjaimella. 1. toiminto valitsee, 2. palaa.\n\n"
                    "Osoita tai klikkaa hiirellä, napauta kosketuksella. Pelin kosketusohjain ei näy valikoissa.",
                [STR_HELP_BATTING_TITLE] = "Lyöminen",
                [STR_HELP_BATTING_BODY] =
                    "Lyö 1. toiminnolla (kosketuksella Lyö). Voimamittari pyyhkäisee kerran, kun lukkari "
                    "aloittaa syöttöliikkeen. Jos et paina 1. toimintanäppäintä ennen pyyhkäisyn päättymistä, "
                    "lyöjä ei lyö.\n\n"
                    "Paina 1. toimintanäppäintä kerran haluamallasi voimalla. Pieni voima tekee näpyn ja suurempi "
                    "voima lyö kovempaa. Kun syöttö on ilmassa, merkki laskeutuu mittarin poikki. Paina "
                    "1. toimintanäppäintä uudelleen keltaisella alueella määrittääksesi lyönnin korkeuden.\n\n"
                    "Jos lukitsit voiman väärään syöttöön, voit perua lyönnin ennen osumaa painamalla "
                    "2. toimintoa (Peru). Suuntaa lyöntiä sivuaskelilla (Suuntaus).\n\n"
                    "Kun lyöntipaikka on tyhjä, selaa lyöjiä ja jokereita 2. toimintanäppäimellä "
                    "(Vaihda) ja valitse lyöjä 1. toimintanäppäimellä (Valitse).",
                [STR_HELP_RUNNING_TITLE] = "Eteneminen",
                [STR_HELP_RUNNING_BODY] =
                    "Etenemistä ohjataan suuntanäppäimillä. Jokainen suunta vastaa yhtä pesää: "
                    "alas on kotipesä, vasen ykköspesä, oikea kakkospesä ja ylös kolmospesä.\n\n"
                    "Paina suuntanäppäintä kerran ajastaaksesi lähdön syöttöön. Pesillä olevat etenijät "
                    "lähtevät heti, kun pallo irtoaa lukkarin kädestä, ja lyöjä heti lyönnin tai näpyn "
                    "jälkeen. Kaksoisnapauta suuntanäppäintä lähettääksesi etenijän heti (lyöjä voi lähteä "
                    "kotipesästä vasta vuoronsa ensimmäisen syötön jälkeen).\n\n"
                    "Jos haluat kutsua liikkeelle lähteneen etenijän takaisin lähtöpesälle, paina "
                    "lähtöpesän suuntanäppäintä kerran. Etenijä kääntyy takaisin, jos hänellä on yhä "
                    "pesäturva.\n\n"
                    "Kun lukkari syöttää riittävästi vääriä, voit ottaa vapaataipaleen. "
                    "1. toiminto hyväksyy (Ota) ja 2. hylkää (Ei).",
                [STR_HELP_PITCHING_TITLE] = "Syöttäminen",
                [STR_HELP_PITCHING_BODY] =
                    "Syöttöön tarvitaan kolme 1. toiminnon painallusta (kosketuksella Syötä). Ensimmäinen painallus "
                    "käynnistää voimamittarin ja toinen lukitsee syötön korkeuden sekä aloittaa syöttöliikkeen. "
                    "Jos mittari ehtii loppuun, syöttö peruuntuu.\n\n"
                    "Syöttöliikkeen aikana tähtäysmerkki laskeutuu oikealta. Paina 1. toimintanäppäintä "
                    "kolmannen kerran keltaisella alueella syöttääksesi lautaselle. Pysäytyskohta määrää "
                    "syötön sivusuunnan.\n\n"
                    "Jos et paina tähtäyksen aikana, lukkari tekee valesyötön ja pitää pallon kädessään.\n\n"
                    "Kun lyöjä muuttuu etenijäksi, uusi syöttöoikeus saadaan käyttämällä pallo "
                    "kotipesästä jollakin kenttäpesällä ja tuomalla se takaisin kotipesään. "
                    "Kotiutuskilpailussa syöttöoikeus on aina voimassa.",
                [STR_HELP_FIELDING_TITLE] = "Ulkopeli",
                [STR_HELP_FIELDING_BODY] =
                    "Liikuta aktiivista ulkopelaajaa suuntanäppäimillä. Kun pallo ei ole hallussa, "
                    "1. toiminto vaihtaa ohjattavaa ulkopelaajaa (Vaihda).\n\n"
                    "Kun pallo on hallussa, pelkkä 1. toiminto pudottaa pallon maahan (Pudota). "
                    "Pidä suuntanäppäintä ja 1. toimintanäppäintä pohjassa ladataksesi heittovoimaa ja "
                    "vapauta 1. toiminto (Heitä) heittääksesi kohti kyseistä pesää.\n\n"
                    "Suuntanäppäimet vastaavat pesiä: alas on kotipesä, vasen ykköspesä, oikea kakkospesä "
                    "ja ylös kolmospesä.",
                [STR_HELP_ABOUT_TITLE] = "Tietoja",
                [STR_HELP_ABOUT_BODY] =
                    "Suomalaista pesäpalloa tietokoneella vuodesta 2013.\n\n"
                    "Pelaajien sukunimet eivät kuvaa yksittäisiä oikeita henkilöitä, vaan ne kunnioittavat "
                    "kunkin paikkakunnan ja seuran yhteistä perinnettä ja henkeä.",

                [STR_PAUSE_TITLE] = "TAUKO",
                [STR_PAUSE_RESUME] = "Jatka",
                [STR_MAIN_MENU] = "Päävalikko",

                [STR_UI_BACK] = "< Takaisin",
                [STR_UI_PREV] = "< Edellinen",
                [STR_UI_NEXT] = "Seuraava >",
                [STR_UI_READY] = "Valmis",
                [STR_UI_SWAPPING] = "Merkitty vaihtoon",
                [STR_UI_SCOUT_FASTEST_FMT] = "Nopein: %s (%d)",
                [STR_UI_SCOUT_STRONGEST_FMT] = "Voimakkain: %s (%d)",
                [STR_UI_TOUCH_SWAP_HINT] = "Valitse kaksi pelaajaa vaihtaaksesi järjestystä",
                [STR_CONTEST_LINE_UP_HINT] = "Valitse pelaaja vapauttaaksesi paikan ja sitten tilalle tuleva",

                [STR_HUD_OUT] = "PALO",
                [STR_HUD_WOUNDED] = "HAAVA",
                [STR_HUD_RUN] = "JUOKSU!",
                [STR_HUD_FOUL] = "LAITON",
                [STR_HUD_STRIKE] = "OIKEA",
                [STR_HUD_BALL] = "VÄÄRÄ",
                [STR_HUD_INNING_ENDING] = "VUORONVAIHTO",
                [STR_HUD_NEXT_PAIR] = "SEURAAVA PARI",
                [STR_HUD_TWO_RUNS] = "KAKSI JUOKSUA!",
                [STR_HUD_DECISIVE_RUN] = "RATKAISUJUOKSU!",
                [STR_HUD_MATCH_ENDING] = "PELI PÄÄTTYY!",
                [STR_HUD_FREE_WALK_PROMPT] = "Vapaataival?",
                [STR_HUD_CHOOSE_BATTER_FMT] = "Lyöjä (%s / %s)",
                [STR_HUD_THROW_TO_BASE] = "HEITÄ PESÄLLE",
                [STR_HUD_PLAYER_STATS_FMT] = "N%d V%d",
                [STR_HUD_INNING_FMT] = "Vuoro %d",
                [STR_HUD_PAIR_FMT] = "Pari %d/%d",
                [STR_HUD_BALLS_FMT] = "Väärät %d",
                [STR_HUD_STRIKES_FMT] = "Lyönnit %d",
                [STR_HUD_RUNS_FMT] = "Juoksut %d - %d",
                [STR_HUD_HOME_SHORT] = "K",
                [STR_HUD_P1_SHORT] = "P1",
                [STR_HUD_P2_SHORT] = "P2",
                [STR_HUD_METER_SWING] = "Lyönti",
                [STR_HUD_METER_PITCH] = "Syöttö",
                [STR_HUD_METER_THROW] = "Heitto",
                [STR_HUD_OFFER_TAKE] = "Ota",
                [STR_HUD_OFFER_DECLINE] = "Ei",
                [STR_HUD_OFFER_SELECT] = "Valitse",
                [STR_HUD_OFFER_NEXT] = "Vaihda",
                [STR_HUD_SKIP_RETURN] = "Ohita",
                [STR_HINT_PITCH_RIGHTS] = "Käytä pallo pesällä",
                [STR_HINT_PITCHER_OFF_PLATE] = "Palaa lautaselle syöttämään",
                [STR_HINT_WAIT_FREE_WALK] = "Odota vapaataivalpäätöstä",
                [STR_HINT_WAIT_BATTER] = "Odota lyöjää kotipesään",
                [STR_HINT_BATTER_FIRST_PITCH] = "Lyöjä ei voi edetä ennen ensisyöttöä",
                [STR_HINT_THROW_TOO_CLOSE] = "Olet jo sillä pesällä",
                [STR_HINT_DROP_KOPPI] = "Pudota koppi?",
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
            [STR_SIDE_SELECT_SUMMARY_CONTEST_FMT] = "Home-Run Contest · %d pairs",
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
            [STR_PHASE_CONTEST_ROUND_FMT] = "Round %d",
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
            [STR_CLUBS_TITLES_FMT] = "Finnish champions %dx",
            [STR_SEASON_SAVE] = "Save",
            [STR_SEASON_LOAD_TITLE] = "Load Season",
            [STR_SEASON_SAVE_TITLE] = "Save Season",
            [STR_SEASON_SAVE_FAILED] = "Save failed. Try again.",
            [STR_SAVING] = "Saving...",
            [STR_SAVE_FAILED] = "Save failed.",
            [STR_SEASON_REPLACE_INCOMPATIBLE] = "Replace incompatible save",
            [STR_SEASON_REPLACE_INVALID] = "Replace unreadable save",
            [STR_SEASON_LOAD_FAILED] = "This save could not be read.",
            [STR_SEASON_SAVE_INCOMPATIBLE] = "This save is from an incompatible game version.",
            [STR_SEASON_EMPTY_SLOT] = "Empty slot",
            [STR_SEASON_PRESET_MINIMAL] = "Minimal",
            [STR_SEASON_PRESET_BALANCED] = "Balanced",
            [STR_SEASON_PRESET_SUPERPESIS] = "Superpesis",
            [STR_SEASON_PRESET_PLAYOFFS] = "Playoffs",
            [STR_SEASON_PRESET_CUSTOM] = "Custom",
            [STR_SEASON_YOUR_CLUB] = "Your Club",
            [STR_SEASON_FORMAT_LABEL] = "Format",
            [STR_SEASON_FMT_FULL] = "Regular Season + Playoffs",
            [STR_SEASON_FMT_PLAYOFFS] = "Playoffs Only",
            [STR_SEASON_ROUNDS_LABEL] = "Rounds",
            [STR_SEASON_PLAYOFF_CLUBS_LABEL] = "Playoff Clubs",
            [STR_SEASON_SERIES_LABEL] = "Playoff Series",
            [STR_SEASON_BO1] = "Best of 1",
            [STR_SEASON_BO3] = "Best of 3",
            [STR_SEASON_BO5] = "Best of 5",
            [STR_SEASON_START] = "Start Season >",
            [STR_SEASON_PICK_CLUBS] = "Pick Clubs >",
            [STR_SEASON_PICK_CLUBS_TITLE] = "Pick Playoff Clubs",
            [STR_SEASON_PICK_COUNT_FMT] = "Selected %d / %d",
            [STR_SEASON_TAB_STANDINGS] = "Standings",
            [STR_SEASON_TAB_SCHEDULE] = "Schedule",
            [STR_SEASON_TAB_PLAYOFFS] = "Playoffs",
            [STR_SEASON_TAB_STATS] = "Stats",
            [STR_SEASON_PLAY_MATCH] = "Play Match >",
            [STR_SEASON_SIM_ROUND] = "Simulate Round >",
            [STR_SEASON_CEREMONY_BTN] = "Champions' Ceremony >",
            [STR_SEASON_ROUND_FMT] = "Round %d / %d",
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
            [STR_SEASON_COL_V] = "W",
            [STR_SEASON_COL_H] = "L",
            [STR_SEASON_COL_J] = "R",
            [STR_SEASON_COL_P] = "PTS",
            [STR_SEASON_COL_KL] = "HR + RBI",
            [STR_SEASON_COL_YHT] = "TOT",
            [STR_SEASON_COL_TUODUT] = "RUNS",
            [STR_SEASON_CEREMONY_TITLE] = "FINNISH CHAMPIONS",
            [STR_SEASON_GOLD] = "GOLD",
            [STR_SEASON_SILVER] = "SILVER",
            [STR_SEASON_BRONZE] = "BRONZE",
            [STR_SEASON_AWARD_BATTER] = "Top RBI",
            [STR_SEASON_AWARD_RUNNER] = "Top Runner",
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
                "Tap menu buttons and drag lists to scroll. On the field, you can also tap choices like a free walk.",
            [STR_CONTROLS_MENU_NOTE] = "In menus, Action 1 selects, Action 2 goes back, and Strafe turns tabs.",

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
            [STR_CLUBS_PREVIEW_HOME] = "Home Kit",
            [STR_CLUBS_PREVIEW_AWAY] = "Away Kit",
            [STR_CLUBS_KIT_CLASH] = "Choose more distinct jersey colors.",
            [STR_CLUBS_EDITING_HINT] = "Type name  ·  Enter: confirm  ·  Esc: cancel",
            [STR_ROSTER_NAMES_NOTE] =
                "Surnames honour each town's pesäpallo heritage and do not depict specific real individuals.",
            [STR_KEYBOARD_SPACE] = "space",
            [STR_KEYBOARD_ERASE] = "Erase",
            [STR_KEYBOARD_DONE] = "Done",
            [STR_KEYBOARD_CANCEL] = "Cancel",
            [STR_CLUBS_RESET_EDITS] = "Reset Edits",
            [STR_CLUBS_RETRY_SAVE] = "Try Again",

            [STR_HELP_PAGE_NUM_FMT] = "%d / %d",
            [STR_HELP_CONTROLS_TITLE] = "Controls",
            [STR_HELP_CONTROLS_BODY] =
                "Play: assign a keyboard, gamepad or touch controller to your team on Choose Sides.\n\n"
                "Menus: move with a keyboard or gamepad. Action 1 selects; Action 2 goes back.\n\n"
                "Hover or click buttons with a mouse, or tap them. Match touch controls stay hidden in menus.",
            [STR_HELP_BATTING_TITLE] = "Batting",
            [STR_HELP_BATTING_BODY] = "Bat with Action 1 (Swing on touch). The power meter sweeps once "
                                      "when the pitcher begins the windup. If you do not press the action "
                                      "key before the sweep ends, the batter will not swing.\n\n"
                                      "To bat, press the action key once at the desired power. Low power "
                                      "bunts and higher power swings. Once the pitch is in the air, the "
                                      "marker descends across the meter. Press the action key again in "
                                      "the yellow area to set the elevation angle.\n\n"
                                      "On a bad pitch, press Action 2 (Cancel) before contact to withdraw the "
                                      "swing. Use Strafe (Aim) to adjust the horizontal angle.\n\n"
                                      "When there is no batter, browse available batters and jokers with "
                                      "Action 2 (Next) and select one with Action 1 (Pick).",
            [STR_HELP_RUNNING_TITLE] = "Running",
            [STR_HELP_RUNNING_BODY] = "Running is controlled by the direction keys. Every direction key "
                                      "represents a base: down is home, left is first base, right is "
                                      "second base, and up is third base.\n\n"
                                      "Press a direction key once to synchronize running with the pitch. "
                                      "Baserunners start running as soon as the pitch leaves the pitcher's "
                                      "hand, and the batter starts after finishing the swing or bunt. "
                                      "Double-tap a direction key to send a runner immediately (the batter "
                                      "may leave home only after the first pitch of their turn).\n\n"
                                      "To call a runner back to their starting base, press that base's "
                                      "direction key once. The runner turns back if they still have safety "
                                      "on that base.\n\n"
                                      "If the pitcher throws enough balls (wrong pitches), you will be "
                                      "prompted to take a free walk. Action 1 accepts (Take) and "
                                      "Action 2 declines (No).",
            [STR_HELP_PITCHING_TITLE] = "Pitching",
            [STR_HELP_PITCHING_BODY] = "Pitch with three presses of Action 1 (Pitch on touch). Press it "
                                       "once to start the power meter sweeping, and press it again at the "
                                       "desired height to lock pitch power and begin the windup. Letting "
                                       "the sweep run out cancels the pitch.\n\n"
                                       "During the windup the aim marker descends from the right. Press "
                                       "the action key a third time in the yellow area to pitch onto the "
                                       "plate. Where the marker stops sets the horizontal direction of the "
                                       "pitch.\n\n"
                                       "If you do not press during the aim descent, the pitcher makes a "
                                       "fake pitch and keeps the ball.\n\n"
                                       "After a batter becomes a runner, earn pitch rights for the next "
                                       "batter by moving the ball from home to any field base and back "
                                       "to home. In the home-run contest, pitch rights are always granted.",
            [STR_HELP_FIELDING_TITLE] = "Fielding",
            [STR_HELP_FIELDING_BODY] = "Move the active fielder with the direction keys. When you do not "
                                       "have the ball, Action 1 switches to another fielder (Switch).\n\n"
                                       "With the ball, Action 1 alone drops it (Drop). Hold a direction and "
                                       "Action 1 (Throw) to charge throwing power, then release Action 1 to "
                                       "throw toward that base.\n\n"
                                       "The direction keys match the bases: down is home, left is first "
                                       "base, right is second base, and up is third base.",
            [STR_HELP_ABOUT_TITLE] = "About",
            [STR_HELP_ABOUT_BODY] = "PNB is a pesäpallo game, in development since 2013.\n\n"
                                    "Player surnames do not depict specific real people; they honor "
                                    "the shared heritage and spirit of each municipality and club.",

            [STR_PAUSE_TITLE] = "PAUSED",
            [STR_PAUSE_RESUME] = "Resume",
            [STR_MAIN_MENU] = "Main menu",

            [STR_UI_BACK] = "< Back",
            [STR_UI_PREV] = "< Previous",
            [STR_UI_NEXT] = "Next >",
            [STR_UI_READY] = "Ready",
            [STR_UI_SWAPPING] = "Marked to swap",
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
            [STR_HUD_INNING_ENDING] = "HALF-INNING ENDS",
            [STR_HUD_NEXT_PAIR] = "NEXT PAIR",
            [STR_HUD_TWO_RUNS] = "TWO RUNS!",
            [STR_HUD_DECISIVE_RUN] = "DECISIVE RUN!",
            [STR_HUD_MATCH_ENDING] = "MATCH OVER!",
            [STR_HUD_FREE_WALK_PROMPT] = "Free walk?",
            [STR_HUD_CHOOSE_BATTER_FMT] = "Batter (%s / %s)",
            [STR_HUD_THROW_TO_BASE] = "THROW TO A BASE",
            [STR_HUD_PLAYER_STATS_FMT] = "S%d P%d",
            [STR_HUD_INNING_FMT] = "Inning %d",
            [STR_HUD_PAIR_FMT] = "Pair %d/%d",
            [STR_HUD_BALLS_FMT] = "Balls %d",
            [STR_HUD_STRIKES_FMT] = "Strikes %d",
            [STR_HUD_RUNS_FMT] = "Runs %d - %d",
            [STR_HUD_HOME_SHORT] = "H",
            [STR_HUD_P1_SHORT] = "P1",
            [STR_HUD_P2_SHORT] = "P2",
            [STR_HUD_METER_SWING] = "Swing",
            [STR_HUD_METER_PITCH] = "Pitch",
            [STR_HUD_METER_THROW] = "Throw",
            [STR_HUD_OFFER_TAKE] = "Take",
            [STR_HUD_OFFER_DECLINE] = "No",
            [STR_HUD_OFFER_SELECT] = "Pick",
            [STR_HUD_OFFER_NEXT] = "Next",
            [STR_HUD_SKIP_RETURN] = "Skip",
            [STR_HINT_PITCH_RIGHTS] = "Throw to a base first",
            [STR_HINT_PITCHER_OFF_PLATE] = "Step onto the plate to pitch",
            [STR_HINT_WAIT_FREE_WALK] = "Waiting for free walk decision",
            [STR_HINT_WAIT_BATTER] = "Wait for the batter to step up",
            [STR_HINT_BATTER_FIRST_PITCH] = "Batter cannot leave before first pitch",
            [STR_HINT_THROW_TOO_CLOSE] = "Already on that base",
            [STR_HINT_DROP_KOPPI] = "Drop the fly ball?",
        },
};

void i18n_set_language(Language lang)
{
    if (lang >= 0 && lang < LANG_COUNT) {
        current_language = lang;
    }
}

Language i18n_get_language(void)
{
    return current_language;
}

void i18n_toggle_language(void)
{
    current_language = (Language)((current_language + 1) % LANG_COUNT);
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

const char* i18n_get_for(Language lang, StringId id)
{
    if (lang < 0 || lang >= LANG_COUNT || id < 0 || id >= STR_COUNT) {
        return "";
    }
    return STRINGS[lang][id] ? STRINGS[lang][id] : "";
}

const char* i18n_get(StringId id)
{
    return i18n_get_for(current_language, id);
}
