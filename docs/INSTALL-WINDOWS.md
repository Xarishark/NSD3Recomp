# Installing on Windows

This guide takes you from the release download to playing, step by step. You don't need to
have used a command line before. It was written with release `24f11fa` on Windows 11 with an
NVIDIA graphics card; other releases look much the same.

The release contains no game files. It builds the game on your PC from source code, and reads
the game's data (pictures, sounds, levels) from your own PS4 copy. Your copy stays where it is
and is never changed.

**Status: experimental.** Expect rough edges, and back up anything you care about.

- [What you need](#what-you-need)
- [1. Download and unzip](#1-download-and-unzip)
- [2. Set up the game](#2-set-up-the-game)
- [3. Play](#3-play)
- [Where things are](#where-things-are)
- [Updating to a new release](#updating-to-a-new-release)
- [Starting over](#starting-over)
- [Troubleshooting](#troubleshooting)

## What you need

- **Your PS4 copy of Diablo III: Reaper of Souls – Ultimate Evil Edition (CUSA00242**, or the
  Brazilian **CUSA00243** or European **CUSA00433**, not tested yet), dumped from your own console, as two folders:
  - the game folder, the one with `eboot.bin` and a `CPKs` folder in it;
  - its update to game version 2.7.7 (PS4 update 1.47 for CUSA00242), also a folder.

  This guide calls them `C:\Games\PS4\CUSA00242` and `C:\Games\PS4\CUSA00242-patch`. Yours
  can be anywhere, with any names. The project can't give you these files or tell you where
  to get them: they have to come from your own console.
- **About 25 GB free** on the drive you put the game on. The converted game data is about
  15 GB; the rest the game reads from your PS4 copy, so keep the copy.
- **Windows 10 or 11**, 64-bit.
- **A graphics card with Vulkan 1.3.** Any recent NVIDIA, AMD or Intel card with up-to-date
  drivers has it. If you aren't sure, update your graphics driver first.

Nothing else: the compiler and every other tool the setup needs come in the download.

## 1. Download and unzip

1. Open the project's [Releases page](https://github.com/loremipsum1077/NSD3Recomp/releases)
   and download the Windows zip, `NSD3Recomp-<version>-windows-x64.zip` (about 400 MB).
2. **Before unzipping**, right-click the zip, choose **Properties**, tick **Unblock** at the
   bottom if it's there, and press **OK**. This stops Windows asking about every program
   inside it ([more below](#windows-says-windows-protected-your-pc)).
3. Make a folder with a short path that you own, for example `C:\Games`.
4. Right-click the zip, choose **Extract All…**, and extract it into `C:\Games`. You get a
   folder named after the release, such as `NSD3Recomp-v0.0.0-24f11fa`. You can rename it;
   this guide calls it `C:\Games\NSD3Recomp`.

![The unzipped release folder in File Explorer](images/install-windows/01-unzipped-folder.png)

> [!WARNING]
> **Don't run it from inside the zip.** Double-clicking the zip opens a view of it that only
> looks like a folder. Programs started from there can't find the files beside them, and the
> setup fails. Always extract it first.
>
> **Don't put it in `Program Files`**, `C:\Windows` or another folder that needs an
> administrator's permission to change. The setup writes about 15 GB next to the program, and
> Windows doesn't allow that there. Your own folders (`C:\Games`, `D:\Games`, Documents) are
> fine. A short path such as `C:\Games\NSD3Recomp` also avoids Windows' limits on long paths.

## 2. Set up the game

The setup builds the game from its source code, then converts your copy's data into the form
the PC version reads. It only has to be done once (and again for each new release). It runs on
its own: you just start it and wait.

How long it takes depends on your PC. On the PC this guide was made with (a recent 8-core
desktop with a fast SSD) it took **about 10 minutes**. A laptop or a hard drive can take an hour
or more.

There are two ways to start it: double-click `NSD3Recomp.exe` and use its setup window, or use
RecompLauncher.

### The setup window

1. In the `NSD3Recomp` folder, double-click **`NSD3Recomp.exe`**. Before the game is built, it
   opens a window titled **Diablo III (NSD3Recomp) setup**.
2. Choose **A PS4 copy** or **A Switch copy**.
3. Next to the game folder box, press **Browse...** and pick your PS4 game folder (the
   `CUSA00242` or `CUSA00433` folder itself, holding `eboot.bin` and `CPKs`), or press
   **A .zar...** and pick the game kept as a `.zar`, as shadPS4 runs it (`CUSA00242.zar`). For a
   Switch copy, pick the folder you extracted it into (holding `exefs` and `romfs`), or press
   **A .nup...** and pick your `.nup`.
4. For a PS4 copy, press **Browse...** (or **A .zar...**) next to the update box and pick its
   update. Leave it empty if the update sits beside the game as `CUSA00242-patch` or
   `CUSA00242-patch.zar` (`CUSA00433-patch`) or is already copied into the game. A `.zar` is
   read in place, never unpacked: keep it where it is after setup.

Each folder is checked as soon as you pick it: the box under the folders says **Your copy looks
right** or what is wrong and how to fix it (the update isn't the 2.7.7 one, the folder is the
update rather than the game, `exefs` without `romfs`, not enough free space, and so on). Nothing
long starts until you press the next button.

5. Press **Set up**. A progress bar shows how far along it is and what it's doing. You can
   leave the window open and do something else; **Stop** ends it, and setting up again carries
   on from where it stopped.
6. When it says **Ready to play**, press **Play**.

The window remembers your folders, so setting up again (after a new release, say) only needs
**Set up**. To open it again once the game is built, start `NSD3Recomp.exe --setup`.

If the setup stops, the window shows its last lines, and **Open log** opens everything it
printed: `recompdata\logs\setup.log` (the run before is kept as `setup-1.log`). Attach that file to
a bug report.

The window works with a controller too (Xbox controllers and pads that act as one; other
controllers, PlayStation and Switch Pro included, through Windows' own joystick support):

| Button | Does |
| --- | --- |
| D-pad or left stick | moves to the next or previous control (in a file picker or a message: the arrow keys) |
| A (Cross) | presses the button or picks the choice; on a folder box, opens its **Browse...** (in a file picker or a message: Enter) |
| B (Circle) | Escape: closes a file picker or message, or the window |
| Start (Options, +) | the window's main button: **Set up**, **Stop** or **Play** |
| LB / RB | the previous or next control, to reach a file picker's buttons |
| Y (Triangle) | in a file picker: the folder above |

### Adding it to Steam

Once the game is built, the setup window has an **Add to Steam** button (open the window again
with `NSD3Recomp.exe --setup`), or run `NSD3Recomp.exe --steam-shortcut`. Close Steam first
(its tray icon > **Exit**): Steam rewrites its list of non-Steam games when it exits. It adds
**Diablo III (NSD3Recomp)**, starting `NSD3Recomp.exe`, with library artwork made on your PC
from your PS4 copy's own pictures (a Switch copy has none, so it gets a plain background). Start
Steam again and it's in your library. Your own pictures can be used instead:
`NSD3Recomp.exe --steam-shortcut --portrait=<image> --wide=<image> --hero=<image> --logo=<image>
--icon=<image>` (600x900, 920x430 and 1920x620 for the first three; any you leave out are made as
above). `--launch-options="--set fps_cap=120"` gives the game options each time Steam starts it.

### With RecompLauncher

RecompLauncher installs and starts recompiled games. If you use it:

1. Install NSD3Recomp from RecompLauncher. When Easy Setup asks which edition you have, pick
   **Diablo III: Reaper of Souls – Ultimate Evil Edition** (PS4).
2. Pick your PS4 game folder. Choose its update folder too if it is stored separately somewhere
   else. Leave the update input empty if the update is merged into the game or sits beside it as
   a `-patch` or `-UPDATE` folder.
3. Press **Set Up**, and wait for it to finish.
4. Press **Play**.

RecompLauncher keeps the setup's files in its own data folder (the PS4 game's in its `ps4`
folder), and asks for your PS4 folders again if they have moved.

### Without the window: a shortcut

The setup window does all of this for you. If you'd rather run the setup from a shortcut,
you make a shortcut to `NSD3Recomp.exe` that tells it where your two folders are.

1. In the `NSD3Recomp` folder, right-click `NSD3Recomp.exe` and choose **Show more options**
   (Windows 11 only), then **Create shortcut**. A shortcut named `NSD3Recomp.exe - Shortcut`
   appears. You can rename it to something like `Set up`.
2. Right-click the shortcut and choose **Properties**.
3. Click at the very end of the **Target** box. After what's there, type a space and then:

   ```
   --prepare --game="C:\Games\PS4\CUSA00242" --update="C:\Games\PS4\CUSA00242-patch"
   ```

   using your own two folders. Keep the quotation marks. The whole Target then reads:

   ```
   C:\Games\NSD3Recomp\NSD3Recomp.exe --prepare --game="C:\Games\PS4\CUSA00242" --update="C:\Games\PS4\CUSA00242-patch"
   ```

   > [!TIP]
   > To get a folder's exact path, open it in File Explorer, click the address bar at the top,
   > and copy what's there (Ctrl+C).

4. Press **OK**.

![The shortcut's Properties, with the two folders added to Target](images/install-windows/02-shortcut-properties.png)

5. Double-click the shortcut. A black window titled **Diablo III (NSD3Recomp) setup** opens.

### Without the window: a command prompt

If you'd rather type it:

1. Open the `NSD3Recomp` folder in File Explorer, click the address bar, type `cmd` and press
   Enter. A command prompt opens in that folder.
2. Type this, with your own folders, and press Enter:

   ```
   start /wait NSD3Recomp.exe --prepare --game="C:\Games\PS4\CUSA00242" --update="C:\Games\PS4\CUSA00242-patch"
   ```

The setup then writes into the command prompt itself instead of opening a window of its own.
It's otherwise the same, except that it ends at `Ready to play` (or a message saying why it
stopped) with no "Press Enter" line, and you get the prompt back.

### What the setup looks like from a shortcut or a command prompt

The setup window shows only the progress bar and the step it's on. Started from a shortcut or a
command prompt, the setup's console window fills with text as the game is compiled: lines such as
`[392/1646] Building CXX object …`, 1,646 of them in all. Now and then a line beginning
`progress` says how far along it is (0 to 1) and what it's doing:

| Progress | What it says | What's happening |
|---|---|---|
| 0 – 0.10 | Checking your PS4 copy, Copying the game's source, Listing your archives, Reading the game data from your copy | Quick preparations |
| 0.10 – 0.40 | Building the game (first pass) | Compiling the game |
| 0.40 – 0.80 | Converting textures, effects, models, sounds… (with counts such as `1,685 of 33,710`) | Converting your copy's data; the longest part. At its start the setup runs the game once to read its data layouts, and it closes by itself |
| 0.80 – 0.85 | Translating the shaders | Converting the PS4's graphics programs |
| 0.85 – 1 | Building the game | The final build |
| 1 | Ready to play | Done |

![The setup window partway through, converting the game's textures](images/install-windows/03-setup-converting.png)

A few kinds of line look alarming but are normal: **lines with `warning:` in them** are notes
from the compiler and the linker, not errors. The setup ignores them and so can you.

When it's done, the last lines are `progress 1 Ready to play`, `Done in 10 minutes.` (or
however long it took) and **Done. Press Enter to close this window.**

![The setup window at the end: Ready to play](images/install-windows/04-setup-ready.png)

Press Enter to close it. You only need to run the setup again for a new release. If you run
it again anyway, it just says `Already built`.

> [!NOTE]
> If the setup is stopped partway (you close the window, the PC sleeps or restarts), start it
> again the same way. It keeps what it had finished and carries on from where it stopped.

## 3. Play

Double-click **`NSD3Recomp.exe`**. That's all from now on. You can make a shortcut to it on
your desktop (right-click it, **Show more options**, **Send to**, **Desktop**). With
RecompLauncher, press **Play**.

No console window opens when you play: the game's own window does.

The game is made for a controller. With an Xbox or PlayStation controller it shows that
controller's buttons: the bottom button (A, or cross) accepts and the right one (B, or circle)
goes back; Menu or Options pauses. The keyboard works too: `Space` or `Return` accepts,
`Escape` goes back (the [Controls in INSTALL.md](INSTALL.md#controls) has the rest). In a game,
the Options menu's **Mods** pages have the PC build's own options.

### The first screens

The first time, with a new save, you go through a few screens before you can play. Below,
**accept** is A or cross on a controller (`Space` or `Return` on the keyboard), and **back** is
B or circle (`Escape`).

1. **Autosave**: a notice about the autosave icon. It goes away by itself.
2. **The title screen**: press any button.

   ![The title screen](images/install-windows/05-title-screen.jpg)

3. **The end user license agreement.** Read it; **Continue** (accept) accepts it.

   ![The end user license agreement on first start](images/install-windows/06-eula.jpg)

4. **Adjust gamma**: move the left stick until the Diablo figure behind the bar is barely
   visible, then accept. (Releases before v0.2.0 first ask for the screen's edges: move the
   white box's edges with the left stick until they're just off the screen, then accept.)

   ![Adjust gamma](images/install-windows/07-gamma.jpg)

5. **The intro movie.** Press a button to skip it.
6. **A "New on Nintendo Switch" panel**, then **"New in patch 2.6.0"**. These come from the
   version the PC build is made from, and the first is a known leftover: amiibo, Ganondorf
   and local communication aren't in the PC build. Close each with back; they change
   nothing.

   ![The "New on Nintendo Switch" panel, a known leftover](images/install-windows/08-switch-panel.jpg)

7. **Hero creation.** With no heroes yet, the game goes straight here. Pick a class, accept,
   and name your hero.

   ![Hero creation](images/install-windows/09-hero-creation.jpg)

The game then starts on the Overlook Road, outside New Tristram:

![A new hero on the Overlook Road](images/install-windows/10-overlook-road.jpg)

After the first time, the game starts at the title screen and then hero selection.

## Where things are

Everything the setup and the game make is in **`recompdata`**, inside the `NSD3Recomp`
folder (with RecompLauncher, in its own data folder instead):

| Folder | What's in it |
|---|---|
| `recompdata\saves` | Your saves, and `mods.txt` (the Mods menu's choices). **Back this up.** |
| `recompdata\logs` | `d3.log`, what the game printed the last time it ran (and `d3-1.log` to `d3-3.log` for the three times before). Attach it to bug reports. |
| `recompdata\pack` | Your copy's textures and models, converted (about 15 GB) |
| `recompdata\build` | The built game, `d3.exe` |
| `recompdata\cache` | The graphics shaders the game has translated so far, kept so they're quicker next time |
| `recompdata\work`, `recompdata\decomp` | The setup's working files, and a list of where your PS4 archives are (the game reads them from your copy, nothing is stored twice) |

The game reads your PS4 archives from where they are, so **keep your PS4 folders where they
are** after the setup: the game needs them to play.

## Updating to a new release

1. Download and unzip the new release into a new folder, as in [step 1](#1-download-and-unzip).
2. Move the `recompdata` folder from your old `NSD3Recomp` folder into the new one.
3. Run the setup again, as in [step 2](#2-set-up-the-game): double-click `NSD3Recomp.exe` in the
   new folder, and the setup window already has your folders, so press **Set up**. It rebuilds the game, but keeps
   your saves and the data it already converted, so it's quicker than the first time.
4. Play from the new folder. Once it works, delete the old one.

## Starting over

To set up again from nothing, close the game and delete the `recompdata` folder. **This
deletes your saves too**: copy `recompdata\saves` somewhere else first, and put it back after
the setup if you want to keep them. Then run the setup again.

## Troubleshooting

### The setup stopped

When something goes wrong in the setup window, it says **The setup stopped**, shows the last
lines it printed, and keeps all of them in `recompdata\logs\setup.log` (**Open log** opens it).
Attach that file to a bug report.

From a shortcut or a command prompt, the setup ends with **The setup stopped (the lines above
say why). Press Enter to close this window.** There, the console window is the record: before
pressing Enter, scroll up to read the last lines above that message. Some common ones:

- **"Converting your copy needs about 20 GB free"**: free up space on that drive, or move the
  `NSD3Recomp` folder to a drive with more space. Then run the setup again.
- **"Could not read your copy's metadata"**: the update folder is probably not the one for game
  version 2.7.7 (update 1.47), or one of the two folders is wrong. Check the folders in the
  setup window (or the paths in your shortcut).
- **"Missing: …" or "This release's Python is missing"**: the download is incomplete, or it
  wasn't extracted fully. Download the zip again and extract it again.
- **A folder path is wrong**: check that each folder in the shortcut exists, and that the
  quotation marks are there.
- **"Can't write to …"**: the `NSD3Recomp` folder is somewhere Windows doesn't let programs
  write, such as `Program Files`. Move it to a folder such as `C:\Games\NSD3Recomp`.
- **"NSD3Recomp.exe was started from inside the zip"**: you opened the zip and double-clicked
  the program inside it. Extract the whole zip first (right-click it, **Extract All...**).

From a console window, if you need help, copy the last 30 or so lines into your bug report: select them with the
mouse and press Ctrl+C. (Copy them before pressing Enter, which closes the window.) Running
the setup again carries on where it stopped.

### Windows says "Windows protected your PC"

The release's programs aren't signed with a paid certificate, so Windows SmartScreen may stop
`NSD3Recomp.exe` the first time with **Windows protected your PC**. Click **More info**, then
**Run anyway**. To avoid it, unblock the zip before extracting it, as in
[step 1](#1-download-and-unzip).

Microsoft Defender or another antivirus may also scan the thousands of files the setup makes,
which slows it down. If it flags one of the release's files, download the release again from
the official Releases page; don't turn off your antivirus.

### The picture is washed out

If the game looks foggy and pale, with grey haze over everything (hero creation is a good
place to see it), you have a release from before `b649f2f`, which fixed this on Windows.
[Update to a newer release](#updating-to-a-new-release).

### The game doesn't start, or says something about Vulkan

The game needs Vulkan 1.3. Update your graphics driver from NVIDIA, AMD or Intel's website
(not just through Windows Update), restart, and try again. On a PC with two graphics chips
(most gaming laptops), make sure Windows uses the dedicated one for `d3.exe` in
`recompdata\build`: Settings, System, Display, Graphics.

`recompdata\logs\d3.log` says which graphics card the game found. A working start has a line
like:

```
vulkan: NVIDIA GeForce RTX 5070 Ti (Vulkan 1.4), vsync off, shader cache …
```

If that line is missing, or the log ends with an error about Vulkan, the driver is the
problem.

### "The game is not built yet"

Under RecompLauncher, the game was started before its setup finished: press **Set Up** in
RecompLauncher first. Without it, double-clicking `NSD3Recomp.exe` opens the setup window
instead.

### The game stutters

Turn on Options > Video > **Frame pacing log** (in RecompLauncher:
**Frame pacing log** under Display), play until the stutter has happened a few times, and quit.
`recompdata\logs\d3.log` then has a `frames:` line every 10 seconds (frames a second, the median and slowest
frame), one line for each stutter with what the game was doing in it (making shaders or
pipelines, reading files), and a summary at the end. Attach the whole log to a bug report and
say roughly when the stutters happened. The log names no folders or users. Turn it off again
afterwards; it costs almost nothing, but the log grows by a few lines a minute.

### Anything else

Report it on the project's [Issues page](https://github.com/loremipsum1077/NSD3Recomp/issues),
with your Windows version, your graphics card, what you did and what happened, and
`recompdata\logs\d3.log` attached.
