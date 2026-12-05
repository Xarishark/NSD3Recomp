Diablo III (NSD3Recomp) for macOS
=================================

This folder builds Diablo III on your Mac from your own PS4 or Switch copy, then plays it. Nothing from
the game is in it: the game is compiled here from source, with the game data read from your
copy. https://github.com/loremipsum1077/NSD3Recomp has the details.

What you need
-------------
- A Mac with Apple silicon (M1 or newer) and macOS 14 Sonoma or newer.
- Apple's Command Line Tools, which bring the compiler and the macOS SDK. If you don't have
  them, open Terminal and run:

      xcode-select --install

  and follow the window that opens. If you already have them, keep them up to date in
  System Settings > General > Software Update: the build needs Apple clang 17 or newer.
- Your PS4 copy of Diablo III: Reaper of Souls - Ultimate Evil Edition (CUSA00242, or the
  European CUSA00433, not tested yet), dumped from your own console: the game folder and its
  update to game version 2.7.7 (update 1.47 for CUSA00242).
- About 45 GB free on the drive this folder is on.

Everything else the build needs is in toolchain/.

With RecompLauncher
-------------------
Install it from RecompLauncher and pick CUSA00242 (or CUSA00433) as the game. Leave the update
input empty when it sits beside the game as a -patch or -UPDATE folder, or is already copied
into the game folder. Press Set Up. The first setup takes from a few minutes to an hour or more.
Then press Play.

Without it
----------
1. Unzip this folder where it will stay, for example in your Games folder.
2. macOS marks every file of a downloaded zip as from the internet, and then refuses to run
   the programs in toolchain/ one by one. Clear that mark on this folder once, in Terminal
   (type the first part, then drag the folder onto the Terminal window and press Return):

       xattr -dr com.apple.quarantine /path/to/NSD3Recomp-<version>

3. Double-click NSD3Recomp.command. It opens in Terminal and asks for your PS4 game folder
   and its update folder (drag each folder onto the window and press Return). It doesn't ask
   for the update when it sits beside the game as CUSA00242-patch, or is already copied into
   the game folder. Then it builds the game; when it is done the game starts.
4. From then on, NSD3Recomp.command plays it.

From Terminal you can also give the folders yourself:

    ./NSD3Recomp.sh --prepare --game=/path/to/CUSA00242 --update=/path/to/CUSA00242-patch

A Switch copy
-------------
Instead of a PS4 copy you can use Diablo III: Eternal Collection for Nintendo Switch, updated
to 2.7.7: the folder you extracted your own dump into, holding exefs/ and romfs/ with the
update applied (docs/INSTALL.md's "Getting a Switch copy" at the address above says how). This
release can't open an NSP or XCI itself: extracting one needs your console's keys, which this
project never handles. Choose that folder as the game and leave the update out:

    ./NSD3Recomp.sh --prepare --game="/path/to/Diablo III 2.7.7"

The setup builds the game and needs about 2 GB free. The game draws with the Switch's own
shaders, translated as it meets them: the ones it met are translated before the next start.
Keep the folder where it is after setup.

A .nup (https://github.com/a55uka/nup) holding the game and its 2.7.7 update works in place of
the folder. It is plain files in one container, so no keys are needed: the setup unpacks it into
recompdata/switch-copy and needs about 18 GB free for that. Give the file as the game:

    ./NSD3Recomp.sh --prepare --game="/path/to/Diablo III.nup"

Where things go
---------------
Everything the setup and the game make is in recompdata/ here (or RecompLauncher's own data
folder):

    recompdata/saves/   your saves, and mods.txt (the Mods menu's choices)
    recompdata/logs/    the game's output (d3.log) and the setup's (setup.log), for bug reports
    recompdata/pack/    the files converted from your copy (about 30 GB)
    recompdata/build/   the built game
    recompdata/cache/   the game's translated shaders, made as it plays

Deleting recompdata/ resets the install: the next start sets it up from the beginning.

Keep your PS4 copy where it is: the game reads its archives from there.

Playing together on a network
-----------------------------
Up to four players on one home network (or a VPN between friends) can play together, each on
their own computer with their own release and saves. In the game, every player opens Network
Settings and picks Local Communication. The first time, macOS asks whether to let the game
accept incoming connections: allow it. Play this way only on networks you trust: the game's
own traffic is encrypted, but finding and joining games is not. The details are in
docs/LAN-COOP.md at https://github.com/loremipsum1077/NSD3Recomp.

Hosting an online server
------------------------
Friends can join a game you host over the internet, with a passcode, through a server that
runs on your computer with no window: start Host Server.command (double-click it). The first time it
builds the server (about as long as the game's build) and asks for its name and a passcode.
It opens its ports on your router by itself where the router allows it (UPnP), and shows the
address to give your friends. If macOS asks whether d3 may accept incoming connections, choose Allow. Ctrl-C or closing its window
stops it. Your friends add the server in the game's Network Settings (Add online server).
The step-by-step guide is docs/HOSTING.md at https://github.com/loremipsum1077/NSD3Recomp.

Mods
----
In a game, the pause menu's Mods entry (or F8).

Licenses
--------
NSD3Recomp is GPL-3.0-or-later (LICENSE.txt). THIRD-PARTY.txt lists each tool in toolchain/,
its license and its source.
