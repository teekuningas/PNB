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
            [STR_MENU_PLAY] = "Pelaa",
            [STR_MENU_CUP] = "Cup",
            [STR_MENU_HELP] = "Ohjeet",
            [STR_MENU_LANGUAGE] = "Kieli: Suomi",
            [STR_MENU_QUIT] = "Lopeta",
            [STR_MENU_KEY_HINT] = "Nuolet: liiku  ·  Enter: valitse  ·  Oikea Shift: takaisin",

            [STR_SETUP_TITLE] = "Ottelun asetukset",
            [STR_TEAM_1] = "Joukkue 1",
            [STR_TEAM_2] = "Joukkue 2",
            [STR_CONTROLLED_BY] = "Ohjaus",
            [STR_PAD_1] = "Pelaaja 1",
            [STR_PAD_2] = "Pelaaja 2",
            [STR_AI] = "Tekoäly",
            [STR_INNINGS] = "Vuoroparit",

            [STR_BATTING_ORDER_TITLE] = "Lyöntijärjestys",
            [STR_BATTING_ORDER_HINT] = "Nuolet: liiku  ·  Enter: vaihda pelaajia tai Jatka",
            [STR_HOMERUN_CONTEST_TITLE] = "Kotiutuskilpailu",
            [STR_HOMERUN_CONTEST_HINT] = "Nuolet: liiku  ·  Enter: valitse  ·  Oikea Shift: peru",
            [STR_COL_NAME] = "Nimi",
            [STR_COL_SPEED] = "Nopeus",
            [STR_COL_POWER] = "Voima",
            [STR_COL_ROLE] = "Rooli",
            [STR_ROLE_BATTER] = "Lyöjä",
            [STR_ROLE_RUNNER] = "Etenijä",
            [STR_CONTINUE] = "Jatka",
            [STR_JOKER_SHORT] = "J",

            [STR_HUTUNKEITTO_WHO_BATS_FIRST] = "Kumpi aloittaa sisällä?",

            [STR_GAME_OVER_VICTORY_FMT] = "Joukkue %d voitti!",
            [STR_GAME_OVER_CONGRATS_FMT] = "Onnittelut, %s!",
            [STR_GAME_OVER_MATCHUP_FMT] = "%s  -  %s",
            [STR_GAME_OVER_CONTINUE_HINT] = "Paina Enter jatkaaksesi",
            [STR_PERIOD_1_FMT] = "1. jakso   %d - %d",
            [STR_PERIOD_2_FMT] = "2. jakso   %d - %d",
            [STR_SUPER_INNING_FMT] = "Supervuoropari   %d - %d",
            [STR_HOMERUN_CONTEST_FMT] = "Kotiutuskilpailu   %d - %d",

            [STR_PERIOD_SUMMARY_P1_TITLE] = "1. jakso päättyi",
            [STR_PERIOD_SUMMARY_SUPER_TITLE] = "Supervuoropari!",
            [STR_PERIOD_SUMMARY_CONTEST_TITLE] = "Kotiutuskilpailu!",
            [STR_PERIOD_SUMMARY_CONTEST_EXTRA_TITLE] = "Kotiutuskilpailun jatkokierros!",
            [STR_PERIOD_SUMMARY_LEADS_FMT] = "%s johtaa jaksoin 1 - 0",
            [STR_PERIOD_SUMMARY_P1_TIED] = "1. jakso tasan · 2. jakso ratkaisee",
            [STR_PERIOD_SUMMARY_SUPER_SITUATION] = "Jaksot tasan · supervuoropari ratkaisee",
            [STR_PERIOD_SUMMARY_CONTEST_SITUATION] = "Supervuoropari tasan · kotiutuskilpailu",
            [STR_PERIOD_SUMMARY_CONTEST_EXTRA_SITUATION] = "Kierros tasan · uusi kolmen parin kierros",

            [STR_CUP_RESUME] = "Jatka",
            [STR_CUP_NEW] = "Uusi",
            [STR_CUP_LOAD] = "Lataa",
            [STR_CUP_MENU_TITLE] = "Cup-valikko",
            [STR_CUP_NEXT_DAY] = "Seuraava päivä",
            [STR_CUP_SCHEDULE] = "Otteluohjelma",
            [STR_CUP_TREE] = "Kaavio",
            [STR_CUP_SAVE] = "Tallenna",
            [STR_CUP_WON_FMT] = "%s voitti cupin!",
            [STR_CUP_SELECT_TEAM] = "Valitse joukkue",
            [STR_CUP_WINS_TO_ADVANCE] = "Voittoja jatkoon",
            [STR_NUM_ONE] = "Yksi",
            [STR_NUM_TWO] = "Kaksi",
            [STR_NUM_THREE] = "Kolme",
            [STR_CUP_INNINGS_IN_PERIOD] = "Vuoropareja jaksossa",
            [STR_CUP_NO_CUP] = "Ei käynnissä olevaa cupia.",
            [STR_CUP_DAY_FMT] = "Päivä %d",
            [STR_CUP_LOAD_TITLE] = "Lataa cup",
            [STR_CUP_SAVE_TITLE] = "Tallenna cup",
            [STR_CUP_SLOT_FINISHED_FMT] = "Päivä %d - Cup päättynyt",
            [STR_CUP_SLOT_NEXT_FMT] = "Päivä %d - Seuraava: %s",
            [STR_CUP_SLOT_IN_PROGRESS_FMT] = "Päivä %d - Käynnissä",
            [STR_CUP_EMPTY_SLOT] = "Tyhjä paikka",
            [STR_CUP_CHAMPION_TITLE] = "MEILLÄ ON MESTARI!",
            [STR_CUP_CREDITS] = "ERITYISKIITOKSET: JUUSO HEINILÄ, PEKKA HEINILÄ, PETRI ANTTILA, MATTI PITKÄNEN, "
                                "VILLE VILJANMAA, PETRI MIKOLA, TUOMAS NURMELA, MIKKO SYRJÄNEN JA MUUT...",

            [STR_HELP_PAGE_HINT_FMT] = "Sivu %d / %d  ·  Enter: seuraava  ·  Oikea Shift: takaisin",
            [STR_HELP_CONTROLS_TITLE] = "Ohjaimet",
            [STR_HELP_P1_DIR] = "Suuntanäppäimet: Nuolinäppäimet",
            [STR_HELP_P1_ACT1] = "Toimintanäppäin: Enter",
            [STR_HELP_P1_ACT2] = "Toinen toimintanäppäin: Oikea Shift",
            [STR_HELP_P1_STRAFE_L] = "Sivuaskel vasemmalle: Oikea Alt",
            [STR_HELP_P1_STRAFE_R] = "Sivuaskel oikealle: Oikea Ctrl",
            [STR_HELP_P1_PAUSE] = "Tauko / valikko: Esc",
            [STR_HELP_P2_DIR] = "Suuntanäppäimet: T, F, G, H",
            [STR_HELP_P2_ACT1] = "Toimintanäppäin: A",
            [STR_HELP_P2_ACT2] = "Toinen toimintanäppäin: Z",
            [STR_HELP_P2_STRAFE_L] = "Sivuaskel vasemmalle: Vasen Ctrl",
            [STR_HELP_P2_STRAFE_R] = "Sivuaskel oikealle: Vasen Alt",
            [STR_HELP_P2_PAUSE] = "Tauko / valikko: Q",
            [STR_HELP_BATTING_TITLE] = "Lyöminen",
            [STR_HELP_BATTING_BODY] =
                "Lyöminen tapahtuu toimintanäppäimellä. Voimamittari pyyhkäisee kerran, kun lukkari "
                "aloittaa syöttöliikkeen. Jos et paina toimintanäppäintä ennen pyyhkäisyn päättymistä, "
                "lyöjä ei lyö.\n\n"
                "Paina toimintanäppäintä kerran haluamallasi voimalla. Pieni voima tekee näpyn ja suurempi "
                "voima lyö kovempaa. Kun syöttö on ilmassa, merkki laskeutuu mittarin poikki. Paina "
                "toimintanäppäintä uudelleen keltaisella alueella määrittääksesi lyönnin korkeuden.\n\n"
                "Jos lukitsit voiman väärään syöttöön, voit perua lyönnin ennen osumaa painamalla toista "
                "toimintanäppäintä. Suuntaa lyöntiä sivusuunnassa sivuaskelnäppäimillä.\n\n"
                "Kun lyöntipaikka on tyhjä, selaa lyöjiä ja jokereita toisella toimintanäppäimellä "
                "ja valitse lyöjä toimintanäppäimellä.",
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
                "Toimintanäppäin hyväksyy ja toinen toimintanäppäin hylkää.",
            [STR_HELP_PITCHING_TITLE] = "Syöttäminen",
            [STR_HELP_PITCHING_BODY] =
                "Syöttäminen tehdään kolmella toimintanäppäimen painalluksella. Ensimmäinen painallus "
                "käynnistää voimamittarin ja toinen lukitsee syötön korkeuden sekä aloittaa syöttöliikkeen. "
                "Jos mittari ehtii loppuun, syöttö peruuntuu.\n\n"
                "Syöttöliikkeen aikana tähtäysmerkki laskeutuu oikealta. Paina toimintanäppäintä "
                "kolmannen kerran keltaisella alueella syöttääksesi lautaselle. Pysäytyskohta määrää "
                "syötön sivusuunnan.\n\n"
                "Jos et paina tähtäyksen aikana, lukkari tekee valesyötön ja pitää pallon kädessään.\n\n"
                "Kun lyöjä muuttuu etenijäksi, uusi syöttöoikeus saadaan käyttämällä pallo "
                "kotipesästä jollakin kenttäpesällä ja tuomalla se takaisin kotipesään. "
                "Kotiutuskilpailussa syöttöoikeus on aina voimassa.",
            [STR_HELP_FIELDING_TITLE] = "Ulkopeli",
            [STR_HELP_FIELDING_BODY] =
                "Liikuta aktiivista ulkopelaajaa suuntanäppäimillä. Kun pallo ei ole hallussa, "
                "toimintanäppäin vaihtaa ohjattavaa ulkopelaajaa.\n\n"
                "Kun pallo on hallussa, pelkkä toimintanäppäimen painallus pudottaa pallon maahan. "
                "Pidä suuntanäppäintä ja toimintanäppäintä pohjassa ladataksesi heittovoimaa ja "
                "vapauta toimintanäppäin heittääksesi kohti kyseistä pesää.\n\n"
                "Suuntanäppäimet vastaavat pesiä: alas on kotipesä, vasen ykköspesä, oikea kakkospesä "
                "ja ylös kolmospesä.",

            [STR_HUD_PAUSED] = "TAUKO · Enter: jatka · Esc: valikko",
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
            [STR_HUD_THROW_TO_BASE] = "HEITÄ PESÄLLE",
            [STR_HUD_PLAYER_STATS_FMT] = "N%d V%d",
            [STR_HUD_INNING_FMT] = "Vuoro %d",
            [STR_HUD_PAIR_FMT] = "Pari %d/%d",
            [STR_HUD_BALLS_FMT] = "Väärät %d",
            [STR_HUD_STRIKES_FMT] = "Lyönnit %d",
            [STR_HUD_RUNS_FMT] = "Juoksut %d - %d",
        },
    [LANG_EN] = {
        [STR_LOADING_TITLE] = "Loading resources...",
        [STR_LOADING_SUBTITLE] = "Your patience is appreciated",
        [STR_LOADING_CREDIT] = "Erkka Heinilä 2013",

        [STR_GAME_TITLE] = "P N B",
        [STR_MENU_PLAY] = "Play",
        [STR_MENU_CUP] = "Cup",
        [STR_MENU_HELP] = "Help",
        [STR_MENU_LANGUAGE] = "Language: English",
        [STR_MENU_QUIT] = "Quit",
        [STR_MENU_KEY_HINT] = "Arrows: move  ·  Enter: select  ·  Right Shift: back",

        [STR_SETUP_TITLE] = "Game Setup",
        [STR_TEAM_1] = "Team 1",
        [STR_TEAM_2] = "Team 2",
        [STR_CONTROLLED_BY] = "Controlled by",
        [STR_PAD_1] = "Player 1",
        [STR_PAD_2] = "Player 2",
        [STR_AI] = "AI",
        [STR_INNINGS] = "Innings",

        [STR_BATTING_ORDER_TITLE] = "Change Batting Order",
        [STR_BATTING_ORDER_HINT] = "Arrows: move  ·  Enter: swap players or Continue",
        [STR_HOMERUN_CONTEST_TITLE] = "Homerun Contest Setup",
        [STR_HOMERUN_CONTEST_HINT] = "Arrows: move  ·  Enter: select  ·  Right Shift: undo",
        [STR_COL_NAME] = "Name",
        [STR_COL_SPEED] = "Speed",
        [STR_COL_POWER] = "Power",
        [STR_COL_ROLE] = "Role",
        [STR_ROLE_BATTER] = "Batter",
        [STR_ROLE_RUNNER] = "Runner",
        [STR_CONTINUE] = "Continue",
        [STR_JOKER_SHORT] = "J",

        [STR_HUTUNKEITTO_WHO_BATS_FIRST] = "Who bats first?",

        [STR_GAME_OVER_VICTORY_FMT] = "Team %d is victorious!",
        [STR_GAME_OVER_CONGRATS_FMT] = "Congratulations, %s!",
        [STR_GAME_OVER_MATCHUP_FMT] = "%s  -  %s",
        [STR_GAME_OVER_CONTINUE_HINT] = "Press Enter to continue",
        [STR_PERIOD_1_FMT] = "First period   %d - %d",
        [STR_PERIOD_2_FMT] = "Second period   %d - %d",
        [STR_SUPER_INNING_FMT] = "Super inning   %d - %d",
        [STR_HOMERUN_CONTEST_FMT] = "Homerun contest   %d - %d",

        [STR_PERIOD_SUMMARY_P1_TITLE] = "First period complete",
        [STR_PERIOD_SUMMARY_SUPER_TITLE] = "Super inning!",
        [STR_PERIOD_SUMMARY_CONTEST_TITLE] = "Homerun contest!",
        [STR_PERIOD_SUMMARY_CONTEST_EXTRA_TITLE] = "Homerun contest · extra round!",
        [STR_PERIOD_SUMMARY_LEADS_FMT] = "%s leads 1 - 0 in periods",
        [STR_PERIOD_SUMMARY_P1_TIED] = "First period tied · second period decides",
        [STR_PERIOD_SUMMARY_SUPER_SITUATION] = "Periods tied · super inning decides",
        [STR_PERIOD_SUMMARY_CONTEST_SITUATION] = "Super inning tied · homerun contest",
        [STR_PERIOD_SUMMARY_CONTEST_EXTRA_SITUATION] = "Round tied · extra 3-pair round",

        [STR_CUP_RESUME] = "Resume",
        [STR_CUP_NEW] = "New",
        [STR_CUP_LOAD] = "Load",
        [STR_CUP_MENU_TITLE] = "Cup Menu",
        [STR_CUP_NEXT_DAY] = "Next day",
        [STR_CUP_SCHEDULE] = "Schedule",
        [STR_CUP_TREE] = "Cup tree",
        [STR_CUP_SAVE] = "Save",
        [STR_CUP_WON_FMT] = "%s has won the cup!",
        [STR_CUP_SELECT_TEAM] = "Select team",
        [STR_CUP_WINS_TO_ADVANCE] = "Wins to advance",
        [STR_NUM_ONE] = "One",
        [STR_NUM_TWO] = "Two",
        [STR_NUM_THREE] = "Three",
        [STR_CUP_INNINGS_IN_PERIOD] = "Innings per period",
        [STR_CUP_NO_CUP] = "No cup in progress.",
        [STR_CUP_DAY_FMT] = "Day %d",
        [STR_CUP_LOAD_TITLE] = "Load Cup",
        [STR_CUP_SAVE_TITLE] = "Save Cup",
        [STR_CUP_SLOT_FINISHED_FMT] = "Day %d - Cup finished",
        [STR_CUP_SLOT_NEXT_FMT] = "Day %d - Next: %s",
        [STR_CUP_SLOT_IN_PROGRESS_FMT] = "Day %d - In progress",
        [STR_CUP_EMPTY_SLOT] = "Empty slot",
        [STR_CUP_CHAMPION_TITLE] = "WE HAVE A CHAMPION!",
        [STR_CUP_CREDITS] = "SPECIAL THANKS TO JUUSO HEINILÄ, PEKKA HEINILÄ, PETRI ANTTILA, MATTI PITKÄNEN, "
                            "VILLE VILJANMAA, PETRI MIKOLA, TUOMAS NURMELA, MIKKO SYRJÄNEN AND OTHERS...",

        [STR_HELP_PAGE_HINT_FMT] = "Page %d / %d  ·  Enter: next  ·  Right Shift: back",
        [STR_HELP_CONTROLS_TITLE] = "Controls",
        [STR_HELP_P1_DIR] = "Direction keys: Arrow keys",
        [STR_HELP_P1_ACT1] = "Action key: Enter",
        [STR_HELP_P1_ACT2] = "Second action key: Right Shift",
        [STR_HELP_P1_STRAFE_L] = "Left strafe: Right Alt",
        [STR_HELP_P1_STRAFE_R] = "Right strafe: Right Ctrl",
        [STR_HELP_P1_PAUSE] = "Pause / menu: Esc",
        [STR_HELP_P2_DIR] = "Direction keys: T, F, G, H",
        [STR_HELP_P2_ACT1] = "Action key: A",
        [STR_HELP_P2_ACT2] = "Second action key: Z",
        [STR_HELP_P2_STRAFE_L] = "Left strafe: Left Ctrl",
        [STR_HELP_P2_STRAFE_R] = "Right strafe: Left Alt",
        [STR_HELP_P2_PAUSE] = "Pause / menu: Q",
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
                                  "If the pitcher throws enough balls (illegal pitches), you will be "
                                  "prompted to take a free walk. Action key accepts and second action "
                                  "key rejects.",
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
                                   "to home. In the homerun contest, pitch rights are always granted.",
        [STR_HELP_FIELDING_TITLE] = "Fielding",
        [STR_HELP_FIELDING_BODY] = "Move the active fielder with the direction keys. When you do not "
                                   "have the ball, the action key switches to another fielder.\n\n"
                                   "When you have the ball, pressing the action key alone drops the "
                                   "ball. Hold a direction key together with the action key to charge "
                                   "throwing power, then release the action key to throw toward that "
                                   "base.\n\n"
                                   "The direction keys match the bases: down is home, left is first "
                                   "base, right is second base, and up is third base.",

        [STR_HUD_PAUSED] = "PAUSED · Enter: resume · Esc: menu",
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
        [STR_HUD_THROW_TO_BASE] = "THROW TO A BASE",
        [STR_HUD_PLAYER_STATS_FMT] = "S%d P%d",
        [STR_HUD_INNING_FMT] = "Inning %d",
        [STR_HUD_PAIR_FMT] = "Pair %d/%d",
        [STR_HUD_BALLS_FMT] = "Balls %d",
        [STR_HUD_STRIKES_FMT] = "Strikes %d",
        [STR_HUD_RUNS_FMT] = "Runs %d - %d",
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
