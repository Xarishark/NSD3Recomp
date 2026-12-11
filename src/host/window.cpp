// The host window and input, on SDL.
//
// Keyboard: W A S D left stick, I J K L right stick, arrow keys d-pad,
//   Space or Return = A, Escape = B, Q = Y, E = X, Tab = Plus, Backspace = Minus,
//   1 = L, 2 = R, 3 = ZL, 4 = ZR, by default: Options, "Mods: Keyboard and mouse" changes
//   them (src/host/keys.cpp).
//   F1, F2 and F3 are the Cheats mod's hotkeys (d3_hotkeys_take).
// Mouse: queued for the Mouse mod (d3_mouse_take), which hands it to the game.
// Game controllers map by position: the right-hand face button is always the
// Switch's A, whatever letter is printed on it. Running from the PS4's data, the menu buttons
// are the PS4's (d3_set_ps4_data): Options (Xbox Menu) is the pause menu, the Switch's minus,
// and the touch pad or Share (Xbox View) the inventory, the Switch's plus.
// Up to four players: the keyboard and the first game controller are player 1, and each
// further controller is the next player, for local co-op and local PvP. A controller keeps
// its player until it is unplugged; a new one takes the first free player.
// Full screen: the window opens full screen (macOS's own, in a Space of its own) unless
// D3_WINDOWED=1 is set or it was left windowed last time. Cmd+F or F11 switches between
// full screen and a window, and so does Options > Video's "Windowed" row (setting windowed);
// the choice is kept in mods.txt and <save folder>/window.txt. On Windows, a
// full-screen window resized from outside is put back to cover its display.
// D3_EXTRA_PADS=<n> also shows players 2 to n+1 as connected controllers that press nothing,
// so a game with more local heroes (D3_PLAYERS) can be tried with one controller.
#include "window.h"
#include "overlay.h"
#include "keys.h"
#include "compat/d3_mod_settings.h"

#include <SDL.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#ifdef D3_IOS
extern "C" void d3_ios_attach_window(SDL_Window * window);
#endif

#include <ctype.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <string>
#include <vector>

extern "C" const char * d3_save_dir(void);  // src/nn/fs/fs.cpp

extern "C" __attribute__((weak)) void d3_present_size(int * width, int * height);  // the renderer's

// Where a picture of one size goes in a window of another: as large as fits with its shape
// kept, in the middle (letterboxed or pillarboxed). A picture of no size fills the window.
extern "C" void d3_fit_picture(int pictureWidth, int pictureHeight, int width, int height, int * x, int * y, int * w, int * h)
{
    *x = 0;
    *y = 0;
    *w = width;
    *h = height;
    if (pictureWidth <= 0 || pictureHeight <= 0 || width <= 0 || height <= 0)
    {
        return;
    }
    if (static_cast<long long>(width) * pictureHeight > static_cast<long long>(height) * pictureWidth)
    {
        *w = static_cast<int>((static_cast<long long>(height) * pictureWidth + pictureHeight / 2) / pictureHeight);
        *x = (width - *w) / 2;
    }
    else
    {
        *h = static_cast<int>((static_cast<long long>(width) * pictureHeight + pictureWidth / 2) / pictureWidth);
        *y = (height - *h) / 2;
    }
}

