// SPDX-License-Identifier: GPL-3.0-or-later
// NSD3Recomp.exe: the one program the Windows release ships (tools/release/make_release.py).
//
//   NSD3Recomp.exe --prepare --game=<PS4 game folder> [--update=<folder>] [--data=<folder>]
//   NSD3Recomp.exe --prepare --game=<extracted Switch game: exefs and romfs, or a .nup> [--data=<folder>]
//       builds the game from the player's copy: runs tools/release.py with the release's
//       Python, passing its output through, and exits with its exit code.
//   NSD3Recomp.exe --android --game=<extracted Switch game, or a .nup> [--accept-android-licence]
//                  [--android-device=<serial>] [--data=<folder>]
//       beta: the same, then builds the game for the Android device connected with USB and
//       puts it there with the copy's files and the translated shaders (tools/android_setup.py,
//       docs/ANDROID.md). Google's licence for the Android tools is shown first.
//   NSD3Recomp.exe --setup [--data=<folder>]
//       the setup window (below): picks the player's folders, checks them, runs the setup step
//       with a progress bar, and plays when the player presses Play.
//   NSD3Recomp.exe --steam-shortcut [--data=<folder>] [--portrait=<image>] [--wide=<image>] [--hero=<image>]
//                  [--logo=<image>] [--icon=<image>] [--launch-options=<text>]
//       adds this program to Steam as a non-Steam game, with artwork made from the player's
//       copy or their own images (tools/steam_shortcut.py), and says how it went. Steam must be
//       closed. The setup window's Add to Steam button does the same.
//   NSD3Recomp.exe [--data=<folder>] [arguments for the game]
//       before the game is built, and not under RecompLauncher: the setup window; the same,
//       after a message, when an older release built it (built.txt), as a new release must
//       build the game again to have its fixes (issue #32). Then
//       starts the built game, <data>/build/d3.exe, with its folders (and shader cache) set from <data>, its
//       output in <data>/logs/d3.log (the three before kept as d3-1.log to d3-3.log; its first
//       lines name this release and the one that built the game), and
//       exits with its exit code. After a crash, tools/crash_report.py offers a filled-in
//       GitHub bug report (nothing is sent unless the player creates it there). --game= and --update= are taken and not passed on, as
//       NSD3Recomp.sh does: RecompLauncher passes them so it knows the game reads the
//       player's copy in place, and asks for it again if it has moved. Under it, they are
//       what the game folder's list of the archives' paths is written from (ListCopy).
//
// <data> is --data, else RECOMPLAUNCHER_DATA (RecompLauncher's {data}), else recompdata
// beside this program. A --data that starts with a literal {data} (RecompLauncher leaves it in
// games[].args) has RECOMPLAUNCHER_DATA put in its place. Under RecompLauncher's games list the setup step gets --switch= and
// --ps4= (passed on to release.py) and each game is played with --data=<data>\<kind>. It is a window program, so playing opens no console. Run from a
// console, the setup step writes to it.
//
// Built with llvm-mingw:
//   clang -O2 -municode -mwindows -static launcher.c -o NSD3Recomp.exe -lshell32 -lcomctl32 -lole32 -luuid
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <commctrl.h>
#include <objbase.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define LONG_PATH 4096

static wchar_t g_here[LONG_PATH];     // this program's folder
static wchar_t g_data[LONG_PATH];
static wchar_t g_baseData[LONG_PATH];  // g_data before GameFolder picks a game's folder in it
static int SteamShortcut(int argc, wchar_t ** argv);

static void Message(const wchar_t * text)
{
    MessageBoxW(NULL, text, L"Diablo III (NSD3Recomp)", MB_OK | MB_ICONINFORMATION);
}

static int StartsWith(const wchar_t * s, const wchar_t * prefix)
{
    return wcsncmp(s, prefix, wcslen(prefix)) == 0;
}

// Appends one argument to a command line, quoted the way CommandLineToArgvW reads it.
static void AppendArg(wchar_t * line, size_t size, const wchar_t * arg)
{
    size_t n = wcslen(line);
    if (n && n + 1 < size)
    {
        line[n++] = L' ';
    }
    if (*arg && !wcspbrk(arg, L" \t\"") && n + wcslen(arg) < size)
    {
        wcscpy(line + n, arg);
        return;
    }
    if (n + 1 < size)
    {
        line[n++] = L'"';
    }
    for (const wchar_t * p = arg;; p++)
    {
        size_t slashes = 0;
        while (*p == L'\\')
        {
            p++;
            slashes++;
        }
        size_t copies = !*p ? slashes * 2 : *p == L'"' ? slashes * 2 + 1 : slashes;
        for (size_t i = 0; i < copies && n + 1 < size; i++)
        {
            line[n++] = L'\\';
        }
        if (!*p)
        {
            break;
        }
        if (n + 1 < size)
        {
            line[n++] = *p;
        }
    }
    if (n + 1 < size)
    {
        line[n++] = L'"';
    }
    line[n] = 0;
}

static int g_notStarted;   // the last Run could not start its program (its exit code may be anything)

static DWORD Run(const wchar_t * program, wchar_t * line, const wchar_t * cwd, HANDLE out, HANDLE err)
{
    g_notStarted = 0;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    DWORD flags = CREATE_UNICODE_ENVIRONMENT;
    if (out || err)
    {
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        si.hStdOutput = out;
        si.hStdError = err;
    }
    // No console window for a console program (Python) when this one has none to share.
    if (!GetConsoleWindow())
    {
        flags |= CREATE_NO_WINDOW;
    }
    if (!CreateProcessW(program, line, NULL, NULL, TRUE, flags, NULL, cwd, &si, &pi))
    {
        g_notStarted = 1;
        return (DWORD)-1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code;
}

static int Prepare(int argc, wchar_t ** argv)
{
    // Started by a launcher: its pipes are inherited. Started from a console: write there.
    // Started any other way (a double-click, a shortcut): a console window of its own, kept
    // open at the end until Enter is pressed, so the setup can be followed.
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    int ownConsole = 0;
    if (!out || out == INVALID_HANDLE_VALUE)
    {
        int attached = AttachConsole(ATTACH_PARENT_PROCESS);
        if (!attached && AllocConsole())
        {
            attached = ownConsole = 1;
            SetConsoleTitleW(L"Diablo III (NSD3Recomp) setup");
        }
        if (attached)
        {
            out = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                              OPEN_EXISTING, 0, NULL);
            SetHandleInformation(out, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
        }
    }
    HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
    if (!err || err == INVALID_HANDLE_VALUE)
    {
        err = out;
    }
    static wchar_t python[LONG_PATH], script[LONG_PATH], line[32768];
    _snwprintf(python, LONG_PATH, L"%ls\\toolchain\\python\\python.exe", g_here);
    _snwprintf(script, LONG_PATH, L"%ls\\src\\recomp\\tools\\release.py", g_here);
    line[0] = 0;
    AppendArg(line, 32768, python);
    AppendArg(line, 32768, L"-u");
    AppendArg(line, 32768, script);
    // The data folder as wmain worked it out (any {data} filled in), in place of the --data= given.
    for (int i = 1; i < argc; i++)
    {
        if (!StartsWith(argv[i], L"--data="))
        {
            AppendArg(line, 32768, argv[i]);
        }
    }
    static wchar_t data[LONG_PATH + 8];
    _snwprintf(data, LONG_PATH + 8, L"--data=%ls", g_data);
    AppendArg(line, 32768, data);
    if (GetFileAttributesW(python) == INVALID_FILE_ATTRIBUTES)
    {
        const char * text = "This release's Python is missing (toolchain\\python): download the release again.\n";
        DWORD written;
        if (out && out != INVALID_HANDLE_VALUE)
        {
            WriteFile(out, text, (DWORD)strlen(text), &written, NULL);
        }
        return 1;
    }
    SetEnvironmentVariableW(L"PYTHONUTF8", L"1");
    SetEnvironmentVariableW(L"PYTHONDONTWRITEBYTECODE", L"1");
    DWORD code = Run(python, line, g_here, out, err);
    if (ownConsole)
    {
        const char * text = code == 0 ? "\nDone. Press Enter to close this window.\n"
                                      : "\nThe setup stopped (the lines above say why). Press Enter to close this window.\n";
        DWORD written;
        WriteFile(out, text, (DWORD)strlen(text), &written, NULL);
        HANDLE in = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                                OPEN_EXISTING, 0, NULL);
        char c;
        DWORD got;
        if (in != INVALID_HANDLE_VALUE)
        {
            FlushConsoleInputBuffer(in);
            ReadFile(in, &c, 1, &got, NULL);
            CloseHandle(in);
        }
    }
    return code == (DWORD)-1 ? 1 : (int)code;
}

// Sets a variable only when the player has not set it.
static void Default(const wchar_t * name, const wchar_t * sub)
{
    if (GetEnvironmentVariableW(name, NULL, 0))
    {
        return;
    }
    wchar_t value[LONG_PATH];
    _snwprintf(value, LONG_PATH, L"%ls\\%ls", g_data, sub);
    SetEnvironmentVariableW(name, value);
}

// Under RecompLauncher (RECOMPLAUNCHER_DATA set), before each start: the game folder's list of
// the archives' paths, written again from the copy the launcher passes (--game=, --update=) by
// tools/ps4/ps4game.py --refresh, as the setup step wrote it. A copy the player moved and picked
// again is then read from its new place, and the game's folder holds no links to copy when it
// moves. Its output goes to the game's log.
static DWORD ListCopy(int argc, wchar_t ** argv, HANDLE out)
{
    const wchar_t * game = NULL;
    const wchar_t * update = NULL;
    for (int i = 1; i < argc; i++)
    {
        if (StartsWith(argv[i], L"--game="))
        {
            game = argv[i] + 7;
        }
        else if (StartsWith(argv[i], L"--update="))
        {
            update = argv[i] + 9;
        }
    }
    static wchar_t python[LONG_PATH], script[LONG_PATH], folder[LONG_PATH], line[32768];
    if (!GetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", NULL, 0) || !game || !*game
        || !GetEnvironmentVariableW(L"D3_GAME_DIR", folder, LONG_PATH))
    {
        return 0;
    }
    _snwprintf(python, LONG_PATH, L"%ls\\toolchain\\python\\python.exe", g_here);
    _snwprintf(script, LONG_PATH, L"%ls\\src\\recomp\\tools\\ps4\\ps4game.py", g_here);
    line[0] = 0;
    AppendArg(line, 32768, python);
    AppendArg(line, 32768, script);
    AppendArg(line, 32768, L"--refresh");
    AppendArg(line, 32768, L"--ps4");
    AppendArg(line, 32768, game);
    if (update && *update)
    {
        AppendArg(line, 32768, L"--ps4");
        AppendArg(line, 32768, update);
    }
    AppendArg(line, 32768, L"--out");
    AppendArg(line, 32768, folder);
    // The list in UTF-8, as the setup step writes it.
    SetEnvironmentVariableW(L"PYTHONUTF8", L"1");
    SetEnvironmentVariableW(L"PYTHONDONTWRITEBYTECODE", L"1");
    return Run(python, line, g_here, out, out);
}

