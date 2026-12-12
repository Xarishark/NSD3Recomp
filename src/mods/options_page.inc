// The mods' settings as pages of the game's own Options menu (#10), included at the end of a
// patched copy of X/Client/UserInterface/Console/UIConsoleOptionsDataSource.cpp, so it sees
// the file's own classes. cmake/DecompSources.cmake adds the hooks that call it.
//
// The game's own Video and Multiplayer pages get the PC's settings at their end (issue #53):
// render size, frame cap, vsync, texture and shadow detail and so on on Video, LAN play on
// Multiplayer (src/mods/mod_rows.h), then "Restart now".
//
// The Options menu's first list (Gameplay, Video, Sound, Multiplayer, Controller) gets more
// entries: "Mods: Gameplay", "Mods: Looks" and "Mods: World and events" (src/mods/mod_rows.h),
// "Mods: Classes", which lists the classes that have mods of their own; choosing one
// (Crusader) opens its page, and B goes back to the classes; "Mods: Controls"; "Mods: Keyboard and
// mouse", whose key rows take the next key pressed once chosen; and "Mods: Accessibility". Each opens a list drawn
// by the game's own Options code: an on/off setting is a checkbox, a setting with several
// values a selector that left and right step through, as the game's volume rows do. A change
// is saved to mods.txt and takes effect at once; a setting that needs the next start says
// so in its description, and its name has a " *" while a change waits. Turning off a
// setting whose items are saved with heroes asks for a second press, as the Mods menu does.
//
// Each page ends with "Restart now", which saves and starts the game again (src/host/
// restart.cpp) once pressed twice, so the changes marked " *" take effect.
//
// The pages' ids are past the game's own: a page's entry is MOD_TAB + page, its list is shown
// as menu MOD_MENU + page, and its rows are MOD_ROW + page * 100 + row; "Restart now" is
// row RESTART_ROW. A class's page has no entry in the first list: "Mods: Classes" lists it with
// the id its entry would have.

#include "mod_rows.h"
#include <ctype.h>
#include <time.h>

// The game's header only declares TryOpenToScreen; this is the call Options itself uses.
namespace Console { namespace Screens {
BOOL OpenToScreen(const ScreenSets eScreenSet, const ScreenID idScreen, int32 nControllerOpening, BOOL fSkipTransition);
} }


extern "C" __attribute__((weak)) void d3_present_size(int * width, int * height);  // the renderer's
extern "C" void d3_request_restart(void);  // src/host/restart.cpp

// "Mods: Controls": controller button remapping (src/mods/controls.cpp).
int D3ModControlsActions();
const char * D3ModControlsActionLabel(int nAction);
int D3ModControlsButtonCount();
void D3ModControlsButtonText(int nIndex, CRefString & sText);
int D3ModControlsButtonIndex(int nPlayer, int nAction);
void D3ModControlsChoose(int nPlayer, int nAction, int nIndex);
int D3ModControlsLayout(int nPlayer);
void D3ModControlsSetLayout(int nPlayer, int nLayout);
void D3ModControlsDescription(int nAction, CRefString & sText);
int32 UI_GetPrimaryUIController();  // X/Client/UserInterface/UI.h
// "Mods: Keyboard and mouse": the keyboard's keys (src/host/keys.cpp) and the mouse's buttons
// (src/mods/mouse.cpp).
extern "C" {
int d3_keys_text(int row, char * out, int size);
void d3_keys_choose(int row);
int d3_keys_choosing(void);
unsigned d3_keys_changes(void);
void d3_keys_reset(void);
}
const char * D3ModControlsButtonName(int nButton);
const char * D3ModControlsLayoutString(int nController, int nButton);
int D3ModMouseChoices();
int D3ModMouseChoicePad(int nChoice);
int D3ModMouseChoice(int nButton);
void D3ModMouseChoose(int nButton, int nChoice);