namespace {

SDL_Window * g_window;
SDL_MetalView g_metalView;
const int kPlayers = 4;
SDL_GameController * g_controllers[kPlayers];  // by player
SDL_GameController *& g_controller = g_controllers[0];
bool g_started;
bool g_quit;

pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
d3_pad_state g_state;
d3_pad_state g_others[kPlayers];  // players 2-4 (index 1-3), under g_lock
char g_padKeys[kPlayers][80];     // each player's controller, d3_input_player_key; under g_lock
int g_hotkeys;  // under g_lock
// d3_text_capture: typing goes to the game's text field, not the controller. Main thread.
bool g_typing;
std::vector<d3_text_event> g_typed;

// The editing key a key press is while typing, or -1.
int TypingKey(SDL_Scancode code)
{
    switch (code)
    {
    case SDL_SCANCODE_BACKSPACE: return D3_TEXT_BACKSPACE;
    case SDL_SCANCODE_DELETE: return D3_TEXT_DELETE;
    case SDL_SCANCODE_LEFT: return D3_TEXT_LEFT;
    case SDL_SCANCODE_RIGHT: return D3_TEXT_RIGHT;
    case SDL_SCANCODE_HOME: return D3_TEXT_HOME;
    case SDL_SCANCODE_END: return D3_TEXT_END;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER: return D3_TEXT_RETURN;
    case SDL_SCANCODE_ESCAPE: return D3_TEXT_ESCAPE;
    default: return -1;
    }
}

const int kMouseQueue = 256;
d3_mouse_event g_mouse[kMouseQueue];  // under g_lock
int g_mouseCount;

void QueueMouseAt(int type, int button, int wheel, float x, float y)
{
    d3_mouse_event e;
    e.type = type;
    e.button = button;
    e.wheel = wheel;
    e.x = x;
    e.y = y;
    pthread_mutex_lock(&g_lock);
    if (g_mouseCount == kMouseQueue)
    {
        memmove(g_mouse, g_mouse + 1, sizeof g_mouse[0] * (kMouseQueue - 1));
        g_mouseCount--;
    }
    g_mouse[g_mouseCount++] = e;
    pthread_mutex_unlock(&g_lock);
}

// A point in the window as a fraction of the game's picture, which the renderer shows as
// large as fits with its shape kept (d3_fit_picture): a point on a black bar is held to the
// picture's edge.
void QueueMouse(int type, int button, int wheel, int x, int y)
{
    if (getenv("D3_MOUSE_SCRIPT"))
    {
        return;  // a scripted run ignores the real pointer
    }
    int width = 1, height = 1;
    if (g_window)
    {
        SDL_GetWindowSize(g_window, &width, &height);
    }
    int pictureWidth = 0, pictureHeight = 0;
    if (d3_present_size)
    {
        d3_present_size(&pictureWidth, &pictureHeight);
    }
    int fx, fy, fw, fh;
    d3_fit_picture(pictureWidth, pictureHeight, width, height, &fx, &fy, &fw, &fh);
    float u = fw > 0 ? static_cast<float>(x - fx) / fw : 0, v = fh > 0 ? static_cast<float>(y - fy) / fh : 0;
    QueueMouseAt(type, button, wheel, u < 0 ? 0 : u > 1 ? 1 : u, v < 0 ? 0 : v > 1 ? 1 : v);
}

// Scripted mouse, for testing without a person: D3_MOUSE_SCRIPT="40:left:0.5,0.4
// 45:right:0.6,0.5@2 50:move:0.3,0.3" moves to the given fraction of the window at the
// given number of seconds after the window opened and, for left/right/middle, presses
// that button there and releases it a tenth of a second later ("@seconds" holds longer).
void ScriptedMouse()
{
    struct Step { double at; int type, button; float x, y; };
    static std::vector<Step> * steps;
    static size_t next;
    static Uint32 start = SDL_GetTicks();
    if (!steps)
    {
        steps = new std::vector<Step>;
        const char * script = getenv("D3_MOUSE_SCRIPT");
        for (const char * p = script ? script : ""; *p;)
        {
            double at = 0, hold = 0.1;
            char action[8] = {};
            float x = 0, y = 0;
            int used = 0, more = 0;
            if (sscanf(p, " %lf:%7[a-z]:%f,%f%n", &at, action, &x, &y, &used) != 4)
            {
                break;
            }
            p += used;
            if (sscanf(p, "@%lf%n", &hold, &more) == 1)
            {
                p += more;
            }
            int button = strcmp(action, "right") == 0 ? D3_MOUSE_RIGHT : strcmp(action, "middle") == 0 ? D3_MOUSE_MIDDLE : D3_MOUSE_LEFT;
            steps->push_back({at, D3_MOUSE_MOVE, 0, x, y});
            if (strcmp(action, "move") != 0)
            {
                steps->push_back({at, D3_MOUSE_DOWN, button, x, y});
                steps->push_back({at + hold, D3_MOUSE_UP, button, x, y});
            }
        }
        std::stable_sort(steps->begin(), steps->end(), [](const Step & a, const Step & b) { return a.at < b.at; });
    }
    double now = (SDL_GetTicks() - start) / 1000.0;
    for (; next < steps->size() && (*steps)[next].at <= now; next++)
    {
        const Step & s = (*steps)[next];
        QueueMouseAt(s.type, s.button, 0, s.x, s.y);
    }
}

// d3_pad_tap holds a pad button down until this tick (0 for none); d3_mouse_stick tilts
// the left stick (the Mouse mod walks this way).
Uint32 g_tapUntil[64];
int g_mouseStickX, g_mouseStickY;

int MouseButtonOf(Uint8 sdlButton)
{
    return sdlButton == SDL_BUTTON_RIGHT    ? D3_MOUSE_RIGHT
         : sdlButton == SDL_BUTTON_MIDDLE ? D3_MOUSE_MIDDLE
         : sdlButton == SDL_BUTTON_X1     ? D3_MOUSE_BACK
         : sdlButton == SDL_BUTTON_X2     ? D3_MOUSE_FORWARD
                                          : D3_MOUSE_LEFT;
}

// Keys held by D3_INPUT_FILE's "KEYDOWN name" lines (until "KEYUP name"), as if on the
// keyboard. Main thread.
Uint8 g_fileKeys[SDL_NUM_SCANCODES];
void OnKeyDown(SDL_Scancode key, Uint16 mod, bool repeat);

struct PadButton { SDL_GameControllerButton from; int button; };
// The face buttons, by where they sit (SDL is told to name them by position, Xbox style:
// A bottom, B right, X left, Y top). The Switch scheme presses the button in the same spot on
// a Switch pad: A (confirm) on the right, B on the bottom. The Xbox and PlayStation schemes
// swap the bottom and right ones, so the bottom button confirms; left and top stay the
// Switch's Y and X, so the skill buttons keep their places (d3_controller_scheme).
const PadButton kFaceSwitch[] = {
    {SDL_CONTROLLER_BUTTON_B, D3_PAD_A}, {SDL_CONTROLLER_BUTTON_A, D3_PAD_B},
    {SDL_CONTROLLER_BUTTON_Y, D3_PAD_X}, {SDL_CONTROLLER_BUTTON_X, D3_PAD_Y},
};
const PadButton kFaceBottomConfirms[] = {
    {SDL_CONTROLLER_BUTTON_A, D3_PAD_A}, {SDL_CONTROLLER_BUTTON_B, D3_PAD_B},
    {SDL_CONTROLLER_BUTTON_Y, D3_PAD_X}, {SDL_CONTROLLER_BUTTON_X, D3_PAD_Y},
};
int g_scheme = D3_SCHEME_SWITCH;
const char * g_schemeDefault = "switch";  // d3_controller_scheme_default
const PadButton kPad[] = {
    {SDL_CONTROLLER_BUTTON_LEFTSTICK, D3_PAD_STICK_L}, {SDL_CONTROLLER_BUTTON_RIGHTSTICK, D3_PAD_STICK_R},
    {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, D3_PAD_L}, {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, D3_PAD_R},
    {SDL_CONTROLLER_BUTTON_START, D3_PAD_PLUS}, {SDL_CONTROLLER_BUTTON_BACK, D3_PAD_MINUS},
    {SDL_CONTROLLER_BUTTON_DPAD_LEFT, D3_PAD_LEFT}, {SDL_CONTROLLER_BUTTON_DPAD_UP, D3_PAD_UP},
    {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, D3_PAD_RIGHT}, {SDL_CONTROLLER_BUTTON_DPAD_DOWN, D3_PAD_DOWN},
};

// d3_set_ps4_data: the PS4's menu buttons in place of kPad's Start and Back.
std::atomic<bool> g_ps4Data{false};

int Clamp(int value)
{
    return value > 32767 ? 32767 : value < -32767 ? -32767 : value;
}

// Scripted input, for testing without a person: D3_INPUT_SCRIPT="5:A 8.5:PLUS 12:B"
// presses each named button for a quarter of a second at the given number of seconds
// after the window opened. Names: A B X Y L R ZL ZR PLUS MINUS LEFT UP RIGHT DOWN L3 R3, and
// LSUP LSDOWN LSLEFT LSRIGHT to push the left stick. "@seconds" after a name holds it
// longer: "40:LSRIGHT@2"; RSUP RSDOWN RSLEFT RSRIGHT push the right stick. "*fraction" after
// a stick's name pushes it only part way: "40:RSRIGHT*0.2@6". F1-F9 press that
// hotkey once. Entries after a "|" are timed from when a hero is first in a
// game (d3_input_in_game) instead, as loading takes a varying time: "12:A 16:A | 3:LSUP@2".
int g_scriptStickX, g_scriptStickY, g_scriptRStickX, g_scriptRStickY;
std::atomic<Uint32> g_inGameTicks{0};

extern "C" void d3_capture_next(const char * path);   // the renderer: save the next frame shown

const struct { const char * name; int button; } kNames[] = {
    {"A", D3_PAD_A}, {"B", D3_PAD_B}, {"X", D3_PAD_X}, {"Y", D3_PAD_Y}, {"L", D3_PAD_L}, {"R", D3_PAD_R},
    {"ZL", D3_PAD_ZL}, {"ZR", D3_PAD_ZR}, {"PLUS", D3_PAD_PLUS}, {"MINUS", D3_PAD_MINUS},
    {"LEFT", D3_PAD_LEFT}, {"UP", D3_PAD_UP}, {"RIGHT", D3_PAD_RIGHT}, {"DOWN", D3_PAD_DOWN},
    {"L3", D3_PAD_STICK_L}, {"R3", D3_PAD_STICK_R}};

// Input from a file, for driving a running game by hand from a shell (two copies at once,
// say): D3_INPUT_FILE=/path/to/file presses the button named on each line added to the
// file, for a tenth of a second each, a quarter of a second apart, in order:
// `echo A >> /path/to/file`. Names as in D3_INPUT_SCRIPT ("L3+R3" presses both); a line SHOT saves the next
// frame shown as /path/to/file-<n>.png (on the Metal renderer).
uint64_t FileButtons()
{
    static const char * path = getenv("D3_INPUT_FILE");
    static long offset = 0;
    static Uint32 pressUntil = 0, releaseUntil = 0;
    static uint64_t pressed = 0;
    if (!path)
    {
        return 0;
    }
    const Uint32 now = SDL_GetTicks();
    if (now < pressUntil)
    {
        return pressed;
    }
    if (now < releaseUntil)
    {
        return 0;
    }
    FILE * f = fopen(path, "rb");
    if (!f)
    {
        return 0;
    }
    char line[128];
    fseek(f, offset, SEEK_SET);
    if (fgets(line, sizeof(line), f) && strchr(line, '\n'))
    {
        offset = ftell(f);
        line[strcspn(line, "\r\n")] = '\0';
        // While a text field has the keyboard: "TYPE text" types it, "KEY name" presses
        // BACKSPACE, DELETE, LEFT, RIGHT, HOME, END, RETURN or ESCAPE.
        if (g_typing && strncmp(line, "TYPE ", 5) == 0)
        {
            d3_text_event t = {};
            t.key = D3_TEXT_CHARACTERS;
            strncpy(t.utf8, line + 5, sizeof(t.utf8) - 1);
            g_typed.push_back(t);
        }
        if (g_typing && strncmp(line, "KEY ", 4) == 0)
        {
            static const char * const kTypingKeys[] = {"", "BACKSPACE", "DELETE", "LEFT", "RIGHT", "HOME", "END", "RETURN", "ESCAPE"};
            for (int k = D3_TEXT_BACKSPACE; k <= D3_TEXT_ESCAPE; k++)
            {
                if (strcmp(line + 4, kTypingKeys[k]) == 0)
                {
                    d3_text_event t = {};
                    t.key = k;
                    g_typed.push_back(t);
                }
            }
        }
        // "KEYDOWN name" and "KEYUP name": a keyboard key by SDL's name ("KEYDOWN Left Shift").
        const bool keyDown = strncmp(line, "KEYDOWN ", 8) == 0, keyUp = strncmp(line, "KEYUP ", 6) == 0;
        if (keyDown || keyUp)
        {
            SDL_Scancode key = SDL_GetScancodeFromName(line + (keyDown ? 8 : 6));
            if (key != SDL_SCANCODE_UNKNOWN)
            {
                if (keyDown && !g_fileKeys[key] && !g_typing)
                {
                    OnKeyDown(key, 0, false);
                }
                g_fileKeys[key] = keyDown;
            }
        }
        line[strcspn(line, " ")] = '\0';
        if (strcmp(line, "SHOT") == 0)
        {
            static int shots = 0;
            static char shot[1100];
            snprintf(shot, sizeof shot, "%s-%d.png", path, ++shots);
            d3_capture_next(shot);
        }
        // Names joined by "+" are pressed together: "L3+R3".
        pressed = 0;
        for (char * name = line; name;)
        {
            char * next = strchr(name, '+');
            if (next)
            {
                *next++ = '\0';
            }
            for (const auto & n : kNames)
            {
                if (strcmp(n.name, name) == 0)
                {
                    pressed |= 1ull << n.button;
                }
            }
            name = next;
        }
        // F1 to F9: the hotkeys, as in D3_INPUT_SCRIPT.
        if (line[0] == 'F' && line[1] >= '1' && line[1] <= '9' && line[2] == 0)
        {
            static const int kFileKeys[] = {D3_HOTKEY_LEVEL_MAX, D3_HOTKEY_PARAGON, D3_HOTKEY_GOLD, D3_HOTKEY_CHASE_CAMERA,
                                            D3_HOTKEY_CAMERA, D3_HOTKEY_TARGET_NAME, D3_HOTKEY_STICK_VIEW, D3_HOTKEY_DESIGNER,
                                            D3_HOTKEY_FREECAM};
            pthread_mutex_lock(&g_lock);
            g_hotkeys |= kFileKeys[line[1] - '1'];
            pthread_mutex_unlock(&g_lock);
        }
        pressUntil = now + 100;
        releaseUntil = now + 350;
    }
    fclose(f);
    return 0;
}

uint64_t ScriptedButtons()
{
    static const char * script = getenv("D3_INPUT_SCRIPT");
    static Uint32 start = SDL_GetTicks();
    uint64_t buttons = FileButtons();
    if (!script)
    {
        return buttons;
    }
    double now = (SDL_GetTicks() - start) / 1000.0;
    g_scriptStickX = g_scriptStickY = g_scriptRStickX = g_scriptRStickY = 0;
    static bool fired[64];
    int entry = 0;
    for (const char * p = script; *p; entry++)
    {
        char name[8] = {};
        double at = 0;
        int used = 0;
        while (*p == ' ')
        {
            p++;
        }
        if (*p == '|')
        {
            const Uint32 inGame = g_inGameTicks.load();
            if (!inGame)
            {
                break;
            }
            now = (SDL_GetTicks() - inGame) / 1000.0;
            p++;
            entry--;
            continue;
        }
        if (sscanf(p, " %lf:%7[A-Z0-9]%n", &at, name, &used) != 2)
        {
            break;
        }
        p += used;
        double hold = 0.25, scale = 1.0;
        int more = 0;
        if (sscanf(p, "*%lf%n", &scale, &more) == 1)
        {
            p += more;
        }
        more = 0;
        if (sscanf(p, "@%lf%n", &hold, &more) == 1)
        {
            p += more;
        }
        const int full = static_cast<int>(32767 * (scale < 0 ? 0 : scale > 1 ? 1 : scale));
        if (name[0] == 'F' && name[1] >= '1' && name[1] <= '9' && name[2] == 0)
        {
            static const int kKeys[] = {D3_HOTKEY_LEVEL_MAX, D3_HOTKEY_PARAGON, D3_HOTKEY_GOLD, D3_HOTKEY_CHASE_CAMERA,
                                        D3_HOTKEY_CAMERA, D3_HOTKEY_TARGET_NAME, D3_HOTKEY_STICK_VIEW, D3_HOTKEY_DESIGNER,
                                        D3_HOTKEY_FREECAM};
            if (now >= at && entry < 64 && !fired[entry])
            {
                fired[entry] = true;
                pthread_mutex_lock(&g_lock);
                g_hotkeys |= kKeys[name[1] - '1'];
                pthread_mutex_unlock(&g_lock);
            }
            continue;
        }
        if (now >= at && now < at + hold)
        {
            g_scriptStickX += strcmp(name, "LSRIGHT") == 0 ? full : strcmp(name, "LSLEFT") == 0 ? -full : 0;
            g_scriptStickY += strcmp(name, "LSUP") == 0 ? full : strcmp(name, "LSDOWN") == 0 ? -full : 0;
            g_scriptRStickX += strcmp(name, "RSRIGHT") == 0 ? full : strcmp(name, "RSLEFT") == 0 ? -full : 0;
            g_scriptRStickY += strcmp(name, "RSUP") == 0 ? full : strcmp(name, "RSDOWN") == 0 ? -full : 0;
            for (const auto & n : kNames)
            {
                if (strcmp(n.name, name) == 0)
                {
                    buttons |= 1ull << n.button;
                }
            }
        }
    }
    return buttons;
}

// What tells a controller apart from others on later starts: its serial number where SDL
// reports one (a PlayStation pad's Bluetooth address, for example), else its kind (SDL's GUID:
// bus, maker and model), which two pads of the same model share.
void ControllerKey(SDL_GameController * c, char * out, size_t size)
{
    out[0] = 0;
    if (!c)
    {
        return;
    }
    SDL_Joystick * joystick = SDL_GameControllerGetJoystick(c);
#if SDL_VERSION_ATLEAST(2, 0, 14)
    const char * serial = SDL_GameControllerGetSerial(c);
    if (serial && *serial)
    {
        snprintf(out, size, "serial:%s", serial);
    }
#endif
    if (!out[0] && joystick)
    {
        char guid[33];
        SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(joystick), guid, sizeof guid);
        snprintf(out, size, "model:%s", guid);
    }
    // The key is one word in the save folder's profiles.txt.
    for (char * p = out; *p; p++)
    {
        if (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
        {
            *p = '_';
        }
    }
}

// Copies each player's controller key for d3_input_player_key.
void NoteControllerKeys()
{
    char keys[kPlayers][sizeof g_padKeys[0]];
    for (int p = 0; p < kPlayers; p++)
    {
        ControllerKey(g_controllers[p], keys[p], sizeof keys[p]);
    }
    pthread_mutex_lock(&g_lock);
    memcpy(g_padKeys, keys, sizeof g_padKeys);
    pthread_mutex_unlock(&g_lock);
}

// Gives each free player a controller that is attached and not yet anyone's.
void OpenControllers()
{
    for (int i = 0; i < SDL_NumJoysticks(); i++)
    {
        if (!SDL_IsGameController(i))
        {
            continue;
        }
        SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
        bool taken = false;
        for (SDL_GameController * c : g_controllers)
        {
            taken = taken || (c && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c)) == id);
        }
        for (int p = 0; !taken && p < kPlayers; p++)
        {
            if (!g_controllers[p])
            {
                g_controllers[p] = SDL_GameControllerOpen(i);
                taken = true;
                fprintf(stderr, "controller: player %d: %s\n", p + 1,
                        g_controllers[p] ? SDL_GameControllerName(g_controllers[p]) : SDL_GetError());
                // How SDL reads it, to fix a pad whose buttons come out wrong (SDL_GAMECONTROLLERCONFIG
                // takes a corrected line; in d3.cfg on Android). #41: a pad's R2 did nothing.
                if (g_controllers[p])
                {
                    SDL_Joystick * j = SDL_GameControllerGetJoystick(g_controllers[p]);
                    char * mapping = SDL_GameControllerMapping(g_controllers[p]);
                    fprintf(stderr, "controller: player %d has %d axes, %d buttons, %d hats; mapping %s\n", p + 1,
                            SDL_JoystickNumAxes(j), SDL_JoystickNumButtons(j), SDL_JoystickNumHats(j),
                            mapping ? mapping : "none");
                    SDL_free(mapping);
                }
            }
        }
    }
    NoteControllerKeys();
}

