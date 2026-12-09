#include "i18n.h"

#include <ctype.h>
#include <stddef.h>

static Language current_language = LANG_FI;

static const char* const STRINGS[LANG_COUNT][STR_COUNT] = {
    [LANG_FI] =
        {
            [STR_LOADING_TITLE] = "Ladataan resursseja...",
            [STR_LOADING_SUBTITLE] = "Odota hetki",
            [STR_LOADING_CREDIT] = "Erkka Heinilä 2013",

            [STR_GAME_TITLE] = "P N B",
            [STR_MENU_PLAY] = "Pikapeli",
            [STR_MENU_HOMERUN_CONTEST] = "Kotiutuskilpailu",
            [STR_MENU_CUP] = "Cup",
            [STR_MENU_HELP] = "Ohjeet",
            [STR_MENU_LANGUAGE] = "Kieli: Suomi",
            [STR_MENU_QUIT] = "Lopeta",
            [STR_MENU_KEY_HINT_FMT] = "%s: liiku  ·  %s: valitse  ·  %s: takaisin",
            [STR_FRONT_MENU_KEY_HINT_FMT] = "%s: liiku  ·  %s: valitse",

            [STR_SETUP_TITLE] = "Pikapeli",
            [STR_SETUP_CONTEST_TITLE] = "Kotiutuskilpailu",
            [STR_TEAM_1] = "Joukkue 1",
            [STR_TEAM_2] = "Joukkue 2",
            [STR_CONTROLLED_BY] = "Ohjaus",
            [STR_PAD_1] = "Pelaaja 1",
            [STR_PAD_2] = "Pelaaja 2",
            [STR_TOUCH_CONTROLS] = "Kosketusohjaus",
            [STR_AI] = "Tekoäly",
            [STR_INNINGS_PER_PERIOD] = "Vuoropareja jaksossa",
            [STR_PAIRS_PER_ROUND] = "Pareja kierroksella",
            [STR_SETUP_RANDOM] = "Arvo",
            [STR_SETUP_CHOOSE_SIDES] = "Valitse puolet >",
            [STR_SIDE_SELECT_TITLE] = "Puolten valinta",
            [STR_SIDE_SELECT_CONTROLLERS] = "Ohjaimet",
            [STR_SIDE_SELECT_HINT] = "Vasen / Oikea: siirrä ohjain joukkueelle",
            [STR_SIDE_SELECT_UNASSIGNED] = "Vapaa",
            [STR_SIDE_SELECT_CONTINUE_LINEUP] = "Lyöntijärjestykseen >",
            [STR_SIDE_SELECT_CONTINUE_CONTEST] = "Valitse parit >",
            [STR_SIDE_SELECT_SUMMARY_NORMAL_FMT] = "%d vp / jakso",
            [STR_SIDE_SELECT_SUMMARY_CONTEST_FMT] = "Kotiutuskilpailu · %d paria",
            [STR_INPUT_SRC_KB_FMT] = "Näppäimistö %d (%s)",
            [STR_INPUT_SRC_GAMEPAD_FMT] = "Peliohjain %d",
            [STR_TEAM_RATING_FMT] = "Nopeus %.1f  ·  Voima %.1f",

            [STR_BATTING_ORDER_TITLE] = "Lyöntijärjestys",
            [STR_BATTING_ORDER_HINT_FMT] = "%s: liiku  ·  %s: vaihda pelaajia tai Jatka",
            [STR_BATTING_ORDER_BACK_HINT_FMT] = "%s: liiku  ·  %s: vaihda / Jatka  ·  %s: takaisin",
            [STR_HOMERUN_CONTEST_TITLE] = "Kotiutuskilpailu",
            [STR_HOMERUN_CONTEST_HINT_FMT] = "%s: liiku  ·  %s: valitse  ·  %s: peru",
            [STR_COL_NAME] = "Nimi",
            [STR_COL_SPEED] = "Nopeus",
            [STR_COL_POWER] = "Voima",
            [STR_COL_ROLE] = "Rooli",
            [STR_ROLE_BATTER] = "Lyöjä",
            [STR_ROLE_RUNNER] = "Etenijä",
            [STR_CONTINUE] = "Jatka",
            [STR_JOKER_SHORT] = "J",

            [STR_HUTUNKEITTO_WHO_BATS_FIRST] = "Kumpi aloittaa sisällä?",
            [STR_HUTUNKEITTO_GRIP_HINT_FMT] = "%s / %s: säädä otetta  ·  %s: valmis",
            [STR_HUTUNKEITTO_CHOOSE_HINT_FMT] = "%s / %s: valitse joukkue  ·  %s: vahvista",
            [STR_HUTUNKEITTO_WINNER_CHOOSES_FMT] = "%s voitti ottelun alun hutunkeiton ja valitsee.",

            [STR_GAME_OVER_TEAM_WINS_FMT] = "%s voitti!",
            [STR_GAME_OVER_MATCHUP_FMT] = "%s  -  %s",
            [STR_GAME_OVER_CONTINUE_HINT_FMT] = "Paina %s jatkaaksesi",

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

            [STR_CUP_RESUME] = "Jatka",
            [STR_CUP_NEW] = "Uusi",
            [STR_CUP_LOAD] = "Lataa",
            [STR_CUP_MENU_TITLE] = "Cup-valikko",
            [STR_CUP_NEXT_DAY] = "Seuraava päivä",
            [STR_CUP_SCHEDULE] = "Otteluohjelma",
            [STR_CUP_TREE] = "Kaavio",
            [STR_CUP_TREE_TITLE] = "Cup-kaavio",
            [STR_CUP_SAVE] = "Tallenna",
            [STR_CUP_WON_FMT] = "%s voitti cupin!",
            [STR_CUP_CHAMPION_BANNER_FMT] = "Mestari: %s",
            [STR_CUP_YOUR_TEAM_TAG] = "Oma joukkue",
            [STR_CUP_SELECT_TEAM] = "Valitse joukkue",
            [STR_CUP_WINS_TO_ADVANCE] = "Voittoja jatkoon",
            [STR_NUM_ONE] = "Yksi",
            [STR_NUM_TWO] = "Kaksi",
            [STR_NUM_THREE] = "Kolme",
            [STR_CUP_NO_CUP] = "Ei käynnissä olevaa cupia.",
            [STR_CUP_FINISHED] = "Cup on päättynyt.",
            [STR_CUP_SAVE_FAILED] = "Tallennus epäonnistui.",
            [STR_CUP_DAY_FMT] = "Päivä %d",
            [STR_CUP_LOAD_TITLE] = "Lataa cup",
            [STR_CUP_SAVE_TITLE] = "Tallenna cup",
            [STR_CUP_SLOT_FINISHED_FMT] = "Päivä %d - Cup päättynyt",
            [STR_CUP_SLOT_NEXT_FMT] = "Päivä %d - Seuraava: %s",
            [STR_CUP_SLOT_IN_PROGRESS_FMT] = "Päivä %d - Käynnissä",
            [STR_CUP_EMPTY_SLOT] = "Tyhjä paikka",
            [STR_CUP_CHAMPION_TITLE] = "MEILLÄ ON MESTARI!",
            [STR_CUP_CREDITS] = "ERITYISKIITOKSET: JUUSO HEINILÄ, PEKKA HEINILÄ, PETRI ANTTILA, MATTI PITKÄNEN, "
                                "VILLE VILJANMAA, PETRI MIKOLA, TUOMAS NURMELA, MIKKO SYRJÄNEN, ANTTI NIEMI JA MUUT...",

            [STR_HELP_PAGE_HINT_FMT] = "Sivu %d / %d  ·  %s / %s: vaihda sivua  ·  %s: valikko",
            [STR_HELP_CONTROLS_TITLE] = "Näppäimet",
            [STR_HELP_CTRL_DIR_FMT] = "Suuntanäppäimet: %s",
            [STR_HELP_CTRL_ACT1_FMT] = "1. toimintanäppäin: %s",
            [STR_HELP_CTRL_ACT2_FMT] = "2. toimintanäppäin: %s",
            [STR_HELP_CTRL_STRAFE_L_FMT] = "Sivuaskel vasemmalle: %s",
            [STR_HELP_CTRL_STRAFE_R_FMT] = "Sivuaskel oikealle: %s",
            [STR_HELP_CTRL_PAUSE_FMT] = "Tauko: %s",
            [STR_HELP_BATTING_TITLE] = "Lyöminen",
            [STR_HELP_BATTING_BODY] =
                "Lyöminen tapahtuu 1. toimintanäppäimellä. Voimamittari pyyhkäisee kerran, kun lukkari "
                "aloittaa syöttöliikkeen. Jos et paina 1. toimintanäppäintä ennen pyyhkäisyn päättymistä, "
                "lyöjä ei lyö.\n\n"
                "Paina 1. toimintanäppäintä kerran haluamallasi voimalla. Pieni voima tekee näpyn ja suurempi "
                "voima lyö kovempaa. Kun syöttö on ilmassa, merkki laskeutuu mittarin poikki. Paina "
                "1. toimintanäppäintä uudelleen keltaisella alueella määrittääksesi lyönnin korkeuden.\n\n"
                "Jos lukitsit voiman väärään syöttöön, voit perua lyönnin ennen osumaa painamalla "
                "2. toimintanäppäintä. Suuntaa lyöntiä sivusuunnassa sivuaskelnäppäimillä.\n\n"
                "Kun lyöntipaikka on tyhjä, selaa lyöjiä ja jokereita 2. toimintanäppäimellä "
                "ja valitse lyöjä 1. toimintanäppäimellä.",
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
                "1. toimintanäppäin hyväksyy ja 2. toimintanäppäin hylkää.",
            [STR_HELP_PITCHING_TITLE] = "Syöttäminen",
            [STR_HELP_PITCHING_BODY] =
                "Syöttäminen tehdään kolmella 1. toimintanäppäimen painalluksella. Ensimmäinen painallus "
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
                "1. toimintanäppäin vaihtaa ohjattavaa ulkopelaajaa.\n\n"
                "Kun pallo on hallussa, pelkkä 1. toimintanäppäimen painallus pudottaa pallon maahan. "
                "Pidä suuntanäppäintä ja 1. toimintanäppäintä pohjassa ladataksesi heittovoimaa ja "
                "vapauta 1. toimintanäppäin heittääksesi kohti kyseistä pesää.\n\n"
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
            [STR_PAUSE_HINT_FMT] = "%s: jatka  ·  %s: valitse",
            [STR_PAUSE_CTRL_MOVE_FMT] = "Liiku / pesät: %s",
            [STR_PAUSE_CTRL_ACTIONS_FMT] = "1. toiminto: %s  ·  2. toiminto: %s",
            [STR_PAUSE_CTRL_STRAFE_FMT] = "Sivuaskel: %s / %s",

            [STR_UI_BACK] = "< Takaisin",
            [STR_UI_PREV] = "< Edellinen",
            [STR_UI_NEXT] = "Seuraava >",
            [STR_UI_UNDO] = "Peru",
            [STR_UI_READY] = "Valmis",
            [STR_UI_SWAPPING] = "Valitse pari",
            [STR_UI_SCOUT_FASTEST_FMT] = "Nopein: %s (%d)",
            [STR_UI_SCOUT_STRONGEST_FMT] = "Voimakkain: %s (%d)",
            [STR_UI_TOUCH_TAP_HINT] = "Napauta valitaksesi",
            [STR_UI_TOUCH_SWAP_HINT] = "Napauta kahta pelaajaa vaihtaaksesi järjestystä",
            [STR_UI_TOUCH_CONTEST_HINT] = "Napauta pelaajia valitaksesi lyöjät ja etenijät",
            [STR_UI_TOUCH_GRIP_HINT] = "Säädä otetta ja napauta Valmis",
            [STR_UI_TOUCH_CHOOSE_HINT] = "Napauta aloittavaa joukkuetta",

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
            [STR_HUD_FREE_WALK_PROMPT] = "Vapaataival?",
            [STR_HUD_FREE_WALK_HINT_FMT] = "Vapaataival? (%s / %s)",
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
            [STR_HINT_PITCH_RIGHTS] = "Syöttöoikeus: käytä pallo pesällä!",
            [STR_HINT_PITCHER_OFF_PLATE] = "Palaa lautaselle syöttämään",
            [STR_HINT_WAIT_FREE_WALK] = "Odota vapaataivalpäätöstä",
            [STR_HINT_WAIT_BATTER] = "Odota lyöjää kotipesään",
            [STR_HINT_BATTER_FIRST_PITCH] = "Lyöjä ei voi edetä ennen ensisyöttöä",
            [STR_HINT_THROW_TOO_CLOSE] = "Olet jo sillä pesällä",
            [STR_HINT_DROP_KOPPI_FMT] = "Pudota koppi: %s",
        },
    [LANG_EN] = {
        [STR_LOADING_TITLE] = "Loading resources...",
        [STR_LOADING_SUBTITLE] = "Your patience is appreciated",
        [STR_LOADING_CREDIT] = "Erkka Heinilä 2013",

        [STR_GAME_TITLE] = "P N B",
        [STR_MENU_PLAY] = "Quick Match",
        [STR_MENU_HOMERUN_CONTEST] = "Home-Run Contest",
        [STR_MENU_CUP] = "Cup",
        [STR_MENU_HELP] = "Help",
        [STR_MENU_LANGUAGE] = "Language: English",
        [STR_MENU_QUIT] = "Quit",
        [STR_MENU_KEY_HINT_FMT] = "%s: move  ·  %s: select  ·  %s: back",
        [STR_FRONT_MENU_KEY_HINT_FMT] = "%s: move  ·  %s: select",

        [STR_SETUP_TITLE] = "Quick Match",
        [STR_SETUP_CONTEST_TITLE] = "Home-Run Contest",
        [STR_TEAM_1] = "Team 1",
        [STR_TEAM_2] = "Team 2",
        [STR_CONTROLLED_BY] = "Controlled by",
        [STR_PAD_1] = "Player 1",
        [STR_PAD_2] = "Player 2",
        [STR_TOUCH_CONTROLS] = "Touch controls",
        [STR_AI] = "AI",
        [STR_INNINGS_PER_PERIOD] = "Innings per period",
        [STR_PAIRS_PER_ROUND] = "Pairs per round",
        [STR_SETUP_RANDOM] = "Random",
        [STR_SETUP_CHOOSE_SIDES] = "Choose Sides >",
        [STR_SIDE_SELECT_TITLE] = "Choose Sides",
        [STR_SIDE_SELECT_CONTROLLERS] = "Controllers",
        [STR_SIDE_SELECT_HINT] = "Left / Right: slide a controller onto a team",
        [STR_SIDE_SELECT_UNASSIGNED] = "Unassigned",
        [STR_SIDE_SELECT_CONTINUE_LINEUP] = "Batting Order >",
        [STR_SIDE_SELECT_CONTINUE_CONTEST] = "Pick Pairs >",
        [STR_SIDE_SELECT_SUMMARY_NORMAL_FMT] = "%d inn / period",
        [STR_SIDE_SELECT_SUMMARY_CONTEST_FMT] = "Home-Run Contest · %d pairs",
        [STR_INPUT_SRC_KB_FMT] = "Keyboard %d (%s)",
        [STR_INPUT_SRC_GAMEPAD_FMT] = "Gamepad %d",
        [STR_TEAM_RATING_FMT] = "Speed %.1f  ·  Power %.1f",

        [STR_BATTING_ORDER_TITLE] = "Batting Order",
        [STR_BATTING_ORDER_HINT_FMT] = "%s: move  ·  %s: swap players or Continue",
        [STR_BATTING_ORDER_BACK_HINT_FMT] = "%s: move  ·  %s: swap / Continue  ·  %s: back",
        [STR_HOMERUN_CONTEST_TITLE] = "Home-run Contest",
        [STR_HOMERUN_CONTEST_HINT_FMT] = "%s: move  ·  %s: select  ·  %s: undo",
        [STR_COL_NAME] = "Name",
        [STR_COL_SPEED] = "Speed",
        [STR_COL_POWER] = "Power",
        [STR_COL_ROLE] = "Role",
        [STR_ROLE_BATTER] = "Batter",
        [STR_ROLE_RUNNER] = "Runner",
        [STR_CONTINUE] = "Continue",
        [STR_JOKER_SHORT] = "J",

        [STR_HUTUNKEITTO_WHO_BATS_FIRST] = "Who bats first?",
        [STR_HUTUNKEITTO_GRIP_HINT_FMT] = "%s / %s: adjust grip  ·  %s: ready",
        [STR_HUTUNKEITTO_CHOOSE_HINT_FMT] = "%s / %s: choose team  ·  %s: confirm",
        [STR_HUTUNKEITTO_WINNER_CHOOSES_FMT] = "%s won the opening hutunkeitto and chooses.",

        [STR_GAME_OVER_TEAM_WINS_FMT] = "%s wins!",
        [STR_GAME_OVER_MATCHUP_FMT] = "%s  -  %s",
        [STR_GAME_OVER_CONTINUE_HINT_FMT] = "Press %s to continue",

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

        [STR_CUP_RESUME] = "Resume",
        [STR_CUP_NEW] = "New",
        [STR_CUP_LOAD] = "Load",
        [STR_CUP_MENU_TITLE] = "Cup Menu",
        [STR_CUP_NEXT_DAY] = "Next day",
        [STR_CUP_SCHEDULE] = "Schedule",
        [STR_CUP_TREE] = "Bracket",
        [STR_CUP_TREE_TITLE] = "Cup Bracket",
        [STR_CUP_SAVE] = "Save",
        [STR_CUP_WON_FMT] = "%s has won the cup!",
        [STR_CUP_CHAMPION_BANNER_FMT] = "Champion: %s",
        [STR_CUP_YOUR_TEAM_TAG] = "Your team",
        [STR_CUP_SELECT_TEAM] = "Select team",
        [STR_CUP_WINS_TO_ADVANCE] = "Wins to advance",
        [STR_NUM_ONE] = "One",
        [STR_NUM_TWO] = "Two",
        [STR_NUM_THREE] = "Three",
        [STR_CUP_NO_CUP] = "No cup in progress.",
        [STR_CUP_FINISHED] = "Cup finished.",
        [STR_CUP_SAVE_FAILED] = "Could not save cup.",
        [STR_CUP_DAY_FMT] = "Day %d",
        [STR_CUP_LOAD_TITLE] = "Load Cup",
        [STR_CUP_SAVE_TITLE] = "Save Cup",
        [STR_CUP_SLOT_FINISHED_FMT] = "Day %d - Cup finished",
        [STR_CUP_SLOT_NEXT_FMT] = "Day %d - Next: %s",
        [STR_CUP_SLOT_IN_PROGRESS_FMT] = "Day %d - In progress",
        [STR_CUP_EMPTY_SLOT] = "Empty slot",
        [STR_CUP_CHAMPION_TITLE] = "WE HAVE A CHAMPION!",
        [STR_CUP_CREDITS] = "SPECIAL THANKS TO JUUSO HEINILÄ, PEKKA HEINILÄ, PETRI ANTTILA, MATTI PITKÄNEN, "
                            "VILLE VILJANMAA, PETRI MIKOLA, TUOMAS NURMELA, MIKKO SYRJÄNEN, ANTTI NIEMI AND OTHERS...",

        [STR_HELP_PAGE_HINT_FMT] = "Page %d / %d  ·  %s / %s: change page  ·  %s: menu",
        [STR_HELP_CONTROLS_TITLE] = "Controls",
        [STR_HELP_CTRL_DIR_FMT] = "Direction keys: %s",
        [STR_HELP_CTRL_ACT1_FMT] = "Action key: %s",
        [STR_HELP_CTRL_ACT2_FMT] = "Second action key: %s",
        [STR_HELP_CTRL_STRAFE_L_FMT] = "Left strafe: %s",
        [STR_HELP_CTRL_STRAFE_R_FMT] = "Right strafe: %s",
        [STR_HELP_CTRL_PAUSE_FMT] = "Pause: %s",
        [STR_HELP_BATTING_TITLE] = "Batting",
        [STR_HELP_BATTING_BODY] = "Batting is done with the action key. The power meter sweeps once "
                                  "when the pitcher begins the windup. If you do not press the action "
                                  "key before the sweep ends, the batter will not swing.\n\n"
                                  "To bat, press the action key once at the desired power. Low power "
                                  "bunts and higher power swings. Once the pitch is in the air, the "
                                  "marker descends across the meter. Press the action key again in "
                                  "the yellow area to set the elevation angle.\n\n"
                                  "If you committed power on a bad pitch, press the second action key "
                                  "before contact to withdraw the swing. Adjust the horizontal angle "
                                  "by strafing.\n\n"
                                  "When there is no batter, browse available batters and jokers with "
                                  "the second action key and select one with the action key.",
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
                                  "prompted to take a free walk. The action key accepts and the "
                                  "second action key declines.",
        [STR_HELP_PITCHING_TITLE] = "Pitching",
        [STR_HELP_PITCHING_BODY] = "Pitching uses three presses of the action key. Press the action key "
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
                                   "have the ball, the action key switches to another fielder.\n\n"
                                   "When you have the ball, pressing the action key alone drops the "
                                   "ball. Hold a direction key together with the action key to charge "
                                   "throwing power, then release the action key to throw toward that "
                                   "base.\n\n"
                                   "The direction keys match the bases: down is home, left is first "
                                   "base, right is second base, and up is third base.",
        [STR_HELP_ABOUT_TITLE] = "About",
        [STR_HELP_ABOUT_BODY] = "PNB is a pesäpallo game, in development since 2013.\n\n"
                                "Player surnames do not depict specific real people; they honor "
                                "the shared heritage and spirit of each municipality and club.",

        [STR_PAUSE_TITLE] = "PAUSED",
        [STR_PAUSE_RESUME] = "Resume",
        [STR_MAIN_MENU] = "Main menu",
        [STR_PAUSE_HINT_FMT] = "%s: resume  ·  %s: select",
        [STR_PAUSE_CTRL_MOVE_FMT] = "Move / bases: %s",
        [STR_PAUSE_CTRL_ACTIONS_FMT] = "Action: %s  ·  Second: %s",
        [STR_PAUSE_CTRL_STRAFE_FMT] = "Strafe: %s / %s",

        [STR_UI_BACK] = "< Back",
        [STR_UI_PREV] = "< Previous",
        [STR_UI_NEXT] = "Next >",
        [STR_UI_UNDO] = "Undo",
        [STR_UI_READY] = "Ready",
        [STR_UI_SWAPPING] = "Tap to swap",
        [STR_UI_SCOUT_FASTEST_FMT] = "Fastest: %s (%d)",
        [STR_UI_SCOUT_STRONGEST_FMT] = "Strongest: %s (%d)",
        [STR_UI_TOUCH_TAP_HINT] = "Tap an option to select",
        [STR_UI_TOUCH_SWAP_HINT] = "Tap two players to swap order",
        [STR_UI_TOUCH_CONTEST_HINT] = "Tap players to assign batters and runners",
        [STR_UI_TOUCH_GRIP_HINT] = "Adjust grip and tap Ready",
        [STR_UI_TOUCH_CHOOSE_HINT] = "Tap the team to bat first",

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
        [STR_HUD_FREE_WALK_PROMPT] = "Free walk?",
        [STR_HUD_FREE_WALK_HINT_FMT] = "Free walk? (%s / %s)",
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
        [STR_HINT_PITCH_RIGHTS] = "Pitch rights: throw to a base first!",
        [STR_HINT_PITCHER_OFF_PLATE] = "Step onto the plate to pitch",
        [STR_HINT_WAIT_FREE_WALK] = "Waiting for free walk decision",
        [STR_HINT_WAIT_BATTER] = "Wait for the batter to step up",
        [STR_HINT_BATTER_FIRST_PITCH] = "Batter cannot leave before first pitch",
        [STR_HINT_THROW_TOO_CLOSE] = "Already on that base",
        [STR_HINT_DROP_KOPPI_FMT] = "Drop fly ball: %s",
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
