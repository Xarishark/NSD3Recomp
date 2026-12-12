// Unlocks (issue #100): settings that give an account what it would otherwise collect or buy.
//
//   all_cosmetics  every cosmetic item in the data (wings, pets, portrait frames, pennants) is
//                  learned, as using its item would (SCosmeticItems_LearnCosmeticItem and
//                  SCosmeticItems_LearnPet, X/Server/SCosmeticItems.cpp). The learn functions skip
//                  one whose effect, pet or frame image the data lacks.
//   all_transmog   every item the transmog list can hold (ItemCrafting_CanUnlockTransmog: not the
//                  Mystic's own bought appearances, which every account has) is unlocked, as
//                  picking it up would (SItemCrafting_TryUnlockTransmog). The game's limits stay:
//                  1536 per season partition, 64 account-wide.
//   stash_tabs     5: the stash's five console tabs (350 slots) without buying them. 13: thirteen
//                  tabs (910 slots), the whole grid the stash is saved in, as on PC; the patch of
//                  ACDInventoryGetNumUnlockedStashTabs (DecompSources.cmake) lets the game count
//                  them as bought.
//   glory          Nephalem Glory (the console's damage bonus from the globes elites drop) stays
//                  on: started on a hero without it and refreshed before it runs out.
//   amiibo         (the pretend amiibo reader, src/nn/nfp/nfp.cpp) a hero with neither a Legendary
//                  Portal Device in the backpack nor one in the stash is given one, as the game's
//                  scan only works with the device in the backpack. Switch data only; data
//                  without the item is skipped.
//
// The first three are saved with the account, so turning them off keeps what they gave. They are
// applied when a hero joins a game (D3ModUnlocksOnJoin, from SHero.cpp) and, when turned on in a
// game, at the next server update (D3ModUnlocksUpdate, from D3ModCheatsUpdate).
#include "X/Common/ActorCommonData.h"
#include "X/Common/ActorInventory.h"
#include "X/Common/CosmeticItems.h"
#include "X/Common/GameBalance.h"
#include "X/Common/GlobalSNO.h"
#include "X/Common/Items.h"
#include "X/Common/Player.h"
#include "X/Common/Attributes/FastAttribute.h"
#include "X/Common/Definitions/GameBalanceDefinition.h"
#include "X/Server/SCosmeticItems.h"
#include "X/Server/Powers/PowerAPI.h"
#include "X/Server/Powers/Powers.h"
#include "X/Server/LuaScript/ScriptUtil.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

BOOL SItemCrafting_TryUnlockTransmog(GBID gbidTransmog, Player & tPlayer, BOOL bMustBeInInventory, BOOL bSendFullUpdate);  // X/Server/Crafting/SItemCrafting.cpp
void SItemCrafting_SendPlayerTransmogInfo(const Player & tPlayer, const BOOL bInitialInfo);  // X/Server/Crafting/SItemCrafting.cpp
uint32 GameGetServerTime();  // X/Common/GameCommonData.cpp
void PowerAPI_BuffRefreshDuration(BuffID idBuff);  // X/Server/Powers/PowerAPI.cpp