// A controller stick through the Mods settings "Stick dead zone" (stick_dead, a fraction of
// full tilt that counts as none, the rest stretched to fill) and "Stick sensitivity"
// (stick_sens, the tilt multiplied, at most full). With neither set it is as SDL reports it.
void TuneStick(int & x, int & y)
{
    const float dead = d3_mod_float("stick_dead", 0.0f), sens = d3_mod_float("stick_sens", 1.0f);
    if (dead <= 0.0f && sens == 1.0f)
    {
        return;
    }
    const float fx = x / 32767.0f, fy = y / 32767.0f, len = sqrtf(fx * fx + fy * fy);
    if (len <= dead || len <= 0.0f)
    {
        x = y = 0;
        return;
    }
    const float d = dead > 0.0f && dead < 0.95f ? dead : 0.0f;
    const float tilt = fminf((len - d) / (1.0f - d) * (sens > 0.0f ? sens : 1.0f), 1.0f);
    x = static_cast<int>(fx / len * tilt * 32767.0f);
    y = static_cast<int>(fy / len * tilt * 32767.0f);
}

// A controller's buttons and sticks, added to what s already holds.
void AddController(SDL_GameController * c, d3_pad_state & s)
{
    for (const PadButton & b : g_scheme == D3_SCHEME_SWITCH ? kFaceSwitch : kFaceBottomConfirms)
    {
        if (SDL_GameControllerGetButton(c, b.from))
        {
            s.buttons |= 1ull << b.button;
        }
    }
    const bool ps4 = g_ps4Data.load(std::memory_order_relaxed);
    for (const PadButton & b : kPad)
    {
        if (SDL_GameControllerGetButton(c, b.from))
        {
            int button = b.button;
            if (ps4 && b.from == SDL_CONTROLLER_BUTTON_START)
            {
                button = D3_PAD_MINUS;
            }
            else if (ps4 && b.from == SDL_CONTROLLER_BUTTON_BACK)
            {
                button = D3_PAD_PLUS;
            }
            s.buttons |= 1ull << button;
        }
    }
#if SDL_VERSION_ATLEAST(2, 0, 14)
    if (ps4 && SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_TOUCHPAD))
    {
        s.buttons |= 1ull << D3_PAD_PLUS;
    }