// Not under RecompLauncher, before each start: whether every archive the game folder's list
// names (tools/ps4/ps4game.py, ps4game-files.txt) is still where the setup found it. The game
// reads them from the player's copy (issue #132: no links), so a copy that was moved or deleted
// opens the setup window instead of a game that can't read its data. `missing` gets the first
// archive not found. An archive inside a .zar is looked for as the .zar itself.
static char * ReadSmall(const wchar_t * path);
static wchar_t * FromUtf8(const char * s, int len);

static int CopyMoved(wchar_t * missing, size_t size)
{
    wchar_t folder[LONG_PATH], path[LONG_PATH];
    missing[0] = 0;
    if (!GetEnvironmentVariableW(L"D3_GAME_DIR", folder, LONG_PATH))
    {
        _snwprintf(folder, LONG_PATH, L"%ls\\work\\game", g_data);
    }
    _snwprintf(path, LONG_PATH, L"%ls\\ps4game-files.txt", folder);
    char * list = ReadSmall(path);
    if (!list)
    {
        return 0;
    }
    int moved = 0;
    for (char * line = list; *line && !moved;)
    {
        char * end = line + strcspn(line, "\r\n");
        char * tab = memchr(line, '\t', (size_t)(end - line));
        if (line[0] != '#' && tab && tab + 1 < end)
        {
            wchar_t * src = FromUtf8(tab + 1, (int)(end - tab - 1));
            if (src)
            {
                // "D:/PS4/CUSA00242.zar/CPKs/Act1.cpk": the .zar holds it.
                for (size_t i = 0; src[i]; i++)
                {
                    if (_wcsnicmp(src + i, L".zar", 4) == 0 && (src[i + 4] == L'/' || src[i + 4] == L'\\'))
                    {
                        src[i + 4] = 0;
                        break;
                    }
                }
                if (GetFileAttributesW(src) == INVALID_FILE_ATTRIBUTES)
                {
                    _snwprintf(missing, size, L"%ls", src);
                    moved = 1;
                }
                free(src);
            }
        }
        line = end + strspn(end, "\r\n");
    }
    free(list);
    return moved;
}

// A Switch build (<data>\build\switch.txt, written by the setup step), before each start: the
// shaders the game met last time are translated (tools/release.py --shaders), so they draw.
static void TranslateShaders(HANDLE out)
{
    static wchar_t mark[LONG_PATH], python[LONG_PATH], script[LONG_PATH], data[LONG_PATH + 8], line[32768];
    _snwprintf(mark, LONG_PATH, L"%ls\\build\\switch.txt", g_data);
    _snwprintf(python, LONG_PATH, L"%ls\\toolchain\\python\\python.exe", g_here);
    if (GetFileAttributesW(mark) == INVALID_FILE_ATTRIBUTES || GetFileAttributesW(python) == INVALID_FILE_ATTRIBUTES)
    {
        return;
    }
    _snwprintf(script, LONG_PATH, L"%ls\\src\\recomp\\tools\\release.py", g_here);
    _snwprintf(data, LONG_PATH + 8, L"--data=%ls", g_data);
    line[0] = 0;
    AppendArg(line, 32768, python);
    AppendArg(line, 32768, script);
    AppendArg(line, 32768, L"--shaders");
    AppendArg(line, 32768, data);
    SetEnvironmentVariableW(L"PYTHONUTF8", L"1");
    SetEnvironmentVariableW(L"PYTHONDONTWRITEBYTECODE", L"1");
    Run(python, line, g_here, out, out);
}

// --- the setup window --------------------------------------------------------------------------
//
// Started with no arguments before the game is built (and not by RecompLauncher), or with --setup:
// a window that asks whether the copy is a PS4 or a Switch one, picks its folders, checks them
// right away (tools/release.py --check: the folders, the update's version, the free space),
// runs the setup step (release.py --prepare) with a progress bar fed by its `progress` lines, and
// on failure shows its last lines, all of its output being saved to <data>\logs\setup.log. The
// folders are remembered (<data>\setup-folders.txt, and %LOCALAPPDATA%\NSD3Recomp for the next
// release), so setting up again takes one click. It only collects the player's own folders and
// runs the same setup step as --prepare.

enum
{
    IDC_PS4 = 100, IDC_SWITCH, IDC_GAME_LABEL, IDC_GAME, IDC_GAME_BROWSE, IDC_GAME_NUP, IDC_UPDATE_LABEL,
    IDC_UPDATE, IDC_UPDATE_BROWSE, IDC_STATUS, IDC_STEP, IDC_BAR, IDC_LOG, IDC_GO, IDC_CLOSE, IDC_UPDATE_ZAR,
    IDC_STEAM,
};
// What a file button picks (Browse): a folder, a Switch .nup, or a PS4 game or update kept as a
// .zar (as shadPS4 runs it; the game reads its archives in place, tools/ps4/zar.py).
enum { PICK_FOLDER, PICK_NUP, PICK_ZAR };
enum { WM_APP_CHECKED = WM_APP + 1, WM_APP_PROGRESS, WM_APP_DONE };
enum { IDLE, RUNNING, BUILT };

#define TAIL_LINES 10

static HWND g_win;
static HFONT g_font;
static int g_dpi = 96;
static int g_state = IDLE;
static int g_play;                     // the window ended with Play
static volatile LONG g_checks;         // the newest check's number: older results are dropped
static HANDLE g_job;                   // the running setup's processes
static volatile LONG g_stopped;
static wchar_t g_checked[2][LONG_PATH]; // the game and update the last check was for
static wchar_t g_log[LONG_PATH];
static wchar_t g_expect[8];             // L"ps4" or L"switch": the kind the player chose
static wchar_t g_checkedKind[8];        // and the kind the last check was for

static int S(int v)
{
    return MulDiv(v, g_dpi, 96);
}

static wchar_t * Dup(const wchar_t * s)
{
    size_t n = wcslen(s) + 1;
    wchar_t * d = (wchar_t *)malloc(n * sizeof(wchar_t));
    if (d)
    {
        memcpy(d, s, n * sizeof(wchar_t));
    }
    return d;
}

static wchar_t * FromUtf8(const char * s, int len)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, len, NULL, 0);
    wchar_t * w = (wchar_t *)malloc((size_t)(n + 1) * sizeof(wchar_t));
    if (w)
    {
        MultiByteToWideChar(CP_UTF8, 0, s, len, w, n);
        w[n] = 0;
    }
    return w;
}

static void WriteUtf8(HANDLE file, const wchar_t * s)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, NULL, 0, NULL, NULL);
    char * b = (char *)malloc((size_t)n);
    if (!b)
    {
        return;
    }
    WideCharToMultiByte(CP_UTF8, 0, s, -1, b, n, NULL, NULL);
    DWORD written;
    WriteFile(file, b, (DWORD)(n - 1), &written, NULL);
    free(b);
}

// --- which release built the game ------------------------------------------------------------

// A small file's bytes, with a 0 after them (free it). NULL when it can't be read.
static char * ReadSmall(const wchar_t * path)
{
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
    {
        return NULL;
    }
    DWORD size = GetFileSize(f, NULL), got = 0;
    char * b = size < (1 << 20) ? (char *)malloc(size + 1) : NULL;
    if (b && !ReadFile(f, b, size, &got, NULL))
    {
        got = 0;
    }
    CloseHandle(f);
    if (b)
    {
        b[got] = 0;
    }
    return b;
}

// This release's release.txt (tools/release/make_release.py: its version, then the commits of
// both repositories, a line each) as tools/release.py's release_text() reads it: \r taken out
// and the ends trimmed. NULL outside a release.
static wchar_t * ReleaseText(void)
{
    wchar_t path[LONG_PATH];
    _snwprintf(path, LONG_PATH, L"%ls\\release.txt", g_here);
    char * t = ReadSmall(path);
    if (!t)
    {
        return NULL;
    }
    char * w = t;
    for (char * r = t; *r; r++)
    {
        if (*r != '\r')
        {
            *w++ = *r;
        }
    }
    while (w > t && (w[-1] == '\n' || w[-1] == ' ' || w[-1] == '\t'))
    {
        w--;
    }
    *w = 0;
    char * start = t + strspn(t, " \t\n");
    wchar_t * text = FromUtf8(start, -1);
    free(t);
    return text;
}

// Decodes the JSON string that `at` points to (at its opening quote) into `out`; returns the
// point after its closing quote, or NULL. Enough for built.txt, which tools/release.py writes
// with json.dumps (stamp()): \uXXXX stays one UTF-16 unit, as wchar_t is on Windows.
static const char * JsonDecode(const char * at, wchar_t * out, size_t size)
{
    if (*at++ != '"')
    {
        return NULL;
    }
    size_t n = 0;
    while (*at && *at != '"')
    {
        if (*at == '\\' && at[1])
        {
            unsigned c;
            switch (at[1])
            {
            case 'n': c = '\n'; break;
            case 't': c = '\t'; break;
            case 'r': c = '\r'; break;
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            case 'u':
            {
                char hex[5] = {0};
                for (int i = 0; i < 4 && at[2 + i]; i++)
                {
                    hex[i] = at[2 + i];
                }
                c = (unsigned)strtoul(hex, NULL, 16);
                at += strlen(hex);
                break;
            }
            default: c = (unsigned char)at[1]; break;   // \\ \" \/
            }
            at += 2;
            if (n + 1 < size)
            {
                out[n++] = (wchar_t)c;
            }
            continue;
        }
        // UTF-8 as it is (json.dumps escapes it, but take it either way).
        unsigned char c = (unsigned char)*at;
        int len = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
        int avail = 0;
        while (avail < len && at[avail] && at[avail] != '"')
        {
            avail++;
        }
        wchar_t w[2];
        int got = MultiByteToWideChar(CP_UTF8, 0, at, avail, w, 2);
        for (int i = 0; i < got && n + 1 < size; i++)
        {
            out[n++] = w[i];
        }
        at += avail;
    }
    out[n] = 0;
    return *at == '"' ? at + 1 : NULL;
}

// The point just after "key": and any spaces (and a list's '['), or NULL.
static const char * JsonValue(const char * json, const char * key, int list)
{
    char quoted[64];
    _snprintf(quoted, sizeof quoted, "\"%s\":", key);
    const char * at = json ? strstr(json, quoted) : NULL;
    if (!at)
    {
        return NULL;
    }
    at += strlen(quoted);
    at += strspn(at, " \t\r\n");
    if (list)
    {
        if (*at != '[')
        {
            return NULL;
        }
        at++;
        at += strspn(at, " \t\r\n");
    }
    return at;
}

enum { BUILT_UNKNOWN = -1, BUILT_BY_OTHER = 0, BUILT_BY_THIS = 1 };

// Whether the game in <data> was built by this release: built.txt's "release" is release.txt,
// as NSD3Recomp.sh checks. Unpacking a new release does not rebuild the game, and a game an
// older release built lacks its fixes (issue #32: the game v0.4.5's setup built, still started
// after updating to v0.4.10, closed on Local Communication). `built` gets built.txt's "release",
// empty when there is none. BUILT_UNKNOWN outside a release (a checkout's own build).
static int BuiltBy(wchar_t * built, size_t size)
{
    built[0] = 0;
    wchar_t * release = ReleaseText();
    wchar_t path[LONG_PATH];
    _snwprintf(path, LONG_PATH, L"%ls\\built.txt", g_data);
    char * stamp = ReadSmall(path);
    const char * at = JsonValue(stamp, "release", 0);
    int read = at && JsonDecode(at, built, size);
    int result = !release ? BUILT_UNKNOWN : read && wcscmp(release, built) == 0 ? BUILT_BY_THIS : BUILT_BY_OTHER;
    free(stamp);
    free(release);
    return result;
}

