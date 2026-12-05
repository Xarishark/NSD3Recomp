Diablo III (NSD3Recomp) for Windows
===================================

This folder builds Diablo III on your PC from your own PS4 or Switch copy, then plays it. Nothing from
the game is in it: the game is compiled here from source, with the game data read from your
copy. https://github.com/loremipsum1077/NSD3Recomp has the details, and its
docs/INSTALL-WINDOWS.md has this guide with pictures.

What you need
-------------
- Your PS4 copy of Diablo III: Reaper of Souls - Ultimate Evil Edition (CUSA00242, or the
  European CUSA00433, not tested yet), dumped from your own console: the game folder and its
  update to game version 2.7.7 (update 1.47 for CUSA00242).
- About 45 GB free on the drive this folder is on.
- Windows 10 or 11 (x64), and a graphics card with Vulkan 1.3 (current NVIDIA, AMD and Intel
  drivers have it).

Nothing else: the compiler and every other tool the build needs are in toolchain/.

With RecompLauncher
-------------------
Install it from RecompLauncher and pick CUSA00242 (or CUSA00433) as the game. Leave the update
input empty when it sits beside the game as a -patch or -UPDATE folder, or is already copied
into the game folder. Press Set Up. The first setup takes from a few minutes to an hour or
more, depending on your PC. Then press Play.

Without it
----------
Double-click NSD3Recomp.exe. Before the game is built it opens a setup window: choose PS4 or
Switch, pick your folders with Browse..., and press Set up. The folders are checked as soon as
you pick them, and the window says what is wrong and how to fix it before the long build
starts. When it says "Ready to play", press Play. If the setup stops, recompdata\logs\setup.log
has everything it printed: attach it to a bug report. NSD3Recomp.exe --setup opens the window
again later.

Or, from a command prompt in this folder:

    start /wait NSD3Recomp.exe --prepare --game="D:\PS4\CUSA00242" --update="D:\PS4\CUSA00242-patch"

using your own folders. When it says "Ready to play", double-click NSD3Recomp.exe to play.

A Switch copy
-------------
Instead of a PS4 copy you can use Diablo III: Eternal Collection for Nintendo Switch, updated
to 2.7.7: the folder you extracted your own dump into, holding exefs/ and romfs/ with the
update applied (docs/INSTALL.md's "Getting a Switch copy" at the address above says how). This
release can't open an NSP or XCI itself: extracting one needs your console's keys, which this
project never handles. Choose that folder as the game and leave the update out:

    start /wait NSD3Recomp.exe --prepare --game="D:\Switch\Diablo III 2.7.7"

The setup builds the game and needs about 2 GB free. The game draws with the Switch's own
shaders, translated as it meets them: the ones it met are translated before the next start.
Keep the folder where it is after setup.

A .nup (https://github.com/a55uka/nup) holding the game and its 2.7.7 update works in place of
the folder. It is plain files in one container, so no keys are needed: the setup unpacks it into
recompdata/switch-copy and needs about 18 GB free for that. Give the file as the game:

    start /wait NSD3Recomp.exe --prepare --game="D:\Switch\Diablo III.nup"

Where things go
---------------
Everything the setup and the game make is in recompdata\ here (or RecompLauncher's own data
folder):

    recompdata\saves\   your saves, and mods.txt (the Mods menu's choices)
    recompdata\logs\    the game's output, for bug reports
    recompdata\pack\    the files converted from your copy (about 30 GB)
    recompdata\build\   the built game
    recompdata\cache\   the game's translated shaders, made as it plays

Deleting recompdata\ resets the install: the next setup starts from the beginning.

Links
-----
The game reads your PS4 archives where they are. With Developer Mode on (Settings > System >
For developers), or your copy on the same drive as this folder, it links to them; otherwise it
keeps a list of where they are. Keep your copy where it is: the game needs it to play.

Playing together on a network
-----------------------------
Up to four players on one home network (or a VPN between friends) can play together, each on
their own PC with their own release and saves. In the game, every player opens Network
Settings and picks Local Communication. To join someone, open the pause menu, press R (View
Players Nearby), move into the list with Right, pick the host and choose Join Party.

The first time, Windows asks whether to let the game through its firewall: allow it on
Private networks only, and check that your home network is set to Private. Play this way only
on networks you trust: the game's own traffic is encrypted, but finding and joining games is
not. If a host is not listed, start the game from a command prompt with the host's address:

    set D3_LDN_PEERS=192.168.1.20
    NSD3Recomp.exe

To turn it off, set the LAN co-op row on the Mods menu's Picture page to off; it takes
effect at the next start, and Local Communication then reports that it is unavailable. The details are in
docs/LAN-COOP.md at https://github.com/loremipsum1077/NSD3Recomp.

Hosting an online server
------------------------
Friends can join a game you host over the internet, with a passcode, through a server that
runs on your computer with no window: start Host Server.bat (double-click it). The first time it
builds the server (about as long as the game's build) and asks for its name and a passcode.
It opens its ports on your router by itself where the router allows it (UPnP), and shows the
address to give your friends. Windows asks whether d3.exe may use the network the first time: allow it. Ctrl-C or closing its window
stops it. Your friends add the server in the game's Network Settings (Add online server).
The step-by-step guide is docs/HOSTING.md at https://github.com/loremipsum1077/NSD3Recomp.

Mods
----
In a game, the pause menu's Mods entry (or F8).

Licenses
--------
NSD3Recomp is GPL-3.0-or-later (LICENSE.txt). THIRD-PARTY.txt lists each tool in toolchain/,
its license and its source.