#endif
    if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 8000)
    {
        s.buttons |= 1ull << D3_PAD_ZL;
    }
    if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 8000)
    {
        s.buttons |= 1ull << D3_PAD_ZR;
    }
    // SDL's Y axes point down; the Switch's point up.
    int lx = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX), ly = -SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
    int rx = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_RIGHTX), ry = -SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_RIGHTY);
    TuneStick(lx, ly);
    TuneStick(rx, ry);
    s.leftX = Clamp(s.leftX + lx);
    s.leftY = Clamp(s.leftY + ly);
    s.rightX = Clamp(s.rightX + rx);
    s.rightY = Clamp(s.rightY + ry);
}

void Sample()
{
    d3_pad_state s;
    memset(&s, 0, sizeof s);
    s.connected = 1;

    // While typing the keyboard is not a controller, and after typing it stays quiet until
    // every key is up, so the Return that closed the field is not also an A press.
    static bool waitForRelease;
    int keyCount = 0;
    const Uint8 * sdlKeys = SDL_GetKeyboardState(&keyCount);
    static Uint8 keys[SDL_NUM_SCANCODES];
    for (int k = 0; k < SDL_NUM_SCANCODES; k++)
    {
        keys[k] = (k < keyCount && sdlKeys[k]) || g_fileKeys[k];
    }
    // Choosing a key on the Options page is like typing: the key chosen doesn't also play.
    // The overlay menu (src/host/overlay.cpp) takes the keys while it is open, and after it
    // closes they wait to be let go, so the Escape that closed it does not also play.
    if (g_typing || KeysChoosing() || d3_overlay_is_open())
    {
        waitForRelease = true;
    }
    else if (waitForRelease)
    {
        waitForRelease = std::find(keys, keys + SDL_NUM_SCANCODES, 1) != keys + SDL_NUM_SCANCODES;
    }
    if (!waitForRelease)
    {
        KeysSample(keys, s);
    }

    bool padUsed = false;
    d3_pad_state c;
    memset(&c, 0, sizeof c);
    if (g_controller)
    {
        AddController(g_controller, c);
        padUsed = c.buttons || abs(c.leftX) > 12000 || abs(c.leftY) > 12000 || abs(c.rightX) > 12000 || abs(c.rightY) > 12000;
        s.buttons |= c.buttons;
        s.leftX = Clamp(s.leftX + c.leftX);
        s.leftY = Clamp(s.leftY + c.leftY);
        s.rightX = Clamp(s.rightX + c.rightX);
        s.rightY = Clamp(s.rightY + c.rightY);
    }
    // The on-screen controls (src/host/touch.cpp): hidden once a controller is used, shown
    // again when the screen is touched or no controller is left.
    d3_touch_pad(g_controller != nullptr, padUsed);
    d3_touch_add(&s);

    static int extra = -1;
    if (extra < 0)
    {
        const char * e = getenv("D3_EXTRA_PADS");
        extra = e ? std::min(std::max(atoi(e), 0), kPlayers - 1) : 0;
    }
    d3_pad_state others[kPlayers];
    memset(others, 0, sizeof others);
    for (int p = 1; p < kPlayers; p++)
    {
        others[p].connected = g_controllers[p] != nullptr || p <= extra;
        if (g_controllers[p])
        {
            AddController(g_controllers[p], others[p]);
        }
    }

    const uint64_t scripted = ScriptedButtons();
    s.buttons |= scripted;
    ScriptedMouse();

    // The overlay menu: the two middle buttons together (Back + Start, View + Menu, Minus +
    // Plus; with the PS4's data the touchpad + Options) open or close it. While it is open it
    // has player one's controller and the game gets an idle one; after it closes the
    // controller's buttons wait to be let go, so the B that closed it does not also play.
    // D3_INPUT_SCRIPT's and the buttons file's presses count as the controller's, for tests.
    {
        static bool s_chord, s_release;
        const uint64_t middle = (1ull << D3_PAD_MINUS) | (1ull << D3_PAD_PLUS);
        const uint64_t pad = c.buttons | scripted;
        const bool both = (pad & middle) == middle;
        if (both && !s_chord)
        {
            d3_overlay_toggle();
        }
        s_chord = both;
        d3_overlay_pad(both ? 0 : pad, c.leftX, c.leftY, c.rightX, c.rightY);
        if (d3_overlay_is_open() || both)
        {
            s_release = true;
        }
        else if (s_release && !pad)
        {
            s_release = false;
        }
        if (s_release)
        {
            s.buttons = 0;
            s.leftX = s.leftY = s.rightX = s.rightY = 0;
        }
    }
    pthread_mutex_lock(&g_lock);
    for (int b = 0; b < 64; b++)
    {
        // Held until its time is up (SDL_TICKS_PASSED(now, until) is "until has come"; #91).
        if (g_tapUntil[b] && !SDL_TICKS_PASSED(SDL_GetTicks(), g_tapUntil[b]))
        {
            s.buttons |= 1ull << b;
        }
    }
    s.leftX = Clamp(s.leftX + g_mouseStickX);
    s.leftY = Clamp(s.leftY + g_mouseStickY);
    pthread_mutex_unlock(&g_lock);
    s.leftX = Clamp(s.leftX + g_scriptStickX);
    s.leftY = Clamp(s.leftY + g_scriptStickY);
    s.rightX = Clamp(s.rightX + g_scriptRStickX);
    s.rightY = Clamp(s.rightY + g_scriptRStickY);

    // Both sticks pressed in together (L3 + R3) is F8 for a controller: the Mods menu. The
    // game does not see the two presses while they are held together.
    {
        static bool s_chord;
        const uint64_t sticks = (1ull << D3_PAD_STICK_L) | (1ull << D3_PAD_STICK_R);
        const bool both = (s.buttons & sticks) == sticks;
        if (both && !s_chord)
        {
            pthread_mutex_lock(&g_lock);
            g_hotkeys |= D3_HOTKEY_DESIGNER;
            pthread_mutex_unlock(&g_lock);
        }
        s_chord = both;
        if (both)
        {
            s.buttons &= ~sticks;
        }
    }

    pthread_mutex_lock(&g_lock);
    bool changed = s.buttons != g_state.buttons;
    g_state = s;
    memcpy(g_others, others, sizeof g_others);
    pthread_mutex_unlock(&g_lock);

    // D3_INPUT_TRACE prints the buttons whenever they change, to check a mapping.
    static int trace = -1;
    if (trace < 0)
    {
        trace = getenv("D3_INPUT_TRACE") != nullptr;
    }
    if (trace && changed)
    {
        fprintf(stderr, "input: buttons %04llx  controller %s\n", static_cast<unsigned long long>(s.buttons),
                g_controller ? SDL_GameControllerName(g_controller) : "none (keyboard only)");
    }
}

}  // namespace

