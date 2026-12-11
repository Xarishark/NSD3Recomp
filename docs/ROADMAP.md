# Roadmap

Goal: Diablo III 2.7.7 (the Switch's last update) playable offline on Windows, Linux, the
Steam Deck and macOS (Apple silicon), built from the decompiled source, using data from the
player's own PS4 or Switch copy. Android and iOS/iPadOS follow as betas, built on the player's
own computer from their Switch copy; iOS is sideload only and will never be on the App Store. The `2.6.2` branch, which builds the cartridge version, is kept
as it is.

## Latest release: v0.4.51

Released on 2026-12-11. New since v0.4.50:

- **Instant crafting no longer freezes the blacksmith**
  ([#301](https://github.com/loremipsum1077/NSD3Recomp/pull/301), for
  [#292](https://github.com/loremipsum1077/NSD3Recomp/issues/292)). With **Instant crafting** on,
  pressing Create Another could leave the crafted item frozen on "Complete" with no button
  prompts, and nothing was crafted. Every craft now goes through. With the option off nothing
  changes. Thanks to JaeBoz for the report.

## v0.4.50

Released on 2026-12-11. New since v0.4.49:

- **Angelic Crucible and Hellforge Ember can be used**
  ([#287](https://github.com/loremipsum1077/NSD3Recomp/pull/287), for
  [#281](https://github.com/loremipsum1077/NSD3Recomp/issues/281)). Pressing Use on them did
  nothing, as in the original console game, which never had a way to pick the item to use them
  on. Use now lists the items they can go on, the way Ramaladni's Gift does: level 70
  legendaries in your bags (not equipped, crafted or already sanctified) for the Crucible, and
  jewels for the Ember. Thanks to WeaponsLeft for the report.
- **Instant gem upgrades at the Urshi**
  ([#288](https://github.com/loremipsum1077/NSD3Recomp/pull/288), for
  [#282](https://github.com/loremipsum1077/NSD3Recomp/issues/282)). A new option, **Instant gem
  upgrades** on Mods: Gameplay (off by default): each press of Upgrade shows its result at once,
  with no animation and no Continue press, and the screen goes back to the list when no upgrades
  are left. Thanks to WeaponsLeft for the idea.
- **Item Labels** ([#284](https://github.com/loremipsum1077/NSD3Recomp/pull/284), by
  TheGrogNozzle). Ground items can show their names, in their quality colour, instead of icons.
  Turn it on with **Item Labels** on Mods: User Interface (off by default), and pick which kinds
  of item get a label on the **Item Label Options** page.
- **Shorter freeze before loading a new area**
  ([#297](https://github.com/loremipsum1077/NSD3Recomp/pull/297), for
  [#291](https://github.com/loremipsum1077/NSD3Recomp/issues/291)). Going to an area that isn't
  loaded yet (another act, a waypoint, a Town Portal) could freeze the picture for seconds before
  the loading screen, because the server kept checking for the area's files so fast that the
  main thread could hardly load them. In our tests the wait dropped from up to several seconds
  to well under one. Not yet tried on a Steam Deck. Thanks to JaeBoz for the report.
- **Follower name shadows with All followers at once**
  ([#296](https://github.com/loremipsum1077/NSD3Recomp/pull/296), for
  [#294](https://github.com/loremipsum1077/NSD3Recomp/issues/294)). The second and third
  followers' HUD frames showed a dark streak beside the portrait instead of a shadow behind the
  name. Thanks to WeaponsLeft for the report.
- **Says which game file is missing**
  ([#298](https://github.com/loremipsum1077/NSD3Recomp/pull/298), for
  [#290](https://github.com/loremipsum1077/NSD3Recomp/issues/290)). If the copy of the game you
  set up from was moved, deleted or is incomplete, the game stopped at start-up with "Game check
  failed: line 7982" (RecompLauncher called it a missing processor instruction). Now the
  launcher says the copy was moved, deleted or incomplete and names the missing archive, and the
  log does too. If you see this, run setup again with your copy. On Windows and macOS, file
  names in the copy's list are now matched in any letter case. Thanks to BlanchJoey for the
  report.
- For mod makers, used by D3 Ultimate Eternal Asset Studio
  ([#289](https://github.com/loremipsum1077/NSD3Recomp/pull/289)): Cheats-mod commands `effect`
  (play an effect group on the hero), `skill` (put a power on the skill bar with a rune) and
  `numbers on|off` (floating damage numbers). See `docs/MODS.md`.

## v0.4.49

Released on 2026-12-11. New since v0.4.48:

- **Frame cap "60 (console)" holds 60 with vsync on**
  ([#278](https://github.com/loremipsum1077/NSD3Recomp/pull/278), for
  [#272](https://github.com/loremipsum1077/NSD3Recomp/issues/272)). With vsync on, the default
  Frame cap let a 120 or 144 Hz display run the game at its own rate while the menu said 60. It
  now holds 60 with vsync too. Pick **None** if you want the display's rate. Thanks to Davb37 for
  the report.
- **Menu Wrap, on by default**
  ([#280](https://github.com/loremipsum1077/NSD3Recomp/pull/280), for
  [#275](https://github.com/loremipsum1077/NSD3Recomp/issues/275)). Up on the first entry of a
  menu list goes to the last, and down on the last goes to the first: Options, Mods pages, main
  and pause menus and the inventory lists. Only a new press wraps; holding stops at the end. Turn
  it off with **Menu Wrap** on Mods: User Interface. Thanks to alsettt for the idea.
- **No crash opening Conquests in Leaderboards**
  ([#283](https://github.com/loremipsum1077/NSD3Recomp/pull/283), for
  [#273](https://github.com/loremipsum1077/NSD3Recomp/issues/273)). When the season's conquest
  list came out empty, moving to the Conquests tab crashed with "invalid memory access at address
  0x38". The tab now shows "No entries found." instead. Thanks to radnet001 for the crash report.
- **Compact Inventory fixes**
  ([#277](https://github.com/loremipsum1077/NSD3Recomp/pull/277), by TheGrogNozzle). The new-item
  star on BAG category tiles sits in the top-right corner again, the Nephalem Obelisk's rift lists
  keep their normal layout, and Bag > Cosmetics keeps its four full-height rows.
- For mod makers, used by D3 Ultimate Eternal Asset Studio
  ([#271](https://github.com/loremipsum1077/NSD3Recomp/pull/271),
  [#285](https://github.com/loremipsum1077/NSD3Recomp/pull/285)): zone files can swap a share of
  their monsters for your own actor (`monster <actor> <percent>`, see `docs/ZONES.md`); the Loose
  Files mod takes new animation trees, names from `strings.txt` and item icons from `icons.txt`.
  None of this does anything unless you add those files.

## v0.4.48

Released on 2026-12-11. New since v0.4.47:

**PS4 players: run setup again after updating to this release** to get the PS4 game's own save
and message formats (below). Your save is upgraded once and a copy of the old one is kept.

- **Dark patches on the ground in the Highlands**
  ([#270](https://github.com/loremipsum1077/NSD3Recomp/pull/270), for
  [#231](https://github.com/loremipsum1077/NSD3Recomp/issues/231)). In some layouts of Southern
  and Northern Highlands, ground tiles were drawn with hard-edged dark patches and long straight
  dark bands. Their baked lighting textures came out partly black: for some texture heights (such
  as 512x280 and 512x292) the code that unpacks Switch textures picked the wrong tile height and
  read empty padding as picture. The rule now matches the layout recorded in every texture of the
  Switch's 2.7.7. 36 textures were affected: 29 ground lightmaps and 7 small UI pictures
  (text-box edges, two menu bars, the low-health overlay and the dye colour ramp). Any GPU, Mac
  included. Thanks to alsettt for the logs and screenshots.
- **PS4-only builds use the PS4 game's own save and message formats**
  ([#261](https://github.com/loremipsum1077/NSD3Recomp/pull/261),
  [#262](https://github.com/loremipsum1077/NSD3Recomp/pull/262)). Builds set up from a PS4 copy
  with the 2.7.7 update now save and talk in the same formats as the PS4 game itself. Run setup
  again to get them. At the first start the save folder is upgraded once, with the old files kept
  in `desktop-v1-backup`; older releases won't open an upgraded folder. These builds now play LAN
  co-op with Switch-data builds, and the Greater Rift picker remembers the last level. Copies
  without the update keep the old format.
- **LAN play with the PS4 version**
  ([#264](https://github.com/loremipsum1077/NSD3Recomp/pull/264), for
  [#86](https://github.com/loremipsum1077/NSD3Recomp/issues/86)). PC builds, PS4-only and
  Switch-data, can find, host and join LAN games with Diablo III on PS4 (update 1.47). Pick
  **LAN Play (PS4)** in Network Settings. Tested against the PS4 game's own code, not yet on a
  physical PS4.
- **Hideout obelisk in Campaign games**
  ([#269](https://github.com/loremipsum1077/NSD3Recomp/pull/269), for
  [#265](https://github.com/loremipsum1077/NSD3Recomp/issues/265)). Nephalem Rifts only exist in
  Adventure Mode. In a Campaign game, the hideout's obelisk opened a portal to an empty rift that
  was cancelled after a loading screen. It now just says "Nephalem Rifts are only open in
  Adventure Mode."
- For mod makers: an `asset` cheat command to test actors made with D3 Asset Studio
  ([#263](https://github.com/loremipsum1077/NSD3Recomp/pull/263)). It does nothing unless
  `D3_ASSET_STUDIO=1` is set.

## v0.4.47

Released on 2026-12-11. New since v0.4.46:

- **Linux full screen fills the screen on Wayland**
  ([#258](https://github.com/loremipsum1077/NSD3Recomp/pull/258), for
  [#256](https://github.com/loremipsum1077/NSD3Recomp/issues/256)). On native Wayland (for
  example CachyOS and other Arch-based systems, whose SDL2 runs on SDL3) the picture kept the
  window's old size after going full screen and was squashed into a stretched strip. The game now
  resizes its picture whenever the window changes. Windows, X11, Android and Mac are unchanged.
  Tested in WSL on Wayland and X11, not yet on a real KDE or GNOME desktop.
- **Follower Equipped pane updates on the first equip**
  (NSDiablo3Decomp 74dfef7, for
  [#235](https://github.com/loremipsum1077/NSD3Recomp/issues/235)). The first follower item
  equipped after starting the game could leave the Equipped pane on "No Items" until you left the
  screen. A bug in the original game; the pane now redraws after every change. Thanks to
  TheGrogNozzle for finding the cause.
- **Compact Inventory and PC Fonts fixes**
  ([#234](https://github.com/loremipsum1077/NSD3Recomp/pull/234), by TheGrogNozzle). The HUD
  mods page is now called **User Interface** and has a new **Compact Inventory** row (off by
  default) that shows five rows at a time in the inventory, follower inventory, stash list and
  bag screens instead of four. With PC Fonts on, shrine and Pool of Reflection text is no longer
  oversized, and a name already on screen no longer loses its first and last letters when PC
  Fonts is switched.
- **Android (beta): optional smaller textures**
  ([#259](https://github.com/loremipsum1077/NSD3Recomp/pull/259), for
  [#41](https://github.com/loremipsum1077/NSD3Recomp/issues/41)). Phones without BC texture
  support unpack every texture in memory. `D3_VULKAN_TEXTURE_HALF=1` in `d3.cfg` skips the
  largest level of big textures to save some memory (about 8% in our test), at the cost of softer
  heroes up close. Off by default. docs/ANDROID.md also notes that pads with an "Android HID" mode
  show up as two devices (R2 goes to player 2); switch the pad to its Xbox mode.

## v0.4.46

Released on 2026-12-11. New since v0.4.45:

**PS4 players: let setup run again after updating to this release.** Several fixes below come
from tables setup now reads from your own copy, so an old build won't have them. If the game
starts without running setup, run setup again by hand.

- **PS4 sounds play at the right speed**
  ([#250](https://github.com/loremipsum1077/NSD3Recomp/pull/250), for
  [#242](https://github.com/loremipsum1077/NSD3Recomp/issues/242)). Every PS4 sound is 48 kHz,
  but the PS4's sound banks list 44.1 kHz (or 22.05 kHz for some voice lines), so sounds played
  about 8% slow and some voice lines at under half speed and deep. They now play at their own
  rate. Switch data was not affected. Tested with our PS4 copy.
- **PS4 text colours match the console**
  ([#248](https://github.com/loremipsum1077/NSD3Recomp/pull/248), for
  [#245](https://github.com/loremipsum1077/NSD3Recomp/issues/245)). PS4-only builds used a
  made-up text colour table, so legendary names, blue affixes and flavour text looked washed out.
  Setup now finds the game's own table in your copy's update `eboot.bin` (only its hash is in this
  repository). Needs setup to run again. Tested with our PS4 copy.
- **Challenge checklists show their names with PS4 data**
  (NSDiablo3Decomp 4384e11, for
  [#236](https://github.com/loremipsum1077/NSD3Recomp/issues/236)). Lore books, quests, monsters
  and places in a challenge's checklist had checkboxes with no text. Needs setup to run again.
  Tested with our PS4 copy.
- **Hero error voice lines and monster effects match the console with PS4 data**
  ([#255](https://github.com/loremipsum1077/NSD3Recomp/pull/255), for
  [#252](https://github.com/loremipsum1077/NSD3Recomp/issues/252)). Like the text colours, these
  two tables are now read from your own copy: 59 errors that the console voices (mostly "I can't
  use that") were silent, and some monster effects (such as Sand Dervish whirlwinds) were
  missing or wrong. Needs setup to run again. Tested with our PS4 copy.
- **PS4-only saves keep every stat the console saves**
  (NSDiablo3Decomp df9a878, for
  [#254](https://github.com/loremipsum1077/NSD3Recomp/issues/254)). 13 stats, such as the skill
  kit and targeted legendary chances, weren't kept between sessions. Older saves load as before.
- **No speed bursts above 60 fps**
  ([#253](https://github.com/loremipsum1077/NSD3Recomp/pull/253), for
  [#247](https://github.com/loremipsum1077/NSD3Recomp/issues/247)). The game's clock smoothing
  was tuned for 60 fps; at 144-240 fps a short hitch made the game race ahead, stop, and race
  ahead again. Above 75 fps the game now uses the real elapsed time. At 60 fps and below nothing
  changes. Tested on Windows at 144 and 240 fps caps.
- **PlayStation circle on the world prompt in the Switch button scheme**
  ([#251](https://github.com/loremipsum1077/NSD3Recomp/pull/251), for
  [#249](https://github.com/loremipsum1077/NSD3Recomp/issues/249)). With PS4 data and the Switch
  scheme (or Auto with no pad), the prompt over people and things showed the Switch's A while the
  rest of the screen showed PlayStation buttons. It now shows the circle.

## v0.4.45

Released on 2026-12-10. New since v0.4.44:

- **Instant Town Portal works**
  ([#243](https://github.com/loremipsum1077/NSD3Recomp/pull/243), for
  [#237](https://github.com/loremipsum1077/NSD3Recomp/issues/237)). The mod never worked on any
  system: it shortened an old spell's timer that the Town Portal button doesn't use. With the mod
  on, Town Portal now skips the channel and the hero reaches town in about a second. Tested with
  our PS4 copy and Switch data.
- **World Bosses spawn where the hero can reach them**
  ([#244](https://github.com/loremipsum1077/NSD3Recomp/pull/244), for
  [#238](https://github.com/loremipsum1077/NSD3Recomp/issues/238)). The World Boss event could
  place the boss on a cliff, in water or at the map's edge, out of reach. The spot is now checked
  with the game's path finder and moved to ground the hero can walk to, and a boss that still
  can't be reached is brought to the hero. Tested with Switch data.

## v0.4.44

Released on 2026-12-10. New since v0.4.43:

- **Leaderboards open offline in seasonal games**
  ([#232](https://github.com/loremipsum1077/NSD3Recomp/pull/232), for
  [#221](https://github.com/loremipsum1077/NSD3Recomp/issues/221)). The game greyed out
  Leaderboards because it is never signed in online. It now opens from the pause menu in seasonal
  games and from Main menu > More while a season is on. The Conquests tab lists the season's
  conquests from the game's own data; the online lists say "No entries found." at once instead of
  waiting on Blizzard's servers. Tested with our PS4 copy and Switch data.
- **Dark patches on the Southern Highlands ground on GTX 10-series cards**
  ([#240](https://github.com/loremipsum1077/NSD3Recomp/pull/240), for
  [#231](https://github.com/loremipsum1077/NSD3Recomp/issues/231)). A few of the game's pixel
  shaders read a value their vertex shader never writes: the Switch's GPU reads it as a fixed
  value, but on Vulkan it is undefined, and with whole pipelines (the default on GTX 10-series
  since v0.4.40) it could show as dark, hard-edged patches. Vertex shaders now give every such
  value a defined one. With Switch data, the first start after updating translates all the shaders
  again, once (about 2 minutes). New: `--set vulkan_pipelines=1` lists the pipelines made in play.
- **Cutscene dialogue with stereo output**
  ([#222](https://github.com/loremipsum1077/NSD3Recomp/pull/222)). Cutscenes with 5.1 or 7.1 sound
  played only their first two channels on stereo output, so the dialogue in the centre channel was
  nearly silent (seen on a Mac with Switch data). The centre and surround channels are now mixed
  in.
- **75 and 90 fps frame caps** ([#224](https://github.com/loremipsum1077/NSD3Recomp/pull/224)) in
  Options > Video > Frame cap, for 75 Hz and 90 Hz displays.

## v0.4.43

Released on 2026-12-10. New since v0.4.42:

- **Colour-blind filter on Mods > Accessibility**
  ([#226](https://github.com/loremipsum1077/NSD3Recomp/pull/226)), off by default: Protanopia,
  Deuteranopia or Tritanopia correct the picture as the PC game's colour-blind option did (the
  consoles kept its colour tables but not the pass that uses them). Simulation modes, which show
  what a colour-blind player sees, are there too for checking. The HUD keeps its colours. Also on
  the F10 overlay. Vulkan and Metal; tested on Windows with our PS4 copy, not yet on a Mac.
- **Shadow detail up to 4096** ([#220](https://github.com/loremipsum1077/NSD3Recomp/pull/220),
  for [#160](https://github.com/loremipsum1077/NSD3Recomp/issues/160)). **Options > Video > Shadow
  detail** (at the next start) picks a 1024 (console), 2048 or 4096 shadow map and replaces the
  "Sharper shadows" row; existing settings are kept. 4096 is clearly sharper and cost no
  measurable GPU time on our RTX test card, but takes about 320 MB more graphics memory. Also fixed:
  `--set render_size` or `--set shadow_size` with a large size could crash at start.
- **Button Prompts on Mods > Controls**
  ([#225](https://github.com/loremipsum1077/NSD3Recomp/pull/225), for
  [#189](https://github.com/loremipsum1077/NSD3Recomp/issues/189)). The Layout row there only moves
  buttons, so picking PlayStation with a pad that reports as Xbox (most PC pads, such as 8BitDo's)
  still showed Xbox pictures. Controls now ends with the same Button Prompts row as Video, plus
  Restart.
- **Android: memory, heat and controller details in the log**
  ([#228](https://github.com/loremipsum1077/NSD3Recomp/pull/228), for
  [#41](https://github.com/loremipsum1077/NSD3Recomp/issues/41)). Every 30 seconds, and whenever
  Android warns about low memory or heat, the log says how much memory the game and phone use and
  the phone's heat status. Each controller's buttons, axes and mapping are logged when it connects
  (`D3_INPUT_TRACE=1` in `d3.cfg` adds the raw presses), and `SDL_GAMECONTROLLERCONFIG` in `d3.cfg`
  lets a corrected pad mapping be tried without a new build. This is to find why the game slowed
  down after about 20 minutes on a reporter's phone; nothing changes in play. See
  [ANDROID.md](ANDROID.md).
- **A wrong-draw checker for PS4 shaders**
  ([#227](https://github.com/loremipsum1077/NSD3Recomp/pull/227)), `tools/shader_check`, for
  developers: it runs each translated PS4 pixel shader beside the PC game's version of the same
  pass (from the Blizzard-Shaders reconstruction) and reports where they differ. With our PS4 copy,
  770 of 836 agree, 7 are known console/PC differences and no translation bugs were found. See
  [SHADERS.md](SHADERS.md). Nothing changes in the game.

## v0.4.42

Released on 2026-12-10. New since v0.4.41:

- **The Polish and Russian PS4 copy (CUSA00434)**
  ([#216](https://github.com/loremipsum1077/NSD3Recomp/pull/216), for
  [#212](https://github.com/loremipsum1077/NSD3Recomp/issues/212)). This release has only Polish
  and Russian archives (`plPL_*`, `ruRU_*`), so setup stopped with "Your copy has no English or
  Brazilian Portuguese archives". Setup now takes it and writes fonts and text for both languages,
  and the game starts in Russian (the Switch code it is built from has no Polish system language).
  **Options > Gameplay** on the main menu switches Text Language and Audio Language to Polish
  (confirm each row), and the choice is kept after a restart. Only the Russian voices are converted
  by default. Tested with a stand-in made from our American copy with its archives renamed, so the
  code path is checked but not the real Cyrillic and Polish text: reports from owners of this copy
  are welcome.
- **The comment guard deletes malware comments** instead of hiding them
  ([#215](https://github.com/loremipsum1077/NSD3Recomp/pull/215)), so nobody can expand one and read
  its command. Nothing changes in the game.

## v0.4.41

Released on 2026-12-10. New since v0.4.40:

- **LAN addresses in Network Settings, for VPNs such as Tailscale**
  ([#213](https://github.com/loremipsum1077/NSD3Recomp/pull/213), for
  [#41](https://github.com/loremipsum1077/NSD3Recomp/issues/41)). A VPN carries no LAN broadcasts,
  so games on it weren't found. **Options > Network Settings > LAN addresses** takes the other
  players' addresses (`host` or `host:port`, separated by commas), and Local Communication asks them
  directly, like `D3_LDN_PEERS`, which still works. They are kept in `lan_peers.txt` in the save
  folder. This is for phones above all, which have no environment to set; on Android the picture
  now also moves up above the on-screen keyboard while typing, so the text (a hero's name too) stays
  visible. Tested on Windows, Linux in WSL and the Android emulator; not yet on a real phone or a
  real Tailscale network.
- **Mac: frames in flight, MSAA and MetalFX temporal upscaling**
  ([#208](https://github.com/loremipsum1077/NSD3Recomp/pull/208), for
  [#157](https://github.com/loremipsum1077/NSD3Recomp/issues/157)). The Metal renderer catches up
  with recent Vulkan work: the next frame is drawn while the GPU finishes the last when the GPU
  holds the game back, **MSAA** 2x/4x, and the **Temporal upscaling** setting (FSR 3 on Vulkan)
  uses Apple's MetalFX temporal scaler, still experimental and softer than off. Texture detail's
  mip bias now works on Metal too. Tested on our test Mac with PS4 and Switch data.
- **Three cheat mods on Mods > Gameplay** ([#211](https://github.com/loremipsum1077/NSD3Recomp/pull/211),
  for [#171](https://github.com/loremipsum1077/NSD3Recomp/issues/171),
  [#172](https://github.com/loremipsum1077/NSD3Recomp/issues/172) and
  [#173](https://github.com/loremipsum1077/NSD3Recomp/issues/173)), all off by default: **No
  cooldown** (heroes' skills never wait and charges come back at once), **No paragon reset**
  (paragon points over a cap are no longer emptied) and **Huge pickup radius** (gold and globes
  from anywhere in the area). The Switch cheat codes posted for them also work in
  `cheats/codes.txt`.

## v0.4.40

Released on 2026-12-10. New since v0.4.39:

- **GTX 10-series graphics cards no longer reset**
  ([#207](https://github.com/loremipsum1077/NSD3Recomp/pull/207), for
  [#169](https://github.com/loremipsum1077/NSD3Recomp/issues/169)). On NVIDIA cards older than the
  RTX 20 / GTX 16 series, the picture could freeze while the sound went on, or the game closed, after
  a few minutes (the driver reported "device lost"). Every reset happened with Vulkan pipeline
  libraries on, and a 9-minute run with them off had none, so they are now off by default on those
  cards. The first time a new effect or area is drawn may hitch briefly while its pipeline is built;
  this fades as the shader cache fills. `--set vulkan_gpl=1` turns them back on.
- **Two test settings to find the exact cause**, off by default: `gpl_optimize=1` (pipelines
  joined with full optimisation) and `gpl_whole=<hash>` (pipelines using that shader built whole).
  They only matter with `--set vulkan_gpl=1` on those cards; see #169.

## v0.4.39

Released on 2026-12-10. The same game as v0.4.38, released again so that RecompLauncher scans it
afresh. v0.4.38's Linux archive was briefly flagged by two antivirus heuristics, which have since
cleared. Nothing in the game changed; see v0.4.38 below for what's new.

## v0.4.38

Released on 2026-12-10. New since v0.4.37:

- **Graphics troubleshooting settings work from the command line**
  ([#200](https://github.com/loremipsum1077/NSD3Recomp/pull/200), for
  [#169](https://github.com/loremipsum1077/NSD3Recomp/issues/169)). To find what resets GTX 10-series
  graphics cards, we may ask for a run with `vulkan_gpl=0` (the driver builds each pipeline whole),
  `frames_in_flight=1` or `shader_skip=<hash>`. These now go on the command line like
  `gpu_checkpoints`, for example `NSD3Recomp.exe --set gpu_checkpoints=1 --set vulkan_gpl=0`. Before,
  they had to be environment variables, and a stray space or PowerShell's `set` meant they were quietly
  ignored. Skipping a shader now also covers the pipelines built ahead at start-up.
- **Hold to repeat dashes** ([#202](https://github.com/loremipsum1077/NSD3Recomp/pull/202), for
  [#155](https://github.com/loremipsum1077/NSD3Recomp/issues/155)). A new **Hold to repeat dashes**
  row on **Options > Mods: Gameplay**, off by default. With a controller, skills such as Dashing
  Strike fire once at full range when held, as on the console. With this on, holding the button keeps
  firing them. Tested with the Monk on our PS4 copy. Barbarian and Necromancer skills and Switch
  data are not yet tried.
- **The Mac game builds again** ([#203](https://github.com/loremipsum1077/NSD3Recomp/pull/203)).
  v0.4.37's change for fewer area-entry hitches left the macOS game unable to link.

## v0.4.37

Released on 2026-12-10. New since v0.4.36:

- **Fewer hitches when entering a new area**
  ([#194](https://github.com/loremipsum1077/NSD3Recomp/pull/194), from Steam Deck reports on
  [#162](https://github.com/loremipsum1077/NSD3Recomp/issues/162)). Arriving somewhere new could
  stall the game for a few frames of 35 to 160 ms. About half of that was the game waiting on files
  that had already been read in the background but were loaded strictly in order. Ready files are
  now loaded first, and the game no longer blocks on a file another thread is still reading. With a
  loose-files folder, the sound banks (about 1.3 MB) are also kept in memory, so a new area no
  longer opens over a hundred small files in one frame. On the test PC, a cold run through 17 new
  areas had about half the stutter time it had before.
- **FSR 3 is sharper, and works with dynamic resolution** ([#194](https://github.com/loremipsum1077/NSD3Recomp/pull/194),
  [#162](https://github.com/loremipsum1077/NSD3Recomp/issues/162)). While FSR 3 draws the picture
  smaller, the world's textures now use a matching mip bias, so ground and walls stay close to
  native sharpness instead of going soft; the HUD is unchanged. Dynamic resolution now also shrinks
  FSR 3's render size when the GPU is busy: at 8K in a fight on the test PC, 100 fps went to 120.
- **Lighter settings on a Steam Deck** ([#196](https://github.com/loremipsum1077/NSD3Recomp/pull/196),
  [#162](https://github.com/loremipsum1077/NSD3Recomp/issues/162)). On a Deck, settings you haven't
  chosen yourself now start with MSAA and ambient occlusion off and FSR 1 and dynamic resolution on.
  Anything you have set still wins. `D3_STEAM_DECK=0` turns this off. Not yet confirmed on a real
  Steam Deck.
- **A Mods menu of its own** ([#188](https://github.com/loremipsum1077/NSD3Recomp/pull/188),
  contributed by @TheGrogNozzle, thank you). The main and pause menus have **Mods** right below
  **Options**, opening straight onto the mod categories. The old menu entry for the developer menu is
  now called **Designer Menu**, and mod labels are in Title Case.
- **Vsync changes apply at once on Vulkan** ([#193](https://github.com/loremipsum1077/NSD3Recomp/pull/193),
  contributed by @TheGrogNozzle, fixes [#192](https://github.com/loremipsum1077/NSD3Recomp/issues/192)).
  Turning Vsync on or off in Options now changes how frames are shown right away, and Vsync on no
  longer tears.

## v0.4.36

Released on 2026-12-09. New since v0.4.35:

- **Solo Seasonal challenges from older saves count again**
  ([#190](https://github.com/loremipsum1077/NSD3Recomp/pull/190), follow-up to
  [#182](https://github.com/loremipsum1077/NSD3Recomp/issues/182)). v0.4.35 files new awards under
  the right set, but Solo Seasonal challenges earned on an older version stayed grey, because the
  game never awards a challenge whose progress is already complete. When a save loads, each such
  challenge is now recorded as earned, with its original date and no banners. Saves without the
  problem are left alone.
- **No-hero dedicated server no longer crashes at start**
  ([#184](https://github.com/loremipsum1077/NSD3Recomp/pull/184), reported on
  [#42](https://github.com/loremipsum1077/NSD3Recomp/issues/42)). Host Server with no hero of its
  own could crash right after "the game server is listening". The server's hero now leaves the party
  only after the game is made, so the act and quest still come from the save.

## v0.4.35

Released on 2026-12-09. New since v0.4.34:

- **Smoother frame rate when the CPU and GPU each take about half the frame**
  ([#186](https://github.com/loremipsum1077/NSD3Recomp/pull/186), from a Steam Deck retest on
  [#162](https://github.com/loremipsum1077/NSD3Recomp/issues/162)). The Vulkan renderer only drew
  the next frame while the GPU worked on the last one when the GPU alone set the pace. When the
  game's own work and the GPU's together miss the frame, but each would fit alone, it waited for
  each frame in turn: a Steam Deck at 1080p took 11 ms of game time and 13 ms of GPU time one after
  the other and ran at about 38 fps, but held 60 when the two were overlapped. It now overlaps them
  in that case too. On the test PC, 4K with MSAA 4x and ambient occlusion at a 144 cap went from
  about 130 to 143.5 fps in a fight; lighter settings run as before, with even frame times. Not yet
  confirmed on a real Steam Deck.
- **New HUD options** ([#185](https://github.com/loremipsum1077/NSD3Recomp/pull/185), contributed in
  [#178](https://github.com/loremipsum1077/NSD3Recomp/pull/178) by @TheGrogNozzle, thank you). In
  Options > Mods: HUD: **Buff Countdown** (seconds left on your buffs), **Status** (location,
  difficulty, monster level and an optional clock in the top right), **Xbox Controller Buttons**
  (Xbox button letters with PS4 data), **PC Fonts** (the PC game's fonts for enemy names, damage
  numbers and pickup text) and **Anointed Item Level** (the real required level of Anointed items).
  All off by default. See [MODS.md](https://github.com/loremipsum1077/NSD3Recomp/blob/dev/docs/MODS.md).
- **Challenges and achievements shown once, and Solo Seasonal challenges count** (decomp,
  [#182](https://github.com/loremipsum1077/NSD3Recomp/issues/182)). Awards for the Solo Seasonal
  set were saved under the wrong set, so each banner showed twice and Solo Seasonal challenges
  stayed grey. New awards now go to the right set, and a shared award shows one banner, as in 2.7.7.
- **Season Journey rewards panel drawn right** (decomp,
  [#181](https://github.com/loremipsum1077/NSD3Recomp/issues/181)). An empty left panel was always on
  screen, and on chapters 2 to 4 the rewards ran outside their frame. The left panel now shows only
  when it holds portraits.

Re-run setup (the launcher does it after an update) to get the decomp fixes.

## v0.4.34

Released on 2026-12-09. New since v0.4.33:

- **Dynamic resolution that works, and 40 and 45 fps caps**
  ([#179](https://github.com/loremipsum1077/NSD3Recomp/pull/179), from a Steam Deck report on
  [#162](https://github.com/loremipsum1077/NSD3Recomp/issues/162)). The Switch's own dynamic
  resolution was always in the game but never acted: it went by a frame time that our renderers
  answered with the CPU's time, not the GPU's. It now gets the GPU's real time and aims for your
  frame cap. Turn it on in Options > Video > **Dynamic resolution**; **Lowest dynamic size** says
  how small it may go (50 to 85%, the Switch's 70% by default). It draws the world smaller in busy
  fights and back to full size when things calm down; the HUD stays sharp. Off by default, and
  nothing changes while it's off. Frame cap also offers **40** and **45**, which suit the Steam
  Deck's screen. On a GPU-heavy test, busy fights ran 16-21% faster, and with a 60 cap it held 60
  through a growing fight. Tested on Windows (Vulkan) and in WSL; not yet on a real Steam Deck or a Mac.
- **Torment XIV to XVI open at level 70** (decomp,
  [#167](https://github.com/loremipsum1077/NSD3Recomp/issues/167)). The difficulty table still had
  2.6.2's 17 rows, so the three highest Torment levels stayed locked. Re-run setup (the launcher does
  it after an update) to get the fix.

## v0.4.33

Released on 2026-12-09. New since v0.4.32:

- **Android (beta): the picture is no longer sideways on phones**
  ([#176](https://github.com/loremipsum1077/NSD3Recomp/pull/176), for
  [#41](https://github.com/loremipsum1077/NSD3Recomp/issues/41)). Phones report their screen in
  portrait and turned, and the game drew its landscape picture squeezed into that portrait shape,
  so it showed sideways. The picture is now made in landscape and Android turns it. Tested in the
  Android emulator set up as a portrait phone, turned both ways; not yet on a real phone. Android
  players rebuild their APK from the PC with this release (`NSD3Recomp.exe --android`).

## v0.4.32

Released on 2026-12-09. New since v0.4.31:

- **Smoother on a busy graphics card, and frame caps past 133 fps**
  ([#165](https://github.com/loremipsum1077/NSD3Recomp/pull/165), for
  [#157](https://github.com/loremipsum1077/NSD3Recomp/issues/157) and
  [#161](https://github.com/loremipsum1077/NSD3Recomp/issues/161)). On Vulkan (Windows, Linux), the
  next frame is now drawn while the graphics card is still finishing the last one, when the card
  is what holds the game back. At 8K with MSAA 4x on our test PC that is about 22% more frames a
  second, and the slowest frames take half as long. The game's own frame limiter kept every PC
  near 133 fps; it is gone, and **Options > Video > Frame cap** adds 144, 165 and 240 ("none" goes
  up to 360). With vsync off, frames are shown at once, and the game drops to 30 fps while its
  window is minimised. Metal (Mac, iOS) doesn't keep frames in flight yet.
- **No blank "Anniversary_Buff_EXPMF" buff icons**
  ([#166](https://github.com/loremipsum1077/NSD3Recomp/pull/166), for
  [#152](https://github.com/loremipsum1077/NSD3Recomp/issues/152)). With season themes or the
  community buff events on together with the Anniversary event, every buff was given twice, and the
  second copy showed as a blank icon. They now all go under the event's chest icon. Tested with our
  PS4 copy.
- **A graphics card reset no longer freezes the picture**
  ([#170](https://github.com/loremipsum1077/NSD3Recomp/pull/170), for
  [#169](https://github.com/loremipsum1077/NSD3Recomp/issues/169)). When a draw takes too long,
  Windows resets the graphics card. The game used to keep running behind the last picture; now it
  writes `vulkan: the graphics card stopped responding` to `d3.log` and closes the normal way,
  saving first. Started with `--set gpu_checkpoints=1` on an NVIDIA card, the log also names the
  shaders of the last draws, so we can find the one at fault.

## v0.4.31

Released on 2026-12-09. New since v0.4.30, both mods off by default:

- **All followers at once** ([#154](https://github.com/loremipsum1077/NSD3Recomp/pull/154),
  for [#107](https://github.com/loremipsum1077/NSD3Recomp/issues/107)). Turn on **All followers at
  once** on **Options > Mods: Gameplay** and, once your own follower is out, the Templar, Scoundrel
  and Enchantress you have met all come out together, each with its own saved gear, skills and level.
  On the follower screen, with the ring of slots selected, LT and RT switch which follower you see,
  equip and train. Each follower gets its own portrait and health bar at the top left. Dismiss sends
  them all away. The game's own rules stay: followers only when playing alone, and none in Greater
  Rifts, the Challenge Rift or PvP. Saves don't change. Tested on Windows with our PS4 copy and with
  Switch data. Known issues: a faint dark smear beside the second and third portraits, and sometimes
  no follower is out after reloading a game (rehire it; gear and skills are kept). The second one
  also happens with the mod off, so it isn't caused by this mod. Not yet tried: other players
  joining, and town portals.
- **Buff countdown** ([#151](https://github.com/loremipsum1077/NSD3Recomp/pull/151), for
  [#149](https://github.com/loremipsum1077/NSD3Recomp/issues/149)), contributed by
  @TheGrogNozzle. A new **Options > Mods: HUD** page has **Buff countdown**, which shows the
  seconds left (for example `12s`) above each buff icon, and **Countdown color** (White or Gold).
  Buffs without an end show no number. Known issues: with more than 7 buffs, the second row of icons
  covers the numbers of the first, and a buff already running when you turn the mod on gets no number.
- One fix that applies with the follower mod off too: a dismissed follower's body now goes away
  with it.

## v0.4.30

Released on 2026-12-08. New since v0.4.28 (v0.4.29 was tagged but never published, because it
still had the start-up bug below):

- **The game starts again from RecompLauncher**
  ([#148](https://github.com/loremipsum1077/NSD3Recomp/pull/148)). After updating in
  RecompLauncher, pressing Play could show "The game is not built yet (no {data}/ps4\build\d3.exe)"
  even though the game was built. RecompLauncher doesn't fill in `{data}` in each game's own
  arguments, so the launcher got the text `{data}` instead of the real folder. Every release that
  lists PS4 and Switch as two games was affected. The launcher (Windows, Linux and macOS) now fills
  it in itself. Tested on Windows with our PS4 copy from RecompLauncher; Linux and macOS untested.
  If you added a `--data=...` launch option in RecompLauncher to get around this, remove it after
  updating, because launch options are shared by the PS4 and Switch tiles.
- **Gold and item pickup text the right size with PS4 data**
  (decomp fix, for [#144](https://github.com/loremipsum1077/NSD3Recomp/issues/144)). With the PS4
  copy, floating pickup text drew too big and fell sideways instead of floating up, because setup
  picked the wrong particle for it. Setup now uses the console game's own names for 43 fixed slots
  (pickup text, bounty and rift reward classes, hit flash, some particles, sounds and tutorials).
  PS4 players: let setup run again after updating so it rebuilds with the corrected names.
- **Pictures in the zones guide**
  ([#147](https://github.com/loremipsum1077/NSD3Recomp/pull/147)). [docs/ZONES.md](ZONES.md) now
  shows the zone builder and Act VI.

## v0.4.28

Released on 2026-12-08. New since v0.4.27:

- **Opening the stash no longer closes the game with Simplified Chinese text on Switch data**
  (decomp fix, for [#138](https://github.com/loremipsum1077/NSD3Recomp/issues/138)). With the
  Switch copy's text set to Chinese (Simplified), the game stopped with "Game check failed: line
  1586" as soon as it had to name a magic item, for example on opening the stash. The game's item
  naming had no rule for the Switch's own Simplified Chinese language, so it now uses the same rules
  as the other Simplified Chinese. Tested on Windows with Switch data (stash, compare, bag and
  vendor item names in Chinese) and with English Switch and PS4 data; Mac untested.
- **Player-made zones and Act VI (beta)**
  ([#141](https://github.com/loremipsum1077/NSD3Recomp/pull/141), builds on the hideout from
  [#67](https://github.com/loremipsum1077/NSD3Recomp/issues/67)). Build hostile zones from your own
  copy's tiles with the zone builder (F8 > Cheats > Zone builder), or write them as text files in
  `<save folder>/zones/`. A zone borrows another area's monsters, keeps its tiles' chests, shrines
  and lights, gets a pin on its act's map, and can have a boss (with a "cleared" banner), up to four
  exits and a random layout for indoor tilesets. Once you make an Act VI zone, a sixth act page
  appears on the world map in adventure mode. Nothing from the game is shipped: each game builds its
  zones from its own data. The new guide [docs/ZONES.md](ZONES.md) walks through the builder, zone files and Act VI. Tested on Windows with PS4 and Switch data. Not
  tested: co-op (zones are host-only for now, like the hideout), Mac and Linux, zones in Acts III
  to V, and the story-mode way into Act VI.
- **Cheats and theme status files update on Windows**
  ([#143](https://github.com/loremipsum1077/NSD3Recomp/pull/143)). On Windows the cheats and theme
  folders' `status.json`, `items.json` and `themes.json` kept their first version and every later
  write was left in a `.tmp` file, so pages reading them saw stale data. They are replaced properly
  now. Tested on Windows with Switch data.

## v0.4.27

Released on 2026-12-08. New since v0.4.26:

- **Skill cooldown sweeps are drawn again**
  ([#139](https://github.com/loremipsum1077/NSD3Recomp/pull/139), fixes
  [#137](https://github.com/loremipsum1077/NSD3Recomp/issues/137)). After you used a skill, its
  hotbar icon showed only a small orange dot instead of the orange sweep that fills in as the
  cooldown runs. Neither renderer (Vulkan on Windows and Linux, Metal on macOS) drew the game's
  shapes that come without an index list, so they were silently dropped. They are drawn now. That
  also brings back the rotating wedge on skills with charges, and the game's other simple shapes
  (pie charts, lines and rectangles). Tested on Windows (Vulkan) and macOS (Metal) with PS4 and
  Switch data; the potion's cooldown sweep is untested.

## v0.4.26

Released on 2026-12-08. New since v0.4.25:

- **PS4 installs no longer link the game's archives, so they look their real size**
  ([#134](https://github.com/loremipsum1077/NSD3Recomp/pull/134), fixes
  [#132](https://github.com/loremipsum1077/NSD3Recomp/issues/132)). The setup used to hard-link
  your PS4 copy's archives into `recompdata`, and Windows Explorer counts a hard-linked file twice,
  so a ~63 GB install showed as about 110 GB. The game now reads the archives straight from your
  copy, and `recompdata` holds only the converted files (about 15 GB). Running the setup again on an
  older install removes its links and leaves your copy untouched. Because the game reads from your
  copy, keep it where it is: if you move or delete it, NSD3Recomp names the missing archive and opens
  the setup so you can point it at the new place. Also fixed: adding a Switch language pack to an
  existing install wrote into the release's own folder instead of the data folder. Tested on Windows
  with PS4 data; Linux, macOS and Switch data are untested.
- **No hit flash, on a new Mods: Accessibility page**
  ([#135](https://github.com/loremipsum1077/NSD3Recomp/pull/135), for
  [#133](https://github.com/loremipsum1077/NSD3Recomp/issues/133)). For players sensitive to flashing
  light, a new row turns off the bright white flash monsters show when hit. It is off by default and
  takes effect at once. The page is in Options after Mods: Keyboard and mouse, and in the F10
  overlay. Skill effects stay as bright as before. Tested on Windows with PS4 and Switch data.
- **Follower armour slots work again**
  (NSDiablo3Decomp 929973b, fixes
  [#131](https://github.com/loremipsum1077/NSD3Recomp/issues/131)). On the follower screen the eight
  armour slots that 2.7.7 added (head, shoulders, chest, hands, belt, legs, feet, wrists) listed every
  item and none could be equipped. Each now lists only its own items, and they equip and stay on
  after a restart. Tested on Windows with PS4 data and the Templar; the Scoundrel, the Enchantress
  and Switch data are untested.

## v0.4.25

Released on 2026-12-08. New since v0.4.24:

- **Adventure Mode from the start**
  ([#130](https://github.com/loremipsum1077/NSD3Recomp/pull/130), for
  [#129](https://github.com/loremipsum1077/NSD3Recomp/issues/129)). A new row in Options > Mods:
  Gameplay lets every hero pick Adventure Mode without finishing the story first. It is off by
  default and needs no restart: turn it on, then pick Adventure in Game Settings. If you turn it off
  later, a hero already in Adventure Mode can continue there until you pick Campaign. Tested on
  Windows with PS4 data and a normal hero; hardcore heroes, co-op and Switch data are untested.
- **Fewer stutters in new areas and menus with PS4 data**
  ([#127](https://github.com/loremipsum1077/NSD3Recomp/pull/127)). Converted textures, models and
  sounds are now read ahead in the background instead of while the game waits. On our first-play
  test route the total stutter time went from about 1.4 s to 0.4-0.5 s, not counting the freeze when
  a game starts, which is also a little shorter. The first frame comes about 0.2 s later. Tested on
  Windows with an NVIDIA card only. If something loads wrong, try starting with the environment
  variable `D3_LOOSE_READ_AHEAD=0` and please report it.

## v0.4.24

Released on 2026-12-07. New since v0.4.23:

- **Japanese, Chinese and Korean text, and spoken languages from Switch language packs**
  ([#126](https://github.com/loremipsum1077/NSD3Recomp/pull/126), for
  [#122](https://github.com/loremipsum1077/NSD3Recomp/issues/122)). With Switch data, picking a text
  language other than the copy's own went back to English, although the game has their text: every
  Text Language in Options now works, Japanese, Chinese and Korean included (all 13 checked). Spoken Japanese,
  Chinese, Korean and some other languages are free language packs on the Switch, which the setup
  didn't read. Put your dump of a pack's RomFS in a `language-packs` folder in your Switch copy (or
  keep it in your `.nup`) and run the setup again: its archives are linked in beside the game's,
  with no rebuild. Picking a spoken language you have no pack for now says so instead of quietly
  going back. [INSTALL.md](INSTALL.md#getting-a-switch-copy) says where the packs go. We don't own
  a pack, so spoken languages from a pack are untested: please tell us on #122 whether they work.

## v0.4.23

Released on 2026-12-07. New since v0.4.22:

- **Ground drawn in Leoric's Manor Courtyard and the Northern Highlands with PS4 data**
  ([#123](https://github.com/loremipsum1077/NSD3Recomp/pull/123), fixes
  [#121](https://github.com/loremipsum1077/NSD3Recomp/issues/121)). The ground there was missing and
  showed as flat lavender, because one floor shader didn't fit the PS4 conversion. A game you
  already set up converts only its shaders again the next time setup runs, which takes a couple of
  seconds. Switch data was never affected. Tested on Windows; the Mac is untested.
- **The interact prompt shows with every controller icon set on PS4 data**
  ([#124](https://github.com/loremipsum1077/NSD3Recomp/pull/124), fixes
  [#120](https://github.com/loremipsum1077/NSD3Recomp/issues/120)). With Xbox or Switch icons, the
  button over people and things you can talk to or use was missing. It now shows Xbox A, Switch A or
  the PlayStation cross to match your icons, and the cross is blue again instead of orange.
  Tested on Windows; the Mac is untested.
- **Faster start and fewer loading stutters**
  ([#115](https://github.com/loremipsum1077/NSD3Recomp/pull/115),
  [#117](https://github.com/loremipsum1077/NSD3Recomp/pull/117),
  [#119](https://github.com/loremipsum1077/NSD3Recomp/pull/119)). The game no longer checks
  thousands of files one by one as it loads, so the first frame comes in under 4 s instead of over
  8 s on our test PC. Music and ambience no longer make the game wait, the freeze when a game
  starts is about half as long, and the run of slow frames on entering a new area with PS4 data is
  gone. If textures look wrong on Windows or Linux, try starting with the environment variable
  `D3_VULKAN_IMAGE_BLOCKS=0` and please report it.
- **Fewer stutters on the Mac the first time you see something**
  ([#118](https://github.com/loremipsum1077/NSD3Recomp/pull/118)). With the Metal renderer, PS4
  shaders are compiled as the game starts and pipelines are made ahead of their first draw, for PS4
  and Switch data. On our first-play test route stutters went from 81 to about 12 with PS4 data and
  from 40 to about 7 with Switch data. Start with `D3_METAL_AHEAD=0` to turn it off. Tested on
  Apple silicon only; not on iPhone or iPad.

## v0.4.22

Released on 2026-12-07. New since v0.4.21:

- **NEW, BETA: your own hideout, and a builder to change it**
  ([#108](https://github.com/loremipsum1077/NSD3Recomp/pull/108),
  [#114](https://github.com/loremipsum1077/NSD3Recomp/pull/114), for
  [#67](https://github.com/loremipsum1077/NSD3Recomp/issues/67)). A home with the town's services:
  stash, Kanai's Cube, waypoint, rifts, armory, artisans, merchants, Kadala, followers, and Tyrael
  for bounty rewards. The builder lets you add, swap and remove dungeon tiles from your own copy of
  the game, look at each one in place first, and put every station where you want it. Turn on
  **Player hideout** in Options > Mods: World and events and choose **Restart now**; then find "The
  Nephalem's Archive" on the waypoint map. **Hideout is home** makes town portals lead there. In
  co-op only the host has a hideout. Not on Android, iPhone or iPad yet. The guide is
  [HIDEOUT.md](HIDEOUT.md). **This is a beta and has only been tried on a few set-ups: please
  [report any issues](https://github.com/loremipsum1077/NSD3Recomp/issues/new/choose) you find.**
- **Much smaller PS4 installs**
  ([#110](https://github.com/loremipsum1077/NSD3Recomp/pull/110),
  [#112](https://github.com/loremipsum1077/NSD3Recomp/pull/112)). The game now plays the sound and
  voices straight from your PS4 copy instead of converting them. That saves about 16 GB, and 10 GB
  for each extra voice language. Every language your copy has works as **Audio Language** with no
  extra setup, so the voice choices are gone from the setup window and RecompLauncher.
  **Keep your PS4 copy where it is: the game needs it to play.** A game you already set up
  shrinks the next time setup runs. That needs about 16 GB free for a few minutes; with less, setup
  says how much to free, and the game plays meanwhile. Tested on Windows only: please report any
  sound that is missing or wrong.
- **Setup works on the Mac again**
  ([#114](https://github.com/loremipsum1077/NSD3Recomp/pull/114)). In v0.4.20 and v0.4.21, building
  the game on a Mac stopped with a link error.
- **Fewer stutters the first time you see something**
  ([#113](https://github.com/loremipsum1077/NSD3Recomp/pull/113)). On Windows and Linux, shaders are
  now compiled while the game loads instead of when they are first drawn, and kept for the next
  start. On our first-play test route stutters went from 39 to 13. **Tested on NVIDIA on Windows
  only.** AMD, Intel and Linux are untested: if something looks wrong or the game crashes, please
  report it with `d3.log`, and try starting with the environment variable `D3_VULKAN_GPL=0`.
- **A menu over the game (F10)**
  ([#111](https://github.com/loremipsum1077/NSD3Recomp/pull/111)). `F10`, or a controller's two
  middle buttons together, opens a menu with every Mods setting, for the mouse, keyboard or
  controller. You can add pages of your own with simple text files: see
  [OVERLAY.md](OVERLAY.md). Windows, Linux and macOS; tested on Windows.
- **Season themes stack**
  ([#101](https://github.com/loremipsum1077/NSD3Recomp/pull/101), for
  [#99](https://github.com/loremipsum1077/NSD3Recomp/issues/99)). Turn on as many season themes at
  once as you like, each with its own row, in Options > Mods: World and events or the pause menu's
  **Mods** > Season themes.
- **More options in Mods: Gameplay**
  ([#109](https://github.com/loremipsum1077/NSD3Recomp/pull/109), for
  [#100](https://github.com/loremipsum1077/NSD3Recomp/issues/100)), all off until you choose them.
  **Pick up everything** takes any item you walk over. **Bigger stash** opens the five console tabs
  for free, or 13 tabs (910 slots). **Nephalem Glory always on** keeps the bonus without its globes.
  **Unlock all cosmetics** gives every wing, pet, portrait frame and pennant, and **Unlock all
  transmog** every appearance at the Mystic. What those two unlock, and the bigger stash, stay if
  you turn the option off.

## v0.4.21

Released on 2026-12-06. New since v0.4.20:

- **Two games in RecompLauncher**
  ([#98](https://github.com/loremipsum1077/NSD3Recomp/pull/98)). RecompLauncher now lists
  **Diablo III: Eternal Collection (Switch copy)** and **Diablo III: Reaper of Souls – Ultimate
  Evil Edition (PS4 copy)** as two games, installed and updated together. Open the one for your
  copy: its setup asks only for that copy. With both copies, set up both; each keeps its own
  build and saves, since the PS4 and Switch saves differ. The settings and Mods choices are
  shared. Your next setup moves a game you already set up, with its saves, into its copy's
  folder, so nothing is built again. If that folder already holds older saves, setup stops,
  moves nothing, and tells you which folder to rename. Without RecompLauncher nothing changes.

## v0.4.20

Released on 2026-12-06. New since v0.4.19:

- **Change your keys and mouse buttons**
  ([#89](https://github.com/loremipsum1077/NSD3Recomp/pull/89)). The new page Options > **Mods:
  Keyboard and mouse** sets the key for every direction and button, and what each mouse button
  does, the middle and side buttons included. Choose a row, press accept, then press the new key.
- **Right-click attack no longer gets stuck**
  ([#89](https://github.com/loremipsum1077/NSD3Recomp/pull/89), for
  [#91](https://github.com/loremipsum1077/NSD3Recomp/issues/91)). With the mouse on, the hero
  kept attacking after you let go of the right button. They now stop when you do.
- **PS4 voices in other languages**
  ([#94](https://github.com/loremipsum1077/NSD3Recomp/pull/94), for
  [#18](https://github.com/loremipsum1077/NSD3Recomp/issues/18)). Choosing another Audio Language
  changed the text and cutscenes but left the voices English. Tick the languages you want in the
  setup window (or under **Voices** in RecompLauncher) and set up again. Each takes about 10 GB.
  Tested with French and Spanish. After this update, setup converts a PS4 copy's voices once
  more, which takes a few minutes.
- **Brazilian PS4 copies**
  ([#97](https://github.com/loremipsum1077/NSD3Recomp/pull/97)). Setup now takes `CUSA00243`, and
  a copy with no English runs in Brazilian Portuguese. A save made with another copy follows the
  language of the copy you play. Tested with a simulated Brazilian copy, not a real one yet. Setup
  also explains why the game can't be played without its update.
- **FSR 3 upscaling (experimental)**
  ([#93](https://github.com/loremipsum1077/NSD3Recomp/pull/93)). On Windows and Linux, Options >
  Video > **FSR 3 upscaling** draws the world smaller and rebuilds the full-size picture; the HUD
  stays sharp. Off by default. Moving monsters can smear a little.
- **Rotating seasons**
  ([#88](https://github.com/loremipsum1077/NSD3Recomp/pull/88)). Options > Mods: World and events >
  **New season every** starts a new season by itself every 15, 30, 60 or 90 days. When one ends,
  its heroes, stash and Paragon levels become non-seasonal. Off by default. The Mailbox's Season
  Cache, where the ended season's stash items go, now opens offline too.
- **More options in Mods: Gameplay**, all off until you choose them. **Hero takes no damage**
  ([#96](https://github.com/loremipsum1077/NSD3Recomp/pull/96), for
  [#92](https://github.com/loremipsum1077/NSD3Recomp/issues/92)) is a god mode for every hero in
  the host's game. **Other editions' cosmetics**
  ([#95](https://github.com/loremipsum1077/NSD3Recomp/pull/95)) unlocks the Switch's wings, Cucco
  pet, Triforce frame and Ganondorf transmog, and the PlayStation 3's wings. **Target marker**
  ([#83](https://github.com/loremipsum1077/NSD3Recomp/pull/83), for
  [#55](https://github.com/loremipsum1077/NSD3Recomp/issues/55)) shows the targeted enemy with the
  red outline, an arrow above it, both or neither.
- **Launcher extras**
  ([#90](https://github.com/loremipsum1077/NSD3Recomp/pull/90)). **Add to Steam** in the Windows
  setup window, or `--steam-shortcut`, adds the game to your Steam library with artwork made from
  your own PS4 copy; close Steam first. The Windows setup window works with a controller.
  `--set name=value` changes a setting for one run. Discord presence is there for those who set up
  their own Discord application id; without one nothing is shown.
- **Frame pacing log**
  ([#87](https://github.com/loremipsum1077/NSD3Recomp/pull/87)). If the game stutters, turn on
  Options > Video > **Frame pacing log**, play until it happens, and attach `d3.log` to your bug
  report.

Correction to v0.4.19's notes: **Quiet start** is off until you turn it on in Options > Mods:
Gameplay, on new installs too.

## v0.4.19

Released on 2026-12-06. New since v0.4.18:

- **Ultrawide and 16:10 screens**
  ([#78](https://github.com/loremipsum1077/NSD3Recomp/pull/78)). Options > Video > **Render
  size** now has 21:9 (2560x1080, 3440x1440), 32:9 (3840x1080, 5120x1440) and 16:10 (1920x1200,
  the Steam Deck's shape, and 2560x1600) sizes. Wider screens see more to the sides instead of
  black bars, and 16:10 sees more above and below. The title screen's backdrop shows a
  thin seam at the sides.
- **Upscaling, anti-aliasing and picture filters on Windows and Linux**
  ([#81](https://github.com/loremipsum1077/NSD3Recomp/pull/81)). New rows in Options > Video:
  **FSR 1 upscaling**, **Sharpening**, **MSAA** (2x or 4x) and **Ambient occlusion**, and the
  Mac's picture filters (colour looks, vignette, fog, outlines and the rest) are now in Mods:
  Looks here too. All are off unless you turn them on. **FXAA**, the game's own edge smoothing,
  can be turned off on every system. Tested on an NVIDIA card only so far.
- **Each controller keeps its own heroes in local co-op**
  ([#80](https://github.com/loremipsum1077/NSD3Recomp/pull/80)). Players 2 to 4 used to sign in
  as player 1 and share that save. Now each controller gets a profile of its own, with its own
  heroes, stash and Paragon levels, and the game remembers which controller plays which. Player
  1's save stays where it is. Options > Multiplayer > **Local co-op saves** set to **guests**
  makes players 2 to 4 guests instead, whose heroes aren't kept. This also fixes player 1's hero
  being saved with player 2's gender after playing together.
- **European PS4 copies with only British English**
  ([#84](https://github.com/loremipsum1077/NSD3Recomp/pull/84),
  [#85](https://github.com/loremipsum1077/NSD3Recomp/pull/85), for
  [#18](https://github.com/loremipsum1077/NSD3Recomp/issues/18)). Setup stopped with "Your copy
  has no English (enUS) archives" on copies such as CUSA00433. It now takes them, and the game
  runs in British English, also with a save from an American copy. Tested with a simulated
  European copy, not a real one yet.
- **Quiet start** ([#77](https://github.com/loremipsum1077/NSD3Recomp/pull/77), for
  [#76](https://github.com/loremipsum1077/NSD3Recomp/issues/76)). A new save no longer starts
  with about a minute of achievement banners. Achievements from a hero's first minute in a game
  are still earned, without a banner; later ones show as usual. Turn it on
  in Options > **Mods: Gameplay**.
- **Text size, full co-op effects, Mystic in story order**
  ([#82](https://github.com/loremipsum1077/NSD3Recomp/pull/82)). Three new options, all off by
  default. **Text size** (Options > Video) draws menu and HUD text larger; a few labels get cut
  off. **Full effects in co-op** (Options > Video) keeps the spell effects the game drops when
  two to four players share a screen. **Mystic in story order** (Mods: World and events) keeps
  the Mystic out of the story's towns until Act V, where you rescue her.
- **Crash reports** ([#79](https://github.com/loremipsum1077/NSD3Recomp/pull/79)). After a
  crash the game offers to open a GitHub bug report with your version, system and the end of
  the log filled in. Nothing is sent until you read it and press **Create**. If the game closes
  without a message, the last line of `d3.log` now says how it ended.

## v0.4.18

Released on 2026-12-06. New since v0.4.17:

- **Unlimited resource**
  ([#69](https://github.com/loremipsum1077/NSD3Recomp/issues/69),
  [#71](https://github.com/loremipsum1077/NSD3Recomp/pull/71)). A new on/off row in Options >
  **Mods: Gameplay**: skills cost no Mana, Fury, Spirit, Hatred, Discipline, Wrath, Arcane Power
  or Essence, and the pools stay full. It applies to every hero in the host's game.
- **Your Switch cheat codes** ([#71](https://github.com/loremipsum1077/NSD3Recomp/pull/71)).
  Copy the Switch cheat file you already use into the save folder as `cheats/codes.txt` (or
  any `.txt` into `cheats/codes/`). Each cheat the game knows turns on the matching mod, with
  no compiling; so far that's `[Unlimited MP]`. `cheats/codes-status.txt` lists every cheat as
  on or not supported, with the address of an unknown code to quote in a mod request. The
  **Cheat codes** row on Mods: Gameplay switches them all off. See
  [MODS.md](MODS.md).
- **PS4 update 1.46 and other regions' updates**
  ([#72](https://github.com/loremipsum1077/NSD3Recomp/pull/72)). PS4 setup now accepts update
  1.46 (game 2.7.6) as well as 1.47, and an update from CUSA00242, CUSA00433 or CUSA00434
  (EU, Polish and Russian) goes with any of those games. Setup names the languages the update
  has no text patches for; their text stays the base game's. The Switch copy still needs 2.7.7.

## v0.4.17

Released on 2026-12-06. New since v0.4.16:

- **RecompLauncher asks for one copy again**
  ([#70](https://github.com/loremipsum1077/NSD3Recomp/pull/70)). v0.4.16 listed the Switch and
  PS4 copies as two games, but RecompLauncher showed one game that asked for both copies, with
  no way to go on with just one. It's back to one game that takes your PS4 or Switch copy, with
  the PS4 update box. If v0.4.16's setup already ran, the next setup moves your game and its
  saves back where they were. Two separate games come back once RecompLauncher supports them
  for this game.

## v0.4.16

Released on 2026-12-06. New since v0.4.15:

- **Two games in RecompLauncher: Switch copy and PS4 copy**
  ([#66](https://github.com/loremipsum1077/NSD3Recomp/pull/66),
  [#68](https://github.com/loremipsum1077/NSD3Recomp/pull/68)). RecompLauncher now lists
  **Diablo III: Eternal Collection (Switch copy)** and **Diablo III: Reaper of Souls – Ultimate
  Evil Edition (PS4 copy)**, each asking only for its own copy, installed and updated together.
  With both copies, set up both: each is built into its own folder with its own saves (the two
  builds' saves differ, so heroes are not shared), and the launcher's settings reach both. A
  game set up with an earlier release is moved, with its saves, into its copy's folder by the
  next setup.
- **PS4 dumps with the update copied over the game**
  ([#65](https://github.com/loremipsum1077/NSD3Recomp/pull/65), from
  [#51](https://github.com/loremipsum1077/NSD3Recomp/pull/51) by Xarishark). Copying update 1.47
  over an extracted dump replaces the game's `param.sfo` with the update's, and setup refused
  the merged folder as "the update, not the game". Setup now checks the archives instead, so a
  merged folder or `.zar` works on its own.

## v0.4.15

Released on 2026-12-06. New since v0.4.14:

- **Hide the target health bar or the whole HUD**
  ([#64](https://github.com/loremipsum1077/NSD3Recomp/pull/64), for
  [#60](https://github.com/loremipsum1077/NSD3Recomp/issues/60)). Two new switches on
  Options > Mods: Gameplay, both off by default. **No target health bar** hides the bar at the
  top of the screen with the targeted monster's name and health, bosses' too. **No HUD** hides
  the health globe, skills, potion, party frames, minimap and quest tracker while you play;
  menus, the inventory and the pause menu still show.
- **Display settings on the game's Video page**
  ([#63](https://github.com/loremipsum1077/NSD3Recomp/pull/63), for
  [#53](https://github.com/loremipsum1077/NSD3Recomp/issues/53)). Render size, frame cap,
  vsync, the frame counter, texture, shadow and reflection detail and the button prompts are now
  at the end of Options > Video, and LAN play at the end of Options > Multiplayer. Mods: Picture
  is now Mods: Looks. Every row explains itself in the box below the list, and rows your
  renderer can't draw are left out.
- **PlayStation and Xbox buttons the right way round from the start**
  ([#62](https://github.com/loremipsum1077/NSD3Recomp/pull/62), for
  [#61](https://github.com/loremipsum1077/NSD3Recomp/issues/61)). On Windows a controller can
  show up a moment after the game starts. With the button prompts on Auto, the game then
  fell back to the Switch layout, so confirm and back were swapped until a layout was chosen
  by hand. It now waits up to a second for the controller.

## v0.4.14

Released on 2026-12-05. New since v0.4.13:

- **Play from a PS4 copy kept as a `.zar`**
  ([#57](https://github.com/loremipsum1077/NSD3Recomp/pull/57), for
  [#50](https://github.com/loremipsum1077/NSD3Recomp/issues/50)). A decrypted PS4 dump packed
  as one ZArchive file, as shadPS4 runs it (`CUSA00242.zar`), works in place of the game folder.
  The update can be a folder or a `.zar` beside it (`CUSA00242-patch.zar`). Nothing is
  unpacked: the setup and the game read straight from the archive. The Windows setup window
  has **A .zar...** buttons, and `NSD3Recomp.sh` and RecompLauncher accept one too.
- **Console bonus items**
  ([#58](https://github.com/loremipsum1077/NSD3Recomp/pull/58), for
  [#54](https://github.com/loremipsum1077/NSD3Recomp/issues/54)). A new mod, on by default
  (Options > Mods: Gameplay), gives each hero the console rewards the port could not check a
  licence for: the pre-order items, the linked Battle.net items, the Overwatch Collector's
  Edition items, the 30th anniversary items, the Prime Evil Collection and the Diablo II:
  Resurrected and Diablo IV pre-order items (transmog plans, wings, pets and a portrait frame).
  It also gives 17 hero slots. Before, only the Switch's own bonus and the Necromancer's items
  arrived, even from a PS4 copy.
- **Even outline around the targeted monster**
  ([#59](https://github.com/loremipsum1077/NSD3Recomp/pull/59), for
  [#55](https://github.com/loremipsum1077/NSD3Recomp/issues/55)). With PS4 data the red outline
  was thick on the bottom and right and nearly missing on the top and left; it is now even on
  every side. At render sizes above 1080p it also keeps the same thickness on screen instead of
  getting thinner. Existing PS4 installs get the fix without converting their data again.

## v0.4.13

Released on 2026-12-05. New since v0.4.12:

- **Host Server builds with a Switch copy that has moved**
  ([#56](https://github.com/loremipsum1077/NSD3Recomp/pull/56), for
  [#52](https://github.com/loremipsum1077/NSD3Recomp/issues/52)). When the folder the Switch copy
  was set up from had been moved or deleted, the game still played, but building the server
  stopped with `ninja: error: unknown target 'd3'`. The server's build now uses what the
  game's own build already read from the copy. If that is missing too, it says to put the copy
  back or set the game up again.

## v0.4.12

Released on 2026-12-05. New since v0.4.11:

- **Remap your controller's buttons** ([#49](https://github.com/loremipsum1077/NSD3Recomp/pull/49),
  for [#39](https://github.com/loremipsum1077/NSD3Recomp/issues/39)). Options has a new
  **Mods: Controls** page. Start from the **Switch** layout (potion on R) or the
  **PlayStation/Xbox** layout (potion on L1, target lock on L2, skills on R1 and R2), then move
  the potion, target lock, Town Portal and skills 2 to 6 to any of those eight buttons. Taking
  another action's button swaps the two. Each player's controller has its own layout. The
  button prompts on the HUD, the skill bar and the Skills screen follow, and so does
  Options > Controller from PS4 data. The menus' buttons don't move. PS4 data now starts on
  the PlayStation/Xbox layout; Switch data keeps the Switch's. RecompLauncher has a
  **Controller layout** setting for player 1.
- **Options > Controller from PS4 data** labels the face buttons to match the HUD. They were
  one button off before.

## v0.4.11

Released on 2026-12-05. New since v0.4.10:

- **Updating on Windows rebuilds the game** ([#48](https://github.com/loremipsum1077/NSD3Recomp/pull/48),
  for [#32](https://github.com/loremipsum1077/NSD3Recomp/issues/32)). Unpacking a new release
  beside your old `recompdata` used to keep starting the game the old release had built, so the
  new release's fixes never took effect. `NSD3Recomp.exe` now notices this. It tells you, then
  opens the setup window with your folders filled in, and you press **Set up**. Your converted
  files are kept, so this is quicker than the first setup. RecompLauncher already rebuilt after
  an update, and Linux's `NSD3Recomp.sh` already did too.
- **The log names the version.** `d3.log` now starts with the release and the release that
  built the game, and the game prints `version: ...` first on every system. Reports then show
  which build ran.

## v0.4.10

Released on 2026-12-05. New since v0.4.9:

- **Clearer crash reports** ([#47](https://github.com/loremipsum1077/NSD3Recomp/pull/47), for
  [#46](https://github.com/loremipsum1077/NSD3Recomp/issues/46)). When one of the game's own
  safety checks stops it, the log now says `Game check failed: line N, ... called from ...`
  first, and on Windows the crash report lists the real call stack of the code that crashed
  (v0.4.9 listed only the crash handler's own frames). Normal play is unchanged. If the game
  crashes, attach the whole log to your issue.

## v0.4.9

Released on 2026-12-05. New since v0.4.8:

- **iOS and iPadOS (beta, sideload only)** ([#43](https://github.com/loremipsum1077/NSD3Recomp/pull/43),
  testers wanted in [#44](https://github.com/loremipsum1077/NSD3Recomp/issues/44)). It will
  never be on the App Store, and the release contains no app: on a Mac with Xcode,
  `tools/ios_setup.py` builds the app from your own Switch 2.7.7 copy, signs it with your own
  Apple ID (a free one works), installs it on your iPhone or iPad, and copies your game files
  and the precompiled shaders. Updates can be sent over Wi-Fi once the device is paired. It
  uses the Mac build's Metal renderer, and plays with a Bluetooth controller or on-screen touch
  controls: the Switch's layout, two sticks, and a layout editor (the gear) to move and resize
  them, with snapping, controls that move in groups, Undo, opacity, and each stick's
  sensitivity and dead zone. Guide: [IOS.md](IOS.md). Tested on an iPhone 18 Pro and in the
  Simulator; it needs players with other devices.
- **Android (beta)**, continued ([#41](https://github.com/loremipsum1077/NSD3Recomp/issues/41)):
  the on-screen touch controls are drawn on Android now, with the same layout editor as iOS
  (one shared implementation, drawn by the Vulkan renderer). Guide: [ANDROID.md](ANDROID.md).
- On iOS and Android, settings that need a restart (Seasons, for one) were saved to a folder
  that did not exist and were lost. They are saved with the game now, and the Options menu's
  restart row reads **Save and close**, since a phone app can't start itself again.
- **Controller sticks**: Options > Mods: Gameplay has a **Stick dead zone** and a **Stick
  sensitivity**, for every system.
- **Steadier menus with a stick**: in four-way menus (the Mods menu's grids) a stick a little
  off straight no longer flickers between a direction and nothing, and a held direction waits
  0.4 s before it repeats, as the d-pad does. The Mods menu's columns no longer race past
  while the stick is held.

## v0.4.8

Released on 2026-12-05. New since v0.4.7:

- **Online servers (beta)** ([#17](https://github.com/loremipsum1077/NSD3Recomp/issues/17),
  testing in [#42](https://github.com/loremipsum1077/NSD3Recomp/issues/42)). Friends play over
  the internet on a server one of them hosts, which has no hero of its own and keeps all four
  places for players. Players add it in **Network Settings > Add online server** with its
  address and a passcode. Nobody gets in without the passcode, everything is encrypted, and
  all traffic goes through the server, so players never see each other's addresses. The
  release's **Host Server** (`Host Server.bat` on Windows, `Host Server.command` on macOS,
  `./NSD3Recomp.sh --host` on Linux) builds the server the first time, asks for its name and
  passcode, and opens its ports on the router by itself where the router allows it (UPnP).
  Guide: [HOSTING.md](HOSTING.md). Tested with Windows and Mac servers and Mac, Windows and
  WSL players on one home network; joining from another network is still to be tested.
- **Android (beta)**: the Windows release's setup can build the game for an Android phone or
  tablet from a Switch copy and install it over USB (`NSD3Recomp.exe --android`,
  [ANDROID.md](ANDROID.md)). Brought up in the emulator; it needs players to test devices.
- **A setup window on Windows** ([#35](https://github.com/loremipsum1077/NSD3Recomp/issues/35)):
  starting NSD3Recomp.exe before the game is built opens a window to pick your copy and set it
  up, without RecompLauncher or a command line.
- The Switch setup translates every shader in the copy up front, so the first game draws
  everything without catching up.
- LAN play notices a host or player whose computer vanished (power cut, network gone) in about
  15 seconds, instead of many minutes.

## v0.4.7

A fix release on 2026-12-04, for [#30](https://github.com/loremipsum1077/NSD3Recomp/issues/30)
and [#32](https://github.com/loremipsum1077/NSD3Recomp/issues/32). v0.4.6 was not published, so
this is the release after v0.4.5 and carries v0.4.6's fix too. New since v0.4.6:

- With the Switch's data, picking **Network Settings > Local Communication** no longer closes
  the game. Setup read one of the network crypto's settings (libtommath's `TOOM_SQR_CUTOFF`)
  from the game as 0, and the crypto then recursed until the stack overflowed; Windows ended
  the game without a crash report. The PS4-only build was not affected. Tested on Windows with
  Switch data: the game hosts and scans in Local Communication.

## v0.4.6

Tagged on 2026-12-04 but not published; its fix ships in v0.4.7. For [#30](https://github.com/loremipsum1077/NSD3Recomp/issues/30).
New since v0.4.5:

- Setup on Linux and macOS builds when the release's folder has a space in its path, such as
  RecompLauncher's "Recomp Library" (libc++'s header folder was split at the space, so every
  C++ file failed)

## v0.4.5

[Released](https://github.com/loremipsum1077/NSD3Recomp/releases/tag/v0.4.5) on 2026-12-04,
for [#28](https://github.com/loremipsum1077/NSD3Recomp/issues/28).
New since v0.4.4:

- With a PlayStation controller and the PS4's data, the skill bar and the skills screen show
  Cross and Circle the right way round (the face buttons' names were swapped twice there)
- From the PS4's data the game leaves out the Switch's first-start What's New pages (the "New
  on Nintendo Switch" panel and the patch pages after it); the autosave notice, which already
  names the PlayStation 4, stays
- LAN play: copies that differ in mods whose items are saved with heroes (Deckard Cain's gems,
  Kanai's Cube corruption) leave each other's games out, instead of a guest crashing on joining

## v0.4.4

[Released](https://github.com/loremipsum1077/NSD3Recomp/releases/tag/v0.4.4) on 2026-12-04,
tracked in [#26](https://github.com/loremipsum1077/NSD3Recomp/issues/26). New since v0.4.3:

- An experience multiplier (2, 5, 10 or 100 times) and one-hit kills, on **Options > Mods:
  Gameplay** ([#25](https://github.com/loremipsum1077/NSD3Recomp/issues/25))
- A **Mods: Classes** page that opens a page for each class with mods of its own; the first
  is the Crusader's Whimsyshire Steed Charge
- The Linux setup builds again ([#27](https://github.com/loremipsum1077/NSD3Recomp/issues/27))
- macOS builds compile with newer Apple clang (2100.3 and later), which crashed on the physics code
- RecompLauncher's manifest offers a `.nup` first and names the AppImage as the program
- Issue forms for bug reports and mod or cheat requests
- A shorter README for players, with [MODS.md](MODS.md) and [BUILDING.md](BUILDING.md) split out

Its build passed on all three systems. Not yet tried: one-hit kills on a boss with phases,
and both new settings on Windows.

Fixed before release: with a PS4 copy and the Whimsyshire mod on, effect cards over the Steed
Charge horse showed as rainbow squares and hid it; the mod now recolours only the horse's Glow.

## Milestones

Each milestone has one measurable exit test. A milestone is done when its test
passes on a clean checkout, not before. Last reviewed 2026-12-05.

| # | Milestone | Exit test | State |
|---|---|---|---|
| 0 | Foundations | Clean checkout configures, builds and reports whether game data is present | Mostly done: the decomp is not pinned to a commit |
| 1 | Compiles | Every decomp source file compiles to object code on the host | Done: 1,562 of 1,562 (2.7.7) |
| 2 | Links | One executable links with no undefined symbols | Done, with stopgaps listed below |
| 3 | Boots without a window | Startup runs to the main menu state with data loaded | Done |
| 4 | First frame | Main menu drawn in a window | Done |
| 5 | In game | Create a hero, enter the first area, move and fight | Done: campaign played into Act V, Adventure Mode and rifts work |
| 6 | Sound | Music, effects and voice play | Done, with reverb and effects; no voice priorities |
| 7 | Keeps progress | Saves and settings survive a restart | Done |
| 8 | Release quality | A full act played without a crash; packaged for players | In progress: releases for every system, installable from RecompLauncher; v0.4.51 released |
| 9 | More platforms | Linux, then Windows, then phones and tablets | In progress: Windows plays; Linux and the Steam Deck draw in a container, not yet played on real hardware (the Linux setup in v0.4.2 and v0.4.3 was broken, [#27](https://github.com/loremipsum1077/NSD3Recomp/issues/27), fixed in v0.4.4); Android (beta) reaches hero creation in the emulator; iOS (beta, sideload only) runs on an iPhone 18 Pro |

## 0. Foundations

- [x] Repository layout, build system, `game/` ignored by git
- [x] Decomp located by path (`D3_DECOMP_DIR`, `extern/NSDiablo3Decomp`, or `../NSDiablo3Decomp`)
- [x] Builds 2.7.7 by default on `dev`, from the decomp's `dev` branch
- [x] Document how to produce the dumps from one's own copy ([INSTALL.md](INSTALL.md#getting-a-switch-copy) for a Switch copy, [INSTALL.md](INSTALL.md#what-you-need) for a PS4 copy)
- [x] Check the dumps: the decomp's `tools/verify_original_inputs.py` for 2.6.2, a recorded hash for the 2.7.7 program
- [x] Licence: GPL-3.0-or-later for this repository's own code (`LICENSE`; MIT up to 806f856); README states the project is unofficial and holds no game material
- [ ] Pin the decomp: a submodule at a fixed commit, or a recorded commit checked at configure time. Today any checkout of its `dev` branch is used
- [x] Issue forms: a bug report and a mod or cheat request (`.github/ISSUE_TEMPLATE/`)
- [ ] Contribution rules (a `CONTRIBUTING.md`)

## 1. Compiles

Meters: `python3 tools/compile_probe.py` (syntax only) and
`cmake --build build/macos --target d3_decomp -- -k 0` (real compile). All 1,562
decomp source files of 2.7.7 compile.

- [x] Build targets for the game and every library, with per-library settings taken from the decomp's build (`cmake/DecompSources.cmake`)
- [x] 64-bit integer types made the same types as on the Switch (`src/compat/d3_host_prefix.h`)
- [x] macOS libc differences and stand-ins for two Switch-specific decomp headers (`src/compat/`)
- [x] Mods patch the decomp's source at build time (`d3_patch_source`, `tools/patch_source.py`), so the decomp itself stays unchanged
- [ ] Confirm the decomp's structure size assertions are active in this build
- [ ] Warnings are all switched off. Turn them on and list anything that signals undefined behaviour on the host

## 2. Links

Meter: `python3 tools/link_probe.py`. `d3` links with no undefined symbols (about 22 MB).

- [x] `tools/gen_stubs.py` adds stand-ins that stop and print their name; none has been hit in play so far
- [x] `tools/extract_data.py` writes data the decomp does not define yet from the player's dump, verified byte for byte
- [x] One `d3` executable from the game, middleware, platform layer, gap-fillers and extracted data
- [ ] 286 data symbols are still extracted from the dump (`config/extract_symbols.txt`). The decomp should define them as source; remove each from the list when it does
- [ ] Known weakness of that stopgap: tables that point at data private to one source file get their own copy, so they would not see the game change it at run time
- [ ] 23 functions with no source in the decomp (`src/replace/unimplemented.c`) and 20 TLS functions (`src/nn/ssl/`) are still stand-ins

## 3. Boots without a window

Done. The Switch SDK services the game uses (`nn::os`, `fs`, `mem`, `oe`, `settings`,
`time`, `account`, `hid` and the rest) have macOS versions in `src/nn/`; network,
wireless, amiibo, friends, shop and parental controls report unavailable or empty. A
crash prints what happened, the registers and the call stack (`src/host/crash.c`).

- [ ] Tests for the `nn::os` and `nn::fs` code: there are none; it is checked only by running the game

## 4. First frame

Done. The NVN graphics driver is written on Metal (`src/gfx/metal/nvn_metal.mm`), and
the Switch GPU's shaders are translated to Metal ([findings](SHADERS.md)).

- [x] SDL2 window; keyboard and up to four controllers (`src/nn/hid/`)
- [x] The window opens full screen; `F11` or `Cmd+F` switches to a window and back, remembered in `window.txt`; `D3_WINDOWED=1` starts in a window
- [x] Draws, textures (tiled, compressed, linear), samplers, blend, depth and stencil state, soft particles
- [x] Hero Creation, its class video panel, cinematics (with sound, in step at any frame rate) and the game world draw correctly
- [x] Render size, frame-rate cap, vsync, MetalFX upscaling and graphics options beyond the Switch's (mods)
- [ ] The first run draws nothing until `tools/shader_translate.py` has translated the shaders it saw. Translation should happen inside the program
- [ ] A few shaders use instructions the translator does not handle; their draws are skipped
- [ ] Not implemented in the driver: scissor, stencil-cull criteria, array textures, mip levels of 3D textures, texture views, non-indexed draws
- [ ] Each frame waits for the GPU before the game goes on; not measured on heavy scenes
- [ ] Whether colours are exact (sRGB handling) has not been examined

## 5. In game

Done. Played from a cold start into Act V; seen working are combat, experience and
levels, skills, quests, checkpoints and waypoints, towns, merchants, the stash,
Adventure Mode with bounties and Nephalem Rifts, dying and resurrecting, local co-op and
PvP, and offline seasons, Challenge Rifts and events (mods).

- [ ] Every act to its end, each act's bosses, Greater Rifts outside the Challenge Rifts, and the Necromancer and other DLC content, checked one by one
- [x] Hero names typed in the game's own dialog, with the PC's text field (`D3_MOD_NAME_ENTRY`); a controller-only player takes the suggested name, as there is no on-screen keyboard
- [ ] A way to compare behaviour with the original: recorded inputs or logged game state

## 6. Sound

Done. The FMOD functions the game uses are written here on a software mixer
(`src/audio/fmod_host.cpp`, output through SDL). Music, effects, voice and cinematic
soundtracks play; in a three-minute run about 1,700 sounds decoded, none failed, and
up to 43 played at once.

- [x] Effects: each area's room reverb and each sound's send to it, FMOD's built-in effects
  that sound definitions add (`src/audio/sound_effects.cpp`), the game's retro filter on the
  master group, occlusion, doppler and spread. Written after FMOD's documentation, not
  FMOD's algorithms, so they do not sound identical; `tools/test_sound_effects.cpp`
  checks the reverb's level and decay time against FMOD's presets
- [x] Music is streamed: it stays compressed and is decoded as it plays (a 194 s track takes
  3.2 MB rather than 34 MB); `tools/test_sound_stream.cpp` checks it plays the same samples
  as a whole decode, through a loop and after a jump back. Other sounds are still decoded
  whole when created
- [ ] Priorities when voices run out
- [ ] Hear occlusion and doppler in a fight: neither came up in the town runs that tested the rest

## 7. Keeps progress

Done. Each user's save folder (`save/2.7.7/<user>/`) holds the account, profile,
settings (`prefs.dat`) and one file per hero, and they load back in on the next start.
Window mode and the mods' settings (`mods.txt`) are kept there too.

- [ ] Decide whether Switch save files can be imported

## 8. Release quality

- [x] Local co-op and PvP with up to four controllers
- [ ] LAN play: the game's local wireless play over a network, on by default as Local
  Communication (`D3_MOD_LAN`, [LAN-COOP.md](LAN-COOP.md)); a Mac and a Windows PC have
  cleared a rift together, and the finding and joining messages' checks are fuzzed
  (`tools/test_ldn.cpp`). Still to do: a passphrase of the players' own, and a VPN
- [x] Online servers (beta, v0.4.8, [#42](https://github.com/loremipsum1077/NSD3Recomp/issues/42)):
  a server with no hero of its own, joined from **Network Settings** with its address and a
  passcode, everything encrypted and relayed through it; the release's **Host Server**
  builds and starts one and maps its ports with UPnP ([HOSTING.md](HOSTING.md)). Still to do:
  joining from another network, rekeying, bans and invites
- [x] Resolution and frame-rate options beyond the Switch's
- [x] Mouse and keyboard alongside the controller (Mouse mod)
- [x] Mods switched in the game, from a Mods menu on the pause menu (F8), and saved per save folder; the `Mods.command` page that chose them at build time is deprecated
- [x] Mod settings as pages of the game's own Options menu, grouped by category (**Mods:
  Gameplay**, **Picture**, **World and events** and **Classes**, which opens a page for each
  class), with **Restart now** (**Save and close** on iOS and Android, which can't restart
  an app) and a safe start that undoes settings a failed start tried
- [x] Stick dead zone and sensitivity on **Options > Mods: Gameplay** (v0.4.9)
- [x] More cheats: an experience multiplier and one-hit kills
  ([#25](https://github.com/loremipsum1077/NSD3Recomp/issues/25)); one-hit kills still to be
  tried on a boss with phases
- [x] Releases for Windows, Linux (a tarball and an AppImage with update information) and
  macOS, each holding the source and every build tool, never game files: a setup step builds
  the game on the player's computer ([INSTALL.md](INSTALL.md))
- [x] The setup takes a PS4 copy (`CUSA00242` or `CUSA00433`, with its 2.7.7 update), an
  extracted Switch copy, or a Switch copy kept as a `.nup`; none needs keys or decryption
- [x] Installable from RecompLauncher (`recomplauncher.json`), from a PS4 or a Switch copy;
  tested with v0.4.3
- [x] A setup window on Windows when the game isn't built yet, without RecompLauncher or a
  command line (v0.4.8, [#35](https://github.com/loremipsum1077/NSD3Recomp/issues/35))
- [x] The release workflow builds all three systems on every push to `dev`, and drafts a
  release for each `v*` tag
- [ ] A full act played without a crash, recorded
- [ ] Crash reports written to a local file (today they go to the game's log)
- [ ] macOS app bundle (today a `.command` file opens Terminal)
- [ ] Automated tests in the workflow (today only the build runs there)
- [ ] Linux and the Steam Deck played on real hardware ([#14](https://github.com/loremipsum1077/NSD3Recomp/issues/14))

## 9. More platforms

- [ ] Linux on ARM64 and x86-64: builds, and the release sets up and draws the title through
  Mesa's software Vulkan in a container; not yet played on a GPU or a Steam Deck
  ([LINUX.md](LINUX.md)). The v0.4.2 and v0.4.3 Linux releases can't finish setting up
  ([#27](https://github.com/loremipsum1077/NSD3Recomp/issues/27)); fixed in v0.4.4
- [x] Windows x86-64 (llvm-mingw, `windows` preset)
- [x] A graphics driver for each: Vulkan (`src/gfx/vulkan/`) on Windows and Linux, Metal on macOS
- [ ] Remove assumptions found to be specific to ARM or macOS
- [ ] Android (beta, [#41](https://github.com/loremipsum1077/NSD3Recomp/issues/41),
  [ANDROID.md](ANDROID.md)): Switch copy only; the Windows release builds a personal APK and
  installs it with the game files over USB (`NSD3Recomp.exe --android`). Reaches hero creation
  in the Android Studio emulator. Still to do: a real phone, Linux and macOS hosts, and
  RecompLauncher (asked upstream)
- [ ] iOS and iPadOS (beta, sideload only, [#44](https://github.com/loremipsum1077/NSD3Recomp/issues/44),
  [IOS.md](IOS.md)): Switch copy only, Metal renderer; `tools/ios_setup.py` builds, signs with
  the player's Apple ID and installs from a Mac, and `--no-build` renews a free Apple ID's
  7-day signing. Runs on an iPhone 18 Pro. Never on the App Store, and no release holds an app.
  Still to do: other devices (BC fallback on GPUs without BC), sound, performance and heat
- [x] On-screen touch controls for both, one shared implementation, with a layout editor
  (v0.4.9)

## Not goals

- Online play through Battle.net, seasons online, or anything needing Blizzard's or Nintendo's servers
- Amiibo (reports unavailable). Local wireless play reports unavailable too, except with
  the LAN co-op mod
- Distributing game data, the original program, or anything from the Nintendo SDK
- New work on 2.6.2: its branch changes only if 2.6.2 itself needs a fix
- Building the whole game back for the Switch. Porting the gameplay mods to a modded Switch
  as a code mod is open to contributors
  ([#24](https://github.com/loremipsum1077/NSD3Recomp/issues/24))
- Opening NSP or XCI files, or handling keys: players extract their own copy
- An App Store or Play Store app, or any prebuilt phone app: each player builds their own

## Open decisions

| Decision | Needed by | Leaning |
|---|---|---|
| How the decomp is pinned | Milestone 0 | Submodule at a fixed commit |
| Where the 286 extracted data definitions come from | Milestone 2 | Write them in the decomp where the debug info gives their type |
| Where shader translation runs | Milestone 4 | Inside the program, with the on-disk cache |
| Graphics on Linux and Windows | Milestone 9 | Decided: the NVN driver interface on Vulkan 1.3 |
| Audio | Milestone 6 | Decided: a replacement for the FMOD functions, written here |
| Graphics on macOS | Milestone 4 | Decided: the NVN driver interface on Metal |
| Shaders | Milestone 4 | Decided: translated from the Switch GPU's code ([findings](SHADERS.md)) |
| Window and controller library | Milestone 4 | Decided: SDL2 |
| Mouse and keyboard play | Milestone 8 | Decided: an optional mod; the game stays controller-first |
