# Installing Diablo III (NSD3Recomp)

This page is for players. It installs the game on **Windows**, **Linux**, a **Steam Deck** or a
**Mac** with Apple silicon from your own PS4 copy or Switch copy, with no programming tools to
install (on a Mac, only Apple's free Command Line Tools) and no command line needed.
The easiest way is [RecompLauncher](#with-recomplauncher), which downloads, sets up and
updates the game for you. (Building from the source instead is in [BUILDING.md](BUILDING.md).)

**Status: experimental.** Windows has been played from start to the first areas. Linux and the
Steam Deck run the same game and set-up steps, and have been tested in containers, but not
yet on a real Steam Deck ([What has been tested](#what-has-been-tested)).

- [How it works](#how-it-works)
- [What you need](#what-you-need)
- [With a Switch copy](#with-a-switch-copy)
  - [Getting a Switch copy](#getting-a-switch-copy)
- [Windows](#windows)
- [Linux](#linux)
- [Steam Deck](#steam-deck)
- [macOS](#macos)
- [With RecompLauncher](#with-recomplauncher)
- [Playing](#playing)
- [Controls](#controls)
- [Where your files are](#where-your-files-are)
- [Updating to a new release](#updating-to-a-new-release)
- [Troubleshooting](#troubleshooting)

## How it works

Each [release](https://github.com/loremipsum1077/NSD3Recomp/releases) is one download per
system. It holds **no game files and no built game**: only this project's source code and
every tool needed to build it. The first time you start it, the **setup** reads your PS4
copy, converts its files for the PC (about 30 GB), and compiles the game on your computer.
After that, the same program plays the game. Nothing is downloaded during setup.

The first setup takes from about ten minutes on a fast PC to an hour or more on a slow
one. (A desktop PC with an 8-core CPU took 10 minutes; the slowest steps are converting the
textures and the sounds.)

## What you need

- **Your PS4 copy of Diablo III: Reaper of Souls – Ultimate Evil Edition** (`CUSA00242`,
  or the European `CUSA00433`), dumped from your own console: the **game folder** (the one
  holding `eboot.bin` and `CPKs`) and its **update** to game version **2.7.7** (PS4 update
  1.47 for `CUSA00242`). Together they are about 34 GB. The European copy is not tested
  yet: see [issue 18](https://github.com/loremipsum1077/NSD3Recomp/issues/18). This project doesn't explain how to dump a PS4 game, gives out no keys,
  and nobody can give you the game files: use your own copy.
- **About 45 GB free** where you put the release, on top of the PS4 copy itself.
- **A graphics card with Vulkan 1.3**: any current NVIDIA, AMD or Intel driver, and the
  Steam Deck's.
- **Windows 10 or 11**, or **x86-64 Linux** with glibc 2.35 or newer (SteamOS, Ubuntu 22.04,
  Debian 12, Fedora 36, Arch, or newer).

Keep the PS4 copy where it is after setup: the game reads its archives from there.

## With a Switch copy

The releases also take **Diablo III: Eternal Collection** for Nintendo Switch, updated to
**2.7.7**, as a folder you extracted from your own dump: `exefs/` (with `exefs/main`) and
`romfs/`, with the update applied. [Getting a Switch copy](#getting-a-switch-copy) says
how. The release can't open an NSP or XCI
itself: extracting one needs your console's keys, which this project never handles.

A [`.nup`](https://github.com/a55uka/nup) holding the game and its 2.7.7 update works in place
of the folder (releases after v0.4.2). A .nup is plain files in one container, made from your
own extracted copy, so nothing is decrypted: the setup unpacks the game and the update into
its data folder (`recompdata/switch-copy`) and builds from there. That needs about 18 GB free,
and the .nup isn't read again after setup. Give the file as the game:
`--game="/path/to/Diablo III.nup"`.

Follow the steps for your system below, and wherever they ask for the PS4 game folder, choose
the Switch folder instead and leave the update out:

```sh
./NSD3Recomp.sh --prepare --game="/path/to/Diablo III 2.7.7"
```

(`start /wait NSD3Recomp.exe --prepare --game="D:\Switch\Diablo III 2.7.7"` on Windows.) The
setup checks that the program is 2.7.7, builds the game, and starts it once with no window
so it meets its first shaders. It converts nothing, so it is quicker than a PS4 setup and needs
about 2 GB free instead of 45. The game draws with the Switch's own shaders, translated as it
meets them: a shader met for the first time is translated before the next start, so a new
area can miss a few effects the first time you visit it. Keep the folder where it is: the game
reads its archives from there, and the build reads `exefs/main`.

### Getting a Switch copy

Nothing from the game is in this project, and nobody can give it to you. You make it yourself
from a copy you own:

1. **Own the game.** Diablo III: Eternal Collection for Nintendo Switch (title ID
   `01001B300B9BE000`), on cartridge or from the eShop.
2. **Update it to 2.7.7 on your Switch.** The title screen shows the version in small print
   at the bottom: it must read `C2.7.7.92380`.
3. **Dump it from your own Switch.** This needs a console that can run homebrew and a
   dumping tool such as nxdumptool, which reads the installed game with your console's own
   keys. Follow that tool's documentation. This project does not provide keys, firmware or
   instructions for getting around the console's protections; do not download the game or
   keys from anywhere else.
4. **Get the updated game's ExeFS and RomFS into one folder.** Either save them straight
   from your dumping tool with the 2.7.7 update applied, if it offers that, or dump the game
   and its update as files (XCI or NSP) and extract them with hactool and your own console's
   keys. The decomp's
   [AGENTS.md](https://github.com/loremipsum1077/NSDiablo3Decomp/blob/dev/AGENTS.md#1-extract-the-277-update-with-hactool)
   lists the hactool commands. The update's RomFS is a patch on the base game's, so
   extracting it this way needs both. Allow about 30 GB free while extracting. The folder
   should look like this, under any name and anywhere:

   ```
   Diablo III 2.7.7/
     exefs/main         (with main.npdm, rtld and sdk beside it)
     romfs/             (CPKs/, Update/ and the rest: about 16 GB)
   ```

   Or pack the game and its update into a `.nup` with a tool from the
   [nup](https://github.com/a55uka/nup) project, and use that file instead.

Keep the dump private: do not upload or share it.

## Windows

[INSTALL-WINDOWS.md](INSTALL-WINDOWS.md) has this with pictures. In short:

1. From the [releases page](https://github.com/loremipsum1077/NSD3Recomp/releases), download
   `NSD3Recomp-<version>-windows-x64.zip`.
2. Unzip it to a folder of its own that you can write to, such as `C:\Games\NSD3Recomp`.
   Unzip it fully first: it won't run from inside the zip. Avoid `Program Files`.
3. Set it up. Either use [RecompLauncher](#with-recomplauncher), or open a command prompt in
   that folder and run, with your own folders:

   ```bat
   start /wait NSD3Recomp.exe --prepare --game="D:\PS4\CUSA00242" --update="D:\PS4\CUSA00242-patch"
   ```

   A console window shows each step (`Converting textures (1,254 of 17,517)` and so on)
   and says **Ready to play** at the end.
4. Double-click **`NSD3Recomp.exe`** to play.

Windows may warn about an unknown program the first time (SmartScreen: **More info > Run
anyway**). The release's programs aren't signed.

## Linux

1. From the [releases page](https://github.com/loremipsum1077/NSD3Recomp/releases), download
   `NSD3Recomp-<version>-linux-x64.tar.xz`.
2. Unpack it where it will stay, on a Linux drive (ext4, btrfs, xfs; **not** FAT or exFAT,
   which can't hold the links setup makes): for example, right-click it and choose **Extract
   here**, or run `tar -xJf NSD3Recomp-*-linux-x64.tar.xz -C ~/Games`.
3. Start **`NSD3Recomp.sh`**: double-click it (choose **Execute** or **Run** if your file
   manager asks), or run `./NSD3Recomp.sh` in a terminal.
4. Choose your **PS4 game folder**. Setup asks for the **update folder** if the update is
   separate and setup cannot find it beside the game. A progress window (or the terminal)
   shows each step.
5. When setup finishes, the game starts. From then on, `NSD3Recomp.sh` plays it.

From a terminal you can give the folders yourself, which is also how to run setup over SSH:

```sh
./NSD3Recomp.sh --prepare --game=/path/to/CUSA00242 --update=/path/to/CUSA00242-patch
```

The game uses your system's SDL2 and Vulkan driver. Nearly every desktop has both; if one is
missing, `NSD3Recomp.sh` names it and how to install it.

## Steam Deck

The Deck runs the Linux release. You set it up once in **Desktop Mode**, add it to Steam,
and play it in **Gaming Mode** with the Deck's controls.

**Space**: the PS4 copy (about 34 GB) plus about 45 GB for the game is more than a 64 GB
Deck has free. Use a larger Deck or a microSD card formatted by the Deck (Settings >
System > Format SD card), which is ext4, so the game can go on it too.

### 1. Copy your PS4 copy to the Deck

Copy your dumped game folder and update folder to the Deck: over the network, or with a USB
drive (a USB drive formatted exFAT is fine for copying). For example, to
`~/Games/PS4/CUSA00242` and `~/Games/PS4/CUSA00242-patch`, or to the microSD card. Copy
them rather than playing from the USB drive, since the game reads them every time it runs.

### 2. Download and unpack the release

1. Switch to Desktop Mode: press the **Steam** button, then **Power > Switch to Desktop**.
2. Open a web browser (Firefox: install it from the **Discover** store if it isn't there),
   go to the [releases page](https://github.com/loremipsum1077/NSD3Recomp/releases), and
   download `NSD3Recomp-<version>-linux-x64.tar.xz`.
3. Open **Dolphin** (the file manager), go to **Downloads**, right-click the file and choose
   **Extract > Extract archive to...**, and pick a folder such as `~/Games` (or a folder on
   the microSD card).

### 3. Set it up

1. In Dolphin, open the unpacked `NSD3Recomp-<version>` folder and double-click
   **`NSD3Recomp.sh`**. If asked, choose **Execute**.
2. Read the first message and press **OK**. Pick your PS4 game folder (the one holding
   `eboot.bin` and `CPKs`). Pick its update folder if setup asks for it.
3. A progress window shows each step. The Deck needs roughly half an hour to an hour; keep
   it plugged in and awake (Steam's **Settings > Power**, or just leave the screen on).
4. When it's done, the game starts. Quit it from its main menu (**Exit Game**) or press
   **Alt+F4**.

### 4. Add it to Steam

1. In Dolphin, right-click **`NSD3Recomp.sh`** and choose **Add to Steam**. (Or in the Steam
   window: **Games > Add a Non-Steam Game to My Library... > Browse...**, pick
   `NSD3Recomp.sh`, then **Add Selected Programs**.)
2. Optionally, in Steam, right-click the new entry, choose **Properties**, and rename it to
   **Diablo III**. Artwork can be set there too, from your own pictures.
3. Return to Gaming Mode (the **Return to Gaming Mode** icon on the desktop).

The game is now in your library under **Non-Steam**. Start it like any other game.

### Controls on the Deck

Steam presents the Deck's controls to the game as an Xbox controller, and the game shows
Xbox button pictures to match: **A** (bottom) confirms and uses the main skill, **B** goes
back, and the other buttons are laid out as in the console versions of Diablo III (the
game's Options screen lists them). The trackpads and back buttons can be mapped in Steam's
controller settings for the game, as for any game.

The picture keeps the game's 16:9 shape on the Deck's 16:10 screen, with thin black bars
above and below. The Deck's frame-rate limit and TDP settings in the quick-access menu (the
**...** button) work as for any game.

## macOS

For a Mac with Apple silicon (M1 or newer) and macOS 14 Sonoma or newer.

1. Install Apple's **Command Line Tools**, which bring the compiler and the macOS SDK (the
   release can't ship Apple's): open Terminal, run `xcode-select --install`, and follow the
   window that opens. If you have them already, keep them up to date in System Settings >
   General > Software Update: setup needs Apple clang 17 or newer and says so if yours is older.
2. From the [releases page](https://github.com/loremipsum1077/NSD3Recomp/releases), download
   `NSD3Recomp-<version>-macos-arm64.zip` and unzip it where it will stay.
3. macOS marks every file of a downloaded zip as from the internet, and would then refuse to
   run the build tools inside it one at a time. Clear that mark on the folder once: in
   Terminal, type `xattr -dr com.apple.quarantine ` (with the space), drag the folder onto the
   window, and press Return.
4. Double-click **`NSD3Recomp.command`**. Drag your **PS4 game folder** onto the Terminal
   window and press Return. Do the same for the **update folder** if setup asks for it.
   When setup finishes, the game starts. From then on, `NSD3Recomp.command` plays it.

From Terminal you can give the folders yourself:

```sh
./NSD3Recomp.sh --prepare --game=/path/to/CUSA00242 --update=/path/to/CUSA00242-patch
```

The game draws with Metal and carries SDL inside it, so nothing else needs installing.

## With RecompLauncher

[RecompLauncher](https://recomplauncher.com/game/nsd3recomp) installs and updates releases for
you. Install NSD3Recomp from it, then pick your copy:

- **PS4**: your game folder. Leave the update input empty if the update is already merged
  into the game or sits beside it as `CUSA00242-patch` or `CUSA00242-UPDATE`.
- **Switch** (release v0.4.3 or newer): your extracted folder or your `.nup`, with no update.

Press **Set Up**, then **Play**. It keeps the game's files in its own data folder instead of
`recompdata`, and keeps your saves when it updates to a new release.

## Playing

The first start shows the licence agreement and the brightness screen, then the title
screen. The game's code is the Switch version's, whichever copy supplies the data. From a
Switch copy a "New on Nintendo Switch" panel shows once for a new save; from a PS4 copy that
panel and the other What's New pages are left out. A few hints
still mention Switch buttons.

- **Controller**: any controller SDL knows works: Xbox, PlayStation, Switch Pro and others.
  With an Xbox or PlayStation controller the game shows its button pictures, and the
  bottom button confirms. Up to four controllers can play local co-op.
- **Keyboard**: `W A S D` move, `Space` or `Return` confirms, `Escape` goes back; the
  [Controls](#controls) has the rest.
- **Full screen**: the game starts full screen; `F11` switches to a window and back.
- **Quit**: **Exit Game** at the bottom of the main menu (from a game, **Quit** in the pause
  menu first). Closing the window also saves and quits.
- **Mods**: the Options menu's **Mods** pages; cheats and season themes are on the pause
  menu's **Mods** entry (or `F8`, or both sticks pressed in).

## Controls

A game controller maps by position: the right-hand face button is the Switch's A (with the
Xbox or PlayStation button pictures, the bottom button confirms instead). Up to four players:
the keyboard and the first controller are player 1, and each further controller is the next
player, for local co-op (the game's own drop-in) and local PvP.

| Keyboard | Switch controller |
|---|---|
| W A S D | Left stick |
| I J K L | Right stick |
| Arrow keys | D-pad |
| Space or Return | A |
| Escape | B |
| E / Q | X / Y |
| 1 / 2 / 3 / 4 | L / R / ZL / ZR |
| Tab / Backspace | Plus / Minus |

With the Mouse mod on, the mouse or trackpad works alongside these: pointing selects in
menus and a left click chooses; in a game, holding the left button walks toward the pointer
and the right button uses the main skill.

`F11` (or `Cmd+F` on a Mac) switches between full screen and a window, and the choice is kept.
The picture keeps its 16:9 shape, with black bars on a screen of another shape.

A new hero's name is typed in the game's own dialog: type over the suggested name and press
Return (or A), or Escape (or B) to cancel. With only a controller, A takes the suggested name.

## Where your files are

Everything setup and the game make is in **`recompdata`** inside the release's folder (or
RecompLauncher's data folder):

| Folder | What it holds |
|---|---|
| `recompdata/saves/` | your heroes and settings, and `mods.txt` (the Mods menu's choices) |
| `recompdata/logs/` | `d3.log` (the game's output; the last three runs are kept as `d3-1.log` and so on) and, on Linux, `setup.log` |
| `recompdata/pack/` | the files converted from your PS4 copy (about 30 GB) |
| `recompdata/build/` | the built game |
| `recompdata/cache/` | shaders translated while you play, so later runs are smoother |
| `recompdata/work/` | the links to your PS4 archives and the game data read from them |

Back up `recompdata/saves/` to keep your heroes. **Deleting `recompdata`** resets the install:
the next start sets everything up again from your PS4 copy.

## Updating to a new release

1. Download and unpack the new release next to the old one.
2. Move the old folder's **`recompdata`** into the new folder.
3. Start the new folder's program (`NSD3Recomp.exe` on Windows, `NSD3Recomp.sh` on Linux).
   It sees that the game was built by the older release and rebuilds it with the folders you
   used last (on Windows, the setup window opens with them filled in: press **Set up**). This
   is quicker than the first setup because your converted files are kept. Until it is rebuilt,
   the game has none of the new release's fixes. The first lines of `recompdata/logs/d3.log`
   say which release this is and which one built the game.
4. Delete the old folder. On the Steam Deck, point the Steam shortcut at the new
   `NSD3Recomp.sh` (its **Properties > Target**), or add the new one and remove the old.

RecompLauncher does all of this for you.

## Troubleshooting

**Setup says a folder isn't the game.** Pick the dumped folder itself, the one holding
`eboot.bin` and `CPKs` (for the update, the one holding `CPKs` and `Update`). The update
must be the one to game version 2.7.7 (PS4 update 1.47 for `CUSA00242`): its `Update/CPKs`
holds `Patch2_7_7.cpk`. Setup says so if it's missing or older.

Setup accepts the update in three ways: picked as its own folder; beside the game as
`CUSA00242-patch` (or `CUSA00242-UPDATE`, `CUSA00433-patch`), where it finds it without being
asked; or already copied into the game folder. A merged folder needs both the base game's core
and Act archives in `CPKs` and the update archives in `Update/CPKs`. It can keep either copy's
`sce_sys/param.sfo`. If that file is missing or describes a patch, setup looks for the base
archives before accepting the folder as the game. The game reads the English (`enUS`) archives,
so setup also stops if your copy has none, and lists the languages it found.
When a parent contains a merged game with the 2.7.7 patch, setup uses that merged folder on
its own. If you choose a separate update explicitly, it must also contain the 2.7.7 patch.

**Setup stopped.** The last lines it printed say why; everything it printed is in
`recompdata/logs/setup.log` on Linux, or in the console on Windows. Running setup again
continues where it stopped. The most common causes are too little free space (it checks
for about 40 GB before converting) and, on Linux, a FAT or exFAT drive.

**The picture is washed out or too bright.** Releases before commit `b649f2f` had this on
Windows. Download the current release.

**The game doesn't start, or the screen stays black.** Check `recompdata/logs/d3.log`. A
line starting `vulkan:` that names an error usually means the graphics driver is too old
for Vulkan 1.3: update it. On Linux with an NVIDIA card, use NVIDIA's own driver.

**No sound.** The game uses your system's default audio device; check it's the one you
expect. On Linux, PipeWire and PulseAudio both work.

**Linux: double-clicking `NSD3Recomp.sh` opens it in a text editor.** Your file manager
opens scripts instead of running them. Right-click it and choose **Run** (or **Open with >
Run as a program**), or run `./NSD3Recomp.sh` from a terminal in that folder.

**Linux: "needs libraries this system does not have".** Install the library it names. For
SDL2: `sudo apt install libsdl2-2.0-0` (Ubuntu, Debian), `sudo dnf install SDL2` (Fedora),
`sudo pacman -S sdl2` (Arch). SteamOS has it already.

**Reporting a problem**: open a [bug report](https://github.com/loremipsum1077/NSD3Recomp/issues/new/choose)
with your system, graphics card, the release's `release.txt`, and `recompdata/logs/d3.log`
(and `setup.log` for a setup problem). Never attach game files.

## What has been tested

- **RecompLauncher**: installing, setting up and playing v0.4.3, from a PS4 copy and from a
  Switch copy.
- **Linux releases v0.4.2 and v0.4.3**: the setup stops while it builds the game
  ([#27](https://github.com/loremipsum1077/NSD3Recomp/issues/27)). Fixed in v0.4.4.
- **Windows 11, NVIDIA**: the release's setup from a fresh folder (10 minutes), the title
  screen, hero creation and the first area, with sound.
- **Linux, x86-64**: the release, unpacked in a clean Arch Linux container (the base SteamOS
  is built on) with no compiler, CMake or Python installed: `NSD3Recomp.sh` set the game up
  from the PS4 copy and started it, and it drew its first screen with the PS4 shaders through
  Mesa's software Vulkan driver. The game needs glibc 2.35 and links only SDL2 and the C
  library. Not yet played on a real GPU under Linux.
- **Steam Deck**: not yet tested on a real Deck. Reports are welcome.
- **macOS, Apple silicon**: the release, unzipped and run with only the system's own tools and
  Apple's Command Line Tools on the path: the setup built the game and converted the PS4 copy
  in 11 minutes, and the game drew its title screen with the PS4 shaders through Metal. Not
  yet tested: a download marked as from the internet (Gatekeeper), and Apple clang older than
  version 21.
