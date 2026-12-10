// RĪGA-8 on-screen text in two languages: every string the RĪGA-8 build shows, in one table
// (riga8lang.cpp), Latvian first. The language is a global setting (settings.flags.language,
// LV by default); r8lang::current follows it.
//
// The strings are UTF-8 in capitals: the R8 pixel font has capitals and the Latvian letters
// only (ĀČĒĢĪĶĻŅŠŪŽ), so nothing else may appear in them. hosttest/covers checks that every
// string encodes to glyphs the font has (covers_host --check-strings).
#pragma once
#include <stdint.h>

namespace r8lang
{
    enum Lang : uint8_t
    {
        LV = 0,
        EN = 1,
        LANG_COUNT
    };

    // X(ID, "Latvian", "English")
#define R8LANG_STRINGS(X)                                                                                   \
    /* ---- PAUZE (IZVĒLE + SĀKT in a game) */                                                              \
    X(PAUSE_TITLE, "PAUZE", "PAUSE")                                                                       \
    X(PAUSE_CONTINUE_T, "TURPINĀT", "CONTINUE")                                                              \
    X(PAUSE_RESTART_T, "SĀKT NO JAUNA", "START OVER")                                                         \
    X(PAUSE_SAVE_T, "SAGLABĀT", "SAVE")                                                                      \
    X(PAUSE_LOAD_T, "IELĀDĒT", "LOAD")                                                                       \
    X(PAUSE_SETTINGS_T, "IESTATĪJUMI", "SETTINGS")                                                           \
    X(PAUSE_HOME_T, "UZ SĀKUMU", "HOME")                                                                     \
    X(ASK_HOME, "IZIET NO SPĒLES?", "LEAVE THE GAME?")                                                     \
    X(ASK_RESTART, "SĀKT NO JAUNA?", "START OVER?")                                                         \
    X(ASK_LOSE, "NESAGLABĀTĀ SPĒLE PAZUDĪS", "UNSAVED PLAY WILL BE LOST")                                   \
    X(ASK_OVERWRITE, "AIZSTĀT VECO SAGLABĀJUMU?", "REPLACE THE OLD SAVE?")                                  \
    X(ASK_LOAD, "IELĀDĒT SAGLABĀTO SPĒLI?", "LOAD THE SAVED GAME?")                                         \
    X(YES, "JĀ", "YES")                                                                                    \
    X(NO, "NĒ", "NO")                                                                                      \
    X(TOAST_SAVED, "SAGLABĀTS", "SAVED")                                                                   \
    X(TOAST_NO_SAVE, "VĒL NEKAS NAV SAGLABĀTS", "NOTHING SAVED YET")                                        \
    X(TOAST_SAVE_FAILED, "NEIZDEVĀS SAGLABĀT", "COULD NOT SAVE")                                            \
    X(TOAST_LOAD_FAILED, "NEIZDEVĀS IELĀDĒT", "COULD NOT LOAD")                                             \
    /* ---- hint bar */                                                                                     \
    X(HINT_CHOOSE, "IZVĒLĒTIES", "CHOOSE")                                                                 \
    X(HINT_BACK, "ATPAKAĻ", "BACK")                                                                        \
    X(HINT_CHANGE, "MAINĪT", "CHANGE")                                                                     \
    /* ---- IESTATĪJUMI (for everyone) */                                                                   \
    X(SET_LANGUAGE, "VALODA", "LANGUAGE")                                                                  \
    X(SET_CRT, "KINESKOPA EFEKTS", "OLD TV LOOK")                                                          \
    X(SET_ON, "IESLĒGTS", "ON")                                                                            \
    X(SET_OFF, "IZSLĒGTS", "OFF")                                                                          \
    X(SET_PADTEST, "PULTS PĀRBAUDE", "CONTROLLER TEST")                                                    \
    X(SERVICE_TITLE, "SERVISS", "SERVICE")                                                                 \
    /* ---- cover browser */                                                                                \
    X(CB_PLAY, "SPĒLĒT", "PLAY")                                                                           \
    X(CB_BACK, "ATPAKAĻ", "BACK")                                                                          \
    X(CB_INFO, "VAIRĀK", "MORE")                                                                           \
    X(CB_MENU, "IESTATĪJUMI", "SETTINGS")                                                                  \
    X(CB_SCROLL, "RITINĀT", "SCROLL")                                                                      \
    X(CB_UPDOWN, "AUGŠUP/LEJUP", "UP/DOWN")                                                                \
    X(CB_GENRE, "ŽANRS", "GENRE")                                                                          \
    X(CB_PLAYERS, "SPĒLĒTĀJI", "PLAYERS")                                                                  \
    X(CB_RELEASED, "IZNĀCA", "RELEASED")                                                                   \
    X(CB_BY, "AUTORI", "BY")                                                                               \
    X(CB_RATING, "VĒRTĒJUMS", "RATING")                                                                    \
    X(CB_N_PLAYERS, "%s SPĒLĒTĀJI", "%s PLAYERS")                                                          \
    X(CB_1_PLAYER, "1 SPĒLĒTĀJS", "1 PLAYER")                                                              \
    X(CB_FOLDER, "MAPE", "FOLDER")                                                                         \
    X(CB_OPEN, "ATVĒRT", "OPEN")                                                                           \
    X(CB_NO_INFO, "NAV APRAKSTA", "NO DESCRIPTION")                                                        \
    X(CB_MONTHS, "JANV.FEBR.MARTSAPR. MAIJSJŪN. JŪL. AUG. SEPT.OKT. NOV. DEC. ",                          \
      "JAN  FEB  MAR  APR  MAY  JUN  JUL  AUG  SEP  OCT  NOV  DEC  ")                                      \
    /* ---- plain game list (no metadata on the card) */                                                   \
    X(BR_NO_GAMES, "ŠEIT NAV SPĒĻU", "NO GAMES HERE")                                                      \
    X(BR_COPY_GAMES, "IEKOPĒ SPĒLES SD KARTĒ", "COPY GAMES TO THE SD CARD")                                \
    X(BR_SETTINGS, "IESTATĪJUMI", "SETTINGS")                                                              \
    /* ---- video mode probe ("Keep this picture?") */                                                     \
    X(VM_TITLE, "ATTĒLA REŽĪMS", "PICTURE MODE")                                                           \
    X(VM_QUESTION, "VAI REDZI ŠO ATTĒLU?", "CAN YOU SEE THIS?")                                            \
    X(VM_KEEP, "NOSPIED JEBKURU POGU", "PRESS ANY BUTTON")                                                 \
    X(VM_NEXT, "CITS REŽĪMS PĒC %d S", "NEXT MODE IN %d S")                                                \
    X(VM_RETRY, "LAI MAINĪTU: IESLĒDZOT TURI IZVĒLE", "TO CHANGE: HOLD SELECT AT POWER-ON")                       \
    X(VM_SAVED, "SAGLABĀTS", "SAVED")                                                                      \
    /* ---- dialogs and messages */                                                                         \
    X(MSG_ERROR, "RADĀS KĻŪDA", "SOMETHING WENT WRONG")                                                    \
    X(MSG_FATAL, "KĻŪDA:", "ERROR:")                                                                       \
    X(MSG_FATAL_FIX, "IZLABO UN IESLĒDZ NO JAUNA", "FIX IT AND SWITCH ON AGAIN")                            \
    X(MSG_PRESS_BUTTON, "NOSPIED POGU", "PRESS A BUTTON")                                                  \
    X(MSG_NOT_A_GAME, "ŠĪ NAV SPĒLE.", "THIS IS NOT A GAME.")                                               \
    X(MSG_LOADING, "IELĀDĒ...", "LOADING...")                                                              \
    X(MSG_SAVE_FOLDER, "NEVAR IZVEIDOT MAPI SAGLABĀŠANAI", "CANNOT MAKE THE SAVE FOLDER")                  \
    X(MSG_NO_SD, "NAV SD KARTES", "NO SD CARD")                                                            \
    X(MSG_SD_CARD, "SD KARTE NESTRĀDĀ", "THE SD CARD DOES NOT WORK")                                        \
    X(MSG_TOO_BIG, "SPĒLE IR PĀRĀK LIELA", "THE GAME IS TOO BIG")                                           \
    X(MSG_LAGRANGE, "ŠAI SPĒLEI VAJAG VAIRĀK ATMIŅAS", "THIS GAME NEEDS MORE MEMORY")                       \
    /* ---- save and load screen (SERVISS) */                                                               \
    X(SS_TITLE, "SAGLABĀT UN IELĀDĒT", "SAVE AND LOAD")                                                    \
    X(SS_CHOOSE_SLOT, "IZVĒLIES VIETU:", "CHOOSE A SLOT:")                                                  \
    X(SS_SLOT, "VIETA %d", "SLOT %d")                                                                      \
    X(SS_QUICK, "ĀTRĀ", "QUICK")                                                                           \
    X(SS_USED, "AIZŅEMTA", "USED")                                                                         \
    X(SS_EMPTY, "TUKŠA", "EMPTY")                                                                          \
    X(SS_AUTO, "AUTOMĀTISKĀ SAGLABĀŠANA", "AUTOMATIC SAVE")                                                 \
    X(SS_SAVE, "SAGLABĀT", "SAVE")                                                                         \
    X(SS_LOAD, "IELĀDĒT", "LOAD")                                                                          \
    X(SS_DELETE, "DZĒST", "DELETE")                                                                        \
    X(SS_ASK_OVERWRITE, "AIZSTĀT SAGLABĀJUMU?", "REPLACE THIS SAVE?")                                       \
    X(SS_ASK_DELETE, "DZĒST SAGLABĀJUMU?", "DELETE THIS SAVE?")                                             \
    X(SS_ASK_LOAD_QUICK, "IELĀDĒT ĀTRO SAGLABĀJUMU?", "LOAD THE QUICK SAVE?")                                \
    X(SS_ASK_OVERWRITE_QUICK, "AIZSTĀT ĀTRO SAGLABĀJUMU?", "REPLACE THE QUICK SAVE?")                        \
    X(SS_ASK_LOAD_AUTO, "IELĀDĒT AUTOMĀTISKO SAGLABĀJUMU?", "LOAD THE AUTOMATIC SAVE?")                      \
    X(SS_ASK_OVERWRITE_AUTO, "AIZSTĀT AUTOMĀTISKO SAGLABĀJUMU?", "REPLACE THE AUTOMATIC SAVE?")              \
    X(SS_NO_QUICK, "ĀTRĀ SAGLABĀJUMA NAV", "THERE IS NO QUICK SAVE")                                        \
    X(SS_LOAD_FAILED, "NEIZDEVĀS IELĀDĒT. ATPAKAĻ UZ SĀKUMU.", "COULD NOT LOAD. BACK TO HOME.")              \
    X(SS_SAVE_FAILED, "NEIZDEVĀS SAGLABĀT.", "COULD NOT SAVE.")                                             \
    X(SS_SAVED, "SAGLABĀTS.", "SAVED.")                                                                    \
    X(SS_LOADED, "IELĀDĒTS.", "LOADED.")                                                                   \
    X(SS_DELETED, "IZDZĒSTS.", "DELETED.")                                                                 \
    X(SS_AUTO_ON, "AUTOMĀTISKĀ SAGLABĀŠANA: IESL.", "AUTOMATIC SAVE: ON")                                  \
    X(SS_AUTO_OFF, "AUTOMĀTISKĀ SAGLABĀŠANA: IZSL.", "AUTOMATIC SAVE: OFF")                                \
    X(SS_HINT_MOVE, "AUGŠUP/LEJUP: VIETA", "UP/DOWN: SLOT")                                                 \
    /* ---- yes / no dialog */                                                                              \
    X(DLG_YES, "JĀ", "YES")                                                                                \
    X(DLG_NO, "NĒ", "NO")                                                                                  \
    /* ---- SERVISS: the full settings list (technical) */                                                  \
    X(SV_SAVE, "SAGLABĀT", "SAVE")                                                                         \
    X(SV_CANCEL, "ATCELT", "CANCEL")                                                                       \
    X(SV_DEFAULT, "NOKLUSĒTIE", "DEFAULTS")                                                                \
    X(SV_KEEP, "PATURĒT IZMAIŅAS", "KEEP THE CHANGES")                                                      \
    X(SV_FORGET, "AIZMIRST IZMAIŅAS", "FORGET THE CHANGES")                                                 \
    X(SV_RESTORE, "ATJAUNOT NOKLUSĒTOS", "BACK TO THE DEFAULTS")                                            \
    X(SV_HINT_CHOOSE, "PA LABI/KREISI: IZVĒLE  %s: APSTIPRINĀT", "LEFT/RIGHT: CHOOSE  %s: CONFIRM")          \
    X(SV_HINT_OPEN, "AUGŠUP/LEJUP: IET  %s: ATVĒRT", "UP/DOWN: MOVE  %s: OPEN")                             \
    X(SV_HINT_CHANGE, "AUGŠUP/LEJUP: IET  PA LABI/KREISI: MAINĪT", "UP/DOWN: MOVE  LEFT/RIGHT: CHANGE")     \
    X(SV_HINT_BACK, "%s: ATPAKAĻ", "%s: BACK")                                                             \
    X(SV_HINT_BACK_SAVE, "%s: ATPAKAĻ  IZVĒLE: UZ SAGLABĀT", "%s: BACK  SELECT: TO SAVE")                  \
    X(SV_QUIT_GAME, "IZIET NO SPĒLES", "QUIT GAME")                                                        \
    X(SV_BACK_TO_MENU, "ATPAKAĻ", "BACK")                                                                  \
    X(SV_RESET_GAME, "SĀKT SPĒLI NO JAUNA", "RESTART GAME")                                                 \
    X(SV_BOOTSEL, "BOOTSEL REŽĪMS", "BOOTSEL MODE")                                                        \
    X(SV_PADTEST, "PULTS PĀRBAUDE", "CONTROLLER TEST")                                                     \
    X(SV_RECENT, "NESEN SPĒLĒTĀS", "RECENTLY PLAYED")                                                      \
    X(SV_SAVESTATES, "SAGLABĀT/IELĀDĒT", "SAVE/LOAD")                                                      \
    X(SV_SCREENMODE, "EKRĀNA REŽĪMS", "SCREEN MODE")                                                       \
    X(SV_SM_8_7_SL, "8:7 AR LĪNIJĀM", "8:7 SCANLINES")                                                     \
    X(SV_SM_8_7, "8:7 BEZ LĪNIJĀM", "8:7 NO SCANLINES")                                                     \
    X(SV_SM_1_1_SL, "1:1 AR LĪNIJĀM", "1:1 SCANLINES")                                                     \
    X(SV_SM_1_1, "1:1 BEZ LĪNIJĀM", "1:1 NO SCANLINES")                                                     \
    X(SV_SCANLINE_TYPE, "LĪNIJU VEIDS", "SCANLINE TYPE")                                                   \
    X(SV_SL_SIMPLE, "VIENKĀRŠAS", "SIMPLE")                                                                \
    X(SV_SL_LCD, "REŽĢIS", "GRILLE")                                                                       \
    X(SV_FPS, "KADRU ĀTRUMS", "FRAME RATE")                                                                \
    X(SV_DISPLAY_MODE, "VIDEO SIGNĀLS", "VIDEO SIGNAL")                                                     \
    X(SV_DVI_A, "DVI+A (AR SKAŅU)", "DVI+A (SOUND)")                                                       \
    X(SV_DVI, "DVI (BEZ SKAŅAS)", "DVI (NO SOUND)")                                                        \
    X(SV_LIGHTS, "GAISMAS LĪNIJA", "LIGHT LINE")                                                           \
    X(SV_MUSIC, "MŪZIKA", "MUSIC")                                                                         \
    X(SV_CALM, "MIERĪGA", "CALM")                                                                          \
    X(SV_ON, "IESL.", "ON")                                                                                \
    X(SV_OFF, "IZSL.", "OFF")                                                                              \
    X(SV_RAPID_A, "ĀTRĀ ŠAUŠANA A", "RAPID FIRE A")                                                        \
    X(SV_RAPID_B, "ĀTRĀ ŠAUŠANA B", "RAPID FIRE B")                                                        \
    X(SV_FDS_AUTOSWAP, "FDS: MAINĪT PUSI PATS", "FDS: AUTO SWAP SIDE")                                      \
    X(SV_FDS_AUTOINSERT, "FDS: DISKS JAU IEKŠĀ", "FDS: DISK IN AT START")                                   \
    X(SV_FDS_SELECT, "IZVĒLĒTIES DISKU", "SELECT DISK")                                                    \
    X(SV_FDS_SIDE, "%c PUSE", "SIDE %c")                                                                   \
    X(SV_FDS_RESET, "NO JAUNA", "RESET")                                                                   \
    X(SV_PALETTE, "KRĀSU PALETE", "COLOUR PALETTE")                                                        \
    X(SV_SPRITE_LIMIT, "8 SPRAITI RINDĀ", "8 SPRITES PER LINE")                                            \
    X(SV_BUTTONS, "POGU IZKĀRTOJUMS", "BUTTON LAYOUT")                                                     \
    X(SV_OVERSCAN, "MALAS IZVĒLNĒ", "MENU EDGES")                                                          \
    X(SV_OVERSCAN_ROWS, "RINDAS", "ROWS")                                                                  \
    X(SV_OVERSCAN_BOTH, "RINDAS UN KOLONNAS", "ROWS AND COLUMNS")                                          \
    X(SV_FRAMESKIP, "KADRU IZLAIŠANA", "FRAME SKIP")                                                       \
    X(SV_AUDIO, "SKAŅA", "SOUND")                                                                          \
    X(SV_EXT_AUDIO, "ĀRĒJĀ SKAŅA", "EXTERNAL SOUND")                                                       \
    X(SV_PSRAM_OFF, "BEZ PSRAM", "WITHOUT PSRAM")                                                          \
    X(SV_UNKNOWN, "?", "?")                                                                                \
    /* SERVISS: the line under the list for the highlighted option */                                       \
    X(SVD_QUIT_GAME, "IZIET NO SPĒLES UZ SĀKUMU", "LEAVE THE GAME FOR HOME")                                \
    X(SVD_RESET_GAME, "SĀKT ŠO SPĒLI NO JAUNA", "START THIS GAME OVER")                                      \
    X(SVD_SAVESTATES, "SAGLABĀŠANAS VIETAS", "THE SAVE SLOTS")                                              \
    X(SVD_SCREENMODE, "PROPORCIJAS UN LĪNIJAS", "ASPECT AND SCANLINES")                                     \
    X(SVD_SCANLINE_TYPE, "LĪNIJAS VAI LĪNIJAS UN REŽĢIS", "LINES ONLY, OR LINES AND A GRILLE")              \
    X(SVD_FPS, "RĀDĪT KADRU ĀTRUMU", "SHOW THE FRAME RATE")                                                 \
    X(SVD_DISPLAY_MODE, "DVI+A: AR SKAŅU, DVI: BEZ", "DVI+A: WITH SOUND, DVI: NONE")                        \
    X(SVD_LIGHTS, "MŪZIKA: GAISMAS DEJO LĪDZI", "MUSIC: THE LIGHTS DANCE ALONG")                             \
    X(SVD_RAPID, "POGA ŠAUJ PATI, KAMĒR TURI", "THE BUTTON FIRES WHILE HELD")                               \
    X(SVD_FDS_AUTOINSERT, "DISKS IEKŠĀ JAU SĀKUMĀ", "THE DISK IS IN FROM THE START")                        \
    X(SVD_FDS_AUTOSWAP, "SPĒLE PATI MAINA DISKA PUSI", "THE GAME TURNS THE DISK ITSELF")                    \
    X(SVD_FDS_SELECT, "IZŅEMT VAI IELIKT DISKU", "EJECT OR INSERT THE DISK")                                \
    X(SVD_BOOTSEL, "PĀRSTARTĒT PROGRAMMAS IERAKSTEI", "RESTART TO FLASH NEW FIRMWARE")                     \
    X(SVD_PADTEST, "PĀRBAUDĪT PULTS POGAS", "TEST THE CONTROLLER BUTTONS")                                  \
    X(SVD_RECENT, "SPĒLĒT KĀDU NO NESEN SPĒLĒTAJĀM", "PLAY A RECENT GAME AGAIN")                            \
    X(SVD_SPRITE_LIMIT, "IZSL.: MAZĀK MIRGO, RETAS KĻŪDAS", "OFF: LESS FLICKER, RARE GLITCHES")              \
    X(SVD_OVERSCAN, "TUKŠAS MALAS TV, KAS TĀS NOGRIEŽ", "BLANK EDGES FOR TVS THAT CROP")                    \
    X(SVD_PALETTE, "KRĀSAS, AR KĀDĀM ZĪMĒ SPĒLI", "THE COLOURS THE GAME IS DRAWN IN")                       \
    X(SVD_BUTTONS, "Y/B: 12 POGU PULTS Y,B IR B,A", "Y/B: A 12-BUTTON PAD'S Y,B ARE B,A")                    \
    X(SVD_FRAMESKIP, "IZLAIST KADRUS ĀTRUMAM", "SKIP FRAMES FOR SPEED")                                     \
    X(SVD_PSRAM_OFF, "TESTS: BEZ PSRAM (PĀRSTARTĒ)", "TEST: WITHOUT PSRAM (RESTARTS)")                       \
    /* ---- controller test */                                                                              \
    X(CT_TITLE, "PULTS PĀRBAUDE", "CONTROLLER TEST")                                                       \
    X(CT_PRESS, "SPIED POGAS UZ PULTS", "PRESS THE BUTTONS ON A PAD")                                       \
    X(CT_EXIT, "IZIET: TURI SĀKT UN IZVĒLE", "TO LEAVE: HOLD START AND SELECT")                             \
    X(CT_PORT, "PULTS %c", "PAD %c")                                                                       \
    X(CT_NONE, "NAV PIESLĒGTA", "NOT CONNECTED")                                                           \
    X(CT_NES, "PIESLĒGTA", "CONNECTED")                                                                    \
    X(CT_SNES, "12 POGU PULTS", "12-BUTTON PAD")                                                           \
    X(CT_UP, "AUGŠUP", "UP")                                                                               \
    X(CT_DOWN, "LEJUP", "DOWN")                                                                            \
    X(CT_LEFT, "PA KREISI", "LEFT")                                                                        \
    X(CT_RIGHT, "PA LABI", "RIGHT")                                                                        \
    X(CT_SELECT, "IZVĒLE", "SELECT")                                                                       \
    X(CT_START, "SĀKT", "START")                                                                           \
    /* ---- recently played */                                                                              \
    X(RG_TITLE, "NESEN SPĒLĒTĀS", "RECENTLY PLAYED")                                                       \
    X(RG_EMPTY, "VĒL NEKAS NAV SPĒLĒTS", "NOTHING PLAYED YET")                                              \
    X(RG_HINT, "%s: SPĒLĒT  %s: ATPAKAĻ", "%s: PLAY  %s: BACK")                                            \
    X(RG_MISSING, "ŠĪS SPĒLES VAIRS NAV", "THIS GAME IS GONE")