// The folders the last setup used, from built.txt's "copy": the game, then for a PS4 copy
// whose update was a folder of its own, the update. 0 when there is none.
static int BuiltFolders(wchar_t * game, wchar_t * update)
{
    wchar_t path[LONG_PATH];
    _snwprintf(path, LONG_PATH, L"%ls\\built.txt", g_data);
    char * stamp = ReadSmall(path);
    const char * at = JsonValue(stamp, "copy", 1);
    game[0] = update[0] = 0;
    at = at ? JsonDecode(at, game, LONG_PATH) : NULL;
    if (at)
    {
        at += strspn(at, " \t\r\n,");
        if (*at == '"')
        {
            JsonDecode(at, update, LONG_PATH);
        }
    }
    free(stamp);
    return game[0] != 0;
}

// The first line of a release text (its version), and the rest on one line, for the log.
static void OneLine(const wchar_t * text, wchar_t * out, size_t size)
{
    size_t n = 0;
    for (const wchar_t * c = text; *c && n + 3 < size; c++)
    {
        if (*c == L'\n')
        {
            out[n++] = L';';
            out[n++] = L' ';
        }
        else
        {
            out[n++] = *c;
        }
    }
    out[n] = 0;
}

// Text grown with \r\n line ends, as an edit control shows them.
typedef struct
{
    wchar_t * s;
    size_t n, cap;
} Text;

static void Add(Text * t, const wchar_t * s)
{
    for (; *s; s++)
    {
        if (t->n + 3 >= t->cap)
        {
            size_t cap = t->cap ? t->cap * 2 : 1024;
            wchar_t * grown = (wchar_t *)realloc(t->s, cap * sizeof(wchar_t));
            if (!grown)
            {
                return;
            }
            t->s = grown;
            t->cap = cap;
        }
        if (*s == L'\n' && (t->n == 0 || t->s[t->n - 1] != L'\r'))
        {
            t->s[t->n++] = L'\r';
        }
        t->s[t->n++] = *s;
        t->s[t->n] = 0;
    }
}

// --- running release.py with its output read --------------------------------------------------

typedef struct
{
    HANDLE log;                    // every line goes here when set
    int progress;                  // post `progress` lines to the window
    wchar_t * tail[TAIL_LINES];    // the last lines that are not `progress` ones
    int tailCount;
    wchar_t * ok;                  // the `ok` line's summary (--check)
    wchar_t * wrongId;             // the `wrong-input` line's field
} Output;

static void Keep(Output * o, wchar_t * line)
{
    if (o->tailCount == TAIL_LINES)
    {
        free(o->tail[0]);
        memmove(o->tail, o->tail + 1, sizeof(o->tail[0]) * (TAIL_LINES - 1));
        o->tailCount--;
    }
    o->tail[o->tailCount++] = line;
}

static void Line(Output * o, const char * s, int len)
{
    if (len && s[len - 1] == '\r')
    {
        len--;
    }
    wchar_t * line = FromUtf8(s, len);
    if (!line)
    {
        return;
    }
    if (o->log)
    {
        WriteUtf8(o->log, line);
        WriteUtf8(o->log, L"\r\n");
    }
    if (StartsWith(line, L"progress "))
    {
        if (o->progress)
        {
            wchar_t * end;
            double value = wcstod(line + 9, &end);
            while (*end == L' ')
            {
                end++;
            }
            PostMessageW(g_win, WM_APP_PROGRESS, (WPARAM)(value * 1000), (LPARAM)Dup(end));
        }
        free(line);
        return;
    }
    if (StartsWith(line, L"ok "))
    {
        free(o->ok);
        o->ok = Dup(line + 3);
        free(line);
        return;
    }
    if (StartsWith(line, L"wrong-input "))
    {
        wchar_t * space = wcschr(line + 12, L' ');
        if (space)
        {
            *space = 0;
        }
        free(o->wrongId);
        o->wrongId = Dup(line + 12);
        free(line);
        return;
    }
    if (!*line)
    {
        free(line);
        return;
    }
    Keep(o, line);
}

static void FreeOutput(Output * o)
{
    for (int i = 0; i < o->tailCount; i++)
    {
        free(o->tail[i]);
    }
    free(o->ok);
    free(o->wrongId);
    memset(o, 0, sizeof *o);
}

// Runs the release's Python on release.py with `what` (--check or --prepare) and the folders,
// reading its output into `o`. In `job` when one is given. Returns its exit code, or -1.
static DWORD RunRelease(const wchar_t * what, const wchar_t * game, const wchar_t * update, Output * o, HANDLE job)
{
    static const wchar_t * noPython =
        L"This release's Python is missing (toolchain\\python): download the release again.";
    wchar_t python[LONG_PATH], script[LONG_PATH], arg[LONG_PATH + 16];
    wchar_t * line = (wchar_t *)malloc(32768 * sizeof(wchar_t));
    if (!line)
    {
        return (DWORD)-1;
    }
    _snwprintf(python, LONG_PATH, L"%ls\\toolchain\\python\\python.exe", g_here);
    _snwprintf(script, LONG_PATH, L"%ls\\src\\recomp\\tools\\release.py", g_here);
    if (GetFileAttributesW(python) == INVALID_FILE_ATTRIBUTES)
    {
        Keep(o, Dup(noPython));
        free(line);
        return (DWORD)-1;
    }
    line[0] = 0;
    AppendArg(line, 32768, python);
    AppendArg(line, 32768, L"-u");
    AppendArg(line, 32768, script);
    AppendArg(line, 32768, what);
    _snwprintf(arg, LONG_PATH + 16, L"--game=%ls", game);
    AppendArg(line, 32768, arg);
    if (update && *update)
    {
        _snwprintf(arg, LONG_PATH + 16, L"--update=%ls", update);
        AppendArg(line, 32768, arg);
    }
    _snwprintf(arg, LONG_PATH + 16, L"--data=%ls", g_data);
    AppendArg(line, 32768, arg);
    if (wcscmp(what, L"--check") == 0 && *g_expect)
    {
        _snwprintf(arg, LONG_PATH + 16, L"--expect=%ls", g_expect);
        AppendArg(line, 32768, arg);
    }

    // Only the pipe's write end and NUL go to the child, so two runs at once don't keep each
    // other's pipes open.
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE readEnd, writeEnd;
    if (!CreatePipe(&readEnd, &writeEnd, &sa, 0))
    {
        free(line);
        return (DWORD)-1;
    }
    SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    HANDLE handles[2] = {writeEnd, nul};
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(NULL, 1, 0, &size);
    LPPROC_THREAD_ATTRIBUTE_LIST attributes = (LPPROC_THREAD_ATTRIBUTE_LIST)malloc(size);
    STARTUPINFOEXW si;
    ZeroMemory(&si, sizeof si);
    si.StartupInfo.cb = sizeof si;
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = nul;
    si.StartupInfo.hStdOutput = writeEnd;
    si.StartupInfo.hStdError = writeEnd;
    DWORD flags = CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW | CREATE_SUSPENDED;
    if (attributes && InitializeProcThreadAttributeList(attributes, 1, 0, &size)
        && UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles,
                                     sizeof(HANDLE) * (nul != INVALID_HANDLE_VALUE ? 2 : 1), NULL, NULL))
    {
        si.lpAttributeList = attributes;
        flags |= EXTENDED_STARTUPINFO_PRESENT;
    }
    PROCESS_INFORMATION pi;
    BOOL started = CreateProcessW(python, line, NULL, NULL, TRUE, flags, NULL, g_here, (STARTUPINFOW *)&si, &pi);
    CloseHandle(writeEnd);
    if (nul != INVALID_HANDLE_VALUE)
    {
        CloseHandle(nul);
    }
    if (si.lpAttributeList)
    {
        DeleteProcThreadAttributeList(attributes);
    }
    free(attributes);
    free(line);
    if (!started)
    {
        CloseHandle(readEnd);
        Keep(o, Dup(L"Could not start the release's Python (toolchain\\python\\python.exe)."));
        return (DWORD)-1;
    }
    if (job)
    {
        AssignProcessToJobObject(job, pi.hProcess);
    }
    ResumeThread(pi.hThread);

    static const int CHUNK = 65536;
    char * buffer = (char *)malloc((size_t)CHUNK);
    int have = 0;
    DWORD got;
    while (buffer && ReadFile(readEnd, buffer + have, (DWORD)(CHUNK - have), &got, NULL) && got)
    {
        have += (int)got;
        int start = 0;
        for (int i = 0; i < have; i++)
        {
            if (buffer[i] == '\n')
            {
                Line(o, buffer + start, i - start);
                start = i + 1;
            }
        }
        if (start == 0 && have == CHUNK)
        {
            Line(o, buffer, have);   // a line longer than the buffer: cut in two
            start = have;
        }
        memmove(buffer, buffer + start, (size_t)(have - start));
        have -= start;
    }
    if (buffer && have)
    {
        Line(o, buffer, have);
    }
    free(buffer);
    CloseHandle(readEnd);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code;
}

// The message a check or a failed setup shows: its reason (the last line), and for a setup the
// lines before it and where the log is.
static wchar_t * Explain(Output * o, int lines, const wchar_t * after)
{
    Text t = {0};
    int from = o->tailCount > lines ? o->tailCount - lines : 0;
    for (int i = from; i < o->tailCount; i++)
    {
        Add(&t, o->tail[i]);
        Add(&t, L"\n");
    }
    if (!o->tailCount)
    {
        Add(&t, L"It stopped without saying why.\n");
    }
    if (after)
    {
        Add(&t, after);
    }
    return t.s ? t.s : Dup(L"");
}

// --- the checks and the setup, each on a thread of its own -----------------------------------

typedef struct
{
    LONG number;
    wchar_t game[LONG_PATH], update[LONG_PATH];
} Job;

typedef struct
{
    int ok;
    int field;          // IDC_GAME or IDC_UPDATE: the one that is wrong
    wchar_t * text;
} Result;

static DWORD WINAPI CheckThread(void * param)
{
    Job * job = (Job *)param;
    Output o = {0};
    DWORD code = RunRelease(L"--check", job->game, job->update, &o, NULL);
    Result * r = (Result *)calloc(1, sizeof *r);
    if (r)
    {
        r->ok = code == 0 && o.ok;
        r->field = o.wrongId && wcscmp(o.wrongId, L"update") == 0 ? IDC_UPDATE : IDC_GAME;
        r->text = r->ok ? Dup(o.ok) : Explain(&o, 1, NULL);
        PostMessageW(g_win, WM_APP_CHECKED, (WPARAM)job->number, (LPARAM)r);
    }
    FreeOutput(&o);
    free(job);
    return 0;
}