namespace {

std::string WindowFile()
{
    return std::string(d3_save_dir()) + "/window.txt";
}

// The controller scheme: D3_CONTROLLER_SCHEME, else the first word of controller.txt in the
// save folder, else the build's (the Controller Icons mod's setting; the Switch's without
// it). "auto" is the kind of the first controller attached when the game starts (Switch,
// PlayStation, or Xbox for anything else). With none attached yet, it is the controller
// RecompLauncher reports (RECOMPLAUNCHER_PAD: xbox or playstation), else the Switch's.
void SchemeWord(char (&word)[32])
{
    snprintf(word, sizeof word, "%s", g_schemeDefault);
    if (const char * env = getenv("D3_CONTROLLER_SCHEME"))
    {
        snprintf(word, sizeof word, "%s", env);
    }
    else if (FILE * f = fopen((std::string(d3_save_dir()) + "/controller.txt").c_str(), "rb"))
    {
        char file[32];
        if (fscanf(f, "%31s", file) == 1)
        {
            snprintf(word, sizeof word, "%s", file);
        }
        fclose(f);
    }
    for (char * c = word; *c; c++)
    {
        *c = (char)tolower((unsigned char)*c);
    }
}

// Auto picks by the first controller, but SDL reports some only a moment after it starts: on
// Windows, a PlayStation or Xbox pad it finds through raw input, Windows.Gaming.Input or
// HIDAPI. With none yet, the scheme fell back to the Switch's, whose confirm is the right
// button, so cross and circle (A and B) were swapped for the whole run (issue #61). Wait up to
// a second for one. Not with RecompLauncher's report of the pad, nor on phones and tablets.
void WaitForController()
{
#if !defined(__ANDROID__) && !TARGET_OS_IPHONE
    char word[32];
    SchemeWord(word);
    const bool known = strcmp(word, "switch") == 0 || strcmp(word, "xbox") == 0 || strcmp(word, "playstation") == 0 ||
                       strcmp(word, "ps") == 0 || strcmp(word, "ps4") == 0;
    if (g_controller || known || getenv("RECOMPLAUNCHER_PAD"))
    {
        return;
    }
    const Uint32 start = SDL_GetTicks();
    while (!g_controller && SDL_GetTicks() - start < 1000)
    {
        SDL_Delay(20);
        SDL_PumpEvents();  // updates SDL's list of controllers; the events stay queued
        OpenControllers();
    }
    if (g_controller)
    {
        fprintf(stderr, "controller: found after %u ms\n", (unsigned)(SDL_GetTicks() - start));
    }
#endif
}

int PickScheme()
{
    char word[32];
    SchemeWord(word);
    if (strcmp(word, "switch") == 0)
    {
        return D3_SCHEME_SWITCH;
    }
    if (strcmp(word, "xbox") == 0)
    {
        return D3_SCHEME_XBOX;
    }
    if (strcmp(word, "playstation") == 0 || strcmp(word, "ps") == 0 || strcmp(word, "ps4") == 0)
    {
        return D3_SCHEME_PLAYSTATION;
    }
    if (strcmp(word, "auto") != 0)
    {
        fprintf(stderr, "controller: unknown scheme '%s' (switch, xbox, playstation, auto); auto\n", word);
    }
    if (!g_controller)
    {
        const char * pad = getenv("RECOMPLAUNCHER_PAD");
        if (pad && strcmp(pad, "playstation") == 0)
        {
            return D3_SCHEME_PLAYSTATION;
        }
        if (pad && strcmp(pad, "xbox") == 0)
        {
            return D3_SCHEME_XBOX;
        }
        return D3_SCHEME_SWITCH;
    }
    switch (SDL_GameControllerGetType(g_controller))
    {
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO:
#if SDL_VERSION_ATLEAST(2, 24, 0)
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
#endif
        return D3_SCHEME_SWITCH;
    case SDL_CONTROLLER_TYPE_PS3:
    case SDL_CONTROLLER_TYPE_PS4:
    case SDL_CONTROLLER_TYPE_PS5:
        return D3_SCHEME_PLAYSTATION;
    default:
        return D3_SCHEME_XBOX;
    }
}

// Full screen unless D3_WINDOWED is set, or the "windowed" setting (Options > Video) is on.
// Without the setting, window.txt (written by older builds' F11) decides, and a "windowed"
// there is carried into the setting so the Video row shows it. Started from
// RecompLauncher's Big Picture mode (RECOMPLAUNCHER_MODE=bigpicture), always full screen.
bool StartFullScreen()
{
    if (const char * env = getenv("D3_WINDOWED"))
    {
        return atoi(env) == 0;
    }
    if (const char * mode = getenv("RECOMPLAUNCHER_MODE"))
    {
        if (strcmp(mode, "bigpicture") == 0)
        {
            return true;
        }
    }
    if (*d3_mod_str("windowed"))
    {
        return !d3_mod_on("windowed");
    }
    bool full = true;
    if (FILE * f = fopen(WindowFile().c_str(), "rb"))
    {
        char word[32] = {};
        if (fscanf(f, "%31s", word) == 1)
        {
            full = strcmp(word, "windowed") != 0;
        }
        fclose(f);
    }
    if (!full)
    {
        d3_mod_set("windowed", "1");
    }
    return full;
}

// The "windowed" setting as last seen, -1 before the first look: only a change to it (the
// Video row, the F10 overlay, mods.txt edited by hand) moves the window, so D3_WINDOWED and
// Big Picture mode keep the start they chose until the row is changed.
int g_windowedSeen = -1;

void ToggleFullScreen()
{
    const bool full = (SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN_DESKTOP) == 0;
    if (SDL_SetWindowFullscreen(g_window, full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) != 0)
    {
        fprintf(stderr, "full screen: %s\n", SDL_GetError());
        return;
    }
    fprintf(stderr, "window: %s\n", full ? "full screen" : "windowed");
    if (FILE * f = fopen(WindowFile().c_str(), "wb"))
    {
        fprintf(f, "%s\n", full ? "fullscreen" : "windowed");
        fclose(f);
    }
    g_windowedSeen = full ? 0 : 1;
    d3_mod_set("windowed", full ? "0" : "1");
}

// Follows the "windowed" setting when it changes, once a frame (cheap: only on a new
// settings generation).
void FollowWindowedSetting()
{
#if TARGET_OS_IPHONE || defined(__ANDROID__)
    return;   // the whole screen, always
#endif
    static unsigned s_generation;
    static bool s_looked;
    const unsigned generation = d3_mod_generation();
    if (s_looked && generation == s_generation)
    {
        return;
    }
    s_looked = true;
    s_generation = generation;
    const int want = d3_mod_on("windowed") ? 1 : 0;
    if (g_windowedSeen < 0 || want == g_windowedSeen)
    {
        g_windowedSeen = want;
        return;
    }
    g_windowedSeen = want;
    const bool windowed = (SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN_DESKTOP) == 0;
    if (windowed != (want != 0))
    {
        ToggleFullScreen();
    }
}

#ifdef _WIN32
// Something outside the game (a window tool, a script) resized the full-screen window: it
// is put back to cover its display. Windows can otherwise leave a full-screen window at a
// size no swap chain can have, such as 1000x65535 (#15). At most once a second, so a tool
// that keeps resizing it cannot make the window flicker without end.
void KeepFullScreen()
{
    const Uint32 flags = SDL_GetWindowFlags(g_window);
    if ((flags & SDL_WINDOW_FULLSCREEN_DESKTOP) != SDL_WINDOW_FULLSCREEN_DESKTOP || (flags & SDL_WINDOW_MINIMIZED))
    {
        return;
    }
    SDL_Rect bounds;
    int w = 0, h = 0;
    const int display = SDL_GetWindowDisplayIndex(g_window);
    if (display < 0 || SDL_GetDisplayBounds(display, &bounds) != 0)
    {
        return;
    }
    SDL_GetWindowSize(g_window, &w, &h);
    if (w == bounds.w && h == bounds.h)
    {
        return;
    }
    static Uint32 s_lastTicks;
    const Uint32 now = SDL_GetTicks();
    if (s_lastTicks && now - s_lastTicks < 1000)
    {
        return;
    }
    s_lastTicks = now;
    fprintf(stderr, "window: resized to %dx%d while full screen; back to the display's %dx%d\n", w, h, bounds.w, bounds.h);
    // Setting full screen again does nothing while SDL thinks it is full screen, so out and
    // back in; the window's own size and place are kept for when it is next windowed.
    SDL_SetWindowFullscreen(g_window, 0);
    SDL_SetWindowFullscreen(g_window, SDL_WINDOW_FULLSCREEN_DESKTOP);
}
#endif

// The pointer, for the overlay menu while it is open (as a fraction of the window, which the
// menu fills); returns whether the menu took it.
bool OverlayMouseMove(int x, int y)
{
    if (!d3_overlay_is_open())
    {
        return false;
    }
    int width = 1, height = 1;
    if (g_window)
    {
        SDL_GetWindowSize(g_window, &width, &height);
    }
    return d3_overlay_mouse_move(static_cast<float>(x) / (width > 0 ? width : 1), static_cast<float>(y) / (height > 0 ? height : 1)) != 0;
}

// A key went down: choosing a key on the Options page, full screen, or a hotkey.
void OnKeyDown(SDL_Scancode key, Uint16 mod, bool repeat)
{
    if (!repeat && KeysPressed(key))
    {
        return;
    }
    if (!repeat && g_window &&
        (key == SDL_SCANCODE_F11 ||
         (key == SDL_SCANCODE_F && (mod & KMOD_GUI))))
    {
        ToggleFullScreen();
        return;
    }
    if (!repeat)
    {
        int hotkey = key == SDL_SCANCODE_F1   ? D3_HOTKEY_LEVEL_MAX
                  : key == SDL_SCANCODE_F2 ? D3_HOTKEY_PARAGON
                  : key == SDL_SCANCODE_F3 ? D3_HOTKEY_GOLD
                  : key == SDL_SCANCODE_F4 ? D3_HOTKEY_CHASE_CAMERA
                  : key == SDL_SCANCODE_F5 ? D3_HOTKEY_CAMERA
                  : key == SDL_SCANCODE_F6 ? D3_HOTKEY_TARGET_NAME
                  : key == SDL_SCANCODE_F7 ? D3_HOTKEY_STICK_VIEW
                  : key == SDL_SCANCODE_F8 ? D3_HOTKEY_DESIGNER
                  : key == SDL_SCANCODE_F9 ? D3_HOTKEY_FREECAM
                     : 0;
        if (hotkey)
        {
            pthread_mutex_lock(&g_lock);
            g_hotkeys |= hotkey;
            pthread_mutex_unlock(&g_lock);
        }
    }
}

}  // namespace

