// The settings' rows of the Options menu (options_page.inc): its Mods pages, and the rows
// added to the game's own Video and Multiplayer pages; and how a row's command is read.
//
// A row is a label, a command and a description (shown below the Options list while the row
// is chosen). Its command names a setting (src/compat/d3_mod_settings.h):
//   "set <name> <value>|<value>|..."  one of the values; a value may carry a label after "="
//                                     ("-1=60 (console)")
//   "on <name>"                       a setting on (1) or off (0)
//   "item <name> <item>"              one item of a comma-separated list
// The command word may end in "*" for a setting that takes effect at the next start and "!"
// for one whose items are saved with heroes (turning it off asks for a second press).
// The setting names are also RecompLauncher's setting ids: keep them as they are.
#pragma once

#include <stdio.h>
#include <string.h>
#include <strings.h>

namespace D3ModRows {

// A settings command, split up: its kind ("set", "on" or "item"), flags, setting and argument.
struct D3ModRow
{
    char szKind[8];
    bool bRestart, bSaved;
    char szName[48];
    const char * szArg;
};

static inline bool sParseRow(LPCSTR szCommand, D3ModRow & tRow)
{
    memset(&tRow, 0, sizeof tRow);
    int n = 0;
    while (szCommand[n] && szCommand[n] != ' ' && szCommand[n] != '*' && szCommand[n] != '!' && n < 7)
    {
        tRow.szKind[n] = szCommand[n];
        n++;
    }
    if (strcmp(tRow.szKind, "set") != 0 && strcmp(tRow.szKind, "on") != 0 && strcmp(tRow.szKind, "item") != 0 &&
        strcmp(tRow.szKind, "page") != 0)
    {
        return false;
    }
    for (; szCommand[n] == '*' || szCommand[n] == '!'; n++)
    {
        (szCommand[n] == '*' ? tRow.bRestart : tRow.bSaved) = true;
    }
    while (szCommand[n] == ' ')
    {
        n++;
    }
    int i = 0;
    while (szCommand[n] && szCommand[n] != ' ' && i < (int)sizeof(tRow.szName) - 1)
    {
        tRow.szName[i++] = szCommand[n++];
    }
    tRow.szArg = szCommand[n] == ' ' ? szCommand + n + 1 : szCommand + n;
    return true;
}

// The <nIndex>th value of a set row ("value=label|..."), into szValue and szLabel; false past the end.
static inline bool sSetValue(const char * szArg, int nIndex, char * szValue, char * szLabel, size_t nSize)
{
    for (int i = 0; ; i++)
    {
        const char * szEnd = strchr(szArg, '|');
        size_t nLen = szEnd ? (size_t)(szEnd - szArg) : strlen(szArg);
        if (i == nIndex)
        {
            const char * szEq = (const char *)memchr(szArg, '=', nLen);
            size_t nValue = szEq ? (size_t)(szEq - szArg) : nLen;
            snprintf(szValue, nSize, "%.*s", (int)nValue, szArg);
            if (szEq)
            {
                snprintf(szLabel, nSize, "%.*s", (int)(nLen - nValue - 1), szEq + 1);
            }
            else
            {
                snprintf(szLabel, nSize, "%.*s", (int)nValue, szArg);
            }
            return true;
        }
        if (!szEnd)
        {
            return false;
        }
        szArg = szEnd + 1;
    }
}

// Which of a set row's values the setting has (unset, "-" and "0" count as the same), or 0.
// An unset setting whose row offers "-1" has that: -1 is how a row names the game's own
// value (fps_cap's 60).
static inline int sSetIndex(const D3ModRow & tRow, const char * szCurrent)
{
    char szValue[64], szLabel[64];
    if (!*szCurrent)
    {
        for (int i = 0; sSetValue(tRow.szArg, i, szValue, szLabel, sizeof szValue); i++)
        {
            if (strcmp(szValue, "-1") == 0)
            {
                return i;
            }
        }
    }
    for (int i = 0; sSetValue(tRow.szArg, i, szValue, szLabel, sizeof szValue); i++)
    {
        const bool bEmpty = !*szCurrent || strcmp(szCurrent, "-") == 0 || strcmp(szCurrent, "0") == 0;
        const bool bValueEmpty = !*szValue || strcmp(szValue, "-") == 0 || strcmp(szValue, "0") == 0;
        if (strcasecmp(szValue, szCurrent) == 0 || (bEmpty && bValueEmpty))
        {
            return i;
        }
    }
    return 0;
}

}  // namespace D3ModRows

