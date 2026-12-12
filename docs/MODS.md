# Mods

Every mod is off until you switch it on, in the game. **Mods**, directly below **Options** on
the main menu and the pause menu, opens the mod categories: **Gameplay**, **Looks**,
**World and Events**, **Classes**, **Controls**, **Keyboard and Mouse**, **Accessibility** and
**User Interface**. They are no longer tabs of **Options**. Their labels
and values are Title Cased, with small words such as "and", "on" and "for" left in lower case,
as in the game's own labels. The PC's display settings
(render size, frame cap, vsync, texture and shadow detail and the like) are on the game's own
**Options > Video** page, after its brightness and subtitles, and LAN play is on **Multiplayer**. Cheats, quests and season themes are on the
**Designer Menu** entry at the end of the pause menu (or `F8`, or both sticks pressed in). Most changes take effect at
once; the few read only at start-up say so, and **Restart now** at the end of each page
applies them.

This page describes each mod in full, with the build option that sets its default. Players
can ignore the build options: the in-game pages set the same things.

**Looking for something?** Common asks and where they are (all in **Mods**, except Cheats):

| You want | Row | Page |
|---|---|---|
| Pick up legendaries, or every item, by walking over them | Pick up legendaries / Pick up everything | Gameplay |
| A bigger stash, without buying tabs | Bigger stash (5 tabs free, or 13 tabs as on PC) | Gameplay |
| Every wing, pet, portrait frame and pennant | Unlock all cosmetics | Gameplay |
| Every transmog appearance | Unlock all transmog | Gameplay |
| The Switch's and PS3's own wings, Cucco pet, Triforce frame, Ganondorf transmog | Other editions' cosmetics | Gameplay |
| Pre-order, promo and collector's edition rewards, and 17 hero slots | Console bonus items | Gameplay |
| amiibo rewards with Switch data (Legendary Portal Device) | amiibo | Gameplay |
| Nephalem Glory without picking up its globes | Nephalem Glory always on | Gameplay |
| The Templar, Scoundrel and Enchantress out together | All followers at once | Gameplay |
| God mode, one-hit kills, no resource cost, faster levels | Hero takes no damage / One-hit kills / Unlimited resource / Experience | Gameplay |
| Run faster, see further | Run speed / Camera distance | Gameplay |
| Level 70, paragon, gold, any item, Kanai's Cube | the Cheats page | pause menu > Designer Menu (F8) |
| Season themes, seasons offline, events | Season / Season themes | World and Events |
| Change controller buttons or keys | Controls / Keyboard and Mouse | |