// The window carries a Vulkan surface where the Vulkan renderer is built (src/gfx/vulkan/; on
// macOS only with D3_MAC_VULKAN), a Metal view otherwise on macOS, and is plain elsewhere
// (src/gfx/headless/).
#if defined(D3_VULKAN)
#define D3_WINDOW_RENDERER SDL_WINDOW_VULKAN    // src/gfx/vulkan/
#elif defined(__APPLE__)
#define D3_WINDOW_RENDERER SDL_WINDOW_METAL
#else
#define D3_WINDOW_RENDERER 0
#endif

void d3_window_create(void)
{
    if (g_started || getenv("D3_HEADLESS"))
    {
        return;
    }
    // Nintendo pads' buttons named by position like every other pad's, not by their labels.
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0");
    // Sizes in real pixels on Windows. Without this, display scaling (150% on a 4K screen)
    // makes Windows report a smaller window, and the Vulkan picture made at that size was
    // shown unscaled in one corner of the screen with black around it. The hint is SDL 2.24's;
    // the Linux release builds against SDL 2.0.20's headers, which don't have it.
#if defined(_WIN32) && defined(SDL_HINT_WINDOWS_DPI_AWARENESS)
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
#endif
    // Touches drive the on-screen controls, not the mouse (src/host/touch.cpp).
    if (d3_touch_enabled())
    {
        SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0)
    {
        fprintf(stderr, "No window: %s\n", SDL_GetError());
        return;
    }
    g_started = true;
    // D3_WINDOW_HIDDEN=1 keeps the window off the screen (tests that drive the game with
    // D3_INPUT_FILE and read its screenshots).
    const bool hidden = getenv("D3_WINDOW_HIDDEN") && atoi(getenv("D3_WINDOW_HIDDEN")) != 0;
#if TARGET_OS_IPHONE
    // iOS: the whole screen, in landscape, at the display's own pixels; the home indicator
    // hides ("1"). Not "2", which also defers the system's edge gestures: iOS then holds back
    // touches near the screen's edges while it decides whether they are a swipe home, and the
    // on-screen d-pad along the bottom saw its finger lift up to a second late (held that
    // long, the game's menus stepped again).
    (void)hidden;
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, "1");
    g_window = SDL_CreateWindow("Diablo III", 0, 0, 0, 0,
                                SDL_WINDOW_FULLSCREEN | SDL_WINDOW_BORDERLESS | SDL_WINDOW_ALLOW_HIGHDPI | D3_WINDOW_RENDERER);