// The theme setting's items are season themes (src/mods/theme.cpp): the setting may also be a
// season number or "Season", which stand for their themes' buffs, so its rows ask the theme
// code what is on and change it through it. Weak: the platform layer includes this file too
// (the overlay menu), also in builds without the game, where theme rows act as plain lists.
__attribute__((weak)) bool D3ModThemeHas(const char * szKeys);
__attribute__((weak)) void D3ModThemeSet(const char * szKeys, bool bOn);

namespace D3ModRows {

static inline bool sIsThemeRow(const D3ModRow & tRow)
{
    return strcmp(tRow.szKind, "item") == 0 && strcmp(tRow.szName, "theme") == 0 && D3ModThemeHas && D3ModThemeSet;
}

// Turns an item row's item on or off.
static inline void sSetItem(const D3ModRow & tRow, bool bOn)
{
    if (sIsThemeRow(tRow))
    {
        D3ModThemeSet(tRow.szArg, bOn);
        return;
    }
    d3_mod_set_item(tRow.szName, tRow.szArg, bOn);
}

static inline bool sRowOn(const D3ModRow & tRow, bool bStart)
{
    if (sIsThemeRow(tRow))
    {
        return D3ModThemeHas(tRow.szArg);
    }
    if (strcmp(tRow.szKind, "item") == 0)
    {
        return (bStart ? d3_mod_start_has(tRow.szName, tRow.szArg) : d3_mod_has(tRow.szName, tRow.szArg)) != 0;
    }
    return (bStart ? d3_mod_start_on(tRow.szName) : d3_mod_on(tRow.szName)) != 0;
}

// Video: rows added to the end of the game's own Options > Video page (issue #53), after its
// brightness and subtitles, as a PC version's display settings would be.
static const char * const kD3ModVideoRows[][3] = {
    {"Windowed", "on windowed",
     "Plays in a window you can resize instead of full screen. F11 (Cmd+F on a Mac) switches too."},
    {"Render size", "set* render_size 1600x900=1600x900 (16:9)|1920x1080=1920x1080 (16:9)|2560x1440=2560x1440 (16:9)|"
     "3840x2160=3840x2160 (16:9)|1920x1200=1920x1200 (16:10)|2560x1600=2560x1600 (16:10)|2560x1080=2560x1080 (21:9)|"
     "3440x1440=3440x1440 (21:9)|3840x1080=3840x1080 (32:9)|5120x1440=5120x1440 (32:9)",
     "Size and shape drawn. Match your screen's shape for a wider view. Bigger is slower."},
    {"Frame cap", "set fps_cap 30|40|45|-1=60 (console)|75|90|120|144|165|240|0=none",
     "Most frames a second. None goes as fast as your PC can (up to 360). Game speed stays the same."},
    {"Dynamic resolution", "on dynamic_res",
     "Draws the world smaller in busy fights to keep the frame rate, as on the Switch. HUD stays sharp."},
    {"Lowest dynamic size", "set dynamic_res_min 50=50%|60=60%|-1=70% (Switch)|85=85%",
     "How small dynamic resolution may draw the world. Lower keeps the frame rate up but blurs more."},
    {"Vsync", "on vsync",
     "Shows each frame in step with the display so the picture doesn't tear."},
    {"Frame counter", "on fps",
     "Shows frames a second and frame time in the top-left corner."},
    {"Frame pacing log", "on frame_log",
     "Writes frame times and stutters to d3.log. Turn on to report stutter, then attach the log."},
    {"Anisotropic filtering", "item* graphics Anisotropic",
     "Keeps slanted surfaces such as the ground sharp into the distance."},
    {"Sharper textures", "item* graphics TextureDetail",
     "Uses more detailed textures, so ground and walls blur less."},
    {"Shadow detail", "set* shadow_size 1024=1024 (console)|-1=2048|4096",
     "Sharper shadow edges at higher sizes. 4096 uses about 300 MB more graphics memory."},
    {"Reflections", "item* graphics Reflections",
     "Turns on the game's reflections, which consoles leave off."},
    {"Sharpen", "item graphics Sharpen",
     "A light sharpening pass over the picture. Menus and text are left alone."},
    {"MetalFX upscaling", "on filter_upscale",
     "Scales the picture up to the window with Apple's MetalFX."},
    {"FSR 1 upscaling", "on fsr",
     "AMD FSR 1 scales the picture up to the window, sharper than a plain stretch."},
    {"Temporal upscaling", "set fsr3 0=off|1=quality|2=balanced|3=performance|4=native",
     "Experimental. Draws the world smaller and rebuilds it from several frames: AMD FSR 3, or MetalFX on a Mac. Moving things may smear."},
    {"Sharpening", "set sharpen 0=off|0.25|0.5|0.75|1",
     "AMD's RCAS sharpening on the whole picture. Goes well with FSR 1."},
    {"FXAA", "on fxaa",
     "The game's own edge smoothing. Off is sharper, with jagged edges."},
    {"MSAA", "set msaa 1=off|2=2x|4=4x",
     "Smooths the edges of the world's shapes with more samples a pixel. 4x is slowest."},
    {"Ambient occlusion", "set filter_ao 0=off|0.5|1",
     "Soft shading where surfaces meet, worked out from the depth of the picture."},
    {"Button prompts", "set* controller_icons Auto|Switch|Xbox|PlayStation",
     "Which controller's buttons are shown. Auto follows your controller; most PC pads, such as 8BitDo's, count as Xbox."},
    {"Text size", "set* text_size 0=normal|2=larger",
     "Draws menu and HUD text bigger. A few labels, such as Equipped in the inventory, get clipped."},
    {"Full effects in co-op", "item qol CoopEffects",
     "Keeps every spell effect with 2 to 4 players on one screen; the game cuts some."},
};

// Multiplayer: rows added to the end of the game's own Options > Multiplayer page.
static const char * const kD3ModMultiplayerRows[][3] = {
    {"LAN play", "on* lan",
     "Play with copies on your network or VPN: Network Settings > Local Communication."},
    {"Local co-op saves", "set coop_saves own=each pad its own|guest=guests",
     "Own: each controller plays its own heroes. Guests: players 2-4 aren't kept."},
};

// Looks: the Options menu's "Mods: Looks", effects drawn over the finished 3D picture.
static const char * const kD3ModLooksRows[][3] = {
    {"Look", "set filter_look none|vivid|gritty|noir|sepia|warm|cold|bleach",
     "A colour grade over the 3D picture. The HUD and menus keep their colours."},
    {"Look strength", "set filter_strength 1|0.75|0.5|0.25",
     "How much of the look is mixed in: 1 is all of it."},
    {"Vignette", "set filter_vignette 0=off|0.5|1",
     "Darkens the corners of the picture."},
    {"Film grain", "set filter_grain 0=off|0.5|1",
     "Adds moving film grain."},
    {"Colour fringing", "set filter_fringe 0=off|0.5|1",
     "Splits the colours slightly towards the edges, like an old lens."},
    {"Scanlines", "set filter_crt 0=off|0.5|1",
     "Dark lines across the picture, like an old CRT television."},
    {"Pixel art", "set filter_pixel 0=off|2|4|8",
     "Draws the world in big square pixels of this size."},
    {"Tilt-shift", "set filter_tiltshift 0=off|0.5|1",
     "Blurs the top and bottom of the picture, so the world looks like a miniature model."},
    {"Fog", "set filter_fog 0=off|0.5|1",
     "A haze that thickens with distance."},
    {"Outlines", "set filter_outline 0=off|0.5|1",
     "Dark lines round shapes, for a cel-shaded look."},
    {"Darkening of Tristram look", "on filter_retro",
     "Every area in the anniversary dungeon's Diablo 1 look."},
};

// The classes' own mods: the Options menu's "Mods: Classes" lists the classes that have some,
// and each opens a page of its rows.
static const char * const kD3ModCrusaderRows[][3] = {
    {"Whimsyshire Steed Charge", "on* whimsy_steed",
     "Steed Charge's horse in Whimsyshire's rainbow."},
};

// Accessibility: the Options menu's "Mods: Accessibility", for players who need the game to
// look or play differently (issue #133).
static const char * const kD3ModAccessibilityRows[][3] = {
    {"No hit flash", "item qol NoHitFlash",
     "Monsters don't flash bright when hit, for players sensitive to flashing light."},
    {"Colour-blind filter", "set filter_colorblind none=Off|protanopia=Protanopia|deuteranopia=Deuteranopia|tritanopia=Tritanopia|sim_protanopia=Sim Protan|sim_deuteranopia=Sim Deutan|sim_tritanopia=Sim Tritan",
     "The PC game's colour-blind correction. Sim modes show what a colour-blind player sees. The HUD keeps its colours."},
};

// User Interface: the Options menu's "Mods: User Interface" > "Buff Countdown" submenu.
static const char * const kD3ModBuffRows[][3] = {
    {"Enable", "on buff_countdown", "Show remaining seconds above buff icons."},
    {"Countdown Color", "set buff_countdown_color white=White|gold=Gold", "Color of the countdown text."},
    {"All Timers Inside Icons", "on buff_countdown_inside", "Center every number inside its buff icon."},
};

// User Interface: the Options menu's "Mods: User Interface" > "Status" submenu.
static const char * const kD3ModStatusRows[][3] = {
    {"Enable", "on pcf_corner_info", "Show location, difficulty and level in the top right."},
    {"Show Time", "on pcf_corner_show_time", "Include the clock on the status line."},
    {"Time Format", "set pcf_corner_time_format 24h=24h|12h=12h", "24-hour (18:07) or 12-hour (6:07 PM)."},
};

// User Interface: the Options menu's "Mods: User Interface" > "Item Labels" submenu.
static const char * const kD3ModItemLabelRows[][3] = {
    {"Enable", "on item_labels", "Show item names on the ground."},
    {"Item Label Options", "page Item", "Choose which item labels are shown."},
};

// User Interface: the Options menu's "Mods: User Interface" > "Item Labels" > "Item Label Options" submenu.
static const char * const kD3ModItemFilterRows[][3] = {
    {"Show Gold", "on item_filter_gold", "Gold piles with their amount."},
    {"Show Crafting Materials", "on item_filter_crafting", "Crafting materials."},
    {"Show Gems", "on item_filter_gems", "Gems and jewels."},
    {"Show Special Items", "on item_filter_special", "Special items like Wirt's Leg and Griswold's Edge."},
    {"Show Inferior Items", "on item_filter_inferior", "Inferior quality items."},
    {"Show Normal Items", "on item_filter_normal", "Normal and Superior items."},
    {"Show Magic Items", "on item_filter_magic", "Magic quality items."},
    {"Show Rare Items", "on item_filter_rare", "Rare quality items."},
    {"Show Legendary Items", "on item_filter_legendary", "Legendary items."},
    {"Show Set Items", "on item_filter_set", "Set items."},
};

// User Interface: the Options menu's "Mods: User Interface", with three rows that open sub-pages.
static const char * const kD3ModHudRows[][3] = {
    {"Buff Countdown", "page Buff", "Buff countdown settings."},
    {"Status", "page Status", "Status display settings."},
    {"Item Labels", "page Item Labels", "Show item names on the ground instead of icons."},
    {"Xbox Controller Buttons", "on xbox_art", "Plain Xbox button letters on the skill bar and Skills menu."},
    {"PC Fonts", "on pc_fonts", "PC-style fonts for enemy names, damage and pickup text. (WIP)"},
    {"Anointed Item Level", "on anointed_item_level", "Show the real required level under Anointed."},
    {"Compact Inventory", "on compact_inventory", "Show five rows in the inventory instead of four."},
    {"Menu Wrap", "on menu_wrap", "Up on the first entry of a menu goes to the last, and down on the last to the first."},
};

// Gameplay.
static const char * const kD3ModGameplayRows[][3] = {
    {"Run speed", "set run_speed 1|1.5|2|3",
     "Heroes walk and run at this multiple of the game's speed."},
    {"Experience", "set xp_multiplier 1=normal|2=x2|5=x5|10=x10|100=x100",
     "Multiplies all experience, so levels and paragon levels come faster."},
    {"One-hit kills", "on one_hit_kill",
     "Any hit from your side kills a monster. Bosses still change phase in order."},
    {"Unlimited resource", "on unlimited_resource",
     "Skills cost no Mana, Fury, Spirit, Hatred, Discipline, Wrath, Arcane Power or Essence."},
    {"Hero takes no damage", "on no_damage",
     "God mode: monsters still attack, but heroes' life never drops."},
    {"No cooldown", "on no_cooldown",
     "Skills never go on cooldown, and skills with charges get them back at once."},
    {"No paragon reset", "on no_paragon_reset",
     "Paragon points over a stat's cap are kept instead of the whole category being reset."},
    {"Huge pickup radius", "on huge_pickup_radius",
     "Gold, globes and other things you walk over are picked up from anywhere in the area."},
    {"Cheat codes", "set cheat_codes -1=on|0=off",
     "Switch cheat codes from cheats/codes.txt or cheats/codes/ in the save folder. See codes-status.txt."},
    {"Camera distance", "set camera_distance 1|1.25|1.5|2",
     "Moves the camera further from the hero, to see more."},
    {"Chase camera on F4", "on chase_camera",
     "F4 switches to a camera behind and above the hero, and back."},
    {"Mouse", "on mouse",
     "The pointer picks menu entries; left button walks, right button uses the primary skill. Mods: Keyboard and mouse changes the buttons."},
    {"Stick dead zone", "set stick_dead 0=off|0.05=5%|0.1=10%|0.15=15%|0.2=20%|0.3=30%",
     "How far a stick must move before it counts. Raise it if your hero drifts."},
    {"Stick sensitivity", "set stick_sens 1=normal|1.25|1.5|2|0.75|0.5",
     "Above 1 the sticks reach full speed sooner, below 1 later."},
    {"Hold to repeat dashes", "item qol HoldRepeat",
     "Holding Dashing Strike, Leap and other dash skills keeps dashing full distance. A tap fires on release."},
    {"Instant Town Portal", "item qol InstantPortal",
     "Town Portal opens at once, without its 3-second channel."},
    {"Instant identify", "item qol InstantIdentify",
     "Identifying items and reading the Book of Cain take no time."},
    {"Instant crafting", "item qol InstantCraft",
     "The blacksmith, the Mystic and Kanai's Cube skip their waits."},
    {"Instant gem upgrades", "item qol InstantGemUpgrade",
     "Each legendary gem upgrade at Urshi finishes at once, without the animation or Continue."},
    {"Rift closing time", "set rift_close 0=30 s (the game's)|10=10 s|5=5 s|2=2 s",
     "How long a Nephalem Rift stays open after Orek closes it. Applies from the next game."},
    {"Free Kanai's Cube recipes", "item qol FreeCube",
     "Cube recipes keep their materials and gold."},
    {"Gem upgrades always succeed", "item qol GemUpgrade",
     "Legendary gem upgrades at Urshi never fail."},
    {"Gem upgrades go to rank 150", "item qol GemMax",
     "One upgrade takes a legendary gem straight to rank 150."},
    {"Any gem in any socket", "item qol AnySocket",
     "Any gem fits any socket, legendary gems included."},
    {"Any armour slot", "item qol AnySlot",
     "Armour and jewellery fit any armour or jewellery slot."},
    {"Two of a unique item", "item qol NoUniqueEquip",
     "Wear two of a unique-equipped legendary, such as a ring."},
    {"Pick up legendaries", "item qol AutoPickup",
     "Walking over a legendary or set item picks it up, like gold."},
    {"Pick up everything", "item qol AutoPickupAll",
     "Walking over any item picks it up, like gold. Items you drop stay on the ground."},
    {"No achievement banners", "item qol NoAchievementPopups",
     "Hides achievement banners. Achievements are still earned."},
    {"Quiet start", "item qol QuietStart",
     "No banners for the achievements a game's first minute catches up on. Later ones still show."},
    {"No autosave notice", "item qol NoAutosaveNotice",
     "Skips the start-up screen about autosaving."},
    {"No target health bar", "item qol NoTargetBar",
     "Hides the bar at the top with the targeted enemy's name and health."},
    {"Target marker", "set target_marker outline|marker=arrow above it|both=outline and arrow|none",
     "How the targeted enemy is shown. Outline is the game's; the arrow is local co-op's."},
    {"No HUD", "item qol NoHUD",
     "Hides the HUD while playing: globe, skills, party, map, quests. Menus still show."},
    {"Ancient items", "set ancients -=the game's|NoPrimals=no primals|None=none|Ancient=all ancient|Primal=all primal",
     "How level 70 legendary and set items roll ancient."},
    {"World drops roll at level", "set item_level 0=the area's|60|65|70",
     "World drops roll as if the area were this level."},
    {"Torment items on any difficulty", "item loot NoTormentGate",
     "Items marked Torment-only drop on every difficulty."},
    {"No drop restrictions", "item loot NoRestrictions",
     "Items kept for later acts, rifts, hardcore or seasons drop anywhere."},
    {"Kadala sells legendaries", "item loot KadalaLegendaries",
     "Every Kadala purchase is a legendary or set item."},
    {"Challenge rifts", "set challenge -=off|rotate",
     "Challenge Rifts offline, from files you saved in rift_data. Rotate takes turns."},
    {"PlayStation exclusives", "on exclusives",
     "The Last of Us rift monsters and the Guise of the Colossi transmog."},
    {"Other editions' cosmetics", "on edition_cosmetics",
     "Switch wings, Cucco, Triforce frame, Ganondorf transmog; PS3 wings."},
    {"Console bonus items", "on bonus_items",
     "The consoles' pre-order, promo and collector's rewards, and 3 more hero slots."},
    {"amiibo", "set amiibo -=off|any=any figure|goblin=Loot Goblin",
     "Switch data: a pretend amiibo reader, and a Legendary Portal Device for heroes without one. A scan reads this figure."},
    {"Adventure Mode from the start", "on adventure_mode",
     "Every hero can pick Adventure Mode without finishing the story first."},
    {"Any class equips any item", "on any_class_gear",
     "Heroes and followers can wear other classes' weapons and gear. Some swings look odd."},
    {"Unlock all cosmetics", "on all_cosmetics",
     "Every wing, pet, portrait frame and pennant in the game. Kept if turned off."},
    {"Unlock all transmog", "on all_transmog",
     "Every transmog appearance at the Mystic. Kept if turned off."},
    {"Bigger stash", "set stash_tabs 0=the game's|5=5 tabs, free|13=13 tabs",
     "Opens the stash's tabs without buying them; 13 is the PC's size. Kept if turned off."},
    {"Nephalem Glory always on", "on glory",
     "Keeps the Nephalem Glory bonus on heroes without picking up its globes."},
    {"All followers at once", "on all_followers",
     "The Templar, Scoundrel and Enchantress fight beside you together. Triggers switch them on the follower screen."},
    {"PvP matches and Griffyth", "on pvp",
     "1.0's PvP announcer and rewards, and Griffyth, its merchant, in New Tristram."},
    {"Deckard Cain's gems", "on*! vendor",
     "Cain sells custom legendary gems."},
    {"Kanai's Cube corruption", "on*! corrupt",
     "Cube recipe: a legendary gains a boss skill."},
    {"Developer keys F5 to F7 and F9", "on dev_tools",
     "F5 front camera, F6 target names, F7 stick, F9 free camera."},
};

// World and events.
static const char * const kD3ModWorldRows[][3] = {
    {"Player hideout", "on* hideout",
     "A place of your own with the town's services, on every act's waypoint map."},
    {"Hideout is home", "on hideout_home",
     "Town portals lead to your hideout instead of the town."},
    {"Season", "set* season 0=off|14|15|16|17|18|19|20|21|22|23|24|25|26|27|28|29|30|31|32|33|34|35|36|37",
     "This season offline: Season Journey and seasonal heroes."},
    {"New season every", "set* season_rotate 0=off|15=15 days|30=30 days|60=60 days|90=90 days",
     "A new season starts by itself, with the next theme."},
    {"World boss", "item events WorldBoss",
     "Now and then a rift guardian waits nearby, marked on the minimap."},
    {"World boss every", "set world_boss_minutes 10=10 minutes|15=15 minutes|30=30 minutes|5=5 minutes",
     "How often a world boss comes, out of town and rifts."},
    {"Double blood shards", "item events DoubleBloodShards",
     "Twice the blood shards, as the servers' event gave."},
    {"Double rift keystones", "item events DoubleRiftKeystones",
     "Twice the Greater Rift keystones, as the servers' event gave."},
    {"Secret areas", "item events SecretAreas",
     "Opens Development Hell and the Quality Well in adventure mode."},
    {"Anniversary event", "item* events Anniversary",
     "Opens the Darkening of Tristram all year."},
    {"Cow level", "item* events CowLevel",
     "The game's not-a-cow-level easter egg."},
    {"Mystic in story order", "item qol MysticStoryOrder",
     "In the story the Mystic waits for Act V, where you rescue her. Adventure mode is unchanged."},
    // Season themes (issue 99): each on or off on its own, so several stack. They change at
    // once, also in a game. The numbers are the seasons that had the theme.
    {"Theme: double goblins (14)", "item theme DoubleGoblins",
     "Season themes stack: turn on as many as you like. Twice the treasure goblins."},
    {"Theme: double bounty caches (15)", "item theme DoubleBountyBags",
     "Twice the Horadric Cache bags from bounties."},
    {"Theme: Royal Grandeur (16)", "item theme RoyalGrandeur",
     "Every hero wears Royal Grandeur's set bonus: sets need one item fewer."},
    {"Theme: Legacy of Nightmares (17)", "item theme LegacyOfNightmares",
     "Every hero gets the Legacy of Nightmares set's power."},
    {"Theme: Triune's Will (18)", "item theme TriunesWill",
     "Triune's Will circles (damage, cooldown, resource) appear in rifts."},
    {"Theme: Pandemonium (19, 35)", "item theme Pandemonium",
     "Angels and demons of the Eternal Conflict appear in rifts."},
    {"Theme: Kanai's powers (20, 31, 37)", "item theme KanaiPowers",
     "Any legendary power fits any of Kanai's Cube slots."},
    {"Theme: Trials of the Tempests (21)", "item theme TrialsOfTempests",
     "Elemental bonuses cycle through the elements, as in season 21."},
    {"Theme: shadow clones (22, 33)", "item theme ShadowClones,FourthKanaisCubeSlot",
     "Shadow clones fight beside you, and Kanai's Cube gets a fourth slot."},
    {"Theme: ethereal items (24, 32)", "item theme EtherealItems",
     "Ethereal weapons can drop."},
    {"Theme: soul shards (25, 30, 36)", "item theme SoulShards",
     "The Prime Evils' soul shards can drop."},
    {"Theme: swarm rifts (26)", "item theme SwarmRifts",
     "Kanai's Cube can open swarm rifts."},
    {"Theme: sanctified items (27, 34)", "item theme SanctifiedItems",
     "Sanctified legendaries, with an extra angelic power, become available."},
    {"Theme: Altar of Rites (28)", "item theme DarkAlchemy",
     "The Altar of Rites. With any theme on it comes on too, as in 2.7.7."},
    {"Theme: nesting portals (29)", "item theme NestingPortals",
     "Visions of Enmity portals. With any theme on they come on too, as in 2.7.7."},
};

// Whether a row's setting does anything with this renderer, which says what it draws
// (d3_renderer_filters): 1 the picture filters (looks, ambient occlusion; both renderers),
// 2 MetalFX and Sharpen (src/gfx/metal/nvn_metal.mm), 4 FSR 1, RCAS sharpening and MSAA
// (src/gfx/vulkan/nvn_vulkan.cpp), 8 temporal upscaling (the fsr3 setting: FSR 3 on Vulkan,
// MetalFX's temporal scaler on Metal), 16 the GPU's frame time for dynamic resolution (both),
// 32 MSAA (Metal). Headless builds draw none of them.
extern "C" __attribute__((weak)) int d3_renderer_filters(void);

// The hideout is built in only with the Loose Files mod (src/mods/hideout.cpp).
extern "C" __attribute__((weak)) int d3_mod_hideout_built(void);

static inline bool sRowShown(const char * szCommand)
{
    const int nDrawn = d3_renderer_filters ? d3_renderer_filters() : 0;
    D3ModRow tRow;
    if (!sParseRow(szCommand, tRow))
    {
        return true;
    }
    if (strcmp(tRow.szName, "windowed") == 0)
    {
#if defined(D3_IOS) || defined(__ANDROID__)
        return false;   // the whole screen, always
#else
        return true;
#endif
    }
    if (strncmp(tRow.szName, "hideout", 7) == 0)
    {
        return d3_mod_hideout_built != nullptr;
    }
    if (strcmp(tRow.szName, "graphics") == 0)
    {
        return strcmp(tRow.szArg, "Sharpen") != 0 || (nDrawn & 2);
    }
    if (strcmp(tRow.szName, "filter_upscale") == 0)
    {
        return (nDrawn & 2) != 0;
    }
    if (strcmp(tRow.szName, "fsr") == 0 || strcmp(tRow.szName, "sharpen") == 0)
    {
        return (nDrawn & 4) != 0;
    }
    if (strcmp(tRow.szName, "msaa") == 0)
    {
        return (nDrawn & (4 | 32)) != 0;
    }
    if (strcmp(tRow.szName, "fsr3") == 0)
    {
        return (nDrawn & 8) != 0;
    }
    if (strncmp(tRow.szName, "dynamic_res", 11) == 0)
    {
        return (nDrawn & 16) != 0;
    }
    return strncmp(tRow.szName, "filter_", 7) != 0 || strcmp(tRow.szName, "filter_retro") == 0 || (nDrawn & 1);
}

}  // namespace D3ModRows