static DWORD WINAPI SetupThread(void * param)
{
    Job * job = (Job *)param;
    wchar_t logs[LONG_PATH], older[LONG_PATH];
    _snwprintf(logs, LONG_PATH, L"%ls\\logs", g_data);
    CreateDirectoryW(g_data, NULL);
    CreateDirectoryW(logs, NULL);
    _snwprintf(g_log, LONG_PATH, L"%ls\\setup.log", logs);
    _snwprintf(older, LONG_PATH, L"%ls\\setup-1.log", logs);
    MoveFileExW(g_log, older, MOVEFILE_REPLACE_EXISTING);
    HANDLE log = CreateFileW(g_log, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, 0, NULL);
    Output o = {0};
    o.log = log == INVALID_HANDLE_VALUE ? NULL : log;
    o.progress = 1;
    if (o.log)
    {
        static wchar_t head[3 * LONG_PATH];
        _snwprintf(head, 3 * LONG_PATH, L"NSD3Recomp setup window\r\nGame: %ls\r\nUpdate: %ls\r\nData: %ls\r\n\r\n",
                   job->game, *job->update ? job->update : L"(none given)", g_data);
        WriteUtf8(o.log, head);
    }
    // The quick checks first, so a wrong folder or a full drive is said before the long build.
    DWORD code = RunRelease(L"--check", job->game, job->update, &o, g_job);
    if (code == 0 && !g_stopped)
    {
        FreeOutput(&o);
        o.log = log == INVALID_HANDLE_VALUE ? NULL : log;
        o.progress = 1;
        code = RunRelease(L"--prepare", job->game, job->update, &o, g_job);
    }
    Result * r = (Result *)calloc(1, sizeof *r);
    if (r)
    {
        r->ok = code == 0 && !g_stopped;
        r->field = o.wrongId && wcscmp(o.wrongId, L"update") == 0 ? IDC_UPDATE : o.wrongId ? IDC_GAME : 0;
        if (!r->ok)
        {
            static wchar_t after[LONG_PATH + 512];
            _snwprintf(after, LONG_PATH + 512,
                       L"\nEverything it printed is saved in %ls (Open log). To report a problem, attach that file "
                       L"at https://github.com/loremipsum1077/NSD3Recomp/issues.", g_log);
            if (g_stopped)
            {
                FreeOutput(&o);
                Keep(&o, Dup(L"You stopped the setup. Set up again to go on where it stopped."));
            }
            r->text = Explain(&o, r->field ? 1 : 8, after);
        }
        PostMessageW(g_win, WM_APP_DONE, 0, (LPARAM)r);
    }
    FreeOutput(&o);
    if (log != INVALID_HANDLE_VALUE)
    {
        CloseHandle(log);
    }
    free(job);
    return 0;
}

// --- remembering the folders --------------------------------------------------------------------

static int RememberedPath(int which, wchar_t * path)
{
    if (which == 0)
    {
        _snwprintf(path, LONG_PATH, L"%ls\\setup-folders.txt", g_data);
        return 1;
    }
    wchar_t local[LONG_PATH];
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", local, LONG_PATH))
    {
        return 0;
    }
    _snwprintf(path, LONG_PATH, L"%ls\\NSD3Recomp\\setup-folders.txt", local);
    return 1;
}

// The remembered kind (L"ps4" or L"switch"), game and update, each on a line in UTF-8.
static int LoadFolders(wchar_t * kind, wchar_t * game, wchar_t * update)
{
    for (int which = 0; which < 2; which++)
    {
        wchar_t path[LONG_PATH];
        if (!RememberedPath(which, path))
        {
            continue;
        }
        HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (f == INVALID_HANDLE_VALUE)
        {
            continue;
        }
        char buffer[3 * LONG_PATH + 16];
        DWORD got = 0;
        ReadFile(f, buffer, sizeof buffer - 1, &got, NULL);
        CloseHandle(f);
        buffer[got] = 0;
        wchar_t * all = FromUtf8(buffer, (int)got);
        if (!all)
        {
            continue;
        }
        wchar_t * fields[3] = {kind, game, update};
        wchar_t * at = all;
        for (int i = 0; i < 3; i++)
        {
            wchar_t * end = wcschr(at, L'\n');
            if (end)
            {
                *end = 0;
            }
            size_t n = wcslen(at);
            if (n && at[n - 1] == L'\r')
            {
                at[n - 1] = 0;
            }
            wcsncpy(fields[i], at, LONG_PATH - 1);
            fields[i][LONG_PATH - 1] = 0;
            at = end ? end + 1 : at + wcslen(at);
        }
        free(all);
        if (*game)
        {
            return 1;
        }
    }
    return 0;
}

static void SaveFolders(const wchar_t * kind, const wchar_t * game, const wchar_t * update)
{
    static wchar_t text[3 * LONG_PATH + 16];
    _snwprintf(text, 3 * LONG_PATH + 16, L"%ls\r\n%ls\r\n%ls\r\n", kind, game, update);
    for (int which = 0; which < 2; which++)
    {
        wchar_t path[LONG_PATH];
        if (!RememberedPath(which, path))
        {
            continue;
        }
        wchar_t folder[LONG_PATH];
        wcscpy(folder, path);
        *wcsrchr(folder, L'\\') = 0;
        CreateDirectoryW(folder, NULL);
        HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        if (f != INVALID_HANDLE_VALUE)
        {
            WriteUtf8(f, text);
            CloseHandle(f);
        }
    }
}

// --- the window -------------------------------------------------------------------------------

static HWND Item(int id)
{
    return GetDlgItem(g_win, id);
}

static int IsSwitch(void)
{
    return SendMessageW(Item(IDC_SWITCH), BM_GETCHECK, 0, 0) == BST_CHECKED;
}

static void Status(const wchar_t * text)
{
    Text t = {0};
    Add(&t, text);
    SetWindowTextW(Item(IDC_STATUS), t.s ? t.s : L"");
    free(t.s);
}

static void ShowKind(void)
{
    int sw = IsSwitch();
    SetWindowTextW(Item(IDC_GAME_LABEL),
                   sw ? L"Your Switch game: the folder you extracted it into with the 2.7.7 update (holding exefs and "
                        L"romfs), or a .nup holding it"
                      : L"Your PS4 game folder: CUSA00242 (or the Brazilian CUSA00243 or European CUSA00433 / CUSA00434), the one holding eboot.bin and "
                        L"CPKs, or the game kept as a .zar (CUSA00242.zar)");
    SetWindowTextW(Item(IDC_GAME_NUP), sw ? L"A .nup..." : L"A .zar...");
    ShowWindow(Item(IDC_UPDATE_LABEL), sw ? SW_HIDE : SW_SHOW);
    ShowWindow(Item(IDC_UPDATE), sw ? SW_HIDE : SW_SHOW);
    ShowWindow(Item(IDC_UPDATE_BROWSE), sw ? SW_HIDE : SW_SHOW);
    ShowWindow(Item(IDC_UPDATE_ZAR), sw ? SW_HIDE : SW_SHOW);
}

static void Folders(wchar_t * game, wchar_t * update)
{
    wcscpy(g_expect, IsSwitch() ? L"switch" : L"ps4");
    GetWindowTextW(Item(IDC_GAME), game, LONG_PATH);
    update[0] = 0;
    if (!IsSwitch())
    {
        GetWindowTextW(Item(IDC_UPDATE), update, LONG_PATH);
    }
    // Quotes pasted with a path.
    wchar_t * fields[2] = {game, update};
    for (int i = 0; i < 2; i++)
    {
        wchar_t * s = fields[i];
        size_t n = wcslen(s);
        while (n && (s[n - 1] == L' ' || s[n - 1] == L'"'))
        {
            s[--n] = 0;
        }
        size_t skip = wcsspn(s, L" \"");
        memmove(s, s + skip, (wcslen(s + skip) + 1) * sizeof(wchar_t));
    }
}

static void Check(int force)
{
    if (g_state == RUNNING)
    {
        return;
    }
    Job * job = (Job *)calloc(1, sizeof *job);
    if (!job)
    {
        return;
    }
    Folders(job->game, job->update);
    if (!force && wcscmp(job->game, g_checked[0]) == 0 && wcscmp(job->update, g_checked[1]) == 0
        && wcscmp(g_expect, g_checkedKind) == 0)
    {
        free(job);
        return;
    }
    wcscpy(g_checked[0], job->game);
    wcscpy(g_checked[1], job->update);
    wcscpy(g_checkedKind, g_expect);
    if (!*job->game)
    {
        free(job);
        InterlockedIncrement(&g_checks);
        Status(IsSwitch() ? L"Choose your Switch game: the folder you extracted it into, or a .nup."
                          : L"Choose your PS4 game folder or .zar, then its update if it isn't beside the game "
                            L"(CUSA00242-patch) or copied into it.");
        return;
    }
    job->number = InterlockedIncrement(&g_checks);
    Status(L"Checking your folders...");
    HANDLE thread = CreateThread(NULL, 0, CheckThread, job, 0, NULL);
    if (thread)
    {
        CloseHandle(thread);
    }
    else
    {
        free(job);
    }
}

static int Exists(const wchar_t * folder, const wchar_t * sub)
{
    wchar_t path[LONG_PATH];
    _snwprintf(path, LONG_PATH, L"%ls\\%ls", folder, sub);
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

// A picked folder or file sets the kind of copy when it tells which it is.
static void GuessKind(const wchar_t * path)
{
    size_t n = wcslen(path);
    int sw = Exists(path, L"exefs") || Exists(path, L"romfs") || (n > 4 && _wcsicmp(path + n - 4, L".nup") == 0);
    int ps4 = Exists(path, L"eboot.bin") || Exists(path, L"CPKs") || Exists(path, L"sce_sys")
              || (n > 4 && _wcsicmp(path + n - 4, L".zar") == 0);
    if (sw != ps4)
    {
        SendMessageW(Item(IDC_SWITCH), BM_SETCHECK, sw ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(Item(IDC_PS4), BM_SETCHECK, sw ? BST_UNCHECKED : BST_CHECKED, 0);
        ShowKind();
    }
}

// The folder picker (or, for a .nup or a .zar, the file picker), starting at the field's folder.
static void Browse(int field, int pick)
{
    int nupFile = pick != PICK_FOLDER;
    IFileOpenDialog * dialog = NULL;
    if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog,
                                (void **)&dialog)))
    {
        return;
    }
    FILEOPENDIALOGOPTIONS options = 0;
    IFileOpenDialog_GetOptions(dialog, &options);
    options |= FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | (nupFile ? FOS_FILEMUSTEXIST : FOS_PICKFOLDERS);
    IFileOpenDialog_SetOptions(dialog, options);
    if (pick == PICK_NUP)
    {
        COMDLG_FILTERSPEC types[] = {{L"Switch game and update (.nup)", L"*.nup"}, {L"All files", L"*.*"}};
        IFileOpenDialog_SetFileTypes(dialog, 2, types);
        IFileOpenDialog_SetTitle(dialog, L"Your .nup holding the game and its 2.7.7 update");
    }
    else if (pick == PICK_ZAR)
    {
        COMDLG_FILTERSPEC types[] = {{L"PS4 game kept as a ZArchive (.zar)", L"*.zar"}, {L"All files", L"*.*"}};
        IFileOpenDialog_SetFileTypes(dialog, 2, types);
        IFileOpenDialog_SetTitle(dialog, field == IDC_UPDATE ? L"Your PS4 update's .zar (game version 2.7.7)"
                                                             : L"Your PS4 game's .zar (CUSA00242, CUSA00243, CUSA00433 or CUSA00434)");
    }
    else
    {
        IFileOpenDialog_SetTitle(dialog, field == IDC_UPDATE ? L"Your PS4 update folder (game version 2.7.7)"
                                         : IsSwitch() ? L"The folder you extracted your Switch game into"
                                                      : L"Your PS4 game folder (CUSA00242, CUSA00243, CUSA00433 or CUSA00434)");
    }
    wchar_t current[LONG_PATH];
    GetWindowTextW(Item(field), current, LONG_PATH);
    if (field == IDC_UPDATE && !*current)
    {
        GetWindowTextW(Item(IDC_GAME), current, LONG_PATH);   // the update is usually beside the game
    }
    IShellItem * start = NULL;
    if (*current && SUCCEEDED(SHCreateItemFromParsingName(current, NULL, &IID_IShellItem, (void **)&start)))
    {
        IShellItem * parent = NULL;
        // Open where the folder is, with it showing, rather than inside it.
        if (SUCCEEDED(IShellItem_GetParent(start, &parent)))
        {
            IFileOpenDialog_SetFolder(dialog, parent);
            IShellItem_Release(parent);
        }
        IShellItem_Release(start);
    }
    IShellItem * picked = NULL;
    wchar_t * path = NULL;
    if (SUCCEEDED(IFileOpenDialog_Show(dialog, g_win)) && SUCCEEDED(IFileOpenDialog_GetResult(dialog, &picked))
        && SUCCEEDED(IShellItem_GetDisplayName(picked, SIGDN_FILESYSPATH, &path)))
    {
        SetWindowTextW(Item(field), path);
        if (field == IDC_GAME)
        {
            GuessKind(path);
        }
        CoTaskMemFree(path);
        Check(0);
    }
    if (picked)
    {
        IShellItem_Release(picked);
    }
    IFileOpenDialog_Release(dialog);
}