Not there yet: a bigger backpack (#103) and more than one follower at a time (#107).

- [Showcase](#showcase)
- [The mods](#the-mods)
- [1.0 arenas](#10-arenas)
- [PS4 pack](#ps4-pack)

## Showcase

What the [mods](#the-mods) add, captured at 2560x1440 with the scripts in
[`tools/showcase`](../tools/showcase/README.md).

![PvP, a Challenge Rift, the chase camera and the Darkening of Tristram look](images/showcase-headline.jpg)

PvP in a 1.0 arena, an offline Challenge Rift, the chase camera, and the Darkening of
Tristram's Diablo 1 look in Caldeum.

| | |
|---|---|
| ![Season 22 offline: the main menu, Season Journey, seasonal hero creation and rewards](images/showcase-offline-seasons.jpg) | ![Offline Challenge Rifts: choosing one, its start and two fights](images/showcase-challenge-rifts.jpg) |
| Seasons offline: the Season Journey, seasonal heroes and rewards ([Season](#the-mods)) | Challenge Rifts offline, with the original runner's time to beat ([Challenge](#the-mods)) |
| ![Team deathmatch and free-for-all in a 1.0 PvP arena](images/showcase-pvp.jpg) | ![Twelve 1.0 PvP arenas running in 2.7.7](images/showcase-pvp-arenas.jpg) |
| 1.0's team deathmatch and free-for-all ([PvP](#the-mods)) | 1.0's PvP arenas, ported into 2.7.7 ([1.0 arenas](#10-arenas)) |
| ![Untextured test arenas from the 1.0 files](images/showcase-unfinished-arenas.jpg) | ![The chase camera in Westmarch and Caldeum](images/showcase-chase-camera.jpg) |
| Arenas that were still grey boxes in 1.0 | The chase camera (F4) |
| ![Normal and retro looks side by side in Caldeum and Bastion's Keep](images/showcase-darkening-anywhere.jpg) | ![The picture filters: colour looks, scanlines, pixel art and more](images/showcase-picture-filters.jpg) |
| The Darkening of Tristram look anywhere: normal, then `retro` ([Filters](#the-mods)) | Picture filters, switched while the game runs |
| ![Pages of Fate, Malthael's test arena, the rift hub and Development Hell](images/showcase-secret-areas.jpg) | ![Whole worlds orbited by the free camera: the Hidden Camp, Bastion's Keep, the goblin realm and more](images/showcase-towns-and-worlds.jpg) |
| Hidden and unused areas: Pages of Fate, Malthael's test arena, the rift hub, Development Hell | Whole worlds from the free camera, every scene loaded |

<img src="images/showcase-act1-map.jpg" alt="A map of the whole of Act 1, taken from above with every scene loaded" width="600">

All of Act 1 in one top-down map (the free camera's map, `D3_MAP_SIZE=world`).

## The mods

A deliberate change to the game is made here, never in the decomp, which has to stay
identical to the original. A mod is a patched copy of one decomp source file compiled in
place of the original (`cmake/DecompSources.cmake`, `tools/patch_source.py`). Every build
has every mod's patch; each patched line asks the mod's setting whether to act
(`src/compat/d3_mod_settings.h`), so mods are switched in the game, not by rebuilding.
All are off by default.

**The Mods menu.** The **Mods** entry below **Options** on the main menu and the pause menu
opens the categories: **Gameplay**, **Looks**, **World and Events**, **Classes**, **Controls**,
**Keyboard and Mouse**, **Accessibility** and **User Interface**. They use the game's Options widgets but
are no longer tabs of **Options**. **B** from a category returns to the Mods list; **B** from
the Mods list returns to the menu it came from.
An on/off setting is a checkbox; a setting with several values steps with left and right.
Every row explains itself in the box below the list while it is chosen (issue #53).
The pages:

- **Gameplay**: run speed, experience, one-hit kills, unlimited resource, hero takes no damage, Switch cheat codes, camera distance, the chase camera, the mouse, the quality-of-life
  changes one by one, how ancients roll, the level world drops roll at, the loot rules,
  Challenge Rifts, the PlayStation exclusives, the other editions' cosmetics, the console bonus items,
  the unlocks (all cosmetics, all transmog, a bigger stash, Nephalem Glory always on), PvP, Deckard Cain's gems, Kanai's Cube
  corruption and the developer keys.
- **Video** (the game's own page, after its rows): render size, frame cap, dynamic resolution
  (the Switch's own, drawing the world smaller in busy fights to hold the frame cap), vsync, the frame
  counter, the frame pacing log, anisotropic filtering, sharper textures and shadows, reflections, the game's FXAA,
  ambient occlusion, the controller's button prompts, MSAA and temporal upscaling (AMD FSR 3 on
  Windows and Linux, Apple MetalFX on a Mac); on the Mac's Metal renderer Sharpen and MetalFX
  upscaling; on Windows and Linux (Vulkan) FSR 1 upscaling and RCAS sharpening.
- **Multiplayer** (the game's own page, after its rows): LAN play.
- **Looks**: the picture filters (colour looks, vignette, film grain and the rest), which the
  Metal and Vulkan renderers draw, and the Darkening of Tristram look, which every renderer
  has. Rows a renderer can't draw are left out.
- **World and Events**: the season, the events and the world boss.
- **Classes**: the classes with mods of their own. Choose one to open its page, and **B** to
  go back to the classes. **Crusader**: the Whimsyshire Steed Charge.
- **Controls**: which controller button uses the health potion, target lock, Town Portal
  and skills 2 to 6 (issue #39). **Player** picks whose layout the page shows (each
  player's controller has its own; it starts on the player who opened Options, and player
  1's is also the touch controls'). **Layout** starts from **Switch** (potion on R, target
  lock on L, skills on ZL and ZR, the game's own) or **PlayStation/Xbox** (potion on L1,
  target lock on L2, skills on R1 and R2); then each action steps through the buttons.
  Giving an action a button another one had swaps the two, so every button still does one
  thing. The primary skill stays on the confirm button, which also picks up and talks, and
  the menus' buttons (confirm, back, the shoulder tabs) don't move. The button prompts
  follow: the potion's and the skills' buttons on the HUD, the skills screen, and, from
  PS4 data, Options > Controller. Unset, the Switch's data starts on the Switch layout and
  the PS4's on the PlayStation/Xbox one. Settings `controls`, `controls_p2` to
  `controls_p4` in `mods.txt`: `switch`, `playstation`, or a layout with changes, such as
  `playstation:potion=rb,skill5=lb` (buttons named as on an Xbox pad: `a b x y lb rb lt rt
  right`). `src/mods/controls.cpp`. The layout only moves buttons: which controller's
  pictures the prompts show is **Button Prompts**, the page's last row (the same setting as
  Options > Video's, issue #189). Its Auto picks by the controller, and most PC pads, such
  as 8BitDo's in their X-input mode, count as Xbox; choose PlayStation for PlayStation
  pictures.
- **Keyboard and Mouse**: the keyboard's keys (it is player 1's controller) and the mouse's
  buttons. A row for each way the keys push the sticks and each controller button they press
  shows its keys; press accept on it, then the new key (Escape cancels, except on the B
  button's row; F1 to F12 stay hotkeys). A key another row had moves to the changed row's
  old key. **Use the mouse** is the Mouse setting; then the left, right, middle and two side
  buttons each walk toward the pointer, do nothing, or hold a controller button in a game (a
  left click on a menu still clicks it). **Reset keys and mouse** (pressed twice) puts them
  back. Settings `keys` (the rows that differ, such as `a=f,b=escape+q,l3=none`, keys by
  SDL's names in lower case with `_` for a space) and `mouse_buttons` (such as
  `left=walk,right=a,middle=x,back=none,forward=zr`). `src/host/keys.cpp`,
  `src/mods/mouse.cpp`.
- **User Interface** has **Buff Countdown**, **Status** and **Item Labels** rows that open sub-pages, alongside the other User Interface
  rows. **Buff Countdown** has **Enable**, **Countdown Color** (white or gold) and **All Timers
  Inside Icons** (otherwise a first-row timer whose column has a buff icon above it moves inside
  automatically). **Status** has **Enable** (location, difficulty and monster level in the top right),
  **Show Time** and **Time Format** (24h `18:07` or 12h `6:07 PM`). **Item Labels** shows item names
  on the ground instead of icons; its **Item Label Options** sub-page chooses which item types are
  labelled (gold piles, crafting materials, gems, special items and each quality). It starts off,
  with every filter on, so turning it on shows all labels at once.
  **Xbox Controller Buttons** (PS4 data, Xbox button layout) shows plain Xbox button letters on the skill bar and Skills menu, and Blizzard's green A on the pickup prompt over people and things.
  **PC Fonts** uses the game's Exo and Serif fonts for enemy names, floating damage numbers and pickup
  text instead of the console sans-serif one. (WIP) **Anointed Item Level** shows the item's real required
  level in parentheses when Anointed lowers it to 1 (`Required Level 1 (65)`). **Compact Inventory**
  shows five shorter rows at a time in the player, follower and stash lists and the BAG category
  tiles, instead of four; it applies live without a restart. The BAG Cosmetics categories keep
  their stock four full-height rows, and the rift entry lists are unaffected. **Menu Wrap**
  (issue #275) makes the Options, Mods and other menu lists wrap: up on the first entry goes to
  the last, down on the last goes to the first. Only a new press wraps, so holding the D-pad or
  stick still stops at the end. Menu Wrap is on by default (setting `menu_wrap`, build option
  `D3_MOD_MENU_WRAP`); the others are off by default;
  settings `buff_countdown`, `buff_countdown_color`, `buff_countdown_inside`, `xbox_art`, `pc_fonts`,
  `pcf_corner_info`, `pcf_corner_show_time`, `pcf_corner_time_format`, `anointed_item_level`,
  `compact_inventory`, `menu_wrap`, `item_labels`, `item_filter_gold`, `item_filter_crafting`,
  `item_filter_gems`, `item_filter_special`, `item_filter_inferior`, `item_filter_normal`,
  `item_filter_magic`, `item_filter_rare`, `item_filter_legendary`, `item_filter_set`.

**Removed option, kept for reference:** Buff Countdown previously had a **Font** row (Sans-serif / Serif). To restore it, add `{"Font", "set buff_countdown_font sans=Sans-serif|serif=Serif", "Font for the countdown text."}` to `kD3ModBuffRows` in `src/mods/mod_rows.h`, and change the two countdown font assignments in `cmake/DecompSources.cmake` (`tCountdownParams.snoFont` and `tNewParams.snoFont`) from `GlobalSNOGet(GLOBALSNO_FONT_SANS_SERIF)` to `GlobalSNOGet(d3_mod_str("buff_countdown_font")[1] == 'e' ? GLOBALSNO_FONT_SERIF : GLOBALSNO_FONT_SANS_SERIF)`.

A setting the game only reads as it starts (render size, the season, LAN play, the sharper
textures and shadows, among others) says so in its description, and its name has a ` *`
while a change waits. Each page ends with **Restart now**: pressed twice, it saves and starts
the game again, so those changes take effect. Under NSD3Recomp.exe on Windows the launcher
starts it again; on Mac and Linux the program replaces itself.

**Safe start.** A setting chosen for the next start can't keep you out of the menus that
change it. A start that never gets to the title screen (it crashes, hangs and is closed, or
is killed) has its untested changes undone at the next start: the game goes back to the
settings it last started with (kept as `<save>/mods-lastgood.txt`), or the build's when it
never started, and keeps the ones it tried as `<save>/mods-failed.txt`. The Mods pages' entries in
Options say when this has happened. Closing the game normally doesn't count as a failed start.

**The overlay menu.** On Windows, Linux and macOS, `F10` or a controller's two middle buttons
pressed together (Back + Start) open a menu of our own over the game, with every setting of the
Options Mods pages and pages you write yourself in a small text file. See
[OVERLAY.md](OVERLAY.md).

**The Designer Menu.** In a game, **Designer Menu** on the pause menu, above Quit, F8, or both
sticks pressed in together (L3 + R3) opens the rest: **Cheats** (with the Cheat keys row
on), **Quests**, **Season themes** (every theme in use marked `[on]`; each row turns its theme on or off, so several stack) and **Music**, the
developer pages described under `D3_MOD_DEV_TOOLS`. Its settings pages moved to Options.

| | |
|---|---|
| ![The pause menu, with Designer Menu above Quit](images/mods-menu-pause.jpg) | ![The Mods menu's pages: Cheats, Quests, Gameplay, Picture, World and events, Music](images/mods-menu-pages.jpg) |
| ![The Gameplay page: run speed, camera distance, the chase camera, the mouse and the quality-of-life changes](images/mods-menu-gameplay.jpg) | ![The Picture page: frame counter, frame cap, vsync, sharpen and the filters](images/mods-menu-picture.jpg) |
| ![The World and events page: the season and events on the left, the season themes on the right](images/mods-menu-world.jpg) | |

The page headings are still the designer menu's own ("Game specific console commands",
"Quick options"): they are in the game's layout data, not its code.

Most settings take effect at once.
Deckard Cain's gems and the cube corruption make items that only load with the mod on, so
turning either off asks for a second press within five seconds.

The choices are saved in `<save>/mods.txt`, one `name = value` line each (an INI file that
RecompLauncher also edits; older `name value` lines are read too), and kept for later
starts; a setting not in the file takes the build's value. The `-DD3_MOD_*` options below
are those build values: what a new save starts with, so a build can ship with mods already
on. The game reads `mods.txt` again within a second of it changing, so it can also be
edited by hand while the game runs.

A setting can also be given for one run on the command line, over `mods.txt`'s value and
never saved: `--set name=value`, as many times as needed, for example
`NSD3Recomp.exe --set fps_cap=120 --set render_size=2560x1440` (or `./NSD3Recomp.sh ...` on
Linux and macOS). In a Steam shortcut, put them in the launch options. The names are
`mods.txt`'s. Choosing the same setting in the game's menus replaces the command line's value
(and saves it, as usual).

**The Mods page is deprecated.** [`Diablo III.command`](BUILDING.md#the-easy-way) builds and starts the
game now. `Mods.command` (`python3 tools/mods.py`) still works, and its PS4 pack and 1.0
arena tools are still there, but its mod switches only
set the build values above, and its Armory tab is gone: the game has its own armory beside
the stash. Choose mods in the game.

- `-DD3_MOD_RENDER_SIZE=2560x1440`: draw the game at that size instead of the
  Switch's docked 1600x900. The game's memory budget for screen-sized buffers is
  raised to match. Turn it off with `-DD3_MOD_RENDER_SIZE=`. Any shape works: an
  ultrawide size (2560x1080 or 3440x1440 for 21:9, 3840x1080 or 5120x1440 for 32:9) shows
  more to the sides instead of black bars, and a 16:10 size (1920x1200, the Steam Deck's
  shape) shows the same width as 16:9 with more above and below. The game's own HUD stays
  in its places at the screen's edges. Choose it in the game under Options > Video > Render size.
- `-DD3_MOD_GRAPHICS=Anisotropic,TextureDetail,Sharpen,Shadows`: picture improvements,
  comma-separated. `Anisotropic` turns on 16x anisotropic filtering in the Metal renderer,
  so slanted textures such as the floor stay sharp into the distance. `TextureDetail`
  makes textures use a sharper mip level (a bias of -0.5, added to the translated
  shaders as they load, since Metal samplers have no bias). `Sharpen` runs a light
  sharpening filter over the finished picture, kept within each pixel's neighbours so
  edges get no halo; the game already smooths edges with its own FXAA pass. `Shadows`
  draws the shadow map at 2048 texels a side instead of the Switch's 1024, and raises
  the graphics memory budget to fit (the `shadow_size` setting below can pick another size).
  `Reflections` turns on the game's reflection
  setting, which the Switch build hard-codes to off; it runs, but has not yet been seen
  on water. Ambient occlusion is not offered: the game can be made to draw it, but
  the Switch's material shaders never read it. The game's clutter and physics detail
  are already at their highest. Turn it off with `-DD3_MOD_GRAPHICS=`.
- Picture filters, switched while the game runs from Mods > Looks (the
  `filter_*` settings; see `src/mods/filters.cpp`). Colour looks
  (vivid, gritty, noir, sepia, warm, cold, bleach bypass), vignette, film grain, colour
  fringing, scanlines, pixel art, tilt-shift, and three that read the depth buffer:
  ambient occlusion (worked out by the renderer itself, since the game's own SSAO never
  reaches the Switch's materials; its row is on the Video page), distance fog and outlines.
  The Vulkan renderer draws them with the same shaders as the Metal one
  (`src/gfx/vulkan/post/`). They are drawn once
  the 3D picture is finished and before the HUD, so menus and text are left alone.
  `retro` puts every area in the Darkening of Tristram's Diablo 1 look (the 2017
  anniversary event's filter: every area is given that dungeon's weather, whose colour
  grade, lights and retro switch make the look), and
  `upscale` scales the picture to the window with Apple's MetalFX spatial upscaler when
  the window is larger. Starting the game with `D3_FILTERS=<file>` reads another file;
  `D3_FILTER_DEBUG=ao` or `depth` shows the ambient occlusion or the distances alone.
- Upscaling and anti-aliasing on Windows and Linux (the Vulkan renderer,
  `src/gfx/vulkan/vk_post.cpp`), from Options > Video while the game runs:
  - `fsr` (FSR 1 upscaling): AMD FidelityFX Super Resolution 1 (EASU, MIT licence) scales
    the picture up to the window when the window is bigger than the render size, keeping
    edges sharper than the plain stretch. A 1920x1080 render size on a 4K screen is the
    case it's for.
  - `fsr3` (Temporal upscaling, experimental): 1 quality, 2 balanced, 3 performance, 4 native,
    0 off. The 3D picture is drawn 1/1.5, 1/1.7, 1/2 or the full size each way, with the camera
    moved by a fraction of a pixel each frame, and AMD FidelityFX FSR 3.1 (MIT licence,
    `src/gfx/vulkan/vk_fsr3.cpp`, `src/mods/fsr3.cpp`) builds the full-size picture from it
    and the frames before; the HUD is then drawn at full size. The game keeps no motion for
    each object, so the motion vectors come from the camera and the depth, and the hero's from
    where they stand: the ground, walls and hero come out sharp and steady, while monsters and effects that move on their own lean
    on the new frame and can smear a little. The game's FXAA is skipped while it's on.
    `D3_FSR3_DEBUG=motion` or `reactive` shows the motion vectors or the reactive mask instead
    of the picture; `D3_FSR3_THRESHOLD` (0.02) and `D3_FSR3_REACTIVE` (0.8) tune how moving
    things are found. `tools/vk_fsr3_test.cpp` runs it on a made-up moving scene without the
    game; after changing a shader in `src/gfx/vulkan/fsr3/`, run `python tools/fsr3_shaders.py`.
    On a Mac (the Metal renderer) the same setting, shown as Temporal upscaling, uses Apple's
    MetalFX temporal scaler instead of FSR 3, with the same jitter, motion vectors (ported to a
    Metal compute pass in `src/gfx/metal/nvn_metal.mm`) and texture mip bias. `D3_METALFX_JITTER`
    and `D3_METALFX_MOTION` (`x,y`, default `1,1`) scale the jitter and motion vectors it is
    given, for checking their signs.
  - `sharpen` (Sharpening, 0 to 1): AMD's RCAS sharpening over the whole picture as it's
    shown, after FSR 1 or on its own.
  - `msaa` (1, 2 or 4): multisample anti-aliasing for the 3D scene. The renderer draws the
    scene's passes into multisampled images and resolves them into the game's own as each
    pass ends, so the game's later effects see the smoothed picture; see the notes in
    `src/gfx/vulkan/nvn_vulkan.cpp`. 4x costs the most GPU time and memory. The Metal renderer
    on a Mac does the same (its pipelines for multisampled passes are made ahead once it's on).
  - `shadow_size` (1024, 2048 or 4096; at the next start): the shadow map's size, texels a
    side, on every renderer (Options > Video > Shadow detail). Unset, the Graphics mod's
    `Shadows` item picks 2048, or 1024 without it. 4096 gives the sharpest shadow edges and
    takes about 300 MB more graphics memory than 1024.
  - `fxaa` (on by default, every renderer): the game's own FXAA pass. Turning it off gives
    a sharper picture, which suits MSAA or a big render size.
  `tools/vk_post_test.cpp` tries the FSR, RCAS and filter passes without the game, on Linux
  or WSL with any Vulkan 1.3 driver (Mesa's software one included). After changing a shader in
  `src/gfx/vulkan/post/`, run `python tools/post_shaders.py` to remake `post_spirv.inc`.
- `-DD3_MOD_CHASE_CAMERA=1`: F4 switches to a chase camera behind and above the hero (a
  third-person view) and back; `D3_CHASE_CAMERA=1` starts with it on. It swings round
  behind the hero while they walk; the left stick already works through the screen, so up
  always walks away from the camera.
- `-DD3_MOD_CAMERA_DISTANCE=1.5`: move the in-game camera to that multiple of its
  normal distance from the hero. Turn it off with `-DD3_MOD_CAMERA_DISTANCE=`.
- `-DD3_MOD_TARGET_MARKER=marker` (Mods > Gameplay > Target marker, issue #55):
  how the enemy you target is shown. `outline` (the default) is the consoles' red outline,
  with local co-op's per-player arrow above each player's target; `marker` shows that
  arrow with one player too and drops the outline and its red tint; `both` shows both;
  `none` shows neither. NPCs, items and objects keep their outline. A change shows from
  the next target on.
- `-DD3_MOD_SEASON=1`: make that season number active without the online service,
  so the Season Journey and seasonal heroes are available. The game's data holds 12 sets
  of seasonal content that repeat, so 1 to 12 already cover every Season Journey; 14 to 37
  also give that season's theme with `-DD3_MOD_THEME=Season` (the Mods menu offers only
  these). Seasonal heroes belong to the season they were made in, so changing the number
  turns them into normal heroes, as when a season ended online. Leaderboards open (pause
  menu, or More on the main menu) for the season's Conquests and their details; the score
  lists stay empty, as they come from Blizzard's servers. Turn it off with `-DD3_MOD_SEASON=`.
- `-DD3_MOD_SEASON_ROTATE=30` (Mods > World and Events > New season every): a
  new season starts by itself every 15, 30, 60 or 90 days, at the first start of the game on
  or after its day. The game then rolls the ended season's heroes, stash and Paragon levels
  into the normal ones, as at the end of a season online, and the next theme comes on with
  `-DD3_MOD_THEME=Season`. The game only moves a save into a season with a higher number, so
  after 37 the numbers go on (38, 39 and so on) and an ended season never comes back; the
  themes go round again from 38 (38 has 14's, 39 has 15's), and the Season Journey follows
  the game's own 12-season cycle. Everyone on the same length is on the same season on the
  same day: the calendar started on 1 December 2026 at 00:00 UTC with season 38, so friends
  playing seasonal heroes together online stay in step (seasonal heroes can only join a
  game of their own season). A save already past the calendar, after a switch to a longer
  length for example, keeps counting from its own season until the calendar catches up.
  The Season row shows the season the rotation is on, and the rows' descriptions say how
  many days are left in it. Turning the rotation off keeps that season. `mods.txt` keeps
  the season's start as `season_started = <season>:<day>`.
- `-DD3_MOD_THEME=Season`: turn on a season theme. In 2.7.7 the themes are
  "community buffs" that Blizzard's servers switched on for a season, so offline none
  start. `Season` takes the theme of the season `D3_MOD_SEASON` makes active, from a table
  of seasons 14 to 37 in `src/mods/theme.cpp` (following
  [d3hack](https://github.com/god-jester/d3hack)'s season map; season 23's theme is built
  into 2.7.7). Otherwise the value is the buff names, comma-separated: `DoubleGoblins` (season 14),
  `DoubleBountyBags` (15), `RoyalGrandeur` (16), `LegacyOfNightmares` (17),
  `TriunesWill` (18), `Pandemonium` (19), `KanaiPowers` (20, 31), `TrialsOfTempests`
  (21), `ShadowClones,FourthKanaisCubeSlot` (22, 33), `EtherealItems` (24, 32), `SoulShards`
  (25, 30, 36), `SwarmRifts` (26), `SanctifiedItems` (27, 34), `DarkAlchemy` (28) and
  `NestingPortals` (29); the game also reads `DoubleBloodShards`, `DoubleRiftKeystones` and
  `ParagonCap`.
  The theme applies to every hero. With any theme on, the Altar of Rites and Visions of
  Enmity are on too, as in 2.7.7. Turn it off with `-DD3_MOD_THEME=`.

  **Stacking themes** (issue 99). The value may hold several themes at once: buff names,
  season numbers and `Season` mix in one list, e.g. `22,SoulShards,DoubleGoblins` or
  `Season,EtherealItems`, and each buff is given once. Every buff has its own switch in
  2.7.7's code (its own cvar, and its own attribute or power on the hero), so any set works
  together: the item themes (ethereal, soul shards, sanctified) each unlock their own items,
  Kanai's powers (any power in any cube slot) and the fourth cube slot add up, and swarm
  rifts (a Cube recipe) and nesting portals (a power) don't touch each other.

  **Switching themes while you play.** With the mod on (`Pick` builds it with no theme at
  the start), any season's theme can be turned on or off at any time, on every hero in the
  game: from the Mods menu's Season themes page (one row per theme, plus "all off", "the
  build's" and "only the season's") or the theme rows at the end of Mods > World and Events.
  Choosing one there adds it to the themes already on. The game takes
  the old theme's powers off and puts the new ones on within a second, through the
  server's own perk code. The choice is kept as the `theme` setting in `<save>/mods.txt`;
  "The build's theme" goes back to the `D3_MOD_THEME` value. Buffs from `D3_MOD_EVENTS` stay on whatever the theme.
- `-DD3_MOD_EVENTS=Anniversary`: events Blizzard's servers ran, comma-separated.
  `Anniversary` opens the Darkening of Tristram (its portal is in New Tristram) and gives
  the anniversary buff; without it the dungeon still opens every January, from the game's
  own dates. `CowLevel` is the game's not-a-cow-level easter egg. `SecretAreas` opens
  Development Hell (a crypt under the Act 1 graveyard whose Unburied are named after the
  developers, Jay Wilson among them) and the Quality Well (an Act 1 cave): the game ships
  both, but their entrance scripts keep the entrance at a chance of 0.0. The mod makes the
  chance certain as each script loads; the entrances still appear in adventure mode only.
  `DoubleBloodShards` and
  `DoubleRiftKeystones` double those rewards. The first two change the defaults of the
  settings the servers would have sent; the doubles are community buffs, given as the
  theme mod gives its own. `src/mods/events.cpp`; turn it off with `-DD3_MOD_EVENTS=`.
  `WorldBoss` is our own event (`src/mods/worldboss.cpp`): every
  `D3_MOD_WORLD_BOSS_MINUTES` minutes (10 by default), while a hero is out of town and not
  in a rift, the game announces on screen and in chat that a world boss, one of the rift
  guardians, waits in an area it names, and marks a random walkable spot elsewhere in the
  hero's area on the minimap. Nothing is loaded or spawned then: the boss appears when the
  hero gets near the spot, once the game has loaded that part of the map. It then shows on
  the minimap as a quest monster, and its death is announced. The timer starts again once
  it dies or the hero leaves its area. For testing, when starting the game:
  `D3_WORLD_BOSS_SECONDS` overrides the time, `D3_WORLD_BOSS_TEST=1` lets a boss come in
  town, `D3_WORLD_BOSS_NEAR=1` puts the spot close by, `D3_WORLD_BOSS_SPOT=x,y` picks it,
  and `D3_WORLD_BOSS_TRACE=1` logs more.
- `-DD3_MOD_CHALLENGE=rotate`: Challenge Rifts offline. On the Switch the game
  downloaded each week's challenge as two files from Blizzard's servers:
  `challengerift_config.dat` (the challenge's number, times and orb multiplier) and
  `challengerift_NN.dat` (the rift, and the hero and account to play it with). Offline
  nothing arrives, so the game reads them from a folder instead: `D3_CHALLENGE_DIR`,
  else `rift_data` in the game folder. No challenge files ship with this project, as
  they hold another player's hero and account; use files you saved yourself. With
  `rotate` the distinct challenges in the folder take turns, moving on each time a reward
  is earned; a number (`-DD3_MOD_CHALLENGE=3`) always plays `challengerift_03.dat`.
  The challenge never expires, the reward cache counts offline, and its leaderboard
  stays empty. Challenge Rifts open once a hero on the account has cleared a solo
  Greater Rift; the `rifts 70` cheat below does that. `src/mods/challenge.cpp`; turn it
  off with `-DD3_MOD_CHALLENGE=`.
- `-DD3_MOD_RIFT_CLOSE=5` (setting `rift_close`, Mods: Gameplay > Rift closing time):
  a Nephalem Rift closes that many seconds (1 to 30) after Orek closes it, instead of the
  game's 30 (issue #295). The adventure mode conductor's script (X1_OpenWorld) shows the
  countdown and waits it out from one number, which `src/mods/rift_close.cpp` changes as the
  script loads, so the countdown on screen and the moment heroes still inside are sent to
  town always agree. A change applies from the next game. Loot still on the ground when the
  rift closes is lost, as with 30. Greater Rifts already close at once, as do rifts with one
  paying player or left by everyone; those stay as they are. Empty or `0` keeps 30; off by
  default.
- `-DD3_MOD_QOL=InstantPortal,InstantIdentify,InstantCraft,QuietStart,NoAutosaveNotice`: quality-of-life changes for
  offline play, comma-separated:
  - `InstantPortal`: Town Portal skips its 3-second channel.
  - `InstantIdentify`: identifying an item, and reading the Book of Cain, take no time.
  - `InstantCraft`: the blacksmith, the Mystic and Kanai's Cube skip their waits.
  - `InstantGemUpgrade`: each legendary gem upgrade at the Urshi shows its result at once,
    without the upgrade animation or the Continue press, and the gem stays picked so the
    next press upgrades it again (issue #282). Off by default.
  - `FreeCube`: Cube recipes keep their materials and gold. You still need them to
    start the recipe, and the item a recipe changes is still used up.
  - `GemUpgrade`: legendary gem upgrades at the Urshi always succeed.
  - `GemMax`: one upgrade takes a legendary gem straight to rank 150.
  - `AnySocket`: any gem fits any socket, legendary gems included. A normal gem gives
    no bonus where the game's table has none for it.
  - `AnySlot`: armour and jewellery go in any armour or jewellery slot. Weapons and
    off-hands stay in the hands. A hero saved wearing items this way needs the mod
    left on to load them there.
  - `NoUniqueEquip`: wear two of a unique-equipped legendary, such as a ring.
  - `AutoPickup`: walking over a legendary or set item picks it up, like gold. Items
    the hero drops stay on the ground.
  - `AutoPickupAll`: walking over any item picks it up, like gold (issue #100). Items the
    hero drops stay on the ground. With a full bag, only legendary and set items (and the
    game's own gold and globes) say so; the rest stay where they are.
  - `NoAchievementPopups`: the banner the game shows for each achievement earned is not
    shown, so a new game or world starts without a row of them. Achievements are still
    earned and their rewards given.
  - `QuietStart` (on by default): when a hero joins a game, the game catches up on the
    achievements the account already qualifies for (the bonus items, cosmetics and the
    like). On a new save that is a dozen or more at once, and a banner for each fills
    the first minute of play (issue #76). With this on, achievements awarded in a
    player's first 60 seconds in a game show no banner; they are still earned and
    their rewards given. Achievements earned after that show their banner as usual.
    Every award is logged (`achievement: ...` in `d3.log`).
  - `NoAutosaveNotice`: the start-up screen about autosaving is skipped; the title
    screen comes up as soon as the game's first loading is done, about a second in.
  - `NoTargetBar`: the bar at the top of the screen with the targeted enemy's name,
    health and affixes (a boss's too) is not shown (issue #60).
  - `NoHUD`: the whole in-game HUD is hidden: health globe, resource, skills, potion,
    the party's frames, the target bar, the minimap and the quest tracker. Menus,
    the inventory and the pause menu still show. Changed in Options, it shows once
    Options is closed.
  - `NoHitFlash` (on the **Mods > Accessibility** page): monsters (and anything else the
    game flashes when it is hit) no longer flash bright for a moment when hit, for players
    sensitive to flashing light (issue #133). The hit still shakes the monster as usual.
    It changes at once.
  - **Colour-blind filter** (the `filter_colorblind` setting, also on the **Mods >
    Accessibility** page): the PC game's colour-blind correction (daltonization) for
    protanopia, deuteranopia or tritanopia, which the console builds left out. It works out
    which colours a player with that kind of colour blindness can't tell apart and moves the
    difference into colours they can, over the 3D picture (the HUD keeps its colours). The
    shader is ported from [Blizzard-Shaders](https://github.com/FernandoS27/Blizzard-Shaders)'
    reconstruction of the PC pass (BSD 3-Clause, `src/gfx/vulkan/post/LICENSE-Blizzard-Shaders.txt`)
    with the game's own matrices. `sim_protanopia`, `sim_deuteranopia` and `sim_tritanopia`
    (**Sim Protan**, **Sim Deutan**, **Sim Tritan** on the page) show what such a player
    sees, to check the correction; the game's `sim_protanomaly`, `sim_deuteranomaly`,
    `sim_tritanomaly`, `sim_achromatopsia` and `sim_achromatomaly` can be set with
    `--set filter_colorblind=...` or in a `D3_FILTERS` file. It changes at once.
  - `HoldRepeat` (**Hold to repeat dashes**, issue #155): with a controller, the skills
    the console fires at full range when held (Monk's Dashing Strike, Barbarian's Leap and
    Furious Charge, Necromancer's Blood Rush, the golem commands and the Command Skeletons
    charge) keep dashing full distance the way the hero faces for as long as the button is
    held, instead of once. A tap still fires on release, as on the console, and letting go
    after a held dash doesn't add another. The keyboard and mouse were never limited this
    way. It changes at once.
  - `CoopEffects`: two to four players on one screen keep every spell effect. When a
    second local player joins, the game turns on its low-effects mode, which drops the
    effects marked to go on consoles; with this it never does (PvP still uses it).
  - `MysticStoryOrder`: in the story (not adventure mode) the Mystic stays out of the
    towns of Acts I to IV, and in Act V she joins once her marker's quest is reached,
    after you rescue her. Without it she stands in every town from Act I, as she has
    since 2.x made her account-wide. On the World and Events page.
- Text size (setting `text_size`, on Options > Video, at the next start): `2` (larger)
  is added to the size of every text in the menus and HUD. The game's fonts come in
  fixed sizes, so text takes the next size up that the font has; text that must fit its
  box (the game's shrink-to-fit) still steps back down to fit. Some boxes don't shrink:
  "Equipped" under an item's name in the inventory is cut off at the bottom. `4` can be
  written in mods.txt but clips much more (the skill buttons' labels run off the bottom
  of the HUD, Game Settings' cards overflow), so the menu doesn't offer it.
- `-DD3_MOD_ANCIENTS=NoPrimals`: how legendary and set items roll ancient, for drops,
  Kadala, crafting and the Cube. `NoPrimals` keeps ancients but no primal ancients;
  `None` turns ancients off; `Ancient` or `Primal` makes every level-70 legendary and
  set item that. Only level-70 items can be ancient, as in the game.
- `-DD3_MOD_ITEM_LEVEL=70`: world drops (monsters, chests and so on) roll as if the area
  were this level, 1 to 70. Kadala, crafting and the Cube keep their own levels.
- `-DD3_MOD_LOOT=NoTormentGate`: looser drop rules, comma-separated:
  - `NoTormentGate`: items marked Torment-only drop on every difficulty.
  - `NoRestrictions`: items kept for later acts, for rifts, for hardcore heroes or for
    a season's unlocks drop anywhere.
  - `KadalaLegendaries`: every Kadala purchase is a legendary or set item.
- `-DD3_MOD_FPS_CAP=120`: draw up to that many frames a second instead of the Switch's 60;
  `0` ("none") goes as fast as the computer can, up to 360 (or the display's rate with vsync).
  The game's own limiter (150, which counted whole milliseconds and so held Windows at about
  133) is not run; the renderer's pacing is exact to the microsecond, so 144, 165 and 240 land
  on their numbers. Game time is measured, not counted in frames, so the game plays at the same
  speed: a scripted fight lasts the same 85 to 88 seconds at 60 and at 130. `D3_FPS_CAP=N`
  when starting the game overrides it.
- `-DD3_MOD_VSYNC=1`: show each frame in step with the display, so the picture doesn't tear.
  The frame cap still applies (60 unless `D3_MOD_FPS_CAP` asks for another); with a cap of
  `0` ("none") the display sets the frame rate (a steady 120 on a ProMotion MacBook Pro). `D3_VSYNC=0` or `1` when starting the game overrides it.
- `-DD3_MOD_FPS=1`: a frame-rate counter in the window's top-left corner: frames per
  second, the time per frame, and how much of it the game's own work (CPU) and drawing
  (GPU) took, averaged over half a second and printed every ten seconds. `D3_FPS=0` or `1`
  when starting the game hides or shows it whatever the build says, and
  `D3_SCREENSHOT_WINDOW=1` makes `D3_SCREENSHOT` save the window, counter included.
  Turn it off with `-DD3_MOD_FPS=`.
- **Frame pacing log** (setting `frame_log`, Options > Video): for bug reports about
  stutter. While on, `d3.log` gets `frames:` lines: one when it turns on (renderer, vsync,
  frame cap, the display's refresh rate, size drawn); every 10 seconds the frames a second,
  median, 99th percentile and slowest frame, the stutters, a frame's split between the game's
  work, the GPU and waiting, and the shaders, pipelines and file reads meanwhile; one line per
  stutter (a frame over twice the recent median and 8 ms over it, at most 10 every 10 seconds)
  with what was made or read during it; and every minute, when turned off and when the game
  closes, a summary with percentiles, the five slowest frames and a count of frames by length.
  It changes at once. `D3_FRAME_LOG=1` or `0` when starting the game overrides it.
  `src/host/frame_log.cpp`.
- `-DD3_MOD_RUN_SPEED=2.0`: heroes walk, run and sprint at that multiple of the
  game's speed. Turn it off again with `-DD3_MOD_RUN_SPEED=`.
- **Experience** (setting `xp_multiplier`, on the Gameplay page): every grant of
  experience, from kills, quests, bounties and rifts, at 2, 5, 10 or 100 times the game's,
  so levels and then paragon levels come that much faster. It changes at once. The Cheats
  page's level and paragon rows still add exactly what they say.
  `src/mods/cheats.cpp` (`D3ModExperience`), through `X/Server/Experience.cpp`.
- **One-hit kills** (setting `one_hit_kill`, on the Gameplay page): any hit from a hero, or
  from anything fighting on the heroes' side (pets, followers), takes all of a monster's
  life. Bosses that the game holds at a set share of their life until their next phase
  still stop there and change phase, so their fights play out in order. Other players, in
  PvP, are hurt as usual. `src/mods/cheats.cpp` (`D3ModOneHitKill`), through
  `X/Server/Powers/PowerAPI.cpp`.
- **Unlimited resource** (setting `unlimited_resource`, on the Gameplay page): skills cost
  heroes no Mana, Fury, Spirit, Hatred, Discipline, Wrath, Arcane Power or Essence, and the
  pools stay full, so Fury no longer drains out of a fight. It changes at once. Effects that
  work on resource spent (healing from it, items and passives that count it) still see the
  cost. In a game with others it applies to every hero in the host's game. Like the Switch
  cheat it replaces, it only skips the cost; life costs (the Necromancer's blood skills) are
  the game's, and cooldowns are **No cooldown**'s. `src/mods/cheats.cpp` (`D3ModUnlimitedResource`), through
  `X/Common/ActorCommonData.cpp`.
- **Hero takes no damage** (setting `no_damage`, on the Gameplay page): god mode.
  Monsters still attack, but heroes absorb all of the damage, so their life never drops and
  the screen never flashes red; life lost any other way (falls, scripted hits) is filled
  straight back up. It changes at once. In a game with others it applies to every hero in
  the host's game. The Cheats tab's Game rules row of the same name, a `HERO_NO_DAMAGE on`
  line in `<save folder>/cheats/rules.txt`, and `D3_HERO_NO_DAMAGE=1` when starting the
  game turn it on too. `src/mods/cheats.cpp` (`HeroNoDamage`).
- **No cooldown** (setting `no_cooldown`, on the Gameplay page): heroes' skills never go on
  cooldown, and skills with charges get them back at once. Passives and item effects that
  put a skill on cooldown don't either, so a "cheat death" passive saves you every time. It
  changes at once, but a cooldown already running finishes. Monsters and followers keep
  theirs. In a game with others it applies to every hero in the host's game. It zeroes the
  same four things as Jester God's Switch cheat (issue 171): the casting cooldown, both
  cooldowns that skill scripts set, and the recharge time of skills with charges.
  `src/mods/cheats.cpp` (`D3ModNoCooldown`).
- **No paragon reset** (setting `no_paragon_reset`, on the Gameplay page): the game empties a
  paragon category (Core, Offense, Defense, Utility) when its points are over a stat's cap or
  the category's cap; with this on it keeps them. Like the Switch cheat "No paragon reset
  (stat cap bypass)" (issue 172), it doesn't raise the caps in the Paragon menu: it keeps
  points past them that came from elsewhere, such as a save from another version or a cap
  that changed. Turned off again, the next paragon change resets an over-cap category.
  `src/mods/cheats.cpp` (`D3ModNoParagonReset`).
- **Huge pickup radius** (setting `huge_pickup_radius`, on the Gameplay page): the Gold
  Pickup Radius becomes 10 billion yards, so gold, health globes, Greater Rift progress orbs
  and anything else picked up by walking near it come from anywhere in the area, as with the
  Switch cheat "Pickup Radius +10 billion" (issue 173). With **Pick up everything** on too, that
  is every item on the ground. `src/mods/cheats.cpp` (`D3ModPickupRadius`).
- **Cheat codes** (setting `cheat_codes`, on the Gameplay page, on unless turned off): the
  Switch cheat codes you already have, for the effects this build knows. How to use them:
  [Switch cheat codes](#switch-cheat-codes) below. `src/mods/cheat_codes.cpp`, where a new
  code is one line of its table.
- **Whimsyshire Steed Charge** (setting `whimsy_steed`, under **Mods > Classes >
  Crusader**, at the next start): the Crusader's Steed Charge spirit horse, and its rider, in Whimsyshire's bright
  pastel rainbow instead of the skill's blue (or a rune's colour). Bands of pink, lemon,
  mint, sky blue and violet run across it. Only the texture that colours the steed changes,
  for every rune, as the game loads it; the horse's shape, its animation and the skill are the game's.
  `src/mods/steed.cpp`.
- `-DD3_MOD_CHEATS=1`: cheats for testing. In the game, F1 raises the hero to level 70,
  F2 adds 100 paragon levels and F3 adds 10,000,000 gold. While the game runs, the Mods
  page's Cheats tab can do the same, add any amount of gold, give any item, found
  by its in-game name, unlock Kanai's Cube, count greater rifts up to a tier as cleared
  solo (which opens Challenge Rifts), and give Horadric Caches from any act (for
  the game's current difficulty). Everything goes
  through the game's own level-up and item code (`src/mods/cheats.cpp`), so it is
  saved with the hero like anything earned. The page and the game exchange small
  files in `<save folder>/cheats/`; if you start the game yourself with a different
  `D3_SAVE_DIR`, write commands to that folder's `cheats/commands.txt` instead
  (`level 70`, `paragon 100`, `gold 1000000`, `item Unique_Helm_002_p1`, `cube`, `rifts 70`,
  `cache 3 5` for five act III caches, `spawn X1_LR_Boss_MorluSpellcaster_Ice boss`).
  For testing files made in the Asset Studio there are also `effect <EffectGroup name>
  [every <seconds>]` (plays an effect group on the hero, `effect stop` ends the repeat),
  `skill <Power name> [<slot 0-5> [<rune A-E>]]` (puts a skill on the hero's skill bar, as a
  quest script does) and `numbers on|off` (floating damage numbers, the game options' box). The
  Cheats tab can also spawn any monster beside the hero by its actor name, as normal,
  champion, rare or boss; it suggests Rime, the ice rift guardian of the BlizzCon 2017 rift.
  Its Game rules section switches, while the game runs, the rules each kind of game is made
  with (the campaign, the PvP arenas, Challenge Rifts): reveal the minimap, health bars over
  monsters, no durability loss, gold for every kill, vendors that restock on talk, no
  experience, no Area Damage, and turning off town portals, headstones and the like. The
  page writes them to `cheats/rules.txt` in the save folder and they stay for later games;
  rules that would lose saves are not offered. Turn it off
  with `-DD3_MOD_CHEATS=`.
- `-DD3_MOD_MOUSE=1`: a mouse or trackpad alongside the controller. The Switch's menus
  only follow the controller, so the pointer drives them the same way: pointing at a
  menu entry selects it, a left click chooses it (A), and a click on a dialog's
  Accept or Cancel presses that button. In the game, holding the left button walks
  toward the pointer (it tilts the left stick) and holding the right button holds A,
  the primary skill, which also talks, opens and picks up. Other skills stay on the
  keyboard or controller. `src/mods/mouse.cpp`; turn it off with `-DD3_MOD_MOUSE=`.
- `-DD3_MOD_CONTROLLER_ICONS=<Auto|Xbox|PlayStation|Switch>` (Auto by default): which
  controller the button prompts show and which button confirms. Xbox shows A, B, X, Y,
  LB, RB, LT, RT, View and Menu; PlayStation shows cross, circle, square, triangle, L1,
  R1, L2, R2, the touch pad and Options. On both the bottom button confirms and the right
  one goes back; the Switch layout confirms with the right button. Auto picks by the
  first controller attached when the game starts, and the Switch's with none.
  `D3_CONTROLLER_SCHEME=xbox|playstation|switch|auto`, or `controller.txt` in the save
  folder holding one of those words, overrides the build's choice. The Switch's data has
  only Switch button pictures, so `src/mods/controller_icons.cpp` draws the others and
  paints them over the Switch's as the game loads them; the world prompts over people and
  things change too. The Options screen's drawing of the whole controller stays the
  Switch's. Empty (`-DD3_MOD_CONTROLLER_ICONS=`) keeps the Switch's buttons and layout.
  From PS4 data alone ([docs/PS4-ONLY.md](PS4-ONLY.md)) nothing is drawn: the prompts
  use Blizzard's own pictures from the PS4's archives, the PS4's for PlayStation and the
  Xbox One's (unused on the PS4, named in the pack's `index.txt`) for Xbox.
- `-DD3_MOD_VENDOR=1`: Deckard Cain stands in New Tristram again, just up and to the
  left of the waypoint, in the story and in adventure mode, and trades. He sells custom
  legendary gems at their highest rank for 1,000,000 gold each. Each one is a copy of a
  real gem, keeping its look and power, with a new name and one more power: every so
  many kills while it is socketed in something you wear, you get a pylon's buff
  (Conduit Shard: Conduit every 10 kills; Shard of Power: Power every 25; Quickening
  Shard: Speed every 10). The gems are added to the game's item table as it loads, so
  they are saved with the hero; a hero holding one needs this mod on to load. Add gems
  in the table at the top of `src/mods/vendor.cpp`. Turn it off with `-DD3_MOD_VENDOR=`.
- `-DD3_MOD_PVP=1`: what 1.0's PvP arena script did, which 2.7.7 still has the data for but
  no longer ships (`GLOBALSNO_SCRIPT_PVPARENA` is empty). In a team deathmatch
  (`D3_GAME_TYPE=tdm`, below) the announcer's callout conversations play for the match's
  start, the countdown, "go", one minute left, first kill, kill streaks of 3, 5, 7 and 10
  and the result. At the end each hero is paid from the experience table's PvP rows: a
  level-1 win is 300 gold, 270 experience, 400 Renown (PvP experience) and 27 arena tokens.
  The pregame rules and the result show as the game's centre text, since the console
  client has none of the PC's PvP screens, and the round's "new round" banner gets the text
  2.7.7 lost. Griffyth the Warmaster, 1.0.7's PvP merchant, stands outside the Slaughtered
  Calf Inn in New Tristram (beside the barkeep when the town has its people, otherwise
  under the inn's sign). Talking to him with 100 tokens (the price 2.7.7's global
  definitions still hold) trades them for a roll of his own treasure class,
  `PvPVendor_TokenRedemption`, dropped at his feet. The tokens are taken only if the roll
  made something. Tokens are saved with the account and Renown with the hero, in the
  game's own save lists. `D3_PVP_TRACE=1` logs what the mod does. For tests,
  `D3_PVP_TOKENS=<n>` gives the hero n tokens, `D3_PVP_WARP=1` takes the hero to Griffyth
  and `D3_PVP_TRADE=<n>` talks to him n times. `src/mods/pvp.cpp`; turn it off with
  `-DD3_MOD_PVP=`.
- `D3_MOD_LAN` (on by default): LAN play. The game's Local Communication, made for
  Switch consoles near each other, works between copies of the game on one network or a
  VPN: every player picks Network Settings > Local Communication, and the others find the
  host under View Players Nearby (R in the pause menu) and join their party, up to four
  players. Switch builds and PS4-only builds cannot play together; each lists only games
  of its own kind. Allow the game through the firewall on private networks; when broadcasts
  do not reach the host, `D3_LDN_PEERS=<address>` names it. For trusted networks only: the
  game's traffic is encrypted, finding and joining games is not. How to play, the settings,
  how it works and how its messages are checked are in [docs/LAN-COOP.md](LAN-COOP.md).
  `src/nn/ldn/ldn.cpp`, tested by `tools/test_ldn.cpp`; the LAN play row on Options > Multiplayer
  turns it off at the next start, as does `-DD3_MOD_LAN=` (or `0`) when configuring, and
  Local Communication then reports that it is unavailable.
- `-DD3_MOD_EXCLUSIVES=1`: the two Reaper of Souls extras that were PlayStation's alone,
  which the Switch's files still hold. The Last of Us rift: the Nephalem Rift tables list
  a population of the infected (Stalkers, Clickers and Bloaters, with their spore clouds
  and weather) on many tilesets, marked PlayStation only, and the game skips it; with the
  mod it is rolled at its own weight, as on PlayStation (4 of 151 floors in a test).
  Greater Rifts never had it. Guise of the Colossi: the transmog plan
  `X1_PromoTransmogPlan_03` (Shadow of the Colossus's six pieces) is in the item table but
  no Switch reward gives it; the mod unlocks its appearances when a hero joins a game.
  `src/mods/exclusives.cpp`; turn it off with `-DD3_MOD_EXCLUSIVES=`.
- `-DD3_MOD_EDITION_COSMETICS=1`: the cosmetics other console editions kept for themselves.
  Both the PS4 and the Switch data hold all of them, but each copy's rewards give only its
  own. The mod unlocks the Switch's Echoes of the Mask wings (`P7_Cosmetic_Wings_Promo`),
  Cucco pet (`Cosmetic_Pet_Chicken`), Triforce portrait frame
  (`Cosmetic_PortraitFrame_Triforce`) and six Ganondorf pieces for transmog
  (`p7_*_promo_01`), and the PlayStation 3's blue pre-order wings (`Cosmetic_Wings_Blue`)
  and red promo wings (`Cosmetic_Wings_Red`). They are learned for the account when a hero
  joins a game, as using their items would; anything the data lacks is skipped. Turning it
  off keeps them. `D3_DUMP_COSMETICS=1` logs every cosmetic item in the data and the
  treasure classes that give it (by name hash). `src/mods/edition_cosmetics.cpp`; turn it
  off with `-DD3_MOD_EDITION_COSMETICS=`.
- **Unlocks** (Mods > Gameplay; issue #100). What they give is saved with the
  account, so turning them off keeps it. They apply when a hero joins a game, and at once
  when turned on in one. `src/mods/unlocks.cpp`.
  - **Unlock all cosmetics** (setting `all_cosmetics`): every wing, pet, portrait frame and
    pennant in the data is learned, as using its item would; the cosmetics page then offers
    them all. One whose effect, pet or picture the data lacks is skipped, as are the
    developers' test items (`Art_Test_...`), which have no name in the game.
  - **Unlock all transmog** (setting `all_transmog`): every appearance the Mystic can show
    is unlocked, as picking up its item would, except items with no name in the game (the
    developers' test items). The game's limits stay (1,536 per season
    partition, 64 account-wide).
  - **Bigger stash** (setting `stash_tabs`): `5` opens the console stash's five tabs (350
    slots) without buying them; `13` gives thirteen tabs (910 slots), the whole grid the stash
    is saved in, as on PC. The stash never shrinks.
  - **Adventure Mode from the start** (setting `adventure_mode`; issue #129): Adventure
    Mode can be picked for every hero, as on a seasonal hero, without finishing the story
    once first. The account isn't changed: after turning it off, a hero already in
    Adventure Mode can continue there until you pick Campaign, and then it is locked again
    until the story is finished. `IsAdventureModeLocked` in `cmake/DecompSources.cmake`.
  - **Any class equips any item** (setting `any_class_gear`; issue #274): heroes can
    equip weapons, off-hands and armour made for other classes (a Necromancer with a flail,
    a Wizard with a mojo), and followers can use any weapon or special item in their slots.
    Level, slot and dual-wield rules stay as they are, and items still drop for your class.
    The item's "<Class> only" line still shows, and its class bonuses (and passives such as
    the Necromancer's Dark Reaping, which wants a scythe) don't follow it. A class with no
    animation for a weapon type plays its nearest one, so some swings look odd. In co-op the
    host's setting decides. Skills that need a weapon type (bow skills, shield skills) still
    ask for it. Followers keep their own attacks, so a Scoundrel aims a sword like a bow.
    Turned off, worn off-class items stay in their slots but go inactive (red X, no stats,
    not drawn) as with any unmet requirement; turned back on, their stats return after
    leaving and rejoining the game.
    The equip checks in `cmake/DecompSources.cmake`.
  - **Nephalem Glory always on** (setting `glory`): the console's Nephalem Glory bonus (the
    globes elites drop) is started on every hero in the host's game that lacks it, and
    refreshed before it runs out.
- **amiibo** (setting `amiibo`, Mods > Gameplay, off by default; issue #168; Switch data
  only): a pretend amiibo reader. The Switch edition's Legendary Portal Device opens a portal
  that asks for an amiibo. With this on, a hero without the device (in the backpack or the
  stash) is given one, which must be in the backpack to scan; every controller has a reader, and about a second
  after the portal asks, the figure the row names is placed on it. **Loot Goblin** opens a
  portal to the treasure realm; **any figure** summons a champion or rare pack (not in town).
  The game's own rules still apply, its cooldown of about a day between scans included. Only
  the figure's character is pretended: no amiibo file is read or needed. PS4 data has no
  Legendary Portal Device, so the row does nothing there. `src/nn/nfp/nfp.cpp`.
- **All followers at once** (setting `all_followers`, Mods > Gameplay, off by
  default; issue #107): once your own follower is out, the other followers you have met
  (Templar, Scoundrel, Enchantress) come out beside it, each with its own gear, skills and
  level. Nothing about the save changes: the game already keeps all three. On the follower
  screen the triggers (with the ring of slots selected) switch which follower you dress and
  train; Dismiss sends them all away. The game's rules still apply: followers only when
  you play alone, and not in Greater Rifts, the Challenge Rift or PvP. Turned off, the
  extra followers go back to the stable with their gear within a second.
  `src/mods/followers.cpp`.
- `-DD3_MOD_BONUS_ITEMS=1`: the console rewards the port cannot check a licence for. The
  game pairs each console licence with a treasure class (`ConsoleLicenses.cpp`) and gives it
  once per hero when the hero joins a game. The port has no add-on content or PlayStation
  Network, so only the Switch's own bonus and the Necromancer's items arrived, even from a
  PlayStation dump. With the mod, the game also counts the licences for the pre-order items
  (Diablo III and Reaper of Souls, which also gives 3 more hero slots, 17 in all), the linked Battle.net
  account items, the Switch promo amulet, the Overwatch Collector's Edition items, the 30th
  anniversary items, the Prime Evil Collection and the Diablo II: Resurrected and Diablo IV
  pre-order items. Seasonal heroes skip the Reaper of Souls pre-order and Battle.net rewards,
  as on the consoles; a treasure class your data lacks is skipped. Turning it off takes the
  revokable add-on items back. `src/mods/bonus_items.cpp`; turn it off with
  `-DD3_MOD_BONUS_ITEMS=`.
- `-DD3_MOD_CORRUPT=1`: Kanai's Cube gains a last page, Corrupt Legendary: 1 legendary
  item, 25 Death's Breath, 5 Forgotten Souls and 1 Corrupted Angel Flesh. The item gains
  a hidden affix holding one boss skill, picked at random from 27 (Diablo, Belial,
  Azmodan, Zoltun Kulle, Izual, Maghda, the Skeleton King, Siegebreaker, Malthael,
  Urzael, the Spider Queen and Adria), and the tooltip names it with its chance and
  cooldown. While it is worn, each hit has a chance (15%, scaled by the skill's proc
  coefficient; at most once every 1.5 seconds per item) to cast that skill from the hero. Corrupting the item again rerolls
  the skill. A hero holding a corrupted item needs this mod on to load. The skills are
  listed at the top of `src/mods/corrupt.cpp`. Turn it off with `-DD3_MOD_CORRUPT=`.
- `-DD3_MOD_LOAD_WORLD=X1_TEST_ChallengeTestWorld`: skip the menus and start in a
  developer test world that ships with the game but can't be reached in normal play
  (`X1_TEST_ChallengeTestWorld`, or `Axe FlatWorld`, a flat test map; any world's SNO
  name works). The game's own developer loader makes a throwaway account and hero for it,
  so your heroes are not loaded or changed. `D3_LOAD_WORLD=<name>` overrides it when
  starting the game (empty for the menus). `PvP_Duel_Small` is the PvP dueling world, a
  foggy graveyard and ruined village the Switch never sends you to. `D3_SCENE_SWAP=245724:345754`
  with `X1_TEST_ChallengeTestWorld` replaces that world's one scene with an unused test
  scene: `345754` is `x1_westm_Monster_Affix_Test`, a Westmarch courtyard on a cliff, and
  `121112` is `Test_EventLeavingLevelArea`, a bare test floor. The game's file list leaves
  both scenes out, so the mod adds them when the list is read. `D3_SUBSCENE=<n>` is
  the `-subscenes` option of Blizzard's PC builds, which the release still honours but
  never sets: each scene cluster of a random dungeon takes its sub-scene variant `<n>`
  (the rooms and set pieces placed in it) instead of a random one. Clusters with fewer
  variants pick at random as usual; the release would leave them empty.
  Local PvP: `D3_GAME_TYPE=tdm` starts the world as 1.0's team deathmatch, a game type
  2.7.7 still has but never offers: heroes are split into two teams, a pregame countdown
  leads to a ten-minute round, each kill scores for the killer's team, and the first to
  300 or the higher score at time wins. `D3_PLAYERS=<2-4>` starts that many local heroes,
  one per controller, and `D3_CLASS=monk` (or `dh`, `barb`, `wiz`, `wd`, `crusader`,
  `necro`) makes them all that class; they start with nothing equipped, so a Monk, who
  needs no weapon, can fight at once. For example
  `D3_LOAD_WORLD=PvP_Duel_Small D3_GAME_TYPE=tdm D3_PLAYERS=2 D3_CLASS=monk` with two
  controllers. `D3_EXTRA_PADS=1` shows a second controller that presses nothing, to try it
  with one, and `D3_PVP_LOG=1` prints the match's state every five seconds. 2.7.7 lacks
  some of 1.0's PvP data, so the mod builds health bars from the normal template, and the
  countdown's freeze and the round end's buffs are skipped (their powers are gone). The
  players share one screen and camera. `src/mods/dev.cpp`; turn it off with
  `-DD3_MOD_LOAD_WORLD=`.
- `-DD3_MOD_BLIZZCON=1`: the BlizzCon show-floor demo, as `-blizzcon` starts it: an
  offline party of level-70 demo heroes, and Continue goes straight into a Greater Rift.
  Your own heroes are not changed (the game's settings file may be). The demo's title
  screen loaded fewer UI files than 2.7.7's game screens need, so the mod loads the usual
  set. Turn it off with `-DD3_MOD_BLIZZCON=`.
- `-DD3_MOD_DEV_TOOLS=1`: hotkeys for views Blizzard's developers used, which the game
  still draws once switched on. F5 cuts to a fixed camera looking at the hero from the
  front, for screenshots (the game's own, unsent, screenshot view); F5 again goes back.
  F6 shows the name of what the primary skill would hit at the top of the screen (the
  release build has no names, so it shows a code). F7 shows the left stick's position,
  magnitude and dead zone. The Mods menu (F8 or L3 + R3, with or without this mod) is the designer
  menu, a developer menu whose layout, screen and button code the release still has: Character, Quest, Game, Console, Quick
  Options and Music pages. Its entry lists and every command they ran were dropped, so
  the entries are new: with `D3_MOD_CHEATS` they run cheats-page commands (level 70,
  +100 paragon, gold, the cube, caches, spawning Rime), and the quick options switch the
  F5-F7 views. The Quest page (locations, bosses, quest steps) and the Music page fill
  themselves from game data as the original did, but what they ran was a developer
  console command, which this build does not have, so choosing one only logs it.
  F9 is a free camera: it starts where the game's camera is, and the controller then
  flies it instead of moving the hero. The left stick (WASD) moves along the view and
  sideways, the right stick (IJKL) turns, R or ZR (2, 4) rises, L or ZL (1, 3) sinks, and
  holding A (Space) goes four times as fast. F9 again gives the controller back and
  returns to the normal camera. The hero stays where they are, and only what the game
  has loaded around them is drawn, so far away there is nothing to see, unless the Cheats
  tab's "Keep the whole map running" game rule (`KEEP_ALL_SCENES_ACTIVE`) is on: then
  every scene of the world is loaded (a big world takes up to a minute) and the camera
  can see all of it. It is the game's static camera view, moved every frame.
  `D3_FREECAM_CENTER=<distance>,<degrees down>[,<yaw>[,<degrees a second>]]` starts it
  looking at the middle of the world (a negative distance is times the world's width),
  circling it with a speed, for flybys; `D3_FREECAM_NOFOG=1` turns the fog off, and
  `D3_FULLBRIGHT=1` lights the whole world from above, as dungeons draw black away from
  the hero.
  The free camera is also a photo mode. X (E) hides the HUD, Plus (Tab) pauses the game,
  up and down on the d-pad (arrow keys) zoom by narrowing or widening the field of view,
  left or right switches a grayscale filter, and holding B (Escape) slows the camera for
  small moves. Y (Q) takes a photo three times the window's size each way (4800x2700 at
  the usual 1600x900): the game's own tiled-screenshot setting, left from Blizzard's PC
  tools, draws one ninth of the view per frame and the tiles are stitched together.
  Minus (Backspace) takes a map: the area around where the camera looks, straight down
  with no perspective, square to the world, one tile per frame, brightened so the layout
  reads. The game pauses and the HUD hides while either is taken (a few seconds), and the
  edge-darkening colour pass is left out so the tiles meet cleanly. Pictures go to
  `~/Pictures/Diablo III` (`D3_PHOTO_DIR` to change it). `D3_PHOTO_TILES` (3) sets the
  photo's size, `D3_MAP_SIZE` (360) and `D3_MAP_TILE` (60) the map's width and the width of
  one tile in world units (the hero is about 2 tall), `D3_MAP_HEIGHT` (120) how far above
  the hero the map camera sits, and `D3_MAP_GAMMA` (55, in percent; 100 for none) how much
  the map is brightened. A whole town fits in about `D3_MAP_SIZE=700`, and
  `D3_MAP_SIZE=world` maps every scene of the world (`<width>x<height>` gives another
  shape). Only what the game has loaded is in a map, which in towns is all of it; with the
  whole map running it is the whole world. `D3_PHOTO_MAX` (16384) caps the picture's
  longer side.
  `src/mods/dev.cpp`, `src/mods/designer_menu.inc`; turn it off with `-DD3_MOD_DEV_TOOLS=`.
- Test items: with the cheats on, the Cheats tab's item picker also lists the items
  Blizzard marked test-only or art-test (`ThorTest_Mojo`, `Sword_1H_PvP_70`,
  `Art_Test_Bow_1`, the 4v4 PvP amulets and about 400 more; choose "All items", as
  they have no rarity). Most have no in-game name.
- `-DD3_MOD_LOOSE_FILES=1`: game data files are read from `loose/` in the save folder
  (or the folder `D3_SNO_DIR` names) before the game's archives. A file there is found by
  its group's folder and SNO number (`Worlds/102100.wrl`, `Scene/100826.scn`) and replaces
  the game's copy; a copy in a folder named for the game's language
  (`Font/enUS/72350.fnt`) is taken first, for files whose localized copies share a number; one with a new number is added to the game's file list when the
  folder's `index.txt` names it (`<group> <SNO> <name>` per line). With the mod on,
  `D3_LOAD_WORLD=<world name>` starts the game in a world, and `D3_DUMP_TYPES=<file>`
  writes the game's type descriptors as JSON and quits (for `tools/port10`);
  `D3_LOOSE_LOG=1` prints each file the game opens from the folder. Cutscenes are found
  by their path in the archives (`Data_D3/Locale/enUS/Cutscenes/<name>.ogv`), as the PS4
  pack writes them.
  `src/mods/loose_files.cpp`; turn it off with `-DD3_MOD_LOOSE_FILES=`.
- `-DD3_MOD_HIDEOUT=1` (**beta**; [guide with pictures](HIDEOUT.md)): a place of your own, **The Nephalem's Archive**, with the
  town's services: stash, armory, blacksmith, jeweler, mystic, a merchant, Kadala, Kanai's Cube
  (once you have it), Urshi, the followers, a waypoint and the rift obelisk. The game builds it
  from your own game's scenes as it starts; needs `-DD3_MOD_LOOSE_FILES=1`, which
  the Windows, Linux and macOS releases have from a PS4 copy and a Switch one. In Options it is
  "Player hideout", under Mods > World and Events, and starts off.
  - **Getting there**: its waypoint is on the map of every act (in the story, once you can use
    another one). The Mods menu (F8) has "Go to your
    hideout" under Cheats (needs `-DD3_MOD_CHEATS=1`), and the cheats command is `hideout`. With
    `-DD3_MOD_HIDEOUT_HOME=1` ("Hideout is home" in Options), town portals lead to the hideout
    instead of the town, and the portal there leads back. A town portal opened in the hideout leads
    to the town.
  - **The builder**: use the machine in the middle of the first hall ("Hideout Builder"), or
    "Hideout builder" in the Mods menu. Pick an act, a tileset, a shape and a tile, all read from
    your own game, and the tile is shown at the cursor until you keep it. The right stick moves the
    cursor, L and R zoom, and the panel names the other buttons; with the Mouse mod, click the list
    or the ground. Tiles come as the game has them, without rotation, and without their monsters,
    chests or lamps; the builder hangs lanterns over their floor instead. You cannot change the tile
    you stand on, and tiles with services on them can be swapped, not removed.
  - **Joins**: a tile from another tileset slides along the edge, and up or down, to where its way
    in meets the neighbour's. Lines show the result: green where you can walk through, orange where
    one side's floor ends at the other's wall.
  - **Stations**: the list's first row. Pick one, move the circle (it is green where there is
    floor), turn it with the d-pad and put it down, or take it away. One placed far from your hero
    brings the hero along.
  - **Bounties**: Tyrael stands in the first layout, and gives the reward for any act's five
    bounties. In a layout of your own, place him from Stations.
  - **Playing with others**: the hideout is the host's. Heroes on the host's machine can go there;
    guests over the network are told they cannot, and their own hideouts stay at home.
  - **The layout file**: what you keep is saved in `hideout/layout.txt` in the save folder; delete
    it for the first layout. To change it by hand, copy `hideout/layout-default.txt` to `layout.txt`
    beside it and edit that: it is a list of scene and actor names with positions (a scene may have
    a height after its position, and `lit` for the lanterns). The cheats command `where` prints the
    spot the hero stands on and `at <x> <y>` moves it there. `hideout/files` holds game data: do not
    share it.

  - **Your own zones** ([guide](ZONES.md)): "Zone builder" in the Mods menu, under Cheats. Start a new one with an act
    and a tileset: it opens with one tile and no monsters. Indoor tilesets can also start with a
    random layout of 8, 16 or 30 tiles, with a boss at the far end. Add tiles as in the hideout, then say
    where you arrive, and if you like put down a waypoint, a boss (one of the rift guardians) and up
    to four ways out, to the hideout, the town or another zone. Choose whose monsters live there
    ("Monsters of": their elites, chests and shrines come too), how many, a name, and the spot on the
    act's map. **Finish** makes it a zone at once, with its pin on that act's map. The list of zones
    also takes you to one, or opens it to change. One you leave unfinished is kept. When its boss
    dies, the screen says that the zone is cleared.
  - **Act VI**: choose it as a new zone's act and the zone goes on a map page of its own, which has
    only your zones and the hideout. Open it from the world map, where Act VI appears with its first
    zone. It is in adventure mode only, as the world map is; in the story, the list of zones takes
    you there. For everything but the map, such a zone is in the act of its monsters: that is the
    town its way out leads to.
  - **Zone files**: `zones/<name>.txt` in the save folder, with names and positions only, so you can
    share them; `zones/drafts` has the unfinished ones, and `<name>.before` is a zone as it was
    before the last change. A comment in `src/mods/hideout.cpp` says what the lines mean. A file that
    cannot be used is left out, and the log says why.
  - **Zones' limits**: tiles bring the doors they have in the game, and such a door leads where it does
    there. With the fewest monsters chosen, some that lie in wait in a tile are still there. Where the
    game puts one of several small pieces into an outdoor tile, the builder picks one by where the
    tile is put; the zone's file names it (`piece`), so it can be changed there.

  In the source: `src/mods/hideout.cpp` and `src/mods/hideout_builder.cpp` (the builder's screen);
  turn it off with `-DD3_MOD_HIDEOUT=`.

## Discord presence

With Discord's desktop program running on the same computer (Windows, Linux or macOS), the
game shows what you're doing on your Discord profile: "In the menus", or your hero, such as
"Level 70 Crusader, Paragon 312", whether you play solo or in a party (with how many of 4),
and how long you've played. It talks only to the Discord program on your computer, through
Discord's local connection; when Discord isn't running, nothing happens.

- `discord = 0` in `mods.txt` (or RecompLauncher's **Discord presence** setting) turns it off.
- `discord_app = <id>`: the Discord application the presence shows under. Discord needs one,
  made in its [developer portal](https://discord.com/developers/applications); its name is the
  game name Discord shows. A release sets it with `-DD3_MOD_DISCORD_APP=<id>`. Without one,
  nothing is shown.
- `discord_image = <name>`: an image uploaded to that application (Rich Presence, Art
  Assets), shown beside the text. None is in this project.

The game's log says `discord: connected` once Discord has taken it.

## Switch cheat codes

If you used cheats on the Switch, you can give the game the same cheat file. Nothing is
compiled, and nothing in the file is run: a Switch code changes the Switch's own machine code,
which this build doesn't have. Instead the game knows codes by the address and value they
write, and a known code turns on the mod in this build that does the same thing.

**Codes known so far** (each cheat's own lines, as they are written for the Switch version
named):

| Cheat | Version | First line | Turns on |
|---|---|---|---|
| Unlimited MP (any resource) | 2.7.7 | `04000000 0047ACFC D503201F` | **Unlimited resource** |
| No cooldown (Jester God) | 2.7.6 | `04000000 007396D0 1E2703E0` | **No cooldown** |
| No paragon reset (stat cap bypass) (Jester God) | 2.7.6 | `04000000 007F7230 1400001F` | **No paragon reset** |
| Pickup Radius +10 billion (Jester God) | 2.7.6 | `04000000 00C72E28 12817962` | **Huge pickup radius** |

A cheat is on only when every one of its lines is known, so copy the whole cheat.

**How to use them**

1. Find your save folder, the one that holds `mods.txt`: `recompdata/saves` inside the
   NSD3Recomp folder (`recompdata\saves` on Windows). RecompLauncher keeps it in its own
   data folder for the game instead.
2. In it, make a folder called `cheats` if there isn't one.
3. Copy your Switch cheat file into `cheats` and name it `codes.txt`. Or make a folder
   `cheats/codes` and put any number of `.txt` cheat files in it under any names, for example
   the Switch's own `<build id>.txt` from `atmosphere/contents/<title id>/cheats/`.
   You can also paste codes into a new text file yourself, like this:
   ```
   [Unlimited MP]
   04000000 0047ACFC D503201F
   ```
4. Start the game, or keep playing: the game reads the files when a game starts, and again a
   few seconds after you change them.
5. Open `cheats/codes-status.txt`. It lists every cheat in your files as **on** or **not
   supported**. Every cheat the game knows is on; there is no per-cheat switch in the game yet.
   To leave one out, delete its lines or put `#` at the start of them.

To turn every code off at once, set **Mods > Gameplay > Cheat codes** to off. To
stop using them, delete the files.

The codes work only in the game you host. In someone else's game, their settings decide.

**A cheat that's not supported.** `codes-status.txt` gives a reason, and for a code the game
doesn't know yet, the address it writes, such as
`main+0x123456 = 52800000 is not known yet`. Open a
[mod request](https://github.com/loremipsum1077/NSD3Recomp/issues/new/choose) with the cheat's
name, its code lines and that line. Codes that write to the heap, or that use conditions or
buttons (code types other than 0), can't be matched; ask for the effect as a mod instead.

## 1.0 arenas


Diablo III's 1.0 PC release (2012) had PvP arenas the later game dropped. Their scenes,
models, collision, marker sets, textures, materials, lights, particles, weather and some
scenery actors are still on the 1.0 discs, and `tools/port10` converts
them to 2.7.7's layouts so the Loose Files mod can load them. Nothing of either game is in
this repository: the conversion reads your own copies, and its results stay in `build/`
and your save folder. Never commit them.

Four other 1.0 worlds that 2.7.7 lacks are ported the same way:

- `PVP_TrainingInn`: 1.0's PvP practice room, the Tristram inn with its barkeep, an
  artisan, a stash, six team starts and three level-60 training dummies.
- `PVP_TrainingGround`: a flat test field with a stash, three artisans and dummies of
  levels 5, 10 and 40.
- `a4dun_Spire_Diablo_TauntRealm`: Diablo's Taunt Realm, a four-tile Shadow Realm space
  in the Spire with Bile Crawler spawners and a Mallet Lord. 1.0 times it to a step of
  the Heaven_CorruptedArch quest, but nothing in its data sends heroes there.
- `Tod_LoadScreen`: the ruined cathedral room 1.0's title screen showed
  (`trDun_StartScreen`): a sarcophagus on a dais, stairs and a columned hall, lit and
  textured. 2.7.7 has neither the scene nor its model and collision. The 1.0 world of that
  name is the load screen's and does not place this scene; pairing the two is the porter's.
  It was only ever a backdrop: its navmesh is one flat floor, so the walls do not stop a
  hero, and there is nothing to do in it but look.

The training rooms keep the dueling world's rules and are left out of Nek's rotation (start
them with `D3_LOAD_WORLD` or the arenas tab's Play). The Taunt Realm and the title-screen
cathedral are built without the dueling flag and world script, with 2.7.7's Shadow Realm
and cathedral level areas. 2.7.7 has no
dummies of levels 5, 10 or 60, so those are its level-40 dummy, and the Taunt Realm's unique
Mallet Lord (gone from 2.7.7) is a normal one (`STANDINS` in `port10.py`).

The 1.0.x patches (to 1.0.7, build 14633) revised some arenas and added three. With the
patch archives in `build/D3C1.0/d3-update107us` (`base/`, `enUS/`, `Win/`, `Updates/`),
`port10.py update` applies them to the disc's files (`mpq.py`: the archives' encrypted
tables, zlib, bzip2 and LZMA sectors, and the bsdiff deltas, checked against their MD5s)
and keeps the 2,647 files whose contents change in `build/port10/update/`. From then on
`port` uses those versions; delete that folder to port the disc's again.

- Revised: `PvP_Keep_Arena` gets a fully textured forge model (the disc's is a grey box,
  so with the update it joins Nek's rotation), a new navmesh and collision, and 132
  markers with eight team starts. `PvP_Cald_Swr_Ver2`, `PvP_Neph_Arena` and
  `PvP_caOut_Arena_01` get new lighting, team starts and dressing.
- Added: `PvP_LeoricsGarden_Arena` (Leoric's manor gardens, 20 starts),
  `PvP_Zolt_Small_Arena` (Zoltun Kulle's halls, sand walls and torches, 20 starts), both
  in Nek's rotation, and `PvP_Duel_Box`, an untextured developer room with twelve duel
  destinations (left out). 1.0.7's `PvP_Duel_Small` and `PvP_Duel_Small_Multi` are not
  ported: 2.7.7 ships a world and tiles with those names.
- The patches' collision files are a later format (version 21: vertices as four floats
  around the mesh's centre, triangles as seven shorts); `convert.py` reads both. Zolt
  Small names a collision file (236090) the patches do not contain, so it has none. The
  new arena ambiences (241771 to 241773) are not in 2.7.7, so those arenas keep the
  template's, and the steam vents (`Pvp_SteamVents_Base`) and duel portal are dropped.
  The original Zoltun Kulle Arena, which 1.0.7 deleted, still comes from the disc.

You need: the 1.0 discs' contents in `build/D3C1.0` (`Tome-1`, `Tome-2`, `Tome-3`, each
with `Diablo III/Data_D3/PC/MPQs/<archive>.MPQ/<group>/<file>` extracted, and the Mac
client `Diablo III.app` on the first), your 2.7.7 dump in `game/2.7.7`, a build with
`-DD3_MOD_LOOSE_FILES=1`, and the Unicorn emulator for Python. Homebrew's Python refuses
`pip install` outside a virtual environment, so put Unicorn in one where setup looks for
it:

```bash
python3 -m venv build/port10/venv
```

```bash
build/port10/venv/bin/python3 -m pip install unicorn
```

Then, or with the mods page's "1.0 arenas" tab:

```bash
python3 tools/port10/port10.py setup --d3 build/macos/d3
```

```bash
python3 tools/port10/port10.py port PvP_Neph_Arena
```

```bash
D3_LOAD_WORLD=PvP_Neph_Arena build/macos/d3
```

In a game, Nek the Brawler in New Tristram (2.7.7's brawling) sends heroes to the ported
arenas instead of his own dueling world, each in turn from a random one. `port` writes
`arenas.txt` in the loose folder: the arenas that look finished are in his rotation, the
unfinished ones (below) are not; `D3_DUEL_ARENA=<world name>` picks any arena and
`D3_DUEL_ARENA=off` keeps his world. Each arena's area is called by its own name rather
than the dueling world's "Scorched Chapel": 1.0's name, read from your disc's
`LevelAreaNames` at port time, for the four that had one (Maze, Octagon, Pillar, Stairs),
and a plain one (`ARENA_NAMES` in `port10.py`) for the rest. The arenas are built from that world, so they
keep its rules: dueling turns on as a hero arrives, heroes start at the arena's start
markers, and they leave by teleporting to town. With the Cheats mod, the `brawl` command
(`<save>/cheats/commands.txt`) warps the hero as Nek does.

`setup` reads both versions' type tables (1.0's by running the 1.0 Mac client's start-up
code under Unicorn; 2.7.7's from the build), 2.7.7's file list and a few 2.7.7 files used
as templates into `build/port10/`. `port` converts an arena and every scene, model,
collision mesh, marker set, texture, material, light, particle effect, weather and
scenery actor it uses that 2.7.7 lacks, field by field from the two type tables, and builds a world for it from
2.7.7's dueling arena. `list` shows the 19 arenas (16 from the discs, 3 from the patches)
and the four other worlds;
`selftest` converts a marker set both versions ship and compares it with 2.7.7's copy.

What carries over and what does not:

- Models: 2.7.7 keeps vertices and indices outside the model's main block; 1.0's are
  moved there, unpacked. Collision trees are rebuilt from 1.0's triangles. Navmeshes are
  recompressed to 2.7.7's 16-bit form.
- Tiled arenas are laid out from their tiles' names, as 2.7.7's own Azmodan arena is
  (`E01_S02` style), or for PvP_Map2 by its grid (`x06_y04`, checked against where the
  tiles' walkable edges meet).
- The world keeps the 1.0 arena's environment: sky colour, post-processing, weather (its
  fog, colour correction and the lights that follow the player), ambient sound and
  reverb. Music 2.7.7 no longer has is converted with its sound bank, whose Ogg Vorbis
  samples are copied beside it (`SoundBank/<bank>/0000.ogg`), as 2.7.7 keeps its own:
  PvP_Neph_Arena plays 1.0's BlizzCon PvP track (`Music_A0_Blizzcon_PVP`). Only Ogg banks
  convert; 2.7.7 reads its other kinds from FMOD sample banks. The game opens sound files
  by path, through a callback that reads only its archives, so the mod's FMOD stand-in
  reads the folder's copies itself. An arena whose weather is
  1.0's `NoWeather` placeholder (PvP_Crypt_Arena_02, PvP_Garden_Arena) keeps the
  template's instead: NoWeather has no sun, and 2.7.7 lights a scene from its weather's
  sun, using the baked lightmap only as its shadow.
- Actors 2.7.7 no longer has are converted when they are scenery or an effect with only a
  model (`ACTORS` in `port10.py`): PvP_Map2's grey-box walls and buildings, the caOut
  arena's coals and the waypoint pieces in caOut and the sewer. Markers naming the others
  are dropped, and `port` lists them: the health-globe spawner (2.7.7 has no PvP one; its
  `PVP_HealingWell` is a placeholder with a Demon Hunter sentry's model), Keep's steam vents (they need animation sets), a
  barricade in each crypt and PVP_Pillar_01's test pressure plates (gizmos).
- Every ported world's start markers are given start-location numbers 2.7.7 names, as the
  game records only those as entrances and otherwise starts a hero at an arbitrary spot
  (the title-screen cathedral's start was numbered 170, which put heroes outside the room).
- Start markers become entrances 2.7.7's brawling can use: each gets a start-location
  number 2.7.7 knows, once per arena. Several 1.0 arenas number theirs 0 (the town's),
  repeat one or leave it out; those get free `PVP_Neutral_SpawnLocation` numbers. The mod
  also keeps the game from reading past an empty list when no entrance qualifies
  (PvP_Map2 has one start).
- Textures the arenas have that 2.7.7 lacks (PvP_Map2's and PvP_Octagon_Arena_01's main
  textures, the tiles' masks and baked lightmaps) are converted: DXT1, DXT3 and DXT5 with
  one face, including those whose first level is above 0 (they still store every level).
  1.0 stores each level's blocks split into planes (DXT1: all the colour
  endpoints, then all the selectors), which are put back together, as the 1.0 client does
  when it loads them; the levels are then tiled for the Switch's GPU and packaged as the
  NVN texture packages 2.7.7 loads. 1.0's colour lookup tables (uncompressed 512x512, 8x8
  tiles of 64x64) become 2.7.7's 64x64x64 volumes; `a2dun_zolt_color_A`, which both
  versions ship, converts to a byte-identical copy of 2.7.7's. Each scene's minimap
  texture (`mmap_<scene>`, found by name) is converted too. Other formats are listed by
  `port` as not converted.
- Seen in the game: all 16 load, draw and are lit by their own weather. Butcher, the
  sewer, caOut, Neph, both Zolt arenas, both crypts and the Maze look finished. Some were
  unfinished in 1.0 and look it: PvP_CraterST_Arena's ground, PvP_Garden_Arena,
  PvP_Keep_Arena, PVP_Pillar_01, PvP_Stairs_Arena_01 and PvP_Octagon_Arena_01 are grey boxes (untextured or
  placeholder materials in the 1.0 files), and Keep's own weather (a3Dun_Keep_A_Forge_PVP)
  has no sun, so it is very dark (1.0.7's Keep, above, is textured and uses the forge's
  weather). The seven arenas from the update load and draw as well. Map2, Maze, Octagon, Pillar and Stairs have no minimap:
  1.0 ships none for them. Players start where the 1.0 start markers put them, near the
  arena's corners. Nek sends heroes into each of the 16 without trouble. The converted
  actors load (caOut's waypoint bases load their model near the start), but none has
  been seen on screen yet; Map2's walls stand in one far tile (x05_y07).

## PS4 pack


The PS4 release (Reaper of Souls - Ultimate Evil Edition, CUSA00242) ships larger copies of
many textures, sharper cutscenes and fonts with glyph sets for 1080 and 2160 lines. `tools/ps4/ps4pack.py` takes them from your own copy of
it and writes them where the Loose Files mod reads them, so a build with
`-DD3_MOD_LOOSE_FILES=1` uses them in place of the Switch's. Choose any of the four parts:

| Part | What | Size |
|---|---|---|
| `--textures` | The 17,517 textures the PS4 has larger, most at twice the width and height (1024x1024 where the Switch has 512x512) | 3.4 GB |
| `--video` | The cutscenes' picture at 1920x1080, in the 82 films where the Switch's is 1280x720 or 1280x544 | 5.6 GB (one language) |
| `--sound` | The cutscenes' 5.1 sound, in the 24 films where the Switch's is stereo | the films' sound |
| `--fonts` | The PS4's glyph sets for 1080 and 2160 lines, added to the game's five fonts (English, Spanish and French) | 154 MB |

```bash
python3 tools/ps4/ps4pack.py --ps4 /path/to/PS4 --textures --video --sound --fonts
```

`--ps4` is your PS4 copy: a folder holding the base game's and the update's folders side by
side (`/path/to/PS4/base_game` and `/path/to/PS4/update`, each with its `CPKs/`), or one game
folder. The base game's archives are read first, then the update's replacements in its
`CPKs/` and its patches in `Update/CPKs/` (`Patch2_6_0` to `Patch2_7_7`, and the language's)
in version order, so with update 1.47 the pack is made from game 2.7.7, the Switch's version.
For two folders in different places, give `--ps4` twice, base game first. The counts here are
from the base game with update 1.47; the base game alone has fewer. The pack goes to `save/2.7.7/loose`, the Loose Files mod's folder;
`--out` names another (the one in `D3_SNO_DIR`, if you set it). `--locale` picks the
cutscenes' language (`enUS`, `esMX` or `frFR`). Run it again with other parts to change
your choice: the files of parts left out are deleted. `--remove` deletes everything the
pack wrote. It lists its files in `ps4pack.txt` in that folder and never touches the
others (the 1.0 arenas', say). Taking one part of a film without the other needs
`ffmpeg`; nothing else does. Nothing from either game goes into this repository.

The mods page has it under Display as "PS4 pack": tick the parts, give the PS4 folder
(or put your copy in `game/ps4`) and build. The same as CMake options:
`-DD3_PS4_PACK=Textures,Video,Sound,Fonts` (any of the four) and `-DD3_PS4_DIR=/path/to/PS4`.
The build then runs the tool into its save folder's `loose/` whenever the choice changes,
turns the Loose Files mod on, and removes the pack when `D3_PS4_PACK` is set back to empty.
The tool needs Python's numpy (`python3 -m pip install -r requirements.txt`).

What the PS4 data holds, and what the pack leaves out:

- Textures: the PS4's have the same definitions as the Switch's, with a bare mip chain in
  place of the Switch's NVN package, each level in 8x8-block tiles (Morton order inside).
  The pack keeps the Switch's definition and writes the PS4's levels as an NVN package. The
  Switch's usually have one level fewer and match the PS4's below it (a mean colour
  difference of about 1/255). Each texture's 64-pixel level is compared with the Switch's
  first, and the 144 that differ are left out (baked lighting masks, mostly). Uncompressed
  textures (B,G,R,A on the PS4, in 8x8-pixel tiles) are converted too. Cube maps are left
  out (19 small lighting maps: only the first face of a PS4 cube map is a plain image), and
  one 8-bit texture whose picture differs (178 in all).
- Fonts: each font holds sets of ready-made glyphs, one per display height. The Switch's
  are for 720 and 900 lines, so the render-size mod (`D3_MOD_RENDER_SIZE`) makes the game
  use the 900-line set at any height. The PS4's are for 1080 and 2160 lines. The pack keeps
  the Switch's sets and adds the PS4's (their atlases untiled as the textures are, their
  point sizes merged in size order), and with the Fonts part chosen the build lets the game
  pick the set for its height. The fonts' localized copies share one SNO number, so the
  pack writes one per language as `Font/<locale>/<sno>.fnt`, which the Loose Files mod
  takes before `Font/<sno>.fnt`; other languages keep the Switch's fonts. The PS4's sets
  lack the Polish, Cyrillic and Japanese characters the Switch's base fonts carry, so a
  name in those letters shows them only at 900 lines and below.
- Cutscenes: both use Theora video with Vorbis sound. The PS4 has none for the
  Necromancer or the Diablo 1 event in the base game; update 1.47 adds them, so every
  Switch film has a PS4 copy. 15 are no better (the same size on both). Acts II to IV's
  first interstitials have two more sound tracks on the Switch, which no hero hears; the
  pack keeps them.
- Not in the pack: models (the same polygon counts in a sample of 146), sound effects (the
  PS4's are ATRAC9 at about half the Switch's bit rate), music (the same files), and the
  PS4's Spanish and French text and voices.

Seen in the game (macOS, 2560x1440): the larger textures load and draw (wood, plants and
ground are sharper; the difference is clearest close up with the free camera), the HUD and
the controller-button pictures are unchanged, and the Act I cinematic plays at 1080p from
the pack. With the Fonts part at 2560x1440 the title screen's text is drawn from the PS4's
1080-line set (cleanly; about as sharp as the 900-line set at that size). Not checked: text at
2160 lines, the uncompressed textures in the game, frame rate and memory with the larger textures, the Windows build,
and the sound of the remuxed films (they decode cleanly and one plays in the game).
