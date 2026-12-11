// The Cheats mod: level the hero, add paragon levels and give items, for testing. The
// decomp's SGame.cpp is patched to call D3ModCheatsUpdate() once per server update, right
// after the game's own Lua scripts run, so everything here happens on the server's thread
// through the same functions quest scripts use (ExperienceGrantDirectly, ItemGiveToPlayer).
//
// Requests come from three places:
//   F1 / F2 / F3 in the game window level to the cap / add 100 paragon levels / add 10
//                                   million gold, with the cheats setting on (D3_MOD_CHEATS)
//   the Mods menu's Cheats page     (src/mods/designer_menu.inc, D3ModCheatsQueue)
//   <save>/cheats/commands.txt      for scripts and tests, one per line:
//       level <n>          raise the hero to level n (at most the level cap)
//       paragon <n>        add n paragon levels (needs the level cap)
//       item <name> [n]    give n (default 1) of the item with that GameBalance name
//       gold <n>           add n gold
//       cache <act> [n]    give n (default 1) Horadric Caches for act 1-5 at the game's
//                          difficulty
//       cube               unlock Kanai's Cube (saved with the account, like picking it
//                          up in the Ruins of Sescheron)
//       brawl              go where the brawler in New Tristram sends heroes: the dueling
//                          world, or with the Loose Files mod one of the 1.0 arenas
//       hideout            go to the Player hideout mod's hideout (src/mods/hideout.cpp)
//       where              print the hero's world spot and the actors within 60 (to the
//                          log), for a hideout layout
//       at <x> <y>         put the hero at a world spot, or the nearest free one
//       spawn <actor> [normal|champion|rare|boss [<dx> <dy> [calm]]]
//                          add a monster (or any actor) near the hero, or <dx>, <dy> along
//                          the world's x and y from it (calm: one that leaves the hero
//                          alone and stays put, for pictures), by its actor's SNO name, e.g.
//                          "spawn X1_LR_Boss_MorluSpellcaster_Ice boss": Rime, the ice
//                          Morlu rift guardian the BlizzCon 2017 rift's encounter names
//       asset spawn|slam|cancel|auto|hold   private Asset Studio actor test
//       effect <group> [every <seconds>]
//                          play an effect group (by its SNO name) on the hero, once or every so
//                          many seconds: a new effect made in the Asset Studio, on its hardpoint
//       effect stop        stop repeating it
//       skill <power> [<slot> [<rune>]]
//                          put a skill on the hero's skill slot 0-5 (default 0) with rune A-E
//                          (default none), as a quest script does (PlayerAssignSkillToSlot): a
//                          new skill made in the Asset Studio, by its Power's SNO name
//       numbers on|off     show or hide floating damage numbers (the game options' Damage
//                          Numbers box), for a skill test's pictures
//       warden <command>                   legacy alias for asset
//       fight <actor> <actor> [distance [at <x> <y>]]
//                          two monsters, on either side of the hero or of world spot x, y
//                          (40 apart unless given), that fight each other and ignore
//                          heroes, e.g. "fight Uber_TerrorDiablo x1_LR_Boss_Butcher 30 at
//                          150 150" (the story bosses wait for their encounter scripts)
//       goto [every <seconds>]
//                          put the hero next to the nearest living monster it has not
//                          been sent to yet, once or every so many seconds (a tour of a
//                          level's monsters, for pictures)
//       goto <what>        likewise, but to a champion, rare or unique ("elite"), or to anything
//                          whose actor's name has <what> in it
//       zone [<name>]      to one of the player's zones (src/mods/hideout.cpp), by its file's name
//                          or its number, or to the first
//       world <name> [start]
//                          to one of the game's worlds
//       census             count the monsters, gizmos and items in the hero's world, in the log
//       weaken             leave the monsters within 60 feet a sliver of life
// The game answers in <save>/cheats/status.json and lists every item, with its in-game
// name, in <save>/cheats/items.json.
#include "X/Common/ActorCommonData.h"
#include "X/Client/Definitions/PreferencesDefinition.h"
#include "X/Common/AnimPlayer.h"
#include "X/Server/Powers/PowerAPI.h"
#include "X/Server/Powers/PowerHelper.h"
#include <cerrno>
#include <cmath>
#include "X/Common/Definitions/GameBalanceDefinition.h"
#include "X/Common/Items.h"
#include "X/Common/Player.h"
#include "X/Common/Crafting/ItemCrafting.h"
#include "X/Common/Crafting/ItemCraftingSwig.h"
#include "X/Common/Game.h"
#include "X/Server/Crafting/SItemCrafting.h"
#include "X/Server/LuaScript/ScriptUtil.h"
#include "X/Server/Actors/Actors.h"
#include "X/Server/Actors/ActorEffect.h"
#include "X/Common/Monsters.h"
#include "X/Common/SNO/SNOFiles.h"
#include "X/Common/GameTemplate.h"
#include "X/Sigma/DataStructures/XVar.h"
#include "X/Common/ActorInventory.h"
#include "X/Common/GlobalSNO.h"
#include "X/Common/Target.h"
#include "X/Common/WorldPlace.h"
#include "X/Sigma/MemoryPools.h"
#include "X/Common/Actors/ActorCollision.h"
#include "X/Common/Attributes/FastAttribute.h"
#include "X/Common/Definitions/SkillKitDefinition.h"
#include "X/Common/Definitions/StringListDefinition.h"
#include "X/Common/Powers/PowersCommon.h"
#include "X/Common/Protobuf/Items.pb.h"
#include "X/Server/Loot/Loot.h"
#include "X/Server/SItems.h"
#include "BlizzardCore/Include/Blizzard/String.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include <set>

AIStateType AIStateGetCurrState(ActorID idActor);  // X/Server/AI/AIStates.cpp
int32 BrainAPIGetNumEnemyTargets(ActorID idActor);  // X/Server/AI/BrainComponents.cpp
int32 ActorGetBrainType(const ActorID idActor);  // X/Server/AI/ActorAI.cpp (ActorBrain is an int32)

BOOL ExperienceGrantDirectly(ActorCommonData & tACDPlayer, const uint64 nExpGranted, const BOOL bNotifyClient,
                             const BOOL bGrantToAllPlayersIfLocal);  // X/Server/Experience.cpp

ActorID GBAddWithEncounterAddStruct(ActorAddStruct & tActorAdd, EncounterAddStruct & tEncounterAdd);   // X/Server/Actors/Actors.cpp
BOOL SPlayerFindGoodSpawnLocation(const WorldPlace & placeStart, WorldPlace & placeResult, float flSearchRadius);  // X/Server/SPlayer.cpp
BOOL ScenesCommonNavMeshNodeFromPlace(const WorldPlace & tPlace, NavMeshHandle * ptNavMeshHandle, const BOOL fCanActivateScenes, const BOOL fProcessInactive);  // X/Common/SceneCommon.cpp

// goto (below).
void ACDsIntersectSphere(const WorldPlace & tPlace, const WorldDistance wdRadius, const ACDID idACDIgnore, XPooledDataIDList & listACDs, uint32 dwSphereTreeFlags);  // X/Common/Actors/ActorCollision.cpp
BOOL ACDWarpToACD(ActorCommonData & tACDToWarp, const ActorCommonData & tACDTarget, const PlayerWarpReason eReason, float flMinWarpRadius);  // X/Server/AI/ActorAI.cpp
BOOL ACDWarpToTarget(ActorCommonData & tACDToWarp, const Target & tWarpTarget, const PlayerWarpReason eReason, float flMinWarpRadius, BOOL bFailOnBadLocation);  // X/Server/AI/ActorAI.cpp

BOOL ItemMeetsOwnerClassRestrictions(const GBID gbidItem, const PlayerClass ePlayerClass, BOOL bCheckLegendaryClassDropWeight);  // X/Common/Items.cpp
BOOL ItemCanExtractLegendaryPower(GBID gbidItem);           // X/Common/Items.cpp
LegendaryPowerSlotType ItemGetLegendaryPowerSlot(GBID gbidItem);  // X/Common/Items.cpp
int32 ItemGetMaxNumberOfSocketsFromGBID(const GBID & gbidItem);    // X/Common/Items.cpp
BOOL ItemIsJewel(GBID gbidItem);                             // X/Common/Items.cpp
CRefString PowerGetRuneName(SNO snoPower, RuneType eRuneType);  // X/Common/Powers/PowersCommon.cpp
ACDID SItemPlayerReplace(ActorCommonData & tACDOldItem, D3::Items::Generator & tNewItemGenerator, Player & tPlayer, BOOL bResocketGems);  // X/Server/SItems.cpp