namespace {

// Items the developers left in the data for testing (Art_Test_..., ThorTest_...) have no name a
// player sees; a pink square in the lists. Only items with a display name are unlocked.
bool sIsRealItem(GBID gbid)
{
    const CRefString strName = GBIDToString(gbid, GB_ITEMS, FALSE);
    const char * szName = strName.str();
    if (szName && (strncasecmp(szName, "Art_Test", 8) == 0 || strstr(szName, "Test_") != NULL))
    {
        return false;
    }
    const CRefString strDisplay = ItemGetDisplayName(gbid);
    return strDisplay.str() && strDisplay.str()[0] != 0;
}

// Learns every cosmetic in the data the account doesn't know yet; returns how many.
int sLearnAllCosmetics(Player & tPlayer)
{
    GBHandleList listItems(GBGetHandlePool());
    GBEnumerate(GB_ITEMS, listItems);
    int nLearned = 0;
    for (POS pos = listItems.GetHeadPosition(); pos;)
    {
        const GBID gbid = listItems.GetNext(pos).gbid;
        const CosmeticItemType eType = CosmeticItems_GetCosmeticItemTypeFromGBID(gbid);
        if (eType <= COSMETIC_ITEM_INVALID || eType >= COSMETIC_ITEM_COUNT || CosmeticItems_KnownByPlayer(tPlayer, gbid) ||
            !sIsRealItem(gbid))
        {
            continue;
        }
        const BOOL bLearned = eType == COSMETIC_ITEM_PET
            ? SCosmeticItems_LearnPet(tPlayer.idPlayerACD, gbid, false)
            : SCosmeticItems_LearnCosmeticItem(tPlayer.idPlayerACD, gbid, eType, false);
        if (bLearned)
        {
            ++nLearned;
        }
    }
    return nLearned;
}

// Unlocks every transmog appearance not unlocked yet; returns how many.
int sUnlockAllTransmogs(Player & tPlayer)
{
    GBHandleList listItems(GBGetHandlePool());
    GBEnumerate(GB_ITEMS, listItems);
    int nUnlocked = 0;
    for (POS pos = listItems.GetHeadPosition(); pos;)
    {
        const GBID gbid = listItems.GetNext(pos).gbid;
        if (sIsRealItem(gbid) && SItemCrafting_TryUnlockTransmog(gbid, tPlayer, FALSE, FALSE))
        {
            ++nUnlocked;
        }
    }
    if (nUnlocked > 0)
    {
        SItemCrafting_SendPlayerTransmogInfo(tPlayer, FALSE);
    }
    return nUnlocked;
}

// Raises the stash to the setting's number of tabs; never shrinks it.
void sStashTabs(Player & tPlayer)
{
    int nTabs = d3_mod_int("stash_tabs", 0);
    if (nTabs <= 0)
    {
        return;
    }
    if (nTabs > MAX_STASH_TABS)
    {
        nTabs = MAX_STASH_TABS;
    }
    ActorCommonData * ptACD = ACDTryToGet(tPlayer.idPlayerACD);
    if (!ptACD)
    {
        return;
    }
    const int32 nSlots = nTabs * 7 * 10;
    const int32 nHave = ptACD->AttributesGetInt(ATTRIBUTE_SHARED_STASH_SLOTS);
    if (nHave < nSlots)
    {
        ptACD->AttributesSetInt(ATTRIBUTE_SHARED_STASH_SLOTS, nSlots);
        fprintf(stderr, "unlocks: stash %d -> %d slots\n", nHave, nSlots);
    }
}

void sCountDevice(ACDID idACDItem, InventorySlotType, void * pUserData)
{
    const ActorCommonData * ptACD = ACDTryToGet(idACDItem);
    if (ptACD && ptACD->snoActor == SNOFileLookupGUID(ACTOR_SNO, "Amiibo_Portal_Device"))
    {
        ++*(int *)pUserData;
    }
}

// Gives the hero a Legendary Portal Device when the amiibo reader is on and it has none.
void sAmiiboDevice(Player & tPlayer)
{
    if (!d3_mod_on("amiibo") || SNOFileLookupGUID(ACTOR_SNO, "Amiibo_Portal_Device") == SNO_NONE)
    {
        return;
    }
    ActorCommonData * ptACD = ACDTryToGet(tPlayer.idPlayerACD);
    if (!ptACD)
    {
        return;
    }
    int nCount = 0;
    const uint32 dwFlags = (1 << ACDII_CONTAINED_ITEMS) | (1 << ACDII_IGNORE_SOCKET_SLOTS);
    ACDInventoryIterateItems(*ptACD, SLOT_PLAYER_BACKPACK, dwFlags, sCountDevice, &nCount);
    ACDInventoryIterateItems(*ptACD, SLOT_PLAYER_SHARED_STASH, dwFlags, sCountDevice, &nCount);
    if (nCount == 0 && ItemGiveToPlayer(ptACD->id, "AmiiboPortalDevice", NULL, NULL, NULL, NULL, NULL, NULL) != ACDID_INVALID)
    {
        fprintf(stderr, "unlocks: gave a Legendary Portal Device (amiibo)\n");
    }
}

void sApply(Player & tPlayer)
{
    sAmiiboDevice(tPlayer);
    if (d3_mod_on("all_cosmetics"))
    {
        const int n = sLearnAllCosmetics(tPlayer);
        if (n > 0)
        {
            fprintf(stderr, "unlocks: %d cosmetics learned\n", n);
        }
    }
    if (d3_mod_on("all_transmog"))
    {
        const int n = sUnlockAllTransmogs(tPlayer);
        if (n > 0)
        {
            fprintf(stderr, "unlocks: %d transmog appearances unlocked\n", n);
        }
    }
    sStashTabs(tPlayer);
}

// Keeps Nephalem Glory on a hero: started when missing, refreshed with under 10 seconds left.
void sGlory(Player & tPlayer)
{
    ActorCommonData * ptACD = ACDTryToGet(tPlayer.idPlayerACD);
    if (!ptACD || !ptACD->IsAlive())
    {
        return;
    }
    const SNO snoGlory = GlobalSNOGet(GLOBALSNO_POWERS_NEPHALEM_GLORY_X1);
    if (snoGlory == SNO_NONE)
    {
        return;
    }
    if (PowerAPI_BuffFindOnACD(snoGlory, ptACD, ACDID_INVALID) == BUFFID_INVALID)
    {
        PowerStartData tStart;
        PowerStartDataInit(tStart);
        tStart.idACD = ptACD->id;
        tStart.idACDAlternateSource = ptACD->id;
        tStart.snoPower = snoGlory;
        tStart.ptExtraPowerStartData = (void *)(intptr_t)ACDID_INVALID;
        tStart.tTarget.Clear();
        // While the hero is still joining the power doesn't start yet; the next try does.
        PowerStartEx(tStart, -1, FALSE, FALSE);
        static int s_nLogged;
        if (s_nLogged < 5 && PowerAPI_BuffFindOnACD(snoGlory, ptACD, ACDID_INVALID) != BUFFID_INVALID)
        {
            ++s_nLogged;
            fprintf(stderr, "unlocks: Nephalem Glory started\n");
        }
        return;
    }
    const uint32 dwNow = GameGetServerTime();
    for (POS pos = ptACD->listBuffs.GetHeadPosition(); pos;)
    {
        const BuffID idBuff = ptACD->listBuffs.GetNext(pos);
        PowerAPIBuffInstance * ptBuff = PowerAPI_BuffTryToGet(idBuff);
        if (!ptBuff || ptBuff->bDeleted || ptBuff->bInfinite || ptBuff->snoPower != snoGlory)
        {
            continue;
        }
        const int32 nTicksLeft = (int32)(ptBuff->dwStartTick + ptBuff->dwDuration - dwNow);
        if (nTicksLeft < 10 * 60)
        {
            PowerAPI_BuffRefreshDuration(idBuff);
        }
    }
}

}  // namespace

