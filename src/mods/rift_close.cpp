// Rift closing time (setting rift_close, D3_MOD_RIFT_CLOSE; issue 295).
//
// When a Nephalem Rift's guardian is dead and Orek has been spoken to, the adventure mode
// conductor X1_OpenWorld runs this (its Lua, in the game's data):
//
//   Hydra.GameFlagSet("LootRunClosing", true)
//   local t = 30
//   if Hydra.GameRiftIsOrphaned() then t = 0 end
//   if Hydra.DungeonFinderGetTieredLevel() >= 0 then t = 0 end      -- a Greater Rift
//   if Hydra.DungeonFingerGetNumParticipants() == 1 then t = 0 end
//   Hydra.DungeonFinderClosingTriggered(t)     -- the countdown on screen
//   Hydra.Wait(t + 1)
//   ... DungeonFinderReset(), QuestReset("X1_LR_DungeonFinder")  -- heroes still inside go to town
//
// So the countdown and the real close both come from that one 30. D3ModRiftCloseScript,
// called from CustomLuaLoader (X/Server/LuaScript/LuaScript.cpp) before a script is loaded,
// writes the chosen seconds over it. A conductor's script is loaded when a game starts, so a
// new value applies from the next game. Greater Rifts already close at once (t = 0 above).
// Loot still on the ground when the rift closes is lost, as with the game's 30 seconds.
#include "X/Server/Definitions/ScriptDefinition.h"

#include <stdio.h>
#include <string.h>

// Called from CustomLuaLoader (X/Server/LuaScript/LuaScript.cpp) before a script is loaded.
void D3ModRiftCloseScript(const ScriptDefinition * ptScriptDef)
{
    const SNO snoOpenWorld = 316569;   // Conductor X1_OpenWorld
    if (ptScriptDef->snoNameDynamic.snoGroup != CONDUCTOR_SNO || ptScriptDef->snoNameDynamic.snoHandle != snoOpenWorld)
    {
        return;
    }
    // The closing function's constants, as Lua 5.1 writes them: 30 (type 3, LUA_TNUMBER, a
    // double), then "GameRiftIsOrphaned" (type 4, a 64-bit length counting the terminator).
    // The number before that string is the time; the script has no other such pair. A value
    // written by an earlier load is found the same way, so a load always writes the current one.
    static const unsigned char kAfter[] = { 4, 19, 0, 0, 0, 0, 0, 0, 0,
                                            'G', 'a', 'm', 'e', 'R', 'i', 'f', 't', 'I', 's',
                                            'O', 'r', 'p', 'h', 'a', 'n', 'e', 'd', 0 };
    unsigned char * pData = (unsigned char *)ptScriptDef->pCompiledData;
    const uint32 dwSize = ptScriptDef->serCompiledData.dwSize;
    unsigned char * pFound = NULL;
    int nFound = 0;
    for (uint32 i = 9; i + sizeof(kAfter) <= dwSize; i++)
    {
        if (pData[i - 9] == 3 && memcmp(pData + i, kAfter, sizeof(kAfter)) == 0)
        {
            pFound = pData + i - 8;
            nFound++;
        }
    }
    if (nFound != 1)
    {
        fprintf(stderr, "rift_close: X1_OpenWorld has %d closing times, not 1; left alone\n", nFound);
        return;
    }
    double flOld;
    memcpy(&flOld, pFound, sizeof(flOld));
    int nSeconds = d3_mod_int("rift_close", 0);
    if (nSeconds <= 0 || nSeconds > 30)
    {
        nSeconds = 30;   // off: the game's own time
    }
    const double flSeconds = (double)nSeconds;
    if (flOld != flSeconds)
    {
        memcpy(pFound, &flSeconds, sizeof(flSeconds));
    }
    if (flOld != flSeconds || nSeconds != 30)
    {
        fprintf(stderr, "rift_close: a closed Nephalem Rift now closes after %d seconds (was %g)\n", nSeconds, flOld);
    }
}