static void Enable(int on)
{
    static const int ids[] = {IDC_PS4, IDC_SWITCH, IDC_GAME, IDC_GAME_BROWSE, IDC_GAME_NUP, IDC_UPDATE,
                              IDC_UPDATE_BROWSE, IDC_UPDATE_ZAR};
    for (size_t i = 0; i < sizeof ids / sizeof ids[0]; i++)
    {
        EnableWindow(Item(ids[i]), on);
    }
}

static void Start(void)
{
    Job * job = (Job *)calloc(1, sizeof *job);
    if (!job)
    {
        return;
    }
    Folders(job->game, job->update);
    if (!*job->game)
    {
        free(job);
        Check(1);
        SetFocus(Item(IDC_GAME));
        return;
    }
    SaveFolders(IsSwitch() ? L"switch" : L"ps4", job->game, job->update);
    InterlockedIncrement(&g_checks);   // a check still running is not shown
    if (g_job)
    {
        CloseHandle(g_job);
    }
    g_job = CreateJobObjectW(NULL, NULL);
    if (g_job)
    {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
        ZeroMemory(&limits, sizeof limits);
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(g_job, JobObjectExtendedLimitInformation, &limits, sizeof limits);
    }
    g_stopped = 0;
    g_state = RUNNING;
    Enable(0);
    ShowWindow(Item(IDC_LOG), SW_HIDE);
    ShowWindow(Item(IDC_BAR), SW_SHOW);
    ShowWindow(Item(IDC_STEP), SW_SHOW);
    SendMessageW(Item(IDC_BAR), PBM_SETPOS, 0, 0);
    SetWindowTextW(Item(IDC_STEP), L"Checking your copy");
    SetWindowTextW(Item(IDC_GO), L"Stop");
    Status(L"Setting up. The first setup takes from a few minutes to an hour or more, depending on your PC. "
           L"You can leave this window open and do something else.");
    HANDLE thread = CreateThread(NULL, 0, SetupThread, job, 0, NULL);
    if (thread)
    {
        CloseHandle(thread);
    }
    else
    {
        free(job);
    }
}