#else
    g_window = SDL_CreateWindow("Diablo III", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720,
                                SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | D3_WINDOW_RENDERER |
                                    (hidden ? SDL_WINDOW_HIDDEN : StartFullScreen() ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
#endif
    if (!g_window)
    {
        fprintf(stderr, "No window: %s\n", SDL_GetError());
    }
#if defined(__APPLE__) && !defined(D3_VULKAN)
    else
    {
#ifdef D3_IOS
        d3_ios_attach_window(g_window);   // src/host/ios.mm: into the app's UIScene
#endif
        g_metalView = SDL_Metal_CreateView(g_window);
    }
#endif
    OpenControllers();
    WaitForController();
    g_scheme = PickScheme();
    {
        static const char * const kNames[] = {"Switch", "Xbox", "PlayStation"};
        fprintf(stderr, "controller: %s buttons (%s)\n", kNames[g_scheme],
                g_controller ? SDL_GameControllerName(g_controller) : "no controller");
    }
    if (getenv("D3_INPUT_TRACE"))
    {
        fprintf(stderr, "input: window %s, controller %s\n", g_window ? "open" : "not open",
                g_controller ? SDL_GameControllerName(g_controller) : "none (keyboard only)");
    }
}

void * d3_window_sdl(void)
{
    return g_window;
}

int d3_window_minimized(void)
{
    return g_window && (SDL_GetWindowFlags(g_window) & SDL_WINDOW_MINIMIZED) ? 1 : 0;
}

int d3_window_refresh(void)
{
    SDL_DisplayMode mode;
    const int display = g_window ? SDL_GetWindowDisplayIndex(g_window) : -1;
    return display >= 0 && SDL_GetCurrentDisplayMode(display, &mode) == 0 ? mode.refresh_rate : 0;
}

void * d3_window_metal_layer(void)
{
    return g_metalView ? SDL_Metal_GetLayer(g_metalView) : nullptr;
}

int d3_window_pump(void)
{
    if (!g_started)
    {
        return 0;
    }
    if (g_window)
    {
        FollowWindowedSetting();
    }
    SDL_Event e;
    while (SDL_PollEvent(&e))
    {
        switch (e.type)
        {
        case SDL_QUIT:
            g_quit = true;
            break;
        // D3_INPUT_TRACE: the controllers' own buttons and axes as SDL gets them, before any
        // mapping, to see what a button the game misses sends.
        case SDL_JOYBUTTONDOWN:
            if (getenv("D3_INPUT_TRACE"))
            {
                fprintf(stderr, "input: joystick %d button %d down\n", static_cast<int>(e.jbutton.which), e.jbutton.button);
            }
            break;
        case SDL_JOYHATMOTION:
            if (getenv("D3_INPUT_TRACE"))
            {
                fprintf(stderr, "input: joystick %d hat %d = %d\n", static_cast<int>(e.jhat.which), e.jhat.hat, e.jhat.value);
            }
            break;
        case SDL_JOYAXISMOTION:
            if (getenv("D3_INPUT_TRACE"))
            {
                // Only crossing half tilt either way, so a stick at rest doesn't fill the log.
                static int s_half[8][16];
                const int half = e.jaxis.value > 16000 ? 1 : e.jaxis.value < -16000 ? -1 : 0;
                int & was = s_half[e.jaxis.which & 7][e.jaxis.axis & 15];
                if (half != was)
                {
                    was = half;
                    fprintf(stderr, "input: joystick %d axis %d = %d\n", static_cast<int>(e.jaxis.which), e.jaxis.axis, e.jaxis.value);
                }
            }
            break;
        case SDL_KEYDOWN:
            // F10 opens or closes the overlay menu, which has the keyboard while it is open
            // (F11, full screen, still works).
            if (!e.key.repeat && e.key.keysym.scancode == SDL_SCANCODE_F10)
            {
                d3_overlay_toggle();
                break;
            }
            if (e.key.keysym.scancode != SDL_SCANCODE_F11 && d3_overlay_key(e.key.keysym.scancode, 1, e.key.keysym.mod))
            {
                break;
            }
            if (g_typing)
            {
                int key = TypingKey(e.key.keysym.scancode);
                if (key >= 0)
                {
                    d3_text_event t = {};
                    t.key = key;
                    g_typed.push_back(t);
                    break;
                }
            }
            OnKeyDown(e.key.keysym.scancode, e.key.keysym.mod, e.key.repeat != 0);
            break;
        case SDL_KEYUP:
            d3_overlay_key(e.key.keysym.scancode, 0, e.key.keysym.mod);
            break;
        case SDL_TEXTINPUT:
            if (d3_overlay_text(e.text.text))
            {
                break;
            }
            if (g_typing)
            {
                d3_text_event t = {};
                t.key = D3_TEXT_CHARACTERS;
                strncpy(t.utf8, e.text.text, sizeof(t.utf8) - 1);
                g_typed.push_back(t);
            }
            break;
        case SDL_FINGERDOWN:
        case SDL_FINGERMOTION:
        case SDL_FINGERUP:
            d3_touch_finger(static_cast<int>(e.type), static_cast<long long>(e.tfinger.fingerId), e.tfinger.x, e.tfinger.y);
            break;
        case SDL_MOUSEMOTION:
            if (OverlayMouseMove(e.motion.x, e.motion.y))
            {
                break;
            }
            QueueMouse(D3_MOUSE_MOVE, 0, 0, e.motion.x, e.motion.y);
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            if (d3_overlay_is_open())
            {
                OverlayMouseMove(e.button.x, e.button.y);
                d3_overlay_mouse_button(e.button.button == SDL_BUTTON_RIGHT    ? D3_OVERLAY_MOUSE_RIGHT
                                        : e.button.button == SDL_BUTTON_MIDDLE ? D3_OVERLAY_MOUSE_MIDDLE
                                                                               : D3_OVERLAY_MOUSE_LEFT,
                                        e.type == SDL_MOUSEBUTTONDOWN);
                break;
            }
            if (e.button.button == SDL_BUTTON_LEFT || e.button.button == SDL_BUTTON_RIGHT || e.button.button == SDL_BUTTON_MIDDLE ||
                e.button.button == SDL_BUTTON_X1 || e.button.button == SDL_BUTTON_X2)
            {
                QueueMouse(e.type == SDL_MOUSEBUTTONDOWN ? D3_MOUSE_DOWN : D3_MOUSE_UP, MouseButtonOf(e.button.button), 0,
                           e.button.x, e.button.y);
            }
            break;
        case SDL_MOUSEWHEEL:
            if (d3_overlay_mouse_wheel(static_cast<float>(e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.x : e.wheel.x),
                                       static_cast<float>(e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y)))
            {
                break;
            }
            if (e.wheel.y)
            {
                int x = 0, y = 0;
                SDL_GetMouseState(&x, &y);
                QueueMouse(D3_MOUSE_WHEEL, 0, e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y, x, y);
            }
            break;
        case SDL_WINDOWEVENT:
#ifdef _WIN32
            // Only on Windows: a full-screen window on a Mac with a notch is smaller than its
            // display, and macOS keeps its own full-screen windows' size.
            if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED && g_window)
            {
                KeepFullScreen();
            }
#endif
            // Switching away with a mouse button held: its release may never come, so let go
            // of every button, or the Mouse mod keeps holding what it presses (#91).
            if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
            {
                int x = 0, y = 0;
                SDL_GetMouseState(&x, &y);
                for (int b = D3_MOUSE_LEFT; b <= D3_MOUSE_FORWARD; b++)
                {
                    QueueMouse(D3_MOUSE_UP, b, 0, x, y);
                }
            }
            break;
        case SDL_CONTROLLERDEVICEADDED:
            OpenControllers();
            break;
        case SDL_CONTROLLERDEVICEREMOVED:
            for (SDL_GameController *& c : g_controllers)
            {
                if (c && e.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c)))
                {
                    SDL_GameControllerClose(c);
                    c = nullptr;
                }
            }
            OpenControllers();
            break;
        }
    }
    Sample();
    return g_quit;
}