extern XVarBool s_varGameDisableAreaDamage;     // X/Server/SGame.cpp
extern XVarBool s_varGameDisableDOTAreaDamage;  // X/Server/SGame.cpp

extern "C" const char * d3_save_dir(void);  // src/nn/fs/fs.cpp
extern "C" int d3_hotkeys_take(void);       // src/host/window.cpp
extern "C" void d3_input_in_game(void);     // src/host/window.cpp
void D3ModHideoutUpdate(ActorCommonData & tHero) __attribute__((weak));    // likewise
float D3ModHideoutMargin(SWorldID idSWorld) __attribute__((weak));
bool D3ModHideoutGo(ACDID idACDPlayer) __attribute__((weak));  // src/mods/hideout.cpp, built in with Loose Files
bool D3ModZoneGo(ACDID idACDPlayer, const char * szZone) __attribute__((weak));     // likewise
enum { D3_HOTKEY_LEVEL_MAX = 1 << 0, D3_HOTKEY_PARAGON = 1 << 1, D3_HOTKEY_GOLD = 1 << 2 };

uint32 GameGetServerTime();  // X/Common/GameCommonData.cpp

namespace {

const int kHotkeyParagonLevels = 100;
const int kMaxItemCount = 50;
const long long kHotkeyGold = 10000000;
const long long kMaxGold = 100000000000LL;
const int kMaxCaches = 20;

std::string Folder()
{
    std::string folder = std::string(d3_save_dir()) + "/cheats";
    mkdir(d3_save_dir(), 0755);
    mkdir(folder.c_str(), 0755);
    return folder;
}

std::string Json(const char * text)
{
    std::string out = "\"";
    for (const unsigned char * p = (const unsigned char *)text; *p; p++)
    {
        if (*p == '"' || *p == '\\')
        {
            out += '\\';
            out += (char)*p;
        }
        else if (*p < 0x20)
        {
            char escaped[8];
            snprintf(escaped, sizeof escaped, "\\u%04x", *p);
            out += escaped;
        }
        else
        {
            out += (char)*p;
        }
    }
    return out + "\"";
}

// Written to a temporary file and renamed, so the page never reads half a file.
void WriteFile(const std::string & path, const std::string & text)
{
    std::string temporary = path + ".tmp";
    FILE * file = fopen(temporary.c_str(), "wb");
    if (!file)
    {
        return;
    }
    fwrite(text.data(), 1, text.size(), file);
    fclose(file);
    // On Windows rename() does not replace a file that is there, so that one goes first.
    if (rename(temporary.c_str(), path.c_str()) != 0)
    {
        remove(path.c_str());
        rename(temporary.c_str(), path.c_str());
    }
}

std::vector<std::string> gLog;

void Say(const std::string & line)
{
    fprintf(stderr, "cheats: %s\n", line.c_str());
    gLog.push_back(line);
    if (gLog.size() > 20)
    {
        gLog.erase(gLog.begin());
    }
}

// ItemDefinition::eDisplayedQualityLevel is set on few items; a set item names its set,
// and a legendary has a legendary drop weight or a legendary family.
const char * Rarity(const ItemDefinition & tItem)
{
    if (tItem.gbidSet != GBID_NONE && tItem.gbidSet != INVALID_GBID)
    {
        return "set";
    }
    if (tItem.nLegendaryDropWeight > 0 || (tItem.gbidLegendaryFamily != GBID_NONE && tItem.gbidLegendaryFamily != INVALID_GBID) ||
        tItem.eDisplayedQualityLevel == IQL_LEGENDARY)
    {
        return "legendary";
    }
    return "";
}

void WriteItemList()
{
    GBHandleList listItems(GBGetHandlePool());
    GBEnumerate(GB_ITEMS, listItems);
    struct Row { std::string name, display, type, rarity; bool drops; };
    std::vector<Row> rows;
    for (POS pos = listItems.GetHeadPosition(); pos;)
    {
        const GBHandle & hItem = listItems.GetNext(pos);
        ScopedItemDefinitionLockR pdefItem(hItem.gbid);
        if (pdefItem == NULL)
        {
            continue;
        }
        Row row;
        row.name = GBIDToString(hItem.gbid, GB_ITEMS, FALSE).str();
        row.display = ItemGetDisplayName(hItem.gbid).str();
        row.type = GBIDToString(pdefItem->gbidItemType, (GameBalanceType)1 /* GB_ITEMTYPES */, FALSE).str();
        row.rarity = Rarity(*pdefItem);
        // Old copies of a legendary (from before 2.0) are kept in the data but never drop.
        row.drops = pdefItem->nLegendaryDropWeight > 0;
        rows.push_back(row);
    }
    std::sort(rows.begin(), rows.end(), [](const Row & a, const Row & b) {
        return a.display != b.display ? a.display < b.display : a.name < b.name;
    });
    std::string text = "[\n";
    for (size_t i = 0; i < rows.size(); i++)
    {
        text += "  {\"name\": " + Json(rows[i].name.c_str()) + ", \"display\": " + Json(rows[i].display.c_str()) +
                ", \"type\": " + Json(rows[i].type.c_str()) + ", \"rarity\": " + Json(rows[i].rarity.c_str()) +
                ", \"drops\": " + (rows[i].drops ? "true" : "false") +
                (i + 1 < rows.size() ? "},\n" : "}\n");
    }
    WriteFile(Folder() + "/items.json", text + "]\n");
    Say("listed " + std::to_string(rows.size()) + " items");
}

int Level(ActorCommonData & tACD)
{
    return tACD.AttributesGetInt(FastAttribKey(ATTRIBUTE_LEVEL));
}

int Paragon(ActorCommonData & tACD)
{
    return tACD.AttributesGetInt(FastAttribKey(ATTRIBUTE_ALT_LEVEL));
}

// While one lives, the Experience setting (D3ModExperience) leaves grants alone: the cheats
// grant exactly a level's experience at a time.
int gRawExperience;
struct RawExperience
{
    RawExperience() { gRawExperience++; }
    ~RawExperience() { gRawExperience--; }
};

// One level's worth of experience at a time, through the game's own level-up path, so
// skills, attributes and paragon points come out as if the levels had been earned.
void RaiseLevel(ActorCommonData & tACD, int nTarget)
{
    int nCap = tACD.AttributesGetInt(FastAttribKey(ATTRIBUTE_LEVEL_CAP));
    nTarget = std::min(nTarget, nCap);
    int nStart = Level(tACD);
    RawExperience raw;
    while (Level(tACD) < nTarget && !tACD.ShouldUseAltLevels())
    {
        if (!ExperienceGrantDirectly(tACD, tACD.GetExperienceNext(), Level(tACD) + 1 == nTarget, FALSE))
        {
            break;
        }
    }
    Say("level " + std::to_string(nStart) + " -> " + std::to_string(Level(tACD)));
}

void AddParagon(ActorCommonData & tACD, int nLevels)
{
    if (!tACD.ShouldUseAltLevels())
    {
        Say("paragon levels need the level cap first (F1 or \"level 70\")");
        return;
    }
    int nStart = Paragon(tACD);
    RawExperience raw;
    for (int i = 0; i < nLevels; i++)
    {
        if (!ExperienceGrantDirectly(tACD, tACD.GetAltExperienceNext(), i + 1 == nLevels, FALSE))
        {
            break;
        }
    }
    Say("paragon " + std::to_string(nStart) + " -> " + std::to_string(Paragon(tACD)));
}

void AddGold(ActorCommonData & tACD, long long nGold)
{
    nGold = std::max(0LL, std::min(nGold, kMaxGold));
    tACD.ModifyCurrencyAmount(nGold, CURRENCY_GOLD, GMR_SCRIPT, FALSE);
    Say("gold +" + std::to_string(nGold) + " -> " + std::to_string((long long)tACD.GetCurrencyAmount(CURRENCY_GOLD)));
}

// Greater rifts: count solo greater rift nLevel as cleared by this hero, which opens the
// tiers up to it at the obelisk. When the hero is next saved, the account is marked as
// having cleared a solo greater rift, which is what unlocks Challenge Rifts.
void SetRiftLevel(ActorCommonData & tACD, int nLevel)
{
    nLevel = std::max(1, std::min(nLevel, 150));
    tACD.AttributesSetInt(FastAttribKey(ATTRIBUTE_HIGHEST_SOLO_RIFT_LEVEL), std::max(nLevel, (int)tACD.AttributesGetInt(FastAttribKey(ATTRIBUTE_HIGHEST_SOLO_RIFT_LEVEL))));
    tACD.AttributesSetInt(FastAttribKey(ATTRIBUTE_HIGHEST_HERO_SOLO_RIFT_LEVEL), std::max(nLevel, (int)tACD.AttributesGetInt(FastAttribKey(ATTRIBUTE_HIGHEST_HERO_SOLO_RIFT_LEVEL))));
    tACD.AttributesSetInt(FastAttribKey(ATTRIBUTE_HIGHEST_UNLOCKED_RIFT_LEVEL), std::max(nLevel, (int)tACD.AttributesGetInt(FastAttribKey(ATTRIBUTE_HIGHEST_UNLOCKED_RIFT_LEVEL))));
    Say("greater rift " + std::to_string(nLevel) + " counted as cleared solo (opens Challenge Rifts once saved)");
}

// Horadric Caches are one item per act and difficulty: HoradricCacheA1, A1Hard,
// A1Expert, A1Master, A1Torment (Torment 1) and A1Torment2 to A1Torment13. The data has
// none past Torment 13, so Torment 14-16 get the Torment 13 cache.
std::string CacheName(int nAct, int nHandicap)
{
    static const char * const kNamed[] = {"", "Hard", "Expert", "Master", "Torment"};
    std::string name = "HoradricCacheA" + std::to_string(nAct);
    if (nHandicap < 0)
    {
        nHandicap = 0;
    }
    if (nHandicap <= 4)
    {
        return name + kNamed[nHandicap];
    }
    return name + "Torment" + std::to_string(std::min(nHandicap - 3, 13));
}

void GiveCaches(ACDID idACDPlayer, int nAct, int nCount)
{
    if (nAct < 1 || nAct > 5)
    {
        Say("cache: the act must be 1 to 5");
        return;
    }
    std::string name = CacheName(nAct, GameGetHandicapLevel());
    int nGiven = 0;
    for (int i = 0; i < nCount; i++)
    {
        if (ItemGiveToPlayer(idACDPlayer, name.c_str(), NULL, NULL, NULL, NULL, NULL, NULL) != ACDID_INVALID)
        {
            nGiven++;
        }
    }
    Say("gave " + std::to_string(nGiven) + " x " + name + " (" + ItemGetDisplayName(StringToGBID(name.c_str())).str() + ")");
}

// The cube is the Horadrim crafter: it is unlocked once its crafter level is above 0.
void UnlockCube(Player & tPlayer)
{
    if (GetCraftLevel(CRAFTER_TYPE_HORADRIM, tPlayer) > 0)
    {
        Say("Kanai's Cube is already unlocked");
        return;
    }
    SCrafterUnlock(tPlayer, CRAFTER_TYPE_HORADRIM);
    Say(GetCraftLevel(CRAFTER_TYPE_HORADRIM, tPlayer) > 0 ? "unlocked Kanai's Cube" : "could not unlock Kanai's Cube (it needs adventure mode)");
}

void GiveItem(ACDID idACDPlayer, const char * szName, int nCount)
{
    int nGiven = 0;
    for (int i = 0; i < nCount; i++)
    {
        if (ItemGiveToPlayer(idACDPlayer, szName, NULL, NULL, NULL, NULL, NULL, NULL) != ACDID_INVALID)
        {
            nGiven++;
        }
    }
    if (nGiven)
    {
        Say("gave " + std::to_string(nGiven) + " x " + szName + " (" + ItemGetDisplayName(StringToGBID(szName)).str() + ")");
    }
    else
    {
        Say(std::string("no item named ") + szName);
    }
}

// A monster near the hero, by actor name, as the world boss mod adds its bosses: on
// <eTeam> (TEAM_MONSTER_0 unless given), <flDX> along the world's x from the hero.
ACDID gidLastSpawn = ACDID_INVALID;
Vector3D gwpLastSpawn;  // under gFocusLock (below)
bool gbLastSpawn;

ACDID Spawn(ActorCommonData & tHero, const char * szName, const char * szRarity, Team eTeam = (Team)10,
            float flDX = 15.0f, const Vector3D * pwpAt = NULL)
{
    SNOName tName;
    tName.snoGroup = ACTOR_SNO;
    tName.snoHandle = SNOFileLookupGUID(ACTOR_SNO, szName);
    if (tName.snoHandle == SNO_NONE)
    {
        Say(std::string("no actor named ") + szName);
        return ACDID_INVALID;
    }
    MonsterRarity eRarity = MR_NORMAL;
    if (strcmp(szRarity, "champion") == 0)
        eRarity = MR_CHAMPION;
    else if (strcmp(szRarity, "rare") == 0)
        eRarity = MR_RARE;
    else if (strcmp(szRarity, "boss") == 0)
        eRarity = MR_BOSS;

    WorldPlace tPlace = tHero.GetPlace();
    if (pwpAt)
    {
        tPlace.wp.x = pwpAt->x;
        tPlace.wp.y = pwpAt->y;
    }
    tPlace.wp.x += flDX;
    WorldPlace tFound;
    if (SPlayerFindGoodSpawnLocation(tPlace, tFound, 20.0f))
    {
        tPlace = tFound;
    }
    ActorAddStruct tActorAdd;
    tActorAdd.tSNOName = tName;
    tActorAdd.snoActor = tName.snoHandle;
    tActorAdd.tPlace = tPlace;
    tActorAdd.eMonsterRarity = eRarity;
    tActorAdd.eTeam = eTeam;
    tActorAdd.dwActorAddFlags |= (1 << ACTORADD_EVEN_WHEN_STUCK);
    tActorAdd.dwActorAddFlags |= (1 << ACTORADD_DONT_PERTURB);
    ScenesCommonNavMeshNodeFromPlace(tActorAdd.tPlace, &tActorAdd.tNavMeshHandle, FALSE, FALSE);
    GBHandleList listGroupAffixes(GBGetHandlePool());
    EncounterAddStruct tEncounterAdd;
    EncounterAddInitialize(tEncounterAdd, listGroupAffixes);
    ActorID idActor = GBAddWithEncounterAddStruct(tActorAdd, tEncounterAdd);
    if (idActor == ACTORID_INVALID || !ACDTryToGet(ACDFindByActor(idActor)))
    {
        Say(std::string("the game would not add ") + szName);
        return ACDID_INVALID;
    }
    CRefString sMonster;
    if (!MonsterGetBaseName(tName, sMonster))
    {
        sMonster = SNOToString(ACTOR_SNO, tName.snoHandle);
    }
    Say(std::string("spawned ") + sMonster.str() + " (" + SNOToString(ACTOR_SNO, tName.snoHandle).str() + ")");
    const ACDID idACD = ACDFindByActor(idActor);
    gidLastSpawn = idACD;
    return idACD;
}


#include "asset_studio_encounter.inc"

// The last fight's two monsters, whose health the log shows every second.
ACDID gFightA = ACDID_INVALID, gFightB = ACDID_INVALID;

// The point midway between the fighters, for the developer tools' free camera
// (D3_FREECAM_FOLLOW=fight), which runs on another thread.
std::mutex gFocusLock;
Vector3D gFocus;
bool gHaveFocus = false;

void TraceFight()
{
    static uint32 n = 0;
    if (ActorCommonData * ptSpawn = gidLastSpawn != ACDID_INVALID ? ACDTryToGet(gidLastSpawn) : NULL)
    {
        std::lock_guard<std::mutex> lock(gFocusLock);
        gwpLastSpawn = ptSpawn->GetPlace().wp;
        gbLastSpawn = true;
    }
    if (gFightA == ACDID_INVALID)
    {
        return;
    }
    ActorCommonData * ptA = ACDTryToGet(gFightA);
    ActorCommonData * ptB = ACDTryToGet(gFightB);
    if (ptA && ptB)
    {
        // Their encounter scripts would end a boss's intro invulnerability; with no script,
        // it is taken away here, every update, as buffs put it back.
        ptA->AttributesSetInt(ATTRIBUTE_INVULNERABLE, 0);
        ptB->AttributesSetInt(ATTRIBUTE_INVULNERABLE, 0);
        // Rift guardians stay untargetable after their entrance; nothing would fight them.
        ptA->AttributesSetInt(ATTRIBUTE_UNTARGETABLE, 0);
        ptB->AttributesSetInt(ATTRIBUTE_UNTARGETABLE, 0);
        const Vector3D & a = ptA->GetPlace().wp;
        const Vector3D & b = ptB->GetPlace().wp;
        std::lock_guard<std::mutex> lock(gFocusLock);
        gFocus = Vector3D((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f);
        gHaveFocus = true;
    }
    if (++n % 60)
    {
        return;
    }
    for (ActorCommonData * pt : {ptA, ptB})
    {
        if (pt)
        {
            ActorID idActor = (ActorID)ACDGetOwner(pt->id);
            fprintf(stderr, "cheats: fight %d: team %d, brain %d, ai state %d, %d targets, forced %d, targetable %d, "
                    "invulnerable %d, untargetable %d, hidden %d, disabled %d\n", (int)pt->id, (int)pt->GetTeam(),
                    (int)ActorGetBrainType(idActor), (int)AIStateGetCurrState(idActor), (int)BrainAPIGetNumEnemyTargets(idActor),
                    pt->AttributesGetInt(ATTRIBUTE_FORCED_ENEMY_ACDID), (int)pt->IsTargetable(),
                    pt->AttributesGetInt(ATTRIBUTE_INVULNERABLE), pt->AttributesGetInt(ATTRIBUTE_UNTARGETABLE),
                    pt->AttributesGetInt(ATTRIBUTE_HIDDEN), pt->AttributesGetInt(ATTRIBUTE_DISABLED));
        }
    }
    fprintf(stderr, "cheats: fight hp %.0f/%.0f (%s) vs %.0f/%.0f (%s)\n",
            ptA ? ptA->AttributesGetFloat(ATTRIBUTE_HITPOINTS_CUR) : 0.0f, ptA ? ptA->AttributesGetFloat(ATTRIBUTE_HITPOINTS_MAX_TOTAL) : 0.0f,
            ptA && ptA->IsAlive() ? "alive" : "dead",
            ptB ? ptB->AttributesGetFloat(ATTRIBUTE_HITPOINTS_CUR) : 0.0f, ptB ? ptB->AttributesGetFloat(ATTRIBUTE_HITPOINTS_MAX_TOTAL) : 0.0f,
            ptB && ptB->IsAlive() ? "alive" : "dead");
    if (!(ptA && ptA->IsAlive()) || !(ptB && ptB->IsAlive()))
    {
        gFightA = gFightB = ACDID_INVALID;
    }
}

// Two monsters that fight each other and leave every hero alone: each on its own
// TEAM_HATE_ALL_EXCEPT_PLAYERS team (15 and 16), which TeamCommon.cpp makes hostile to every
// other team except the players', on either side of the hero, <flApart> apart.
// <pwpAt>, when given, is the middle point instead of the hero (only its x and y count).
void Fight(ActorCommonData & tHero, const char * szA, const char * szB, float flApart, const Vector3D * pwpAt)
{
    ACDID idA = Spawn(tHero, szA, "", (Team)15, -flApart * 0.5f, pwpAt);
    ACDID idB = Spawn(tHero, szB, "", (Team)16, flApart * 0.5f, pwpAt);
    // Each goes for the other, as a taunt makes a monster do (AIStates.cpp reads the forced
    // enemy before its usual choice), so neither waits for a hero to wake it.
    ActorCommonData * ptA = ACDTryToGet(idA);
    ActorCommonData * ptB = ACDTryToGet(idB);
    if (ptA && ptB)
    {
        ptA->AttributesSetInt(ATTRIBUTE_FORCED_ENEMY_ACDID, (int32)idB);
        ptB->AttributesSetInt(ATTRIBUTE_FORCED_ENEMY_ACDID, (int32)idA);
        // Bosses start invulnerable until their encounter's script begins it (Diablo does),
        // and the AI never swings at an invulnerable target.
        ptA->AttributesSetInt(ATTRIBUTE_INVULNERABLE, 0);
        ptB->AttributesSetInt(ATTRIBUTE_INVULNERABLE, 0);
        // D3_FIGHT_HP=a,b starts each at that fraction of its life, so a fight can be made to
        // end in the time a clip has.
        float aflHP[2] = {1.0f, 1.0f};
        if (const char * szHP = getenv("D3_FIGHT_HP"))
        {
            sscanf(szHP, "%f,%f", &aflHP[0], &aflHP[1]);
        }
        ActorCommonData * aptFighter[2] = {ptA, ptB};
        for (int i = 0; i < 2; ++i)
        {
            if (aflHP[i] > 0.0f && aflHP[i] < 1.0f)
            {
                aptFighter[i]->AttributesSetFloat(ATTRIBUTE_HITPOINTS_CUR,
                    aptFighter[i]->AttributesGetFloat(ATTRIBUTE_HITPOINTS_MAX_TOTAL) * aflHP[i]);
            }
        }
        gFightA = idA;
        gFightB = idB;
    }
    fprintf(stderr, "cheats: fight %s (%d) against %s (%d)\n", szA, (int)idA, szB, (int)idB);
}


// goto: put the hero next to the nearest living monster within 600 yards that it has not
// been sent to yet (so a repeated goto tours a level's monsters); false when there is none.
std::set<ACDID> gVisited;
unsigned gGotoEvery;  // updates between gotos, 0 for none

// effect: an effect group played on the hero, as a power's contact frame plays one
// (ACDPlayEffect with EFFECT_PLAY_EFFECT_GROUP), once or every gEffectEvery updates.
SNO gsnoEffect = SNO_NONE;
unsigned gEffectEvery;

bool PlayEffect(ActorCommonData & tHero, const char * szName)
{
    const SNO sno = SNOFileLookupGUID(EFFECTGROUP_SNO, szName);
    if (sno == SNO_NONE)
    {
        Say(std::string("no effect group named ") + szName);
        return false;
    }
    gsnoEffect = sno;
    ACDPlayEffect(tHero.id, (EffectType)33, sno, tHero.id);  // EFFECT_PLAY_EFFECT_GROUP
    Say(std::string("played effect ") + szName);
    return true;
}
// skill: the hero's skill slot nSlot gets power szName with rune eRune (-1 for none), through
// the same server call quest scripts make (SPlayerSwitchActiveSkills underneath).
void AssignSkill(ActorCommonData & tHero, const char * szName, int nSlot, int eRune)
{
    if (SNOFileLookupGUID(POWER_SNO, szName) == SNO_NONE)
    {
        Say(std::string("no power named ") + szName);
        return;
    }
    PlayerAssignSkillToSlot(tHero.id, szName, (RuneType)eRune, nSlot);
    const CRefString sNow = PlayerGetSkillInSlot(tHero.id, nSlot);
    char szSay[256];
    snprintf(szSay, sizeof(szSay), "skill slot %d: %s, rune %c", nSlot, sNow.str(),
             eRune < 0 ? '-' : 'A' + eRune);
    Say(szSay);
}
// <szWhat>: "elite" for champions, rares and uniques only, or a part of an actor's name, monster or not.
bool Goto(ActorCommonData & tHero, const char * szWhat = "")
{
    XPooledDataIDList listACDs(MemoryPoolsGetDATAIDListPool());
    ACDsIntersectSphere(tHero.GetPlace(), 600.0f, tHero.id, listACDs, ACTOR_SPHERE_TREE_FLAGS_NO_ITEMS);
    const Vector3D wpHero = tHero.GetPlace().wp;
    ActorCommonData * ptBest = NULL;
    float flBest = 0.0f;
    for (POS pos = listACDs.GetHeadPosition(); pos;)
    {
        ActorCommonData * pt = ACDTryToGet((ACDID)listACDs.GetNext(pos));
        if (!pt || gVisited.count(pt->id))
        {
            continue;
        }
        const bool bElite = strcmp(szWhat, "elite") == 0;
        if (*szWhat && !bElite)
        {
            CRefString sName = SNOToString(ACTOR_SNO, pt->GetActorSNO());
            if (!strstr(sName.str(), szWhat))
            {
                continue;
            }
        }
        else if (!pt->IsMonster() || !pt->IsAlive() || !pt->IsMonsterTeam() || (bElite && (pt->eMonsterRarity == MR_NORMAL || pt->eMonsterRarity == MR_RARE_MINION)))
        {
            continue;
        }
        const Vector3D wp = pt->GetPlace().wp;
        const float fl = (wp.x - wpHero.x) * (wp.x - wpHero.x) + (wp.y - wpHero.y) * (wp.y - wpHero.y);
        if (!ptBest || fl < flBest)
        {
            ptBest = pt;
            flBest = fl;
        }
    }
    if (!ptBest)
    {
        Say("goto: no monster left nearby");
        return false;
    }
    gVisited.insert(ptBest->id);
    ACDWarpToACD(tHero, *ptBest, (PlayerWarpReason)10, 0.0f);
    CRefString sMonster = SNOToString(ACTOR_SNO, ptBest->GetActorSNO());
    Say(std::string("goto: next to ") + sMonster.str());
    return true;
}

// where, at: for laying out a hideout, whose positions they use when in it.
float Margin(const ActorCommonData & tHero)
{
    return D3ModHideoutMargin ? D3ModHideoutMargin(tHero.GetPlace().idSWorld) : 0.0f;
}

void Where(const ActorCommonData & tHero)
{
    const Vector3D wp = tHero.GetPlace().wp;
    char sz[96];
    snprintf(sz, sizeof(sz), "at %.0f %.0f (height %.1f)", wp.x - Margin(tHero), wp.y - Margin(tHero), wp.z);
    Say(sz);
    XPooledDataIDList listACDs(MemoryPoolsGetDATAIDListPool());
    ACDsIntersectSphere(tHero.GetPlace(), 60.0f, tHero.id, listACDs, ACTOR_SPHERE_TREE_FLAGS_ALL);
    for (POS pos = listACDs.GetHeadPosition(); pos;)
    {
        ActorCommonData * pt = ACDTryToGet((ACDID)listACDs.GetNext(pos));
        if (pt)
        {
            const Vector3D wpActor = pt->GetPlace().wp;
            CRefString sActor = SNOToString(ACTOR_SNO, pt->GetActorSNO());
            fprintf(stderr, "cheats:   %s at %.0f %.0f (height %.1f) id %08x\n", sActor.str(), wpActor.x - Margin(tHero), wpActor.y - Margin(tHero), wpActor.z, (unsigned)pt->id);
        }
    }
}

// census: what is in the hero's world just now, by kind (only the parts the hero has been near to
// are there, unless the rule KEEP_ALL_SCENES_ACTIVE is on).
void Census(const ActorCommonData & tHero)
{
    XPooledDataIDList listACDs(MemoryPoolsGetDATAIDListPool());
    ACDsIntersectSphere(tHero.GetPlace(), 3000.0f, tHero.id, listACDs, ACTOR_SPHERE_TREE_FLAGS_ALL);
    static const char * const kRarity[MR_NUM_RARITIES] = {"normal", "champion", "rare", "minion", "unique", "hireling", "6", "boss"};
    std::map<std::string, int> tMonsters, tGizmos;
    int anRarity[MR_NUM_RARITIES] = {}, nItems = 0, nDead = 0, nLevelMin = 999, nLevelMax = 0;
    for (POS pos = listACDs.GetHeadPosition(); pos;)
    {
        ActorCommonData * pt = ACDTryToGet((ACDID)listACDs.GetNext(pos));
        if (!pt)
        {
            continue;
        }
        CRefString sActor = SNOToString(ACTOR_SNO, pt->GetActorSNO());
        if (pt->IsItem())
        {
            nItems++;
            fprintf(stderr, "cheats:   item %s, item level %d\n", sActor.str(), (int)ItemGetItemLevel(pt->hGB.gbid));
        }
        else if (pt->IsGizmo())
        {
            tGizmos[sActor.str()]++;
        }
        else if (pt->IsMonster() && pt->IsMonsterTeam())
        {
            if (!pt->IsAlive())
            {
                nDead++;
                continue;
            }
            const int nRarity = std::max(0, std::min((int)pt->eMonsterRarity, MR_NUM_RARITIES - 1));
            const int nLevel = pt->AttributesGetInt(ATTRIBUTE_LEVEL);
            anRarity[nRarity]++;
            nLevelMin = std::min(nLevelMin, nLevel);
            nLevelMax = std::max(nLevelMax, nLevel);
            tMonsters[std::string(kRarity[nRarity]) + " " + sActor.str()]++;
        }
    }
    char sz[200];
    snprintf(sz, sizeof(sz), "census: %d normal, %d champions, %d rares, %d minions, %d uniques, %d bosses, level %d to %d, %d dead, %d items",
        anRarity[MR_NORMAL], anRarity[MR_CHAMPION], anRarity[MR_RARE], anRarity[MR_RARE_MINION], anRarity[MR_UNIQUE], anRarity[MR_BOSS], nLevelMin, nLevelMax, nDead, nItems);
    Say(sz);
    for (const auto & kv : tMonsters)
    {
        fprintf(stderr, "cheats:   monster %s x%d\n", kv.first.c_str(), kv.second);
    }
    for (const auto & kv : tGizmos)
    {
        fprintf(stderr, "cheats:   gizmo %s x%d\n", kv.first.c_str(), kv.second);
    }
}

// weaken: the monsters within 60 feet have a sliver of their life left, for tests with a hero who
// has no gear. The hero still has to kill them, so loot and experience are the game's.
void Weaken(const ActorCommonData & tHero)
{
    XPooledDataIDList listACDs(MemoryPoolsGetDATAIDListPool());
    ACDsIntersectSphere(tHero.GetPlace(), 60.0f, tHero.id, listACDs, ACTOR_SPHERE_TREE_FLAGS_NO_ITEMS);
    int nCount = 0;
    for (POS pos = listACDs.GetHeadPosition(); pos;)
    {
        ActorCommonData * pt = ACDTryToGet((ACDID)listACDs.GetNext(pos));
        if (pt && pt->IsMonster() && pt->IsAlive() && pt->IsMonsterTeam())
        {
            pt->AttributesSetFloat(ATTRIBUTE_HITPOINTS_CUR, std::min(pt->AttributesGetFloat(ATTRIBUTE_HITPOINTS_CUR), pt->AttributesGetFloat(ATTRIBUTE_HITPOINTS_MAX_TOTAL) * 0.001f));
            nCount++;
        }
    }
    Say("weakened " + std::to_string(nCount) + " monsters");
}

void PutAt(ActorCommonData & tHero, float x, float y)
{
    WorldPlace tWant = tHero.GetPlace();
    tWant.wp.x = x + Margin(tHero);
    tWant.wp.y = y + Margin(tHero);
    WorldPlace tFree;
    if (!SPlayerFindGoodSpawnLocation(tWant, tFree, 50.0f))
    {
        Say("at: no free ground there");
        return;
    }
    Target tTarget;
    tTarget.InitializeFromPlace(tFree);
    ACDWarpToTarget(tHero, tTarget, (PlayerWarpReason)10, 0.0f, FALSE);
    Where(tHero);
}

void Run(const char * szLine, Player & tPlayer, ACDID idACDPlayer, ActorCommonData & tACD)
{
    char szRarity[16] = {};
    char szWord[32] = {};
    char szName[128] = {};
    char szOther[64] = {};
    int nValue = 0;
    long long nGold = 0;
    int nAct = 0;
    float flX = 0.0f;
    float flY = 0.0f;
    if (strcmp(szLine, "cube") == 0)
    {
        UnlockCube(tPlayer);
    }
    else if (strcmp(szLine, "brawl") == 0)
    {
        // As the brawler's script (DuelNPC) does once his conversation ends; 10 is the
        // reason the scripts' three-argument call passes.
        PlayerWarpToWorld(idACDPlayer, "PVP_Duel_Small", "DuelWorld_Entrance", 0.0f, (PlayerWarpReason)10);
        Say("sent to the dueling world");
    }
    else if (strcmp(szLine, "hideout") == 0)
    {
        Say(D3ModHideoutGo && D3ModHideoutGo(idACDPlayer) ? "sent to the hideout" : "there is no hideout: turn on the Player hideout mod and start again");
    }
    else if (strcmp(szLine, "zone") == 0 || strncmp(szLine, "zone ", 5) == 0)
    {
        const char * szZone = szLine[4] ? szLine + 5 : "";
        Say(D3ModZoneGo && D3ModZoneGo(idACDPlayer, szZone) ? std::string("sent to zone ") + szZone : "there is no such zone: they come with the Player hideout mod");
    }
    else if (strcmp(szLine, "census") == 0)
    {
        Census(tACD);
    }
    else if (strcmp(szLine, "weaken") == 0)
    {
        Weaken(tACD);
    }
    else if (sscanf(szLine, "world %127s %d", szName, &nValue) >= 1)
    {
        // To one of the game's own worlds, by the number of a start in it (172 is most levels' first).
        PlayerWarpToWorld(idACDPlayer, szName, StartingLocationGUIDToName(nValue ? nValue : 172), 0.0f, (PlayerWarpReason)10);
        Say(std::string("sent to ") + szName);
    }
    else if (strcmp(szLine, "where") == 0)
    {
        Where(tACD);
    }
    else if (sscanf(szLine, "at %f %f", &flX, &flY) == 2)
    {
        PutAt(tACD, flX, flY);
    }
    else if (strcmp(szLine, "goto") == 0)
    {
        Goto(tACD);
    }
    else if (sscanf(szLine, "goto every %d", &nValue) == 1 && nValue > 0)
    {
        gGotoEvery = (unsigned)nValue * 60;
        Goto(tACD);
    }
    else if (sscanf(szLine, "goto %127s", szName) == 1)
    {
        Goto(tACD, szName);
    }
    else if (sscanf(szLine, "cache %d %d", &nAct, &nValue) >= 1)
    {
        GiveCaches(idACDPlayer, nAct, std::max(1, std::min(nValue ? nValue : 1, kMaxCaches)));
    }
    else if (sscanf(szLine, "gold %lld", &nGold) == 1)
    {
        AddGold(tACD, nGold);
    }
    else if (sscanf(szLine, "level %d", &nValue) == 1)
    {
        RaiseLevel(tACD, nValue);
    }
    else if (sscanf(szLine, "rifts %d", &nValue) == 1)
    {
        SetRiftLevel(tACD, nValue);
    }
    else if (sscanf(szLine, "paragon %d", &nValue) == 1)
    {
        AddParagon(tACD, std::max(0, std::min(nValue, 20000)));
    }
    else if (sscanf(szLine, "fight %127s %63s %d", szName, szOther, &nValue) >= 2)
    {
        float flX = 0.0f, flY = 0.0f;
        Vector3D wpAt;
        bool bAt = sscanf(szLine, "fight %*s %*s %*d at %f %f", &flX, &flY) == 2;
        wpAt.x = flX;
        wpAt.y = flY;
        Fight(tACD, szName, szOther, (float)(nValue > 0 ? nValue : 40), bAt ? &wpAt : NULL);
    }
    else if (strcmp(szLine, "effect stop") == 0)
    {
        gEffectEvery = 0;
        Say("effect stopped");
    }
    else if (sscanf(szLine, "effect %127s every %d", szName, &nValue) == 2 && nValue > 0)
    {
        gEffectEvery = PlayEffect(tACD, szName) ? (unsigned)nValue * 60 : 0;
    }
    else if (sscanf(szLine, "effect %127s", szName) == 1)
    {
        gEffectEvery = 0;
        PlayEffect(tACD, szName);
    }
    else if (strcmp(szLine, "numbers on") == 0 || strcmp(szLine, "numbers off") == 0)
    {
        const BOOL bOn = strcmp(szLine, "numbers on") == 0;
        Prefs::GetMutableGameplayPrefs().SetShowDamageNumbers(bOn);
        // The server's copy, which the client sends when it joins (CPlayerSendPrefsToServer):
        // bit 0x2 is "show damage numbers".
        if (Player * ptPlayer = ACDGetControllingPlayer(tACD.id))
            ptPlayer->dwServerSidePrefFlags = bOn ? (ptPlayer->dwServerSidePrefFlags | 0x2)
                                                  : (ptPlayer->dwServerSidePrefFlags & ~0x2u);
        Say(bOn ? "damage numbers on" : "damage numbers off");
    }
    else if (sscanf(szLine, "skill %127s", szName) == 1)
    {
        int nSlot = 0;
        char szRune[2] = "";
        sscanf(szLine, "skill %*s %d %1s", &nSlot, szRune);
        const int eRune = szRune[0] >= 'A' && szRune[0] <= 'E' ? szRune[0] - 'A' : -1;
        AssignSkill(tACD, szName, std::max(0, std::min(nSlot, 5)), eRune);
    }
    else if (strncmp(szLine, "asset ", 6) == 0)
    {
        AssetStudioEncounter::Command(szLine + 6, tACD);
    }
    else if (strncmp(szLine, "warden ", 7) == 0)
    {
        AssetStudioEncounter::Command(szLine + 7, tACD);
    }
    else if (sscanf(szLine, "spawn %127s %15s", szName, szRarity) >= 1)
    {
        float flDX = 0.0f, flDY = 0.0f;
        char szCalm[8] = "";
        if (sscanf(szLine, "spawn %*s %*s %f %f %7s", &flDX, &flDY, szCalm) >= 2)
        {
            Vector3D wpAt = tACD.GetPlace().wp;
            wpAt.x += flDX;
            wpAt.y += flDY;
            // calm: on team 15, which leaves heroes and its own members alone (see Fight).
            Spawn(tACD, szName, szRarity, strcmp(szCalm, "calm") == 0 ? (Team)15 : (Team)10, 0.0f, &wpAt);
        }
        else
        {
            Spawn(tACD, szName, szRarity);
        }
    }
    else if (sscanf(szLine, "item %127s %d", szName, &nValue) >= 1)
    {
        GiveItem(idACDPlayer, szName, std::max(1, std::min(nValue ? nValue : 1, kMaxItemCount)));
    }
    else if (sscanf(szLine, "%31s", szWord) == 1)
    {
        Say(std::string("unknown command: ") + szLine);
    }
}

void WriteStatus(ActorCommonData * ptACD)
{
    std::string text = "{\n  \"in_game\": " + std::string(ptACD ? "true" : "false");
    if (ptACD)
    {
        text += ",\n  \"level\": " + std::to_string(Level(*ptACD)) + ",\n  \"paragon\": " + std::to_string(Paragon(*ptACD)) +
                ",\n  \"gold\": " + std::to_string((long long)ptACD->GetCurrencyAmount(CURRENCY_GOLD));
    }
    text += ",\n  \"updated\": " + std::to_string((long long)time(NULL)) + ",\n  \"log\": [";
    for (size_t i = 0; i < gLog.size(); i++)
    {
        text += (i ? ", " : "") + Json(gLog[i].c_str());
    }
    WriteFile(Folder() + "/status.json", text + "]\n}\n");
}

// Game rules (the Mods page's "Game rules" panel): rules.txt in the cheats folder holds
// lines "NAME on" or "NAME off"; a rule it does not name keeps the game type's own value.
// NAME is a GameParamFlags flag without its GPF_ prefix, or one of the server's switches.
struct Rule
{
    const char * szName;
    int nFlag;          // a GameParamFlags bit, or -1
    XVarBool * ptVar;   // or a server switch
};
const Rule kRules[] = {
    {"ADJUST_EXP_WITH_RELATIVE_LEVEL", GPF_ADJUST_EXP_WITH_RELATIVE_LEVEL, NULL},
    {"RESET_LIFE_STATS_UPON_LEVEL_UP", GPF_RESET_LIFE_STATS_UPON_LEVEL_UP, NULL},
    {"GRANT_GOLD_UPON_KILL", GPF_GRANT_GOLD_UPON_KILL, NULL},
    {"RESURRECTION_DELAY", GPF_RESURRECTION_DELAY, NULL},
    {"APPLY_RESURRECTION_BUFFS", GPF_APPLY_RESURRECTION_BUFFS, NULL},
    {"ALLOW_TOWN_PORTALS", GPF_ALLOW_TOWN_PORTALS, NULL},
    {"RESTOCK_SHOPS_UPON_TALK", GPF_RESTOCK_SHOPS_UPON_TALK, NULL},
    {"KEEP_ALL_SCENES_ACTIVE", GPF_KEEP_ALL_SCENES_ACTIVE, NULL},
    {"QUEST_UI", GPF_QUEST_UI, NULL},
    {"REVEAL_MINIMAP", GPF_REVEAL_MINIMAP, NULL},
    {"CREATE_HEADSTONES_UPON_PLAYER_DEATH", GPF_CREATE_HEADSTONES_UPON_PLAYER_DEATH, NULL},
    {"NO_EXPERIENCE", GPF_NO_EXPERIENCE, NULL},
    {"SHOW_MONSTER_HP_BARS", GPF_SHOW_MONSTER_HP_BARS, NULL},
    {"LIMIT_WEAPON_EFFECTS", GPF_LIMIT_WEAPON_EFFECTS, NULL},
    {"IGNORE_DURABILITY_LOSS", GPF_IGNORE_DURABILITY_LOSS, NULL},
    {"NO_AREA_DAMAGE", -1, &s_varGameDisableAreaDamage},
    {"NO_DOT_AREA_DAMAGE", -1, &s_varGameDisableDOTAreaDamage},
    {"HERO_NO_DAMAGE", -1, NULL},   // ours: see HeroNoDamage
};

std::atomic<unsigned long long> gRulesOn(0), gRulesOff(0);
bool gHeroNoDamage;

// Hero takes no damage (setting no_damage, on the Gameplay page; issue 92), the game rule
// HERO_NO_DAMAGE, or D3_HERO_NO_DAMAGE=1 at start-up, which the showcase captures use: heroes
// absorb all damage, as hirelings absorb part of theirs (SHireling.cpp), so monsters still
// attack but life never drops and the screen never flashes red. Making a hero
// ATTRIBUTE_INVULNERABLE instead would stop monsters swinging at all. Life is topped up too,
// for damage that does not go through the absorb (falls, scripted hits). Like Unlimited
// resource, it covers every hero in the game this copy hosts. Once per server update.
bool D3ModHeroNoDamage()
{
    static const bool s_bEnv = getenv("D3_HERO_NO_DAMAGE") && atoi(getenv("D3_HERO_NO_DAMAGE")) != 0;
    return gHeroNoDamage || s_bEnv || d3_mod_on("no_damage") != 0;
}

void HeroNoDamage()
{
    static bool s_bSet;
    const bool bOn = D3ModHeroNoDamage();
    if (!bOn && !s_bSet)
    {
        return;
    }
    for (Player * ptPlayer = PlayerGetFirstInGame(); ptPlayer; ptPlayer = PlayerGetNextInGame(ptPlayer))
    {
        ActorCommonData * ptACD = ACDTryToGet(ptPlayer->idPlayerACD);
        if (!ptACD)
        {
            continue;
        }
        if (!bOn)
        {
            ptACD->AttributesSetFloat(ATTRIBUTE_DAMAGE_ABSORB_PERCENT_ALL, 0.0f);
            continue;
        }
        // A dead hero is left alone: filling a corpse's life closes the death screen but
        // doesn't resurrect it, which strands the hero. It is covered again once it's back.
        if (!ptACD->IsAlive())
        {
            continue;
        }
        if (ptACD->AttributesGetFloat(ATTRIBUTE_DAMAGE_ABSORB_PERCENT_ALL) != 1.0f)
        {
            ptACD->AttributesSetFloat(ATTRIBUTE_DAMAGE_ABSORB_PERCENT_ALL, 1.0f);
        }
        const float flMax = ptACD->AttributesGetFloat(ATTRIBUTE_HITPOINTS_MAX_TOTAL);
        if (flMax > 0.0f && ptACD->AttributesGetFloat(ATTRIBUTE_HITPOINTS_CUR) < flMax)
        {
            ptACD->AttributesSetFloat(ATTRIBUTE_HITPOINTS_CUR, flMax);
        }
    }
    if (bOn != s_bSet)
    {
        fprintf(stderr, "cheats: heroes take %s\n", bOn ? "no damage" : "damage again");
    }
    s_bSet = bOn;
}

void ReadRules()
{
    static std::string seen = "\x01";  // nothing read yet
    std::string text;
    if (FILE * file = fopen((Folder() + "/rules.txt").c_str(), "rb"))
    {
        char buffer[512];
        size_t got;
        while ((got = fread(buffer, 1, sizeof buffer, file)) > 0 && text.size() < 8192)
        {
            text.append(buffer, got);
        }
        fclose(file);
    }
    if (text == seen)
    {
        return;
    }
    seen = text;
    unsigned long long on = 0, off = 0;
    std::string summary;
    for (size_t at = 0; at < text.size();)
    {
        size_t end = text.find('\n', at);
        std::string line = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
        at = end == std::string::npos ? text.size() : end + 1;
        char szName[64] = {}, szState[8] = {};
        if (sscanf(line.c_str(), "%63s %7s", szName, szState) != 2)
        {
            continue;
        }
        for (const Rule & tRule : kRules)
        {
            if (strcmp(tRule.szName, szName) != 0 || (strcmp(szState, "on") != 0 && strcmp(szState, "off") != 0))
            {
                continue;
            }
            if (tRule.nFlag >= 0)
            {
                (strcmp(szState, "on") == 0 ? on : off) |= 1ULL << tRule.nFlag;
            }
            summary += std::string(summary.empty() ? "" : ", ") + szName + " " + szState;
        }
    }
    for (const Rule & tRule : kRules)
    {
        if (tRule.ptVar)
        {
            tRule.ptVar->Set(summary.find(std::string(tRule.szName) + " on") != std::string::npos, 0);
        }
    }
    gRulesOn = on;
    gRulesOff = off;
    gHeroNoDamage = summary.find("HERO_NO_DAMAGE on") != std::string::npos;
    Say("game rules: " + (summary.empty() ? std::string("the game's own") : summary));
}

std::mutex gQueueLock;
std::vector<std::string> gQueue;  // from the designer menu (src/mods/designer_menu.inc)

}  // namespace

// A boss at a place of the hero's world, for a zone (src/mods/hideout.cpp).
ACDID D3ModCheatsSpawnBoss(ActorCommonData & tHero, const char * szActor, const Vector3D & wpAt)
{
    return Spawn(tHero, szActor, "boss", (Team)10, 0.0f, &wpAt);
}

// Where the last spawned actor is now, for the Dev Tools' free camera (D3_FREECAM_AT=spawn,
// dev.cpp), as the last server update saw it; false when there was none. Any thread.
bool D3ModLastSpawn(float * pflXYZ)
{
    std::lock_guard<std::mutex> lock(gFocusLock);
    if (!gbLastSpawn)
    {
        return false;
    }
    pflXYZ[0] = gwpLastSpawn.x;
    pflXYZ[1] = gwpLastSpawn.y;
    pflXYZ[2] = gwpLastSpawn.z;
    return true;
}

// Where the current fight is (see TraceFight); false when there is none. Any thread.
bool D3ModFightFocus(float * pflXYZ)
{
    std::lock_guard<std::mutex> lock(gFocusLock);
    if (!gHaveFocus)
    {
        return false;
    }
    pflXYZ[0] = gFocus.x;
    pflXYZ[1] = gFocus.y;
    pflXYZ[2] = gFocus.z;
    return true;
}

// GameIsParamFlagSet (X/Common/Game.cpp, patched) asks for the game type's flags through
// this, from any thread.
unsigned long long D3ModRulesApply(unsigned long long uFlags)
{
    return (uFlags | gRulesOn.load(std::memory_order_relaxed)) & ~gRulesOff.load(std::memory_order_relaxed);
}

// Experience (setting xp_multiplier, "Experience" on the Gameplay page): every grant of
// experience, from kills, quests, bounties and rifts alike, times the setting, so paragon
// levels come that much faster. ExperienceGrantDirectly (X/Server/Experience.cpp, patched)
// asks through this on the server's thread.
uint64 D3ModExperience(uint64 nExp)
{
    const float flTimes = d3_mod_float("xp_multiplier", 1.0f);
    if (gRawExperience || !(flTimes > 0.0f) || flTimes == 1.0f)
    {
        return nExp;
    }
    const double flExp = (double)nExp * std::min(flTimes, 1000.0f);
    return flExp >= 1e18 ? (uint64)1e18 : std::max((uint64)flExp, (uint64)1);
}

// One-hit kills (setting one_hit_kill, on the Gameplay page): a monster hit by anything on
// the heroes' team (a hero, pets, followers) loses all its life. sApplyDamageAttribute (X/Server/
// Powers/PowerAPI.cpp, patched) asks with the life the hit would leave, on the server's
// thread. Damage caps and frozen health still apply after (ActorCommonData::SetHitPoints),
// so bosses whose scripts hold them at a phase's threshold still change phase.
float D3ModOneHitKill(const ActorCommonData & tTarget, ACDID idSource, float flHP)
{
    if (flHP >= tTarget.GetHitPointsCurrent() || !tTarget.IsMonster() || tTarget.IsPlayerTeam() ||
        !d3_mod_on("one_hit_kill"))
    {
        return flHP;
    }
    const ActorCommonData * ptSource = ACDTryToGet(idSource);
    return ptSource && ptSource->IsPlayerTeam() ? 0.0f : flHP;
}

// Unlimited resource (setting unlimited_resource, on the Gameplay page; issue 69): skills
// cost heroes no Mana, Fury, Spirit, Hatred, Discipline, Wrath, Arcane Power or Essence.
// ActorCommonData::SpendResource (X/Common/ActorCommonData.cpp, patched) asks through this
// and, for a hero, then neither refuses a cost nor takes it, but still heals from it and
// counts it, so items and passives that work on resource spent still do. The Switch cheat
// in issue 69 skipped the same subtraction.
// A Switch cheat code the player supplied can turn it on too (src/mods/cheat_codes.cpp).
bool D3ModCheatCodeOn(const char * szEffect);
bool D3ModUnlimitedResource()
{
    return d3_mod_on("unlimited_resource") != 0 || D3ModCheatCodeOn("unlimited_resource");
}

// Three Switch cheats from Jester God's list, done in the game's own code (issues 171-173).
// Each asks through one of these. The cooldown one runs every time a skill is used, so the
// settings are read again only when they change.
namespace {
struct CachedSwitch
{
    const char * szSetting;
    const char * szCheatEffect;
    std::atomic<unsigned> nGeneration{~0u};
    std::atomic<bool> bOn{false};

