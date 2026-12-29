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
    X(ASK_LOSE, "NESAGLABĀTAIS PROGRESS ZUDĪS", "UNSAVED PLAY WILL BE LOST")                                   \
    X(ASK_OVERWRITE, "AIZSTĀT VECO SAGLABĀJUMU?", "REPLACE THE OLD SAVE?")                                  \
    X(ASK_LOAD, "IELĀDĒT SAGLABĀTO SPĒLI?", "LOAD THE SAVED GAME?")                                         \
    X(YES, "JĀ", "YES")                                                                                    \
    X(NO, "NĒ", "NO")                                                                                      \
    X(TOAST_SAVED, "SAGLABĀTS", "SAVED")                                                                   \
    X(TOAST_NO_SAVE, "VĒL NEKAS NAV SAGLABĀTS", "NOTHING SAVED YET")                                        \
    X(TOAST_SAVE_FAILED, "NEIZDEVĀS SAGLABĀT", "COULD NOT SAVE")                                            \
    X(TOAST_LOAD_FAILED, "NEIZDEVĀS IELĀDĒT", "COULD NOT LOAD")                                             \
    X(TOAST_LOAD_BAD, "SAGLABĀJUMS IR BOJĀTS", "THIS SAVE IS DAMAGED")                                      \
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
    X(SET_LIGHTS, "GAISMAS", "LIGHTS")                                                                     \
    X(SET_LIGHTS_OFF, "IZSLĒGTAS", "OFF")                                                                  \
    X(SET_LIGHTS_LOW, "VĀJAS", "LOW")                                                                      \
    X(SET_LIGHTS_MID, "VIDĒJAS", "MEDIUM")                                                                 \
    X(SET_LIGHTS_HIGH, "SPILGTAS", "BRIGHT")                                                               \
    X(SET_MUSIC, "MŪZIKA SPĒLĒS", "GAME MUSIC")                                                            \
    X(SET_MUSIC_MENUS, "IZVĒLNĒS", "MENUS")                                                                \
    X(SET_MUSIC_ALWAYS, "VISUR", "ALWAYS")                                                                 \
    X(SET_MUSIC_OFF, "IZSLĒGTA", "OFF")                                                                    \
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
    X(CB_MONTHS, "JANV. FEBR. MARTS APR. MAIJS JŪN. JŪL. AUG. SEPT. OKT. NOV. DEC.",                        \
      "JAN FEB MAR APR MAY JUN JUL AUG SEP OCT NOV DEC")                                                    \
    X(CB_PUBLISHER, "IZDEVĒJS", "PUB.")                                                                      \
    X(CB_DISK, "DISKA SPĒLE", "DISK GAME")                                                                 \
    X(CB_MUSIC, "MŪZIKA", "MUSIC")                                                                         \
    X(CB_SD_CARD, "SD KARTE", "SD CARD")                                                                   \
    X(CB_NO_PREVIEW, "NAV ATTĒLA", "NO PREVIEW")                                                           \
    X(CB_HINTS, "%s ATPAKAĻ  %s SPĒLĒT  IZVĒLE IESTATĪJUMI  SĀKT VAIRĀK",                                  \
      "%s BACK  %s PLAY  SELECT MENU  START INFO")                                                          \
    X(CB_FHINTS, "%s ATPAKAĻ  %s ATVĒRT  IZVĒLE IESTATĪJUMI", "%s BACK  %s OPEN  SELECT MENU")            \
    X(CB_DHINTS, "%s ATPAKAĻ  %s SPĒLĒT  AUGŠUP/LEJUP RITINĀT", "%s BACK  %s PLAY  UP/DOWN SCROLL")          \
    /* ---- home screen: the section map, rows and shelves (docs/CONSOLE.md) */                           \
    X(HM_SEC_HOME, "SĀKUMS", "HOME")                                                                       \
    X(HM_SEC_READING, "LASĪTAVA", "READING")                                                               \
    X(HM_SEC_TV, "TV", "TV")                                                                               \
    X(HM_SEC_MUSIC, "MŪZIKA", "MUSIC")                                                                     \
    X(HM_ROW_CONTINUE, "TURPINĀT", "CONTINUE")                                                             \
    X(HM_ROW_PICKS, "IETEICAM", "OUR PICKS")                                                               \
    X(HM_ROW_TWO, "DIVIEM", "FOR TWO")                                                                     \
    X(HM_ROW_ALL, "VISAS SPĒLES", "ALL GAMES")                                                             \
    X(HM_ROW_CONSOLE, "KONSOLE", "CONSOLE")                                                                \
    X(HM_SH_ACTION, "ASA SIŽETA", "ACTION")                                                                \
    X(HM_SH_SHOOTER, "ŠAUŠANA", "SHOOTERS")                                                                \
    X(HM_SH_RACING, "SACĪKSTES", "RACING")                                                                 \
    X(HM_SH_PLATFORM, "PLATFORMAS", "PLATFORMERS")                                                         \
    X(HM_SH_PUZZLE, "PUZLES", "PUZZLES")                                                                   \
    X(HM_SH_TABLE, "GALDA SPĒLES", "TABLE GAMES")                                                          \
    X(HM_SH_STORY, "STĀSTI", "STORIES")                                                                    \
    X(HM_SH_PARTY, "BALLĪTE", "PARTY")                                                                     \
    X(HM_SH_MUSIC_QUIZ, "DZIESMAS UN VIKTORĪNAS", "SONGS AND QUIZZES")                                     \
    X(HM_SH_TOOLS, "RĪKI", "TOOLS")                                                                        \
    X(HM_MD_COOP, "KOPĀ", "TOGETHER")                                                                      \
    X(HM_MD_VERSUS, "SACENSĪBA", "VERSUS")                                                                 \
    X(HM_YEAR, "%s. G.", "(%s)")                                                                           \
    X(HM_MD_TURNS, "PA KĀRTAI", "TAKING TURNS")                                                            \
    X(HM_MD_CPU, "PRET DATORU", "VS COMPUTER")                                                             \
    X(HM_PLAY, "SPĒLĒT", "PLAY")                                                                           \
    X(HM_MORE, "VAIRĀK", "MORE")                                                                           \
    X(HM_OPEN, "ATVĒRT", "OPEN")                                                                           \
    X(HM_PILL_PLAY, "SĀKT: SPĒLĒT", "START: PLAY")                                                         \
    X(HM_PILL_MORE, "IZVĒLE: VAIRĀK", "SELECT: MORE")                                                      \
    X(HM_PILL_SCROLL, "AUGŠUP/LEJUP: TEKSTS", "UP/DOWN: TEXT")                                             \
    X(HM_LOADING, "MEKLĒ SPĒLES...", "LOOKING FOR GAMES...")                                               \
    X(HM_GAME_NO, "SPĒLE  NR. %s", "GAME  NO. %s")                                                         \
    X(HM_GAME, "SPĒLE", "GAME")                                                                            \
    X(HM_SIMILAR, "LĪDZĪGAS", "MORE LIKE THIS")                                                            \
    X(HM_PAD_BUTTON, "PULTS", "CONTROLLER")                                                                \
    /* ---- the game page's buttons: the game's modes (metadata `modes`), then the controls */            \
    X(PG_MODE_SOLO, "SPĒLĒT", "PLAY")                                                                      \
    X(PG_MODE_SOLO2, "VIENAM", "ONE PLAYER")                                                               \
    X(PG_MODE_COOP, "SPĒLĒT KOPĀ", "PLAY TOGETHER")                                                        \
    X(PG_MODE_VERSUS, "SPĒLĒT DIVATĀ", "HEAD TO HEAD")                                                     \
    X(PG_MODE_TURNS, "PA KĀRTAI", "TAKE TURNS")                                                            \
    X(PG_MODE_CPU, "VIENS PRET CPU", "VS THE CPU")                                                         \
    X(PG_HOW, "KĀ SPĒLĒT", "HOW TO PLAY")                                                                  \
    X(HM_STOP, "APTURĒT", "STOP")                                                                          \
    X(HM_SONG, "DZIESMA", "SONG")                                                                          \
    X(HM_PLAYING, "SKAN", "PLAYING")                                                                       \
    /* ---- home screen: the cards that are not games */                                                   \
    X(HM_START_HERE, "SĀC ŠEIT", "START HERE")                                                             \
    X(HM_START_HERE_TAG, "KĀ LIETOT PULTI", "HOW THE CONTROLLER WORKS")                                    \
    X(HM_SETTINGS_TAG, "VALODA, EKRĀNS, PULTS", "LANGUAGE, PICTURE, CONTROLLER")                           \
    X(HM_SD_CARD_TAG, "VISAS MAPES UN FAILI", "EVERY FOLDER AND FILE")                                     \
    /* ---- TITRI: the credits (KONSOLE row, screensaver); backers' names from /titri.txt */           \
    X(CR_TITLE, "TITRI", "CREDITS")                                                                        \
    X(CR_TAG, "KAS TO VISU UZTAISĪJA", "WHO MADE ALL THIS")                                                \
    X(CR_MAKERS, "KONSOLE UN SPĒLES", "CONSOLE AND GAMES")                                                 \
    X(CR_BACKERS, "ATBALSTĪTĀJI", "BACKERS")                                                               \
    X(CR_SOFTWARE, "UZBŪVĒTS UZ", "BUILT ON")                                                              \
    X(CR_THANKS, "PALDIES!", "THANK YOU!")                                                                 \
    X(CR_BACK, "JEBKURA POGA: ATPAKAĻ", "ANY BUTTON: BACK")                                                \
    X(HM_GOT_IT, "SAPRATU", "GOT IT")                                                                      \
    /* ---- LASĪTAVA (the book reader, riga8reader.cpp) and the TV row */                                  \
    X(RD_READ, "LASĪT", "READ")                                                                            \
    X(RD_CONTINUE_READING, "TURPINĀT LASĪT", "CONTINUE READING")                                           \
    X(RD_CONTENTS, "SATURS", "CONTENTS")                                                                   \
    X(RD_CLOSE, "AIZVĒRT GRĀMATU", "CLOSE THE BOOK")                                                       \
    X(RD_NEXT, "TĀLĀK", "NEXT")                                                                            \
    X(RD_PILL_CONTENTS, "IZVĒLE: SATURS", "SELECT: CONTENTS")                                              \
    X(RD_PILL_CLOSE, "SĀKT: AIZVĒRT", "START: CLOSE")                                                      \
    X(RD_END, "BEIGAS", "THE END")                                                                         \
    X(RD_OPENING, "ATVER GRĀMATU...", "OPENING THE BOOK...")                                               \
    X(RD_CANNOT_OPEN, "GRĀMATU NEVAR ATVĒRT", "THE BOOK CANNOT BE OPENED")                                 \
    X(RD_CHAPTER, "%d. NODAĻA", "CHAPTER %d")                                                              \
    X(RD_FINISHED, "IZLASĪTA", "FINISHED")                                                                 \
    X(RD_NEW_BOOK, "VĒL NAV LASĪTA", "NOT STARTED YET")                                                    \
    X(RD_ILLUSTRATED, "ILUSTRĒTA", "ILLUSTRATED")                                                          \
    X(TV_LIVE, "TIEŠRAIDE", "LIVE")                                                                        \
    X(TV_WATCH, "SKATĪTIES", "WATCH")                                                                      \
    X(TV_ALL_DAY, "VISU DIENNAKTI", "DAY AND NIGHT")                                                       \
    X(TV_CHANNELS, "KANĀLI", "CHANNELS")                                                                   \
    X(TV_GUIDE, "PROGRAMMA", "WHAT'S ON")                                                                  \
    X(TV_PILL_GUIDE, "IZVĒLE: PROGRAMMA", "SELECT: WHAT'S ON")                                             \
    /* ---- the controller page (SĀC ŠEIT) */                                                              \
    X(PG_TITLE, "PULTS", "THE CONTROLLER")                                                                 \
    X(PG_SUB, "VISU DARA AR ŠĪM POGĀM", "THESE BUTTONS DO EVERYTHING")                                     \
    X(PG_DPAD, "IET UZ AUGŠU, LEJU, PA LABI, PA KREISI", "MOVE UP, DOWN, LEFT AND RIGHT")                  \
    X(PG_A, "ATVĒRT, SPĒLĒT", "OPEN, PLAY")                                                                \
    X(PG_B, "ATPAKAĻ. TURI: UZ SĀKUMU", "BACK. HOLD IT: HOME")                                             \
    X(PG_START, "SPĒLĒT UZREIZ", "PLAY AT ONCE")                                                           \
    X(PG_SELECT, "VAIRĀK PAR SPĒLI", "MORE ABOUT THE GAME")                                                \
    X(PG_PAUSE, "SPĒLĒ: IZVĒLE + SĀKT = PAUZE", "IN A GAME: SELECT + START = PAUSE")                       \
    X(PG_TRY, "PAMĒĢINI POGAS!", "TRY THE BUTTONS!")                                                       \
    X(PG_SELECT_KEY, "IZVĒLE", "SELECT")                                                                   \
    X(PG_START_KEY, "SĀKT", "START")                                                                       \
    /* ---- first power-on: the language (shown in both) */                                                \
    X(LG_QUESTION, "IZVĒLIES VALODU", "CHOOSE YOUR LANGUAGE")                                              \
    X(LG_NAME, "LATVIEŠU", "ENGLISH")                                                                      \
    /* ---- plain game list (no metadata on the card) */                                                   \
    X(BR_NO_GAMES, "ŠEIT NAV SPĒĻU", "NO GAMES HERE")                                                      \
    X(BR_COPY_GAMES, "IEKOPĒ SPĒLES SD KARTĒ", "COPY GAMES TO THE SD CARD")                                \
    X(BR_SETTINGS, "IESTATĪJUMI", "SETTINGS")                                                              \
    X(BR_INFO, "PAR SPĒLI", "INFO")                                                                        \
    /* ---- video mode probe ("Keep this picture?") */                                                     \
    X(VM_TITLE, "ATTĒLA REŽĪMS", "PICTURE MODE")                                                           \
    X(VM_QUESTION, "VAI REDZI ŠO ATTĒLU?", "CAN YOU SEE THIS?")                                            \
    X(VM_KEEP, "JA REDZI, NOSPIED JEBKURU POGU", "IF YES, PRESS ANY BUTTON")                                           \
    X(VM_NEXT, "CITS REŽĪMS PĒC %d S", "NEXT MODE IN %d S")                                                \
    X(VM_RETRY, "LAI MAINĪTU: IESLĒDZOT TURI IZVĒLES POGU", "TO CHANGE: HOLD SELECT AT POWER-ON")                       \
    X(VM_SAVED, "SAGLABĀTS", "SAVED")                                                                      \
    /* ---- dialogs and messages */                                                                         \
    X(MSG_ERROR, "RADĀS KĻŪDA", "SOMETHING WENT WRONG")                                                    \
    X(MSG_FATAL, "KĻŪDA:", "ERROR:")                                                                       \
    X(MSG_FATAL_FIX, "IZLABO UN IESLĒDZ NO JAUNA", "FIX IT AND SWITCH ON AGAIN")                            \
    X(MSG_PRESS_BUTTON, "NOSPIED POGU", "PRESS A BUTTON")                                                  \
    X(MSG_NOT_A_GAME, "ŠĪ NAV SPĒLE.", "THIS IS NOT A GAME.")                                               \
    X(MSG_LOADING, "IELĀDĒ...", "LOADING...")                                                              \
    X(MSG_SAVE_FOLDER, "NEVAR IZVEIDOT MAPI SAGLABĀŠANAI", "CANNOT MAKE THE SAVE FOLDER")                  \
    X(MSG_NO_SD, "SD KARTE NAV ATRASTA", "NO SD CARD FOUND")                                                \
    X(MSG_SD_CARD, "SD KARTE NESTRĀDĀ", "THE SD CARD DOES NOT WORK")                                        \
    X(MSG_SD_FORMAT, "SD KARTEI VAJAG FAT32 VAI EXFAT", "THE SD CARD MUST BE FAT32 OR EXFAT")               \
    X(MSG_TOO_BIG, "SPĒLE IR PĀRĀK LIELA", "THE GAME IS TOO BIG")                                           \
    X(MSG_ROM_READ, "NEIZDEVĀS NOLASĪT SPĒLI", "COULD NOT READ THE GAME")                                   \
    X(MSG_SAVE_READ, "NEIZDEVĀS NOLASĪT SAGLABĀTO", "COULD NOT READ THE SAVE")                              \
    X(MSG_SAVE_WRITE, "NEIZDEVĀS SAGLABĀT SD KARTĒ", "COULD NOT SAVE TO THE SD CARD")                       \
    X(MSG_UNSUPPORTED, "ŠIS FAILS TE NEDARBOJAS", "THIS FILE DOES NOT WORK HERE")                           \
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
    X(SS_LOAD_BAD, "SAGLABĀJUMS IR BOJĀTS.", "THIS SAVE IS DAMAGED.")                                       \
    X(SS_SAVE_FAILED, "NEIZDEVĀS SAGLABĀT.", "COULD NOT SAVE.")                                             \
    X(SS_DELETE_FAILED, "NEIZDEVĀS IZDZĒST.", "COULD NOT DELETE.")                                          \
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
    X(SV_HINT_CHOOSE, "KREISI/LABI IZVĒLĒTIES  %s APSTIPRINĀT", "LEFT/RIGHT CHOOSE  %s CONFIRM")          \
    X(SV_HINT_OPEN, "AUGŠUP/LEJUP IET  %s ATVĒRT", "UP/DOWN MOVE  %s OPEN")                             \
    X(SV_HINT_CHANGE, "AUGŠUP/LEJUP IET  KREISI/LABI MAINĪT", "UP/DOWN MOVE  LEFT/RIGHT CHANGE")     \
    X(SV_HINT_BACK, "%s ATPAKAĻ", "%s BACK")                                                             \
    X(SV_HINT_BACK_SAVE, "%s ATPAKAĻ  IZVĒLE UZ_SAGLABĀT", "%s BACK  SELECT GO_TO_SAVE")                  \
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
    X(SV_SL_CRT, "KINESKOPS", "CRT")                                                                       \
    X(SV_FPS, "KADRU ĀTRUMS", "FRAME RATE")                                                                \
    X(SV_DIAG, "DIAGNOSTIKA", "DIAGNOSTICS")                                                               \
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
    X(SV_OVERSCAN_BOTH, "RINDAS+KOLONNAS", "ROWS AND COLUMNS")                                          \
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
    X(SVD_SCANLINE_TYPE, "LĪNIJAS VAI KINESKOPA MIRDZUMS", "LINES, OR A CRT WITH ITS GLOW")                 \
    X(SVD_FPS, "RĀDĪT KADRU ĀTRUMU", "SHOW THE FRAME RATE")                                                 \
    X(SVD_DIAG, "RESTARTI: BOR %u (SPRIEGUMA KRITUMS), RUN %u (RESET LĪNIJA), WDT %u (PROGRAMMA), GLT %u. AUGŠĀ: PĒDĒJAIS IEMESLS, TEMPERATŪRA, LAIKS, SPRIEGUMS", "RESETS: BOR %u (SUPPLY DIP), RUN %u (RESET LINE), WDT %u (SOFTWARE), GLT %u. TOP LINE: LAST CAUSE, TEMPERATURE, TIME, VOLTAGE") \
    X(SVD_DISPLAY_MODE, "DVI+A: AR SKAŅU, DVI: BEZ", "DVI+A: WITH SOUND, DVI: NONE")                        \
    X(SVD_LIGHTS, "MŪZIKA: GAISMAS DEJO LĪDZI", "MUSIC: THE LIGHTS DANCE ALONG")                             \
    X(SVD_RAPID, "POGA ŠAUJ PATI, KAMĒR TURI", "THE BUTTON FIRES WHILE HELD")                               \
    X(SVD_FDS_AUTOINSERT, "DISKS IEKŠĀ JAU SĀKUMĀ", "THE DISK IS IN FROM THE START")                        \
    X(SVD_FDS_AUTOSWAP, "SPĒLE PATI MAINA DISKA PUSI", "THE GAME TURNS THE DISK ITSELF")                    \
    X(SVD_FDS_SELECT, "IZŅEMT VAI IELIKT DISKU", "EJECT OR INSERT THE DISK")                                \
    X(SVD_BOOTSEL, "PĀRSTARTĒT PROGRAMMAS IERAKSTĪŠANAI", "RESTART TO FLASH NEW FIRMWARE")                     \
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
    X(CT_EXIT, "LAI IZIETU, TURI IZVĒLE+AUGŠUP 2 S", "HOLD SELECT+UP 2 S TO LEAVE")                             \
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
    X(CT_COUNT, "REIZES", "PRESSES")                                                                        \
    X(CT_ONE_FRAME, "1 KADRS", "1 FRAME")                                                                   \
    X(CT_ONE_NOTE, "1 KADRS: PIRKSTAM PAR ĪSU", "1 FRAME: TOO SHORT FOR A FINGER")                          \
    X(CT_FAULT, "BOJĀTS VADS?", "BROKEN WIRE?")                                                             \
    X(CT_ERRORS, "KĻŪDAS: %d", "ERRORS: %d")                                                                     \
    /* ---- recently played */                                                                              \
    X(RG_TITLE, "NESEN SPĒLĒTĀS", "RECENTLY PLAYED")                                                       \
    X(RG_EMPTY, "VĒL NEKAS NAV SPĒLĒTS", "NOTHING PLAYED YET")                                              \
    X(RG_HINT, "%s: ATPAKAĻ  %s: SPĒLĒT", "%s: BACK  %s: PLAY") /* unused; B first if used */                                            \
    /* ---- more (save slots, recent games, pad test, USB drive, palettes) */                            \
    X(RG_MISSING, "ŠĪS SPĒLES VAIRS NAV SD KARTĒ.", "THE GAME IS NO LONGER ON THE SD CARD.") \
    X(RG_USE_SELECT, "AR IZVĒLE TO VAR IZŅEMT NO SARAKSTA.", "SELECT REMOVES IT FROM THE LIST.") \
    X(RG_COUNT, "SPĒLES: %d%s", "GAMES: %d%s") \
    X(RG_READY_NOTE, "___[GATAVA]:JAU ATMIŅĀ", "___[READY]:ALREADY IN FLASH") \
    X(RG_READY_TAG, "_[GATAVA]", "_[READY]") \
    X(RG_ASK_REMOVE, "IZŅEMT ŠO SPĒLI NO SARAKSTA?", "REMOVE THIS GAME FROM THE LIST?") \
    X(RG_I_REMOVE_CANCEL, "%s:ATCELT__%s:IZŅEMT", "%s:CANCEL__%s:REMOVE") \
    X(RG_I_START, "%s_____:SPĒLĒT", "%s_____:START GAME") \
    X(RG_I_REMOVE, "IZVĒLE:IZŅEMT NO SARAKSTA", "SELECT:REMOVE FROM LIST") \
    X(RG_I_INFO, "SĀKT__:APRAKSTS", "START_:INFO") \
    X(I_BACK, "%s_____:ATPAKAĻ", "%s_____:BACK") \
    X(MSG_NO_MEMORY, "NEPIETIEK ATMIŅAS.", "OUT OF MEMORY.") \
    X(MSG_PRESS_ANY, "NOSPIED JEBKURU POGU.", "PRESS ANY BUTTON.") \
    X(MSG_RESTARTING, "PĀRSTARTĒ", "RESTARTING") \
    X(DLG_YESNO, "%s NĒ  %s JĀ", "%s NO  %s YES") \
    X(SS_LINE_SLOT, "VIETA %d____: %s%s", "SLOT %d_____: %s%s") \
    X(SS_LINE_QUICK, "ĀTRĀ VIETA_: %s%s", "QUICK SLOT__: %s%s") \
    X(SS_LINE_AUTO, "AUTOMĀTISKĀ: %s, %s%s", "AUTO SAVE___: %s - %s%s") \
    X(SS_JUST_SAVED, " SAGLABĀTS", " SAVED") \
    X(SS_BTN_OVERWRITE, "%s:ATCELT  %s:AIZSTĀT", "%s:CANCEL  %s:REPLACE") \
    X(SS_BTN_DELETE, "%s:ATCELT  %s:DZĒST", "%s:CANCEL  %s:DELETE") \
    X(SS_I_TOGGLE, "KREISI/LABI: IESLĒGT/IZSLĒGT", "LEFT/RIGHT: AUTO SAVE ON/OFF") \
    X(SS_I_SAVE, "%s_____:SAGLABĀT", "%s_____:SAVE") \
    X(SS_I_DELETE, "IZVĒLE:DZĒST", "SELECT:DELETE") \
    X(SS_I_LOAD, "SĀKT__:IELĀDĒT", "START_:LOAD") \
    X(SS_I_PAUSE, "ĀTRĀ VIETA ARĪ PAUZĒ:", "THE QUICK SLOT IS ALSO IN PAUSE:") \
    X(SS_I_PAUSE2, "IZVĒLE + SĀKT SPĒLES LAIKĀ", "SELECT + START DURING A GAME") \
    X(SS_AUTO_ON_FAILED, "NEIZDEVĀS IESLĒGT AUTOSAGLABĀŠANU.", "COULD NOT TURN AUTOMATIC SAVE ON.") \
    X(SS_AUTO_OFF_FAILED, "NEIZDEVĀS IZSLĒGT AUTOSAGLABĀŠANU.", "COULD NOT TURN AUTOMATIC SAVE OFF.") \
    X(SV_USB_DRIVE, "USB DISKS", "USB DRIVE") \
    X(SVD_USB_DRIVE, "SD KARTE DATORĀ PA USB VADU", "THE SD CARD ON A PC OVER USB") \
    X(SVD_EXT_AUDIO, "SKAŅA PA ĀRĒJO IZEJU", "SOUND ON THE LINE OUT") \
    X(SV_FDS_SIDE_A, "A PUSE", "SIDE A") \
    X(SV_PAL_DEFAULT, "NOKLUSĒTĀ", "DEFAULT") \
    X(PAL_D0, "PALETE, KO ŠĪ KONSOLE IZMANTOJA LĪDZ ŠIM.", "THE PALETTE THIS CONSOLE HAS ALWAYS USED.") \
    X(PAL_D1, "ORIĢINĀLĀS KONSOLES SIGNĀLS, UZŅEMTS TIEŠI. DAŽAS SPILGTAS KRĀSAS NOBĪDĀS.", "THE ORIGINAL CONSOLE'S COMPOSITE SIGNAL, CAPTURED DIRECTLY. SOME BRIGHT COLOURS SHIFT HUE.") \
    X(PAL_D2, "KRĀSAS NO 2016. GADA MINI KONSOLES DIGITĀLĀ ATTĒLA.", "COLOURS CAPTURED FROM THE 2016 MINI CONSOLE'S DIGITAL VIDEO.") \
    X(PAL_D3, "KRĀSAS NO SPĒĻU AUTOMĀTU VIDEO MIKROSHĒMĀM.", "COLOURS FROM THE ARCADE MACHINES' VIDEO CHIPS.") \
    X(PAL_D4, "KĀ ORIĢINĀLĀ KONSOLE IZSKATĀS STUDIJAS MONITORĀ (D93).", "THE ORIGINAL CONSOLE ON A STUDIO MONITOR AT D93.") \
    X(PAL_D5, "IZMĒRĪTS KONSOLES SIGNĀLS, PIELĀGOTS DIGITĀLIEM EKRĀNIEM. PLAŠS DIAPAZONS.", "MEASURED CONSOLE OUTPUT, TUNED FOR DIGITAL SCREENS. A WIDE DARK-TO-LIGHT RANGE.") \
    X(PAL_D6, "KĀ DAŽI TELEVIZORI ATŠIFRĒ NTSC KRĀSAS.", "HOW SOME TV SETS DECODE NTSC COLOUR.") \
    X(PAL_D7, "KRĀSAS KĀ PARASTĀ NTSC TELEVIZORĀ, PIESĀTINĀTĀKAS NEKĀ SMOOTH.", "COLOURS AS ON A HOME NTSC TV, MORE SATURATED THAN SMOOTH.") \
    X(PAL_D8, "MAIGĀKAS KRĀSAS LCD UN OLED EKRĀNIEM.", "SOFTER COLOURS FOR LCD AND OLED SCREENS.") \
    X(USB_L1_SLEEP, "SD KARTE IR DATORĀ (DATORS GUĻ).", "SD CARD IS MOUNTED (COMPUTER ASLEEP).") \
    X(USB_L1, "SD KARTE IR PIESLĒGTA DATORAM.", "SD CARD IS MOUNTED ON YOUR COMPUTER.") \
    X(USB_L2, "KOPĒ VAI DZĒS FAILUS, TAD IZŅEM", "COPY OR DELETE FILES, THEN EJECT THE") \
    X(USB_L3, "DISKU DATORĀ.", "DRIVE ON YOUR COMPUTER.") \
    X(USB_CONNECT, "SAVIENO USB PORTU AR DATORU.", "CONNECT THE USB PORT TO A COMPUTER.") \
    X(USB_WAITING, "GAIDU DATORU...", "WAITING FOR THE COMPUTER...") \
    X(USB_EJECT, "IZŅEM DISKU DATORĀ VAI SPIED %s.", "EJECT ON THE COMPUTER, OR PRESS %s.") \
    X(USB_WARN, "USB PULTIS NESTRĀDĀ, LĪDZ IZIESI.", "USB CONTROLLERS ARE OFF UNTIL YOU EXIT.") \
    X(USB_NO_SD, "NEVAR NOLASĪT SD KARTI", "CANNOT READ THE SD CARD") \
    X(USB_UNAVAILABLE, "USB DISKS NAV PIEEJAMS", "USB DRIVE MODE UNAVAILABLE")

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
    static const int GRID_STORE = 7168; // bytes for one language's grid strings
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
// Bits 4-6 of $5FFF (block version 2, $5FFD): the mode the player picked on the game page,
// so the game can start in it and skip its own menu. 0: none (play as usual).
#define R8INFO_MODE_SHIFT 4
#define R8INFO_MODE_NONE 0
#define R8INFO_MODE_SOLO 1
#define R8INFO_MODE_COOP 2
#define R8INFO_MODE_VERSUS 3
#define R8INFO_MODE_TURNS 4
#define R8INFO_MODE_CPU 5
// Bits 2-3 of $5FFF (block version 2): IESTATĪJUMI > MŪZIKA SPĒLĒS (settings.gameMusic), the same
// three choices as every game's own MŪZIKA row: music only in titles, menus and stories (0, the
// default, which old firmware reads too), everywhere (1), off (2); 3 is reserved and reads as 0.
// A choice made inside a game wins for that game.
#define R8INFO_MUSIC_SHIFT 2
#define R8INFO_MUSIC_MENUS 0
#define R8INFO_MUSIC_ALWAYS 1
#define R8INFO_MUSIC_OFF 2
namespace r8lang
{
    extern uint8_t infoFlags; // R8INFO_FLAG_IDENT_PLAYED, set by the ident (menu.cpp)
    extern uint8_t requestedMode; // R8INFO_MODE_*: set by the game page, cleared by the home
}
