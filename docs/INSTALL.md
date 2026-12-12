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
copy, converts some of its files for the PC (about 16 GB), and compiles the game on your
computer. The rest, the sound and voices included, the game reads straight from your copy, so
keep the copy where it is.
After that, the same program plays the game. Nothing is downloaded during setup.

The first setup takes from about ten minutes on a fast PC to an hour or more on a slow
one. (A desktop PC with an 8-core CPU took 10 minutes; the slowest step is converting the
textures.)

## What you need

- **Your PS4 copy of Diablo III: Reaper of Souls – Ultimate Evil Edition** (`CUSA00242`,
  or the Brazilian `CUSA00243` or European `CUSA00433`), dumped from your own console: the **game folder** (the one
  holding `eboot.bin` and `CPKs`) and its **update** to game version **2.7.7** (PS4 update
  1.47 for `CUSA00242`). Together they are about 34 GB. The European copy is not tested
  yet: see [issue 18](https://github.com/loremipsum1077/NSD3Recomp/issues/18). Neither is a real
  Brazilian copy. This project doesn't explain how to dump a PS4 game, gives out no keys,
  and nobody can give you the game files: use your own copy.
- **About 25 GB free** where you put the release, on top of the PS4 copy itself.
- **A graphics card with Vulkan 1.3**: any current NVIDIA, AMD or Intel driver, and the
  Steam Deck's.
- **Windows 10 or 11**, or **x86-64 Linux** with glibc 2.35 or newer (SteamOS, Ubuntu 22.04,
  Debian 12, Fedora 36, Arch, or newer).

Keep the PS4 copy after setup: the game reads its archives from there, and `recompdata` keeps
only a list of where they are, so nothing is stored twice. If you move the copy, the setup window
opens the next time you play: pick where it is now. (A game set up by an older release made links
to the archives instead, which Windows Explorer counts a second time in `recompdata`; setting it
up again removes them. See [issue 132](https://github.com/loremipsum1077/NSD3Recomp/issues/132).)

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
5. **Language packs for spoken languages (optional).** Every text language the game lists,
   Japanese, Chinese and Korean included, works with no pack: pick it under Text Language in the
   game's Options. On the Switch, spoken Japanese, Chinese, Korean and some other languages come
   as free language packs (add-on content), not with the game. To hear one, dump its pack too and
   extract the pack's RomFS (it should hold `jpJP_Common.cpk` and the rest; `jpJP` is the game's
   code for Japanese) into a folder named `language-packs` in the game's folder, one folder per
   pack:

   ```
   Diablo III 2.7.7/
     exefs/
     romfs/
     language-packs/
       Japanese/        (jpJP_Common.cpk, jpJP_Act1.cpk ...)
   ```

   A pack extracted straight over the game's `romfs/` is found too, and a `.nup` that holds
   the pack needs nothing more. Run the setup again after adding a pack (it doesn't rebuild the
   game), then pick the language under Audio Language. A spoken language with no pack shows a
   message saying so. We don't own the packs, so this is untested with a real one: please say on
   [issue 122](https://github.com/loremipsum1077/NSD3Recomp/issues/122) whether it works.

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

**Space**: the PS4 copy (about 34 GB) plus about 25 GB for the game is more than a 64 GB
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

1. Close Steam: press the Steam icon in the taskbar's tray and choose **Exit**. (Steam rewrites
   its list of non-Steam games when it exits, so it has to be closed while one is added.)
2. Open **Konsole** in the folder you unpacked (right-click in Dolphin, **Open Terminal Here**)
   and run `./NSD3Recomp.sh --steam-shortcut`. It adds the game as **Diablo III (NSD3Recomp)**,
   with library artwork made from your PS4 copy's own pictures (a Switch copy has none, so it
   gets a plain background), and says so. To use your own pictures instead, add
   `--portrait=<image>` (600x900), `--wide=<image>` (920x430), `--hero=<image>` (1920x620),
   `--logo=<image>` or `--icon=<image>`. `--launch-options="--set fps_cap=60"` adds launch
   options.
3. Start Steam again and return to Gaming Mode (the **Return to Gaming Mode** icon on the
   desktop).

Or by hand: in Dolphin, right-click **`NSD3Recomp.sh`** and choose **Add to Steam** (or in the
Steam window: **Games > Add a Non-Steam Game to My Library... > Browse...**, pick
`NSD3Recomp.sh`, then **Add Selected Programs**), and set its name and artwork in its
**Properties**.

The game is now in your library under **Non-Steam**. Start it like any other game.

### Controls on the Deck

Steam presents the Deck's controls to the game as an Xbox controller, and the game shows
Xbox button pictures to match: **A** (bottom) confirms and uses the main skill, **B** goes
back, and the other buttons are laid out as in the console versions of Diablo III (the
game's Options screen lists them). The trackpads and back buttons can be mapped in Steam's
controller settings for the game, as for any game.

The picture keeps the render size's shape. At 16:9 (such as 1920x1080) the Deck's 16:10 screen
shows thin black bars above and below; Options > Video > **Render size** 1920x1200 (16:10) fills
it with a slightly taller view. Docked to a 16:9 TV, keep 1920x1080. The Deck's frame-rate limit
and TDP settings in the quick-access menu (the **...** button) work as for any game.

### Smoother busy fights on the Deck

On a Steam Deck the game starts with lighter settings unless you've chosen your own: MSAA and
ambient occlusion off, FSR 1 and dynamic resolution on. A player's Deck holds 60 frames a second
at 1920x1080 in rifts that way (since v0.4.35, which draws the next frame while the GPU works
when both together miss the frame). Settings saved by RecompLauncher's settings page count as
your own. `d3.log` says "settings: Steam Deck" when it applied them; `D3_STEAM_DECK=0` in the
launch options turns them off.

Options > Video has the settings that matter most on the Deck's 15 W chip:

- **Dynamic resolution** draws the world smaller in busy fights, as the Switch does, and back
  to full size when things calm down. The HUD and text stay sharp. **Lowest dynamic size**
  says how small it may go (the Switch's 70% by default). It aims for the frame cap, so pair it
  with a cap the Deck can hold: **40** with the Deck's screen at 40 Hz is a good trade-off of
  smoothness and battery, or **45**/**60**.
- **MSAA** and **Ambient occlusion** cost the most GPU time; turn them off first if rifts slow down.
- **FSR 1 upscaling** with a render size below the screen's saves GPU time too. With **FSR 3**
  on, dynamic resolution shrinks FSR 3's render size further in busy fights.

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
you. It lists NSD3Recomp as one game in two editions, one for each kind of copy:

- **Diablo III: Eternal Collection** (Switch): your extracted folder or your `.nup`, with no
  update.
- **Diablo III: Reaper of Souls – Ultimate Evil Edition** (PS4): your game folder (or its
  `.zar`). Leave the update input empty if the update is already merged into the game or sits
  beside it as `CUSA00242-patch` or `CUSA00242-UPDATE`; otherwise pick its update folder.

Easy Setup asks which edition you have and then only for that copy: press **Set Up**, then
**Play**. To play the other copy, use Change Edition in the game's "…" menu. Each edition is
built into a folder of its own (`switch` and `ps4` in the launcher's data folder) with its own
saves, since the PS4 and Switch builds' saves differ and
heroes are not shared. The launcher's settings and the Mods pages' choices are one file,
`mods.txt` in the data folder, used by both. A game set up by an earlier release is moved,
with its saves, into its copy's folder by the next setup. The launcher keeps your saves when it
updates to a new release.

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
- **Voices in other languages** (PS4 copy): every language your copy has works when you pick
  it as **Audio Language** in the game's options (Italian, French, German...). The game reads
  the voices from your copy, so they take no extra space. A game set up by an older release
  deletes the voices and sound it converted (about 16 GB, and 10 GB for each other language)
  the next time it is set up.

## Controls

A game controller maps by position: the right-hand face button is the Switch's A (with the
Xbox or PlayStation button pictures, the bottom button confirms instead). Up to four players:
the keyboard and the first controller are player 1, and each further controller is the next
player, for local co-op (the game's own drop-in) and local PvP.

Each player keeps their own saves. Player 1 plays the main save. When player 2, 3 or 4 joins,
their controller signs in with a profile of its own (Profile 2 to 8), with its own heroes,
stash and Paragon levels, and the game remembers which controller plays which profile, by its
serial number where it reports one (most PlayStation and Switch controllers), else by its model.
`profiles.txt` in the save folder lists them, one line each: `<profile> <controller> <name>`.
With the game closed, write a name in place of `-` to name the profile, or delete a line to
free its profile. Two controllers of the same model without a serial number each get a profile,
given in the order they join. Options > Multiplayer > **Local co-op saves** set to **guests**
makes players 2-4 the game's guests instead, whose heroes aren't kept. Earlier versions signed
every player in as player 1, so player 2 played player 1's heroes; those stay in the main save.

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

Those are the defaults. Options > **Mods: Keyboard and mouse** changes them: choose a row,
press accept, then press the new key (Escape cancels). A key another row had moves to the
row you changed, so each key still does one thing. F1 to F12 stay the hotkeys.

With the Mouse mod on (**Use the mouse** on the same page), the mouse or trackpad works
alongside these: pointing selects in menus and a left click chooses; in a game, holding the
left button walks toward the pointer and the right button uses the main skill. The same page
gives each mouse button (left, right, middle and the two side buttons) walk, nothing or any
controller button to hold in a game.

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
| `recompdata/pack/` | the files converted from your PS4 copy (about 15 GB: textures and models) |
| `recompdata/build/` | the built game |
| `recompdata/cache/` | shaders translated while you play, so later runs are smoother |
| `recompdata/work/` | a list of where your PS4 archives are, and the game data read from them |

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
holds `Patch2_7_7.cpk`. The one before it, update 1.46 (game 2.7.6, `Patch2_7_6.cpk`), works
too: every file 2.7.7 changed keeps 2.7.6's format, so the game runs on it, only without 2.7.7's
last changes (legendary item and set bonus balance, a few skills, menus and text fixes). Setup
says which one you have, and stops if the update is older than 1.46. The game alone, without its update
(version 1.00, the base game as it came on the disc), can't be played: its data is in an older
format than the 2.7.x game this is built from reads. The update may be another
region's (`CUSA00242`, `CUSA00243`, `CUSA00433` or `CUSA00434`, say a European update over the American
game): the game's archives are the same, but the languages the update has no patches for keep
the base game's text, so some names and descriptions may be missing or old. Setup says which.

Setup accepts the update in three ways: picked as its own folder; beside the game as
`CUSA00242-patch` (or `CUSA00242-UPDATE`, `CUSA00243-patch`, `CUSA00433-patch`), where it finds it without being
asked; or already copied into the game folder. A merged folder needs both the base game's core
and Act archives in `CPKs` and the update archives in `Update/CPKs`. It can keep either copy's
`sce_sys/param.sfo`. If that file is missing or describes a patch, setup looks for the base
archives before accepting the folder as the game. The game reads the archives of one language:
American English (`enUS`), else British English (`enGB`, a European copy), else Brazilian
Portuguese (`ptBR`, a Brazilian copy with no English archives). Setup stops if your copy has
none of them, and lists the languages it found.
When a parent contains a merged game with the 2.7.7 patch, setup uses that merged folder on
its own. If you choose a separate update explicitly, it must also contain the 2.7.7 patch.

**A PS4 copy kept as a `.zar`.** A game kept as one ZArchive file, as shadPS4 runs it
(`CUSA00242.zar`, or `CUSA00433.zar`), works in place of its folder: pick the `.zar` as the
game (the setup window's **A .zar...** button, or `--game=D:\PS4\CUSA00242.zar`). Its
update can be a folder or a `.zar` too, picked as the update or found beside the game as
`CUSA00242-patch.zar` or `CUSA00242-UPDATE.zar` (or the folders named above). The same
checks apply. Nothing is unpacked: the setup and the game read the archives straight from
the `.zar`, so keep it where it is after setup, as you would the folder. Make the `.zar`
from your own decrypted dump with shadPS4 or Exzap's `zarchive` tool.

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

**The game stutters.** Turn on Options > Video > **Frame pacing log** (in RecompLauncher:
**Frame pacing log** under Display), play until the stutter has happened a few times, and quit.
`d3.log` then has a `frames:` line every 10 seconds (frames a second, the median and slowest
frame), one line for each stutter with what the game was doing in it (making shaders or
pipelines, reading files), and a summary at the end. Attach the whole log to a bug report and
say roughly when the stutters happened. The log names no folders or users. Turn it off again
afterwards; it costs almost nothing, but the log grows by a few lines a minute.

**The picture freezes but the sound goes on.** The graphics card stopped on a draw that took
too long, and Windows reset it. The game now notices this, writes `vulkan: the graphics card
stopped responding (device lost ...)` to `d3.log` and closes the normal way, saving first. To
find which draw it was on an NVIDIA card, start the game once with
`NSD3Recomp.exe --set gpu_checkpoints=1` (or set `D3_VULKAN_CHECKPOINTS=1`), go back to the same
place, and attach `d3.log`: its `vulkan: last on the GPU` lines name the shaders. It costs a
little speed, so start the game normally afterwards.
We may also ask for a run with one of these, each given the same way
(`NSD3Recomp.exe --set gpu_checkpoints=1 --set vulkan_gpl=0`): `vulkan_gpl=0` (the driver builds
each pipeline whole), `frames_in_flight=1` (one frame at a time), `shader_skip=<hash>` (leaves out
the draws of one shader). The `D3_VULKAN_GPL`, `D3_FRAMES_IN_FLIGHT` and `D3_SHADER_SKIP`
environment variables do the same.
On NVIDIA cards older than the RTX 20 / GTX 16 series (GTX 10-series and before), pipeline libraries
are off by default, because they made those cards reset (issue 169). The first time each new
effect or area is drawn may hitch briefly while its pipeline is built; this fades as the shader
cache fills. `--set vulkan_gpl=1` turns them back on.
To help find what those cards get wrong, we may ask for a run with libraries back on and one of
`gpl_optimize=1` (pipelines joined with full optimisation) or `gpl_whole=<hash>` (pipelines using
that shader are built whole), for example
`NSD3Recomp.exe --set gpu_checkpoints=1 --set vulkan_gpl=1 --set gpl_optimize=1`.

**Reporting a problem**: open a [bug report](https://github.com/loremipsum1077/NSD3Recomp/issues/new/choose)
with your system, graphics card, the release's `release.txt`, and `recompdata/logs/d3.log`
(and `setup.log` for a setup problem). Never attach game files.

**After a crash** the release asks whether to report it. Choose yes, and your browser opens
the bug report form with the version, your system, your kind of copy and the end of
`d3.log` already filled in (your home folder is shortened to `~`), and the `logs` folder
opens so you can drag in the whole log. Nothing is sent until you read the report and press
**Create** on GitHub. If the game closes with no message at all, the last line of `d3.log`
(`exit: the game ended with code ...`) says how it ended. To stop the question, set
`NSD3RECOMP_NO_CRASH_REPORT=1`.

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