void d3_pad_tap(int button, int milliseconds)
{
    if (button < 0 || button >= 64)
    {
        return;
    }
    pthread_mutex_lock(&g_lock);
    g_tapUntil[button] = SDL_GetTicks() + static_cast<Uint32>(milliseconds) | 1;
    pthread_mutex_unlock(&g_lock);
}

void d3_mouse_stick(int x, int y)
{
    pthread_mutex_lock(&g_lock);
    g_mouseStickX = x;
    g_mouseStickY = y;
    pthread_mutex_unlock(&g_lock);
}

void d3_input_in_game(void)
{
    Uint32 none = 0;
    g_inGameTicks.compare_exchange_strong(none, SDL_GetTicks() | 1);
}

int d3_mouse_take(struct d3_mouse_event * out, int max)
{
    pthread_mutex_lock(&g_lock);
    int count = g_mouseCount < max ? g_mouseCount : max;
    memcpy(out, g_mouse, sizeof g_mouse[0] * count);
    memmove(g_mouse, g_mouse + count, sizeof g_mouse[0] * (g_mouseCount - count));
    g_mouseCount -= count;
    pthread_mutex_unlock(&g_lock);
    return count;
}

int d3_hotkeys_take_mask(int mask)
{
    pthread_mutex_lock(&g_lock);
    int keys = g_hotkeys & mask;
    g_hotkeys &= ~mask;
    pthread_mutex_unlock(&g_lock);
    return keys;
}

int d3_hotkeys_take(void)
{
    return d3_hotkeys_take_mask(D3_HOTKEY_LEVEL_MAX | D3_HOTKEY_PARAGON | D3_HOTKEY_GOLD);
}

void d3_text_capture(int on)
{
    if (g_typing == (on != 0))
    {
        return;
    }
    g_typing = on != 0;
    g_typed.clear();
    if (g_typing)
    {
#ifdef __ANDROID__
        // Where the game's text prompt draws its field (the middle of the screen). Android
        // pans the picture up to keep this above the on-screen keyboard (adjustPan in
        // AndroidManifest.xml); without it the keyboard covered what was typed (#41).
        if (g_window)
        {
            int w = 0, h = 0;
            SDL_GetWindowSize(g_window, &w, &h);
            SDL_Rect field = {w / 4, h * 40 / 100, w / 2, h * 22 / 100};
            SDL_SetTextInputRect(&field);
        }
#endif
        SDL_StartTextInput();
    }
    else
    {
        SDL_StopTextInput();
    }
}

int d3_text_take(struct d3_text_event * out, int max)
{
    int n = std::min(max, static_cast<int>(g_typed.size()));
    std::copy(g_typed.begin(), g_typed.begin() + n, out);
    g_typed.erase(g_typed.begin(), g_typed.begin() + n);
    return n;
}

static bool g_captured;  // under g_lock

void d3_input_capture(int on)
{
    pthread_mutex_lock(&g_lock);
    g_captured = on != 0;
    pthread_mutex_unlock(&g_lock);
}

void d3_input_read_raw(struct d3_pad_state * out)
{
    pthread_mutex_lock(&g_lock);
    *out = g_state;
    pthread_mutex_unlock(&g_lock);
}

int d3_input_player_key(int player, char * out, int size)
{
    if (size <= 0)
    {
        return 0;
    }
    out[0] = 0;
    pthread_mutex_lock(&g_lock);
    if (player >= 0 && player < kPlayers)
    {
        snprintf(out, size, "%s", g_padKeys[player]);
    }
    pthread_mutex_unlock(&g_lock);
    return out[0] != 0;
}

void d3_input_read_player(int player, struct d3_pad_state * out)
{
    if (player != 0)
    {
        pthread_mutex_lock(&g_lock);
        if (player > 0 && player < kPlayers)
        {
            *out = g_others[player];
        }
        else
        {
            memset(out, 0, sizeof *out);
        }
        if (g_captured)
        {
            out->buttons = 0;
            out->leftX = out->leftY = out->rightX = out->rightY = 0;
        }
        pthread_mutex_unlock(&g_lock);
        return;
    }
    d3_input_read(out);
}

void d3_input_read(struct d3_pad_state * out)
{
    pthread_mutex_lock(&g_lock);
    *out = g_state;
    if (g_captured)
    {
        out->buttons = 0;
        out->leftX = out->leftY = out->rightX = out->rightY = 0;
    }
    pthread_mutex_unlock(&g_lock);
}

int d3_controller_scheme(void)
{
    return g_scheme;
}

void d3_set_ps4_data(void)
{
    if (!g_ps4Data.exchange(true))
    {
        fprintf(stderr, "controller: the PS4's menu buttons (Options pauses, the touch pad or Share opens the inventory)\n");
    }
}

void d3_controller_scheme_default(const char * scheme)
{
    g_schemeDefault = scheme;
}