static int AskStop(void)
{
    if (MessageBoxW(g_win, L"Stop the setup? What it has done so far is kept: setting up again goes on from there.",
                    L"Diablo III (NSD3Recomp)", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
    {
        return 0;
    }
    g_stopped = 1;
    if (g_job)
    {
        TerminateJobObject(g_job, 1);
    }
    return 1;
}

static void Make(const wchar_t * cls, const wchar_t * text, DWORD style, int x, int y, int w, int h, int id)
{
    HWND item = CreateWindowExW(wcscmp(cls, L"EDIT") == 0 ? WS_EX_CLIENTEDGE : 0, cls, text,
                                WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h), g_win, (HMENU)(INT_PTR)id,
                                GetModuleHandleW(NULL), NULL);
    SendMessageW(item, WM_SETFONT, (WPARAM)g_font, TRUE);
}

#define WIDTH 620
#define HEIGHT 452

static void Build(void)
{
    Make(L"STATIC",
         L"Diablo III is built on this PC from your own copy, at game version 2.7.7. Choose what you have and "
         L"where it is: it is checked before anything is built, and nothing in it is changed.",
         0, 16, 12, WIDTH - 32, 36, 0);
    Make(L"BUTTON", L"A PS4 copy", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 16, 56, 160, 22, IDC_PS4);
    Make(L"BUTTON", L"A Switch copy", BS_AUTORADIOBUTTON, 190, 56, 160, 22, IDC_SWITCH);
    Make(L"STATIC", L"", 0, 16, 88, WIDTH - 32, 32, IDC_GAME_LABEL);
    Make(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP | WS_GROUP, 16, 122, WIDTH - 32 - 196, 24, IDC_GAME);
    Make(L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, WIDTH - 16 - 188, 121, 90, 26, IDC_GAME_BROWSE);
    Make(L"BUTTON", L"A .nup...", BS_PUSHBUTTON | WS_TABSTOP, WIDTH - 16 - 90, 121, 90, 26, IDC_GAME_NUP);
    Make(L"STATIC",
         L"Its update folder or .zar, to game version 2.7.7 (update 1.47 for CUSA00242). Leave it empty when it "
         L"sits beside the game as CUSA00242-patch (or CUSA00242-patch.zar), or is copied into the game.",
         0, 16, 156, WIDTH - 32, 32, IDC_UPDATE_LABEL);
    Make(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 16, 190, WIDTH - 32 - 196, 24, IDC_UPDATE);
    Make(L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, WIDTH - 16 - 188, 189, 90, 26, IDC_UPDATE_BROWSE);
    Make(L"BUTTON", L"A .zar...", BS_PUSHBUTTON | WS_TABSTOP, WIDTH - 16 - 90, 189, 90, 26, IDC_UPDATE_ZAR);
    Make(L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP | WS_GROUP, 16,
         228, WIDTH - 32, 120, IDC_STATUS);
    Make(L"STATIC", L"", SS_LEFTNOWORDWRAP | SS_ENDELLIPSIS, 16, 356, WIDTH - 32, 20, IDC_STEP);
    Make(PROGRESS_CLASSW, L"", 0, 16, 378, WIDTH - 32, 18, IDC_BAR);
    Make(L"BUTTON", L"Open log", BS_PUSHBUTTON | WS_TABSTOP, 16, HEIGHT - 42, 100, 28, IDC_LOG);
    Make(L"BUTTON", L"Add to Steam", BS_PUSHBUTTON | WS_TABSTOP, 124, HEIGHT - 42, 120, 28, IDC_STEAM);
    Make(L"BUTTON", L"Set up", BS_DEFPUSHBUTTON | WS_TABSTOP, WIDTH - 16 - 208, HEIGHT - 42, 100, 28, IDC_GO);
    Make(L"BUTTON", L"Close", BS_PUSHBUTTON | WS_TABSTOP, WIDTH - 16 - 100, HEIGHT - 42, 100, 28, IDC_CLOSE);
    SendMessageW(Item(IDC_BAR), PBM_SETRANGE32, 0, 1000);
    ShowWindow(Item(IDC_BAR), SW_HIDE);
    ShowWindow(Item(IDC_STEP), SW_HIDE);
    ShowWindow(Item(IDC_LOG), SW_HIDE);
    // Once there is a game to start.
    wchar_t built[LONG_PATH];
    _snwprintf(built, LONG_PATH, L"%ls\\build\\d3.exe", g_data);
    ShowWindow(Item(IDC_STEAM), GetFileAttributesW(built) != INVALID_FILE_ATTRIBUTES ? SW_SHOW : SW_HIDE);

    wchar_t kind[LONG_PATH] = L"", game[LONG_PATH] = L"", update[LONG_PATH] = L"";
    if (!LoadFolders(kind, game, update) && BuiltFolders(game, update))
    {
        // Set up with --prepare (or before the window remembered folders): the copy the game
        // was built from.
        size_t n = wcslen(game);
        wcscpy(kind, Exists(game, L"exefs") || (n > 4 && _wcsicmp(game + n - 4, L".nup") == 0) ? L"switch" : L"ps4");
    }
    int sw = wcscmp(kind, L"switch") == 0;
    SendMessageW(Item(sw ? IDC_SWITCH : IDC_PS4), BM_SETCHECK, BST_CHECKED, 0);
    SetWindowTextW(Item(IDC_GAME), game);
    SetWindowTextW(Item(IDC_UPDATE), update);
    ShowKind();
    Check(1);
}

// --- controllers ------------------------------------------------------------------------------
//
// The setup window, and the messages and file pickers it opens, work with a controller too, so
// a player on the couch (or in Steam's Big Picture) needs no keyboard or mouse. Polled on a
// timer; the buttons become the keys those windows already know:
//   D-pad or left stick   up/left: the control before (Shift+Tab), down/right: the next one (Tab);
//                         in a message or file picker: the arrow keys
//   A (Cross)             press the button, pick the choice; on a folder's text box, its Browse...
//                         In a message or file picker: Enter
//   B (Circle)            Escape: closes a message or picker, or asks to close the window
//   Start (Options, +)    Enter: the window's main button (Set up, Stop, Play)
//   LB / RB               Shift+Tab / Tab, to reach a picker's buttons
//   Y (Triangle)          in a file picker: the folder above (Alt+Up)
// XInput controllers (Xbox and the many pads that act as one) are read through xinput1_4.dll or
// xinput9_1_0.dll; when none is connected, other controllers through winmm's joystick API, with
// the PlayStation's and Switch's button orders. Both DLLs are loaded when the window opens, so a
// PC without them just has no controller support.

#define PAD_TIMER 1
#define PAD_UP 0x0001
#define PAD_DOWN 0x0002
#define PAD_LEFT 0x0004
#define PAD_RIGHT 0x0008
#define PAD_START 0x0010
#define PAD_BACK 0x0020
#define PAD_LB 0x0100
#define PAD_RB 0x0200
#define PAD_A 0x1000
#define PAD_B 0x2000
#define PAD_X 0x4000
#define PAD_Y 0x8000

typedef struct
{
    DWORD packet;
    WORD buttons;
    BYTE leftTrigger, rightTrigger;
    SHORT lx, ly, rx, ry;
} PadXState;
typedef DWORD(WINAPI * XInputGetStateFn)(DWORD, PadXState *);

typedef struct
{
    DWORD size, flags, x, y, z, r, u, v, buttons, buttonNumber, pov, reserved1, reserved2;
} PadJoyInfo;   // JOYINFOEX
typedef UINT(WINAPI * JoyGetNumDevsFn)(void);
typedef UINT(WINAPI * JoyGetPosExFn)(UINT, PadJoyInfo *);
typedef UINT(WINAPI * JoyGetDevCapsFn)(UINT_PTR, void *, UINT);

static XInputGetStateFn g_xinput;
static JoyGetNumDevsFn g_joyCount;
static JoyGetPosExFn g_joyPos;
static JoyGetDevCapsFn g_joyCaps;
static WORD g_padHeld;          // the buttons down at the last poll
static DWORD g_padRepeatAt;     // when a held direction moves again
static int g_padJoyVendor[16];  // each winmm joystick's maker (0: not looked at yet, -1: unknown)

static void PadLoad(void)
{
    HMODULE x = LoadLibraryW(L"xinput1_4.dll");
    if (!x)
    {
        x = LoadLibraryW(L"xinput9_1_0.dll");
    }
    if (x)
    {
        g_xinput = (XInputGetStateFn)(void (*)(void))GetProcAddress(x, "XInputGetState");
    }
    HMODULE w = LoadLibraryW(L"winmm.dll");
    if (w)
    {
        g_joyCount = (JoyGetNumDevsFn)(void (*)(void))GetProcAddress(w, "joyGetNumDevs");
        g_joyPos = (JoyGetPosExFn)(void (*)(void))GetProcAddress(w, "joyGetPosEx");
        g_joyCaps = (JoyGetDevCapsFn)(void (*)(void))GetProcAddress(w, "joyGetDevCapsW");
    }
}

static WORD PadStick(int x, int y, int dead)
{
    WORD b = 0;
    if (x < -dead) b |= PAD_LEFT;
    if (x > dead) b |= PAD_RIGHT;
    if (y < -dead) b |= PAD_DOWN;
    if (y > dead) b |= PAD_UP;
    return b;
}

// Every connected controller's buttons together, in XInput's bits.
static WORD PadRead(void)
{
    WORD all = 0;
    int xinput = 0;
    for (DWORD i = 0; g_xinput && i < 4; i++)
    {
        PadXState s;
        if (g_xinput(i, &s) == ERROR_SUCCESS)
        {
            xinput = 1;
            all |= s.buttons | PadStick(s.lx, s.ly, 16000);
        }
    }
    // An XInput controller shows up in winmm too: read winmm only when there is none.
    if (xinput || !g_joyCount || !g_joyPos)
    {
        return all;
    }
    UINT count = g_joyCount();
    for (UINT i = 0; i < count && i < 16; i++)
    {
        PadJoyInfo j;
        ZeroMemory(&j, sizeof j);
        j.size = sizeof j;
        j.flags = 0xFF;   // JOY_RETURNALL
        if (g_joyPos(i, &j) != 0)
        {
            g_padJoyVendor[i] = 0;
            continue;
        }
        if (!g_padJoyVendor[i])
        {
            BYTE caps[1024];   // JOYCAPSW, of which only the maker (wMid, first) is read
            g_padJoyVendor[i] = g_joyCaps && g_joyCaps(i, caps, 728) == 0 ? *(WORD *)caps : -1;
        }
        DWORD b = j.buttons;
        WORD pad = PadStick((int)j.x - 32767, 32767 - (int)j.y, 16000);
        if (j.pov != 0xFFFF && j.pov <= 36000)
        {
            DWORD p = j.pov;
            if (p >= 31500 || p <= 4500) pad |= PAD_UP;
            if (p >= 4500 && p <= 13500) pad |= PAD_RIGHT;
            if (p >= 13500 && p <= 22500) pad |= PAD_DOWN;
            if (p >= 22500 && p <= 31500) pad |= PAD_LEFT;
        }
        if (g_padJoyVendor[i] == 0x054C)
        {
            // PlayStation: Square, Cross, Circle, Triangle, L1, R1, L2, R2, Share, Options.
            if (b & 0x002) pad |= PAD_A;
            if (b & 0x004) pad |= PAD_B;
            if (b & 0x001) pad |= PAD_X;
            if (b & 0x008) pad |= PAD_Y;
            if (b & 0x100) pad |= PAD_BACK;
            if (b & 0x200) pad |= PAD_START;
        }
        else if (g_padJoyVendor[i] == 0x057E)
        {
            // Nintendo: B, A, Y, X, L, R, ZL, ZR, Minus, Plus. A (on the right) picks.
            if (b & 0x002) pad |= PAD_A;
            if (b & 0x001) pad |= PAD_B;
            if (b & 0x008) pad |= PAD_X;
            if (b & 0x004) pad |= PAD_Y;
            if (b & 0x100) pad |= PAD_BACK;
            if (b & 0x200) pad |= PAD_START;
        }
        else
        {
            // Most others: A, B, X, Y, LB, RB, Back, Start.
            if (b & 0x001) pad |= PAD_A;
            if (b & 0x002) pad |= PAD_B;
            if (b & 0x004) pad |= PAD_X;
            if (b & 0x008) pad |= PAD_Y;
            if (b & 0x040) pad |= PAD_BACK;
            if (b & 0x080) pad |= PAD_START;
        }
        if (b & 0x010) pad |= PAD_LB;
        if (b & 0x020) pad |= PAD_RB;
        all |= pad;
    }
    return all;
}

static void PadKeys(const WORD * keys, int count)
{
    INPUT in[8];
    int n = 0;
    for (int i = 0; i < count && n < 8; i++)
    {
        ZeroMemory(&in[n], sizeof in[n]);
        in[n].type = INPUT_KEYBOARD;
        in[n].ki.wVk = keys[i];
        n++;
    }
    for (int i = count - 1; i >= 0 && n < 8; i--)
    {
        ZeroMemory(&in[n], sizeof in[n]);
        in[n].type = INPUT_KEYBOARD;
        in[n].ki.wVk = keys[i];
        in[n].ki.dwFlags = KEYEVENTF_KEYUP;
        n++;
    }
    SendInput(n, in, sizeof in[0]);
}

static void PadKey(WORD key)
{
    PadKeys(&key, 1);
}

static void PadPoll(void)
{
    // Only while one of this program's windows is in front: the setup window, a message it
    // shows, or a file picker. Not while the player is in another program.
    HWND front = GetForegroundWindow();
    DWORD pid = 0;
    if (!front || (GetWindowThreadProcessId(front, &pid), pid != GetCurrentProcessId()))
    {
        g_padHeld = PadRead();   // buttons already down when coming back do nothing
        return;
    }
    WORD now = PadRead(), pressed = now & ~g_padHeld;
    WORD dirs = now & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT);
    DWORD tick = GetTickCount();
    if (dirs && !(pressed & dirs) && (LONG)(tick - g_padRepeatAt) >= 0)
    {
        pressed |= dirs;   // held: again every so often
        g_padRepeatAt = tick + 120;
    }
    else if (pressed & dirs)
    {
        g_padRepeatAt = tick + 400;
    }
    g_padHeld = now;
    if (!pressed)
    {
        return;
    }
    int mine = front == g_win;
    static const WORD backTab[] = {VK_SHIFT, VK_TAB}, parent[] = {VK_MENU, VK_UP};
    if (pressed & (PAD_UP | PAD_LEFT))
    {
        if (mine)
        {
            PadKeys(backTab, 2);
        }
        else
        {
            PadKey(pressed & PAD_UP ? VK_UP : VK_LEFT);
        }
    }
    if (pressed & (PAD_DOWN | PAD_RIGHT))
    {
        PadKey(!mine ? (pressed & PAD_DOWN ? VK_DOWN : VK_RIGHT) : VK_TAB);
    }
    if (pressed & PAD_LB)
    {
        PadKeys(backTab, 2);
    }
    if (pressed & PAD_RB)
    {
        PadKey(VK_TAB);
    }
    if (pressed & PAD_A)
    {
        if (!mine)
        {
            PadKey(VK_RETURN);
        }
        else
        {
            int id = GetDlgCtrlID(GetFocus());
            if (id == IDC_GAME || id == IDC_UPDATE)
            {
                // A text box: its Browse... (typing a path needs a keyboard anyway).
                PostMessageW(g_win, WM_COMMAND, MAKEWPARAM(id == IDC_GAME ? IDC_GAME_BROWSE : IDC_UPDATE_BROWSE,
                                                           BN_CLICKED), 0);
            }
            else if (id != IDC_STATUS)
            {
                PadKey(VK_SPACE);   // presses the focused button or picks the choice
            }
        }
    }
    if (pressed & PAD_B)
    {
        PadKey(VK_ESCAPE);
    }
    if (pressed & PAD_START)
    {
        if (mine)
        {
            PostMessageW(g_win, WM_COMMAND, MAKEWPARAM(IDC_GO, BN_CLICKED), 0);
        }
        else
        {
            PadKey(VK_RETURN);
        }
    }
    if ((pressed & PAD_Y) && !mine)
    {
        PadKeys(parent, 2);
    }
}