    enum Id : uint16_t
    {
#define R8LANG_ID(id, lv, en) id,
        R8LANG_STRINGS(R8LANG_ID)
#undef R8LANG_ID
            COUNT
    };

    // The language the screens are in now (0 LV, 1 EN): set from the settings at boot and
    // by the language switch (setLanguage in menu.cpp saves it).
    extern uint8_t current;

    const char *T(Id id);
    const char *T(Id id, int lang);
    // The same string for the menu's text grid (menu.cpp putText): one byte per letter, the
    // Latvian letters as the control codes GRID_LATVIAN_FIRST.. (r8ui::gridRow draws them), so
    // strlen() is the width in cells. Valid until the language changes.
    static const int GRID_LATVIAN_FIRST = 14, GRID_LATVIAN_COUNT = 11;
    const char *G(Id id);
    // UTF-8 to the grid's bytes (for text built at run time); returns the length
    int gridEncode(const char *utf8, char *out, int max);
    static inline bool isGridLatvian(char c) { return c >= GRID_LATVIAN_FIRST && c < GRID_LATVIAN_FIRST + GRID_LATVIAN_COUNT; }

    // The other language of the two (for the LV | EN switch)
    static inline int other(int lang) { return lang == LV ? EN : LV; }
}

// The console info block games read at $5FF8-$5FFF (InfoNES Map0_ReadApu): "RIGA8", version,
// language, flags. Defined in the infones core (InfoNES_Mapper_000.cpp), kept up to date by
// main.cpp from r8lang::current, r8lang::infoFlags and the pads.
#define R8INFO_FLAG_IDENT_PLAYED 0x01 // the console played its power-on ident: skip your splash
#define R8INFO_FLAG_TWO_PADS 0x02     // two pads are connected
namespace r8lang
{
    extern uint8_t infoFlags; // R8INFO_FLAG_IDENT_PLAYED, set by the ident (menu.cpp)
}