    CachedSwitch(const char * szSet, const char * szEffect) : szSetting(szSet), szCheatEffect(szEffect) {}

    bool On()
    {
        const unsigned nNow = d3_mod_generation();
        if (nGeneration.load(std::memory_order_relaxed) != nNow)
        {
            bOn.store(d3_mod_on(szSetting) != 0, std::memory_order_relaxed);
            nGeneration.store(nNow, std::memory_order_relaxed);
        }
        return bOn.load(std::memory_order_relaxed) || D3ModCheatCodeOn(szCheatEffect);
    }
};
CachedSwitch gNoCooldown{"no_cooldown", "no_cooldown"};
CachedSwitch gNoParagonReset{"no_paragon_reset", "no_paragon_reset"};
CachedSwitch gHugePickupRadius{"huge_pickup_radius", "huge_pickup_radius"};
}  // namespace

// No cooldown (setting no_cooldown, issue 171): heroes' skills, and the passives and item
// effects that set a cooldown on them, never go on cooldown, and skills with charges get
// them back at once. Patched into PowerGetCastingCooldown (X/Common/Powers/PowersCommon.cpp),
// both PowerSetCooldown (X/Server/Powers/PowersSwig.cpp, the game's own god-mode check sits
// beside ours) and SPlayerGetPowerChargeTime (X/Server/SPlayer.cpp): the same four places the
// Switch cheat zeroes. Monsters and followers keep theirs.
bool D3ModNoCooldown(const ActorCommonData & tACD)
{
    return gNoCooldown.On() && ACDIsPlayer(tACD.id);
}

// No paragon reset (setting no_paragon_reset, issue 172): SPlayerApplyParagonBuff
// (X/Server/SPlayer.cpp) no longer empties a paragon category whose points are over a
// bonus's cap or the category's cap, so points past the caps stay where they are. Like the
// Switch cheat ("stat cap bypass"), spending in the Paragon menu still stops at each cap.
bool D3ModNoParagonReset()
{
    return gNoParagonReset.On();
}

// Huge pickup radius (setting huge_pickup_radius, issue 173): the Switch cheat makes the
// Gold Pickup Radius attribute read 10 billion yards, so gold, health globes and anything
// else picked up by walking near it comes from anywhere in the area. Patched into
// ActorCommonData::PickupNearby (X/Common/ActorCommonData.cpp) and the Greater Rift glyph
// pickup (X/Server/SItems.cpp), the game's two uses of the radius for picking up.
float D3ModPickupRadius(float flRadius)
{
    return gHugePickupRadius.On() ? 1.0e10f : flRadius;
}

// Once per server update with the setting on: every hero's resources are topped up, so a
// pool that was low when it was turned on, or that drains by itself (Fury out of a fight),
// is full and no skill is greyed out for want of it.
static void UnlimitedResourceTopUp()
{
    if (!D3ModUnlimitedResource())
    {
        return;
    }
    for (Player * ptPlayer = PlayerGetFirstInGame(); ptPlayer; ptPlayer = PlayerGetNextInGame(ptPlayer))
    {
        ActorCommonData * ptACD = ACDTryToGet(ptPlayer->idPlayerACD);
        if (!ptACD)
        {
            continue;
        }
        const ResourceType aeTypes[2] = {ptACD->GetPrimaryResourceType(), ptACD->GetSecondaryResourceType()};
        for (int i = 0; i < 2; i++)
        {
            if (aeTypes[i] < 0 || (i == 1 && aeTypes[1] == aeTypes[0]))
            {
                continue;
            }
            const float flMax = ptACD->ResourceAttributeGetFloat(ATTRIBUTE_RESOURCE_MAX_TOTAL, aeTypes[i]);
            if (flMax > 0.0f && ptACD->ResourceAttributeGetFloat(ATTRIBUTE_RESOURCE_CUR, aeTypes[i]) < flMax)
            {
                ptACD->ResourceAttributeSetFloat(ATTRIBUTE_RESOURCE_CUR, flMax, aeTypes[i]);
            }
        }
    }
}

// Any thread: run a command line at the next server update.
void D3ModCheatsQueue(const char * szLine)
{
    std::lock_guard<std::mutex> lock(gQueueLock);
    gQueue.push_back(szLine);
}

void D3ModCheatCodesUpdate();  // src/mods/cheat_codes.cpp
void D3ModUnlocksUpdate();     // src/mods/unlocks.cpp
void D3ModFollowersUpdate();   // src/mods/followers.cpp

void D3ModCheatsUpdate()
{
    D3ModCheatCodesUpdate();
    D3ModUnlocksUpdate();
    D3ModFollowersUpdate();
    static bool listed;
    static unsigned updates;
    if (!listed)
    {
        listed = true;
        WriteItemList();
    }

    if (updates % 30 == 0)
    {
        ReadRules();
    }

    HeroNoDamage();
    Player * ptPlayer = PlayerGetFirstInGame();
    ActorCommonData * ptACD = ptPlayer ? ACDTryToGet(ptPlayer->idPlayerACD) : NULL;
    if (!ptACD)
    {
        AssetStudioEncounter::gTrial = AssetStudioEncounter::Trial{};
        if (++updates % 120 == 0)
        {
            WriteStatus(NULL);
        }
        return;
    }
    d3_input_in_game();
    if (D3ModHideoutUpdate)
    {
        D3ModHideoutUpdate(*ptACD);
    }
    TraceFight();
    AssetStudioEncounter::Update(*ptACD);
    UnlimitedResourceTopUp();
    static unsigned s_nGotoUpdates;
    if (gGotoEvery && ++s_nGotoUpdates % gGotoEvery == 0 && !Goto(*ptACD))
    {
        gGotoEvery = 0;
    }
    static unsigned s_nEffectUpdates;
    if (gEffectEvery && gsnoEffect != SNO_NONE && ++s_nEffectUpdates % gEffectEvery == 0)
    {
        ACDPlayEffect(ptACD->id, (EffectType)33, gsnoEffect, ptACD->id);
    }

    bool changed = false;
    int hotkeys = d3_hotkeys_take();
    if (!d3_mod_on("cheats"))
    {
        hotkeys = 0;  // the keys are the cheats setting's; the Mods menu works either way
    }
    if (hotkeys & D3_HOTKEY_LEVEL_MAX)
    {
        RaiseLevel(*ptACD, 70);
        changed = true;
    }
    if (hotkeys & D3_HOTKEY_GOLD)
    {
        AddGold(*ptACD, kHotkeyGold);
        changed = true;
    }
    if (hotkeys & D3_HOTKEY_PARAGON)
    {
        AddParagon(*ptACD, kHotkeyParagonLevels);
        changed = true;
    }

    std::vector<std::string> queued;
    {
        std::lock_guard<std::mutex> lock(gQueueLock);
        queued.swap(gQueue);
    }
    for (const std::string & line : queued)
    {
        Run(line.c_str(), *ptPlayer, ptPlayer->idPlayerACD, *ptACD);
        changed = true;
    }

    // The page's requests, checked twice a second.
    if (++updates % 30 == 0)
    {
        std::string path = Folder() + "/commands.txt";
        std::string taken = path + ".taken";
        if (rename(path.c_str(), taken.c_str()) == 0)
        {
            if (FILE * file = fopen(taken.c_str(), "rb"))
            {
                char szLine[256];
                while (fgets(szLine, sizeof szLine, file))
                {
                    szLine[strcspn(szLine, "\r\n")] = 0;
                    Run(szLine, *ptPlayer, ptPlayer->idPlayerACD, *ptACD);
                }
                fclose(file);
            }
            remove(taken.c_str());
            changed = true;
        }
    }
    if (changed || updates % 120 == 0)
    {
        WriteStatus(ptACD);
    }
}