static LRESULT CALLBACK SetupProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_COMMAND:
    {
        int id = LOWORD(wParam), code = HIWORD(wParam);
        if ((id == IDC_PS4 || id == IDC_SWITCH) && code == BN_CLICKED)
        {
            ShowKind();
            Check(0);
        }
        else if ((id == IDC_GAME || id == IDC_UPDATE) && code == EN_KILLFOCUS)
        {
            if (id == IDC_GAME)
            {
                // A typed or pasted folder sets the kind of copy too, as a picked one does.
                wchar_t game[LONG_PATH], update[LONG_PATH];
                Folders(game, update);
                GuessKind(game);
            }
            Check(0);
        }
        else if (id == IDC_GAME_BROWSE || id == IDC_UPDATE_BROWSE)
        {
            Browse(id == IDC_GAME_BROWSE ? IDC_GAME : IDC_UPDATE, PICK_FOLDER);
        }
        else if (id == IDC_GAME_NUP)
        {
            Browse(IDC_GAME, IsSwitch() ? PICK_NUP : PICK_ZAR);
        }
        else if (id == IDC_UPDATE_ZAR)
        {
            Browse(IDC_UPDATE, PICK_ZAR);
        }
        else if (id == IDC_LOG)
        {
            // In Notepad: a .log file may have no program set to open it ("Select an app").
            wchar_t quoted[LONG_PATH + 2];
            _snwprintf(quoted, LONG_PATH + 2, L"\"%ls\"", g_log);
            ShellExecuteW(hwnd, L"open", L"notepad.exe", quoted, NULL, SW_SHOWNORMAL);
        }
        else if (id == IDC_STEAM)
        {
            SteamShortcut(0, NULL);
        }
        else if (id == IDC_GO || id == IDOK)
        {
            if (g_state == RUNNING)
            {
                AskStop();
            }
            else if (g_state == BUILT)
            {
                g_play = 1;
                DestroyWindow(hwnd);
            }
            else
            {
                Start();
            }
        }
        else if (id == IDC_CLOSE || id == IDCANCEL)
        {
            SendMessageW(hwnd, WM_CLOSE, 0, 0);
        }
        return 0;
    }
    case WM_APP_CHECKED:
    {
        Result * r = (Result *)lParam;
        if ((LONG)wParam == g_checks && g_state != RUNNING)
        {
            Text t = {0};
            if (r->ok)
            {
                Add(&t, L"Your copy looks right: ");
                Add(&t, r->text);
                Add(&t, L".\n\nPress Set up to build the game.");
            }
            else
            {
                Add(&t, r->field == IDC_UPDATE ? L"The update folder: " : L"");
                Add(&t, r->text);
            }
            Status(t.s ? t.s : L"");
            free(t.s);
        }
        free(r->text);
        free(r);
        return 0;
    }
    case WM_APP_PROGRESS:
    {
        wchar_t * text = (wchar_t *)lParam;
        if (g_state == RUNNING)
        {
            SendMessageW(Item(IDC_BAR), PBM_SETPOS, wParam, 0);
            if (text && *text)
            {
                SetWindowTextW(Item(IDC_STEP), text);
            }
        }
        free(text);
        return 0;
    }
    case WM_APP_DONE:
    {
        Result * r = (Result *)lParam;
        g_state = r->ok ? BUILT : IDLE;
        if (r->ok)
        {
            SendMessageW(Item(IDC_BAR), PBM_SETPOS, 1000, 0);
            SetWindowTextW(Item(IDC_STEP), L"Ready to play");
            Status(L"The game is built. Press Play to start it. From now on, double-click NSD3Recomp.exe to play.");
            SetWindowTextW(Item(IDC_GO), L"Play");
            ShowWindow(Item(IDC_STEAM), SW_SHOW);
            EnableWindow(Item(IDC_GO), TRUE);
            SetFocus(Item(IDC_GO));
        }
        else
        {
            Enable(1);
            ShowKind();
            Status(r->text);
            SetWindowTextW(Item(IDC_STEP), g_stopped ? L"Stopped" : L"The setup stopped");
            ShowWindow(Item(IDC_LOG), SW_SHOW);
            SetWindowTextW(Item(IDC_GO), L"Set up");
            g_checked[0][0] = 0;   // check again when a folder is changed
            if (r->field)
            {
                SetFocus(Item(r->field));
            }
        }
        free(r->text);
        free(r);
        return 0;
    }
    case WM_TIMER:
        if (wParam == PAD_TIMER)
        {
            PadPoll();
        }
        return 0;
    case WM_CLOSE:
        if (g_state == RUNNING && !AskStop())
        {
            return 0;
        }
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_CTLCOLORSTATIC:
        // The labels and the read-only status box on the window's own colour.
        SetBkColor((HDC)wParam, GetSysColor(COLOR_BTNFACE));
        SetTextColor((HDC)wParam, GetSysColor(COLOR_WINDOWTEXT));
        return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// The themed look of the common controls (comctl32 6), without a manifest in the program: the
// one Windows keeps in shell32.dll for this.
static void UseVisualStyles(void)
{
    ACTCTXW ctx;
    ZeroMemory(&ctx, sizeof ctx);
    ctx.cbSize = sizeof ctx;
    ctx.dwFlags = ACTCTX_FLAG_RESOURCE_NAME_VALID;
    ctx.lpSource = L"shell32.dll";
    ctx.lpResourceName = MAKEINTRESOURCEW(124);
    wchar_t system[MAX_PATH];
    if (GetSystemDirectoryW(system, MAX_PATH))
    {
        ctx.dwFlags |= ACTCTX_FLAG_ASSEMBLY_DIRECTORY_VALID;
        ctx.lpAssemblyDirectory = system;
    }
    HANDLE handle = CreateActCtxW(&ctx);
    ULONG_PTR cookie;
    if (handle != INVALID_HANDLE_VALUE)
    {
        ActivateActCtx(handle, &cookie);
    }
}

