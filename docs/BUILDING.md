# Building from source

Players don't need this page: a [release](https://github.com/loremipsum1077/NSD3Recomp/releases)
or [RecompLauncher](https://recomplauncher.com/game/nsd3recomp) builds the game for you
([INSTALL.md](INSTALL.md)). This page is for changing the game or the port.

## Branches

- **`dev`**: 2.7.7, built from the decomp's `dev` branch. All work happens here.
- **`2.6.2`**: builds the cartridge version 2.6.2 from the decomp's `2.6.2` branch. It is
  kept as it is and changes only if 2.6.2 itself needs a fix.

## What is and is not in this repository

In: the build system, the platform layer that replaces the Switch SDK (system
services, graphics, audio, input), compatibility headers, and tools.

Not in, ever: game data, original executables, keys, or Nintendo SDK files. You
supply data from your own copy of the game in `game/`, which git ignores. The
decompiled game source also stays in its own repository and is referenced by path.

## Layout

| Path | Purpose |
|---|---|
| `src/host/` | Program entry, window, main loop, crash reporter |
| `src/nn/` | The Switch SDK services the game calls (`os`, `fs`, `hid`, `account`, ...), on the desktop |
| `src/gfx/` | The NVN graphics driver: `metal/` (macOS) and `vulkan/` (Windows, Linux) draw, `null/` draws nothing |
| `src/audio/` | The FMOD functions the game uses, on a software mixer through SDL |
| `src/libc/`, `src/replace/` | Switch libc pieces and functions the decomp has no source for |
| `src/compat/` | Headers that let the decomp compile with a host compiler |
| `src/shader/` | Switch GPU instruction table used by the shader translator |
| `cmake/` | Build helpers, including how the decomp is located and how mods patch it |
| `config/` | Data symbols to extract from the dump; the list of mods |
| `tools/` | Shader translator, mods page, data extraction, progress meters, the 1.0 arena porter (`port10/`), the PS4 pack (`ps4/`), the showcase capture scripts (`showcase/`) |
| `docs/` | [Installing](INSTALL.md), [mods](MODS.md), [roadmap](ROADMAP.md), [architecture](ARCHITECTURE.md), [shaders](SHADERS.md), [PS4 only](PS4-ONLY.md), [Linux and Steam Deck](LINUX.md), [LAN play](LAN-COOP.md) |
| `game/` | **Ignored by git.** Your game dump |
| `save/`, `cache/` | **Ignored by git.** Save files; captured and translated shaders |
| `build/` | **Ignored by git.** Build output |

## Your game files

The build needs a Switch copy updated to 2.7.7, extracted into one folder holding
`exefs/` and `romfs/`: [INSTALL.md](INSTALL.md#getting-a-switch-copy) says how. To build from
a PS4 copy alone, see [PS4-ONLY.md](PS4-ONLY.md); for Linux, [LINUX.md](LINUX.md).

<details>
<summary>The 2.6.2 cartridge dump (optional, for decomp work)</summary>

Earlier setups also read the debug file of the **cartridge version 2.6.2.52309** (no updates
installed; the title screen shows `C2.6.2.52309`). Playing doesn't need it: without it the
build works out data sizes itself. If you have it, extract it into `game/exefs/` and
`game/romfs/`; the build then takes its data sizes from it, and the decomp can check it with
`python3 -B tools/verify_original_inputs.py --input-root ../NSD3Recomp/game` (run from the
decomp checkout).

</details>

## The easy way

This is how to play from a **Switch** copy. Get your game files first ([Getting the game
files](INSTALL.md#getting-a-switch-copy); the game updated to 2.7.7 is all this needs). Then:

```sh
git clone https://github.com/loremipsum1077/NSD3Recomp
```

and in that folder double-click **`Diablo III.command`** on macOS (**`Diablo III.bat`** on
Windows, `./diablo3.sh` on Linux). On Windows and Linux, install the build tools first
([Windows tools](#windows-tools); Linux: [LINUX.md](LINUX.md)). The command opens a page
in your browser, served from this computer only, that does each step for you:

1. **Tools**: checks for the compilers and libraries the build needs. On macOS it installs
   the missing ones with Homebrew. Apple's command line tools and Homebrew itself ask for
   your password, so the page tells you how to get them.
2. **Your game files**: choose the folder holding your extracted 2.7.7 game (`exefs/` and
   `romfs/`), or your PS4 copy ([PS4-ONLY.md](PS4-ONLY.md)). Nothing from the game is
   downloaded.
3. **The decomp**: an NSDiablo3Decomp checkout is used where the build would find one
   (next to this folder, or `D3_DECOMP_DIR`). Otherwise the page downloads it from GitHub
   into `extern/NSDiablo3Decomp` (about 110 MB), and its Update button keeps it current.
4. **Game data**: the decomp's private inputs, made once from your 2.7.7 program, with no
   2.6.2 dump (`bootstrap_game_data.py --only 2.7.7`, then the protobuf bindings with
   protoc 2.6.0 built from Google's release).
5. **Build** the game.
6. **Graphics**: the game is started once in a hidden window so that it meets its first
   shaders, which are then translated. After each game, the new shaders it met are
   translated, and they draw from the next start.

**Set up everything** does every step not done yet, in order; the first time takes about
half an hour. After that the page says **Ready to play**, and it is where you start the
game from. Mods are chosen in the game (the pause menu's **Mods**). The page's choices are
kept in `build/installer.json`, and `tools/installer.py` is the program behind it.

Built for macOS first. On Windows and Linux the page checks the tools and does every
other step, but you install the tools yourself ([Windows tools](#windows-tools); Linux: [LINUX.md](LINUX.md)).

## By hand

1. Check out NSDiablo3Decomp next to this repository (`../NSDiablo3Decomp`), or point
   `D3_DECOMP_DIR` at it.
2. Put your 2.7.7 game folder (`exefs/` and `romfs/`, see
   [Getting the game files](INSTALL.md#getting-a-switch-copy)) at `game/2.7.7/`. The build reads
   its program, and the game reads its data from `game/2.7.7/romfs/` when it runs.
3. Generate the decomp's private inputs (the 2.7.7 program as an ELF, game Protobuf
   bindings and data tables) from it, once, in the decomp checkout. These are the steps the
   page runs, and the decomp's
   [AGENTS.md](https://github.com/loremipsum1077/NSDiablo3Decomp/blob/dev/AGENTS.md#2-generate-the-game-data-from-277-alone)
   explains them:

```sh
cd ../NSDiablo3Decomp
python3 tools/bootstrap_game_data.py --only 2.7.7 ../NSD3Recomp/game/2.7.7
python3 -c "import sys, pathlib; sys.path.insert(0, 'tools'); from game_protoc import build_protoc; print(build_protoc(pathlib.Path('build')))"
python3 tools/bootstrap_protobuf.py
cd ../NSD3Recomp
```

4. Build (`-DD3_SIZE_HINTS=` because there is no 2.6.2 debug file; leave it out if you put
   one in `game/romfs/`):

```sh
cmake --preset macos -DD3_SIZE_HINTS=
cmake --build build/macos
./build/macos/d3
```

Requires CMake 3.24+, Ninja, the Xcode command line tools, SDL2 and LLVM
(`brew install sdl2 llvm`; LLVM supplies the static C++ library the program links).

The first run draws nothing: the game's shaders have to be translated once.
Run the program for half a minute, quit, then:

```sh
python3 tools/shader_translate.py --cache cache/shaders-2.7.7
```

and run it again. Repeat when a new area shows missing objects.

## Windows tools

The [Windows release](INSTALL.md#windows) carries all of these. To build from a checkout
(with the page or by hand), put them in `build\win-tools\`, which git ignores. The page, the Mods
page and CMake look there; the same tools on `PATH` work too. These are the versions the release
ships:

| Folder in `build\win-tools\` | What to download | What is used |
|---|---|---|
| `llvm-mingw\` | [llvm-mingw 20261117](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261117), `llvm-mingw-20261117-ucrt-x86_64.zip` | the compiler: `llvm-mingw\llvm-mingw-20261117-ucrt-x86_64\bin` |
| `sdl2\` | [SDL 2.32.10](https://github.com/libsdl-org/SDL/releases/tag/release-2.32.10), `SDL2-devel-2.32.10-mingw.zip` | `sdl2\SDL2-2.32.10\cmake` |
| `vulkan-headers\` | [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers/tags) (vulkan-sdk-1.4.363.0), the source zip | `vulkan-headers\Vulkan-Headers-vulkan-sdk-1.4.363.0\include` |
| `glslang\` | [glslang 16.7.0](https://github.com/KhronosGroup/glslang/releases/tag/16.7.0), `glslang-16.7.0-windows-x86_64-release.zip` | `glslang\bin\glslang.exe` |
| `venv\` | made with Python, below: CMake, Ninja and numpy | `venv\Scripts` |

Unzip each into its folder as it comes (the first three keep their own top folder; glslang's zip
has `bin\` at its top). Then, in this folder, with [Python 3](https://www.python.org/downloads/)
installed:

```bat
py -3 -m venv build\win-tools\venv
build\win-tools\venv\Scripts\python.exe -m pip install "cmake<4" ninja -r requirements.txt
```

For PS4 files also install FFmpeg (the pack's sound conversion needs its ATRAC9 decoder), for
example `winget install Gyan.FFmpeg`, then start the page again so it sees the new `PATH`. The
Vulkan driver comes with your graphics card's driver: it needs Vulkan 1.3.

## Releases

`tools/release/` makes the release archives (`make_release.py`, `make_release_linux.py` and
`make_release_macos.py`, run by `.github/workflows/release.yml` for each `v*` tag, and as a
test build on every push to `dev`), and `tools/release.py` is their setup step. Each archive
holds this repository's and the decomp's source and every tool the build needs (THIRD-PARTY.txt
lists them and their licences), never game files or a built game.

## Useful switches

Environment variables: `D3_HEADLESS=1` (no window), `D3_LANGUAGE=fr` (a Switch
language code), `D3_PLAYER_NAME=...` (account nickname), `D3_HERO_NAME=...` (the
answer to the game's name prompt, with no dialog; `D3_HEADLESS`, `D3_INPUT_SCRIPT` and
`D3_MOUSE_SCRIPT` skip the dialog too), `D3_NAME_ENTRY_TRACE=1` (what the name dialog
asked and got), `D3_GAME_DIR`, `D3_SAVE_DIR` and
`D3_SHADER_CACHE` (other folders than `game/2.7.7/`, `save/2.7.7/` and
`cache/shaders-2.7.7/`),
`D3_NVN_TRACE=frames` or `all`,
`D3_INPUT_TRACE=1`, `D3_INPUT_SCRIPT="5:A 8:PLUS"` (press buttons at given seconds;
`LSUP` and the like push the left stick, `RSUP` and the like the right one;
`F1`-`F9` press those hotkeys once),
`D3_MOUSE_SCRIPT="40:left:0.5,0.4 45:move:0.3,0.3 50:right:0.6,0.5@2"` (with the Mouse
mod: click or move at a fraction of the window at given seconds, `@` holds that long;
the real pointer is ignored), `D3_MOUSE_TRACE=1` (what each click hit),
`D3_SCREENSHOT=file.png` with `D3_SCREENSHOT_FRAME=2500`, `D3_METAL_STATS=1`,
`D3_FS_TRACE=1`, `D3_TEXTURE_LIST=1`, `D3_DRAW_LOG=<frame>` and `D3_DRAW_SWEEP=<frame>,<n>`
(list a frame's draws; leave out a different slice of them each frame, to find the
one that draws wrongly), `D3_METAL_PIPELINES=1`, `D3_SHADER_SKIP=<hash>,...`, `D3_SOUND_STATS=1` (what was decoded or streamed, each room reverb, how loud the output and the reverb are),
`D3_SOUND_REVERB=0` (no room reverb), `D3_SOUND_EFFECTS=0` (no per-sound effects),
`D3_SOUND_DUMP=<directory>` (first decoded samples as WAV), `D3_NO_SOUND=1`,
`D3_INPUT_FILE=<file>` (press the button named on each line added to the file, while the
game runs: `echo A >> file`; a line `SHOT` saves the next frame as `<file>-<n>.png` on
Metal; while the name field is open, `TYPE <text>` types and `KEY BACKSPACE` (or `DELETE`,
`LEFT`, `RIGHT`, `HOME`, `END`, `RETURN`, `ESCAPE`) presses that key; `F1`-`F9` press those
hotkeys), `D3_WINDOW_HIDDEN=1` (a window that is never shown, so a test driven by
`D3_INPUT_FILE` and its screenshots runs without taking over the screen), `D3_LDN_PEERS`, `D3_LDN_PORT` and `D3_LDN_DATA_PORT` (LAN play,
[LAN-COOP.md](LAN-COOP.md#settings)), `D3_ONLINE_SERVER`, `D3_ONLINE_CODE`, `D3_SERVER_CODE`, `D3_SERVER_RELAY` and `D3_SERVER_UPNP` (online play
through a server, [ONLINE.md](ONLINE.md)).

`D3_WINDOWED=1` always starts in a window, and `0` full screen (otherwise the last choice:
Options > Video > **Windowed**, F11 or Cmd+F, kept as `windowed` in `mods.txt`). Three mods are on unless you build without them:
`D3_MOD_EXIT_GAME` (`-DD3_MOD_EXIT_GAME=OFF`) turns the Switch's unused "Quit Demo" entry into
the main menu's **Exit Game**, and `D3_MOD_NAME_ENTRY` (`-DD3_MOD_NAME_ENTRY=OFF`,
`src/mods/name_entry.cpp`) types hero names in the game's own dialog; without it, or with
`D3_HERO_NAME` set, the name is `D3_HERO_NAME` (or "Hero"). `D3_MOD_ONLINE_MENU`
(`-DD3_MOD_ONLINE_MENU=OFF`, `src/mods/online_menu.cpp`) lists online servers in Network
Settings ([ONLINE.md](ONLINE.md#joining-from-the-games-menu)); it needs `D3_MOD_NAME_ENTRY`.

Arguments after `d3` go to the game as its own command line, as Blizzard's tools passed
them. `-blizzcon` starts the BlizzCon demo (use the `D3_MOD_BLIZZCON` mod instead, which
also fixes its UI). `-test badlinks` runs Blizzard's data audit: it checks every link
between the game's files, writes `\BadLinks.txt` (backslash included) in the folder the
game was started from, and quits. Nearly all of its entries are empty links; the rest
name worlds, areas and quests that were left out of the Switch build.

## Measuring progress

```sh
python3 tools/compile_probe.py
```

reports how many of the decomp's source files the host compiler accepts, and the
most common reasons for the rest. To compile everything and count what is still
missing at link time:

```sh
cmake --build build/macos --target d3_decomp -- -k 0
python3 tools/link_probe.py
```