// Called by SHero.cpp when a hero joins a game, after its bonus items (patched in by
// DecompSources.cmake).
void D3ModUnlocksOnJoin(Player & tPlayer)
{
    sApply(tPlayer);
}

namespace SHero {
void D3ModUnlocksOnJoin(Player & tPlayer)
{
    ::D3ModUnlocksOnJoin(tPlayer);
}
}  // namespace SHero

// Called once per server update (src/mods/cheats.cpp).
void D3ModUnlocksUpdate()
{
    static unsigned s_nUpdates;
    if (++s_nUpdates % 30 != 0)
    {
        return;
    }
    // A setting turned on in a game applies at once: look again whenever the settings change.
    static unsigned s_nGeneration = ~0u;
    const unsigned nGeneration = d3_mod_generation();
    const bool bChanged = nGeneration != s_nGeneration;
    s_nGeneration = nGeneration;
    const bool bGlory = d3_mod_on("glory") != 0;
    if (!bChanged && !bGlory)
    {
        return;
    }
    for (Player * ptPlayer = PlayerGetFirstInGame(); ptPlayer; ptPlayer = PlayerGetNextInGame(ptPlayer))
    {
        if (bChanged)
        {
            sApply(*ptPlayer);
        }
        if (bGlory)
        {
            sGlory(*ptPlayer);
        }
    }
}