// Returns 1 when the game was built and the player pressed Play.
static int SetupWindow(void)
{
    UseVisualStyles();
    INITCOMMONCONTROLSEX icc = {sizeof icc, ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    SetProcessDPIAware();
    HDC screen = GetDC(NULL);
    g_dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(NULL, screen);
    NONCLIENTMETRICSW metrics;
    ZeroMemory(&metrics, sizeof metrics);
    metrics.cbSize = sizeof metrics;
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0);
    g_font = CreateFontIndirectW(&metrics.lfMessageFont);

    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = SetupProc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    wc.lpszClassName = L"NSD3RecompSetup";
    wc.hIcon = LoadIconW(NULL, (LPCWSTR)IDI_APPLICATION);
    RegisterClassW(&wc);
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rect = {0, 0, S(WIDTH), S(HEIGHT)};
    AdjustWindowRectEx(&rect, style, FALSE, WS_EX_CONTROLPARENT);
    int w = rect.right - rect.left, h = rect.bottom - rect.top;
    g_win = CreateWindowExW(WS_EX_CONTROLPARENT, wc.lpszClassName, L"Diablo III (NSD3Recomp) setup", style,
                            (GetSystemMetrics(SM_CXSCREEN) - w) / 2, (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h,
                            NULL, NULL, wc.hInstance, NULL);
    if (!g_win)
    {
        return 0;
    }
    Build();
    PadLoad();
    SetTimer(g_win, PAD_TIMER, 33, NULL);
    ShowWindow(g_win, SW_SHOWNORMAL);
    SetForegroundWindow(g_win);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0)
    {
        if (!IsDialogMessageW(g_win, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (g_job)
    {
        CloseHandle(g_job);   // ends a setup still running (KILL_ON_JOB_CLOSE)
    }
    CoUninitialize();
    return g_play;
}


// Whether the setup window can run here: the whole release unpacked, with its Python. Said in a
// message when it can't, as a double-click inside the zip in Explorer does (it unpacks only this
// program, into a temporary folder).
static int SetupReady(void)
{
    wchar_t python[LONG_PATH], temp[LONG_PATH];
    _snwprintf(python, LONG_PATH, L"%ls\\toolchain\\python\\python.exe", g_here);
    if (GetFileAttributesW(python) != INVALID_FILE_ATTRIBUTES)
    {
        return 1;
    }
    DWORD n = GetTempPathW(LONG_PATH, temp);
    if (n && _wcsnicmp(g_here, temp, n - 1) == 0)
    {
        Message(L"NSD3Recomp.exe was started from inside the zip.\n\n"
                L"Extract the whole zip first (right-click it > Extract All...) to a folder you can write to, such "
                L"as C:\\Games\\NSD3Recomp, then start NSD3Recomp.exe from that folder.");
    }
    else
    {
        Message(L"This release's Python is missing (toolchain\\python): download the release again and extract "
                L"the whole zip.");
    }
    return 0;
}

// After a game that did not end cleanly (tools/crash_report.py): its log gets an "exit:" line
// when it ended without writing a crash report (a fast-fail, a stack overflow), and after a
// crash the player is asked whether to report it, which opens a filled-in GitHub bug report
// in their browser. Nothing is sent from here.
static void CrashReport(const wchar_t * log, DWORD code)
{
    static wchar_t python[LONG_PATH], script[LONG_PATH], arg[LONG_PATH + 16], line[32768];
    _snwprintf(python, LONG_PATH, L"%ls\\toolchain\\python\\python.exe", g_here);
    _snwprintf(script, LONG_PATH, L"%ls\\src\\recomp\\tools\\crash_report.py", g_here);
    if (GetFileAttributesW(python) == INVALID_FILE_ATTRIBUTES || GetFileAttributesW(script) == INVALID_FILE_ATTRIBUTES)
    {
        return;
    }
    line[0] = 0;
    AppendArg(line, 32768, python);
    AppendArg(line, 32768, script);
    _snwprintf(arg, LONG_PATH + 16, L"--log=%ls", log);
    AppendArg(line, 32768, arg);
    _snwprintf(arg, LONG_PATH + 16, L"--code=%lu", (unsigned long)code);
    AppendArg(line, 32768, arg);
    _snwprintf(arg, LONG_PATH + 16, L"--data=%ls", g_data);
    AppendArg(line, 32768, arg);
    AppendArg(line, 32768, L"--ask");
    SetEnvironmentVariableW(L"PYTHONUTF8", L"1");
    SetEnvironmentVariableW(L"PYTHONDONTWRITEBYTECODE", L"1");
    Run(python, line, g_here, NULL, NULL);
}

// Adds this program to Steam (tools/steam_shortcut.py), passing on the --portrait= and such
// options it was given, and shows what the tool said. Its output is kept in
// <data>\logs\steam-shortcut.log.
static int SteamShortcut(int argc, wchar_t ** argv)
{
    static wchar_t python[LONG_PATH], script[LONG_PATH], arg[LONG_PATH + 32], log[LONG_PATH], line[32768];
    _snwprintf(python, LONG_PATH, L"%ls\\toolchain\\python\\python.exe", g_here);
    _snwprintf(script, LONG_PATH, L"%ls\\src\\recomp\\tools\\steam_shortcut.py", g_here);
    if (GetFileAttributesW(python) == INVALID_FILE_ATTRIBUTES || GetFileAttributesW(script) == INVALID_FILE_ATTRIBUTES)
    {
        Message(L"This release's Python or tools are missing: download the release again and extract the whole zip.");
        return 1;
    }
    line[0] = 0;
    AppendArg(line, 32768, python);
    AppendArg(line, 32768, script);
    _snwprintf(arg, LONG_PATH + 32, L"--data=%ls", g_baseData);
    AppendArg(line, 32768, arg);
    GetModuleFileNameW(NULL, arg, LONG_PATH);
    {
        static wchar_t exe[LONG_PATH + 8];
        _snwprintf(exe, LONG_PATH + 8, L"--exe=%ls", arg);
        AppendArg(line, 32768, exe);
    }
    static const wchar_t * const passed[] = {L"--portrait=", L"--wide=", L"--hero=", L"--logo=", L"--icon=",
                                             L"--launch-options=", L"--steam=", L"--user=", L"--name="};
    for (int i = 1; i < argc; i++)
    {
        for (size_t k = 0; k < sizeof passed / sizeof passed[0]; k++)
        {
            if (StartsWith(argv[i], passed[k]))
            {
                AppendArg(line, 32768, argv[i]);
            }
        }
    }
    _snwprintf(log, LONG_PATH, L"%ls\\logs", g_baseData);
    CreateDirectoryW(g_baseData, NULL);
    CreateDirectoryW(log, NULL);
    _snwprintf(log, LONG_PATH, L"%ls\\logs\\steam-shortcut.log", g_baseData);
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE out = CreateFileW(log, GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, NULL);
    SetEnvironmentVariableW(L"PYTHONUTF8", L"1");
    SetEnvironmentVariableW(L"PYTHONDONTWRITEBYTECODE", L"1");
    HCURSOR cursor = SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_WAIT));
    DWORD code = Run(python, line, g_here, out == INVALID_HANDLE_VALUE ? NULL : out,
                     out == INVALID_HANDLE_VALUE ? NULL : out);
    SetCursor(cursor);
    if (out != INVALID_HANDLE_VALUE)
    {
        CloseHandle(out);
    }
    char * said = ReadSmall(log);
    wchar_t * text = said ? FromUtf8(said, (int)strlen(said)) : NULL;
    free(said);
    if (g_notStarted || !text || !*text)
    {
        Message(L"Adding the game to Steam did not work: Python could not be started.");
    }
    else
    {
        MessageBoxW(g_win, text, L"Diablo III (NSD3Recomp)", MB_OK | (code == 0 ? MB_ICONINFORMATION : MB_ICONWARNING));
    }
    free(text);
    return (int)code;
}

static int Play(int argc, wchar_t ** argv)
{
    static wchar_t exe[LONG_PATH], logs[LONG_PATH], log[LONG_PATH], older[LONG_PATH], newer[LONG_PATH], line[32768];
    _snwprintf(exe, LONG_PATH, L"%ls\\build\\d3.exe", g_data);
    static wchar_t built[1024];
    int by = BuiltBy(built, 1024);
    int launcher = GetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", NULL, 0) != 0;
    if (GetFileAttributesW(exe) != INVALID_FILE_ATTRIBUTES && by == BUILT_BY_OTHER && !launcher)
    {
        // A new release unpacked beside the old one's data (docs/INSTALL.md, "Updating to a new
        // release"): its fixes are in its source, so the game is built again before it is played,
        // as NSD3Recomp.sh does. The setup window has the last setup's folders filled in.
        // (RecompLauncher runs the setup step itself after an update.)
        static wchar_t text[2048], was[1024];
        wchar_t * release = ReleaseText();
        OneLine(*built ? built : L"an unknown release", was, 1024);
        wchar_t * end = release ? wcschr(release, L'\n') : NULL;
        if (end)
        {
            *end = 0;
        }
        wchar_t * old = wcschr(was, L';');
        if (old)
        {
            *old = 0;
        }
        _snwprintf(text, 2048,
                   L"This is %ls, but the game in\n%ls\nwas built by %ls.\n\n"
                   L"The game needs building again to get this release's fixes. The setup window opens next, with "
                   L"your folders filled in: press Set up. It is quicker than the first setup, as your converted "
                   L"files are kept.",
                   release ? release : L"a new release", g_data, was);
        free(release);
        Message(text);
        if (!SetupReady() || !SetupWindow())
        {
            return 1;
        }
        by = BuiltBy(built, 1024);
    }
    static wchar_t missing[LONG_PATH];
    if (GetFileAttributesW(exe) != INVALID_FILE_ATTRIBUTES && !launcher && CopyMoved(missing, LONG_PATH))
    {
        // The player's copy was moved or deleted since setup (issue #132): the setup window, with
        // the last setup's folders filled in, to pick where it is now.
        static wchar_t text[LONG_PATH + 1024];
        _snwprintf(text, LONG_PATH + 1024,
                   L"Your game copy is no longer where it was set up from:\n%ls\nis missing.\n\n"
                   L"The game reads its archives from your copy, so it can't start without it. The setup window "
                   L"opens next: pick the folders where your copy is now and press Set up. Your converted files "
                   L"are kept.",
                   missing);
        Message(text);
        if (!SetupReady() || !SetupWindow())
        {
            return 1;
        }
        by = BuiltBy(built, 1024);
    }
    if (GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES && !launcher)
    {
        // The setup window. Closed without Play (or not able to open, which it says): exit.
        if (!SetupReady() || !SetupWindow())
        {
            return 1;
        }
    }
    else if (GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES)
    {
        wchar_t text[LONG_PATH + 512];
        _snwprintf(text, LONG_PATH + 512,
                   L"The game is not built yet (no %ls).\n\n"
                   L"Set it up from RecompLauncher with your PS4 or Switch copy, or run:\n"
                   L"NSD3Recomp.exe --prepare --game=<your PS4 game folder> --update=<its update folder>\n"
                   L"NSD3Recomp.exe --prepare --game=<your extracted Switch game, or its .nup>\n\n"
                   L"The README says more.", exe);
        Message(text);
        return 1;
    }
    Default(L"D3_GAME_DIR", L"work\\game");
    Default(L"D3_SAVE_DIR", L"saves");
    Default(L"D3_SNO_DIR", L"pack");
    // A Switch build has no PS4 shaders: without the folder, the game uses the Switch's own.
    static wchar_t ps4Shaders[LONG_PATH];
    _snwprintf(ps4Shaders, LONG_PATH, L"%ls\\work\\shaders", g_data);
    if (GetFileAttributesW(ps4Shaders) != INVALID_FILE_ATTRIBUTES)
    {
        Default(L"D3_PS4_SHADERS", L"work\\shaders");
    }
    Default(L"D3_SHADER_CACHE", L"cache\\shaders");

    // The last four runs' output.
    _snwprintf(logs, LONG_PATH, L"%ls\\logs", g_data);
    CreateDirectoryW(logs, NULL);
    for (int i = 3; i >= 1; i--)
    {
        _snwprintf(newer, LONG_PATH, i == 1 ? L"%ls\\d3.log" : L"%ls\\d3-%d.log", logs, i - 1);
        _snwprintf(older, LONG_PATH, L"%ls\\d3-%d.log", logs, i);
        MoveFileExW(newer, older, MOVEFILE_REPLACE_EXISTING);
    }
    _snwprintf(log, LONG_PATH, L"%ls\\d3.log", logs);
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE out = CreateFileW(log, GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, NULL);
    if (out != INVALID_HANDLE_VALUE)
    {
        // Which release this is and which one built the game, so a report shows what ran.
        static wchar_t head[4096], mine[1024], theirs[1024];
        wchar_t * release = ReleaseText();
        OneLine(release ? release : L"not a release (a checkout's own build)", mine, 1024);
        OneLine(*built ? built : L"unknown (no built.txt)", theirs, 1024);
        _snwprintf(head, 4096, L"release: %ls\r\nrelease: the game was built by %ls%ls\r\n", mine,
                   by == BUILT_BY_THIS ? L"this release" : theirs,
                   by == BUILT_BY_OTHER ? L" (an older build: run NSD3Recomp.exe --setup to build it again)" : L"");
        free(release);
        WriteUtf8(out, head);
    }
    DWORD code = ListCopy(argc, argv, out == INVALID_HANDLE_VALUE ? NULL : out);
    if (code != 0)
    {
        if (out != INVALID_HANDLE_VALUE)
        {
            CloseHandle(out);
        }
        Message(L"Could not read your game's archives from your copy: it was moved or deleted since setup, or is not "
                L"the whole copy. d3.log (in the logs folder) says why. Put the copy back, or pick where it "
                L"is now and run the setup again.");
        return (int)code;
    }
    TranslateShaders(out == INVALID_HANDLE_VALUE ? NULL : out);

    line[0] = 0;
    AppendArg(line, 32768, exe);
    for (int i = 1; i < argc; i++)
    {
        if (!StartsWith(argv[i], L"--data=") && !StartsWith(argv[i], L"--game=") && !StartsWith(argv[i], L"--update=")
            && wcscmp(argv[i], L"--setup") != 0)
        {
            AppendArg(line, 32768, argv[i]);
        }
    }
    // The game's "Restart now" (src/host/restart.cpp) ends with this code once it has saved;
    // it is started again, into the same log.
    SetEnvironmentVariableW(L"NSD3RECOMP_RESTART_CODE", L"75");
    while ((code = Run(exe, line, g_data, out == INVALID_HANDLE_VALUE ? NULL : out,
                       out == INVALID_HANDLE_VALUE ? NULL : out)) == 75)
    {
    }
    if (out != INVALID_HANDLE_VALUE)
    {
        CloseHandle(out);
    }
    // Only a game that could not be started: one ended from outside (Task Manager) also exits
    // with -1, and is not an error to report.
    if (g_notStarted)
    {
        Message(L"The game could not be started.");
        return 1;
    }
    if (code != 0 && out != INVALID_HANDLE_VALUE)
    {
        CrashReport(log, code);
    }
    return (int)code;
}

// RecompLauncher's games list (recomplauncher.json, tools/release.py's prepare_games): each game
// starts with --data=<data>\<kind>. A launcher too old for the list starts with <data> itself,
// which then holds no build but games.txt: the first copy built there is played.
static void GameFolder(void)
{
    wchar_t path[LONG_PATH], kind[16] = L"";
    _snwprintf(path, LONG_PATH, L"%ls\\build\\d3.exe", g_data);
    if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES)
    {
        return;
    }
    _snwprintf(path, LONG_PATH, L"%ls\\games.txt", g_data);
    FILE * f = _wfopen(path, L"r");
    if (!f)
    {
        return;
    }
    if (fgetws(kind, 16, f))
    {
        kind[wcscspn(kind, L"\r\n")] = 0;
    }
    fclose(f);
    if ((wcscmp(kind, L"switch") == 0 || wcscmp(kind, L"ps4") == 0) && wcslen(g_data) + 8 < LONG_PATH)
    {
        wcscat(g_data, L"\\");
        wcscat(g_data, kind);
    }
}

int wmain(int argc, wchar_t ** argv)
{
    GetModuleFileNameW(NULL, g_here, LONG_PATH);
    wchar_t * slash = wcsrchr(g_here, L'\\');
    if (slash)
    {
        *slash = 0;
    }
    int prepare = 0, setup = 0, steam = 0;
    g_data[0] = 0;
    for (int i = 1; i < argc; i++)
    {
        if (wcscmp(argv[i], L"--prepare") == 0 || wcscmp(argv[i], L"--android") == 0)
        {
            prepare = 1;
        }
        else if (wcscmp(argv[i], L"--setup") == 0)
        {
            setup = 1;
        }
        else if (wcscmp(argv[i], L"--steam-shortcut") == 0)
        {
            steam = 1;
        }
        else if (StartsWith(argv[i], L"--data="))
        {
            wcsncpy(g_data, argv[i] + 7, LONG_PATH - 1);
        }
    }
    // RecompLauncher fills in {data} in start.args but not in a game's own args (games[].args), so
    // under its games list each game arrives with --data={data}/<kind> as written in
    // recomplauncher.json. The {data} is RECOMPLAUNCHER_DATA, which it does set.
    if (StartsWith(g_data, L"{data}"))
    {
        wchar_t base[LONG_PATH], rest[LONG_PATH];
        if (!GetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", base, LONG_PATH))
        {
            _snwprintf(base, LONG_PATH, L"%ls\\recompdata", g_here);
        }
        wcsncpy(rest, g_data + 6, LONG_PATH - 1);
        rest[LONG_PATH - 1] = 0;
        for (wchar_t * c = rest; *c; c++)
        {
            if (*c == L'/')
            {
                *c = L'\\';
            }
        }
        _snwprintf(g_data, LONG_PATH, L"%ls%ls", base, rest);
        g_data[LONG_PATH - 1] = 0;
    }
    if (!g_data[0] && !GetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", g_data, LONG_PATH))
    {
        _snwprintf(g_data, LONG_PATH, L"%ls\\recompdata", g_here);
    }
    if (prepare)
    {
        return Prepare(argc, argv);
    }
    wcscpy(g_baseData, g_data);
    if (steam)
    {
        return SteamShortcut(argc, argv);
    }
    GameFolder();
    if (setup && !(SetupReady() && SetupWindow()))
    {
        return 1;
    }
    return Play(argc, argv);
}

// -mwindows with -municode wants wWinMain; hand over to wmain with the parsed arguments.
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR command, int show)
{
    (void)instance;
    (void)previous;
    (void)command;
    (void)show;
    int argc = 0;
    wchar_t ** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    return wmain(argc, argv);
}