namespace UIOptions {
namespace Console {

using namespace D3ModRows;

namespace {

enum { MOD_TAB = 100, MOD_MENU = 100, MOD_ROW = 1000, RESTART_ROW = 99 };

struct ModPage
{
    const char * szTitle;
    const char * const (*arRows)[3];
    int32 nRows;
    int32 nParent;  // the page listing this one, -1 for an entry of the first list, or
                    // PARENT_GAME for rows added to one of the game's own pages
    int32 nGameMenu;  // with PARENT_GAME: the game's page (Menus: VIDEO, MULTIPLAYER)
};

enum { PAGE_LOOKS = 1, PAGE_CLASSES = 3, PAGE_CONTROLS = 5, PAGE_KEYS = 8, PAGE_HUD = 10,
       PAGE_BUFF_COUNTDOWN = 11, PAGE_STATUS = 12, PAGE_MODS = 13, PAGE_ITEM_LABELS = 14,
       PAGE_ITEM_FILTER = 15, PARENT_GAME = -2,
       PARENT_MODS = -3 };  // PAGE_MODS is the main/pause menu's Mods list, not an Options tab

// A page's number is part of its rows' option ids: add new pages at the end.
#define D3_MOD_PAGE(Title, Rows, Parent, Menu) {Title, Rows, (int32)(sizeof(Rows) / sizeof(Rows[0])), Parent, Menu}
const ModPage sgarModPages[] = {
    D3_MOD_PAGE("Mods: Gameplay", kD3ModGameplayRows, -1, -1),
    D3_MOD_PAGE("Mods: Looks", kD3ModLooksRows, -1, -1),  // PAGE_LOOKS
    D3_MOD_PAGE("Mods: World and events", kD3ModWorldRows, -1, -1),
    {"Mods: Classes", NULL, 0, -1, -1},  // PAGE_CLASSES: the pages below
    D3_MOD_PAGE("Crusader", kD3ModCrusaderRows, PAGE_CLASSES, -1),
    {"Mods: Controls", NULL, 0, -1, -1},  // PAGE_CONTROLS: its rows are the sControls* below
    D3_MOD_PAGE("Video", kD3ModVideoRows, PARENT_GAME, VIDEO),
    D3_MOD_PAGE("Multiplayer", kD3ModMultiplayerRows, PARENT_GAME, MULTIPLAYER),
    {"Mods: Keyboard and mouse", NULL, 0, -1, -1},  // PAGE_KEYS: its rows are the sKeys* below
    D3_MOD_PAGE("Mods: Accessibility", kD3ModAccessibilityRows, -1, -1),
    D3_MOD_PAGE("Mods: User Interface", kD3ModHudRows, -1, -1),  // PAGE_HUD (legacy internal name)
    D3_MOD_PAGE("Buff Countdown", kD3ModBuffRows, PAGE_HUD, -1),
    D3_MOD_PAGE("Status", kD3ModStatusRows, PAGE_HUD, -1),
    {"Mods", NULL, 0, PARENT_MODS, -1},  // PAGE_MODS: lists the pages above as its entries
    D3_MOD_PAGE("Item Labels", kD3ModItemLabelRows, PAGE_HUD, -1),
    D3_MOD_PAGE("Item Label Options", kD3ModItemFilterRows, PAGE_ITEM_LABELS, -1),
};
#undef D3_MOD_PAGE
const int32 cnModPages = (int32)(sizeof(sgarModPages) / sizeof(sgarModPages[0]));

SelectionArray sgarModLists[cnModPages];

const char * sgszConfirm;  // a saved-with-heroes setting asked once to turn off, and when
time_t sgtConfirm;
time_t sgtRestart;         // when "Restart now" was pressed once
int32 sgnModsIndex = -1;   // category opened from the main/pause menu's Mods list

bool sIsRestart(int32 nOptionID)
{
    const int32 n = nOptionID - MOD_ROW;
    return n >= 0 && n / 100 < cnModPages && n % 100 == RESTART_ROW;
}

// Pressed once and still chosen: the next press restarts (moving to another row clears it).
bool sRestartConfirming()
{
    return sgtRestart != 0;
}

// Title Case for our labels and values. The game's own labels are written by hand; its only
// capitalization helper (UnicodeText::Capitalize) uppercases the first letter of a string and
// leaves small words such as "on" and "for" as they are. Reproduce that: capitalize each word,
// but leave those small words, numbers, acronyms and the game's {c:...} / %s markup alone.
void sTitleCase(LPCSTR szText, CRefString & sOut)
{
    char szBuf[512];
    size_t n = 0;
    bool bStart = true;       // first letter of a word, after a space or punctuation
    bool bTitleStart = true;  // only the title's first word may be a small word
    static const char * const kSmall[] = {"a", "an", "the", "and", "but", "or", "nor", "for",
                                          "on", "at", "to", "from", "by", "in", "of", "with",
                                          "as", "per", "via"};
    for (size_t i = 0; szText[i] && n + 1 < sizeof szBuf; )
    {
        const char c = szText[i];
        if (c == '{' || c == '%')  // game markup and format strings: copy unchanged
        {
            const bool bBrace = c == '{';
            while (szText[i] && n + 1 < sizeof szBuf)
            {
                const char d = szText[i++];
                szBuf[n++] = d;
                if (bBrace ? d == '}' : strchr("sdfuxX%", d) != NULL) break;
            }
            bStart = false;
            continue;
        }
        if (!isalnum((unsigned char)c))
        {
            szBuf[n++] = c;
            i++;
            bStart = true;
            continue;
        }
        size_t nLen = 0;
        while (isalnum((unsigned char)szText[i + nLen]) || szText[i + nLen] == '-' ||
               szText[i + nLen] == '\'')
        {
            nLen++;
        }
        char szWord[64];
        const size_t nCopy = nLen < sizeof szWord - 1 ? nLen : sizeof szWord - 1;
        memcpy(szWord, szText + i, nCopy);
        szWord[nCopy] = 0;
        bool bKeep = isdigit((unsigned char)szWord[0]) != 0;  // "24h", "5"
        if (!bKeep)
        {
            // "HUD", "PS4" and "PlayStation" already have their own capitalization.
            bool bInternalUpper = false;
            for (size_t k = 1; k < nCopy; k++)
            {
                if (isupper((unsigned char)szWord[k])) bInternalUpper = true;
            }
            if (bInternalUpper) bKeep = true;
            else if (!bTitleStart)
            {
                char szLower[64];
                for (size_t k = 0; k < nCopy; k++) szLower[k] = (char)tolower((unsigned char)szWord[k]);
                szLower[nCopy] = 0;
                for (size_t k = 0; k < sizeof kSmall / sizeof kSmall[0]; k++)
                {
                    if (strcmp(szLower, kSmall[k]) == 0)
                    {
                        bKeep = true;
                        break;
                    }
                }
            }
        }
        for (size_t k = 0; k < nLen && n + 1 < sizeof szBuf; k++, i++)
        {
            const char d = szText[i];
            if (d == '-')
            {
                szBuf[n++] = d;
                bStart = true;
            }
            else if (bKeep || !isalpha((unsigned char)d))
            {
                szBuf[n++] = d;
            }
            else
            {
                szBuf[n++] = (char)(bStart ? toupper((unsigned char)d) : tolower((unsigned char)d));
                bStart = false;
            }
        }
        bTitleStart = false;
    }
    szBuf[n] = 0;
    sOut = szBuf;
}
void sTitleCase(CRefString & sText)
{
    const char * sz = sText.str();
    CRefString sOut;
    sTitleCase(sz ? sz : "", sOut);
    sText = sOut;
}
// In the Mods menu the pages lose the "Mods: " prefix they have in Options.
void sPageTitle(LPCSTR szTitle, CRefString & sOut)
{
    static const char kPrefix[] = "Mods: ";
    if (strncmp(szTitle, kPrefix, sizeof kPrefix - 1) == 0) szTitle += sizeof kPrefix - 1;
    sTitleCase(szTitle, sOut);
}

// "Mods: Controls": row 0 chooses the player whose layout the page shows, row 1 the layout,
// and the rest each action's button (src/mods/controls.cpp). Each player's pad has a layout of
// its own; the page starts on the player whose pad opened the Options menu. After them comes
// Video's "Button prompts" row again (CONTROLS_PROMPTS, the same setting; sModRow), since the
// layout row only moves buttons and players looked here for the pictures (issue #189).
enum { CONTROLS_PLAYER = 0, CONTROLS_LAYOUT = 1, CONTROLS_ACTION = 2, CONTROLS_PLAYERS = 4,
       CONTROLS_PROMPTS = 90 };
int32 sgnControlsPlayer;

// The page's row an option id stands for, or -1.
int32 sControlsRow(int32 nOptionID)
{
    const int32 n = nOptionID - MOD_ROW - PAGE_CONTROLS * 100;
    return n >= 0 && n < CONTROLS_ACTION + D3ModControlsActions() ? n : -1;
}

int32 sControlsCount(int32 nRow)
{
    return nRow == CONTROLS_PLAYER ? CONTROLS_PLAYERS : nRow == CONTROLS_LAYOUT ? 3 : D3ModControlsButtonCount();
}

void sControlsValueText(int32 nRow, int32 nIndex, CRefString & sText)
{
    static const char * const kLayouts[] = {"Switch", "PlayStation/Xbox", "Custom"};
    if (nRow == CONTROLS_PLAYER)
    {
        sText.Format("Player %d", nIndex + 1);
    }
    else if (nRow == CONTROLS_LAYOUT)
    {
        sText = kLayouts[nIndex < 0 || nIndex > 2 ? 2 : nIndex];
    }
    else
    {
        D3ModControlsButtonText(nIndex, sText);
    }
}

int32 sControlsIndex(int32 nRow)
{
    return nRow == CONTROLS_PLAYER ? sgnControlsPlayer
         : nRow == CONTROLS_LAYOUT ? D3ModControlsLayout(sgnControlsPlayer)
                                   : D3ModControlsButtonIndex(sgnControlsPlayer, nRow - CONTROLS_ACTION);
}

void sControlsDescription(int32 nRow, CRefString & sText)
{
    if (nRow == CONTROLS_PLAYER)
    {
        sText = "Each controller has its own layout; player 1's is also the touch controls'. Menu buttons don't move.";
    }
    else if (nRow == CONTROLS_LAYOUT)
    {
        sText = "Switch: potion R, lock L. PlayStation/Xbox: potion L1, lock L2, skills R1, R2. "
                "Pictures: Button Prompts below.";
    }
    else
    {
        D3ModControlsDescription(nRow - CONTROLS_ACTION, sText);
    }
}

// "Mods: Keyboard and mouse". The keyboard is player 1's controller: a row for each way it
// pushes a stick and each button it presses, showing its keys; A on one waits for the next
// key pressed, which becomes its key (src/host/keys.cpp). Then "Use the mouse" (the Mouse
// setting, as on Mods: Gameplay), what each mouse button does in a game, and a reset.
enum {
    KEYS_KEY = 0, KEYS_KEYS = 24,  // rows 0 to 23: window.h's D3_KEY_ROWS, in its order
    KEYS_MOUSE_ON = 30, KEYS_MOUSE = 31, KEYS_MOUSE_BUTTONS = 5, KEYS_RESET = 40
};
// The mouse rows' buttons, by D3_MOUSE_* (left, middle, right, back, forward).
const int32 sgarKeysMouseButton[KEYS_MOUSE_BUTTONS] = {0, 2, 1, 3, 4};
const char * const sgarKeysMouseLabel[KEYS_MOUSE_BUTTONS] = {"Left mouse button", "Right mouse button", "Middle mouse button",
                                                             "Back side button", "Forward side button"};
time_t sgtKeysReset;  // when the reset row was pressed once

int32 sKeysRow(int32 nOptionID)
{
    const int32 n = nOptionID - MOD_ROW - PAGE_KEYS * 100;
    return (n >= KEYS_KEY && n < KEYS_KEYS) || n == KEYS_MOUSE_ON || (n >= KEYS_MOUSE && n < KEYS_MOUSE + KEYS_MOUSE_BUTTONS) || n == KEYS_RESET ? n : -1;
}

// A key row's pad button (D3_PAD_*: A, B, X, Y, L3, R3, L, R, ZL, ZR, Plus, Minus, Left, Up,
// Right, Down), or -1 for a stick's.
const int32 sgarKeysPad[KEYS_KEYS] = {-1, -1, -1, -1, -1, -1, -1, -1, 0, 1, 2, 3, 6, 7, 8, 9, 10, 11, 13, 15, 12, 14, 4, 5};

// A pad button's name (D3_PAD_*), as the prompts name it where the game has a picture of it.
void sKeysPadName(int32 nPad, CRefString & sText)
{
    // The game's InputButton for each, named the Xbox way: the Switch's X is on top (Xbox Y).
    static const int32 kGameButton[16] = {0, 1, 3, 2, -1, -1, 4, 5, 6, 7, -1, -1, -1, -1, 11, -1};
    static const char * const kOther[16] = {NULL, NULL, NULL, NULL, "Left stick press", "Right stick press", NULL, NULL, NULL, NULL,
                                            "Inventory button", "Pause menu button", "D-pad left", "D-pad up", NULL, "D-pad down"};
    const char * szName = nPad >= 0 && nPad < 16 && kGameButton[nPad] >= 0 ? D3ModControlsButtonName(kGameButton[nPad]) : NULL;
    if (szName && nPad == 14)
    {
        sText = szName;  // "D-pad right"
    }
    else if (szName)
    {
        sText.Format("%s button", szName);
    }
    else
    {
        sText = nPad >= 0 && nPad < 16 && kOther[nPad] ? kOther[nPad] : "?";
    }
}

// What a pad button does for player 1, as the game's controller screen says it, or "".
void sKeysPadDoes(int32 nPad, CRefString & sText)
{
    static const int32 kGameButton[16] = {0, 1, 3, 2, -1, -1, 4, 5, 6, 7, -1, -1, -1, -1, 11, -1};
    const char * szString = nPad >= 0 && nPad < 16 && kGameButton[nPad] >= 0 ? D3ModControlsLayoutString(0, kGameButton[nPad]) : NULL;
    sText = szString ? StringListFetch(szString) : CRefString("");
}

void sKeysLabel(int32 nRow, CRefString & sText)
{
    static const char * const kSticks[8] = {"Move up", "Move down", "Move left", "Move right",
                                            "Right stick up", "Right stick down", "Right stick left", "Right stick right"};
    if (nRow == KEYS_MOUSE_ON)
    {
        sText = "Use the mouse";
        return;
    }
    if (nRow >= KEYS_MOUSE && nRow < KEYS_MOUSE + KEYS_MOUSE_BUTTONS)
    {
        sText = sgarKeysMouseLabel[nRow - KEYS_MOUSE];
        return;
    }
    if (nRow == KEYS_RESET)
    {
        sText = "Reset keys and mouse";
        return;
    }
    CRefString sName;
    if (sgarKeysPad[nRow] < 0)
    {
        sName = kSticks[nRow];
    }
    else
    {
        sKeysPadName(sgarKeysPad[nRow], sName);
    }
    char szKeys[96];
    if (d3_keys_choosing() == nRow)
    {
        sText.Format("%s: press a key", sName.str());
    }
    else if (d3_keys_text(nRow, szKeys, sizeof szKeys) > 0)
    {
        sText.Format("%s: %s", sName.str(), szKeys);
    }
    else
    {
        sText.Format("%s: no key", sName.str());
    }
}

int32 sKeysMouseCount()
{
    return D3ModMouseChoices();
}

void sKeysMouseValueText(int32 nChoice, CRefString & sText)
{
    const int32 nPad = D3ModMouseChoicePad(nChoice);
    if (nPad == -2)
    {
        sText = "Walk to the pointer";
        return;
    }
    if (nPad < 0)
    {
        sText = "Nothing";
        return;
    }
    sKeysPadName(nPad, sText);
}

void sKeysDescription(int32 nRow, CRefString & sText)
{
    if (nRow == KEYS_MOUSE_ON)
    {
        sText = "The pointer picks menu entries, and the mouse's buttons play in a game as set below. The same as Mouse on Mods: Gameplay.";
        return;
    }
    if (nRow >= KEYS_MOUSE && nRow < KEYS_MOUSE + KEYS_MOUSE_BUTTONS)
    {
        const char * szOff = d3_mod_on("mouse") ? "" : "Turn on Use the mouse first. ";
        if (nRow == KEYS_MOUSE)
        {
            sText.Format("%sWhat holding it does in a game: walk, nothing, or a controller button. A click on a menu still clicks it.", szOff);
        }
        else
        {
            sText.Format("%sWhat holding it does in a game: walk to the pointer, nothing, or a controller button.", szOff);
        }
        return;
    }
    if (nRow == KEYS_RESET)
    {
        sText = sgtKeysReset ? "Press again to put every key and mouse button back as it started."
                             : "Puts every key and mouse button back as it started: W A S D move, Space or Return accepts, Escape goes back.";
        return;
    }
    if (d3_keys_choosing() == nRow)
    {
        CRefString sBack;
        sKeysPadName(1, sBack);
        sText.Format("Press the key for it now. Escape cancels (on the %s row it is chosen); F1 to F12 stay hotkeys.", sBack.str());
        return;
    }
    static const char * const kSticks[8] = {
        "Walks the hero, as the left stick does.", "Walks the hero, as the left stick does.",
        "Walks the hero, as the left stick does.", "Walks the hero, as the left stick does.",
        "Pushes the right stick: the hero rolls that way.", "Pushes the right stick: the hero rolls that way.",
        "Pushes the right stick: the hero rolls that way.", "Pushes the right stick: the hero rolls that way."};
    const char * szTail = "Press accept here, then the new key. If another row has that key, the two swap.";
    const int32 nPad = sgarKeysPad[nRow];
    if (nPad < 0)
    {
        sText.Format("%s %s", kSticks[nRow], szTail);
        return;
    }
    CRefString sDoes;
    sKeysPadDoes(nPad, sDoes);
    const char * szMenus = nPad == 0 ? " It also accepts in menus." : nPad == 1 ? " It also goes back in menus." : "";
    if (sDoes.Length())
    {
        sText.Format("In a game: %s.%s %s", sDoes.str(), szMenus, szTail);
    }
    else
    {
        sText.Format("Presses the controller's button.%s %s", szMenus, szTail);
    }
}

// The row an option id stands for, or false when it is not one of ours.
bool sModRow(int32 nOptionID, D3ModRow & tRow, const char ** pszLabel = NULL, const char ** pszHelp = NULL)
{
    const int32 n = nOptionID - MOD_ROW;
    if (n < 0 || n / 100 >= cnModPages)
    {
        return false;
    }
    const char * const * arRow = NULL;
    if (n / 100 == PAGE_CONTROLS && n % 100 == CONTROLS_PROMPTS)
    {
        // Mods: Controls' copy of Video's Button prompts row (issue #189).
        for (const auto & arVideo : kD3ModVideoRows)
        {
            if (strstr(arVideo[1], " controller_icons "))
            {
                arRow = arVideo;
            }
        }
        if (!arRow)
        {
            return false;
        }
    }
    else if (n % 100 >= sgarModPages[n / 100].nRows)
    {
        return false;
    }
    else
    {
        arRow = sgarModPages[n / 100].arRows[n % 100];
    }
    if (pszLabel)
    {
        *pszLabel = arRow[0];
    }
    if (pszHelp)
    {
        *pszHelp = arRow[2];
    }
    return sParseRow(arRow[1], tRow);
}

bool sIsSet(const D3ModRow & tRow)
{
    return strcmp(tRow.szKind, "set") == 0;
}

bool sConfirming(const D3ModRow & tRow)
{
    return sgszConfirm && strcmp(sgszConfirm, tRow.szName) == 0 && time(NULL) - sgtConfirm < 5;
}

bool sIsChoice(const D3ModRow & tRow, const char * szCurrent);

// A set row whose setting holds, or started with, a value none of its choices has (a season
// the rotation moved on to, or a value typed into mods.txt): that value, offered as one more
// choice at the end so the row shows it and stepping through the choices can come back to it.
bool sExtraValue(const D3ModRow & tRow, char * szExtra, size_t nSize)
{
    const char * szValue = d3_mod_str(tRow.szName);
    if (sIsChoice(tRow, szValue))
    {
        szValue = d3_mod_start_str(tRow.szName);
    }
    if (sIsChoice(tRow, szValue) || strlen(szValue) >= nSize)
    {
        return false;
    }
    snprintf(szExtra, nSize, "%s", szValue);
    return true;
}

// Whether a value is one of a set row's choices ("", "-" and "0" stand for the empty one).
bool sIsChoice(const D3ModRow & tRow, const char * szCurrent)
{
    if (!*szCurrent || strcmp(szCurrent, "-") == 0 || strcmp(szCurrent, "0") == 0)
    {
        return true;
    }
    char szValue[64], szLabel[64];
    for (int i = 0; sSetValue(tRow.szArg, i, szValue, szLabel, sizeof szValue); i++)
    {
        if (strcasecmp(szValue, szCurrent) == 0)
        {
            return true;
        }
    }
    return false;
}

// Whether two values of a set row are the same choice; a value that is none of its choices
// (sExtraValue) must match exactly.
bool sSameValue(const D3ModRow & tRow, const char * szA, const char * szB)
{
    if (sIsChoice(tRow, szA) && sIsChoice(tRow, szB))
    {
        return sSetIndex(tRow, szA) == sSetIndex(tRow, szB);
    }
    return strcasecmp(szA, szB) == 0;
}

// The row's name, with " *" while a change waits for the next start (the description says
// so: the name column is too narrow for words).
bool sWaiting(const D3ModRow & tRow)
{
    const bool bChanged = sIsSet(tRow) ? !sSameValue(tRow, d3_mod_str(tRow.szName), d3_mod_start_str(tRow.szName))
                                       : sRowOn(tRow, false) != sRowOn(tRow, true);
    return tRow.bRestart && bChanged;
}

bool sAnyWaiting()
{
    for (int32 nPage = 0; nPage < cnModPages; nPage++)
    {
        for (int32 i = 0; i < sgarModPages[nPage].nRows; i++)
        {
            D3ModRow tRow;
            if (sParseRow(sgarModPages[nPage].arRows[i][1], tRow) && sWaiting(tRow))
            {
                return true;
            }
        }
    }
    return false;
}

void sLabel(const D3ModRow & tRow, const char * szLabel, CRefString & sText)
{
    sText.Format("%s%s", szLabel, sWaiting(tRow) ? " *" : "");
    sTitleCase(sText);
}

// The row's description, shown below the list while the row is chosen: what it does, then
// when it takes effect.
void sDescription(const D3ModRow & tRow, const char * szHelp, CRefString & sText)
{
    char szText[512] = "";
    const char * szSpace = szHelp && *szHelp ? " " : "";
    if (!szHelp)
    {
        szHelp = "";
    }
    if (sConfirming(tRow))
    {
        snprintf(szText, sizeof szText, "Press again to turn it off. Heroes holding its items will not load without it.");
    }
    else if (tRow.bSaved)
    {
        snprintf(szText, sizeof szText, "%s%sSaved with heroes. %s", szHelp, szSpace,
                 sWaiting(tRow) ? "* Restart to apply." : "Needs a restart.");
    }
    else if (tRow.bRestart)
    {
        snprintf(szText, sizeof szText, "%s%s%s", szHelp, szSpace, sWaiting(tRow) ? "* Restart to apply." : "Needs a restart.");
    }
    else
    {
        snprintf(szText, sizeof szText, "%s", szHelp);
    }
    int nSeason = 0, nDaysLeft = 0;
    if ((strcmp(tRow.szName, "season_rotate") == 0 || strcmp(tRow.szName, "season") == 0) &&
        d3_season_rotation(&nSeason, &nDaysLeft))
    {
        const size_t n = strlen(szText);
        if (nDaysLeft > 0)
        {
            snprintf(szText + n, sizeof szText - n, " Season %d ends in %d day%s.", nSeason, nDaysLeft, nDaysLeft == 1 ? "" : "s");
        }
        else
        {
            snprintf(szText + n, sizeof szText - n, " Season %d ends at the next start.", nSeason);
        }
    }
    if (strcmp(tRow.szName, "render_size") == 0 && d3_present_size)
    {
        int nWidth = 0, nHeight = 0;
        d3_present_size(&nWidth, &nHeight);
        if (nWidth > 0 && nHeight > 0)
        {
            const size_t n = strlen(szText);
            snprintf(szText + n, sizeof szText - n, " Now %dx%d.", nWidth, nHeight);
        }
    }
    sText = szText;
}

void sAddRows(SelectionArray & tList, int32 nPage);
void sAddRestart(SelectionArray & tList, int32 nPage);

void sFillList(int32 nPage)
{
    SelectionArray & tList = sgarModLists[nPage];
    tList.clear();
    if (nPage == PAGE_CONTROLS)
    {
        for (int32 i = 0; i < CONTROLS_ACTION + D3ModControlsActions(); i++)
        {
            Selection tSelection;
            tSelection.Initialize(SELECTOR, "", "", (OptionID)(MOD_ROW + nPage * 100 + i));
            tSelection.m_sDisplayText = i == CONTROLS_PLAYER ? "Player" : i == CONTROLS_LAYOUT ? "Layout" : D3ModControlsActionLabel(i - CONTROLS_ACTION);
            sTitleCase(tSelection.m_sDisplayText);
            tList.push_back(tSelection);
        }
        D3ModRow tRow;
        const char * szLabel = "";
        const OptionID ePrompts = (OptionID)(MOD_ROW + nPage * 100 + CONTROLS_PROMPTS);
        if (sModRow(ePrompts, tRow, &szLabel))
        {
            Selection tSelection;
            tSelection.Initialize(SELECTOR, "", "", ePrompts);
            sLabel(tRow, szLabel, tSelection.m_sDisplayText);
            tList.push_back(tSelection);
            sAddRestart(tList, nPage);
        }
        return;
    }
    if (nPage == PAGE_KEYS)
    {
        for (int32 i = 0; i <= KEYS_RESET; i++)
        {
            if (sKeysRow(MOD_ROW + nPage * 100 + i) < 0)
            {
                continue;
            }
            const bool bMouse = i >= KEYS_MOUSE && i < KEYS_MOUSE + KEYS_MOUSE_BUTTONS;
            Selection tSelection;
            tSelection.Initialize(i == KEYS_MOUSE_ON ? CHECKBOX : bMouse ? SELECTOR : TEXT, "", "", (OptionID)(MOD_ROW + nPage * 100 + i));
            sKeysLabel(i, tSelection.m_sDisplayText);
            sTitleCase(tSelection.m_sDisplayText);
            tSelection.m_bChecked = i == KEYS_MOUSE_ON && d3_mod_on("mouse");
            tList.push_back(tSelection);
        }
        return;
    }
    if (nPage == PAGE_MODS)
    {
        // The main/pause menu's Mods list: one entry for each Options mod page.
        for (int32 i = 0; i < cnModPages; i++)
        {
            if (sgarModPages[i].nParent != -1)
            {
                continue;
            }
            Selection tPage;
            tPage.Initialize(TEXT, "", "", (OptionID)(MOD_TAB + i));
            sPageTitle(sgarModPages[i].szTitle, tPage.m_sDisplayText);
            tList.push_back(tPage);
        }
        return;
    }
    if (!sgarModPages[nPage].arRows)
    {
        // A list of pages: an entry for each.
        for (int32 i = 0; i < cnModPages; i++)
        {
            if (sgarModPages[i].nParent == nPage)
            {
                Selection tPage;
                tPage.Initialize(TEXT, "", "", (OptionID)(MOD_TAB + i));
                sPageTitle(sgarModPages[i].szTitle, tPage.m_sDisplayText);
                tList.push_back(tPage);
            }
        }
        return;
    }
    sAddRows(tList, nPage);
    sAddRestart(tList, nPage);
}

// A page's rows, after what the list already has. Rows this renderer can't do are left out.
void sAddRows(SelectionArray & tList, int32 nPage)
{
    for (int32 i = 0; i < sgarModPages[nPage].nRows; i++)
    {
        const OptionID eID = (OptionID)(MOD_ROW + nPage * 100 + i);
        D3ModRow tRow;
        const char * szLabel = "";
        if (!sRowShown(sgarModPages[nPage].arRows[i][1]) || !sModRow(eID, tRow, &szLabel))
        {
            continue;
        }
        if (strcmp(tRow.szKind, "page") == 0)
        {
            // A link to a child page: reuse the page-entry option id so OnAccept opens it.
            int32 nChild = -1;
            for (int32 p = 0; p < cnModPages; p++)
            {
                // Row commands cannot contain spaces: the parsed name is a unique prefix of
                // the child page's title ("Buff" -> "Buff Countdown").
                if (sgarModPages[p].nParent == nPage &&
                    strncmp(sgarModPages[p].szTitle, tRow.szName, strlen(tRow.szName)) == 0)
                {
                    nChild = p;
                    break;
                }
            }
            if (nChild < 0) continue;
            Selection tPage;
            tPage.Initialize(TEXT, "", "", (OptionID)(MOD_TAB + nChild));
            sPageTitle(sgarModPages[nChild].szTitle, tPage.m_sDisplayText);
            tList.push_back(tPage);
            continue;
        }
        Selection tSelection;
        tSelection.Initialize(sIsSet(tRow) ? SELECTOR : CHECKBOX, "", "", eID);
        sLabel(tRow, szLabel, tSelection.m_sDisplayText);
        tSelection.m_bChecked = !sIsSet(tRow) && sRowOn(tRow, false);
        tList.push_back(tSelection);
    }
}

// Only our HUD pages skip "Restart now" when none of their rows needs it.
bool sPageNeedsRestart(int32 nPage)
{
    for (int32 i = 0; i < sgarModPages[nPage].nRows; i++)
    {
        D3ModRow tRow;
        if (sParseRow(sgarModPages[nPage].arRows[i][1], tRow) && (tRow.bRestart || tRow.bSaved))
            return true;
    }
    return false;
}

void sAddRestart(SelectionArray & tList, int32 nPage)
{
    if ((nPage == PAGE_HUD || nPage == PAGE_BUFF_COUNTDOWN || nPage == PAGE_STATUS || nPage == PAGE_ITEM_LABELS || nPage == PAGE_ITEM_FILTER) &&
        !sPageNeedsRestart(nPage)) return;
    Selection tRestart;
    tRestart.Initialize(TEXT, "", "", (OptionID)(MOD_ROW + nPage * 100 + RESTART_ROW));
#if defined(D3_IOS) || defined(__ANDROID__)
    // An app cannot start itself again (src/host/restart.cpp): it saves and closes.
    tRestart.m_sDisplayText = "Save and close";
#else
    tRestart.m_sDisplayText = "Restart now";
#endif
    sTitleCase(tRestart.m_sDisplayText);
    tList.push_back(tRestart);
}

// The chosen row's description, as OnListSelectionChanged shows it.
void sShowDescription(const Selection & tSelection)
{
    CRefString sTooltip = D3ModOptionsTooltip(tSelection);
    ConsoleOptionsListDataSource & tListData = GetListDataSource();
    if (sTooltip.Length())
    {
        CRefString sDescription = StringListFetch("ConsoleOptions:DescriptionFormat");
        sDescription = StringListEntryReplace(sDescription, "{s1}", tSelection.m_sDisplayText, TRUE);
        sDescription = StringListEntryReplace(sDescription, "{s2}", sTooltip, TRUE);
        UI_GetTextFromID(tListData.m_idTooltip).SetText(sDescription, FALSE);
    }
    else
    {
        UI_GetTextFromID(tListData.m_idTooltip).SetText("", FALSE);
    }
}

void sRefresh(Selection & tSelection)
{
    D3ModRow tRow;
    const char * szLabel = "";
    if (sModRow(tSelection.m_eOptionID, tRow, &szLabel))
    {
        sLabel(tRow, szLabel, tSelection.m_sDisplayText);
    }
    UI_GetConsoleListBoxFromID(GetListDataSource().m_idList).RefreshVisibleItems();
    sShowDescription(tSelection);
}

// "Mods: Keyboard and mouse", while shown: every row's label again (choosing a key changes the
// row's and maybe another's) and the chosen row's description.
void sKeysRefresh()
{
    ConsoleOptionsListDataSource & tListData = GetListDataSource();
    if (tListData.m_eCurrentMenu != (Menus)(MOD_MENU + PAGE_KEYS) || tListData.m_ptActiveList != &sgarModLists[PAGE_KEYS])
    {
        return;
    }
    SelectionArray & tList = sgarModLists[PAGE_KEYS];
    for (uint32 i = 0; i < tList.size(); i++)
    {
        const int32 nRow = sKeysRow(tList[i].m_eOptionID);
        if (nRow >= 0)
        {
            sKeysLabel(nRow, tList[i].m_sDisplayText);
        }
    }
    UIConsoleListBox & tListBox = UI_GetConsoleListBoxFromID(tListData.m_idList);
    if (!tListBox.IsActive())
    {
        return;
    }
    tListBox.RefreshVisibleItems();
    const int32 nSelected = tListBox.GetSelectedIndex();
    if (nSelected >= 0 && nSelected < (int32)tList.size())
    {
        sShowDescription(tList[nSelected]);
    }
}

void sOpen(ConsoleOptionsListDataSource & tListData, int32 nPage)
{
    sgszConfirm = NULL;
    sgtRestart = 0;
    sgtKeysReset = 0;
    if (d3_keys_choosing() >= 0)
    {
        d3_keys_choose(-1);
    }
    if (nPage == PAGE_CONTROLS)
    {
        const int32 nController = UI_GetPrimaryUIController();
        sgnControlsPlayer = nController >= 0 && nController < CONTROLS_PLAYERS ? nController : 0;
    }
    sFillList(nPage);
    tListData.m_ptActiveList = &sgarModLists[nPage];
    tListData.m_eCurrentMenu = (Menus)(MOD_MENU + nPage);
}

// The page a menu shows, or -1 when it is not one of ours.
int32 sMenuPage(int32 nMenu)
{
    const int32 nPage = nMenu - MOD_MENU;
    return nPage >= 0 && nPage < cnModPages ? nPage : -1;
}

// From a list of pages to one of them, or back: the list drawn again with nIndex chosen.
void sShowList(ConsoleOptionsListDataSource & tListData, int32 nIndex, bool bOpen)
{
    SoundManager::PlaySound(GlobalSNOGet(bOpen ? GLOBALSNO_SOUND_PANEL_GENERIC_OPEN : GLOBALSNO_SOUND_PANEL_GENERIC_CLOSE), cgtPSODefaults);
    UIConsoleListBox & tList = UI_GetConsoleListBoxFromID(tListData.m_idList);
    tListData.m_selectorData.m_nCurrentListItemIndex = nIndex;
    tList.ResetAllItems();
    if (nIndex < tList.GetNumItems())
    {
        tList.SetSelectedIndex(nIndex);
    }
}

}  // namespace

// RefreshSelections: the rows for one of the game's own pages (VIDEO, MULTIPLAYER), after
// its own, and "Restart now".
void D3ModOptionsAddRows(SelectionArray & tList, int32 nMenu)
{
    for (int32 i = 0; i < cnModPages; i++)
    {
        if (sgarModPages[i].nParent == PARENT_GAME && sgarModPages[i].nGameMenu == nMenu)
        {
            sAddRows(tList, i);
            sAddRestart(tList, i);
        }
    }
}

// The mod pages are no longer tabs of Options: the main/pause menu's Mods entry is their
// only list. Leave the game's own first list alone.
void D3ModOptionsAddTabs(SelectionArray &)
{
}

// OnAcceptSubMenuSelector: one of the pages' entries was chosen.
void D3ModOptionsOpenTab(ConsoleOptionsListDataSource & tListData, OptionID eID)
{
    const int32 nPage = (int32)eID - MOD_TAB;
    if (nPage < 0 || nPage >= cnModPages || sgarModPages[nPage].nParent != -1)
    {
        return;
    }
    sgnModsIndex = -1;  // a page chosen in Options' first list is not one of ours
    if (sMenuPage(tListData.m_eCurrentMenu) == PAGE_MODS)
    {
        // Remember the category so B goes back to the Mods list, not Options' first list.
        sgnModsIndex = 0;
        for (uint32 i = 0; i < sgarModLists[PAGE_MODS].size(); i++)
        {
            if (sgarModLists[PAGE_MODS][i].m_eOptionID == eID)
            {
                sgnModsIndex = (int32)i;
            }
        }
    }
    sOpen(tListData, nPage);
}

// OnBack, in one of our menus: from a class's page back to "Mods: Classes", with that class
// chosen. False for the others, which go back to the first list.
bool D3ModOptionsBack()
{
    ConsoleOptionsListDataSource & tListData = GetListDataSource();
    const int32 nPage = sMenuPage(tListData.m_eCurrentMenu);
    if (nPage < 0)
    {
        return false;
    }
    if (sgnModsIndex >= 0 && nPage != PAGE_MODS && sgarModPages[nPage].nParent < 0)
    {
        // Back from a category opened in the main/pause menu's Mods list.
        sOpen(tListData, PAGE_MODS);
        sShowList(tListData, sgnModsIndex, false);
        sgnModsIndex = -1;
        return true;
    }
    if (sgarModPages[nPage].nParent < 0)
    {
        return false;
    }
    const int32 nParent = sgarModPages[nPage].nParent;
    sOpen(tListData, nParent);
    int32 nIndex = 0;
    for (uint32 i = 0; i < sgarModLists[nParent].size(); i++)
    {
        if (sgarModLists[nParent][i].m_eOptionID == (OptionID)(MOD_TAB + nPage))
        {
            nIndex = (int32)i;
        }
    }
    sShowList(tListData, nIndex, false);
    return true;
}

// SetToSubmenuSelector: which entry of the first list to choose again on the way back.
int32 D3ModOptionsTabIndex(int32 nMenu)
{
    int32 nPage = sMenuPage(nMenu);
    if (nPage < 0)
    {
        return nMenu;
    }
    while (sgarModPages[nPage].nParent >= 0)
    {
        nPage = sgarModPages[nPage].nParent;  // a class's page: its list's entry
    }
    const SelectionArray & tTabs = GetListDataSource().m_tSubMenuSelector;
    for (uint32 i = 0; i < tTabs.size(); i++)
    {
        if (tTabs[i].m_eOptionID == (OptionID)(MOD_TAB + nPage))
        {
            return (int32)i;
        }
    }
    return 0;
}

// The selector's number of values, its text for one and the one the setting has.
int32 D3ModOptionsCount(OptionID eID)
{
    const int32 nControls = sControlsRow(eID);
    if (nControls >= 0)
    {
        return sControlsCount(nControls);
    }
    const int32 nKeys = sKeysRow(eID);
    if (nKeys >= KEYS_MOUSE && nKeys < KEYS_MOUSE + KEYS_MOUSE_BUTTONS)
    {
        return sKeysMouseCount();
    }
    D3ModRow tRow;
    if (!sModRow(eID, tRow) || !sIsSet(tRow))
    {
        return 0;
    }
    char szValue[64], szLabel[64];
    int32 n = 0;
    while (sSetValue(tRow.szArg, n, szValue, szLabel, sizeof szValue))
    {
        n++;
    }
    return n + (sExtraValue(tRow, szValue, sizeof szValue) ? 1 : 0);
}

void D3ModOptionsValueText(OptionID eID, int32 nIndex, CRefString & sText)
{
    const int32 nControls = sControlsRow(eID);
    if (nControls >= 0)
    {
        sControlsValueText(nControls, nIndex, sText);
        sTitleCase(sText);
        return;
    }
    const int32 nKeys = sKeysRow(eID);
    if (nKeys >= KEYS_MOUSE && nKeys < KEYS_MOUSE + KEYS_MOUSE_BUTTONS)
    {
        sKeysMouseValueText(nIndex, sText);
        sTitleCase(sText);
        return;
    }
    D3ModRow tRow;
    char szValue[64], szLabel[64];
    if (sModRow(eID, tRow) && sIsSet(tRow))
    {
        if (sSetValue(tRow.szArg, nIndex, szValue, szLabel, sizeof szValue))
        {
            sText = szLabel;
        }
        else if (sExtraValue(tRow, szValue, sizeof szValue))
        {
            sText = szValue;
        }
    }
    sTitleCase(sText);
}

void D3ModOptionsIndex(OptionID eID, int32 & nIndex)
{
    const int32 nControls = sControlsRow(eID);
    if (nControls >= 0)
    {
        nIndex = sControlsIndex(nControls);
        return;
    }
    const int32 nKeys = sKeysRow(eID);
    if (nKeys >= KEYS_MOUSE && nKeys < KEYS_MOUSE + KEYS_MOUSE_BUTTONS)
    {
        nIndex = D3ModMouseChoice(sgarKeysMouseButton[nKeys - KEYS_MOUSE]);
        return;
    }
    D3ModRow tRow;
    if (sModRow(eID, tRow) && sIsSet(tRow))
    {
        char szExtra[64];
        const char * szCurrent = d3_mod_str(tRow.szName);
        nIndex = !sIsChoice(tRow, szCurrent) && sExtraValue(tRow, szExtra, sizeof szExtra) ? D3ModOptionsCount(eID) - 1
                                                                                          : sSetIndex(tRow, szCurrent);
    }
}

// OnSelectorChanged: left or right on one of our selectors.
void D3ModOptionsChose(Selection & tSelection, int32 nIndex)
{
    const int32 nControls = sControlsRow(tSelection.m_eOptionID);
    if (nControls >= 0)
    {
        if (nControls == CONTROLS_PLAYER)
        {
            sgnControlsPlayer = nIndex >= 0 && nIndex < CONTROLS_PLAYERS ? nIndex : 0;
        }
        else if (nControls == CONTROLS_LAYOUT)
        {
            D3ModControlsSetLayout(sgnControlsPlayer, nIndex);
        }
        else
        {
            D3ModControlsChoose(sgnControlsPlayer, nControls - CONTROLS_ACTION, nIndex);
        }
        sRefresh(tSelection);  // every row: a choice can move another action's button
        return;
    }
    const int32 nKeys = sKeysRow(tSelection.m_eOptionID);
    if (nKeys >= KEYS_MOUSE && nKeys < KEYS_MOUSE + KEYS_MOUSE_BUTTONS)
    {
        D3ModMouseChoose(sgarKeysMouseButton[nKeys - KEYS_MOUSE], nIndex);
        sRefresh(tSelection);
        return;
    }
    D3ModRow tRow;
    char szValue[64], szLabel[64];
    if (!sModRow(tSelection.m_eOptionID, tRow) || !sIsSet(tRow))
    {
        return;
    }
    if (!sSetValue(tRow.szArg, nIndex, szValue, szLabel, sizeof szValue) && !sExtraValue(tRow, szValue, sizeof szValue))
    {
        return;
    }
    d3_mod_set(tRow.szName, *szValue ? szValue : "-");
    fprintf(stderr, "options: %s = %s\n", tRow.szName, *szValue ? szValue : "-");
    sRefresh(tSelection);
}

// OnCheckboxToggle: one of our checkboxes was pressed.
void D3ModOptionsToggled(Selection & tSelection, UICheckBox & tCheckbox)
{
    if (sKeysRow(tSelection.m_eOptionID) == KEYS_MOUSE_ON)
    {
        const bool bOn = tCheckbox.IsChecked() != FALSE;
        d3_mod_set("mouse", bOn ? "1" : "0");
        fprintf(stderr, "options: mouse %s\n", bOn ? "on" : "off");
        sRefresh(tSelection);
        return;
    }
    D3ModRow tRow;
    if (!sModRow(tSelection.m_eOptionID, tRow) || sIsSet(tRow))
    {
        return;
    }
    bool bOn = tCheckbox.IsChecked() != FALSE;
    if (strcmp(tRow.szName, "windowed") == 0 && sRowOn(tRow, false) == bOn)
    {
        // F11 changed it while this page was open, so the box showed the old value and
        // pressing it would choose what the window already is: switch from the window's
        // value instead, so every press moves the window.
        bOn = !bOn;
        tCheckbox.SetCheckBoxState(bOn ? TRUE : FALSE, FALSE);
        tSelection.m_bChecked = bOn ? TRUE : FALSE;
    }
    if (!bOn && tRow.bSaved && sRowOn(tRow, false) && !sConfirming(tRow))
    {
        static char s_szConfirm[48];
        snprintf(s_szConfirm, sizeof s_szConfirm, "%s", tRow.szName);
        sgszConfirm = s_szConfirm;
        sgtConfirm = time(NULL);
        tCheckbox.SetCheckBoxState(TRUE, FALSE);
        tSelection.m_bChecked = TRUE;
        sRefresh(tSelection);
        return;
    }
    sgszConfirm = NULL;
    if (strcmp(tRow.szKind, "item") == 0)
    {
        sSetItem(tRow, bOn);
    }
    else
    {
        d3_mod_set(tRow.szName, bOn ? "1" : "0");
    }
    fprintf(stderr, "options: %s %s%s%s\n", tRow.szName, strcmp(tRow.szKind, "item") == 0 ? tRow.szArg : "",
            strcmp(tRow.szKind, "item") == 0 ? " " : "", bOn ? "on" : "off");
    sRefresh(tSelection);
}

// OnAccept: A on a class in "Mods: Classes", which opens its page, or on "Restart now". The
// first press of "Restart now" asks for a second, which must come before another row is chosen.
void D3ModOptionsAccept(const Selection & tSelection)
{
    const int32 nPage = (int32)tSelection.m_eOptionID - MOD_TAB;
    if (nPage >= 0 && nPage < cnModPages && sgarModPages[nPage].nParent >= 0)
    {
        ConsoleOptionsListDataSource & tListData = GetListDataSource();
        sOpen(tListData, nPage);
        sShowList(tListData, 0, true);
        return;
    }
    const int32 nKeys = sKeysRow(tSelection.m_eOptionID);
    if (nKeys >= KEYS_KEY && nKeys < KEYS_KEYS)
    {
        d3_keys_choose(nKeys);  // D3ModOptionsKeysPoll shows the key once it's pressed
        sKeysRefresh();
        return;
    }
    if (nKeys == KEYS_RESET)
    {
        if (!sgtKeysReset)
        {
            sgtKeysReset = time(NULL);
        }
        else
        {
            sgtKeysReset = 0;
            d3_keys_reset();
            d3_mod_set("mouse_buttons", "");
            fprintf(stderr, "options: keys and mouse reset\n");
        }
        sKeysRefresh();
        return;
    }
    if (!sIsRestart(tSelection.m_eOptionID))
    {
        return;
    }
    if (!sRestartConfirming())
    {
        sgtRestart = time(NULL);
        sShowDescription(tSelection);
        return;
    }
    sgtRestart = 0;
    fprintf(stderr, "options: restart now\n");
    d3_request_restart();
}

// OnListSelectionChanged: the chosen row's description. Ours are plain text, the game's are
// string list labels.
CRefString D3ModOptionsTooltip(const Selection & tSelection)
{
    if (!sIsRestart(tSelection.m_eOptionID))
    {
        sgtRestart = 0;  // another row chosen: "Restart now" asks again
    }
    const int32 nKeys = sKeysRow(tSelection.m_eOptionID);
    if (nKeys != KEYS_RESET)
    {
        sgtKeysReset = 0;
    }
    if (d3_keys_choosing() >= 0 && d3_keys_choosing() != nKeys)
    {
        d3_keys_choose(-1);  // another row chosen: stop waiting for a key
    }
    if (nKeys >= 0)
    {
        CRefString sText;
        sKeysDescription(nKeys, sText);
        return sText;
    }
    const int32 nControls = sControlsRow(tSelection.m_eOptionID);
    if (nControls >= 0)
    {
        CRefString sText;
        sControlsDescription(nControls, sText);
        return sText;
    }
    D3ModRow tRow;
    const char * szHelp = NULL;
    if (sModRow(tSelection.m_eOptionID, tRow, NULL, &szHelp))
    {
        CRefString sText;
        sDescription(tRow, szHelp, sText);
        return sText;
    }
    if (sIsRestart(tSelection.m_eOptionID))
    {
        CRefString sText;
#if defined(D3_IOS) || defined(__ANDROID__)
        sText = sRestartConfirming() ? "Press again to save and close the game."
              : sAnyWaiting()        ? "Saves and closes the game. Open it again and the changes marked * take effect."
                                     : "Saves and closes the game. No change is waiting for it.";
#else
        sText = sRestartConfirming() ? "Press again to save and restart."
              : sAnyWaiting()        ? "Saves and starts the game again, so the changes marked * take effect."
                                     : "Saves and starts the game again. No change is waiting for it.";
#endif
        return sText;
    }
    if ((int32)tSelection.m_eOptionID >= MOD_TAB && (int32)tSelection.m_eOptionID < MOD_TAB + cnModPages)
    {
        CRefString sText;
        const ModPage & tPage = sgarModPages[(int32)tSelection.m_eOptionID - MOD_TAB];
        if (tPage.nParent >= 0)
        {
            if ((int32)tSelection.m_eOptionID == MOD_TAB + PAGE_ITEM_FILTER) sText = "Choose which item labels are shown.";
            else if ((int32)tSelection.m_eOptionID == MOD_TAB + PAGE_ITEM_LABELS) sText = "Show item names on the ground instead of icons.";
            else if (tPage.nParent == PAGE_HUD || tPage.nParent == PAGE_ITEM_LABELS) sText.Format("%s settings.", tPage.szTitle);
            else sText.Format("The %s's own mods.", tPage.szTitle);
            return sText;
        }
        const bool bLooks = (int32)tSelection.m_eOptionID == MOD_TAB + PAGE_LOOKS;
        const bool bHud = (int32)tSelection.m_eOptionID == MOD_TAB + PAGE_HUD;
        sText = d3_mods_reverted() == 1 ? "The game didn't start with your last changes, so they were undone. They're kept in mods-failed.txt."
              : d3_mods_reverted() == 2 ? "The game didn't start with your settings, so the defaults are used. Yours are in mods-failed.txt."
              : bHud                    ? "Buff timers, status line, button prompts, fonts and inventory rows."
              : !bLooks                 ? "The mods' settings, kept in mods.txt in your save folder."
              : d3_renderer_filters && d3_renderer_filters()
                  ? "Colour looks and effects over the 3D picture, changed while you play. The HUD, menus and text are left alone."
                  : "The Darkening of Tristram look. The other looks and effects need the Metal or Vulkan renderer.";
        return sText;
    }
    return StringListFetch(tSelection.m_sToolTip);
}

// OnAccept' switch in UIConsoleOptionsDataSource.cpp only knows the game's own menus: send
// accepts on our lists here. OnAccept takes a mutable Selection, the caller's is const.
extern "C" void D3ModOptionsAcceptMenu(const Selection & tSelection)
{
    ConsoleOptionsListDataSource & tListData = GetListDataSource();
    const int32 nPage = sMenuPage(tListData.m_eCurrentMenu);
    if (nPage == PAGE_MODS)
    {
        D3ModOptionsOpenTab(tListData, tSelection.m_eOptionID);
        // The game's tab handler resets the list after switching; ours must too, or the
        // listbox keeps TEXT item templates and looks up a selector control that isn't there.
        sShowList(tListData, 0, true);
    }
    else if (nPage >= 0)
    {
        D3ModOptionsAccept(tSelection);
    }
}

// OnBack closes the Options screen from the game's first list; do the same from the Mods list.
extern "C" bool D3ModOptionsIsModsRoot()
{
    return sMenuPage(GetListDataSource().m_eCurrentMenu) == PAGE_MODS;
}

// The Options screen's title is a static text control in its UI definition. Show "Mods" while
// our lists are up and put the game's own title back when Options opens in its normal state.
static void sSetModsTitle(bool bMods)
{
    UIID idTitle = UIIDCreate("Root.NormalLayer.ConsoleOptions_main.LayoutRoot.unnamed10");
    if (!UI_TestID(idTitle))
    {
        return;
    }
    UIText & tText = UI_GetTextFromID(idTitle);
    static CRefString s_sOriginalTitle;
    static bool s_bSavedTitle;
    if (!s_bSavedTitle)
    {
        CRefString sCurrent = tText.GetText().GetText();
        s_sOriginalTitle = sCurrent;
        s_bSavedTitle = true;
    }
    tText.SetText(bMods ? "Mods" : s_sOriginalTitle, FALSE);
}

// The Mods entries on the main and pause menus open the game's Options screen, then this
// pending flag puts its list straight on the Mods pages (menu 1 is OPTIONS_SCREEN). It is a
// countdown of frames, so a request whose screen never opens cannot hijack a later Options.
static int32 sgnOpenModsPending;
enum { MODS_OPEN_FRAMES = 120 };  // ~1.6 s at 75 fps: enough for the screen transition

extern "C" void D3ModOpenModsMenu(int nControllerIndex, int fromPause)
{
    sgnOpenModsPending = MODS_OPEN_FRAMES;
    if (fromPause)
    {
        ::Console::Screens::OpenNextScreen(nControllerIndex, TRUE);
    }
    else
    {
        ::Console::Screens::OpenToScreen(::Console::Screens::OPTIONS_SCREEN_SET, 1, nControllerIndex, FALSE);
    }
}

// Called by OpenForController, after SetToSubmenuSelector, from a patched hook in
// UIConsoleOptions.cpp: replace the first list with the Mods categories.
extern "C" void D3ModOptionsOpenPending(ConsoleOptionsListDataSource & tListData)
{
    if (!sgnOpenModsPending)
    {
        sSetModsTitle(false);  // a normal Options open: restore its own title
        return;
    }
    sgnOpenModsPending = 0;
    sgnModsIndex = -1;
    sOpen(tListData, PAGE_MODS);
    sSetModsTitle(true);
}

// Options was already open when the entry was pressed, so the hook above will not run.
extern "C" void D3ModOptionsCancelPending()
{
    sgnOpenModsPending = 0;
}

// Once a frame (D3ModMenuUpdate): expire a request whose screen never opened.
extern "C" void D3ModOptionsPendingExpire()
{
    if (sgnOpenModsPending > 0)
    {
        sgnOpenModsPending--;
    }
}

}  // namespace Console
}  // namespace UIOptions

// Each input update (InputNX64.cpp's patch): once a key was chosen on "Mods: Keyboard and
// mouse", or the choosing stopped, its rows show it.
void D3ModOptionsKeysPoll()
{
    static unsigned s_nSeen;
    const unsigned nChanges = d3_keys_changes();
    if (nChanges == s_nSeen)
    {
        return;
    }
    s_nSeen = nChanges;
    UIOptions::Console::sKeysRefresh();
}
