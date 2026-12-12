# Build targets for the decomp's sources, compiled for the host.
#
# This mirrors the per-library settings of the decomp's own CMakeLists.txt, keeping
# what changes behaviour (whether `char` is signed, language level, feature macros,
# include paths) and dropping what only exists to reproduce the original bytes
# (optimisation level per file, the Switch target, compiler plugins).
#
# The decomp's top-level include/ directory is deliberately not on the include
# path: its stdio.h, errno.h and setjmp.h rebind names to Switch libc symbols.

set(_src "${D3_DECOMP_ROOT}/src")
set(_contrib "${_src}/Contrib/Contrib")

file(GLOB_RECURSE D3_GAME_SOURCES CONFIGURE_DEPENDS "${_src}/X/*.cpp" "${_src}/X/*.cc")
file(GLOB_RECURSE D3_MIDDLEWARE_SOURCES CONFIGURE_DEPENDS "${_src}/*.cpp" "${_src}/*.cc" "${_src}/*.c")
if(WIN32 OR ANDROID)
    # curl is configured for the Switch's libc and network headers, which clash with
    # Windows' own (and bionic's). The port plays offline, so there curl is left out and the few
    # functions the online code calls are stand-ins (src/replace/curl_offline.c).
    list(FILTER D3_MIDDLEWARE_SOURCES EXCLUDE REGEX "/Externals/curl/")
endif()
list(FILTER D3_MIDDLEWARE_SOURCES EXCLUDE REGEX "/src/X/")
# Fragments that aes.c and sha256.c #include; not compile units.
list(FILTER D3_MIDDLEWARE_SOURCES EXCLUDE REGEX "/external/libtomcrypt/src/(ciphers/aes/aes_tab|hashes/sha2/sha224)\\.c$")

add_library(d3_decomp_flags INTERFACE)
target_include_directories(d3_decomp_flags INTERFACE "${PROJECT_SOURCE_DIR}/src/compat" "${_src}"
    "${_contrib}/OggVorbis/libogg/include")
if(WIN32)
    # POSIX headers MinGW lacks (src/compat/win32/).
    target_include_directories(d3_decomp_flags INTERFACE "${PROJECT_SOURCE_DIR}/src/compat/win32")
endif()
# _FORTIFY_SOURCE=0: macOS otherwise turns memcpy and friends into macros, and
# middleware uses those names in declarations.
target_compile_definitions(d3_decomp_flags INTERFACE NDEBUG NON_MATCHING _FORTIFY_SOURCE=0)
if(D3_NO_SWITCH)
    target_compile_definitions(d3_decomp_flags INTERFACE D3_NO_SWITCH=1)
endif()
# `char` is signed in the game's own code. Libraries that differ are set below.
target_compile_options(d3_decomp_flags INTERFACE -fsigned-char -fno-strict-aliasing
    $<$<COMPILE_LANGUAGE:CXX>:-std=c++11 -fno-exceptions -fno-rtti>
    $<$<COMPILE_LANGUAGE:C>:-std=gnu11>
    -include "${PROJECT_SOURCE_DIR}/src/compat/d3_host_prefix.h"
    -Wno-everything)

# One target for game and middleware, with the sources in the original link order:
# the game's static initialisers depend on it (tools/link_order.py).
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(_all ${D3_GAME_SOURCES} ${D3_MIDDLEWARE_SOURCES})
file(WRITE "${CMAKE_BINARY_DIR}/decomp_sources.txt" "${_all}")
execute_process(COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/tools/link_order.py" "${D3_DECOMP_ROOT}"
    INPUT_FILE "${CMAKE_BINARY_DIR}/decomp_sources.txt"
    OUTPUT_VARIABLE D3_DECOMP_SOURCES RESULT_VARIABLE _status)
if(NOT _status EQUAL 0)
    message(FATAL_ERROR "tools/link_order.py failed")
endif()
# ---- mods: deliberate changes to the game, off by default ----
# The decomp itself is never edited. A mod compiles a patched copy of one source
# file, written to the build directory by tools/patch_source.py, in place of the
# original (same position in the link order). Several mods may patch the same file:
# d3_patch_source collects each file's replacements, applied in the order the mods
# ask for them, and d3_apply_patches makes one patched copy per file.
function(d3_patch_source relative)
    set(_original "${D3_DECOMP_ROOT}/src/${relative}")
    list(FIND D3_DECOMP_SOURCES "${_original}" _at)
    if(_at EQUAL -1)
        message(FATAL_ERROR "mod: ${relative} is not among the decomp's sources")
    endif()
    string(MAKE_C_IDENTIFIER "${relative}" _key)
    get_property(_files GLOBAL PROPERTY D3_PATCH_FILES)
    if(NOT relative IN_LIST _files)
        set_property(GLOBAL APPEND PROPERTY D3_PATCH_FILES "${relative}")
    endif()
    foreach(_text IN LISTS ARGN)
        set_property(GLOBAL APPEND PROPERTY "D3_PATCH_${_key}" "${_text}")
    endforeach()
endfunction()

# Encode literal source text before storing it in a CMake list or Ninja command.
function(d3_patch_encode out text)
    string(REPLACE ";" "$<SEMICOLON>" _encoded "${text}")
    string(REPLACE "\n" "@D3_PATCH_NEWLINE@" _encoded "${_encoded}")
    set(${out} "${_encoded}" PARENT_SCOPE)
endfunction()

function(d3_patch_source_lines relative old new)
    d3_patch_encode(_old "${old}")
    d3_patch_encode(_new "${new}")
    d3_patch_source("${relative}" --replace "${_old}" "${_new}")
endfunction()

function(d3_apply_patches)
    get_property(_files GLOBAL PROPERTY D3_PATCH_FILES)
    foreach(relative IN LISTS _files)
        set(_original "${D3_DECOMP_ROOT}/src/${relative}")
        set(_patched "${CMAKE_BINARY_DIR}/generated/mods/${relative}")
        string(MAKE_C_IDENTIFIER "${relative}" _key)
        get_property(_replacements GLOBAL PROPERTY "D3_PATCH_${_key}")
        # The replacements go to patch_source.py in a file, one argument a line, not on the
        # command line: Windows' cmd.exe cannot quote source text with quotes and brackets
        # in it, and long patches would pass its command-line limit.
        set(_args "${_patched}.args")
        set(_lines "")
        foreach(_arg IN LISTS _replacements)
            string(REPLACE "\n" "@D3_PATCH_NEWLINE@" _arg "${_arg}")
            string(APPEND _lines "${_arg}\n")
        endforeach()
        file(GENERATE OUTPUT "${_args}" CONTENT "${_lines}")
        add_custom_command(OUTPUT "${_patched}"
            COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/tools/patch_source.py" "${_original}" "${_patched}" --args-file "${_args}"
            DEPENDS "${_original}" "${PROJECT_SOURCE_DIR}/tools/patch_source.py" "${_args}"
            COMMENT "Mod: patching a copy of ${relative}" VERBATIM)
        list(FIND D3_DECOMP_SOURCES "${_original}" _at)
        list(REMOVE_AT D3_DECOMP_SOURCES ${_at})
        list(INSERT D3_DECOMP_SOURCES ${_at} "${_patched}")
        # The copy still finds the headers that the original includes by relative path.
        get_filename_component(_dir "${_original}" DIRECTORY)
        set_property(GLOBAL APPEND PROPERTY D3_PATCHED_SOURCES "${_patched}|${_dir}")
    endforeach()
    set(D3_DECOMP_SOURCES "${D3_DECOMP_SOURCES}" PARENT_SCOPE)
endfunction()

# The headless LAN host (D3_HEADLESS_HOST): nobody presses anything, so the start screen
# signs in by itself and the main menu switches to Local Communication, then continues into
# the game once local wireless is up. Guests join it through the normal LAN play menus.
if(D3_HEADLESS_HOST)
    d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleStartScreen.cpp" [=[void OnUpdate(
    const UIID &)
{]=] [=[void OnUpdate(
    const UIID & d3HostId)
{
    if (!s_bSigningIn && !::Console::Screens::IsScreenTransitioning() &&
        !::Console::Screens::GetModalNotificationManager().IsNotificationShowing())
    {
        OnButtonPress(d3HostId, 0);
    }]=])
    d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleMainMenu.cpp" [=[    UpdateQuestPrefetch();
]=] [=[    UpdateQuestPrefetch();
    {
        // Headless host: Local Communication first, then Continue once it is running.
        static int s_nHostStep = 0;
        static int s_nHostWait = 0;
        if (!::Console::Screens::IsModalDialogVisible() && !::Console::Screens::IsScreenTransitioning())
        {
            if (s_nHostStep == 0)
            {
                fputs("server: switching to Local Communication\n", stderr);
                ::Console::Online::PartySwitchOnlineState((::Console::Online::PartyOnlineState)1);
                s_nHostStep = 1;
            }
            else if (s_nHostStep == 1 && ::Console::Online::GetNetworkMode() == ::Console::Online::NET_ADHOC &&
                     ++s_nHostWait > 120)
            {
                fputs("server: entering the game\n", stderr);
                s_nHostStep = 2;
                OnStartOrContinue(FALSE, FALSE);
            }
        }
    }
]=])
endif()

if(D3_HEADLESS_HOST)
    # Nobody answers the offer to get a missing language's files, and while it is up the start
    # screen signs in again and again: a server never makes it (seen on Windows with a PS4 copy
    # holding English only).
    d3_patch_source_lines("X/Common/Game.cpp" [=[    bool bPrompt = false;
    XLocale eXLocale]=] [=[    if (getenv("D3_HEADLESS"))
    {
        return false;
    }
    bool bPrompt = false;
    XLocale eXLocale]=])
    # A save folder whose profile never accepted the licence agreement would show it, and the
    # start screen would sign in again forever: the server stops and says why instead (it does
    # not accept it for anyone). Host Server copies the player's own saves, which have.
    d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleEULA.cpp" [=[#include "../../../Common/SNO/SNOName.h"
]=] [=[#include <stdio.h>
#include <stdlib.h>
#include "../../../Common/SNO/SNOName.h"
]=])
    d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleEULA.cpp" [=[    return nAccepted != 0;]=]
        [=[    if (nAccepted != 0 && getenv("D3_HEADLESS"))
    {
        fputs("server: this save folder's profile has not accepted the game's licence agreement; play the "
              "game once with it (Host Server copies your own saves), then start the server again\n", stderr);
        fflush(stderr);
        exit(1);
    }
    return nAccepted != 0;]=])
    # D3_SERVER_NO_HERO=1 (experimental): when the party's host starts the game, start only its
    # server, networked, as Blizzard's game servers ran (GAME_PARTS_BATTLENET_NETWORK), instead
    # of a client and server for the host's hero. Guests still reach it through the host's
    # party connections (XServerSocket takes them from GameGetServerPendingConnection).
    d3_patch_source_lines("X/Common/Game.cpp" [=[    tParams.nGameParts = bIsHost ? GAME_PARTS_CLIENT_SERVER_NETWORK : GAME_PARTS_CLIENT_NETWORK;]=]
        [=[    tParams.nGameParts = bIsHost ? GAME_PARTS_CLIENT_SERVER_NETWORK : GAME_PARTS_CLIENT_NETWORK;
    if (bIsHost && getenv("D3_SERVER_NO_HERO"))
    {
        fputs("server: starting the game as a server only, with no hero\n", stderr);
        tParams.nGameParts = GAME_PARTS_BATTLENET_NETWORK;
    }]=])
    # Blizzard's servers made each game when Battle.net asked; here the one game starts at once,
    # with no players yet, and is kept while it has none.
    d3_patch_source_lines("X/Common/Game.cpp" [=[    if (tParams.nGameParts == GAME_PARTS_CLIENT_SERVER || tParams.nGameParts == GAME_PARTS_CLIENT_SERVER_NETWORK ||
        tParams.nGameParts == GAME_PARTS_HIDDEN_SERVER) {]=] [=[    if (tParams.nGameParts == GAME_PARTS_CLIENT_SERVER || tParams.nGameParts == GAME_PARTS_CLIENT_SERVER_NETWORK ||
        tParams.nGameParts == GAME_PARTS_HIDDEN_SERVER || tParams.nGameParts == GAME_PARTS_BATTLENET_NETWORK) {]=])
    d3_patch_source("X/Server/SGame.cpp"
        --replace "        sSGameCleanupGamesWithoutPlayers()$<SEMICOLON>"
                  "        if (!getenv(\"D3_SERVER_NO_HERO\")) sSGameCleanupGamesWithoutPlayers()$<SEMICOLON>")
    # Where a guest's game connection goes (server: lines in the log).
    d3_patch_source_lines("X/Client/Console/ConsoleGameConnection.cpp" [=[        stServerIncomingConnectionQueue.enqueue(ptGameConnection);]=]
        [=[        stServerIncomingConnectionQueue.enqueue(ptGameConnection);
        fputs("server: a player's game connection is waiting\n", stderr);]=])
    d3_patch_source_lines("X/Server/Network/XServerSocket.cpp" [=[        tServerSocket.ptConnection = ptConnection;]=]
        [=[        tServerSocket.ptConnection = ptConnection;
        fputs("server: the game server took a player's connection\n", stderr);]=])
    d3_patch_source_lines("X/Server/Network/XServerSocket.cpp" [=[    sgtAppGlobals.ptXServerAppGlobals->bListening = TRUE;]=]
        [=[    sgtAppGlobals.ptXServerAppGlobals->bListening = TRUE;
    fputs("server: the game server is listening\n", stderr);]=])
    d3_patch_source_lines("X/Server/Network/ServerMessageReceive.cpp" [=[            JoinConsoleGameMessage * ptJoinGameMsg = (JoinConsoleGameMessage *)pMessage;
]=] [=[            JoinConsoleGameMessage * ptJoinGameMsg = (JoinConsoleGameMessage *)pMessage;
            fprintf(stderr, "server: a player asks to join (%d in the game)\n", (int)PlayersGetCount());
]=])
    d3_patch_source_lines("X/Server/Network/ServerMessageReceive.cpp" [=[    SGameID idSGame = AppServerGetFirstGame();

    if (nErrorCode != 0 ||]=] [=[    SGameID idSGame = AppServerGetFirstGame();
    fprintf(stderr, "server: player resolved (error %d, game %d)\n", (int)nErrorCode, (int)idSGame);

    if (nErrorCode != 0 ||]=])
    d3_patch_source_lines("X/Server/Network/ServerMessageReceive.cpp" [=[        tQuitMessage.eReason = QUIT_REASON_JOIN_FAILED;
        ServerSendOutOfGameMessage(idServerSocket, &tQuitMessage, SMSG_QUIT, sizeof(tQuitMessage));

        XServerSocketDisconnect(idServerSocket, SDR_JOIN_FAILED);
        return;
    }]=] [=[        tQuitMessage.eReason = QUIT_REASON_JOIN_FAILED;
        ServerSendOutOfGameMessage(idServerSocket, &tQuitMessage, SMSG_QUIT, sizeof(tQuitMessage));
        fputs("server: the join failed\n", stderr);

        XServerSocketDisconnect(idServerSocket, SDR_JOIN_FAILED);
        return;
    }
    fputs("server: the player was added to the game\n", stderr);]=])
    d3_patch_source_lines("X/Server/SGame.cpp" [=[        OnlineService::PlayerResolveData & tResolvedPlayer = tPendingPlayers[i];

        if (tResolvedPlayer.uJoinFlags & (1 << OnlineService::PLAYER_JOIN_CONNECTED_BIT))]=] [=[        OnlineService::PlayerResolveData & tResolvedPlayer = tPendingPlayers[i];
        {
            static uint32 s_uLastFlags = 0xffffffff;
            if (s_uLastFlags != tResolvedPlayer.uJoinFlags)
            {
                s_uLastFlags = tResolvedPlayer.uJoinFlags;
                fprintf(stderr, "server: pending player flags %#x primary %d exploitable %d creator %llx this %llx creator-joined %d\n",
                    (unsigned)tResolvedPlayer.uJoinFlags, (int)tResolvedPlayer.bIsPrimary, (int)SQuestStateIsExploitable(),
                    (unsigned long long)SGameGlobalsGet().uHeroIdCreator,
                    (unsigned long long)tResolvedPlayer.tHeroDefinition.digest().hero_id().id_low(),
                    (int)((SGameGlobalsGet().dwFlags & (1 << SGAMEGLOBALS_GAME_CREATOR_JOINED_BIT)) != 0));
            }
        }

        if (tResolvedPlayer.uJoinFlags & (1 << OnlineService::PLAYER_JOIN_CONNECTED_BIT))]=])
    d3_patch_source_lines("X/Server/SGame.cpp" [=[    PlayerWarpReason)

{
    BOOL bInitiateTesting = FALSE;]=] [=[    PlayerWarpReason)

{
    fprintf(stderr, "server: the starting world is created (%d)\n", (int)idSWorld);
    BOOL bInitiateTesting = FALSE;]=])
    d3_patch_source_lines("X/Common/Game.cpp" [=[    if (tParams.nGameParts == GAME_PARTS_CLIENT_SERVER_NETWORK) {

        SNetworkStart();]=] [=[    if (tParams.nGameParts == GAME_PARTS_CLIENT_SERVER_NETWORK || tParams.nGameParts == GAME_PARTS_BATTLENET_NETWORK) {

        SNetworkStart();]=])
    # The client's frame drives Prefetch::Update, which finishes the server's SNO loads too; with
    # no client nothing ran it and the starting world waited for its files forever.
    d3_patch_source_lines("X/Common/Game.cpp" [=[    SNOFilesUpdate();]=] [=[    SNOFilesUpdate();
    if (getenv("D3_SERVER_NO_HERO"))
        Prefetch::Update(FALSE);]=])
    # With nothing drawn there is no vsync to wait on, so the main loop ran one core flat out.
    # Hold it to 60 updates a second (the game servers' own loop has its own limit).
    d3_patch_source_lines("X/Common/Game.cpp" [=[    uint32 dwMinFrameMs = sgtAppGlobals.dwMinFrameMs;]=]
        [=[    uint32 dwMinFrameMs = sgtAppGlobals.dwMinFrameMs;
    if (dwMinFrameMs == 0)
        dwMinFrameMs = 16;]=])
    # A server with no hero leaves the party once its game has been made, so its save hero does
    # not take one of the four places. The party and its connections stay with this copy.
    # It leaves only after SGameInitializeGame has read the host's hero (act and quest to resume):
    # leaving at StartGame, before the queued start ran, made that read the party's player -1,
    # whose leftover bytes were taken as an address (issue 42, crash in bdCommonAddr::isLoopback).
    d3_patch_source_lines("X/Client/Console/Online.cpp" [=[#include "../Gfx/GfxVB.h"]=] [=[#include "../Gfx/GfxVB.h"
#include <stdio.h>]=])
    # With no local player left, the host lookup ends at -1: say there is no hero instead.
    d3_patch_source_lines("X/Client/Console/Online.cpp" [=[            if (tPlayer.m_nControllerIndex == sptParty->GetControllerIndex())
                break;
        }
    }]=] [=[            if (tPlayer.m_nControllerIndex == sptParty->GetControllerIndex())
                break;
        }
        if (nPlayerIndex == -1)
            return FALSE;
    }]=])
    d3_patch_source_lines("X/Client/Console/Online.cpp" [=[void PartyUpdateCachedRemotePlayerAccountAndHero(
    int32 nPartyIndex,]=] [=[void D3ServerLeaveParty()
{
    ScopedNetworkThreadLock tLock;
    if (!sptParty)
        return;
    for (int32 i = sptParty->GetFirstLocalPlayerIndex(); i != -1; i = sptParty->GetFirstLocalPlayerIndex())
        sptParty->RemovePlayer(i);
    fprintf(stderr, "server: the server's own hero left the party (%d players)\n", (int)sptParty->m_uNumPlayers);
}

void PartyUpdateCachedRemotePlayerAccountAndHero(
    int32 nPartyIndex,]=])
    d3_patch_source_lines("X/Server/SGame.cpp" [=[SGameID SGameInitializeGame(
	GameParams & tParams,]=] [=[namespace Console { namespace Online { void D3ServerLeaveParty(); } }
SGameID SGameInitializeGame(
	GameParams & tParams,]=])
    d3_patch_source_lines("X/Server/SGame.cpp" [=[
	sSGameCreate(tParams);
]=] [=[
	sSGameCreate(tParams);
	if (getenv("D3_SERVER_NO_HERO") && tParams.nGameParts == GAME_PARTS_BATTLENET_NETWORK)
	{
		Console::Online::D3ServerLeaveParty();
	}
]=])
    # Players' lists of nearby games skip a party with no players, so while nobody has joined the
    # server lists one entry under its own name. It is only shown; it holds no place in the party.
    d3_patch_source_lines("X/Client/Console/ConsoleParty.cpp" [=[    tGameInfo.m_uNumPlayers = 0;]=]
        [=[    tGameInfo.m_uNumPlayers = 0;
    if (getenv("D3_SERVER_NO_HERO") && m_uNumPlayers == 0)
    {
        const char * szServerName = getenv("D3_PLAYER_NAME");
        GameInfo::Player & tServerEntry = tGameInfo.m_tPlayers[tGameInfo.m_uNumPlayers++];
        Blizzard::String::Copy(tServerEntry.m_tUserPresence.m_szName, szServerName ? szServerName : "Server",
                               sizeof(tServerEntry.m_tUserPresence.m_szName));
    }]=])
endif()

# This deliberately runs the existing hidden simulation role, not a networked game.
# Its fresh run has no host hero and never starts the LAN or Battle.net paths.
if(D3_DEDICATED_PROBE)
    d3_patch_source_lines("X/Common/Shell/MainNX64.cpp" [=[        if (AppIsBlizzardServer())
        {
            GameStartServer();
        }]=] [=[        if (true)
        {
            void D3ProbeStartGame();
            D3ProbeStartGame();
        }]=])
    d3_patch_source_lines("X/Common/Shell/MainNX64.cpp" [=[        AppIdle();
    }]=] [=[        AppIdle();
        extern int d3_probe_poll();
        if (d3_probe_poll() >= 0)
            SHELL_APP_STATE_SET(APPSTATE_FINISHED);
    }]=])
    d3_patch_source_lines("X/Common/Game.cpp" [=[void GameStartServer()
{]=] [=[void D3ProbeStartGame()
{
    GameParams params;
    GameParamsSetDefault(params, GT_DIABLO3);
    params.bValid = TRUE;
    params.bResumeFromSave = FALSE;
    params.snoInitialWorld = GlobalSNOGet(cgeGlobalSnoDefaultStartWorld);
    params.dwSeed = GameParamsGetGameSeed();
    params.eMode = GAMEMODE_PLAYING;
    params.nGameParts = GAME_PARTS_HIDDEN_SERVER;
    params.dwInitialUpdateCount = INITIAL_UPDATE_COUNT_DEFAULT;
    params.dwMaxGameTime = (uint32)-1;
    strcpy(params.szGameName, "DedicatedProbe");
    GameQueueGameStart(params);
}

void GameStartServer()
{]=])
    d3_patch_source("X/Server/SGame.cpp"
        --replace "if (GameGetParts() != GAME_PARTS_HIDDEN_SERVER && !(tParams.dwCreationFlags"
                  "if (!(tParams.dwCreationFlags"
        --replace "    sSGameProcessPendingPlayers()$<SEMICOLON>@D3_PATCH_NEWLINE@}@D3_PATCH_NEWLINE@#include"
                  "    sSGameProcessPendingPlayers()$<SEMICOLON>@D3_PATCH_NEWLINE@    extern void d3_probe_world(int)$<SEMICOLON>@D3_PATCH_NEWLINE@    d3_probe_world(idSWorld != SWORLDID_INVALID)$<SEMICOLON>@D3_PATCH_NEWLINE@}@D3_PATCH_NEWLINE@#include"
        --replace "        tGCD.dwServerTime++$<SEMICOLON>"
                  "        tGCD.dwServerTime++$<SEMICOLON>@D3_PATCH_NEWLINE@        extern void d3_probe_tick(unsigned int, int)$<SEMICOLON>@D3_PATCH_NEWLINE@        d3_probe_tick(tGCD.dwServerTime, PlayerGetFirstAll() != NULL)$<SEMICOLON>")
endif()

# Host adaptations for the PS4-backed desktop profile. Keep the console decomp
# unchanged; its original auth, achievement and save paths still build normally.
if(D3_NO_SWITCH)
    set(_desktop_auth_dir "Contrib/Contrib/DemonWare/bdLobby/bdAuth")
    set(_desktop_auth_header "${_desktop_auth_dir}/bdAuthSwitch.h")
    set(_desktop_auth_source "${_desktop_auth_dir}/bdAuthSwitch.cpp")
    set(_desktop_header_root "${CMAKE_BINARY_DIR}/generated/mods")
    set(_desktop_header "${_desktop_header_root}/${_desktop_auth_header}")
    d3_patch_encode(_issuer_init [=[// DWARF bdAuthSwitch.h:32; original _ZL23BD_DEFAULT_ISS_ENV_JSON data, including final NUL.
#line 32
static const bdNChar8 BD_DEFAULT_ISS_ENV_JSON[406] =
#include "../../../../../X/Common/generated-game-data/issuer_mapping.inc"
;]=])
    add_custom_command(OUTPUT "${_desktop_header}"
        COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/tools/patch_source.py"
            "${_src}/${_desktop_auth_header}" "${_desktop_header}" --replace "${_issuer_init}" ""
        DEPENDS "${_src}/${_desktop_auth_header}" "${PROJECT_SOURCE_DIR}/tools/patch_source.py"
        COMMENT "Desktop: omitting the Switch issuer initializer" VERBATIM)

    # Both users must select the same patched header, rather than their original
    # quote-relative path. Its own relative imports resolve against the source dir.
    d3_patch_source("${_desktop_auth_source}"
        --replace [=[#include "bdAuthSwitch.h"]=] "#include \"${_desktop_header}\"")
    d3_patch_source("X/Client/Console/LobbyService.cpp"
        --replace [=[#include "../../../Contrib/Contrib/DemonWare/bdLobby/bdAuth/bdAuthSwitch.h"]=]
                  "#include \"${_desktop_header}\"")
    # The desktop profile never starts console token authentication.
    d3_patch_source_lines("X/Client/Console/LobbyService.cpp" [=[    case CONNSTATE_AUTH_START:
    {]=] [=[    case CONNSTATE_AUTH_START:
    {
        Disconnect();
        SetReconnectDelay();
#if 0]=])
    d3_patch_source_lines("X/Client/Console/LobbyService.cpp" [=[            m_eConnectionState = CONNSTATE_AUTH_PENDING;
        }
        break;]=] [=[            m_eConnectionState = CONNSTATE_AUTH_PENDING;
        }
#endif
        break;]=])
    d3_patch_source_lines("X/Client/Console/LobbyService.cpp" [=[void LobbyServiceInternal::RunTokenAuthentication_Internal()
{]=] [=[void LobbyServiceInternal::RunTokenAuthentication_Internal()
{
#if 0]=])
    d3_patch_source_lines("X/Client/Console/LobbyService.cpp" [=[        m_bRunningTokenAuthentication = TRUE;
    }
}]=] [=[        m_bRunningTokenAuthentication = TRUE;
    }
#endif
}]=])

    # The desktop event catalog can differ in length and omit console-only IDs.
    d3_patch_source_lines("X/Client/Achievements/CAchievementUtils.cpp" [=[static const Event gEvents[135] = {]=] [=[static const Event gEvents[] = {]=])
    d3_patch_source_lines("X/Client/Achievements/CAchievementUtils.cpp" [=[    for (int32 i = 0; ; ++i)
    {
        if (gEvents[i].eID == eID)
            return &gEvents[i];
    }]=] [=[    for (const Event &event : gEvents)
        if (event.eID == eID) return &event;
    return NULL;]=])

    d3_patch_source_lines("X/Common/Definitions/Definitions.cpp" [=[                return;

            if (dwVersion > snoGroupInfo.tVersions.GetVersion(SIGMAPLATFORM_UNKNOWN))]=] [=[                return;

            const uint32 expectedVersion = snoGroupInfo.tVersions.GetVersion(SIGMAPLATFORM_UNKNOWN);
            const CRefString fileName = SNOFileGetName(snoname);
            fprintf(stderr, "Desktop asset version mismatch: %s (group %d, SNO %d), found %u, expected %u.\n",
                    fileName.str(), (int)snoname.snoGroup, (int)snoname.snoHandle, dwVersion, expectedVersion);
            if (dwVersion > expectedVersion)]=])

    # The original save restores ATTRIBUTE_SKILLKIT. Desktop save v1 does not
    # serialize it, so rehydrate the default class kit on the fresh actor before
    # the normal setter. Let that setter handle actual changes as usual.
    d3_patch_source_lines("X/Server/SHero.cpp" [=[tACD.SetSkillKit(pHeroData->arSkillKit[0], FALSE);]=]
        [=[if (!bNewHero && pHeroData->arSkillKit[0] != SNO_NONE && tACD.GetSkillKit() == SNO_NONE)
            tACD.AttributesSetInt(FastAttribKey(ATTRIBUTE_SKILLKIT), pHeroData->arSkillKit[0]);
        tACD.SetSkillKit(pHeroData->arSkillKit[0], FALSE);]=])

    # Desktop preflight can exit before NVN initializes global render targets.
    d3_patch_source_lines("X/Client/Gfx/NX64/NX64NVNCore.cpp" [=[NVNTexInfo::~NVNTexInfo()
{]=] [=[NVNTexInfo::~NVNTexInfo()
{
    if (!ptTexture)
        return;]=])

    # Grab-to-bite summons an intermediate actor before copying the victim's
    # appearance. A missing actor, invalid spawn point or stale target must
    # not dereference an invalid ACD or leave a victim hidden/immobilized.
    d3_patch_source_lines("X/Server/Powers/SpellEffect.cpp"
        [=[        SNO snoActor = GlobalSNOGet(GLOBALSNO_MONSTER_WIZARD_MIRROR_IMAGE);
        ActorCommonData & tACDTarget = ACDGet(idACDTargetSwungAt);]=]
        [=[        SNO snoActor = GlobalSNOGet(GLOBALSNO_MONSTER_WIZARD_MIRROR_IMAGE);
        ActorCommonData * ptACDTarget = ACDTryToGet(idACDTargetSwungAt);
        if (snoActor == SNO_NONE || !ptACDTarget)
            return;
        ActorCommonData & tACDTarget = *ptACDTarget;]=])
    d3_patch_source_lines("X/Server/Powers/SpellEffect.cpp"
        [=[        WeaponClass eWeaponClass = tACDTarget.GetWeaponClassForAnim(NULL);
        ActorCommonData & tACDClone = ACDGet(idACDClone);
        tACDClone.ChangeActor(tACDTarget.GetActorSNO());]=]
        [=[        ActorCommonData * ptACDClone = ACDTryToGet(idACDClone);
        if (!ptACDClone)
            return;
        ActorCommonData & tACDClone = *ptACDClone;
        WeaponClass eWeaponClass = tACDTarget.GetWeaponClassForAnim(NULL);
        tACDClone.ChangeActor(tACDTarget.GetActorSNO());]=])

    # The Switch-only neutral effect is not in the PS4 pack, so every scheme
    # shows the PS4's Cross effect. Its picture is repainted as the scheme's
    # own button for Xbox and Switch (src/mods/controller_icons.cpp, issue
    # #120); before, those schemes showed no prompt at all.
    d3_patch_source("X/Client/UserInterface/Interface/UIGame.cpp"
        --replace "BOOL InputPlatformAcceptButtonIsSwapped()$<SEMICOLON>"
                  "#include \"${PROJECT_SOURCE_DIR}/src/host/window.h\"")
    d3_patch_source_lines("X/Client/UserInterface/Interface/UIGame.cpp" [=[                if (!InputPlatformAcceptButtonIsSwapped()) {


                    idEffectGroup = EffectGroupCreateTracked(GlobalSNOGet(GLOBALSNO_EFFECT_GROUP_INTERACT_ICON), tUIRActor.GetRActor(), RACTORID_INVALID, 0, FALSE);



                } else {


                    idEffectGroup = EffectGroupCreateTracked(GlobalSNOGet(GLOBALSNO_EFFECT_GROUP_INTERACT_ICON_NEUTRAL), tUIRActor.GetRActor(), RACTORID_INVALID, 0, FALSE);
                }]=]
        [=[                {
                    const SNO snoPrompt = GlobalSNOGet(GLOBALSNO_EFFECT_GROUP_INTERACT_ICON);
                    if (snoPrompt != SNO_NONE)
                        idEffectGroup = EffectGroupCreateTracked(snoPrompt, tUIRActor.GetRActor(), RACTORID_INVALID, 0, FALSE);
                }]=])

    # The PC marker-tool world is intentionally not registered. Do not
    # treat an unset world as that editor's special spawn location.
    d3_patch_source_lines("X/Common/Game.cpp"
        [=[    if (tParams.snoInitialWorld == GlobalSNOGet(GLOBALSNO_WORLD_MARKERSET_TOOL)) {]=]
        [=[    const SNO snoMarkerTool = GlobalSNOGet(GLOBALSNO_WORLD_MARKERSET_TOOL);
    if (snoMarkerTool != SNO_NONE && tParams.snoInitialWorld == snoMarkerTool) {]=])
    d3_patch_source_lines("X/Server/SWorld.cpp"
        [=[            if (ptSWorld->tWCD.snoWorld == GlobalSNOGet(GLOBALSNO_WORLD_MARKERSET_TOOL))]=]
        [=[            const SNO snoMarkerTool = GlobalSNOGet(GLOBALSNO_WORLD_MARKERSET_TOOL);
            if (snoMarkerTool != SNO_NONE && ptSWorld->tWCD.snoWorld == snoMarkerTool)]=])

    # Don't spawn a visual proxy when the attractor effect is absent. The
    # caller's pickup loop is separate and still collects the same items.
    d3_patch_source_lines("X/Server/SGizmo.cpp"
        [=[    if (ACDGetDistanceSquared(tACDItem, tACDOwner, TRUE) <= 64.0f)]=]
        [=[    if (snoAttractorEffectGroup == SNO_NONE || ACDGetDistanceSquared(tACDItem, tACDOwner, TRUE) <= 64.0f)]=])

    # Desktop Lua aliases retired crafter names to INVALID.
    d3_patch_source_lines("X/Server/LuaScript/ScriptUtil.cpp" [=[#include "ScriptUtil.h"]=]
        [=[#include "ScriptUtil.h"
#include "../../Common/Crafting/ItemCraftingSwig.h"]=])
    d3_patch_source_lines("X/Server/LuaScript/ScriptUtil.cpp" [=[void UnlockCrafter(VACDID idActorPlayer, CrafterType eCrafterType)
{]=] [=[void UnlockCrafter(VACDID idActorPlayer, CrafterType eCrafterType)
{
    if (eCrafterType < CRAFTER_TYPE_BLACKSMITH || eCrafterType >= CRAFTER_TYPE_COUNT)
        return;]=])
endif()

# Every mod below is built in. Its D3_MOD_* option is only where its setting starts: the
# game's Mods menu (F8, or Mods on the main menu) changes the settings while the game runs,
# keeping them in <save>/mods.txt (src/host/mod_settings.cpp). A patched line asks for its
# setting each time it runs, with d3_mod_on/d3_mod_has/d3_mod_float (src/compat/d3_mod_settings.h),
# or, for what the game sets up only as it starts, the d3_mod_start_* value.

# The game's fatal checks (DisplayInternalError, then ExitProgram's trap) carry no message:
# the log names the check's line and its caller first (d3_report_fatal, src/host/crash.c), so
# a crash report like issue 46's can be traced to the check that failed.
d3_patch_source("X/Sigma/ErrorManager/ErrorManager.cpp"
    --replace "void DisplayInternalError(LPCSTR pszMessage, LPCSTR szFile, int32 nLine, ErrorCode eErrorCode)@D3_PATCH_NEWLINE@{"
              "extern \"C\" void d3_report_fatal(const char *, int, int, void *)$<SEMICOLON> void DisplayInternalError(LPCSTR pszMessage, LPCSTR szFile, int32 nLine, ErrorCode eErrorCode)@D3_PATCH_NEWLINE@{ d3_report_fatal(pszMessage, nLine, (int)eErrorCode, __builtin_return_address(0))$<SEMICOLON>")

# D3_MOD_RUN_SPEED=2 makes heroes walk, run and sprint at twice the game's speed (setting
# run_speed; a hero takes it on entering a game).
set(D3_MOD_RUN_SPEED "" CACHE STRING "Mod: multiply the heroes' movement speed by this number (empty: unchanged)")
if(D3_MOD_RUN_SPEED AND NOT D3_MOD_RUN_SPEED MATCHES "^[0-9]+(\\.[0-9]+)?$")
    message(FATAL_ERROR "D3_MOD_RUN_SPEED must be a number, got '${D3_MOD_RUN_SPEED}'")
endif()
d3_patch_source("X/Server/SHero.cpp"
    --replace "pHero->flAttributesWalkSpeed);" "pHero->flAttributesWalkSpeed * d3_mod_float(\"run_speed\", 1.0f));"
    --replace "pHero->flAttributesRunSpeed);" "pHero->flAttributesRunSpeed * d3_mod_float(\"run_speed\", 1.0f));"
    --replace "pHero->flAttributesSprintSpeed);" "pHero->flAttributesSprintSpeed * d3_mod_float(\"run_speed\", 1.0f));")

# Experience (setting xp_multiplier) multiplies every grant of experience, and One-hit kills
# (setting one_hit_kill) takes all of a monster's life when a hero hits it
# (src/mods/cheats.cpp, D3ModExperience and D3ModOneHitKill).
d3_patch_source("X/Server/Experience.cpp"
    --replace "BOOL fAwardedToPlayer = sExperienceGrantToACD(tACDPlayer, nExpGranted, bNotifyClient, TRUE)$<SEMICOLON>"
              "uint64 D3ModExperience(uint64)$<SEMICOLON> BOOL fAwardedToPlayer = sExperienceGrantToACD(tACDPlayer, D3ModExperience(nExpGranted), bNotifyClient, TRUE)$<SEMICOLON>")
d3_patch_source("X/Server/Powers/PowerAPI.cpp"
    --replace "                    tACD.SetHitPoints(flHP, TRUE, TRUE)$<SEMICOLON>"
              "                    { float D3ModOneHitKill(const ActorCommonData &, ACDID, float)$<SEMICOLON> flHP = D3ModOneHitKill(tACD, tDamage.idACDSource, flHP)$<SEMICOLON> } tACD.SetHitPoints(flHP, TRUE, TRUE)$<SEMICOLON>")

# Unlimited resource (setting unlimited_resource): skills cost heroes nothing from their
# resource pools (src/mods/cheats.cpp, D3ModUnlimitedResource; issue 69). The spend is still
# healed from and counted, so effects on resource spent keep working.
d3_patch_source("X/Common/ActorCommonData.cpp"
    --replace "    if (flAmountToSpend > flOldValue)"
              "    bool D3ModUnlimitedResource(void)$<SEMICOLON> const bool bD3Free = bIsPlayer && D3ModUnlimitedResource()$<SEMICOLON>@D3_PATCH_NEWLINE@    if (!bD3Free && flAmountToSpend > flOldValue)"
    --replace "    ResourceAttributeSetFloat(ATTRIBUTE_RESOURCE_CUR, flOldValue - flAmountToSpend, eType)$<SEMICOLON>"
              "    if (!bD3Free) ResourceAttributeSetFloat(ATTRIBUTE_RESOURCE_CUR, flOldValue - flAmountToSpend, eType)$<SEMICOLON>")

# No cooldown (setting no_cooldown, issue 171): heroes' skills never go on cooldown and
# charges come back at once (src/mods/cheats.cpp, D3ModNoCooldown). The four places the
# Switch cheat zeroes: the casting cooldown, both script cooldowns (beside the game's own
# god-mode check) and the recharge time of skills with charges.
d3_patch_source_lines("X/Common/Powers/PowersCommon.cpp"
    [=[uint32 PowerGetCastingCooldown(AutoPowerDefinitionR pdefPower, const ActorCommonData & tACD) {]=]
    [=[bool D3ModNoCooldown(const ActorCommonData & tACD);
uint32 PowerGetCastingCooldown(AutoPowerDefinitionR pdefPower, const ActorCommonData & tACD) {
    if (D3ModNoCooldown(tACD))
        return 0;]=])
d3_patch_source_lines("X/Server/Powers/PowersSwig.cpp"
    [=[    if (flDuration > 1e-06f && !ActorFlagIsSet((ActorID)ACDGetOwner(ptACDOwner->id), ACTOR_GOD_MODE_BIT)) {]=]
    [=[    bool D3ModNoCooldown(const ActorCommonData & tACD);
    if (flDuration > 1e-06f && !ActorFlagIsSet((ActorID)ACDGetOwner(ptACDOwner->id), ACTOR_GOD_MODE_BIT) && !D3ModNoCooldown(*ptACDOwner)) {]=])
d3_patch_source_lines("X/Server/Powers/PowersSwig.cpp"
    [=[    if (bExists && flDuration > 1e-06f && !ActorFlagIsSet((ActorID)ACDGetOwner(ptACDActor->id), ACTOR_GOD_MODE_BIT)) {]=]
    [=[    bool D3ModNoCooldown(const ActorCommonData & tACD);
    if (bExists && flDuration > 1e-06f && !ActorFlagIsSet((ActorID)ACDGetOwner(ptACDActor->id), ACTOR_GOD_MODE_BIT) && !D3ModNoCooldown(*ptACDActor)) {]=])
d3_patch_source_lines("X/Server/SPlayer.cpp"
    [=[    uint32 dwChargeGainTime = PowerActorGetRechargeTime(tACDPlayer, snoPower);]=]
    [=[    uint32 dwChargeGainTime = PowerActorGetRechargeTime(tACDPlayer, snoPower);
    {
        bool D3ModNoCooldown(const ActorCommonData & tACD);
        if (D3ModNoCooldown(tACDPlayer))
            return 0;
    }]=])

# No paragon reset (setting no_paragon_reset, issue 172): applying paragon points no longer
# empties a category whose points are over a bonus's cap or the category's cap
# (src/mods/cheats.cpp, D3ModNoParagonReset), as the Switch cheat skips both resets.
d3_patch_source_lines("X/Server/SPlayer.cpp"
    [=[extern "C" BOOL sub_7100527370(const ActorCommonData & tACDPlayer);]=]
    [=[extern "C" BOOL sub_7100527370(const ActorCommonData & tACDPlayer);
bool D3ModNoParagonReset();]=])
d3_patch_source_lines("X/Server/SPlayer.cpp"
    [=[            if (nPoints > sub_71005272f0(tACDPlayer, hBonus.gbid))]=]
    [=[            if (nPoints > sub_71005272f0(tACDPlayer, hBonus.gbid) && !D3ModNoParagonReset())]=])
d3_patch_source_lines("X/Server/SPlayer.cpp"
    [=[                if (entry.second > nCategoryCap)]=]
    [=[                if (entry.second > nCategoryCap && !D3ModNoParagonReset())]=])

# Huge pickup radius (setting huge_pickup_radius, issue 173): the Gold Pickup Radius reads 10
# billion yards where the game picks things up (src/mods/cheats.cpp, D3ModPickupRadius).
d3_patch_source_lines("X/Common/ActorCommonData.cpp"
    [=[    const WorldDistance wdPickupRadius = pdefGlobal->ptServerData->flBaseGoldPickupRadius + AttributesGetFloat(FastAttribKey(ATTRIBUTE_GOLD_PICKUP_RADIUS));]=]
    [=[    float D3ModPickupRadius(float flRadius);
    const WorldDistance wdPickupRadius = pdefGlobal->ptServerData->flBaseGoldPickupRadius + D3ModPickupRadius(AttributesGetFloat(FastAttribKey(ATTRIBUTE_GOLD_PICKUP_RADIUS)));]=])
d3_patch_source_lines("X/Server/SItems.cpp"
    [=[                float flPickupRadius = pdefGlobal->ptServerData->flBaseGoldPickupRadius + tACD.AttributesGetFloat(ATTRIBUTE_GOLD_PICKUP_RADIUS) + ptACDItem->GetRadius();]=]
    [=[                float D3ModPickupRadius(float flRadius);
                float flPickupRadius = pdefGlobal->ptServerData->flBaseGoldPickupRadius + D3ModPickupRadius(tACD.AttributesGetFloat(ATTRIBUTE_GOLD_PICKUP_RADIUS)) + ptACDItem->GetRadius();]=])

# D3_MOD_RENDER_SIZE=2560x1440 draws the game at that size instead of the Switch's docked
# 1600x900 (setting render_size, at the next start). The window shows whatever size is
# drawn, scaled to fit. The game gives its screen-sized buffers a fixed budget, sized for
# 1600x900; src/mods/settings_game.cpp raises it in proportion to the pixels (and for the
# Shadows option below).
set(_default_render_size "")
if(D3_NO_SWITCH AND D3_MOD_LOOSE_FILES)
    # The PS4-only font pack supplies a 1080-line set, not the Switch's 900-line set.
    set(_default_render_size "1920x1080")
endif()
set(D3_MOD_RENDER_SIZE "${_default_render_size}" CACHE STRING "Mod: the size the game draws at, as WIDTHxHEIGHT (empty: 1600x900)")
if(D3_MOD_RENDER_SIZE AND NOT D3_MOD_RENDER_SIZE MATCHES "^([0-9]+)x([0-9]+)$")
    message(FATAL_ERROR "D3_MOD_RENDER_SIZE must look like 2560x1440")
endif()
d3_patch_source("X/Client/Gfx/NX64/NX64NVNCore.cpp"
    --replace "globals.dwDeviceWidth = 1600;" "globals.dwDeviceWidth = d3_mod_start_dim(\"render_size\", 0, 1600);"
    --replace "globals.dwDeviceHeight = 900;" "globals.dwDeviceHeight = d3_mod_start_dim(\"render_size\", 1, 900);"
    --replace "globals.flDeviceAspectRatio = 16.0f / 9.0f;"
              "globals.flDeviceAspectRatio = (float)d3_mod_start_dim(\"render_size\", 0, 1600) / (float)d3_mod_start_dim(\"render_size\", 1, 900);")
# Other shapes than 16:9 (ultrawide 21:9 and 32:9, 16:10): the game's screen shape above
# follows the render size, so the camera sees more to the sides on a wider screen (the
# game's own handling, as on PC; its UI keeps its 4:3 middle and anchors to the edges). On a
# taller screen such as 16:10 the camera would see less to the sides: it sees more above
# and below instead, the same width as at 16:9 (src/mods/settings_game.cpp). The servers'
# area around each player, which loads the scenes it may see, takes the wider shape too.
# Frame rate: the renderer paces presenting (d3_present_pace in src/gfx/null/nvn_null.cpp,
# the Frame cap row) to the microsecond. The game's own limiter after each present counts
# whole milliseconds and sleeps one at a time, which held the 150 limit at about 133 frames a
# second on Windows and capped every higher setting there; it is not run.
d3_patch_source("X/Client/Gfx/Gfx.cpp"
    --replace "        GfxIdleLoop( nLastTime, Prefs::GetVideoPrefs().GetForegroundFPSLimit() )$<SEMICOLON>"
              "        (void)nLastTime$<SEMICOLON>  // paced by the renderer instead (d3_present_pace)")
# Angelic Crucible and Hellforge Ember (issue 281): both are used on another item (use types
# 72 and 71: sanctify a legendary, raise a jewel one rank), and 2.7.7's console inventory has no
# way to pick that item. Its Use only acts on items that need no target, and only the PC
# inventory (a click on the item) sends one. So they go through the console's own Ramaladni's
# Gift flow: Use lists the items they can go on (legendaries of level 70 that are not equipped,
# crafted or already sanctified; jewels in the bags), and choosing one uses them on it, with no
# sockets confirmation and no sockets animation. The server's checks are the game's own.
# Each patch stays on its line, so the files' line numbers (in "Game check failed") hold.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleInventoryFilters.cpp"
    [=[BOOL ShouldIncludeCanHaveSocketsAddedItem(]=]
    [=[extern "C" int gnD3TargetedUseType; extern "C" BOOL sub_71004f7280(const ActorCommonData &); extern "C" BOOL sub_7100505c90(const ActorCommonData &); BOOL ShouldIncludeCanHaveSocketsAddedItem(]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleInventoryFilters.cpp"
    [=[    return IsSocketAddable(*ptACDItem, ATTRIBUTE_ADD_SOCKETS_TYPE_WEAPON) == -1;]=]
    [=[    if (gnD3TargetedUseType == 71) return ItemIsUpgradeableJewel(*ptACDItem) && !ItemIsUnidentified(*ptACDItem) && !ItemIsEquipped(*ptACDItem); if (gnD3TargetedUseType == 72) return sub_71004f7280(*ptACDItem) && !sub_7100505c90(*ptACDItem) && !ItemIsUnidentified(*ptACDItem) && !ItemIsEquipped(*ptACDItem); return IsSocketAddable(*ptACDItem, ATTRIBUTE_ADD_SOCKETS_TYPE_WEAPON) == -1;]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIInventoryConsole.cpp"
    [=[BOOL ItemIsAddSocketsItem(const ActorCommonData & tACDItem);]=]
    [=[BOOL ItemIsAddSocketsItem(const ActorCommonData & tACDItem); extern "C" { int gnD3TargetedUseType = 0; } static BOOL sD3IsTargetedUseItem(const ActorCommonData & tACDItem) { if (!tACDItem.IsItem()) return FALSE; const int32 eType = (int32)ItemGetUseType(tACDItem); return eType == ITEM_USE_ADD_SOCKETS || eType == 71 || eType == 72; } static const char * sD3TargetedUseLabel(const ACDID idItem) { ActorCommonData * ptACDItem = ACDTryToGet(idItem); return ptACDItem && ItemGetUseType(*ptACDItem) != ITEM_USE_ADD_SOCKETS ? "ConsoleInventory:Use" : "ConsoleInventory:AddSocketsButton"; }]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIInventoryConsole.cpp"
    [=[ItemIsAddSocketsItem(*ptACDItem) && !ItemIsUnidentified(*ptACDItem)]=]
    [=[sD3IsTargetedUseItem(*ptACDItem) && !ItemIsUnidentified(*ptACDItem)]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIInventoryConsole.cpp"
    [=[ACTION_BEGIN_ADDING_SOCKETS, StringListFetch("ConsoleInventory:AddSocketsButton").str()]=]
    [=[ACTION_BEGIN_ADDING_SOCKETS, StringListFetch(sD3TargetedUseLabel(GetSelectedItem())).str()]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIInventoryConsole.cpp"
    [=[ACTION_END_ADDING_SOCKETS, StringListFetch("ConsoleInventory:AddSocketsButton").str()]=]
    [=[ACTION_END_ADDING_SOCKETS, StringListFetch(sD3TargetedUseLabel(tAddSocketsView.GetAddSocketsItem())).str()]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIInventoryConsole.cpp"
    [=[    tItemsProvider.SetFilter(FILTER_CAN_ADD_SOCKETS_WEAPONS);]=]
    [=[    { ActorCommonData * ptACDD3Use = ACDTryToGet(idAddSocketsItem); gnD3TargetedUseType = ptACDD3Use ? (int)ItemGetUseType(*ptACDD3Use) : 0; } tItemsProvider.SetFilter(FILTER_CAN_ADD_SOCKETS_WEAPONS);]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIInventoryConsole.cpp"
    [=[    if (ItemHasSockets(*ptACDItem))]=]
    [=[    if (ItemGetUseType(*ptACDItemToUse) == ITEM_USE_ADD_SOCKETS && ItemHasSockets(*ptACDItem))]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIInventoryConsole.cpp"
    [=[            tAddSocketsView.StartAddingSockets();]=]
    [=[            if (ItemGetUseType(*ptACDItemToUse) != ITEM_USE_ADD_SOCKETS) { CACDInventoryRequestUse(*ptACDItemToUse, ptACDItem->id, TRUE, ptPlayer); SoundManager::PlaySound(GlobalSNOGet(GLOBALSNO_SOUND_SELECT_GENERIC), cgtPSODefaults); BackUpAddSocketsFlow(); break; } tAddSocketsView.StartAddingSockets();]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIInventoryConsole.cpp"
    [=[        if (tAddSocketsView.GetAddSocketsRecipient() != ACDID_INVALID)]=]
    [=[        if (tAddSocketsView.GetAddSocketsRecipient() != ACDID_INVALID && ACDTryToGet(tAddSocketsView.GetAddSocketsItem()) && ItemGetUseType(*ACDTryToGet(tAddSocketsView.GetAddSocketsItem())) != ITEM_USE_ADD_SOCKETS) AddSocketsToItem(); else if (tAddSocketsView.GetAddSocketsRecipient() != ACDID_INVALID)]=])
# Game speed above 60 frames a second (issue 247): the game smooths the client's clock for
# the consoles' 60, and faster it races ahead and stops still after every hitch. Above about
# 75 frames a second the client gets the time itself (src/host/game_clock.cpp), which also
# counts, for the frame log's "clock:" line, how often the predicted server time catches up.
# Each patch stays on its line, so the files' line numbers (in "Game check failed") hold.
d3_patch_source_lines("X/Common/Game.cpp"
    [=[static uint64 sSmoothGameClockTime(const uint64 dwGameClockTime)]=]
    [=[extern "C" unsigned long long d3_game_clock(unsigned long long, unsigned long long); static uint64 sSmoothGameClockTime(const uint64 dwGameClockTime)]=])
d3_patch_source_lines("X/Common/Game.cpp"
    [=[    dwGameClockTime = (uint32)sSmoothGameClockTime(dwGameClockTime);]=]
    [=[    dwGameClockTime = (uint32)d3_game_clock(dwGameClockTime, sSmoothGameClockTime(dwGameClockTime));]=])
d3_patch_source_lines("X/Client/CGame.cpp"
    [=[void sClientCheckClock(uint32 uTicksElapsed) {]=]
    [=[extern "C" void d3_game_clock_check(float, unsigned); void sClientCheckClock(uint32 uTicksElapsed) { d3_game_clock_check(CGameGlobalsGet().flPredictedTimeDeltaDesired - CGameGlobalsGet().flPredictedTimeDeltaCurrent, uTicksElapsed);]=])
d3_patch_source("X/Client/Camera/Camera.cpp"
    --replace "    GfxBuildPerspectiveProjectionMatrix(cam.mProjectionUnadjusted, aFOV, flAspectRatio, flNearPlane, flFarPlane, 1)$<SEMICOLON>"
              "    float D3ModTallFOV(float, float)$<SEMICOLON> const Angle aD3FOV = D3ModTallFOV(aFOV, flAspectRatio)$<SEMICOLON>@D3_PATCH_NEWLINE@    GfxBuildPerspectiveProjectionMatrix(cam.mProjectionUnadjusted, aD3FOV, flAspectRatio, flNearPlane, flFarPlane, 1)$<SEMICOLON>"
    --replace "    float flTanHalfFOV = Math::Tan(aFOV * 0.5f)$<SEMICOLON>"
              "    float flTanHalfFOV = Math::Tan(aD3FOV * 0.5f)$<SEMICOLON>")
# The menus' backdrops (title, main menu, hero select) are painted scenes made for 16:9:
# wider, their unfinished edges show. Their camera keeps 16:9's width of view instead,
# cropping a little above and below, and on a taller screen keeps its height (no taller view),
# so the hero stays where the menus' UI expects it. Wider than about 2.8:1 (32:9), the full
# crop would cut off the hero's head: the crop stops there, so a little of the backdrop's
# sides show past 16:9's.
d3_patch_source("X/Client/Battlenet/Subsystems/FrontendBackgroundCameraManager.cpp"
    --replace "CameraStateSetPerspective(newState, transform, aFOV, flAspectRatioToUse,"
              "float D3ModMenuFOV(float, float)$<SEMICOLON> CameraStateSetPerspective(newState, transform, D3ModMenuFOV(aFOV, flAspectRatioToUse), flAspectRatioToUse,"
    --replace "CameraStateSetPerspective(newStateTarget, newTransform, aFOV, flAspectRatioToUse,"
              "float D3ModMenuFOV(float, float)$<SEMICOLON> CameraStateSetPerspective(newStateTarget, newTransform, D3ModMenuFOV(aFOV, flAspectRatioToUse), flAspectRatioToUse,")
d3_patch_source("X/Common/SceneCommon.cpp"
    --replace "    Frustum::ComputeCorners(wpLookFrom, wpLookTo, cgwvZAxis, aFOV, cflAspectRatio,"
              "    float D3ModSceneView(float &, float)$<SEMICOLON> const float flD3Aspect = D3ModSceneView(aFOV, cflAspectRatio)$<SEMICOLON>@D3_PATCH_NEWLINE@    Frustum::ComputeCorners(wpLookFrom, wpLookTo, cgwvZAxis, aFOV, flD3Aspect,")
d3_patch_source("X/Sigma/Memory/SigmaMemory.cpp"
    --replace "static const size_t GRAPHICS_PERSISTENT_MEMORY_SIZE = 0x17400000$<SEMICOLON>"
              "size_t D3ModGraphicsBudget()$<SEMICOLON>@D3_PATCH_NEWLINE@#define GRAPHICS_PERSISTENT_MEMORY_SIZE D3ModGraphicsBudget()")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/settings_game.cpp")
# Text is drawn from ready-made font sets, one per display height. The Switch's data holds
# the 900-line set (and a 720-line one) but none for 1080 or 2160 lines, so at another size
# no text would appear: keep the 900-line set. The PS4 pack's Fonts part (D3_PS4_PACK
# below) adds the PS4's 1080- and 2160-line sets, so with it the game picks its own.
string(TOLOWER "${D3_PS4_PACK}" _ps4_parts_lower)
if(NOT (D3_NO_SWITCH AND D3_MOD_LOOSE_FILES) AND NOT _ps4_parts_lower MATCHES "(^|,)fonts(,|$)")
    d3_patch_source("X/Client/Definitions/FontDefinition.cpp"
        --replace "dwResolutionFlags = 1 << FCR_2160P_BIT;" "dwResolutionFlags = 1 << (*d3_mod_start_str(\"render_size\") ? FCR_900P_BIT : FCR_2160P_BIT);"
        --replace "dwResolutionFlags = 1 << FCR_1080P_BIT;" "dwResolutionFlags = 1 << (*d3_mod_start_str(\"render_size\") ? FCR_900P_BIT : FCR_1080P_BIT);")
endif()

# Which files each file needs, as the game's updates list it, is looked up in a table of 256
# lists. The updates list tens of thousands of files (2.6.0's alone 78,354 in the PS4's data),
# and working out what a world needs held the prefetcher's lock, and the frames with it, for
# 0.4 s at a time.
d3_patch_source("X/Client/Prefetch.cpp"
    --replace "mapSNOToDynRunInfo.SetHashTableSize_Tracked(256)"
              "mapSNOToDynRunInfo.SetHashTableSize_Tracked(0x10000)")
# Going to a world that is not made yet (another act, a waypoint, a town portal) has the server
# finish it at once, and that loop (SWorldFlushWorldCreationList) asks, as fast as it can,
# whether the world's files are in, taking the prefetcher's lock each time. The main thread
# loads those files a little each frame under the same lock (Prefetch::Update), and our nn::os
# mutex (src/nn/os/os_sync.cpp) does not hand a lock to a thread waiting for it, so against the
# spinning server thread it got little done: on Linux the loop asked up to 157,000 times and a
# new world took up to 27.7 s to be ready (2.3 s on Windows), and on a Steam Deck the picture
# froze for 6 s, once 54 s, before the loading screen (issue 291). While the world is still
# waiting on its files, the loop now sleeps a millisecond between asks: at most 1.4 s on Linux
# and 0.5 s on Windows in the same test.
d3_patch_source_lines("X/Server/SWorld.cpp"
    [=[void SWorldFlushWorldCreationList()
{
    SGame & tSGame = SGameManager::GameGet();
    while (tSGame.ptSWorldGlobals->listWorldsToCreate.Count() > 0)
        SWorldCreateUpdate(TRUE);]=]
    [=[namespace Blizzard { namespace Process { void Sleep(uint32); } }
void SWorldFlushWorldCreationList()
{
    SGame & tSGame = SGameManager::GameGet();
    while (tSGame.ptSWorldGlobals->listWorldsToCreate.Count() > 0)
    {
        SWorldCreateUpdate(TRUE);
        if (tSGame.ptSWorldGlobals->listWorldsToCreate.Count() > 0)
        {
            SWorld * ptSWorldWaiting = SWorldTryToGet(tSGame.ptSWorldGlobals->listWorldsToCreate.GetHead().idSWorld);
            if (ptSWorldWaiting && ptSWorldWaiting->eCreateStage == SWORLD_CREATE_PRELOADING)
                Blizzard::Process::Sleep(1);
        }
    }]=])

# Pipelines made ahead (Metal only): each shader pass is told to the renderer as it is loaded
# (src/mods/shader_passes.cpp, docs/SHADERS.md).
if(APPLE AND NOT D3_MAC_VULKAN AND NOT D3_DEDICATED_PROBE AND NOT D3_HEADLESS_HOST)
    d3_patch_source_lines("X/Client/Definitions/ShaderDefinition.cpp"
        [=[        GfxShaderStateBlockCreate(pdef, i, tPass.tPostprocessed.ptStateBlock);]=]
        [=[        GfxShaderStateBlockCreate(pdef, i, tPass.tPostprocessed.ptStateBlock);
        void D3ModShaderPassLoaded(const ShaderDefinition *, int32);
        D3ModShaderPassLoaded(pdef, i);]=])
    d3_patch_source_lines("X/Client/Gfx/NX64/NX64NVNEngine.cpp"
        [=[static nvn::ChannelMaskState ChannelMaskStates[2][2];]=]
        [=[static nvn::ChannelMaskState ChannelMaskStates[2][2];
void D3ModPassStates(const RenderParams & tParams, const void ** ppBlend, const void ** ppColor, const void ** ppMask)
{
    *ppBlend = &BlendStates[tParams.eSrcBlendFactor][tParams.eDestBlendFactor][tParams.eBlendOp];
    *ppColor = &ColorStates[tParams.fAlphaBlendEnable ? 1 : 0];
    *ppMask = &ChannelMaskStates[tParams.fColorWriteEnable ? 1 : 0][tParams.fAlphaWriteEnable ? 1 : 0];
}]=])
    list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/shader_passes.cpp")
endif()

# D3_MOD_GRAPHICS (setting graphics): picture improvements, comma-separated. Anisotropic,
# TextureDetail and Sharpen are the renderer's (src/gfx/metal/nvn_metal.mm); these change
# the game, at the next start:
#   Shadows      the shadow map is 2048 texels a side instead of the Switch's 1024, so
#                shadows have sharper edges (the shader's size constant keeps its ratio,
#                twice the map's). The shadow_size setting (Video page's Shadow detail)
#                picks 1024, 2048 or 4096 over it (D3ModShadowSize, settings_game.cpp);
#                4096 takes 320 MB: the Switch's shadows use two 16-bit colour targets;
#   Reflections  the game's reflection setting, which the Switch build hard-codes to off,
#                is on, as on PC (water reflecting the scene). Not yet seen on water.
# Ambient occlusion (SSAO) is not offered: the game can be made to draw it, but the
# Switch's material shaders were built without reading it, so nothing changes.
set(D3_MOD_GRAPHICS "" CACHE STRING "Mod: picture improvements (Anisotropic, TextureDetail, Sharpen, Shadows, Reflections; comma-separated); empty for off")
string(REPLACE "," ";" _gfx_options "${D3_MOD_GRAPHICS}")
# Two placements of 1024 (one per shadow technique); after the first patch the indented
# one is the only 1024 left.
d3_patch_source("X/Client/SubObjectGfx.cpp"
    --replace "            ptSubObjectGlobals->nShadowMapTexWidth = 1024$<SEMICOLON>"
              "            int D3ModShadowSize()$<SEMICOLON> ptSubObjectGlobals->nShadowMapTexWidth = D3ModShadowSize()$<SEMICOLON>"
    --replace "        ptSubObjectGlobals->nShadowMapTexWidth = 1024$<SEMICOLON>"
              "        int D3ModShadowSize()$<SEMICOLON> ptSubObjectGlobals->nShadowMapTexWidth = D3ModShadowSize()$<SEMICOLON>")
d3_patch_source("X/Client/Definitions/PreferencesDefinition.cpp"
    --replace "    case SHADOWPREF_HIGH_SOFT:" "    case SHADOWPREF_HIGH_SOFT: { int D3ModShadowSize()$<SEMICOLON> return D3ModShadowSize() * 2$<SEMICOLON> }"
    --replace "int32 VideoPrefs::GetReflectionQuality() const {"
              "int32 VideoPrefs::GetReflectionQuality() const { if (d3_mod_start_has(\"graphics\", \"Reflections\")) return REFLECTION_QUALITY_MAX$<SEMICOLON>")

# D3_MOD_FILTERS: picture filters (colour looks, vignette, grain, colour fringing, scanlines,
# pixel art, tilt-shift, ambient occlusion, fog, outlines, the Darkening of Tristram's retro
# look, MetalFX upscaling), chosen in the Mods menu (the filter_* settings). src/mods/filters.cpp
# is called once the 3D picture is in the swap chain and before the HUD is drawn, and the
# Metal renderer draws the filters.
set(D3_MOD_FILTERS "" CACHE STRING "Mod: picture filters (unused: they are chosen in the game's Mods menu)")
d3_patch_source("X/Client/CGame.cpp"
    --replace "        PostFXFilterRender(GlobalSNOGet(GLOBALSNO_POSTFX_UPSCALE_SHADER), snoFXAAResult)$<SEMICOLON>"
              "        PostFXFilterRender(GlobalSNOGet(GLOBALSNO_POSTFX_UPSCALE_SHADER), snoFXAAResult)$<SEMICOLON> { void D3ModFsr3Upscale(RWindow &, const IRect2D &, SNO)$<SEMICOLON> D3ModFsr3Upscale(tRWindow, rectViewport3D, snoFXAAResult)$<SEMICOLON> void D3ModSceneFilters(RWindow &, const IRect2D &)$<SEMICOLON> D3ModSceneFilters(tRWindow, rectViewport3D)$<SEMICOLON> }")
d3_patch_source("X/Client/Weather.cpp"
    --replace "void Weather::Update("
              "SNO D3ModFiltersWeather(SNO)$<SEMICOLON> void Weather::Update("
    --replace "    SNO snoWeatherToUse = GetWeatherToUse(tRWindow)$<SEMICOLON>"
              "    SNO snoWeatherToUse = D3ModFiltersWeather(GetWeatherToUse(tRWindow))$<SEMICOLON>")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/filters.cpp")

# D3_MOD_FXAA (setting fxaa, on unless set empty or 0): the game's own anti-aliasing, the
# console FXAA pass PostFXFSAA runs over the 3D picture every frame. Off, the picture goes to
# the window texture as drawn: sharper, with jagged edges, as with MSAA (setting msaa, which
# the Vulkan renderer draws, src/gfx/vulkan/nvn_vulkan.cpp) or a big render size it needs
# no smoothing after.
set(D3_MOD_FXAA "1" CACHE STRING "Mod: the game's FXAA; 1 for on (the default), empty or 0 for off")
d3_patch_source("X/Client/PostFX.cpp"
    --replace "    snoFXAASource = tRWindow.GetDefaultColorTarget()$<SEMICOLON>"
              "    snoFXAASource = tRWindow.GetDefaultColorTarget()$<SEMICOLON> { bool D3ModFsr3Active()$<SEMICOLON> if (!d3_mod_on(\"fxaa\") || D3ModFsr3Active()) return snoFXAASource$<SEMICOLON> }")

# fsr3 (setting, Vulkan renderer only, experimental): AMD FSR 3 upscaling. src/mods/fsr3.cpp draws
# the 3D picture smaller (in the top-left part of its targets, as the Switch's variable
# resolution does), with the main camera's projection jittered by a fraction of a pixel each
# frame, and has the renderer (src/gfx/vulkan/vk_fsr3.cpp) build the full-size picture once the
# game has stretched it over the window texture (the patch on the upscale line above). The
# game's FXAA is skipped while it runs (the fxaa patch above).
d3_patch_source("X/Client/CGame.cpp"
    --replace "    sSceneDraw(tRWindow, rectViewport3D, rgbaSkyColor)$<SEMICOLON>"
              "    { void D3ModFsr3Viewport(RWindow &, IRect2D &)$<SEMICOLON> D3ModFsr3Viewport(tRWindow, rectViewport3D)$<SEMICOLON> }@D3_PATCH_NEWLINE@    sSceneDraw(tRWindow, rectViewport3D, rgbaSkyColor)$<SEMICOLON>")
d3_patch_source("X/Client/Camera/CameraManager.cpp"
    --replace "        GfxProjectionMatrixSet(cam.mProjection)$<SEMICOLON>"
              "        { const Matrix4x4 & D3ModFsr3Projection(int32, const Matrix4x4 &)$<SEMICOLON> GfxProjectionMatrixSet(D3ModFsr3Projection(nCameraIndex, cam.mProjection))$<SEMICOLON> }")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/fsr3.cpp")

# dynamic_res (setting, off unless set; dynamic_res_min the smallest size in percent): the
# Switch's own variable resolution, which draws the 3D picture smaller when the GPU falls
# behind. src/mods/dynamic_res.cpp gives its controller the GPU's real frame time (the game's
# GPU timers read the CPU's recording time with our renderers) and a target that follows the
# frame cap instead of the Switch's 60 frames a second.
d3_patch_source("X/Client/CGame.cpp"
    --replace "    tData.VariableResHistoryUs[tData.dwVariableResFrameIndex % 8] = gptGFXAPI->DeviceFrameTimeUs()$<SEMICOLON>"
              "    uint32_t D3ModGpuFrameUs(uint32_t)$<SEMICOLON> tData.VariableResHistoryUs[tData.dwVariableResFrameIndex % 8] = D3ModGpuFrameUs(gptGFXAPI->DeviceFrameTimeUs())$<SEMICOLON>"
    --replace "    tData.dwAvgHistoryUs = dwTotalUs / Math::Max(dwCount, 1u)$<SEMICOLON>"
              "    tData.dwAvgHistoryUs = dwTotalUs / Math::Max(dwCount, 1u)$<SEMICOLON> { void D3ModVariableResTarget(uint32_t *, uint32_t *, float *, float, uint32_t)$<SEMICOLON> D3ModVariableResTarget(&tData.dwMinUs, &tData.dwMaxUs, &tData.flMinPercent, tData.flPercent, tData.dwAvgHistoryUs)$<SEMICOLON> }")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/dynamic_res.cpp")

# D3_MOD_CAMERA_DISTANCE=1.5 (setting camera_distance) pulls the in-game camera back to that
# multiple of its normal distance from the hero, along the same line of sight. Only the
# view is moved: the camera position the game keeps for its own follow logic is unchanged.
set(D3_MOD_CAMERA_DISTANCE "" CACHE STRING "Mod: multiply the camera's distance from the hero by this number (empty: unchanged)")
d3_patch_source("X/Client/Camera/ConsoleViewController.cpp"
    --replace "csThis.transform.Set(csThis.wvLookFrom, csThis.wvLookAt, cgwvZAxis);"
              "{ const float flModK = d3_mod_float(\"camera_distance\", 1.0f)$<SEMICOLON> Vector3D wvModFrom = csThis.wvLookFrom$<SEMICOLON> wvModFrom.x = csThis.wvLookAt.x + (csThis.wvLookFrom.x - csThis.wvLookAt.x) * flModK$<SEMICOLON> wvModFrom.y = csThis.wvLookAt.y + (csThis.wvLookFrom.y - csThis.wvLookAt.y) * flModK$<SEMICOLON> wvModFrom.z = csThis.wvLookAt.z + (csThis.wvLookFrom.z - csThis.wvLookAt.z) * flModK$<SEMICOLON> csThis.transform.Set(wvModFrom, csThis.wvLookAt, cgwvZAxis)$<SEMICOLON> }")

# D3_MOD_TARGET_MARKER (setting target_marker, issue #55): how the targeted enemy is shown:
# outline (the game's own, also when unset), marker (the local co-op arrow above the target,
# also with one player, and no outline), both, or none. src/mods/target_marker.cpp reads it.
set(D3_MOD_TARGET_MARKER "" CACHE STRING "Mod: how the targeted enemy is shown: outline, marker, both or none (empty: outline)")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/target_marker.cpp")
# The outline: hostile actors leave the highlight layer (and its occluded silhouette).
d3_patch_source_lines("X/Client/RActors/RActorGfx.cpp"
    "        return ACDCanBeHighlighted(ptACD);"
    "        { int D3ModTargetMarker(); if (!(D3ModTargetMarker() & 1) && RActorIsHostile(ptOwnerRActor)) { return FALSE; } }
        return ACDCanBeHighlighted(ptACD);")
# The red selection light on a highlighted hostile actor goes with the outline.
d3_patch_source_lines("X/Client/RActors/RActors.cpp"
    "        tRActor.snoIrradianceTexHighlight = GlobalSNOGet(fIsHostile ? GLOBALSNO_SELECTION_HOSTILE_IRRADIANCE_TEXTURE : GLOBALSNO_SELECTION_IRRADIANCE_TEXTURE);"
    "        int D3ModTargetMarker();
        if (!fIsHostile || (D3ModTargetMarker() & 1))
        tRActor.snoIrradianceTexHighlight = GlobalSNOGet(fIsHostile ? GLOBALSNO_SELECTION_HOSTILE_IRRADIANCE_TEXTURE : GLOBALSNO_SELECTION_IRRADIANCE_TEXTURE);")
# The marker: the game shows it only with two or more local players. The function is declared
# at the top of the file, as the code using it is inside namespace UIHUD::Console.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleHUD.cpp"
    [=[#include "../../../../BlizzardCore/Include/Blizzard/Types.h"]=]
    [=[#include "../../../../BlizzardCore/Include/Blizzard/Types.h"
int D3ModTargetMarker();  // src/mods/target_marker.cpp]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleHUD.cpp"
    "    if (bApply && (PlayerGetLocalPlayerCount() < 2 || RActorIsHidden(ptRActor))) {"
    "    const int nD3ModMarker = D3ModTargetMarker();
    if (bApply && ((PlayerGetLocalPlayerCount() < 2 ? !(nD3ModMarker & 2) : nD3ModMarker == 0) || RActorIsHidden(ptRActor))) {")

# Buff countdown (issue #149, src/mods/mod_rows.h, src/mods/options_page.inc): remaining
# seconds above buff icons, switched in Options > Mods: HUD. The timer data and the file's
# unused m_idText slot are already in the decomp; no gameplay rules change.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleHUD.cpp"
    [=[#include "../UIInit.h"]=]
    [=[#include "../UIInit.h"
#include "../Controls/UITextControl.h"
#include "../../../Common/GlobalSNO.h"
#include <time.h>
extern "C" CRefString D3ModSkillIconName(const char *);
SNO RActorGetLevelArea(RActorID idRActor);
RActorID LocalPlayerRActorGet();
CRefString LevelAreaGetLocalizedName(SNO snoLevelArea);
int32 GameGetHandicapLevel();
int32 GameGetMonsterLevel();
extern const UIID cgUIIDNormalLayer;
extern UIID UIWND_PAUSE_CONSOLE;
extern UIID UILIST_PAUSE_CONSOLE;
const UIID & UI_GetControllerFocus();
extern "C" void D3ModCornerSetIds(UIID, UIID);
#include "../../../Common/UserInterface/FontDefinition.h"
RGBAColor FontGetColorForFontSpecifier(FontSpecifier eFS, BOOL fIgnorePlayerOverrides);
BOOL GameIsPaused();
BOOL GameIsSoftPaused();]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleHUD.cpp"
    [=[            UI_GetTimerFromID(idTimer).SetReverseColor(TRUE);
            tHIndicator.SetTimerId(idTimer);
        }]=]
    [=[            UI_GetTimerFromID(idTimer).SetReverseColor(TRUE);
            tHIndicator.SetTimerId(idTimer);
        }
        if (d3_mod_on("buff_countdown")) {
            TextCreationParams tCountdownParams(UIT_TEXT, "buffcountdown", idBuffIndicator);
            tCountdownParams.snoFont = GlobalSNOGet(GLOBALSNO_FONT_SANS_SERIF);
            tCountdownParams.nFontSize = 12;
            // ShrinkToFit resets m_nFontSize to the original on every text update; turn it off
            // so the per-value font size set in the update loop is kept.
            tCountdownParams.fShrinkToFit = FALSE;
            tCountdownParams.eJustifyHorizontal = UIJH_CENTER;
            const char * szCountdownColor = d3_mod_str("buff_countdown_color");
            tCountdownParams.rgbaText = (szCountdownColor && szCountdownColor[0] == 'g') ? crgbaUIGold : RGBAColor(255, 255, 255, 255);
            tCountdownParams.rgbaDropShadow = RGBAColor(0, 0, 0, 255);
            tCountdownParams.fUseDropShadow = TRUE;
            // With more than seven buffs the second row sits above the first for players 1/2,
            // covering the numbers of the first row. Lift those numbers above the second row.
            float flCountdownLift = 0.0f;
            if (nSlot < 2 && nBuffIndex < BUFF_SLOTS_PER_ROW) {
                int32 nBuffCount = 0;
                for (int32 i = 0; i < BUFF_SLOT_COUNT; i++) {
                    const eBuffType eBuffTypeHere = tMPSlot.tLocal.arCurrentBuffs[i].eType;
                    if (eBuffTypeHere != BUFF_TYPE_NONE && eBuffTypeHere != BUFF_TYPE_DEBUFF) nBuffCount++;
                }
                if (nBuffCount > BUFF_SLOTS_PER_ROW) flCountdownLift = clipRect.Height() + BUFF_HEIGHT_OFFSET;
            }
            Vector2D vecCountdownTL(clipRect.left - 4.0f, clipRect.top - 20.0f - flCountdownLift);
            Vector2D vecCountdownDim(clipRect.Width() + 8.0f, 20.0f);
            if (d3_mod_on("buff_countdown_inside")) {
                vecCountdownTL = Vector2D(clipRect.left, clipRect.top);
                vecCountdownDim = Vector2D(clipRect.Width(), clipRect.Height());
            }
            UIID idCountdown = CreateControl<UIText, TextCreationParams>(tCountdownParams, vecCountdownTL, vecCountdownDim);
            UIText & tCountdownText = UI_GetTextFromID(idCountdown);
            tCountdownText.SetIgnoresClipping(TRUE);
            tCountdownText.SetText(CRefString().Format(""), FALSE);
            tHIndicator.m_idText = idCountdown;
        }]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleHUD.cpp"
    [=[                UIID timerID = tHIndicator.m_idTimer;
                if (timerID != GetUIIDNone()) {
                    UITimer & tTimer = UI_GetTimerFromID(tHIndicator.m_idTimer);
                    tTimer.SetTimer(nDelta, dwEndTick);
                }]=]
    [=[                UIID timerID = tHIndicator.m_idTimer;
                if (timerID != GetUIIDNone()) {
                    UITimer & tTimer = UI_GetTimerFromID(tHIndicator.m_idTimer);
                    tTimer.SetTimer(nDelta, dwEndTick);
                }
            if (d3_mod_on("buff_countdown")) {
                UIID idCountdownText = tHIndicator.m_idText;
                if (idCountdownText == GetUIIDNone()) {
                    // A buff that was already running when the mod was turned on has no text yet.
                    Rect2D rectNewText;
                    tHIndicator.GetClippingRect(rectNewText);
                    TextCreationParams tNewParams(UIT_TEXT, "buffcountdown", tInfo.tLocal.arCurrentBuffs[nDisplayIndex].idBuffIndicator);
                    tNewParams.snoFont = GlobalSNOGet(GLOBALSNO_FONT_SANS_SERIF);
                    tNewParams.nFontSize = 12;
                    tNewParams.fShrinkToFit = FALSE;
                    tNewParams.eJustifyHorizontal = UIJH_CENTER;
                    const char * szNewColor = d3_mod_str("buff_countdown_color");
                    tNewParams.rgbaText = (szNewColor && szNewColor[0] == 'g') ? crgbaUIGold : RGBAColor(255, 255, 255, 255);
                    tNewParams.rgbaDropShadow = RGBAColor(0, 0, 0, 255);
                    tNewParams.fUseDropShadow = TRUE;
                    idCountdownText = CreateControl<UIText, TextCreationParams>(tNewParams,
                        Vector2D(rectNewText.left - 4.0f, rectNewText.top - 20.0f),
                        Vector2D(rectNewText.Width() + 8.0f, 20.0f));
                    UI_GetTextFromID(idCountdownText).SetIgnoresClipping(TRUE);
                    tHIndicator.m_idText = idCountdownText;
                }
                if (idCountdownText != GetUIIDNone()) {
                    UIText & tCountdownText = UI_GetTextFromID(idCountdownText);
                    Rect2D rectCountdownIcon;
                    tHIndicator.GetClippingRect(rectCountdownIcon);
                    const int32 nSlotHere = PlayerGetHUDSlot(ptPlayer);
                    bool bInsideHere = d3_mod_on("buff_countdown_inside") != 0;
                    if (!bInsideHere && nSlotHere < 2 && nDisplayIndex < BUFF_SLOTS_PER_ROW) {
                        // A second-row icon sits above this column, so put this timer inside it.
                        int32 nColumn = nDisplayIndex % BUFF_SLOTS_PER_ROW;
                        if (nSlotHere % 2 == 1) nColumn = BUFF_SLOTS_PER_ROW - 1 - nColumn;
                        for (int32 j = BUFF_SLOTS_PER_ROW; j < BUFF_SLOT_COUNT; j++) {
                            const eBuffType eTypeHere2 = tInfo.tLocal.arCurrentBuffs[j].eType;
                            if (eTypeHere2 == BUFF_TYPE_NONE || eTypeHere2 == BUFF_TYPE_DEBUFF) continue;
                            int32 nColumn2 = j % BUFF_SLOTS_PER_ROW;
                            if (nSlotHere % 2 == 1) nColumn2 = BUFF_SLOTS_PER_ROW - 1 - nColumn2;
                            if (nColumn2 == nColumn) { bInsideHere = true; break; }
                        }
                    }
                    Rect2D rectCountdown = rectCountdownIcon;
                    if (!bInsideHere) {
                        float flCountdownLift2 = 0.0f;
                        if (nSlotHere < 2 && nDisplayIndex < BUFF_SLOTS_PER_ROW) {
                            int32 nBuffCount2 = 0;
                            for (int32 i = 0; i < BUFF_SLOT_COUNT; i++) {
                                const eBuffType eTypeHere2 = tInfo.tLocal.arCurrentBuffs[i].eType;
                                if (eTypeHere2 != BUFF_TYPE_NONE && eTypeHere2 != BUFF_TYPE_DEBUFF) nBuffCount2++;
                            }
                            if (nBuffCount2 > BUFF_SLOTS_PER_ROW) flCountdownLift2 = rectCountdownIcon.Height() + BUFF_HEIGHT_OFFSET;
                        }
                        rectCountdown.left -= 4.0f;
                        rectCountdown.top -= 20.0f + flCountdownLift2;
                        rectCountdown.right += 4.0f;
                        rectCountdown.bottom = rectCountdownIcon.top - flCountdownLift2;
                    }
                    UI_GetWindowFromID(idCountdownText).SetWindowRect(rectCountdown);
                    const char * szCountdownColor = d3_mod_str("buff_countdown_color");
                    tCountdownText.SetTextColor((szCountdownColor && szCountdownColor[0] == 'g') ? crgbaUIGold : RGBAColor(255, 255, 255, 255));
                    if (!bInfinite && nTimeLeft > 0) {
                        int32 nSeconds = (nTimeLeft + 60 - 1) / 60;
                        // 11 snaps to the same font point-size entry as 12; 9 is a real smaller entry.
                        tCountdownText.SetFontSize(bInsideHere && nSeconds >= 100 ? 9 : 12);
                        tCountdownText.SetText(CRefString().Format("%ds", nSeconds), FALSE);
                    } else {
                        tCountdownText.SetFontSize(12);
                        tCountdownText.SetText(CRefString().Format(""), FALSE);
                    }
                }
            } else {
                UIID idCountdownText = tHIndicator.m_idText;
                if (idCountdownText != GetUIIDNone()) UI_GetTextFromID(idCountdownText).SetText(CRefString().Format(""), FALSE);
            }]=])

# D3_MOD_CHASE_CAMERA=1 (setting chase_camera): F4 switches to a camera behind and above the
# hero (a third-person chase view) and back. src/mods/chase_camera.cpp replaces the console
# camera's view once ConsoleViewController has made it; the game's own camera state is left alone.
set(D3_MOD_CHASE_CAMERA "" CACHE STRING "Mod: a chase camera behind the hero on F4; 1 to turn on, empty for off")
d3_patch_source("X/Client/Camera/ConsoleViewController.cpp"
    --replace "    csThis.transform.q *= csThis.qPostTransformRotation$<SEMICOLON>"
              "    csThis.transform.q *= csThis.qPostTransformRotation$<SEMICOLON> { void D3ModChaseCamera(CameraState &)$<SEMICOLON> D3ModChaseCamera(csThis)$<SEMICOLON> }")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/chase_camera.cpp")

# Smooth actor motion above 60 frames a second. The game moves actors 60 times a second and
# draws each one part way from its last place to its new one (CActorMovement::Interpolate),
# timing that against the client clock. The tick and that clock are not in step, so a drawn
# actor covered most of each step on the first frame of a tick and then stood still: at 144
# frames a second the hero moved 0.35, 0.01, 0.30, 0.07 a frame instead of an even 0.15, which
# reads as judder or a double image while the camera glides. The game clock knows exactly how
# far the next tick is along (the time it has counted but not yet spent on a tick), so the
# interpolation uses that: each actor is drawn that fraction of the way through its latest
# step. What is drawn is up to one tick (17 ms) behind the game's own positions, as the
# interpolation intends; the game's positions themselves are unchanged.
d3_patch_source("X/Client/Movement/CActorMovement.cpp"
    --replace "float flActualTime = CGameGetClientTime()$<SEMICOLON>"
              "const GameClock & tModClock = CGameGet().tClientClock$<SEMICOLON> float flActualTime = ((float)CGameGetClientTicks() - 1.0f + Math::Pin((float)(tModClock.dwUsedClockTime - tModClock.dwUsedGameTime) * (float)tModClock.dwLastTicksPerSec / (float)GAME_CLOCK_TICKS_PER_SECOND, 0.0f, 1.0f)) * (1.0f / 60.0f)$<SEMICOLON>")

# D3_MOD_SEASON=<n> (setting season, at the next start) makes a season active without the
# online service. Normally the season's number and state arrive from the servers; here they
# start out as "season <number>, active", the game is told the season data has arrived, and
# the check made with the server when a seasonal hero is created answers yes.
# Seasonal content repeats every 12 seasons in this version's data (the season cycle
# length in the achievements file); 14 to 37 also pick that season's theme (D3_MOD_THEME=Season).
set(D3_MOD_SEASON "" CACHE STRING "Mod: make this season number active offline (empty: no season)")
if(D3_MOD_SEASON AND NOT D3_MOD_SEASON MATCHES "^[0-9]+$")
    message(FATAL_ERROR "D3_MOD_SEASON must be a season number")
endif()
# D3_MOD_SEASON_ROTATE=<days> (setting season_rotate: 15, 30, 60 or 90) starts a new season
# by itself every so many days, at a start of the game: src/host/mod_settings.cpp moves the
# season setting on before the game reads it (the calendar is in src/host/season_rotation.h).
set(D3_MOD_SEASON_ROTATE "" CACHE STRING "Mod: start a new offline season every this many days (empty: off)")
if(D3_MOD_SEASON_ROTATE AND NOT D3_MOD_SEASON_ROTATE MATCHES "^[0-9]+$")
    message(FATAL_ERROR "D3_MOD_SEASON_ROTATE must be a number of days")
endif()
set(_season "d3_mod_start_int(\"season\", 0)")
d3_patch_source("X/Common/OnlineService/OnlineService.cpp"
    --replace "DEFAULT_SEASON_NUM = 1$<SEMICOLON>" "DEFAULT_SEASON_NUM = ${_season} > 0 ? ${_season} : 1$<SEMICOLON>"
    --replace "DEFAULT_SEASON_STATE = 0$<SEMICOLON>" "DEFAULT_SEASON_STATE = ${_season} > 0 ? 1 : 0$<SEMICOLON>")
d3_patch_source("X/Client/Console/LobbyService.cpp"
    --replace "blz::atomic_bool sbSeasonsInitialized(false)$<SEMICOLON>" "blz::atomic_bool sbSeasonsInitialized(${_season} > 0)$<SEMICOLON>"
    --replace "::execute>(pfnCallback, FALSE))$<SEMICOLON>" "::execute>(pfnCallback, ${_season} > 0 ? TRUE : FALSE))$<SEMICOLON>")
# A season's end leaves its stash items in the Mailbox's Season Cache tab, which offline could
# not be opened: the Mailbox starts on its mail tab, and that tab's "sign in" box closes the
# Mailbox. Offline, outside a seasonal game, it opens on the Season Cache (src/mods/season_cache.cpp).
d3_patch_source_lines("X/Client/Network/ClientMessageReceive.cpp"
    "                Console::Screens::OpenToScreen(Console::Screens::MAIL_SCREEN_SET, 0, ptHeader->nControllerIndex, FALSE);"
    "                int D3ModMailboxScreen(int, int);
                const BOOL bD3ModSeasonal = (sgtAppGlobals.dwGameCreateParamFlags & (1 << GAMECREATEPARAM_SEASON)) != 0;
                const int nD3ModScreen = D3ModMailboxScreen(ptHeader->nControllerIndex, bD3ModSeasonal);
                if (nD3ModScreen == 1)
                    Console::Screens::EnableScreen(Console::Screens::MAIL_SCREEN_SET, 1, TRUE);
                Console::Screens::OpenToScreen(Console::Screens::MAIL_SCREEN_SET, nD3ModScreen, ptHeader->nControllerIndex, FALSE);")
d3_patch_source_lines("X/Client/UserInterface/Console/ConsoleScreenManager.cpp"
    "    UIMail::Console::OpenForController( nControllerOpening );"
    "    extern int gnD3ModMailboxScreen;
    if (gnD3ModMailboxScreen == 0)
        UIMail::Console::OpenForController( nControllerOpening );
    gnD3ModMailboxScreen = 0;")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/season_cache.cpp")
# Starting a seasonal game warns that players not signed in online miss the leaderboards;
# offline there are none, so the check is skipped.
d3_patch_source("X/Client/UserInterface/Console/UIConsoleMainMenu.cpp"
    --replace "                !sVerifyAllLocalPlayersSignedInOnline(nProfileUserIdx))"
              "                ${_season} <= 0 && !sVerifyAllLocalPlayersSignedInOnline(nProfileUserIdx))")
# Leaderboards offline (issue #221). The game opens Leaderboards only for a player signed in
# online, which the port never is, so the pause menu's entry stayed grey in a seasonal game and
# the main menu's More list left it out. Its Conquests tab needs no server: it lists the
# season's conquests from the game's own challenge data, with each one's details. The pause
# entry is always open (the game lists it only in seasonal and Challenge Rift games); the main
# menu shows it while a season is active (the season mod). Offline, the leaderboard requests
# answer at once with "not connected", so the lists show no entries rather than waiting on
# Blizzard's servers, and the game shows no error for that.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsolePause.cpp" [=[            case BANNER:
                return FALSE;
            case NETWORK_SETTINGS:
                return bIsPrimaryHost;
            case LEADERBOARDS:
                return ::Console::GamerProfile::IsSignedInOnline(::Console::GamerProfile::GetPrimaryProfileUserIndex());]=] [=[            case BANNER:
                return FALSE;
            case NETWORK_SETTINGS:
                return bIsPrimaryHost;
            case LEADERBOARDS:
                return TRUE;]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsolePause.cpp" [=[                return bIsPrimaryHost && !bIsHardcore;
            }
            case NETWORK_SETTINGS:
                return bIsPrimaryHost;
            case LEADERBOARDS:
                return ::Console::GamerProfile::IsSignedInOnline(::Console::GamerProfile::GetPrimaryProfileUserIndex());]=] [=[                return bIsPrimaryHost && !bIsHardcore;
            }
            case NETWORK_SETTINGS:
                return bIsPrimaryHost;
            case LEADERBOARDS:
                return TRUE;]=])
set(_d3_leaderboards_open [=[(::Console::GamerProfile::IsSignedInOnline(::Console::GamerProfile::GetPrimaryProfileUserIndex()) || (::Console::Online::IsSeasonsInitialized() && OnlineService::GetSeasonState() == OnlineService::SEASON_STATE_ACTIVE))]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleMainMenu.cpp" [=[    case OPTION_LEADERBOARDS:
        if (eMenuLevel == MenuLevel::MORE)
        {
            if (::Console::GamerProfile::IsSignedInOnline(::Console::GamerProfile::GetPrimaryProfileUserIndex()))]=] "    case OPTION_LEADERBOARDS:
        if (eMenuLevel == MenuLevel::MORE)
        {
            if ${_d3_leaderboards_open}")
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleMainMenu.cpp" [=[        case OPTION_LEADERBOARDS:
        {
            if (::Console::GamerProfile::IsSignedInOnline(::Console::GamerProfile::GetPrimaryProfileUserIndex()))]=] "        case OPTION_LEADERBOARDS:
        {
            if ${_d3_leaderboards_open}")
set(_d3_lb_offline "if (!GamerProfile::IsSignedInOnline(nUserIndex)) { ProcessLeaderboardResults(nUserIndex, pfnCallback, LeaderboardResult::FAILED_NOT_CONNECTED, blz::vector<LeaderboardStatsInfo>())$<SEMICOLON> return$<SEMICOLON> }")
foreach(_read ReadStatsByEntityId ReadStatsByPivot ReadStatsByRank ReadMetadata)
    d3_patch_source("X/Client/Console/LobbyService.cpp"
        --replace "    ScopedNetworkThreadLock tLock$<SEMICOLON>@D3_PATCH_NEWLINE@    LobbyService::Get(nUserIndex)->Leaderboard${_read}("
                  "    ${_d3_lb_offline}@D3_PATCH_NEWLINE@    ScopedNetworkThreadLock tLock$<SEMICOLON>@D3_PATCH_NEWLINE@    LobbyService::Get(nUserIndex)->Leaderboard${_read}(")
endforeach()
d3_patch_source("X/Client/Console/LobbyService.cpp"
    --replace "    BatchResults * ptBatcher = new BatchResults(nUserIndex, pfnCallback)$<SEMICOLON>"
              "    ${_d3_lb_offline}@D3_PATCH_NEWLINE@    BatchResults * ptBatcher = new BatchResults(nUserIndex, pfnCallback)$<SEMICOLON>")
# Conquests with no conquest in the list (issue #273). The game builds the Conquests ring's
# list from the season's conquests, then reads entry N for ring icon N with no check, as it
# never opened Leaderboards outside a season online. Offline it opens without the season's
# online data (above); when the list comes out empty, R1 to Conquests reads past its end,
# gets no definition and crashes (read at 0x38). Every reader of the
# list now goes through one checked lookup: an icon with no conquest shows a blank
# description and no details, and asks for leaderboard 0, which offline answers "not
# connected" at once ("No entries found.") instead of leaving "Retrieving Data..." up.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleLeaderboards.cpp" [=[void UpdateConquestDescription(int32 nSelectedCategory)
{
    const OnlineService::AchievementDefinition * ptAchievementDefinition = sgtAppGlobals.ptAchievements->GetAchievementDefinition(sgtUILeaderboardData.arConquestAchievementIds[nSelectedCategory]);]=] [=[static const OnlineService::AchievementDefinition * sD3ConquestDefinition(int32 nIndex)
{
    if (nIndex < 0 || (size_t)nIndex >= sgtUILeaderboardData.arConquestAchievementIds.size())
        return NULL;
    return sgtAppGlobals.ptAchievements->GetAchievementDefinition(sgtUILeaderboardData.arConquestAchievementIds[nIndex]);
}

void UpdateConquestDescription(int32 nSelectedCategory)
{
    const OnlineService::AchievementDefinition * ptAchievementDefinition = sD3ConquestDefinition(nSelectedCategory);
    if (ptAchievementDefinition == NULL)
    {
        UI_GetTextFromID(UITEXT_CONSOLE_LEADERBOARDS_CONQUESTS_DESCRIPTION_TEXT).SetText("", FALSE);
        UI_GetTextFromID(UITEXT_CONSOLE_LEADERBOARDS_CONQUESTS_DESCRIPTION_VALUE).SetText("", FALSE);
        return;
    }]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleLeaderboards.cpp" [=[        const OnlineService::AchievementDefinition * ptAchievementDefinition = sgtAppGlobals.ptAchievements->GetAchievementDefinition(sgtUILeaderboardData.arConquestAchievementIds[nIndex]);
        return StringListFetch(ptAchievementDefinition->m_pszNameKey);]=] [=[        const OnlineService::AchievementDefinition * ptAchievementDefinition = sD3ConquestDefinition(nIndex);
        if (ptAchievementDefinition != NULL)
            return StringListFetch(ptAchievementDefinition->m_pszNameKey);]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleLeaderboards.cpp" [=[        const OnlineService::AchievementDefinition * ptAchievementDefinition = tAchievements.GetAchievementDefinition(sgtUILeaderboardData.arConquestAchievementIds[nIndex]);
        sUpdateConquestDetails(ptAchievementDefinition->m_id);]=] [=[        const OnlineService::AchievementDefinition * ptAchievementDefinition = sD3ConquestDefinition(nIndex);
        (void)tAchievements;
        if (ptAchievementDefinition != NULL)
            sUpdateConquestDetails(ptAchievementDefinition->m_id);]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleLeaderboards.cpp" [=[        tKey.m_scope = LP_SEASONAL;
        tKey.m_id = sgtUILeaderboardData.arConquestAchievementIds[nIndex];]=] [=[        tKey.m_scope = LP_SEASONAL;
        tKey.m_id = sD3ConquestDefinition(nIndex) != NULL ? sgtUILeaderboardData.arConquestAchievementIds[nIndex] : 0;]=])

# D3_MOD_EXIT_GAME (on unless set OFF) adds Exit Game to the bottom of the main menu, so
# the game can be left from full screen. The Switch build has an unused entry for this,
# "Quit Demo" for store demo units, already with an "Are you sure you want to quit?" box:
# the patch shows it on the main menu, labels it with the PC's "Exit Game" text, and makes
# OK send the exit request that closing the window sends (src/nn/oe/oe.cpp), so the hero
# is saved before the game ends.
option(D3_MOD_EXIT_GAME "Mod: an Exit Game entry on the main menu" ON)
if(D3_MOD_EXIT_GAME)
    message(STATUS "Mod: Exit Game on the main menu")
    d3_patch_source("X/Client/UserInterface/Console/UIConsoleMainMenu.cpp"
        --replace "        return nItem == OPTION_CONTINUE$<SEMICOLON>"
                  "        return nItem == OPTION_CONTINUE$<SEMICOLON> } if (nItem == OPTION_QUIT_DEMO) { return eMenuLevel == MenuLevel::MAIN$<SEMICOLON>"
        --replace "case OPTION_QUIT_DEMO: return StringListFetch(\"ConsoleDemo:QuitDemo\")$<SEMICOLON>"
                  "case OPTION_QUIT_DEMO: return StringListFetch(\"H2OLayout:ExitGame\")$<SEMICOLON>"
        --replace "void sOnQuitDemoWarningAccepted(int32 nControllerIndex, const UIID &)"
                  "extern \"C\" void D3ModRequestExit()$<SEMICOLON> void sOnQuitDemoWarningAccepted(int32 nControllerIndex, const UIID &)"
        --replace "    ::Console::Screens::OpenToScreen(29, FALSE, nControllerIndex, FALSE)$<SEMICOLON>"
                  "    D3ModRequestExit()$<SEMICOLON>")
endif()

# "Mods" on the main menu, below Options, opens the mod categories (Options' Mods pages). The
# dev menu (src/mods/designer_menu.inc) keeps its old slot above Exit Game, now called
# "Designer Menu": the unused Help entry (OPTION_HELP), with Install (OPTION_INSTALL) for Mods.
# F8 opens the dev menu too, in a game.
d3_patch_source("X/Client/UserInterface/Console/UIConsoleMainMenu.cpp"
    --replace "    case OPTION_HELP: return StringListFetch(\"Console:Help\")$<SEMICOLON>"
              "    case OPTION_HELP: return \"Designer Menu\"$<SEMICOLON> case OPTION_INSTALL: return \"Mods\"$<SEMICOLON>"
    --replace "    case OPTION_QUIT_DEMO:@D3_PATCH_NEWLINE@    case OPTION_HELP:@D3_PATCH_NEWLINE@"
              "    case OPTION_QUIT_DEMO:@D3_PATCH_NEWLINE@"
    --replace "    case OPTION_UNLOCK_FULL_GAME:@D3_PATCH_NEWLINE@    case OPTION_IMPORT_SAVE:"
              "    case OPTION_HELP: return eMenuLevel == MenuLevel::MAIN && d3_mod_menu_ready()$<SEMICOLON>@D3_PATCH_NEWLINE@    case OPTION_INSTALL: return eMenuLevel == MenuLevel::MAIN$<SEMICOLON>@D3_PATCH_NEWLINE@    case OPTION_UNLOCK_FULL_GAME:@D3_PATCH_NEWLINE@    case OPTION_IMPORT_SAVE:"
    --replace "        if (ItemShouldBeVisible(eMenuLevel, nItem))"
              "        if (nItem == OPTION_QUIT_DEMO && ItemShouldBeVisible(eMenuLevel, OPTION_HELP)) m_menuItems.push_back((int)OPTION_HELP)$<SEMICOLON> if (nItem != OPTION_HELP && nItem != OPTION_INSTALL && ItemShouldBeVisible(eMenuLevel, nItem))"
    --replace "            m_menuItems.push_back((int)nItem)$<SEMICOLON>"
              "            m_menuItems.push_back((int)nItem)$<SEMICOLON> if (nItem == OPTION_OPTIONS && ItemShouldBeVisible(eMenuLevel, OPTION_INSTALL)) m_menuItems.push_back((int)OPTION_INSTALL)$<SEMICOLON>"
    # Reuse the original Help and Install cases: Help is the Designer Menu (dev menu),
    # Install is Mods.
    --replace "        case OPTION_HELP:@D3_PATCH_NEWLINE@        case OPTION_INSTALL:@D3_PATCH_NEWLINE@            break$<SEMICOLON>"
              "        case OPTION_HELP: { d3_mod_open_menu(nControllerIndex)$<SEMICOLON> break$<SEMICOLON> }@D3_PATCH_NEWLINE@        case OPTION_INSTALL: { D3ModOpenModsMenu(nControllerIndex, 0)$<SEMICOLON> break$<SEMICOLON> }@D3_PATCH_NEWLINE@"
    --replace "    case OPTION_INSTALL: return StringListFetch(\"Console:Install\")$<SEMICOLON>"
              "    // OPTION_INSTALL is the Mods entry on the main menu."
    --replace "    case OPTION_QUIT_DEMO:@D3_PATCH_NEWLINE@    case OPTION_INSTALL:@D3_PATCH_NEWLINE@        break$<SEMICOLON>"
              "    case OPTION_QUIT_DEMO:@D3_PATCH_NEWLINE@        break$<SEMICOLON>")

# On the pause menu the old Mods entry above Quit is the developer menu: call it Designer
# Menu, and add a new Mods entry below Options that opens the mod categories.
d3_patch_source("X/Client/UserInterface/Console/UIConsolePause.cpp"
    --replace "    QUIT = 10,@D3_PATCH_NEWLINE@    PAUSEOPTIONS_COUNT = 11,"
              "    QUIT = 10,@D3_PATCH_NEWLINE@    MODS = 11,@D3_PATCH_NEWLINE@    PAUSEOPTIONS_COUNT = 12,"
    --replace "        pauseOption.eId = DIFFICULTY$<SEMICOLON>"
              "        pauseOption.eId = MODS$<SEMICOLON> pauseOption.sDisplayText = \"Mods\"$<SEMICOLON> pauseOption.bShowLeaf = FALSE$<SEMICOLON> m_menuItems.push_back(pauseOption)$<SEMICOLON>@D3_PATCH_NEWLINE@        pauseOption.eId = DIFFICULTY$<SEMICOLON>"
    --replace "    pauseOption.eId = QUIT$<SEMICOLON>"
              "    pauseOption.eId = HELP$<SEMICOLON> pauseOption.sDisplayText = \"Designer Menu\"$<SEMICOLON> pauseOption.bShowLeaf = FALSE$<SEMICOLON> m_menuItems.push_back(pauseOption)$<SEMICOLON>@D3_PATCH_NEWLINE@    pauseOption.eId = QUIT$<SEMICOLON>"
    --replace "        case QUIT: LeaveGame(id, nControllerIndex)$<SEMICOLON> break$<SEMICOLON>"
              "        case MODS: SoundManager::PlaySound(GlobalSNOGet(GLOBALSNO_SOUND_PANEL_GENERIC_OPEN), cgtPSODefaults)$<SEMICOLON> D3ModOpenModsMenu(nControllerIndex, 1)$<SEMICOLON> break$<SEMICOLON>@D3_PATCH_NEWLINE@        case HELP: Resume()$<SEMICOLON> d3_mod_open_menu(nControllerIndex)$<SEMICOLON> break$<SEMICOLON>@D3_PATCH_NEWLINE@        case QUIT: LeaveGame(id, nControllerIndex)$<SEMICOLON> break$<SEMICOLON>")

# The mods' settings use the game's own Options menu widgets (#10): its lists, checkboxes and
# left/right selectors. The pages are opened from the main/pause menu's Mods entry, not from
# Options' first list (src/mods/options_page.inc, which is appended).
set(_options "X/Client/UserInterface/Console/UIConsoleOptionsDataSource.cpp")
d3_patch_source_lines("${_options}" [=[struct ConsoleOptionsDataSourceGlobals {]=] [=[void D3ModOptionsAddTabs(SelectionArray &); void D3ModOptionsOpenTab(ConsoleOptionsListDataSource &, OptionID); int32 D3ModOptionsTabIndex(int32); int32 D3ModOptionsCount(OptionID); void D3ModOptionsValueText(OptionID, int32, CRefString &); void D3ModOptionsIndex(OptionID, int32 &); void D3ModOptionsChose(Selection &, int32); void D3ModOptionsToggled(Selection &, UICheckBox &); void D3ModOptionsAccept(const Selection &); CRefString D3ModOptionsTooltip(const Selection &); void D3ModOptionsAddRows(SelectionArray &, int32); extern "C" void D3ModOptionsAcceptMenu(const Selection &);  // src/mods/options_page.inc
struct ConsoleOptionsDataSourceGlobals {]=])
# The PC's display settings go on the game's own Video page and LAN play on its Multiplayer
# page (issue #53), after the game's rows.
d3_patch_source_lines("${_options}" [=[    m_tVideo.push_back(tSubtitlesCinematics);]=]
                      [=[    m_tVideo.push_back(tSubtitlesCinematics); D3ModOptionsAddRows(m_tVideo, VIDEO);]=])
d3_patch_source_lines("${_options}" [=[    m_tMultiplayer.push_back(tLanguagePreference);]=]
                      [=[    m_tMultiplayer.push_back(tLanguagePreference); D3ModOptionsAddRows(m_tMultiplayer, MULTIPLAYER);]=])
d3_patch_source_lines("${_options}" [=[    m_tSubMenuSelector.push_back(tController);]=]
                      [=[    m_tSubMenuSelector.push_back(tController); D3ModOptionsAddTabs(m_tSubMenuSelector);]=])
d3_patch_source_lines("${_options}" [=[    case BATTLENET_TAB:
        UIBattlenetLink::SetOnCloseFunction(OnReturnToOptions);]=] [=[    default: D3ModOptionsOpenTab(tListData, tSelection.m_eOptionID); break;
    case BATTLENET_TAB:
        UIBattlenetLink::SetOnCloseFunction(OnReturnToOptions);]=])
d3_patch_source_lines("${_options}" [=[        int32 nPrevMenu = tListData.m_eCurrentMenu;
        tListData.m_ptActiveList = &tListData.m_tSubMenuSelector;]=] [=[        int32 nPrevMenu = D3ModOptionsTabIndex(tListData.m_eCurrentMenu);
        tListData.m_ptActiveList = &tListData.m_tSubMenuSelector;]=])
d3_patch_source_lines("${_options}" [=[    switch (m_eCurrentOptionID)
    {
    case MUSIC_VOLUME: case MASTER_VOLUME]=] [=[    if (int32 nMod = D3ModOptionsCount(m_eCurrentOptionID)) return nMod;
    switch (m_eCurrentOptionID)
    {
    case MUSIC_VOLUME: case MASTER_VOLUME]=])
d3_patch_source_lines("${_options}" [=[    UIText & tText = UI_GetTextFromID(idText);
    tText.SetText(sDisplayText, FALSE);]=] [=[    D3ModOptionsValueText(m_eCurrentOptionID, nIndex, sDisplayText);
    UIText & tText = UI_GetTextFromID(idText);
    tText.SetText(sDisplayText, FALSE);]=])
d3_patch_source_lines("${_options}" [=[    tSelector.SetSelectedIndex(nNewIndex, FALSE);]=]
                      [=[    D3ModOptionsIndex(m_eCurrentOptionID, nNewIndex); tSelector.SetSelectedIndex(nNewIndex, FALSE);]=])
d3_patch_source_lines("${_options}" [=[    SoundPrefs & tSoundPrefs = Prefs::GetMutableSoundPrefs();]=]
                      [=[    SoundPrefs & tSoundPrefs = Prefs::GetMutableSoundPrefs(); D3ModOptionsChose(tSelection, nIndex);]=])
d3_patch_source_lines("${_options}" [=[    (*GetListDataSource().m_ptActiveList)[nIndex].m_bChecked = tCheckbox.IsChecked();]=]
                      [=[    (*GetListDataSource().m_ptActiveList)[nIndex].m_bChecked = tCheckbox.IsChecked(); D3ModOptionsToggled((*GetListDataSource().m_ptActiveList)[nIndex], tCheckbox);]=])
d3_patch_source_lines("${_options}" [=[    CRefString sTooltip = StringListFetch(tCurrentSelection.m_sToolTip);]=]
                      [=[    CRefString sTooltip = D3ModOptionsTooltip(tCurrentSelection);]=])
d3_patch_source_lines("${_options}" [=[    case VIDEO:
        OnAcceptVideo(tSelection);
        break;]=] [=[    case VIDEO:
        OnAcceptVideo(tSelection); D3ModOptionsAccept(tSelection);
        break;
    default: D3ModOptionsAcceptMenu(tSelection); break;]=])
d3_patch_source("${_options}" --append "#include \"${PROJECT_SOURCE_DIR}/src/mods/options_page.inc\"")
# B on a class's page ("Mods: Classes", then Crusader) goes back to the classes, not to the
# first list.
set(_options_screen "X/Client/UserInterface/Console/UIConsoleOptions.cpp")
d3_patch_source_lines("${_options_screen}" [=[void SetToSubmenuSelector(); void SaveData();]=]
                      [=[void SetToSubmenuSelector(); void SaveData(); bool D3ModOptionsBack(); extern "C" void D3ModOptionsOpenPending(ConsoleOptionsListDataSource &); extern "C" bool D3ModOptionsIsModsRoot(); extern "C" void D3ModOptionsCancelPending();  // src/mods/options_page.inc]=])
# An Options window that is already open never reaches the hook: drop the Mods request.
d3_patch_source_lines("${_options_screen}" [=[    if (tWnd.IsActive())
    {
        return;
    }]=] [=[    if (tWnd.IsActive())
    {
        D3ModOptionsCancelPending();
        return;
    }]=])
# Back from the Mods list closes Options (to the pause/main menu), as it does from its first list.
d3_patch_source_lines("${_options_screen}" [=[    if (GetListDataSource().m_eCurrentMenu == SUB_MENU_SELECTOR)]=]
                      [=[    if (GetListDataSource().m_eCurrentMenu == SUB_MENU_SELECTOR || D3ModOptionsIsModsRoot())]=])
# The main/pause menu's Mods entry opens Options with its list already on the Mods categories.
d3_patch_source_lines("${_options_screen}" [=[    SetToSubmenuSelector();
    tList.SetOnSelChangeFunction(OnListSelectionChanged);]=]
                      [=[    SetToSubmenuSelector(); D3ModOptionsOpenPending(tListData);
    tList.SetOnSelChangeFunction(OnListSelectionChanged);]=])
d3_patch_source_lines("${_options_screen}" [=[    else {
        SetToSubmenuSelector();
    }]=] [=[    else if (!D3ModOptionsBack()) {
        SetToSubmenuSelector();
    }]=])

# D3_MOD_HIDE_ONLINE_ENTRIES (on unless set OFF): the main menu leaves out the entries that need
# Nintendo's store or Blizzard's servers, which this build has neither of: "Pre-order Diablo IV"
# (OPTION_UNK_11, which opens the store) and "Connect to Diablo servers" (OPTION_CONNECT_DEMONWARE).
# The in-game pause menu leaves out its own "Connect to Diablo servers" (CONNECT_DEMONWARE) too.
# Network Options, which chooses Local Communication for LAN play, stays.
option(D3_MOD_HIDE_ONLINE_ENTRIES "Mod: hide the main and pause menus' store and server entries" ON)
if(D3_MOD_HIDE_ONLINE_ENTRIES)
    message(STATUS "Mod: no store or server entries on the main or pause menu")
    d3_patch_source("X/Client/UserInterface/Console/UIConsoleMainMenu.cpp"
        --replace "        return eMenuLevel == MenuLevel::MAIN && !sbHaveNecroLicense$<SEMICOLON>"
                  "        return eMenuLevel == MenuLevel::MAIN && !sbHaveNecroLicense$<SEMICOLON> case OPTION_UNK_11: return FALSE$<SEMICOLON>"
        --replace "::Console::Online::LobbyService::ShouldShowReconnectOption(nProfileUserIdx))"
                  "FALSE)")
    # The entry, and the per-frame check that rebuilds the list when the server state changes.
    d3_patch_source("X/Client/UserInterface/Console/UIConsolePause.cpp"
        --replace "::Console::Online::LobbyService::ShouldShowReconnectOption(sgptPauseMenuGlobals->nOpeningControllerIndex))"
                  "FALSE)"
        --replace "::Console::Online::LobbyService::ShouldShowReconnectOption(PrimaryUserIndex) != sgptPauseMenuGlobals->bIsShowingConnectOption"
                  "FALSE != sgptPauseMenuGlobals->bIsShowingConnectOption")
endif()

# D3_MOD_NO_SAFE_ZONE (on unless set OFF): the UI uses the whole window. Safe Zone (how much of
# a TV's picture the UI keeps inside, 3% each side by default) is for TVs that overscan;
# a monitor shows every pixel. The margins read as none, Video options no longer lists the
# setting, and the first start goes straight to brightness, without the Safe Zone step.
option(D3_MOD_NO_SAFE_ZONE "Mod: the UI uses the whole window, with no Safe Zone setting" ON)
if(D3_MOD_NO_SAFE_ZONE)
    message(STATUS "Mod: no Safe Zone")
    d3_patch_source("X/Client/UserInterface/UI.cpp"
        --replace "    return Rect2D(tVideoPrefs.flSafeZoneLeft, tVideoPrefs.flSafeZoneTop, 1.0f - tVideoPrefs.flSafeZoneRight, 1.0f - tVideoPrefs.flSafeZoneBottom)$<SEMICOLON>"
                  "    return Rect2D(0.0f, 0.0f, 0.0f, 0.0f)$<SEMICOLON>")
    d3_patch_source("X/Client/UserInterface/Console/UIConsoleOptionsDataSource.cpp"
        --replace "    m_tVideo.push_back(tSafeZone)$<SEMICOLON>" "    /* no Safe Zone entry (D3_MOD_NO_SAFE_ZONE) */")
    d3_patch_source("X/Client/UserInterface/Console/UIConsoleFirstTimeFlow.cpp"
        --replace "    UISafeZoneSettings::Open(sgptConsoleFirstTimeFlowData->nControllerIndex)$<SEMICOLON>"
                  "    sShowGammaAdjust()$<SEMICOLON>")
endif()

# D3_MOD_NAME_ENTRY (on unless set OFF): hero names are typed in the game, as on the PC,
# in place of the Switch's on-screen keyboard (src/mods/name_entry.cpp). The game's request
# for text opens its own OK/Cancel dialog with the PC's text field added, holding the
# suggested name; the keyboard types into it. The answer goes back through the keyboard's
# own queued callback. Off, the name is D3_HERO_NAME or "Hero" (src/nn/swkbd/).
option(D3_MOD_NAME_ENTRY "Mod: type hero names in the game" ON)
if(D3_MOD_NAME_ENTRY)
    message(STATUS "Mod: hero names typed in the game")
    d3_patch_source("X/Client/Console/UtilitiesNX64.cpp"
        --replace "#line 55 \"X/Client/Console/UtilitiesNX64.cpp\""
                  "BOOL D3ModNameEntryShow(int32, LPCSTR, LPCSTR, LPCSTR, uint32, const StringInputCallback &)$<SEMICOLON>@D3_PATCH_NEWLINE@#line 55 \"X/Client/Console/UtilitiesNX64.cpp\""
        --replace "    nn::swkbd::ShowKeyboardArg arg$<SEMICOLON>"
                  "    if (D3ModNameEntryShow(nUserIndex, szDefaultText, szDialogTitle, szDialogMessage, dwMaxTextLength, cb)) return$<SEMICOLON> nn::swkbd::ShowKeyboardArg arg$<SEMICOLON>"
        --replace "#line 138 \"X/Client/Console/UtilitiesNX64.cpp\""
                  "void D3ModNameEntryDeliver(StringInputCallback cb, BOOL bSuccess, LPCSTR szText) { GamerProfile::Internal::QueueCallback(OnlineService::internal::method_binder_2<void, OnlineService::internal::callback_base<2, StringInputCallback>, int, const CRefString&>::bind<&OnlineService::internal::callback_base<2, StringInputCallback>::execute>(cb, bSuccess != FALSE, szText))$<SEMICOLON> }@D3_PATCH_NEWLINE@#line 138 \"X/Client/Console/UtilitiesNX64.cpp\"")
    d3_patch_source("X/Client/UserInterface/Console/ConsoleModalNotificationManager.cpp"
        --replace "    Vector2D vecFrameTL, vecFrameDim, vecStackTL, vecStackDim$<SEMICOLON>"
                  "    { void D3ModNameEntryDecorate(ModalNotificationId, UIStackPanel &, UIText &)$<SEMICOLON> D3ModNameEntryDecorate(tNotificationInfo.id, tDialogContent, tMessage)$<SEMICOLON> } Vector2D vecFrameTL, vecFrameDim, vecStackTL, vecStackDim$<SEMICOLON>"
        --replace "    if (modalNotificationManager.GetCurrentlyShowingNotification() == INVALID_MODAL_NOTIFICATION_ID)"
                  "    { void D3ModNameEntryUpdate()$<SEMICOLON> D3ModNameEntryUpdate()$<SEMICOLON> } if (modalNotificationManager.GetCurrentlyShowingNotification() == INVALID_MODAL_NOTIFICATION_ID)")
    list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/name_entry.cpp")
endif()

# D3_MOD_ONLINE_MENU (on unless set OFF; needs D3_MOD_NAME_ENTRY): Network Settings lists
# the online servers this copy knows, "Add online server", "Remove an online server" and
# Local Communication, in place of Blizzard's Online (src/mods/online_menu.cpp,
# docs/ONLINE.md). Adding asks for the address and the passcode; the game checks them with
# the server, keeps them in servers.txt in the save folder, and switches to Local
# Communication, which then lists that server's game.
option(D3_MOD_ONLINE_MENU "Mod: pick online servers in Network Settings" ON)
if(D3_MOD_ONLINE_MENU AND NOT D3_MOD_NAME_ENTRY)
    message(STATUS "Mod: online servers menu is off (it needs D3_MOD_NAME_ENTRY)")
elseif(D3_MOD_ONLINE_MENU)
    message(STATUS "Mod: online servers in Network Settings")
    d3_patch_source("X/Client/UserInterface/Console/UIConsoleNetworkOptionsNX64.cpp"
        --replace "namespace UINetworkOptions {"
                  "void D3OnlineMenuOpen()$<SEMICOLON> int D3OnlineMenuItemCount()$<SEMICOLON> int D3OnlineMenuIconKind(int)$<SEMICOLON> void D3OnlineMenuLabel(int, CRefString &)$<SEMICOLON> int D3OnlineMenuSelectedIndex(int)$<SEMICOLON> int D3OnlineMenuState(int)$<SEMICOLON> bool D3OnlineMenuAccept(int32, int)$<SEMICOLON> void D3OnlineMenuStart()$<SEMICOLON> namespace Console { namespace Online { void RefreshAdHocList()$<SEMICOLON> } }@D3_PATCH_NEWLINE@namespace UINetworkOptions {"
        --replace "        return NetworkState_Num$<SEMICOLON>"
                  "        return D3OnlineMenuItemCount()$<SEMICOLON>"
        --replace "        switch ( nIndex )"
                  "        switch ( D3OnlineMenuIconKind( nIndex ) )"
        --replace "        CRefString sLabel( CRefString().Format( \"%s %s\", sIcon.str(), sText.str() ) )$<SEMICOLON>"
                  "        D3OnlineMenuLabel( nIndex, sText )$<SEMICOLON> CRefString sLabel( CRefString().Format( \"%s %s\", sIcon.str(), sText.str() ) )$<SEMICOLON>"
        --replace "    sgtNetworkOptionsData.nOpeningControllerIndex = nControllerIndex$<SEMICOLON>"
                  "    D3OnlineMenuOpen()$<SEMICOLON> sgtNetworkOptionsData.nOpeningControllerIndex = nControllerIndex$<SEMICOLON>"
        --replace "    tListBox.SetSelectedIndex( nSelectedIndex )$<SEMICOLON>"
                  "    tListBox.SetSelectedIndex( D3OnlineMenuSelectedIndex( eState == ::Console::Online::PARTY_ADHOC ) )$<SEMICOLON>"
        --replace "    if ( tListBox.GetSelectedIndex() != -1 && ::Console::Online::PartyIsInParty() )"
                  "    if ( D3OnlineMenuAccept( nControllerIndex, tListBox.GetSelectedIndex() ) ) { SoundManager::PlaySound( GlobalSNOGet( GLOBALSNO_SOUND_SELECT_GENERIC ), cgtPSODefaults )$<SEMICOLON> CloseNetworkOptions()$<SEMICOLON> D3OnlineMenuStart()$<SEMICOLON> return$<SEMICOLON> }@D3_PATCH_NEWLINE@    if ( tListBox.GetSelectedIndex() != -1 && ::Console::Online::PartyIsInParty() )"
        --replace "        const ::Console::Online::PartyOnlineState eNewState = tListBox.GetSelectedIndex()$<SEMICOLON>"
                  "        const ::Console::Online::PartyOnlineState eNewState = D3OnlineMenuState( tListBox.GetSelectedIndex() )$<SEMICOLON>"
        --replace "        if ( ( eNewState == ::Console::Online::PARTY_ADHOC ) == bWasLocal )"
                  "        if ( ( eNewState == ::Console::Online::PARTY_ADHOC ) == bWasLocal && ( ::Console::Online::RefreshAdHocList(), TRUE ) )"
        --replace "}  // namespace UINetworkOptions"
                  "}  // namespace UINetworkOptions@D3_PATCH_NEWLINE@// Local Communication, which now asks the server chosen (src/mods/online_menu.cpp).@D3_PATCH_NEWLINE@void D3OnlineUseLocalCommunication() { if ( ::Console::Online::PartyGetOnlineState() == ::Console::Online::PARTY_ADHOC ) { ::Console::Online::RefreshAdHocList()$<SEMICOLON> } else { ::Console::Online::PartySwitchOnlineState( ::Console::Online::PARTY_ADHOC )$<SEMICOLON> } if ( GameIsStartUp() ) { UIMainMenu::Console::RefreshMainMenu( FALSE )$<SEMICOLON> } UIPartyDisplay::Console::RefreshPartyDisplay()$<SEMICOLON> UIPartyDisplay::Console::RefreshFriendsDisplay()$<SEMICOLON> }")
    list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/online_menu.cpp")
endif()

# D3_MOD_PS4_LAN (on in builds with Switch data unless set OFF; needs the online servers
# menu): "LAN Play (PS4)" in Network Settings, off at every start until it is chosen there
# (D3_PS4_LAN=1 chooses it for tests). The game has the PS4's LAN play, which the Switch
# version switches off; chosen, it is on again with the PS4's title number, discovery port,
# online states and messages, over real sockets that only reach the LAN
# (src/nn/socket/ps4_lan.cpp). Not chosen, every change below does what the game did.
# PS4-only builds have it when set up with the console's own formats (D3_CONSOLE_FORMATS,
# cmake/Decomp.cmake); with the desktop v1 formats they would send heroes and accounts the PS4
# cannot read, so they do not.
include(CMakeDependentOption)
cmake_dependent_option(D3_MOD_PS4_LAN "Mod: LAN play with a PS4" ON
    "D3_MOD_ONLINE_MENU;D3_MOD_NAME_ENTRY;NOT D3_NO_SWITCH OR D3_CONSOLE_FORMATS" OFF)
if(D3_MOD_PS4_LAN)
    message(STATUS "Mod: LAN play with a PS4")
    target_compile_definitions(d3_decomp_flags INTERFACE D3_MOD_PS4_LAN=1)
    set_source_files_properties("${PROJECT_SOURCE_DIR}/src/nn/socket/ps4_lan.cpp" PROPERTIES COMPILE_DEFINITIONS D3_MOD_PS4_LAN=1)
    set(_online "X/Client/Console/Online.cpp")
    d3_patch_source_lines("${_online}" [=[void SwitchToNetworkMode(NetworkMode eMode, BOOL bForce)
{]=] [=[extern "C" int d3_ps4_lan_active(void);
void SwitchToNetworkMode(NetworkMode eMode, BOOL bForce)
{
    // LAN play with a PS4 never goes online: no lobby, no address or NAT lookup.
    if (d3_ps4_lan_active() && eMode == NET_ONLINE)
    {
        eMode = NET_LAN;
    }]=])
    d3_patch_source_lines("${_online}" [=[if (nPrimaryUser != -1 && eMode == NET_LAN && !bForce)]=]
        [=[if (nPrimaryUser != -1 && eMode == NET_LAN && !bForce && !d3_ps4_lan_active())]=])
    d3_patch_source_lines("${_online}" [=[tPartyDiscoveryClient.discover(0x1671, 1.0f, tBroadcastAddress, 50000);]=]
        [=[tPartyDiscoveryClient.discover(d3_ps4_lan_active() ? 0x1558 : 0x1671, 1.0f, tBroadcastAddress, d3_ps4_lan_active() ? 1200 : 50000);]=])
    d3_patch_source_lines("${_online}" [=[sptLANDiscoveryServer->start(ptGameInfo, bdInetAddr::Any(), 50000);]=]
        [=[sptLANDiscoveryServer->start(ptGameInfo, bdInetAddr::Any(), d3_ps4_lan_active() ? 1200 : 50000);]=])
    d3_patch_source_lines("${_online}" [=[ptGameInfo->setTitleID(0x1671);]=]
        [=[ptGameInfo->setTitleID(d3_ps4_lan_active() ? 0x1558 : 0x1671);]=])
    d3_patch_source_lines("${_online}" [=[(!IsPhysicalNetworkConnected() || eState == PARTY_LAN))]=]
        [=[(!IsPhysicalNetworkConnected() || (eState == PARTY_LAN && !d3_ps4_lan_active())))]=])
    d3_patch_source_lines("${_online}" [=[    if (eState == PARTY_LAN)
]=] [=[    if (eState == PARTY_LAN && !d3_ps4_lan_active())
]=])
    d3_patch_source_lines("${_online}" [=[    sptParty->SetOnlineState(eOnlineState);]=]
        [=[    if (d3_ps4_lan_active() && nControllerIndex != -1 && !bOfflineOnly)
        eOnlineState = PARTY_LAN;
    sptParty->SetOnlineState(eOnlineState);]=])
    # The PS4 has no Local Communication state, so its LAN and online states are one lower. The
    # number takes three bits in both.
    d3_patch_source_lines("${_online}" [=[    tBitBuffer.writeRangedInt32(m_eOnlineState, PARTY_OFFLINE, NUM_PARTY_ONLINE_STATES);]=]
        [=[    tBitBuffer.writeRangedInt32(d3_ps4_lan_active() && m_eOnlineState > PARTY_ADHOC ? m_eOnlineState - 1 : m_eOnlineState, PARTY_OFFLINE, NUM_PARTY_ONLINE_STATES);]=])
    d3_patch_source_lines("${_online}" [=[    m_eOnlineState = eOnlineState;
    m_bInGame = bInGame;]=] [=[    m_eOnlineState = d3_ps4_lan_active() && eOnlineState > PARTY_OFFLINE ? eOnlineState + 1 : eOnlineState;
    m_bInGame = bInGame;]=])
    set(_party "X/Client/Console/ConsoleParty.cpp")
    foreach(_file "${_party}" "X/Client/Network/Client.cpp")
        d3_patch_source_lines("${_file}" [=[#include "../../Common/WorldPlace.h"]=] [=[#include "../../Common/WorldPlace.h"
#include <stdio.h>
extern "C" int d3_ps4_lan_active(void);]=])
    endforeach()
    d3_patch_source_lines("${_party}" [=[    if (m_ePendingOnlineState == PARTY_LAN)
]=] [=[    if (m_ePendingOnlineState == PARTY_LAN && !d3_ps4_lan_active())
]=])
    # Chosen in the menu, the party is offline while the network changes over, and the game
    # then goes back to the state wanted only when it is online.
    d3_patch_source_lines("${_party}" [=[        else if (GetNetworkMode() == NET_ONLINE &&]=]
        [=[        else if (d3_ps4_lan_active() && GetNetworkMode() == NET_LAN && m_eOnlineState != PARTY_LAN)
        {
            if (!IsNetworkChanging() && !IsOnlineStateChanging() &&
                PartyCanSwitchOnlineState(PARTY_LAN) == PARTY_SWITCH_ONLINE_OK)
                SetOnlineState(PARTY_LAN);
        }
        else if (GetNetworkMode() == NET_ONLINE &&]=])
    # The party's own state goes to every player with the same numbers.
    d3_patch_source_lines("${_party}" [=[    ptBitBuffer->writeUByte8(m_eOnlineState);]=]
        [=[    ptBitBuffer->writeUByte8(d3_ps4_lan_active() && m_eOnlineState > PARTY_ADHOC ? m_eOnlineState - 1 : m_eOnlineState);]=])
    d3_patch_source_lines("${_party}" [=[    bOk = bOk && ptBitBuffer->readUByte8(eOnlineState);]=]
        [=[    bOk = bOk && ptBitBuffer->readUByte8(eOnlineState);
    if (d3_ps4_lan_active() && eOnlineState > PARTY_OFFLINE)
        ++eOnlineState;]=])
    # A player's Switch friend-list key, which the PS4's messages do not have.
    d3_patch_source_lines("${_party}" [=[    ptBitBuffer->writeFull(m_tAdditionalPlatformInfo);]=]
        [=[    if (!d3_ps4_lan_active())
        ptBitBuffer->writeFull(m_tAdditionalPlatformInfo);]=])
    d3_patch_source_lines("${_party}" [=[bOk && ptBitBuffer->readFull(m_tAdditionalPlatformInfo);]=]
        [=[bOk && (d3_ps4_lan_active() || ptBitBuffer->readFull(m_tAdditionalPlatformInfo));]=])
    # A new player's message ends with two amiibo times, which the PS4's does not have.
    d3_patch_source_lines("X/Common/Player.cpp" [=[static const TypeDescriptorField PlayerKickTimerMessage_Fields[4] = {]=]
        [=[// LAN play with a PS4: the same without the two amiibo times (D3_MOD_PS4_LAN).
static const struct NewPlayerMessagePs4Fields
{
    TypeDescriptorField m_tFields[21];
    NewPlayerMessagePs4Fields()
    {
        for (int32 i = 0; i < 20; ++i)
            m_tFields[i] = NewPlayerMessage_Fields[i];
        m_tFields[20] = NewPlayerMessage_Fields[22];
    }
} s_tNewPlayerMessagePs4Fields;
ComplexTypeDescriptor TypeDescriptor_NewPlayerMessagePs4("NewPlayerMessagePs4", 0, s_tNewPlayerMessagePs4Fields.m_tFields, 21, NULL, 0x80, NULL, NULL, NULL, NULL);
const XTypeDescriptor * DT_NEW_PLAYER_MESSAGE_PS4 = &TypeDescriptor_NewPlayerMessagePs4;

static const TypeDescriptorField PlayerKickTimerMessage_Fields[4] = {]=])
    # An object's flags take nine bits on the PS4, seven here.
    d3_patch_source_lines("X/Common/Networking/GameMessage.cpp" [=[static const TypeDescriptorField EnterKnownLookOverrides_Fields[2] = {]=]
        [=[// LAN play with a PS4: the same with nine bits of flags (D3_MOD_PS4_LAN).
static const struct ACDEnterKnownMessagePs4Fields
{
    TypeDescriptorField m_tFields[18];
    ACDEnterKnownMessagePs4Fields()
    {
        for (int32 i = 0; i < 18; ++i)
            m_tFields[i] = ACDEnterKnownMessage_Fields[i];
        m_tFields[3] = BoundedTypeDescriptorField("", DT_INT, offsetof(ACDEnterKnownMessage, dwFlags), NULL, NULL, (const void *)0x1ff);
    }
} s_tACDEnterKnownMessagePs4Fields;
ComplexTypeDescriptor TypeDescriptor_ACDEnterKnownMessagePs4("ACDEnterKnownMessagePs4", 0, s_tACDEnterKnownMessagePs4Fields.m_tFields, 18, NULL, 0x80, NULL, NULL, NULL, NULL);
const XTypeDescriptor * DT_ACD_ENTER_KNOWN_MESSAGE_PS4 = &TypeDescriptor_ACDEnterKnownMessagePs4;

static const TypeDescriptorField EnterKnownLookOverrides_Fields[2] = {]=])
    set(_codec "X/Common/Networking/ByteswapMessage.cpp")
    d3_patch_source_lines("${_codec}" [=[extern const XTypeDescriptor * DT_NEW_PLAYER_MESSAGE;]=]
        [=[extern "C" int d3_ps4_lan_active(void);
extern const XTypeDescriptor * DT_NEW_PLAYER_MESSAGE_PS4;
extern const XTypeDescriptor * DT_ACD_ENTER_KNOWN_MESSAGE_PS4;
extern const XTypeDescriptor * DT_NEW_PLAYER_MESSAGE;]=])
    d3_patch_source_lines("${_codec}" [=[MESSAGE_CASE(SMSG_NEW_PLAYER, DT_NEW_PLAYER_MESSAGE, NewPlayerMessage)]=]
        [=[MESSAGE_CASE(SMSG_NEW_PLAYER, (d3_ps4_lan_active() ? DT_NEW_PLAYER_MESSAGE_PS4 : DT_NEW_PLAYER_MESSAGE), NewPlayerMessage)]=])
    d3_patch_source_lines("${_codec}" [=[MESSAGE_CASE(SMSG_ACD_ENTER_KNOWN, DT_ACD_ENTER_KNOWN_MESSAGE, ACDEnterKnownMessage)]=]
        [=[MESSAGE_CASE(SMSG_ACD_ENTER_KNOWN, (d3_ps4_lan_active() ? DT_ACD_ENTER_KNOWN_MESSAGE_PS4 : DT_ACD_ENTER_KNOWN_MESSAGE), ACDEnterKnownMessage)]=])
    d3_patch_source_lines("${_codec}" [=[    XDecoder::Result eResult = GenericDecode(tDecoder, pTypeDescriptor, pDecodeToBuffer, dwSize);]=]
        [=[    XDecoder::Result eResult = GenericDecode(tDecoder, pTypeDescriptor, pDecodeToBuffer, dwSize);
    if (eMessageType == SMSG_NEW_PLAYER && d3_ps4_lan_active())
    {
        ((NewPlayerMessage *)pDecodeToBuffer)->nNFPDefaultScanTime = 0;
        ((NewPlayerMessage *)pDecodeToBuffer)->nNFPGoblinScanTime = 0;
    }]=])
    # What went wrong, for the log: LAN play with a PS4 is only known from the outside.
    d3_patch_source_lines("${_party}" [=[        ptPlayer->ReleaseChunkedData();]=]
        [=[        if (d3_ps4_lan_active())
            fprintf(stderr, "ps4lan: player data %d, %d bytes\n", (int)eType, (int)uUncompressedDataSize);
        ptPlayer->ReleaseChunkedData();]=])
    d3_patch_source_lines("${_party}" [=[    if (ptConnection == m_ptHostConnection)
    {]=] [=[    if (d3_ps4_lan_active())
        fprintf(stderr, "ps4lan: connection closed, %s\n", m_bIsHost ? "a player of this game" : "the host");
    if (ptConnection == m_ptHostConnection)
    {]=])
    d3_patch_source_lines("X/Client/Network/Client.cpp" [=[        if (DecodeMessage(tHeader.eType, pauDecodedMessage, 0x8000, tDecoder) != XDecoder::RESULT_VALID)
        {]=] [=[        if (DecodeMessage(tHeader.eType, pauDecodedMessage, 0x8000, tDecoder) != XDecoder::RESULT_VALID)
        {
            if (d3_ps4_lan_active())
                fprintf(stderr, "ps4lan: cannot read game message %d\n", (int)tHeader.eType);]=])
    set(_messages "X/Client/Console/ConsolePartyMessages.cpp")
    d3_patch_source_lines("${_messages}" [=[#include "ConsoleParty.h"]=] [=[#include "ConsoleParty.h"
extern "C" int d3_ps4_lan_active(void);]=])
    d3_patch_source_lines("${_messages}" [=[    ptBitBuffer->writeFull(m_tAdditionalPlatformInfo);]=]
        [=[    if (!d3_ps4_lan_active())
        ptBitBuffer->writeFull(m_tAdditionalPlatformInfo);]=])
    d3_patch_source_lines("${_messages}" [=[ptBitBuffer->readFull(m_tAdditionalPlatformInfo) &&]=]
        [=[(d3_ps4_lan_active() || ptBitBuffer->readFull(m_tAdditionalPlatformInfo)) &&]=])
    d3_patch_source("X/Client/UserInterface/Console/UIConsoleNetworkOptionsNX64.cpp"
        --append "// LAN Play (PS4) was chosen (src/mods/online_menu.cpp)."
        --append "void D3OnlineUsePs4Lan() { ::Console::Online::PartySwitchOnlineState( ::Console::Online::PARTY_LAN )$<SEMICOLON> if ( GameIsStartUp() ) { UIMainMenu::Console::RefreshMainMenu( FALSE )$<SEMICOLON> } UIPartyDisplay::Console::RefreshPartyDisplay()$<SEMICOLON> UIPartyDisplay::Console::RefreshFriendsDisplay()$<SEMICOLON> }")
endif()


# D3_MOD_CONTROLLER_ICONS=<Auto|Xbox|PlayStation|Switch> (setting controller_icons, at the
# next start; Auto unless set empty) picks the controller scheme and shows Xbox or
# PlayStation buttons in the game's prompts for those. Auto follows the first pad attached
# at start; D3_CONTROLLER_SCHEME or controller.txt in the save folder (switch, xbox,
# playstation, auto) overrides it when the game starts. The Xbox and PlayStation schemes
# confirm with the bottom button (src/host/window.cpp). The game's sheet of button pictures
# has only the Switch's; as it loads, src/mods/controller_icons.cpp paints the buttons over
# them: the texture loader says which texture is loading, and the GPU copy hands the mod the
# texels before they are flushed. From the PS4's data (D3_NO_SWITCH) it draws nothing: the
# PS4's archives have Blizzard's own PS4 and Xbox One sheets, and the image look-up points
# the prompts at the scheme's. Empty leaves the Switch's buttons and layout.
set(D3_MOD_CONTROLLER_ICONS "Auto" CACHE STRING "Mod: controller buttons (Auto, Xbox, PlayStation or Switch); empty for the Switch's only")
if(D3_MOD_CONTROLLER_ICONS AND NOT D3_MOD_CONTROLLER_ICONS MATCHES "^(Auto|Xbox|PlayStation|Switch)$")
    message(FATAL_ERROR "D3_MOD_CONTROLLER_ICONS must be Auto, Xbox, PlayStation or Switch")
endif()
d3_patch_source("X/Client/Definitions/TextureDefinition.cpp"
    --replace "    gptGFXAPI->LoadAllMipLevels(ptSNOElement, ptSNOData, dwSNODataDeltaOffset, pdefTexture->tTexData.htex, pdefTexture->serTex[0][0])$<SEMICOLON>"
              "    void D3ModIconsBegin(const TextureDefinition *)$<SEMICOLON> D3ModIconsBegin(pdefTexture)$<SEMICOLON> gptGFXAPI->LoadAllMipLevels(ptSNOElement, ptSNOData, dwSNODataDeltaOffset, pdefTexture->tTexData.htex, pdefTexture->serTex[0][0])$<SEMICOLON> D3ModIconsBegin(NULL)$<SEMICOLON>")
d3_patch_source("X/Client/Gfx/NX64/NX64NVNCore.cpp"
    --replace "            SigmaMemoryCopy(pInfo->tMemory.ptMemory, pBufferWalker, ptTexHeader->dataSize)$<SEMICOLON>"
              "            SigmaMemoryCopy(pInfo->tMemory.ptMemory, pBufferWalker, ptTexHeader->dataSize)$<SEMICOLON> { void D3ModIconsData(void *, uint32)$<SEMICOLON> D3ModIconsData(pInfo->tMemory.ptMemory, ptTexHeader->dataSize)$<SEMICOLON> }")
# From the PS4's data, the PS4's own Xbox One sheet: each picture looked up by name. A picture
# the PS4's list lacks (the left stick's left/right and up/down) is found too, so it reports one.
d3_patch_source("X/Client/ImageCollection.cpp"
    --replace "    tImageTexFrame = bResult ? ptImageInfo->tImageTexFrame : cgtImageTextureFrameNull$<SEMICOLON>"
              "    tImageTexFrame = bResult ? ptImageInfo->tImageTexFrame : cgtImageTextureFrameNull$<SEMICOLON> { bool D3ModIconsImage(int, uint32, ImageTextureFrame &)$<SEMICOLON> if (D3ModIconsImage(eCollection, hImage, tImageTexFrame)) bResult = TRUE$<SEMICOLON> }")
# The skill bar's and skills screen's button under each skill: the Switch's button map names
# the Switch's own pictures, which the formatted text then swaps again as if Xbox-named, so
# the bottom and right buttons came out the wrong way round there (issue #28). The mod gives
# the text the Xbox names instead, as every other prompt is written (src/mods/controller_icons.cpp).
d3_patch_source("X/Client/Definitions/ControllerSchemeDefinition.cpp"
    --replace "    CRefString result = InputButtonFindActionIconName(eButton, fLabelVersion, ptPlayer)$<SEMICOLON>"
              "    CRefString result = InputButtonFindActionIconName(eButton, fLabelVersion, ptPlayer)$<SEMICOLON> { const char * D3ModIconsActionName(const char *)$<SEMICOLON> if (const char * szXbox = D3ModIconsActionName(result.str())) result = szXbox$<SEMICOLON> }")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/controller_icons.cpp")
# Controller button remapping (issue #39; settings controls, controls_p2..4, from the Options
# menu's "Mods: Controls"): the control scheme's defaults for the potion, target lock, Town
# Portal and skill slots come from src/mods/controls.cpp, per player, so the game's prompts
# follow. The menus' own buttons (arBindings) are left alone. The skill bar's button under
# each skill is asked for by the skill's slot, not by the button the slot started on.
set(_scheme "X/Client/Definitions/ControllerSchemeDefinition.cpp")
d3_patch_source_lines("${_scheme}" [=[static const InputButton cgtDefaultSkillBindings[6] = { 0, 7, 2, 3, 1, 6 };]=]
                      [=[static const InputButton cgtDefaultSkillBindings[6] = { 0, 7, 2, 3, 1, 6 }; int D3ModControlsButton(int, int, int);  // src/mods/controls.cpp
static inline int sD3ModController(const Player * ptPlayer) { return ptPlayer ? ptPlayer->nControllerIndex : -1; }]=])
d3_patch_source_lines("${_scheme}" [=[    InputButton eBinding = cgtPotionQuickUseDefault;
    if (ptPlayer && ptPlayer->snoControllerBinding != SNO_NONE)]=] [=[    InputButton eBinding = D3ModControlsButton(sD3ModController(ptPlayer), 0, cgtPotionQuickUseDefault);
    if (ptPlayer && ptPlayer->snoControllerBinding != SNO_NONE)]=])
foreach(_binding "cgtPotionQuickUseDefault|0" "cgtTownPortalDefault|2" "cgtTargetLockDefault|1")
    string(REPLACE "|" ";" _binding "${_binding}")
    list(GET _binding 0 _default)
    list(GET _binding 1 _what)
    d3_patch_source_lines("${_scheme}" "        InputButton eBinding = ${_default};
        Player * ptControllingPlayer = PlayerGetByControllerIndex(tInput.tBufControllerData.nControllerIndex);"
        "        Player * ptControllingPlayer = PlayerGetByControllerIndex(tInput.tBufControllerData.nControllerIndex);
        InputButton eBinding = D3ModControlsButton(ptControllingPlayer ? ptControllingPlayer->nControllerIndex : tInput.tBufControllerData.nControllerIndex, ${_what}, ${_default});")
endforeach()
d3_patch_source_lines("${_scheme}" [=[            if (cgtDefaultSkillBindings[i] == eInputButton)]=]
                      [=[            if (D3ModControlsButton(sD3ModController(ptPlayer), 10 + i, cgtDefaultSkillBindings[i]) == eInputButton)]=])
d3_patch_source_lines("${_scheme}" [=[    return cgtDefaultSkillBindings[nSlot];]=]
                      [=[    return D3ModControlsButton(sD3ModController(ptPlayer), 10 + nSlot, cgtDefaultSkillBindings[nSlot]);]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleHUD.cpp"
    [=[        tBinding.SetText(Controller::GetActionButtonIconName(Controller::GetSlotFromButton(tSkillInfo.eControllerButton, ptPlayer), ptPlayer, TRUE).str(), FALSE);]=]
    [=[        tBinding.SetText(Controller::GetActionButtonIconName(eSkillButton, ptPlayer, TRUE).str(), FALSE);]=])

# Skill-bar button icons only (src/mods/controller_icons.cpp), after the Controls patch above:
# give the seven HUD bindings their own icon names so no other prompt changes style.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleHUD.cpp"
    [=[        tBinding.SetText(Controller::GetActionButtonIconName(eSkillButton, ptPlayer, TRUE).str(), FALSE);]=]
    [=[        tBinding.SetText(D3ModSkillIconName(Controller::GetActionButtonIconName(eSkillButton, ptPlayer, TRUE).str()).str(), FALSE);]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleHUD.cpp"
    [=[        tPotionButtonText.SetText(sIconName.str(), FALSE);]=]
    [=[        tPotionButtonText.SetText(D3ModSkillIconName(sIconName.str()).str(), FALSE);]=])

list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/controls.cpp")
# From the PS4's data, the What's New pages the Switch version shows at the first start (the
# "New on Nintendo Switch" panel, and the pages on patches and the Necromancer, whose Season
# Features tab is the only way to the season's page) are not opened. Issue #28;
# src/mods/switch_pages.cpp.
d3_patch_source("X/Client/UserInterface/Console/UIConsoleWhatsNewNX64.cpp"
    --replace "#include \"../../../../BlizzardCore/Include/Blizzard/Types.h\""
              "#include \"../../../../BlizzardCore/Include/Blizzard/Types.h\"@D3_PATCH_NEWLINE@bool D3ModNonSwitchData()$<SEMICOLON>  // src/mods/switch_pages.cpp"
    --replace "    return Prefs::GetWhatsNewSeenNX64() < LATEST_WHATS_NEW_VERSION_NX64$<SEMICOLON>"
              "    return !D3ModNonSwitchData() && Prefs::GetWhatsNewSeenNX64() < LATEST_WHATS_NEW_VERSION_NX64$<SEMICOLON>")
d3_patch_source("X/Client/UserInterface/Console/UIConsoleWhatsNew.cpp"
    --replace "#include \"../../../../BlizzardCore/Include/Blizzard/Types.h\""
              "#include \"../../../../BlizzardCore/Include/Blizzard/Types.h\"@D3_PATCH_NEWLINE@bool D3ModNonSwitchData()$<SEMICOLON>  // src/mods/switch_pages.cpp"
    --replace "    return Prefs::GetWhatsNewSeen() < LATEST_WHATS_NEW_VERSION$<SEMICOLON>"
              "    return !D3ModNonSwitchData() && Prefs::GetWhatsNewSeen() < LATEST_WHATS_NEW_VERSION$<SEMICOLON>")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/switch_pages.cpp")
# The Whimsyshire steed (setting whimsy_steed, at the next start) recolours the Crusader's
# Steed Charge textures through the same hook (src/mods/steed.cpp).
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/steed.cpp")

# From the PS4's data, Options > Controller opens the PS4's own controller screen: the
# Switch's screen is there too, but not its controller pictures
# (src/mods/controller_layout.cpp).
if(D3_NO_SWITCH)
    foreach(_line 1984 2288)
        d3_patch_source_lines("X/Client/UserInterface/UI.cpp"
            "#line ${_line}\n                { SNOFileLookupGUID(UI_SNO, \"ConsoleControllerLayout_NX64\"), FALSE, FALSE },"
            "#line ${_line}\n                { [] { SNO D3ModControllerLayoutSNO(); return D3ModControllerLayoutSNO(); }(), FALSE, FALSE },")
    endforeach()
    d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleControllerLayout.cpp"
        "void SetControllerFields()\n\n{"
        "void SetControllerFields()\n\n{ bool D3ModControllerLayoutFill(const UIID &, bool); if (D3ModControllerLayoutFill(UIWND_CONSOLE_CONTROLLER_LAYOUT, true)) return;")
    d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleControllerLayout.cpp"
        "void RefreshDisplayedControllerLayout()\n\n{"
        "void RefreshDisplayedControllerLayout()\n\n{ bool D3ModControllerLayoutFill(const UIID &, bool); if (D3ModControllerLayoutFill(UIWND_CONSOLE_CONTROLLER_LAYOUT, false)) return;")
    list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/controller_layout.cpp")
endif()

# D3_MOD_CHEATS=1 (setting cheats) puts F1 (the hero to the level cap) and F2 (100 paragon
# levels) on the keyboard. The Mods menu's Cheats page works either way (src/mods/cheats.cpp).
# The server's update calls it once per update, right after the game's own Lua scripts, so
# it runs on the server's thread like a quest script.
set(D3_MOD_CHEATS "" CACHE STRING "Mod: the cheat keys F1 (level cap) and F2 (+100 paragon); 1 to turn on, empty for off")
# The call's own block declares it, so the patch adds no line before the original's.
d3_patch_source("X/Server/SGame.cpp"
    --replace "        LuaScriptUpdate()$<SEMICOLON>"
              "        LuaScriptUpdate()$<SEMICOLON> { void D3ModCheatsUpdate()$<SEMICOLON> D3ModCheatsUpdate()$<SEMICOLON> }")
# The cheats' game rules turn a game type's GameParamFlags on or off.
d3_patch_source("X/Common/Game.cpp"
    --replace "    return (tGCD.tTemplate.uFlags >> eFlag) & 1$<SEMICOLON>"
              "    { unsigned long long D3ModRulesApply(unsigned long long)$<SEMICOLON> return (D3ModRulesApply(tGCD.tTemplate.uFlags) >> eFlag) & 1$<SEMICOLON> }")
# A save whose spoken language is one this copy has no files for (made with an American
# copy, played with a European one that has enGB and no enUS: issue 18) would offer, after
# "Press any button", to download that language, which nothing here can do. When the language
# the game runs in is installed, the save is switched to it instead and nothing is shown.
d3_patch_source_lines("X/Common/Game.cpp" [=[    BOOL bNotInstalled = blz::find(tDetectedLocales.begin(), tDetectedLocales.end(), eXLocale) == tDetectedLocales.end();
]=] [=[    BOOL bNotInstalled = blz::find(tDetectedLocales.begin(), tDetectedLocales.end(), eXLocale) == tDetectedLocales.end();
    if (bNotInstalled && blz::find(tDetectedLocales.begin(), tDetectedLocales.end(), UnicodeText::GetCurrentLocale()) != tDetectedLocales.end())
    {
        Prefs::GetMutableGameplayPrefs().SetSelectedAudioLocale(UnicodeText::GetCurrentLocale());
        return false;
    }
]=])
# A save whose spoken language this copy doesn't have, with no American English to fall back
# on, started the game in the first language installed: a Brazilian PS4 copy with esMX and ptBR
# and no English (CUSA00243) ran in Spanish with a save made on an American copy. The language
# the game was started in (src/nn/oe/oe.cpp GetDesiredLanguage: ptBR for that copy) comes first,
# when installed.
d3_patch_source_lines("X/Common/Game.cpp" [=[            else
            {
                eXLocale = DetectFirstInstalledLocale();
            }
]=] [=[            else if (blz::find(tDetectedLocales.begin(), tDetectedLocales.end(), Console::Utilities::GetSystemLanguage()) != tDetectedLocales.end())
            {
                eXLocale = Console::Utilities::GetSystemLanguage();
            }
            else
            {
                eXLocale = DetectFirstInstalledLocale();
            }
]=])
# The text language (numbers, grammar, the films' subtitle folder) comes from the save too, and
# was kept when the copy has no files for it: a save made with an American copy kept enUS on a
# Brazilian copy with no English (decimal point, not comma). Then the language the game's
# files are read in is used instead.
d3_patch_source_lines("X/Common/SNO/SNOFiles.cpp" [=[        if (!fFound)
            eDesiredLocale = eDefaultLocale;
]=] [=[        if (!fFound)
            eDesiredLocale = eDefaultLocale;
        { bool D3TextLocaleInstalled(const char *); if (eDesiredLocale != eXLocale && !D3TextLocaleInstalled(XLocaleToString(eDesiredLocale))) eDesiredLocale = eXLocale; }
]=])
# An archive the game opens first that will not open (issue 290) ends in "Game check failed:
# line 7982" and nothing else: the log says which one and where it was looked for first
# (src/nn/fs/fs.cpp). On its line, so the line number holds.
d3_patch_source_lines("X/Common/SNO/SNOFiles.cpp"
    [=[    ReportLocalizedError_MpqOpenError(UnicodeText::GetCurrentLocale());]=]
    [=[    { void d3_report_archive_error(const char *); d3_report_archive_error(sPath.str()); } ReportLocalizedError_MpqOpenError(UnicodeText::GetCurrentLocale());]=])
# After "Press any button" (and from Options), the save's text language is applied again: the
# same check, so a language the copy has no archives for gives way to the one its files are read in.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleOptionsDataSource.cpp" [=[        const GameplayPrefs & tGameplayPrefs = Prefs::GetGameplayPrefs(); // line 1038
        m_eTextLocaleOverride = tGameplayPrefs.GetSelectedTextLocale();
]=] [=[        const GameplayPrefs & tGameplayPrefs = Prefs::GetGameplayPrefs(); // line 1038
        m_eTextLocaleOverride = tGameplayPrefs.GetSelectedTextLocale();
        if (m_eTextLocaleOverride != UnicodeText::GetCurrentLocale() && !::D3TextLocaleInstalled(XLocaleToString(m_eTextLocaleOverride))) m_eTextLocaleOverride = UnicodeText::GetCurrentLocale();
]=])
# (declared at file scope: a declaration inside the function would land in its namespace)
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleOptionsDataSource.cpp" [=[#include "../../../Sigma/UnicodeText.h"
]=] [=[#include "../../../Sigma/UnicodeText.h"
bool D3TextLocaleInstalled(const char *);  // src/mods/language_packs.cpp
bool D3LanguageMissing(int32, int32, bool);  // src/mods/language_packs.cpp
]=])
# A text or spoken language picked in Options that the copy has no archives for (a Switch
# language pack the setup was not given: issue 122) is not taken: a message says which pack is
# needed and the language in use stays, instead of the silent fall-back above. A Switch copy has
# the text of every language it lists (Japanese, Chinese and Korean included), so only a spoken
# language can need a pack there; the text checks above apply to PS4 copies
# (src/mods/language_packs.cpp D3TextLocaleInstalled).
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleOptionsDataSource.cpp" [=[    case TEXT_LANGUAGE_OVERRIDE: {
            GameplayPrefs & tPrefs = Prefs::GetMutableGameplayPrefs();
]=] [=[    case TEXT_LANGUAGE_OVERRIDE: { if (::D3LanguageMissing(m_eTextLocaleOverride, UI_GetPrimaryUIController(), true)) { m_eTextLocaleOverride = Prefs::GetGameplayPrefs().GetSelectedTextLocale(); UI_GetConsoleListBoxFromID(GetListDataSource().m_idList).ResetAllItems(); break; }
            GameplayPrefs & tPrefs = Prefs::GetMutableGameplayPrefs();
]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleOptionsDataSource.cpp" [=[    case AUDIO_LANGUAGE_OVERRIDE: {

            int32 nController = UI_GetPrimaryUIController();
]=] [=[    case AUDIO_LANGUAGE_OVERRIDE: { if (::D3LanguageMissing(m_eAudioLocaleOverride, UI_GetPrimaryUIController(), false)) { m_eAudioLocaleOverride = Prefs::GetGameplayPrefs().GetSelectedAudioLocale(); UI_GetConsoleListBoxFromID(GetListDataSource().m_idList).ResetAllItems(); break; }

            int32 nController = UI_GetPrimaryUIController();
]=])
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/language_packs.cpp")
# With the KEEP_ALL_SCENES_ACTIVE rule, which loads a whole world when it is made, the
# server also sends the hero every scene of it, as for a world flagged to be treated
# as one scene, instead of only those around the hero: the free camera (D3_MOD_DEV_TOOLS)
# can then fly over all of it.
d3_patch_source("X/Server/Network/KnownList.cpp"
    --replace "    BOOL bTreatAsOneScene = WorldTreatAsOneScene(idSWorld)$<SEMICOLON>"
              "    BOOL bTreatAsOneScene = WorldTreatAsOneScene(idSWorld) || GameIsParamFlagSet(GPF_KEEP_ALL_SCENES_ACTIVE)$<SEMICOLON>")
# The client draws at most 2560 scene sub-objects a frame and stops the game past that;
# a camera looking over a whole loaded world sees far more, so the list (moved off the
# stack, as it is now ~4 MB) holds 32768.
d3_patch_source("X/Client/Scene.cpp"
    --replace "    ThreadedSubObjectInfo arThreadedSubObjectInfo[2560]$<SEMICOLON>"
              "    static ThreadedSubObjectInfo arThreadedSubObjectInfo[32768]$<SEMICOLON>"
    --replace "        if (nVisibleSubObjectCount >= 2560)"
              "        if (nVisibleSubObjectCount >= 32768)")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/cheats.cpp")
# Switch cheat codes the player supplies, matched to the mods above (issue 69).
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/cheat_codes.cpp")

# Developer starts (src/mods/dev.cpp), which the release still has the code for, at the
# next start: D3_MOD_LOAD_WORLD=<world name> (setting load_world) skips the menus and starts a
# local game in that world with a developer account, as Blizzard's developer builds could;
# D3_MOD_BLIZZCON=1 (setting blizzcon) starts the BlizzCon demo (level-70 demo heroes,
# straight into a Greater Rift), as -blizzcon does. The demo's title screen loads fewer UI
# files than 2.7.7's game screens need, so it is given the usual set.
set(D3_MOD_LOAD_WORLD "" CACHE STRING "Mod: start straight into this world (an SNO name); empty for the menus")
set(D3_MOD_BLIZZCON "" CACHE STRING "Mod: the BlizzCon demo; 1 to turn on, empty for off")
# D3_MOD_DEV_TOOLS=1 (setting dev_tools): F5 the screenshot camera, F6 the target's internal
# name, F7 the controller view, developer views the game still draws once switched on; F9 a
# free camera. F8 opens the Mods menu either way.
set(D3_MOD_DEV_TOOLS "" CACHE STRING "Mod: developer views on F5-F7 and a free camera on F9; 1 to turn on, empty for off")
# D3_PS4_PACK: parts of the PS4 pack (Textures, Video, Sound, Fonts, comma-separated), which the
# build makes with tools/ps4/ps4pack.py from your own copy of the PS4 release in D3_PS4_DIR
# (the folder holding its CPKs/, or one holding the base game's and the update's folders;
# game/ps4 when empty). The Loose Files mod reads the pack, so
# it is turned on. The pack itself is made in CMakeLists.txt, once the save folder is known.
set(D3_PS4_PACK "" CACHE STRING "Mod: the PS4 pack's parts (Textures, Video, Sound, Fonts; comma-separated), from your own PS4 copy; empty for none")
set(D3_PS4_DIR "" CACHE PATH "Your PS4 copy for D3_PS4_PACK: the folder holding CPKs/, or one holding the base game and update folders; empty for game/ps4")
if(D3_PS4_PACK AND NOT D3_MOD_LOOSE_FILES)
    message(STATUS "Mod: the PS4 pack turns on loose game data files")
    set(D3_MOD_LOOSE_FILES 1 CACHE STRING "Mod: read game data files from <save folder>/loose before the archives; 1 to turn on, empty for off" FORCE)
endif()
if(TRUE)
    d3_patch_source("X/Client/UserInterface/UI.cpp"
        --replace "        if (CmdLineGetParams()->tBitArray.Test(CMDLINE_BLIZZCON_BIT))"
                  "        if (!d3_mod_start_on(\"blizzcon\") && CmdLineGetParams()->tBitArray.Test(CMDLINE_BLIZZCON_BIT))")
    d3_patch_source("X/Client/Input/InputNX64.cpp"
        --replace "    if ( sgtNX64Globals.bWasControllerAppShown )"
                  "    { void D3ModDevToolsUpdate()$<SEMICOLON> D3ModDevToolsUpdate()$<SEMICOLON> } if ( sgtNX64Globals.bWasControllerAppShown )")
    # Photo mode's pictures are stitched from tiles, so the colour-correction pass, whose
    # saturation texture darkens the edges of the screen, is skipped while one is taken,
    # as Blizzard's own tiled screenshots skipped it (APP_DRAW_HIGH_RES_SCREENSHOT_BIT).
    d3_patch_source("X/Client/PostFX.cpp"
        --replace "enum { POSTFX_ENABLE_HDR_BIT = 0, POSTFX_ENABLE_COLOR_CORRECTION_BIT = 1 }$<SEMICOLON>"
                  "enum { POSTFX_ENABLE_HDR_BIT = 0, POSTFX_ENABLE_COLOR_CORRECTION_BIT = 1 }$<SEMICOLON> bool D3ModPhotoPlainColor()$<SEMICOLON>"
        --replace "                if ((ptFXGlobals->dwFlags & (1 << POSTFX_ENABLE_COLOR_CORRECTION_BIT)) && !AppDrawFlagIsSet(APP_DRAW_HIGH_RES_SCREENSHOT_BIT))"
                  "                if ((ptFXGlobals->dwFlags & (1 << POSTFX_ENABLE_COLOR_CORRECTION_BIT)) && !AppDrawFlagIsSet(APP_DRAW_HIGH_RES_SCREENSHOT_BIT) && !D3ModPhotoPlainColor())"
        --replace "    if ((ptFXGlobals->dwFlags & (1 << POSTFX_ENABLE_COLOR_CORRECTION_BIT)) && !AppDrawFlagIsSet(APP_DRAW_HIGH_RES_SCREENSHOT_BIT))"
                  "    if ((ptFXGlobals->dwFlags & (1 << POSTFX_ENABLE_COLOR_CORRECTION_BIT)) && !AppDrawFlagIsSet(APP_DRAW_HIGH_RES_SCREENSHOT_BIT) && !D3ModPhotoPlainColor())")
    # The red outline around the monster the hero targets (PostFXHighlight, issue #55): the
    # highlighted shapes are blurred across, then down (3 bilinear taps, the middle one and one
    # 1.2 texels each side), and the blur is drawn where the shapes are not.
    #  - The PS4's shader files for those blurs ("PostFX Highlight Horizontal/Vertical
    #    Blur_con_ppc") pair a vertex program that adds the first tap's offset to the texture
    #    coordinate it hands on (as the Switch's does, whose pixel program samples the three
    #    coordinates it is given) with a pixel program that adds all three offsets to that
    #    coordinate again (as the PS4's bloom blur, whose vertex program adds none). With PS4
    #    shaders every sample was 1.2 texels left, then up, so the blur sat 1.2 px right of and
    #    below the shapes: the outline was thick on their bottom and right edges and all but gone
    #    on the top and left. The first tap is now the middle one, with no offset: the PS4's
    #    pair and the Switch's then read the same three places with the same weights (the
    #    pixel programs weigh tap 0 by w.x, tap 1 by w.y and tap 2 by w.z the same way).
    #  - The taps are 1.2 texels whatever the render size, so at 2160 lines the outline was half
    #    as thick on screen as at 1080. They are scaled by the render height over 1080 (never
    #    below 1): the same blur as at 1080p, at the finer resolution.
    foreach(_axis IN ITEMS X Y)
        if(_axis STREQUAL "X")
            set(_uv "flU")
            set(_other "flV")
            set(_old [=[        tFilter.uvSample[0].flU = -(1.0f + flBlurKernelX[0] / flWeight01);
        tFilter.uvSample[0].flV = 0.0f;
        tFilter.uvSample[1].flU = 0.0f;
        tFilter.uvSample[1].flV = 0.0f;
        tFilter.uvSample[2].flU = 1.0f + flBlurKernelX[4] / flWeight34;
        tFilter.uvSample[2].flV = 0.0f;

]=])
        else()
            set(_uv "flV")
            set(_other "flU")
            set(_old [=[        tFilter.uvSample[0].flU = 0.0f;
        tFilter.uvSample[0].flV = -(1.0f + flBlurKernelY[0] / flWeight01);
        tFilter.uvSample[1].flU = 0.0f;
        tFilter.uvSample[1].flV = 0.0f;
        tFilter.uvSample[2].flU = 0.0f;
        tFilter.uvSample[2].flV = 1.0f + flBlurKernelY[4] / flWeight34;

]=])
        endif()
        # (With the blank line after them: sPostFXBlurGaussian5x5 has the same lines, with no
        # blank line after.)
        string(CONFIGURE [=[        // Mod (cmake/DecompSources.cmake, issue #55): tap 0 the middle one, taps 1 and 2 the
        // sides, scaled with the render height. Weights: tap 1 its side's, tap 0 and tap 2
        // theirs over what tap 1 leaves (the pixel program mixes them as (w.x t0 + w.z t2)
        // (1 - w.y) + w.y t1).
        {
            const float flScale = (float)(rectViewport.bottom - rectViewport.top) > 1080.0f ? (float)(rectViewport.bottom - rectViewport.top) / 1080.0f : 1.0f;
            flBlurWeights[0] = flBlurKernel@_axis@[2] / (1.0f - flWeight01);
            flBlurWeights[1] = flWeight01;
            flBlurWeights[2] = flWeight34 / (1.0f - flWeight01);
            tFilter.uvSample[0].@_uv@ = 0.0f;
            tFilter.uvSample[1].@_uv@ = -(1.0f + flBlurKernel@_axis@[0] / flWeight01) * flScale;
            tFilter.uvSample[2].@_uv@ = (1.0f + flBlurKernel@_axis@[4] / flWeight34) * flScale;
            tFilter.uvSample[0].@_other@ = 0.0f;
            tFilter.uvSample[1].@_other@ = 0.0f;
            tFilter.uvSample[2].@_other@ = 0.0f;
        }

]=] _new @ONLY)
        d3_patch_source_lines("X/Client/PostFX.cpp" "${_old}" "${_new}")
    endforeach()
    # The menus' stick (ConsoleInputUtilities.cpp), mostly for the on-screen stick, whose thumb
    # is never quite straight: a four-way menu (the Mods menu's grids) takes the stick's
    # stronger axis instead of ignoring anything off straight, and a held direction waits
    # 0.4 s before it repeats. See the comments in the patched function.
    d3_patch_source_lines("X/Client/UserInterface/Console/ConsoleInputUtilities.cpp" [=[AnalogStickInputFilter::Rule::ID AnalogStickInputFilter::HandleInput(const Vector2D& vecStickPos,
                                                                    BOOL bIgnoreSpeedLimiter) {
    if (IsInputInDeadZone(vecStickPos)) {
        if (!bIgnoreSpeedLimiter) {
            m_tSpeedLimiter.ResetLastInputTime();
        }

        return Rule::IN_DEAD_ZONE;
    }

]=] [=[// Mod (cmake/DecompSources.cmake, "menu stick"): how many steps a filter has taken in the
// direction held, for the longer first repeat. A small table by the filter's address: the
// filters are members of the menus and their globals, which last.
static int32 & D3ModStickSteps(const void * pFilter) {
    static struct { const void * pKey; int32 nSteps; } sgaSlots[64];
    static uint32 sgnNext;
    for (uint32 i = 0; i < 64; i++) {
        if (sgaSlots[i].pKey == pFilter) {
            return sgaSlots[i].nSteps;
        }
    }
    const uint32 n = sgnNext++ % 64;
    sgaSlots[n].pKey = pFilter;
    sgaSlots[n].nSteps = 0;
    return sgaSlots[n].nSteps;
}

AnalogStickInputFilter::Rule::ID AnalogStickInputFilter::HandleInput(const Vector2D& vecRawStickPos,
                                                                    BOOL bIgnoreSpeedLimiter) {
    // A four-way filter (FILTER_DIRECTIONAL) took only a stick within 0.3 of an axis and
    // ignored the rest, so a thumb a little off straight flickered between a direction and
    // nothing, and each return to the direction stepped again at once. The stick now counts
    // as its stronger axis, and stays on the axis it is on until the other is clearly stronger.
    Vector2D vecStickPos = vecRawStickPos;
    if (m_arRules.size() == 4 && m_arRules[0].id == RULE_STICK_UP && m_arRules[0].vecMinStickPos.y == 0.0f) {
        const float flX = vecStickPos.x < 0 ? -vecStickPos.x : vecStickPos.x;
        const float flY = vecStickPos.y < 0 ? -vecStickPos.y : vecStickPos.y;
        BOOL bVertical = flY >= flX;
        if (m_idLastRuleUsed == RULE_STICK_LEFT || m_idLastRuleUsed == RULE_STICK_RIGHT) {
            bVertical = flY > flX * 1.5f;
        } else if (m_idLastRuleUsed == RULE_STICK_UP || m_idLastRuleUsed == RULE_STICK_DOWN) {
            bVertical = flX <= flY * 1.5f;
        }
        if (bVertical) {
            vecStickPos.x = 0.0f;
        } else {
            vecStickPos.y = 0.0f;
        }
    }
    if (IsInputInDeadZone(vecStickPos)) {
        if (!bIgnoreSpeedLimiter) {
            m_tSpeedLimiter.ResetLastInputTime();
            D3ModStickSteps(this) = 0;
        }

        return Rule::IN_DEAD_ZONE;
    }

]=])
    d3_patch_source_lines("X/Client/UserInterface/Console/ConsoleInputUtilities.cpp" [=[    Rule::ID idResult = Rule::IGNORE_INPUT;

    for (uint32 i = 0; i < m_arRules.size(); i++) {
        Rule& tRule = m_arRules[i];
        if (vecStickPos.x >= tRule.vecMinStickPos.x && vecStickPos.y >= tRule.vecMinStickPos.y &&
            vecStickPos.x <= tRule.vecMaxStickPos.x && vecStickPos.y <= tRule.vecMaxStickPos.y) {
            idResult = tRule.id;
            break;
        }
    }

    if (!bIgnoreSpeedLimiter) {
        if (!m_tSpeedLimiter.HasWaitTimeExpired(m_nInputDelayTime) && idResult == m_idLastRuleUsed) {
            return Rule::IGNORE_INPUT;
        }

        m_tSpeedLimiter.UpdateLastInputTime();
    }

]=] [=[    Rule::ID idResult = Rule::IGNORE_INPUT;

    for (uint32 i = 0; i < m_arRules.size(); i++) {
        Rule& tRule = m_arRules[i];
        if (vecStickPos.x >= tRule.vecMinStickPos.x && vecStickPos.y >= tRule.vecMinStickPos.y &&
            vecStickPos.x <= tRule.vecMaxStickPos.x && vecStickPos.y <= tRule.vecMaxStickPos.y) {
            idResult = tRule.id;
            break;
        }
    }

    if (!bIgnoreSpeedLimiter) {
        // A held direction waits longer before its first repeat (0.4 s), as a d-pad does, so
        // a push is one step; then it repeats at the menu's own rate.
        int32 & nSteps = D3ModStickSteps(this);
        if (idResult != m_idLastRuleUsed) {
            nSteps = 0;
        }
        const uint32 nWait = nSteps == 1 && m_nInputDelayTime > 0 && m_nInputDelayTime < 400 ? 400 : m_nInputDelayTime;
        if (!m_tSpeedLimiter.HasWaitTimeExpired(nWait) && idResult == m_idLastRuleUsed) {
            return Rule::IGNORE_INPUT;
        }
        nSteps++;

        m_tSpeedLimiter.UpdateLastInputTime();
    }

]=])
    # The Mods menu is the developer "designer menu" (F8): the release dropped its setup and
    # list code, and runs none of its entries' commands; src/mods/designer_menu.inc supplies
    # both, with the mods' settings as its entries.
    d3_patch_source("X/Client/UserInterface/Console/UIConsoleDesignerMenu.cpp"
        --replace "DesignerMenuGlobals * sgptDesignerMenuGlobals$<SEMICOLON>"
                  "DesignerMenuGlobals * sgptDesignerMenuGlobals$<SEMICOLON> static void D3ModDesignerCommand(LPCSTR)$<SEMICOLON>"
        --replace "        puszCurrentCommand += strlen(puszCurrentCommand)$<SEMICOLON>"
                  "        D3ModDesignerCommand(puszCurrentCommand)$<SEMICOLON> puszCurrentCommand += strlen(puszCurrentCommand)$<SEMICOLON>"
        --append "#include \"${PROJECT_SOURCE_DIR}/src/mods/designer_menu.inc\"")
    # Starting a game in the dueling world (D3_LOAD_WORLD=PvP_Duel_Small) gave the hero the
    # arena's ghost buff before the hero's actor existed; it is skipped until there is one.
    d3_patch_source("X/Server/SWorld.cpp"
        --replace "        SPlayerGhostedBuffApply(ACDGet(ptPlayerToUse->idPlayerACD), FALSE)$<SEMICOLON>"
                  "        if (ACDTryToGet(ptPlayerToUse->idPlayerACD)) SPlayerGhostedBuffApply(ACDGet(ptPlayerToUse->idPlayerACD), FALSE)$<SEMICOLON>")
    # D3_SUBSCENE=<n> (dev.cpp): the release's debug sub-scene override, set at start-up and
    # used only for clusters that have that variant.
    d3_patch_source("X/Common/Game.cpp"
        --replace "    sgtAppGlobals.nSubSceneOverride = -1$<SEMICOLON>"
                  "    { int D3ModSubSceneOverride()$<SEMICOLON> sgtAppGlobals.nSubSceneOverride = D3ModSubSceneOverride()$<SEMICOLON> }")
    d3_patch_source("X/Common/DRLG.cpp"
        --replace "        if (tAppGlobals.nSubSceneOverride >= 0)"
                  "        if (tAppGlobals.nSubSceneOverride >= 0 && [&] { int32 n = tCluster.tDefaultSubSceneGroup.nNumSubScenes$<SEMICOLON> for (int32 g = 0$<SEMICOLON> g < tCluster.nNumSubSceneGroups$<SEMICOLON> g++) n += tCluster.arSubSceneGroups[g].nNumSubScenes$<SEMICOLON> return tAppGlobals.nSubSceneOverride < n$<SEMICOLON> }())")
    # Two test scenes missing from the game's file list are added once it is read (dev.cpp).
    d3_patch_source("X/Common/SNO/SNOTOC.cpp"
        --replace "    return Read(sPrepareSNOFilesFromTOC, sAppendEntryToSNOFiles, NULL) != FALSE$<SEMICOLON>"
                  "    BOOL bRead = Read(sPrepareSNOFilesFromTOC, sAppendEntryToSNOFiles, NULL) != FALSE$<SEMICOLON> { void D3ModSceneRegister()$<SEMICOLON> D3ModSceneRegister()$<SEMICOLON> } return bRead$<SEMICOLON>")
    # D3_POPULATION (dev.cpp): a level area takes the spawn population of that name, if it has
    # one, before the weighted pick, which skips weight-0 populations such as the rifts'
    # SPECIAL_Team3.
    d3_patch_source("X/Server/System/LevelArea.cpp"
        --replace "        if (ptLevelArea->nPopulationIndex == -1)"
                  "        { bool D3ModPopulationWanted(const char *)$<SEMICOLON> for (int32 i = 0$<SEMICOLON> i < ptLevelAreaDef->ptServerData->nSpawnPopulationCount$<SEMICOLON> i++) if (D3ModPopulationWanted(ptLevelAreaDef->ptServerData->arSpawnPopulations[i].szName)) ptLevelArea->nPopulationIndex = i$<SEMICOLON> } if (ptLevelArea->nPopulationIndex == -1)")
    # D3_SCENE_SWAP (src/mods/dev.cpp): every scene the server adds is first offered to the mod.
    d3_patch_source("X/Server/SScene.cpp"
        --replace "SSceneID SSceneAdd(const SNO snoScene,"
                  "SSceneID SSceneAdd(SNO snoScene,"
        --replace "    SSceneID idSScene = tSGame.ptSScenes->ElementNew()$<SEMICOLON>"
                  "    { unsigned int D3ModSceneSwap(unsigned int)$<SEMICOLON> snoScene = D3ModSceneSwap(snoScene)$<SEMICOLON> } SSceneID idSScene = tSGame.ptSScenes->ElementNew()$<SEMICOLON>")
    # D3_GAME_TYPE (dev.cpp): the game type of the game a D3_LOAD_WORLD start makes. The
    # console client starts such a game as type "none", through GamePlayWorld, and would not
    # start a PvP type at all, so the type is set only on the game GamePlayWorld creates.
    d3_patch_source("X/Common/Game.cpp"
        --replace "    strcpy(tParams.szGameName, \"GamePlayWorld\")$<SEMICOLON>"
                  "    strcpy(tParams.szGameName, \"GamePlayWorld\")$<SEMICOLON> { int D3ModDevGameType()$<SEMICOLON> int n = D3ModDevGameType()$<SEMICOLON> if (n >= 0) tParams.eGameType = (GameType)n$<SEMICOLON> }")
    # 2.7.7's UI has no PvP health bar (game_dialog_main.HPBar_PVP), which a PvP game type
    # builds its bars from; the usual bar is used instead.
    d3_patch_source("X/Client/UserInterface/Interface/UIGame.cpp"
        --replace "GameTypeIsPvP() ? \"Game:game_dialog_main.HPBar_PVP\" : \"Game:game_dialog_main.HPBar\""
                  "\"Game:game_dialog_main.HPBar\"")
    # A PvP game type's pregame and round-end buffs use powers 2.7.7's global list no longer
    # names (GLOBALSNO_POWERS_PVP_SKIRMISH_BUFF, _ROUNDEND_BUFF), and a buff with no power
    # crashes the passive checks when a duel starts; they are skipped. The pregame countdown
    # then leaves heroes able to fight, and the round's end does not freeze them.
    # A new hero joins the team the server was told to put it in (team 0 for a local hero),
    # or the team with fewest players when the game's PvP flag is set, which nothing in 2.7.7
    # sets any more; a PvP game type's heroes all joined team 0, leaving the other empty, and
    # the match ended as soon as its round started. In a PvP game type they are balanced.
    d3_patch_source("X/Common/TeamCommon.cpp"
        --replace "    if (tPlayer.eJoinTeam != TEAM_INVALID)"
                  "    if (tPlayer.eJoinTeam != TEAM_INVALID && !GameTypeIsPvP())"
        --replace "    if (SGameIsPvPFlagSet())"
                  "    if (SGameIsPvPFlagSet() || GameTypeIsPvP())")
    # D3_PVP_LOG (src/mods/pvp_trace.inc): the match's state while a PvP game type runs.
    d3_patch_source("X/Server/PVP.cpp"
        --replace "    PVPGameState eGameState = GameGetPVPGameState()$<SEMICOLON>"
                  "    { void D3ModPvpTrace()$<SEMICOLON> D3ModPvpTrace()$<SEMICOLON> } PVPGameState eGameState = GameGetPVPGameState()$<SEMICOLON>"
        --append "#include \"${PROJECT_SOURCE_DIR}/src/mods/pvp_trace.inc\""
        --replace "    SNO snoBuff = GlobalSNOGet(GLOBALSNO_POWERS_PVP_SKIRMISH_BUFF)$<SEMICOLON>"
                  "    SNO snoBuff = GlobalSNOGet(GLOBALSNO_POWERS_PVP_SKIRMISH_BUFF)$<SEMICOLON> if (snoBuff == SNO_NONE) return$<SEMICOLON>"
        --replace "    tBuffStartData.pExpirationEffect = sEnrageBuffApply$<SEMICOLON>"
                  "    tBuffStartData.pExpirationEffect = sEnrageBuffApply$<SEMICOLON> if (snoBuff == SNO_NONE) return$<SEMICOLON>"
        --replace "    tBuffStartData.bFailsIfImmobilizeImmune = FALSE$<SEMICOLON>"
                  "    tBuffStartData.bFailsIfImmobilizeImmune = FALSE$<SEMICOLON> if (snoBuff == SNO_NONE) return$<SEMICOLON>"
        --replace "    tBuffStartData.pOnGetHitEffect = sEnrageBuffUpdateDOT$<SEMICOLON>"
                  "    tBuffStartData.pOnGetHitEffect = sEnrageBuffUpdateDOT$<SEMICOLON> if (snoBuff == SNO_NONE) return$<SEMICOLON>")
    if(NOT D3_DEDICATED_PROBE)
        d3_patch_source("X/Common/Shell/MainNX64.cpp"
            --replace "    if (gtCmdLineParams.eTestType != TESTTYPE_NONE)"
                      "    { void D3ModDevStartup(CmdLineParams &)$<SEMICOLON> D3ModDevStartup(gtCmdLineParams)$<SEMICOLON> } if (gtCmdLineParams.eTestType != TESTTYPE_NONE)")
    endif()
    list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/dev.cpp")
endif()

# Discord presence (setting discord; src/mods/presence.cpp, src/host/discord.cpp): the hero's
# level and class on the player's Discord profile, through the Discord program on their
# computer. D3ModDevToolsUpdate calls the mod once per input update. It needs a Discord
# application's id (D3_MOD_DISCORD_APP, setting discord_app); D3_MOD_DISCORD_IMAGE names an
# image uploaded to that application, shown beside the text.
set(D3_MOD_DISCORD 1 CACHE STRING "Mod: Discord presence through the Discord program; 1 for on, empty for off")
set(D3_MOD_DISCORD_APP "" CACHE STRING "Mod: the Discord application id the presence shows under (empty: no presence)")
set(D3_MOD_DISCORD_IMAGE "" CACHE STRING "Mod: the name of an image uploaded to that Discord application, shown beside the presence")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/presence.cpp")

# D3_MOD_LOOSE_FILES=1 reads game data files from <save folder>/loose (or D3_SNO_DIR) before
# the archives (src/mods/loose_files.cpp): a file there replaces the game's copy, and new ones
# named in its index.txt are added to the game's file list. tools/port10 makes such files from
# the 1.0 PC release's PvP arenas. Each file the game opens is first looked for in the folder.
set(D3_MOD_LOOSE_FILES "" CACHE STRING "Mod: read game data files from <save folder>/loose before the archives; 1 to turn on, empty for off")
if(D3_MOD_LOOSE_FILES)
    message(STATUS "Mod: loose game data files")
    d3_patch_source("X/Common/SNO/SNOFiles.cpp"
        --replace "            HSARCHIVE hArchive = 0$<SEMICOLON>"
                  "            HSARCHIVE hArchive = 0$<SEMICOLON> { BOOL D3ModSnoOverride(int32, uint32, LPCSTR, FileReference &)$<SEMICOLON> if (D3ModSnoOverride(tEntry.snoGroup, tEntry.uGuid, sSNOGroupNeedsName(tEntry.snoGroup) ? (LPCSTR)tEntry.GetName() : NULL, tRef)) { tSNOFileRef.tRef = tRef$<SEMICOLON> eLocale = XLOCALE_GLOBAL$<SEMICOLON> eSNOFileType = SNOFILETYPE_LOCAL$<SEMICOLON> return TRUE$<SEMICOLON> } }"
        # A PS4 file in the archives (running from the PS4's data) is read with the version the
        # game expects, as the folder's are (src/mods/loose_files.cpp).
        --replace "        if (!sSNOHeaderFromFileHeader(tSNOHeaderOnDisk, ptLazyData->tSNOFileHeader))"
                  "        { void D3ModSnoArchiveHeader(int32, void *)$<SEMICOLON> D3ModSnoArchiveHeader(ptSNOElement->tEntry.snoGroup, &tSNOHeaderOnDisk)$<SEMICOLON> } if (!sSNOHeaderFromFileHeader(tSNOHeaderOnDisk, ptLazyData->tSNOFileHeader))")
    # After the dev mods' patch of the same line, which this one still matches.
    d3_patch_source("X/Common/SNO/SNOTOC.cpp"
        --replace "Read(sPrepareSNOFilesFromTOC, sAppendEntryToSNOFiles, NULL) != FALSE"
                  "D3ModLooseRegister(Read(sPrepareSNOFilesFromTOC, sAppendEntryToSNOFiles, NULL) != FALSE)"
        --replace "BOOL SNOTOC::ReadIntoFileTable()"
                  "BOOL D3ModLooseRegister(BOOL)$<SEMICOLON> BOOL SNOTOC::ReadIntoFileTable()")
    # The prefetcher reads only from the archives, so a file found only in the folder would
    # stay "unloaded" and whatever waits on it (a scene on its lightmap) would wait forever.
    # Such a file is loaded from the folder when it is queued, and one that will not load is
    # reported as loaded. (Only reporting it loaded is not enough: some readers then take
    # the definition only if it is already in memory, as the lights take the weather's.)
    d3_patch_source("X/Client/Prefetch.cpp"
        --replace "    sQueueAndStartAsyncRead(ptSNOElement, ePriority)$<SEMICOLON>"
                  "    { BOOL D3ModSnoLoadLoose(int32, uint32)$<SEMICOLON> if (D3ModSnoLoadLoose(snoname.snoGroup, snoname.snoHandle)) return$<SEMICOLON> } sQueueAndStartAsyncRead(ptSNOElement, ePriority)$<SEMICOLON>"
        --replace "    return PREFETCH_UNLOADED$<SEMICOLON>"
                  "    { BOOL D3ModSnoIsLoose(int32, uint32)$<SEMICOLON> if (D3ModSnoIsLoose(ptSNOElement->tEntry.snoGroup, ptSNOElement->tEntry.uGuid)) return PREFETCH_LOADED$<SEMICOLON> BOOL D3ModSnoIsLooseReading(int32, uint32)$<SEMICOLON> if (D3ModSnoIsLooseReading(ptSNOElement->tEntry.snoGroup, ptSNOElement->tEntry.uGuid)) return PREFETCH_LOADING$<SEMICOLON> } return PREFETCH_UNLOADED$<SEMICOLON>"
        # A file of the folder is read on a thread of its own and loaded from here, a little
        # each frame, as the game's own files are (src/mods/loose_files.cpp, D3ModLooseUpdate).
        # While the game is waiting on its loads (a loading screen: BeginActiveWait, whose waits
        # call Update(FALSE) then sleep), more is loaded a call and nothing waits on the threads.
        --replace "    if (!HasPending())"
                  "    { void D3ModLooseUpdate(BOOL)$<SEMICOLON> D3ModLooseUpdate(fUpdateToCompletion ? 1 : ptPrefetchGlobals->nIsActiveWaitingCounter > 0 ? 2 : 0)$<SEMICOLON> } if (!HasPending())")
    # Cutscenes are opened by path, not by SNO; a copy in the folder (the PS4 pack's 1080p
    # films, tools/ps4) is opened instead of the archives'.
    d3_patch_source("X/Client/Cutscene.cpp"
        --replace "BOOL AsyncReader::Initialize(LPCSTR szFilePath)"
                  "extern \"C\" LPCSTR D3ModLooseFile(LPCSTR)$<SEMICOLON> BOOL AsyncReader::Initialize(LPCSTR szFilePath)"
        --replace "    if (FileIO::FileExists(szFilePath, 1))"
                  "    if (LPCSTR szLoose = D3ModLooseFile(szFilePath)) szFilePath = szLoose$<SEMICOLON> if (FileIO::FileExists(szFilePath, 1))")
    # The brawler in town (PVP_Dueling_NPC) sends heroes to PVP_Duel_Small through the
    # scripts' PlayerWarpToWorld; the mod may send them to one of the folder's arenas instead.
    d3_patch_source("X/Server/LuaScript/ScriptUtil.cpp"
        --replace "    uint32 uEntranceGUID = StartingLocationNameToGUID(szEntranceName)$<SEMICOLON>"
                  "    { LPCSTR D3ModDuelWorld(LPCSTR)$<SEMICOLON> LPCSTR szArena = D3ModDuelWorld(szWorldName)$<SEMICOLON> if (szArena != szWorldName) snoWorld = SNOFileLookupGUID(WORLD_SNO, szArena)$<SEMICOLON> } uint32 uEntranceGUID = StartingLocationNameToGUID(szEntranceName)$<SEMICOLON>")
    # A dueling world's entrance is picked at random from those with a portal destination
    # (respawning, those over 30 yards away). With none, the game reads past an empty list;
    # an arena with one start (1.0's PvP_Map2) gets there, so it answers "no entrance"
    # instead, which both callers handle (the hero stays put, or starts on the navmesh).
    d3_patch_source("X/Server/PVP.cpp"
        --replace "    // the original attributes SGameGlobalsGet to column 36 with RandRange_Internal: probably a macro src lacks"
                  "    if (nPossibleGUID == 0) return uEntranceGUID$<SEMICOLON>")
    # Definitions are kept in an array as long as the game's highest SNO number; one above
    # it (a file index.txt adds, numbered past the game's) is kept in a table of its own.
    # LockR looks there, and loads the file if it must; LockRFast, which the animation
    # trees are taken with (the game loads all of its own at the start), only looked in the
    # array and took the "bad data" tree instead, so a new monster with its own tree crashed
    # as it appeared. For such a number it takes LockR's way now. (The lock it adds is
    # never given back; the definition stays loaded, as the game's own trees do.)
    d3_patch_source_lines("X/Common/Definitions/Definitions.cpp"
        [=[        ptDefData = HandleError<false>(sno, FALSE, FALSE);]=]
        [=[        if ((uint32)sno >= sdwSNOInArray && sno != SNO_NONE && sno != INVALID_SNO)
            if (const void * lpLoaded = LockR(sno, TRUE))
                return lpLoaded;
        ptDefData = HandleError<false>(sno, FALSE, FALSE);]=])
    list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/loose_files.cpp")
endif()

# D3_MOD_MOUSE=1 (setting mouse) lets the mouse play alongside the controller
# (src/mods/mouse.cpp): it selects and presses menu entries and dialog buttons, and walks the
# hero toward the pointer. Each input update first hands the window's mouse events to the mod,
# after the Options page's "Mods: Keyboard and mouse" checks whether a key was chosen
# (src/mods/options_page.inc).
set(D3_MOD_MOUSE "" CACHE STRING "Mod: mouse input alongside the controller; 1 to turn on, empty for off")
d3_patch_source("X/Client/Input/InputNX64.cpp"
    --replace "    if ( sCSAIsActive() )"
              "    { void D3ModMouseUpdate()$<SEMICOLON> void D3ModOptionsKeysPoll()$<SEMICOLON> bool D3ModExiting()$<SEMICOLON> if (!D3ModExiting()) { D3ModOptionsKeysPoll()$<SEMICOLON> D3ModMouseUpdate()$<SEMICOLON> } } if ( sCSAIsActive() )")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/mouse.cpp")

# Mods that use the shared hooks (src/mods/hooks.cpp) add their name to this list.
set(D3_SHARED_HOOKS VENDOR CORRUPT THEME EVENTS WORLDBOSS PVP)
if(D3_MOD_LOOSE_FILES)
    list(APPEND D3_SHARED_HOOKS LOOSE)  # strings: the ported arenas' names
endif()

# D3_MOD_HIDEOUT=1 (setting hideout, at the next start) builds a place of the player's own with a
# town's services from the player's own data (src/mods/hideout.cpp). It is built in wherever the
# Loose Files mod is, whose hooks open the files it makes. A scene it copies shows the map
# picture of the scene it was made from, which the game finds by name, and needs the same files
# loaded (the game keeps a list for each of its own), or its ground is not drawn. The waypoint maps
# get a place for it. D3_MOD_HIDEOUT_HOME=1 (setting hideout_home) has town portals lead there.
set(D3_MOD_HIDEOUT "" CACHE STRING "Mod: a hideout with a town's services; 1 to turn on, empty for off")
set(D3_MOD_HIDEOUT_HOME "" CACHE STRING "Mod: town portals lead to the hideout; 1 to turn on, empty for off")
if(D3_MOD_LOOSE_FILES)
    list(APPEND D3_SHARED_HOOKS HIDEOUT)  # strings: the area's name
    d3_patch_source("X/Common/Definitions/SceneDefinition.cpp"
        --replace "    return CRefString(gszMinimapTexturePrefix) + SNOToString(SCENE_SNO, snoScene, FALSE)$<SEMICOLON>"
                  "    SNO D3ModHideoutSource(SNO)$<SEMICOLON> return CRefString(gszMinimapTexturePrefix) + SNOToString(SCENE_SNO, D3ModHideoutSource(snoScene), FALSE)$<SEMICOLON>")
    d3_patch_source("X/Client/Prefetch.cpp"
        --replace "    uint32 dwIndex = sno$<SEMICOLON>"
                  "    SNO D3ModHideoutSource(SNO)$<SEMICOLON> uint32 dwIndex = D3ModHideoutSource(sno)$<SEMICOLON>")
    d3_patch_source("X/Client/RActors/RActors.cpp"
        --replace "    return ActGetWaypointByLevelArea(snoLevelArea, FALSE)$<SEMICOLON>"
                  "    int32 D3ModHideoutWaypoint(SNO, int32)$<SEMICOLON> return D3ModHideoutWaypoint(snoLevelArea, ActGetWaypointByLevelArea(snoLevelArea, FALSE))$<SEMICOLON>")
    d3_patch_source("X/Common/Gizmo.cpp"
        --replace "            int32 nWaypointNumber = ActGetWaypointByLevelArea(snoLevelArea, 0)$<SEMICOLON>"
                  "            int32 D3ModHideoutWaypoint(SNO, int32)$<SEMICOLON> int32 nWaypointNumber = D3ModHideoutWaypoint(snoLevelArea, ActGetWaypointByLevelArea(snoLevelArea, 0))$<SEMICOLON>")
    # Its place on the waypoint maps is the last of each, and is open in the story once another
    # is (with none, the only way back would be a town portal). It is not in a hero's saved list.
    d3_patch_source_lines("X/Common/Act.cpp"
        [=[            }
        }
    }
}



const CachedWaypointArray & ActGetCachedWaypointArray()]=]
        [=[            }
        }
    }
    void D3ModHideoutWaypoints(CachedWaypointArray &);
    D3ModHideoutWaypoints(ptActGlobals->arWaypoints);
}



const CachedWaypointArray & ActGetCachedWaypointArray()]=])
    # Act VI, for the zones made for it: a page of the waypoint map (act 500 there, and only
    # there: to the rest of the game such a zone is in the act of its monsters) and a place
    # on the world map to open it from.
    d3_patch_source_lines("X/Common/Act.cpp"
        [=[            return tWaypoint.eSourceAct;]=]
        [=[        {
            Act D3ModZoneRealAct(SNO, Act);
            return D3ModZoneRealAct(snoLevelArea, tWaypoint.eSourceAct);
        }]=])
    d3_patch_source_lines("X/Client/CHero.cpp"
        [=[namespace UIWaypointMap { Act GetWaypointActForPlayer(const Player * ptPlayer); }]=]
        [=[Act D3ModZoneRealAct(SNO, Act);
SNO PlayerGetLastWaypointLevelArea(const Player *);
namespace UIWaypointMap { Act GetWaypointActForPlayer(const Player * ptPlayer); }]=])
    d3_patch_source_lines("X/Client/CHero.cpp"
        [=[        tConsoleData.set_last_played_adventure_mode_act(UIWaypointMap::GetWaypointActForPlayer(ptPlayer));]=]
        [=[        tConsoleData.set_last_played_adventure_mode_act(D3ModZoneRealAct(PlayerGetLastWaypointLevelArea(ptPlayer), UIWaypointMap::GetWaypointActForPlayer(ptPlayer)));]=])
    d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleWaypointMap.cpp"
        [=[static void sShowWorldMap();
]=]
        [=[static void sShowWorldMap();
Act D3ModZoneMapAct(SNO, Act);
]=])
    d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleWaypointMap.cpp"
        [=[        eResult = LevelAreaGetAct(snoLastWaypointLevelArea);
]=]
        [=[        eResult = D3ModZoneMapAct(snoLastWaypointLevelArea, LevelAreaGetAct(snoLastWaypointLevelArea));
]=])
    d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleWaypointMap.cpp"
        [=[        return "WaypointMap_ButtonAct5Up";
    }]=]
        [=[        return "WaypointMap_ButtonAct5Up";
    case 500:
        return "WaypointMap_ButtonTownUp";
    }]=])
    # What is in Act VI, where another act has its bounties.
    d3_patch_source_lines("X/Client/UserInterface/Interface/UIWaypointMapCommon.cpp"
        [=[CRefString UIWaypointMap::GetBountyTooltipTextForAct( Act eAct )
{


    CRefString usTip;
]=]
        [=[CRefString D3ModZoneList();
CRefString UIWaypointMap::GetBountyTooltipTextForAct( Act eAct )
{
    if ( (int32)eAct == 500 )
    {
        return D3ModZoneList();
    }

    CRefString usTip;
]=])
    d3_patch_source_lines("X/Common/GameCommonData.cpp"
        [=[int32 ActIndexFromActEnum( const Act eAct )
{]=]
        [=[int32 ActIndexFromActEnum( const Act eAct )
{
    if ( (int32)eAct == 500 )
    {
        return 5;
    }]=])
    d3_patch_source_lines("X/Client/UserInterface/Interface/UIWaypointMapCommon.cpp"
        [=[    tOverlayWindow.SetTextureFrame( CRefString().Format( szTextureBase, eAct / 100 + 1 ) );]=]
        [=[    tOverlayWindow.SetTextureFrame( CRefString().Format( szTextureBase, (int32)eAct == 500 ? 0 : eAct / 100 + 1 ) );  // Act VI's: the world's]=])
    d3_patch_source_lines("X/Client/UserInterface/Interface/UIWaypointMapCommon.cpp"
        [=[    CRefString sTitle;
    if ( GameIsOpenWorld() )
    {
        sTitle = StringListFetch( CRefString()]=]
        [=[    CRefString sTitle;
    if ( (int32)eAct == 500 )
    {
        sTitle = "Act VI";
    }
    else if ( GameIsOpenWorld() )
    {
        sTitle = StringListFetch( CRefString()]=])
    d3_patch_source_lines("X/Client/UserInterface/Interface/UIWaypointMapCommon.cpp"
        [=[void UIWaypointMap::SetupWorldControls(
    Player * ptPlayerViewing)
{]=]
        [=[int D3ModZoneMapActs();

// The world map's place for Act VI, which is made when it is first wanted.
static void sD3ModActSix()
{
    const UIID idSix = UIIDCreateFromParent( UIWND_WAYPOINTMAP_WORLDMAP, ".Act6Open" );
    const bool bWanted = D3ModZoneMapActs() > 5;
    if ( !bWanted )
    {
        if ( UI_TestID( idSix ) )
        {
            UI_DeleteControl( idSix, TRUE );
        }
        return;
    }
    if ( UI_TestID( idSix ) )
    {
        return;
    }
    UIControlSourceKey tSource( SNOName( UI_SNO, "ConsoleWaypointMap_Act" ).snoHandle, "WaypointMap_Act_main" );
    UIWindow * ptSix = (UIWindow *)UI_CreateControlFromTemplate( tSource, DynamicControlCreationParams( "Act6Open", UIWND_WAYPOINTMAP_WORLDMAP ), NULL );
    if ( !ptSix )
    {
        return;
    }
    Vector2D vecTL, vecDim;
    UI_GetWindowFromID( UIIDCreateFromParent( UIWND_WAYPOINTMAP_WORLDMAP, ".Act1Open" ) ).GetRelativePosition( vecTL, vecDim );
    vecTL.x = 470;
    vecTL.y = 440;
    ptSix->SetRelativePosition( vecTL, vecDim );
    // An act's picture has its number, so this has a town's: in a button of its own, as it is
    // wider, with its ribbon where the others' is.
    UIButton & tName = UI_GetButtonFromID( UIIDCreateFromParent( ptSix->GetID(), ".LayoutRoot.Name" ) );
    tName.SetText( "Act VI", FALSE );
    tName.SetAllTextureFrames( ImageTextureFrame() );
    UIButton & tTown = UI_GetButtonFromID( UIIDCreateFromParent( ptSix->GetID(), ".LayoutRoot.Town" ) );
    tTown.SetText( "", FALSE );
    tTown.SetTextureFrame( BS_NORMAL, "UI:Console_WaypointMap_ButtonTownUp" );
    tTown.SetTextureFrame( BS_MOUSEOVER, "UI:Console_WaypointMap_ButtonTownDown" );
    tTown.GetRelativePosition( vecTL, vecDim );
    vecTL.x -= vecDim.x * 0.3f;
    vecTL.y += vecDim.y * 0.35f;
    vecDim.x *= 1.6f;
    vecDim.y *= 1.04f;
    tTown.SetRelativePosition( vecTL, vecDim );
    tTown.SetActive( TRUE );
}

void UIWaypointMap::SetupWorldControls(
    Player * ptPlayerViewing)
{
    sD3ModActSix();]=])
    foreach(_window "CRefString().Format( \".Act%dOpen\", i + 1 )" "CRefString().Format( \"Act%dOpen\", i + 1 )")
        d3_patch_source_lines("X/Client/UserInterface/Interface/UIWaypointMapCommon.cpp"
            "    for ( int32 i = 0; i < 5; i++ )
    {
        Act eAct = ActEnumFromActIndex( i );
        CRefString sActWindow = ${_window};"
            "    for ( int32 i = 0; i < D3ModZoneMapActs(); i++ )
    {
        Act eAct = i == 5 ? (Act)500 : ActEnumFromActIndex( i );
        CRefString sActWindow = ${_window};")
    endforeach()
    d3_patch_source_lines("X/Client/UserInterface/Interface/UIWaypointMapCommon.cpp"
        [=[    tBountyRewardWindow.SetActive( GameIsOpenWorld() );

    if ( GameIsOpenWorld() )]=]
        [=[    tBountyRewardWindow.SetActive( GameIsOpenWorld() && (int32)eAct != 500 );

    if ( GameIsOpenWorld() && (int32)eAct != 500 )]=])
    d3_patch_source_lines("X/Client/UserInterface/Interface/UIWaypointMapCommon.cpp"
        [=[void UIWaypointMap::UpdateBountyOverlay( Player * ptPlayerViewing, Act eAct, BOOL bHighlightBountyRewards )
{]=]
        [=[void UIWaypointMap::UpdateBountyOverlay( Player * ptPlayerViewing, Act eAct, BOOL bHighlightBountyRewards )
{
    if ( (int32)eAct == 500 )
    {
        return;
    }]=])
    d3_patch_source_lines("X/Common/Player.cpp"
        [=[        return (tPlayer.tHeroStateData.tSavedData.m_ActivatedWaypoints >> nWaypointNumber) & 1;]=]
        [=[        bool D3ModHideoutIsWaypoint(int32);
        if (D3ModHideoutIsWaypoint(nWaypointNumber))
        {
            return TRUE;
        }
        return (tPlayer.tHeroStateData.tSavedData.m_ActivatedWaypoints >> nWaypointNumber) & 1;]=])
    d3_patch_source_lines("X/Server/SGame.cpp"
        [=[    return (dwActivatedWaypoints >> nWaypoint) & 1;]=]
        [=[    bool D3ModHideoutIsWaypoint(int32);
    if (D3ModHideoutIsWaypoint(nWaypoint))
        return TRUE;
    return (dwActivatedWaypoints >> nWaypoint) & 1;]=])
    d3_patch_source_lines("X/Server/SGizmo.cpp"
        [=[    return nWaypointNumber != -1;]=]
        [=[    bool D3ModHideoutIsWaypoint(int32);
    return nWaypointNumber != -1 && !D3ModHideoutIsWaypoint(nWaypointNumber);]=])
    d3_patch_source_lines("X/Server/SWorld.cpp"
        [=[    const WaypointInfo & tInfo = tWaypoints[nWaypointNumber].tInfo;]=]
        [=[    const WaypointInfo & tInfo = tWaypoints[nWaypointNumber].tInfo;
    bool D3ModHideoutIsWaypoint(int32);
    bool D3ModHideoutGoWaypoint(ACDID, int32);
    if (D3ModHideoutIsWaypoint(nWaypointNumber))
        return D3ModHideoutGoWaypoint(idACDPlayer, nWaypointNumber);]=])
    # A zone of the player's: how many monsters it has, and no chest on top of the things in it.
    d3_patch_source_lines("X/Server/Marker/SMarker.cpp"
        [=[    POS posSpawnGroupIndexes = tLevelArea.listSpawnGroupIndexes.GetHeadPosition();]=]
        [=[    float D3ModZoneDensity(SNO);
    flSpawnDensityMult *= D3ModZoneDensity(LevelAreaGetSNO(idLevelArea));
    POS posSpawnGroupIndexes = tLevelArea.listSpawnGroupIndexes.GetHeadPosition();]=])
    d3_patch_source_lines("X/Server/Marker/SMarker.cpp"
        [=[    uint32 dwActorAddFlags = 0x10;]=]
        [=[    float D3ModZoneDensity(SNO);
    if (D3ModZoneDensity(tInstance.snoLevelAreaOrig) <= 0)
        return TRUE;
    uint32 dwActorAddFlags = 0x10;]=])
    # A zone's "monster" lines: some of its ordinary groups are another monster.
    d3_patch_source_lines("X/Server/Marker/SMarker.cpp"
        [=[    tActorAdd.snoActor = tActorAdd.tSNOName.snoHandle;]=]
        [=[    void D3ModZoneSpawn(SNO, int32, SNOName &);
    if (bSuccess)
        D3ModZoneSpawn(LevelAreaGetSNO(idLevelArea), tItem.eMonsterRarity, tActorAdd.tSNOName);
    tActorAdd.snoActor = tActorAdd.tSNOName.snoHandle;]=])
    d3_patch_source_lines("X/Common/Marker/Marker.cpp"
        [=[        SNOName snoname(sMarker.GetSNOGroup(), sMarker.GetSNOHandle());]=]
        [=[        SNOName snoname(sMarker.GetSNOGroup(), sMarker.GetSNOHandle());
        bool D3ModZoneSkips(SWorldID, SSceneID, SNO, int32, const SNOName &);
        if (D3ModZoneSkips(idSWorld, idSScene, snoMarkerSet, nMarkerIndex, snoname))
            continue;]=])
    d3_patch_source_lines("X/Common/DRLGEncounters.cpp"
        [=[                tGizmoPlace.snoLevelArea = snoLevelArea;]=]
        [=[                tGizmoPlace.snoLevelArea = snoLevelArea;
                bool D3ModZoneKeepsClear(SNO, SSceneID, float, float);
                if (D3ModZoneKeepsClear(snoLevelArea, tGizmoPlace.idSScene, tGizmoPlace.transform.wp.x, tGizmoPlace.transform.wp.y))
                    continue;]=])
    d3_patch_source_lines("X/Server/Powers/SpellEffect.cpp"
        [=[    if (snoHub == SNO_NONE)]=]
        [=[    SNO D3ModHideoutHome(SNO, const ActorCommonData &);
    snoHub = D3ModHideoutHome(snoHub, *ptACDOwner);
    if (snoHub == SNO_NONE)]=])
    # In a game with others it is the host's: each copy of the game makes its own from its own
    # layout, so a guest's does not have the rooms. The game's own check covers banners and portals.
    d3_patch_source_lines("X/Server/SWorld.cpp"
        [=[    const uint64 idPlayer = tPlayer.tAccount.tHandle.m_id;]=]
        [=[    bool D3ModHideoutClosedTo(SWorldID, const Player &);
    if (D3ModHideoutClosedTo(idSWorld, tPlayer))
        return FALSE;
    const uint64 idPlayer = tPlayer.tAccount.tHandle.m_id;]=])
    d3_patch_source_lines("X/Server/Actors/Actors.cpp"
        [=[    SWorldID idSWorldPrev = tACD.GetSWorldID();]=]
        [=[    SWorldID idSWorldPrev = tACD.GetSWorldID();
    bool D3ModHideoutClosedTo(SWorldID, const Player &);
    const Player * ptPlayerGoing = ACDIsPlayer(ptActor->idACD) ? PlayerGetByACD(ptActor->idACD) : NULL;
    if (ptPlayerGoing && D3ModHideoutClosedTo(tPlace.idSWorld, *ptPlayerGoing))
        return;]=])
    # The machine in the middle of the hideout opens the builder.
    d3_patch_source_lines("X/Server/SGizmo.cpp"
        [=[    ACDID idACDOperator = ptACDOperator ? ptACDOperator->id : ACDID_INVALID;]=]
        [=[    ACDID idACDOperator = ptACDOperator ? ptACDOperator->id : ACDID_INVALID;
    bool D3ModHideoutOperate(ActorCommonData &, ActorCommonData *);
    if (D3ModHideoutOperate(tACDGizmo, ptACDOperator))
    {
        return;
    }]=])
    # A zone's door to the town is labelled with the town of the zone's act.
    d3_patch_source_lines("X/Common/PortalCommon.cpp"
        [=[    SigmaMemoryCopy(tACD.ptResolvedDest, &tDest, sizeof(ResolvedPortalDestination));]=]
        [=[    SigmaMemoryCopy(tACD.ptResolvedDest, &tDest, sizeof(ResolvedPortalDestination));
    void D3ModZoneDoor(const ActorCommonData &, ResolvedPortalDestination &);
    D3ModZoneDoor(tACD, *tACD.ptResolvedDest);]=])
    # Tyrael in a town takes that act's bounties; the hideout's takes every act's.
    d3_patch_source_lines("X/Server/SNPC.cpp"
        [=[    Actor * ptActor = ActorTryToGet((ActorID)tACDNPC.idOwner);
    if (ptActor && ptActor->snoConvList != SNO_NONE)]=]
        [=[    SNO D3ModHideoutTurnIn(const ActorCommonData &, int32);
    for (int32 nAct = 1; nAct <= 4; nAct++)
    {
        const SNO snoTurnIn = D3ModHideoutTurnIn(tACDNPC, nAct);
        if (snoTurnIn != SNO_NONE)
            tConvArray.push_back(snoTurnIn);
    }
    Actor * ptActor = ActorTryToGet((ActorID)tACDNPC.idOwner);
    if (ptActor && ptActor->snoConvList != SNO_NONE)]=])
    # A scene the builder takes away is not to come back for something that still stands on it:
    # the clients would be told of it, and then told that a scene that is gone is gone.
    d3_patch_source_lines("X/Common/SceneCommon.cpp"
        [=[        SceneCommonDataActivate(ptSCDParent->idSScene);
    }

    if (ptSCD->dwSceneFlags & (1 << SCENE_ACTIVATED))
]=]
        [=[        SceneCommonDataActivate(ptSCDParent->idSScene);
    }

    if (ptSCD->dwSceneFlags & ((1 << SCENE_ACTIVATED) | (1 << SCENE_FLAGGED_FOR_DELETE)))
]=])
    # No lightning in the hideout: the sky it borrows flashes red.
    d3_patch_source_lines("X/Client/Weather.cpp"
        [=[static void sHandleLightning(]=]
        [=[bool D3ModHideoutCalm();
static void sHandleLightning(]=])
    d3_patch_source_lines("X/Client/Weather.cpp"
        [=[    if (pdefWeather->snoLightning != SNO_NONE) {]=]
        [=[    if (pdefWeather->snoLightning != SNO_NONE && !D3ModHideoutCalm()) {]=])
    # The builder (src/mods/hideout_builder.cpp) needs room around the layout, and is drawn with
    # the game's own debug views.
    d3_patch_source("X/Common/DRLGWorld.cpp"
        --replace "    nWorldSizeInFeetY = pointWorldMax.y - pointWorldMin.y$<SEMICOLON>"
                  "    nWorldSizeInFeetY = pointWorldMax.y - pointWorldMin.y$<SEMICOLON> { void D3ModHideoutSize(SNO, int32 &, int32 &)$<SEMICOLON> D3ModHideoutSize(snoWorld, nWorldSizeInFeetX, nWorldSizeInFeetY)$<SEMICOLON> }"
        --replace "            pointWorldOrigin.y = pointSceneOrigin.y$<SEMICOLON>@D3_PATCH_NEWLINE@    }"
                  "            pointWorldOrigin.y = pointSceneOrigin.y$<SEMICOLON>@D3_PATCH_NEWLINE@    } void D3ModHideoutOrigin(SNO, int32 &, int32 &)$<SEMICOLON> D3ModHideoutOrigin(snoWorld, pointWorldOrigin.x, pointWorldOrigin.y)$<SEMICOLON>")
    d3_patch_source("X/Client/CGame.cpp"
        --replace "    Console::UpdateTargetDebugging()$<SEMICOLON>"
                  "    Console::UpdateTargetDebugging()$<SEMICOLON> { void D3ModHideoutBuilderDraw()$<SEMICOLON> D3ModHideoutBuilderDraw()$<SEMICOLON> }")
    list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/hideout.cpp" "${PROJECT_SOURCE_DIR}/src/mods/hideout_builder.cpp")
endif()

# D3_MOD_VENDOR=1 (setting vendor, at the next start) puts Deckard Cain back in New Tristram
# as a vendor of custom legendary gems, each with an extra power that fires every so many
# kills (src/mods/vendor.cpp). Heroes holding those gems need the mod on to load.
set(D3_MOD_VENDOR "" CACHE STRING "Mod: Deckard Cain sells custom gems in New Tristram; 1 to turn on, empty for off")
d3_patch_source("X/Common/NPC.cpp"
    --replace "    return ActorDefinitionGetTagMapValueInt(TAG_ACTOR_NPC_TRADE, tACD.snoActor)$<SEMICOLON>"
              "    { BOOL D3ModVendorIsVendor(const ActorCommonData &)$<SEMICOLON> if (D3ModVendorIsVendor(tACD)) return TRUE$<SEMICOLON> } return ActorDefinitionGetTagMapValueInt(TAG_ACTOR_NPC_TRADE, tACD.snoActor)$<SEMICOLON>")
d3_patch_source("X/Server/LuaScript/ScriptEvent.cpp"
    --replace "    ScriptEventDispatchEvent(EVENT_ACTOR_KILLED, &tEventDefParams, NULL, NULL, 0.0f, ACDID_INVALID)$<SEMICOLON>"
              "    { void D3ModVendorOnKill(ACDID, ACDID)$<SEMICOLON> D3ModVendorOnKill(idACDActor, ACDGetControllingActor(idACDKiller))$<SEMICOLON> } ScriptEventDispatchEvent(EVENT_ACTOR_KILLED, &tEventDefParams, NULL, NULL, 0.0f, ACDID_INVALID)$<SEMICOLON>")
d3_patch_source("X/Common/ActorInventory.cpp"
    --replace "    if (bNPC && bMerchant)"
              "    BOOL D3ModVendorIsMerchantActor(const ActorCommonData &)$<SEMICOLON> if ((bNPC && bMerchant) || D3ModVendorIsMerchantActor(tACD))")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/vendor.cpp")
# 2.7.7's jewel upgrade takes the item's owner as well; 2.6.2's does not.
file(READ "${_src}/X/Server/SItems.cpp" _sitems)
string(FIND "${_sitems}" "SItemUpgradeJewel(ActorCommonData & tACDItem, int32 nUpgradeRanks, ActorCommonData & tACDOwner)" _owner)
if(_owner GREATER -1)
    set_source_files_properties("${PROJECT_SOURCE_DIR}/src/mods/vendor.cpp" PROPERTIES COMPILE_DEFINITIONS D3_VENDOR_UPGRADE_HAS_OWNER=1)
endif()

# D3_MOD_EXCLUSIVES=1 (setting exclusives) turns on the two PlayStation-only Reaper of Souls
# extras the Switch data still holds (src/mods/exclusives.cpp): the Last of Us rift population
# joins the Nephalem Rift roll, and Guise of the Colossi is unlocked for transmog.
set(D3_MOD_EXCLUSIVES "" CACHE STRING "Mod: PlayStation exclusives (the Last of Us rift, Guise of the Colossi); 1 to turn on, empty for off")
d3_patch_source("X/Server/Definitions/DungeonFinderDefinition.cpp"
    --replace "    BOOL bExcludePlaystationPopulations = TRUE$<SEMICOLON>"
              "    BOOL bExcludePlaystationPopulations = d3_mod_on(\"exclusives\") ? FALSE : TRUE$<SEMICOLON>"
    --replace "if (tWeightedPopulation.bPlaystationOnly != FALSE || tWeightedPopulation.bExcludeFromTieredRift != FALSE)"
              "if ((tWeightedPopulation.bPlaystationOnly != FALSE && !d3_mod_on(\"exclusives\")) || tWeightedPopulation.bExcludeFromTieredRift != FALSE)")
d3_patch_source("X/Server/SHero.cpp"
    --replace "        ConsoleUpdateBonusItems(tPlayer, tACD, uConsoleLicenses)$<SEMICOLON>"
              "        ConsoleUpdateBonusItems(tPlayer, tACD, uConsoleLicenses)$<SEMICOLON> { void D3ModExclusivesOnJoin(Player &)$<SEMICOLON> D3ModExclusivesOnJoin(tPlayer)$<SEMICOLON> void D3ModEditionCosmeticsOnJoin(Player &)$<SEMICOLON> D3ModEditionCosmeticsOnJoin(tPlayer)$<SEMICOLON> }")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/exclusives.cpp")

# D3_MOD_EDITION_COSMETICS=1 (setting edition_cosmetics) learns the wings, pets and portrait
# frames the other console editions kept for themselves, when a hero joins a game (the call is in
# the SHero.cpp patch above; src/mods/edition_cosmetics.cpp).
set(D3_MOD_EDITION_COSMETICS "" CACHE STRING "Mod: other editions' wings, pets and portrait frames; 1 to turn on, empty for off")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/edition_cosmetics.cpp")

# Unlocks (always built; issue #100, src/mods/unlocks.cpp), switched in the game:
#   all_cosmetics  every wing, pet, portrait frame and pennant in the data is learned;
#   all_transmog   every appearance the transmog list can hold is unlocked;
#   stash_tabs     5: the console stash's five tabs without buying them; 13: thirteen tabs
#                  (910 slots, the stash's whole grid, as on PC);
#   glory          Nephalem Glory stays on: started when missing, refreshed before it runs out.
# The first three happen when a hero joins a game, and at once when turned on in one; the call is
# in the SHero.cpp patch above, the update in D3ModCheatsUpdate (src/mods/cheats.cpp).
d3_patch_source("X/Server/SHero.cpp"
    --replace "D3ModEditionCosmeticsOnJoin(tPlayer)$<SEMICOLON> }"
              "D3ModEditionCosmeticsOnJoin(tPlayer)$<SEMICOLON> void D3ModUnlocksOnJoin(Player &)$<SEMICOLON> D3ModUnlocksOnJoin(tPlayer)$<SEMICOLON> }")
d3_patch_source_lines("X/Common/ActorInventory.cpp" [=[int32 ACDInventoryGetNumUnlockedStashTabs(ActorCommonData & tACDPlayer)
{
    return MAX_STASH_TABS_CONSOLE;]=] [=[int32 ACDInventoryGetNumUnlockedStashTabs(ActorCommonData & tACDPlayer)
{
    if (d3_mod_int("stash_tabs", 0) > MAX_STASH_TABS_CONSOLE) return MAX_STASH_TABS;
    return MAX_STASH_TABS_CONSOLE;]=])
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/unlocks.cpp")

# All followers at once (always built; setting all_followers, issue #107; src/mods/followers.cpp).
# The game keeps one follower out and finds it as the first in the hero's pets
# (PlayerGetHireling). With the setting on, the other followers the hero has met come out
# beside it (D3ModFollowersUpdate, from D3ModCheatsUpdate; D3ModFollowersSpawn is appended to
# SHireling.cpp). The places where every follower counts go through all of them
# (D3ModFollowersList, which is the game's one follower with the setting off): levelling up,
# saving their gear and skills, gear and skill changes, being dismissed (the follower screen's
# Dismiss sends them all away), revived with the hero, sent off for a Greater Rift or a world
# going away, and the town follower standing aside. PlayerGetHireling answers with
# D3ModFollowersPick: on the server the hero's chosen follower, on the client the one the
# follower screen shows; its triggers switch between them.
d3_patch_source_lines("X/Common/Player.cpp"
    [=[    return PlayerGetFirstPet(idACDPlayer, PETTYPE_HIRELING, nPos);]=]
    [=[    const ACDID idD3First = PlayerGetFirstPet(idACDPlayer, PETTYPE_HIRELING, nPos);
    return idD3First == ACDID_INVALID ? idD3First : (ACDID)D3ModFollowersPick((int)idACDPlayer, (int)idD3First);]=])
d3_patch_source_lines("X/Server/Experience.cpp"
    [=[            ACDID idACDHireling = PlayerGetHireling(tACD.id);
            ActorCommonData * ptACDHireling = ACDTryToGet(idACDHireling);
            if (ptACDHireling)
            {
                SHirelingLevelUp(*ptACDHireling, nLevel);
                if (fUpdateClient)
                {
                    sPlayerLevelUpPower(ptACDHireling->id, GlobalSNOGet(GLOBALSNO_POWERS_LEVELUP));
                }
            }]=]
    [=[            int arnD3Followers[8];
            const int nD3Followers = D3ModFollowersList((int)(tACD.id), arnD3Followers, 8);
            for (int iD3Follower = 0; iD3Follower < nD3Followers; iD3Follower++)
            {
            ACDID idACDHireling = (ACDID)arnD3Followers[iD3Follower];
            ActorCommonData * ptACDHireling = ACDTryToGet(idACDHireling);
            if (ptACDHireling)
            {
                SHirelingLevelUp(*ptACDHireling, nLevel);
                if (fUpdateClient)
                {
                    sPlayerLevelUpPower(ptACDHireling->id, GlobalSNOGet(GLOBALSNO_POWERS_LEVELUP));
                }
            }
            }]=])
d3_patch_source_lines("X/Server/SHireling.cpp"
    [=[    ACDID idACDHireling = PlayerGetHireling(tPlayer.idPlayerACD);
    if (idACDHireling != ACDID_INVALID)
    {
        ActorCommonData & tACDHireling = ACDGet(idACDHireling);
        HirelingClass eClass = HirelingGetClass(tACDHireling);


        sGetInfoFromACD(tPlayer.tHirelingStable.tHireling[eClass].tInfo, tACDHireling);
    }]=]
    [=[    int arnD3Followers[8];
    const int nD3Followers = D3ModFollowersList((int)(tPlayer.idPlayerACD), arnD3Followers, 8);
    for (int iD3Follower = 0; iD3Follower < nD3Followers; iD3Follower++)
    {
    ACDID idACDHireling = (ACDID)arnD3Followers[iD3Follower];
    if (idACDHireling != ACDID_INVALID)
    {
        ActorCommonData & tACDHireling = ACDGet(idACDHireling);
        HirelingClass eClass = HirelingGetClass(tACDHireling);


        sGetInfoFromACD(tPlayer.tHirelingStable.tHireling[eClass].tInfo, tACDHireling);
    }
    }]=])
d3_patch_source_lines("X/Server/SHireling.cpp"
    [=[        ACDID idACDHireling = PlayerGetHireling(ptPlayer->idPlayerACD);
        ActorCommonData * ptACDHireling = ACDTryToGet(idACDHireling);

        if (ptACDHireling && ptACDHireling->IsAlive())
        {
            if (eHirelingClass != HC_NONE && HirelingGetClass(*ptACDHireling) != eHirelingClass)
                continue;

            const WorldLocation & tWorldLocHireling = ptACDHireling->GetWorldLocation();
            if (tWorldLocOrigin.idSWorld == tWorldLocHireling.idSWorld)
            {

                if (ACDGetDistanceSquared(tACDOrigin, *ptACDHireling, FALSE) < flRangeSq)
                {

                    idValidHirelings[nCount++] = ptACDHireling->id;
                }
            }
        }]=]
    [=[        int arnD3Followers[8];
        const int nD3Followers = D3ModFollowersList((int)(ptPlayer->idPlayerACD), arnD3Followers, 8);
        for (int iD3Follower = 0; iD3Follower < nD3Followers; iD3Follower++)
        {
        ACDID idACDHireling = (ACDID)arnD3Followers[iD3Follower];
        ActorCommonData * ptACDHireling = ACDTryToGet(idACDHireling);

        if (ptACDHireling && ptACDHireling->IsAlive())
        {
            if (eHirelingClass != HC_NONE && HirelingGetClass(*ptACDHireling) != eHirelingClass)
                continue;

            const WorldLocation & tWorldLocHireling = ptACDHireling->GetWorldLocation();
            if (tWorldLocOrigin.idSWorld == tWorldLocHireling.idSWorld)
            {

                if (ACDGetDistanceSquared(tACDOrigin, *ptACDHireling, FALSE) < flRangeSq)
                {

                    idValidHirelings[nCount++] = ptACDHireling->id;
                }
            }
        }
        }]=])
d3_patch_source_lines("X/Server/SHireling.cpp"
    [=[                    idValidHirelings[nCount++] = ptACDHireling->id;]=]
    [=[                    if (nCount < 4) idValidHirelings[nCount++] = ptACDHireling->id;]=])
d3_patch_source_lines("X/Server/SHireling.cpp"
    [=[    if (eClass == eHirelingClass)
        return idACDCurrentHireling;]=]
    [=[    if (eClass == eHirelingClass)
        return idACDCurrentHireling;
    if (eType == HT_NORMAL)
    {
        int arnD3Followers[8];
        const int nD3Followers = D3ModFollowersList((int)tACDPlayer.id, arnD3Followers, 8);
        for (int iD3Follower = 0; iD3Follower < nD3Followers; iD3Follower++)
        {
            ActorCommonData * ptD3Follower = ACDTryToGet((ACDID)arnD3Followers[iD3Follower]);
            if (ptD3Follower && HirelingGetClass(*ptD3Follower) == eHirelingClass)
            {
                SHirelingSetActive(tACDPlayer.id, eHirelingClass, TRUE);
                return ptD3Follower->id;
            }
        }
    }]=])
d3_patch_source_lines("X/Common/Hireling.cpp"
    [=[    ACDID idACDHireling = PlayerGetHireling(tPlayer.idPlayerACD);
    if (idACDHireling != ACDID_INVALID)
    {
        if (bMoveToStable)
        {
            sHirelingCheatItemsForHireling(idACDHireling, tPlayer);
        }
        else
        {
            sHirelingUnCheatItemsForHireling(idACDHireling, tPlayer);
        }
    }]=]
    [=[    int arnD3Followers[8];
    const int nD3Followers = D3ModFollowersList((int)(tPlayer.idPlayerACD), arnD3Followers, 8);
    for (int iD3Follower = 0; iD3Follower < nD3Followers; iD3Follower++)
    {
    ACDID idACDHireling = (ACDID)arnD3Followers[iD3Follower];
    if (idACDHireling != ACDID_INVALID)
    {
        if (bMoveToStable)
        {
            sHirelingCheatItemsForHireling(idACDHireling, tPlayer);
        }
        else
        {
            sHirelingUnCheatItemsForHireling(idACDHireling, tPlayer);
        }
    }
    }]=])
d3_patch_source_lines("X/Server/SNPC.cpp"
    [=[    ACDID idACDHireling = PlayerGetHireling(tACDPlayer.id);
    if (idACDHireling != ACDID_INVALID)
    {
        ActorCommonData & tACDHireling = ACDGet(idACDHireling);
        NPCHandleDismissal(tACDHireling, bPlayerDismissed, bDisplayChatMessage);
    }]=]
    [=[    int arnD3Followers[8];
    const int nD3Followers = D3ModFollowersList((int)(tACDPlayer.id), arnD3Followers, 8);
    for (int iD3Follower = 0; iD3Follower < nD3Followers; iD3Follower++)
    {
    ACDID idACDHireling = (ACDID)arnD3Followers[iD3Follower];
    if (idACDHireling != ACDID_INVALID)
    {
        ActorCommonData & tACDHireling = ACDGet(idACDHireling);
        NPCHandleDismissal(tACDHireling, bPlayerDismissed, bDisplayChatMessage);
    }
    }]=])
d3_patch_source_lines("X/Server/SNPC.cpp"
    [=[            ACDID idACDCurrentHireling = PlayerGetHireling(ptPlayer->idPlayerACD);
            ActorCommonData * ptACDCurrentHireling = ACDTryToGet(idACDCurrentHireling);
            if (ptACDCurrentHireling)
            {
                HirelingClass eClass = HirelingGetClass(*ptACDCurrentHireling); if (eClass == eHirelingClass) return TRUE;
            }]=]
    [=[            int arnD3Followers[8];
            const int nD3Followers = D3ModFollowersList((int)ptPlayer->idPlayerACD, arnD3Followers, 8);
            for (int iD3Follower = 0; iD3Follower < nD3Followers; iD3Follower++)
            {
            ActorCommonData * ptACDCurrentHireling = ACDTryToGet((ACDID)arnD3Followers[iD3Follower]);
            if (ptACDCurrentHireling)
            {
                HirelingClass eClass = HirelingGetClass(*ptACDCurrentHireling); if (eClass == eHirelingClass) return TRUE;
            }
            }]=])
d3_patch_source_lines("X/Server/SNPC.cpp"
    [=[                PowerStart(tACDPet.id, GlobalSNOGet(GLOBALSNO_POWERS_HIRELING_DISMISS), tTarget);]=]
    [=[                PowerStart(tACDPet.id, GlobalSNOGet(GLOBALSNO_POWERS_HIRELING_DISMISS), tTarget);
                {
                    // All followers at once: the others leave with it.
                    int arnD3Followers[8];
                    const int nD3Followers = D3ModFollowersList((int)tACDPlayer.id, arnD3Followers, 8);
                    for (int iD3Follower = 0; iD3Follower < nD3Followers; iD3Follower++)
                    {
                        const ACDID idD3Follower = (ACDID)arnD3Followers[iD3Follower];
                        if (idD3Follower != tACDPet.id && ACDTryToGet(idD3Follower))
                        {
                            Target tD3Target;
                            tD3Target.InitializeFromACD(idD3Follower, FALSE, FALSE);
                            PowerStart(idD3Follower, GlobalSNOGet(GLOBALSNO_POWERS_HIRELING_DISMISS), tD3Target);
                        }
                    }
                }]=])
d3_patch_source_lines("X/Server/System/SNephalemRift.cpp"
    [=[            ACDID idACDHireling = PlayerGetHireling(ptPlayer->idPlayerACD);
            if (idACDHireling != ACDID_INVALID)
            {
                ActorCommonData & tACDHireling = ACDGet(idACDHireling);
                if (ACDIsHireling(tACDHireling))
                {
                    NPCHandleDismissal(tACDHireling, FALSE, TRUE);
                }
            }]=]
    [=[            int arnD3Followers[8];
            const int nD3Followers = D3ModFollowersList((int)(ptPlayer->idPlayerACD), arnD3Followers, 8);
            for (int iD3Follower = 0; iD3Follower < nD3Followers; iD3Follower++)
            {
            ACDID idACDHireling = (ACDID)arnD3Followers[iD3Follower];
            if (idACDHireling != ACDID_INVALID)
            {
                ActorCommonData & tACDHireling = ACDGet(idACDHireling);
                if (ACDIsHireling(tACDHireling))
                {
                    NPCHandleDismissal(tACDHireling, FALSE, TRUE);
                }
            }
            }]=])
d3_patch_source_lines("X/Server/SWorld.cpp"
    [=[        ACDID idACDHireling = PlayerGetHireling(ptPlayer->idPlayerACD);
        if (idACDHireling != ACDID_INVALID)
        {
            ActorCommonData & tACDHireling = ACDGet(idACDHireling);
            if (ACDIsHireling(tACDHireling))
            {
                if (tACDHireling.GetPlace().idSWorld == idSWorld)
                {
                    NPCHandleDismissal(tACDHireling, FALSE, TRUE);
                }
                else
                {
                    ACDID idACDHeadStone = GetLastHeadstoneACD(tACDHireling);
                    ActorCommonData * ptACDHeadStone = ACDTryToGet(idACDHeadStone);
                    if (ptACDHeadStone && ptACDHeadStone->GetPlace().idSWorld == idSWorld)
                        DeleteLastHeadstone(tACDHireling);
                }
            }
        }]=]
    [=[        int arnD3Followers[8];
        const int nD3Followers = D3ModFollowersList((int)(ptPlayer->idPlayerACD), arnD3Followers, 8);
        for (int iD3Follower = 0; iD3Follower < nD3Followers; iD3Follower++)
        {
        ACDID idACDHireling = (ACDID)arnD3Followers[iD3Follower];
        if (idACDHireling != ACDID_INVALID)
        {
            ActorCommonData & tACDHireling = ACDGet(idACDHireling);
            if (ACDIsHireling(tACDHireling))
            {
                if (tACDHireling.GetPlace().idSWorld == idSWorld)
                {
                    NPCHandleDismissal(tACDHireling, FALSE, TRUE);
                }
                else
                {
                    ACDID idACDHeadStone = GetLastHeadstoneACD(tACDHireling);
                    ActorCommonData * ptACDHeadStone = ACDTryToGet(idACDHeadStone);
                    if (ptACDHeadStone && ptACDHeadStone->GetPlace().idSWorld == idSWorld)
                        DeleteLastHeadstone(tACDHireling);
                }
            }
        }
        }]=])
d3_patch_source_lines("X/Server/AI/BrainComponents.cpp"
    [=[    ACDID idACDHireling = PlayerGetHireling(idACD);
    if (idACDHireling != ACDID_INVALID)
    {
        ActorCommonData & tACDHireling = ACDGet(idACDHireling);
        if (!tACDHireling.IsAlive())
            BrainAPIDoResurrect((ActorID)tACDHireling.idOwner, FALSE);
    }]=]
    [=[    int arnD3Followers[8];
    const int nD3Followers = D3ModFollowersList((int)(idACD), arnD3Followers, 8);
    for (int iD3Follower = 0; iD3Follower < nD3Followers; iD3Follower++)
    {
    ACDID idACDHireling = (ACDID)arnD3Followers[iD3Follower];
    if (idACDHireling != ACDID_INVALID)
    {
        ActorCommonData & tACDHireling = ACDGet(idACDHireling);
        if (!tACDHireling.IsAlive())
            BrainAPIDoResurrect((ActorID)tACDHireling.idOwner, FALSE);
    }
    }]=])
d3_patch_source_lines("X/Server/SHero.cpp"
    [=[    ACDID idACDHireling = PlayerGetHireling(ptPlayer->idPlayerACD);
    ActorCommonData * ptACDHireling = ACDTryToGet(idACDHireling);
    if (ptACDHireling)
    {
        ACDInventoryDeleteAll(*ptACDHireling);
    }]=]
    [=[    int arnD3Followers[8];
    const int nD3Followers = D3ModFollowersList((int)(ptPlayer->idPlayerACD), arnD3Followers, 8);
    for (int iD3Follower = 0; iD3Follower < nD3Followers; iD3Follower++)
    {
    ACDID idACDHireling = (ACDID)arnD3Followers[iD3Follower];
    ActorCommonData * ptACDHireling = ACDTryToGet(idACDHireling);
    if (ptACDHireling)
    {
        ACDInventoryDeleteAll(*ptACDHireling);
    }
    }]=])
d3_patch_source_lines("X/Common/ActorInventory.cpp"
    [=[        ACDID idACDHireling = PlayerGetHireling(tPlayer.idPlayerACD);
        ActorCommonData * ptACDHireling = ACDTryToGet(idACDHireling);
        if (ptACDHireling)
        {
            if (ptACDHireling->dwFlags & (1 << ACD_QUEUE_INVENTORY_EQUIPMENT_OR_SKILL_CHANGED_BIT))
            {
                sACDInventoryHandleEquipmentOrSkillChanges(*ptACDHireling);
            }


            if (ptACDHireling->dwFlags & (1 << ACD_QUEUE_SKILL_CHANGED_BIT))
            {
                sACDInventoryHandleSkillChanges(*ptACDHireling);
            }
        }]=]
    [=[        int arnD3Followers[8];
        const int nD3Followers = D3ModFollowersList((int)(tPlayer.idPlayerACD), arnD3Followers, 8);
        for (int iD3Follower = 0; iD3Follower < nD3Followers; iD3Follower++)
        {
        ACDID idACDHireling = (ACDID)arnD3Followers[iD3Follower];
        ActorCommonData * ptACDHireling = ACDTryToGet(idACDHireling);
        if (ptACDHireling)
        {
            if (ptACDHireling->dwFlags & (1 << ACD_QUEUE_INVENTORY_EQUIPMENT_OR_SKILL_CHANGED_BIT))
            {
                sACDInventoryHandleEquipmentOrSkillChanges(*ptACDHireling);
            }


            if (ptACDHireling->dwFlags & (1 << ACD_QUEUE_SKILL_CHANGED_BIT))
            {
                sACDInventoryHandleSkillChanges(*ptACDHireling);
            }
        }
        }]=])
# When several followers leave at once, a game script fades some of them out (FadeOut), which tells the
# client to keep the body and let it fade. The client never fades a follower, so the body stayed
# standing there for good. A follower's body goes away with it.
d3_patch_source_lines("X/Client/RActors/RActors.cpp"
    [=[        if (tACD.AttributesGetInt(FastAttribKey(ATTRIBUTE_DELETED_ON_SERVER)) == 1)]=]
    [=[        if (tACD.AttributesGetInt(FastAttribKey(ATTRIBUTE_DELETED_ON_SERVER)) == 1 && !ACDIsHireling(tACD))]=])
# The client writes the hero's save, with the skills of the followers that are out.
d3_patch_source_lines("X/Client/CHero.cpp"
    [=[    ACDID idACDHireling = PlayerGetHireling(ptPlayer->idPlayerACD);
    if (idACDHireling != ACDID_INVALID)
    {
        ActorCommonData& tACDHireling = ACDGet(idACDHireling);
        HirelingClass eClass = HirelingGetClass(tACDHireling);]=]
    [=[    int arnD3Followers[8];
    const int nD3Followers = D3ModFollowersList((int)(ptPlayer->idPlayerACD), arnD3Followers, 8);
    for (int iD3Follower = 0; iD3Follower < nD3Followers; iD3Follower++)
    {
        ActorCommonData& tACDHireling = ACDGet((ACDID)arnD3Followers[iD3Follower]);
        HirelingClass eClass = HirelingGetClass(tACDHireling);]=])
# Follower screen: in the ring of slots, the triggers switch which follower it shows (and dresses).
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleFollower.cpp"
    [=[void PlayerFollowerScreen::HandleButtonInput(const int32 nControllerIndex, const InputButton eInputButton)]=]
    [=[// The handler runs on every frame a trigger is held (it also scrolls text): one switch a press.
// Cleared in OnUpdate once the trigger is up.
static BOOL s_bD3LEFTTriggerUsed;
static BOOL s_bD3RIGHTTriggerUsed;

static void sD3ModFollowerSpecialIcon(ACDID idACDFollower)
{
    LPCSTR szTextureName = GetFollowerSpecialTextureName(idACDFollower);
    ImageTextureFrame tTexFrame(CRefString().Format("UI:%s", szTextureName));
    ImageTextureFrame tTexFrameSelected(CRefString().Format("UI:%sSelected", szTextureName));
    UIButton & tButton = UI_GetButtonFromID(UIIDCreateFromParent(UIBTN_FOLLOWER_CONSOLE_INVENTORY_SLOT_5, ".LayoutRoot.Button"));
    tButton.SetAllTextureFrames(tTexFrame);
    tButton.SetTextureFrameDisabled(tTexFrame);
    tButton.SetTextureFrame(BS_MOUSEOVER, tTexFrameSelected);
}

void PlayerFollowerScreen::HandleButtonInput(const int32 nControllerIndex, const InputButton eInputButton)]=])
foreach(_d3_trigger LEFT RIGHT)
    if(_d3_trigger STREQUAL "LEFT")
        set(_d3_step -1)
    else()
        set(_d3_step 1)
    endif()
    d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleFollower.cpp"
        "    case BUTTON_${_d3_trigger}_TRIGGER:"
        "    case BUTTON_${_d3_trigger}_TRIGGER:
        if (m_eState == SELECTING_RING && D3ModFollowersNext((int)GetPlayer()->idPlayerACD, ${_d3_step}) != 0)
        {
            if (s_bD3${_d3_trigger}TriggerUsed)
                break;
            s_bD3${_d3_trigger}TriggerUsed = TRUE;
            D3ModFollowersCycle((int)GetPlayer()->idPlayerACD, ${_d3_step});
            ::Console::UIRActorManager::ForceRActorRecreate();
            SoundManager::PlaySound(GlobalSNOGet(GLOBALSNO_SOUND_SELECT_GENERIC), cgtPSODefaults);
            OnOpen();
            UpdateRingIcons();
            sD3ModFollowerSpecialIcon(PlayerGetHireling(GetPlayer()->idPlayerACD));
            OnRequestedUpdate();
            Refresh();
            break;
        }")
endforeach()
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleFollower.cpp"
    [=[void PlayerFollowerScreen::OnUpdate()
{]=]
    [=[void PlayerFollowerScreen::OnUpdate()
{
    if (!::Console::ControllerUtils::IsButtonDown(GetControllerIndex(), BUTTON_LEFT_TRIGGER))
        s_bD3LEFTTriggerUsed = FALSE;
    if (!::Console::ControllerUtils::IsButtonDown(GetControllerIndex(), BUTTON_RIGHT_TRIGGER))
        s_bD3RIGHTTriggerUsed = FALSE;]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleFollower.cpp"
    [=[            tActionManager.SetAction(::Console::CONTROLLER_INPUT_BUTTON_4, ACTION_DISMISS, StringListFetch("Pets:PetDismiss").str());
        return;]=]
    [=[            tActionManager.SetAction(::Console::CONTROLLER_INPUT_BUTTON_4, ACTION_DISMISS, StringListFetch("Pets:PetDismiss").str());
        const int nD3Previous = D3ModFollowersNext((int)GetPlayer()->idPlayerACD, -1);
        const int nD3Next = D3ModFollowersNext((int)GetPlayer()->idPlayerACD, 1);
        if (nD3Previous != 0 && nD3Next != 0)
        {
            CRefString sD3Previous = UIHireling::GetNameForHirelingClass((HirelingClass)nD3Previous, FALSE);
            CRefString sD3Next = UIHireling::GetNameForHirelingClass((HirelingClass)nD3Next, FALSE);
            tActionManager.SetAction(::Console::CONTROLLER_INPUT_LEFT_TRIGGER, ACTION_SCROLL_LIST, sD3Previous);
            tActionManager.SetAction(::Console::CONTROLLER_INPUT_RIGHT_TRIGGER, ACTION_SCROLL_LIST, sD3Next);
        }
        return;]=])
d3_patch_source("X/Server/SHireling.cpp" --append "#include \"${PROJECT_SOURCE_DIR}/src/mods/followers_spawn.inc\"")
# HUD: alone, the game draws its one follower's portrait, name, level and health in party slot 2.
# Every follower out gets one, in the game's order (Templar, Scoundrel, Enchantress), so they keep
# their places when the follower screen switches. The first has slot 2, at the top left, as in the
# game. The others borrow slots 1 and 3, which the game has at the bottom right (on the minimap)
# and the top right, and put back once followers leave them. Those frames are laid out
# differently inside (the shadow behind the name sits elsewhere, issue #294), so a borrowed frame
# takes slot 2's layout: every window in it goes where its twin in slot 2's frame is (the window
# at the same place in the child lists), moved down. If the two frames are not built the same,
# only the frame moves, so the portraits line up.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleHUD.cpp"
    [=[void UpdateForHireling(
    Player * ptPlayer,
    const ActorCommonData & tACDHireling)
{
    DisplayInfo & tInfo = sgtHUDGlobals.tMultiPlayers[HIRELING_HUD_SLOT];]=]
    [=[static int32 snD3FollowerHUDSlot = HIRELING_HUD_SLOT;
static const int32 scarnD3FollowerSlots[3] = { HIRELING_HUD_SLOT, 1, 3 };
static const int32 scnD3FollowerSavedMax = 64;
struct D3FollowerSavedWindow {
    UIID id;
    Vector2D vecTL;
    Vector2D vecDim;
};
static D3FollowerSavedWindow s_aarD3FollowerSaved[3][scnD3FollowerSavedMax];
static int32 s_anD3FollowerSaved[3];

// TRUE when the windows under idA and idB are built the same (child counts and kinds match).
static BOOL sD3FollowerTwins(const UIID & idA, const UIID & idB, int32 nDepth, int32 & nWindows) {
    UIWindow & tA = UI_GetWindowFromID(idA);
    UIWindow & tB = UI_GetWindowFromID(idB);
    const UIControlItemArray & listA = tA.GetChildList();
    const UIControlItemArray & listB = tB.GetChildList();
    nWindows++;
    if (listA.size() != listB.size() || nDepth > 6 || nWindows > scnD3FollowerSavedMax) {
        return FALSE;
    }
    for (uint32 i = 0; i < listA.size(); i++) {
        const BOOL bWindowA = UI_GetControlFromID(listA[i].id).IsType(UIT_WINDOW);
        const BOOL bWindowB = UI_GetControlFromID(listB[i].id).IsType(UIT_WINDOW);
        if (bWindowA != bWindowB) {
            return FALSE;
        }
        if (bWindowA && !sD3FollowerTwins(listA[i].id, listB[i].id, nDepth + 1, nWindows)) {
            return FALSE;
        }
    }
    return TRUE;
}

static void sD3FollowerSave(int32 nAt, const UIID & idWindow) {
    if (s_anD3FollowerSaved[nAt] >= scnD3FollowerSavedMax) {
        return;
    }
    D3FollowerSavedWindow & tSaved = s_aarD3FollowerSaved[nAt][s_anD3FollowerSaved[nAt]++];
    tSaved.id = idWindow;
    UI_GetWindowFromID(idWindow).GetRelativePosition(tSaved.vecTL, tSaved.vecDim);
    const UIControlItemArray & list = UI_GetWindowFromID(idWindow).GetChildList();
    for (uint32 i = 0; i < list.size(); i++) {
        if (UI_GetControlFromID(list[i].id).IsType(UIT_WINDOW)) {
            sD3FollowerSave(nAt, list[i].id);
        }
    }
}

// Puts idTo (and the windows in it) where idFrom is, flDY lower.
static void sD3FollowerCopyPlace(const UIID & idFrom, const UIID & idTo, float flDY) {
    UIWindow & tFrom = UI_GetWindowFromID(idFrom);
    UIWindow & tTo = UI_GetWindowFromID(idTo);
    Rect2D rectFrom, rectTo;
    tFrom.GetWindowRect(rectFrom);
    tTo.GetWindowRect(rectTo);
    if (Math::Abs(rectFrom.Width() - rectTo.Width()) > 0.5f || Math::Abs(rectFrom.Height() - rectTo.Height()) > 0.5f) {
        Vector2D vecTL, vecDim;
        tTo.GetRelativePosition(vecTL, vecDim);
        vecDim.Set(rectFrom.Width(), rectFrom.Height());
        tTo.SetRelativePosition(vecTL, vecDim);
        tTo.GetWindowRect(rectTo);
    }
    const float flMoveX = rectFrom.left - rectTo.left;
    const float flMoveY = rectFrom.top + flDY - rectTo.top;
    if (Math::Abs(flMoveX) > 0.5f || Math::Abs(flMoveY) > 0.5f) {
        Vector2D vecTL;
        vecTL.x = rectTo.left + flMoveX;
        vecTL.y = rectTo.top + flMoveY;
        tTo.MoveTo(vecTL);
    }
    const UIControlItemArray & listFrom = tFrom.GetChildList();
    const UIControlItemArray & listTo = tTo.GetChildList();
    for (uint32 i = 0; i < listFrom.size() && i < listTo.size(); i++) {
        if (UI_GetControlFromID(listFrom[i].id).IsType(UIT_WINDOW)) {
            sD3FollowerCopyPlace(listFrom[i].id, listTo[i].id, flDY);
        }
    }
}

// Puts the frame of scarnD3FollowerSlots[nAt] nAt places below the first, or back where it was.
static void sD3FollowerFramePlace(int32 nAt, BOOL bFollower) {
    static BOOL s_abMoved[3];
    static BOOL s_abTwins[3];
    DisplayInfo::OnlineHUD & tHUD = sgtHUDGlobals.tMultiPlayers[scarnD3FollowerSlots[nAt]].tOnline;
    DisplayInfo::OnlineHUD & tFirst = sgtHUDGlobals.tMultiPlayers[HIRELING_HUD_SLOT].tOnline;
    if (!UI_TestID(tHUD.idMain) || !UI_TestID(tFirst.idMain) || !UI_TestID(tHUD.idHirelingPortrait) || !UI_TestID(tFirst.idHirelingPortrait)) {
        return;
    }
    UIWindow & tFrame = UI_GetWindowFromID(tHUD.idMain);
    if (!bFollower) {
        if (s_abMoved[nAt]) {
            for (int32 i = 0; i < s_anD3FollowerSaved[nAt]; i++) {
                const D3FollowerSavedWindow & tSaved = s_aarD3FollowerSaved[nAt][i];
                if (UI_TestID(tSaved.id)) {
                    UI_GetWindowFromID(tSaved.id).SetRelativePosition(tSaved.vecTL, tSaved.vecDim);
                }
            }
            s_anD3FollowerSaved[nAt] = 0;
            s_abMoved[nAt] = FALSE;
        }
        return;
    }
    if (!s_abMoved[nAt]) {
        int32 nWindows = 0;
        s_abTwins[nAt] = sD3FollowerTwins(tFirst.idMain, tHUD.idMain, 0, nWindows);
        s_anD3FollowerSaved[nAt] = 0;
        if (s_abTwins[nAt]) {
            sD3FollowerSave(nAt, tHUD.idMain);
        } else {
            sD3FollowerSave(nAt, tHUD.idMain);
            s_anD3FollowerSaved[nAt] = 1;  // only the frame moves
        }
        fprintf(stderr, "followers: HUD slot %d %s slot %d's layout (%d windows)\n", (int)scarnD3FollowerSlots[nAt],
                s_abTwins[nAt] ? "takes" : "differs from, moving only the frame to", (int)HIRELING_HUD_SLOT, (int)nWindows);
        s_abMoved[nAt] = TRUE;
    }
    Rect2D rectFirst;
    UI_GetWindowFromID(tFirst.idHirelingPortrait).GetWindowRect(rectFirst);
    const float flDY = nAt * rectFirst.Height() * 1.15f;
    if (s_abTwins[nAt]) {
        sD3FollowerCopyPlace(tFirst.idMain, tHUD.idMain, flDY);
        return;
    }
    Rect2D rectPortrait, rectFrame;
    UI_GetWindowFromID(tHUD.idHirelingPortrait).GetWindowRect(rectPortrait);
    const float flDX = rectFirst.left - rectPortrait.left;
    const float flDYFrame = rectFirst.top + flDY - rectPortrait.top;
    if (Math::Abs(flDX) > 0.5f || Math::Abs(flDYFrame) > 0.5f) {
        tFrame.GetWindowRect(rectFrame);
        Vector2D vecTL;
        vecTL.x = rectFrame.left + flDX;
        vecTL.y = rectFrame.top + flDYFrame;
        tFrame.MoveTo(vecTL);
    }
}

void UpdateForHireling(
    Player * ptPlayer,
    const ActorCommonData & tACDHireling)
{
    DisplayInfo & tInfo = sgtHUDGlobals.tMultiPlayers[snD3FollowerHUDSlot];]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleHUD.cpp"
    [=[        if (ptACDHireling) {
            UpdateForHireling(ptPlayer, *ptACDHireling);
        }
    }
    for (int32 i = 0; i < 4; i++) {
        BOOL fShow = i < nNumPlayers;
        if (i == HIRELING_HUD_SLOT && ptACDHireling) {
            fShow = TRUE;
        }]=]
    [=[        if (ptACDHireling) {
            int arnD3Followers[8];
            int nD3Followers = D3ModFollowersList((int)ptPlayer->idPlayerACD, arnD3Followers, 8);
            const ActorCommonData * aptD3Followers[3];
            int32 nD3Shown = 0;
            for (int32 nD3Class = 1; nD3Class <= 3; nD3Class++) {  // Templar, Scoundrel, Enchantress
                for (int iD3 = 0; iD3 < nD3Followers && nD3Shown < 3; iD3++) {
                    const ActorCommonData * ptD3 = ACDTryToGet((ACDID)arnD3Followers[iD3]);
                    if (ptD3 && (int32)ACDGetHirelingClass(*ptD3) == nD3Class) {
                        aptD3Followers[nD3Shown++] = ptD3;
                        break;
                    }
                }
            }
            if (nD3Shown == 0) {
                aptD3Followers[nD3Shown++] = ptACDHireling;
            }
            for (int32 iD3 = 0; iD3 < nD3Shown; iD3++) {
                snD3FollowerHUDSlot = scarnD3FollowerSlots[iD3];
                UpdateForHireling(ptPlayer, *aptD3Followers[iD3]);
                afD3FollowerSlot[snD3FollowerHUDSlot] = TRUE;
            }
        }
    }
    for (int32 iD3 = 1; iD3 < 3; iD3++) {
        sD3FollowerFramePlace(iD3, afD3FollowerSlot[scarnD3FollowerSlots[iD3]]);
    }
    for (int32 i = 0; i < 4; i++) {
        BOOL fShow = i < nNumPlayers;
        if (afD3FollowerSlot[i]) {
            fShow = TRUE;
        }]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleHUD.cpp"
    [=[    ActorCommonData * ptACDHireling = NULL;]=]
    [=[    ActorCommonData * ptACDHireling = NULL;
    BOOL afD3FollowerSlot[4] = { FALSE, FALSE, FALSE, FALSE };]=])
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/followers.cpp")

# Adventure Mode from the start (setting adventure_mode; issue #129): the hero and game-settings
# screens ask IsAdventureModeLocked, which keeps Adventure Mode shut for a normal hero until the
# account has finished the story once (account flag 0x4, 0x200 for hardcore; seasonal heroes are
# never locked). With the setting on it is never locked, as for a seasonal hero. The account is
# not changed: turned off, a hero last played in Adventure Mode can still continue there, but
# picking Campaign locks it again until the story is finished.
d3_patch_source_lines("X/Client/UserInterface/Console/OnlineActions.cpp" [=[BOOL IsAdventureModeLocked(const D3::Account::Digest & tAccountDigest, BOOL bHardcore, BOOL bSeasonal)
{
    if (bSeasonal)]=] [=[BOOL IsAdventureModeLocked(const D3::Account::Digest & tAccountDigest, BOOL bHardcore, BOOL bSeasonal)
{
    if (d3_mod_on("adventure_mode"))
        return FALSE;
    if (bSeasonal)]=])

# Any class equips any item (setting any_class_gear; issue #274): every item type carries a
# "usable by" bit per class and per follower. With the setting on, the equip checks skip them so
# a Necromancer can hold a flail and a Templar a bow; level, slot and dual-wield rules stay.
# Only the equip/use checks are patched: ItemMeetsOwnerClassRestrictions itself still drives
# smart loot, class affixes and the "<Class> only" tooltip line. ItemOwnerMeetsRequirements is
# the player's equip check (server, inventory filters, fast equip, mail); ACDInventoryCanUseItem
# the use check; ACDInventoryItemAllowedInSlot the follower one; the armory skips gear it thinks
# the class can't wear when it puts a loadout on. A class with no animation for a weapon type
# plays its nearest one, so some swings look odd. In co-op the host's setting rules.
d3_patch_source_lines("X/Common/Items.cpp" [=[    PlayerClass ePlayerClass = PlayerGetPlayerClass(tACDOwner.id);
    if (!ItemMeetsOwnerClassRestrictions(tACDItem.hGB.gbid, ePlayerClass, FALSE))
    {
        if (pOutError)
            *pOutError = GAMEERROR_IARESULT_PLAYER_IS_WRONG_CLASS_FOR_ITEM;]=] [=[    PlayerClass ePlayerClass = PlayerGetPlayerClass(tACDOwner.id);
    if (!d3_mod_on("any_class_gear") && !ItemMeetsOwnerClassRestrictions(tACDItem.hGB.gbid, ePlayerClass, FALSE))
    {
        if (pOutError)
            *pOutError = GAMEERROR_IARESULT_PLAYER_IS_WRONG_CLASS_FOR_ITEM;]=])
d3_patch_source_lines("X/Common/ActorInventory.cpp" [=[    PlayerClass ePlayerClass = PlayerGetPlayerClass(tACDUser.id);
    if (!ItemMeetsOwnerClassRestrictions(gbidItem, ePlayerClass, FALSE))
        return FALSE;]=] [=[    PlayerClass ePlayerClass = PlayerGetPlayerClass(tACDUser.id);
    if (!d3_mod_on("any_class_gear") && !ItemMeetsOwnerClassRestrictions(gbidItem, ePlayerClass, FALSE))
        return FALSE;]=])
d3_patch_source_lines("X/Common/ActorInventory.cpp" [=[    if (!ItemUsableByHireling(tACDItem.hGB.gbid, eHireling))
    {
        BOOL fSpecialItem]=] [=[    if (!ItemUsableByHireling(tACDItem.hGB.gbid, eHireling) && !d3_mod_on("any_class_gear"))
    {
        BOOL fSpecialItem]=])
d3_patch_source_lines("X/Client/UserInterface/Interface/UIEquipmentManagerCommon.cpp" [=[            ActorCommonData & tACDItem = ACDGet(idACDItem);
            if (!ItemMeetsOwnerClassRestrictions(tACDItem.hGB.gbid, ePlayerClass, FALSE))]=] [=[            ActorCommonData & tACDItem = ACDGet(idACDItem);
            if (!d3_mod_on("any_class_gear") && !ItemMeetsOwnerClassRestrictions(tACDItem.hGB.gbid, ePlayerClass, FALSE))]=])

# Local co-op saves (always built; setting coop_saves): SignIn names the player before it asks
# the user picker for an account, so src/nn/account/account.cpp can answer with the profile
# bound to that player's controller, each with a save folder of its own, rather than player 1's.
d3_patch_source("X/Client/Console/GamerProfileNX64.cpp"
    --replace "        const nn::Result selectResult = nn::account::ShowUserSelector(&idUser, tSettings)$<SEMICOLON>"
              "        void D3AccountSigningIn(int32)$<SEMICOLON> D3AccountSigningIn(nUserIdx)$<SEMICOLON> const nn::Result selectResult = nn::account::ShowUserSelector(&idUser, tSettings)$<SEMICOLON>")

# Hero flags in co-op (always built): the server sends SMSG_HERO_STATE_PLAYERFLAGS as a
# PlayerDWord2DataMessage {flags, flags2, player index} (SPlayer.cpp, and ByteswapMessage.cpp's
# table), but the client read it as a PlayerDWordDataMessage {flags, player index}: flags2 (0)
# became the player index, so a second local player's flags (the hero's gender, hardcore and
# deceased bits) were written onto player 1's hero and saved with it.
d3_patch_source_lines("X/Client/Network/ClientMessageReceive.cpp" [=[            PlayerDWordDataMessage * ptStateMsg = (PlayerDWordDataMessage *)pMessage;

            Player * ptPlayer = PlayerGetByPlayerIndex(ptStateMsg->nPlayerIndex);
            if (ptPlayer != NULL)
            {
                ptPlayer->tHeroStateData.uPlayerFlags = ptStateMsg->dwData;
            }]=] [=[            PlayerDWord2DataMessage * ptStateMsg = (PlayerDWord2DataMessage *)pMessage;

            Player * ptPlayer = PlayerGetByPlayerIndex(ptStateMsg->unk_10);
            if (ptPlayer != NULL)
            {
                ptPlayer->tHeroStateData.uPlayerFlags = ptStateMsg->unk_08;
                ptPlayer->tHeroStateData.uPlayerFlags2 = ptStateMsg->unk_0c;
            }]=])

# D3_MOD_BONUS_ITEMS=1 (setting bonus_items) reports the console licences the port cannot check
# (pre-orders, linked Battle.net, Overwatch CE, the 30th anniversary, the Prime Evil Collection,
# the Diablo II: Resurrected and Diablo IV pre-orders), so the game gives their bonus items when a
# hero joins (src/mods/bonus_items.cpp).
set(D3_MOD_BONUS_ITEMS "" CACHE STRING "Mod: console bonus items (pre-order, promotion and add-on rewards); 1 to turn on, empty for off")
d3_patch_source("X/Client/Console/DLCManager.cpp"
    --replace "    uLicenses |= (1 << LICENSE_NECROMANCER)$<SEMICOLON>"
              "    uLicenses |= (1 << LICENSE_NECROMANCER)$<SEMICOLON> { uint32_t D3ModBonusLicenses()$<SEMICOLON> uLicenses |= D3ModBonusLicenses()$<SEMICOLON> }")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/bonus_items.cpp")

# D3_MOD_PVP=1 (setting pvp) stands in for the arena script 2.7.7 no longer ships
# (src/mods/pvp.cpp): the announcer's callouts and the rewards of a PvP game type's match, and
# Griffyth the Warmaster in New Tristram's inn, who trades 100 arena tokens for his treasure class.
set(D3_MOD_PVP "" CACHE STRING "Mod: PvP match announcer, rewards and Griffyth's token trade; 1 to turn on, empty for off")
d3_patch_source("X/Server/PVP.cpp"
    --replace "void PVPUpdate()"
              "void D3ModPvpUpdate()$<SEMICOLON> static void sD3PVPUpdateGame()$<SEMICOLON> void PVPUpdate() { sD3PVPUpdateGame()$<SEMICOLON> D3ModPvpUpdate()$<SEMICOLON> } static void sD3PVPUpdateGame()"
    --replace "    sPVPDetermineGameResult()$<SEMICOLON>"
              "    sPVPDetermineGameResult()$<SEMICOLON> { void D3ModPvpMatchEnd()$<SEMICOLON> D3ModPvpMatchEnd()$<SEMICOLON> }"
    --replace "SMSG_PVP_KILL, &tKillMessage, sizeof(tKillMessage))$<SEMICOLON>"
              "SMSG_PVP_KILL, &tKillMessage, sizeof(tKillMessage))$<SEMICOLON> { void D3ModPvpOnKill(ACDID, ACDID)$<SEMICOLON> D3ModPvpOnKill(ptPlayerKiller->idPlayerACD, idACDVictim)$<SEMICOLON> }")
d3_patch_source("X/Server/SNPC.cpp"
    --replace "    sHandleNPCMenu(tACDNPC, tACDPlayer, ePreferredMenu, bSkipAllConversations)$<SEMICOLON>"
              "    { BOOL D3ModPvpVendorOperate(ActorCommonData &, ActorCommonData &)$<SEMICOLON> if (D3ModPvpVendorOperate(tACDNPC, tACDPlayer)) return$<SEMICOLON> } sHandleNPCMenu(tACDNPC, tACDPlayer, ePreferredMenu, bSkipAllConversations)$<SEMICOLON>")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/pvp.cpp")

# D3_MOD_CORRUPT=1 (setting corrupt, at the next start) adds a "Corrupt" recipe to Kanai's
# Cube (src/mods/corrupt.cpp): a legendary item comes out carrying a random boss's skill,
# which it casts now and then when the hero hits something. The corruption is saved as an
# affix, so heroes holding corrupted items need the mod on to load.
set(D3_MOD_CORRUPT "" CACHE STRING "Mod: Kanai's Cube corrupts items with boss skills; 1 to turn on, empty for off")
# The new recipe's action (40; the game's run to 18) is handled before the switch.
d3_patch_source("X/Server/Crafting/SItemCrafting.cpp"
    --replace "    eFailureError = GAMEERROR_NONE$<SEMICOLON>"
              "    eFailureError = GAMEERROR_NONE$<SEMICOLON> if (eAction == 40) { BOOL D3ModCorruptItem(Player &, const ACDID *, int32, ACDID &, ACDID &, GameError &)$<SEMICOLON> ACDID idKeep = ACDID_INVALID, idNew = ACDID_INVALID$<SEMICOLON> if (!D3ModCorruptItem(tPlayer, aridACDItems.data(), nItemsCount, idKeep, idNew, eFailureError)) return FALSE$<SEMICOLON> tResultsMessage.annItem = ANNFromACD(idNew)$<SEMICOLON> sTransmuteConsumeItems(tPlayer, tTransmuteInventoryFinal, idKeep)$<SEMICOLON> return TRUE$<SEMICOLON> }")
# Every hit that can proc (the same place the game rolls its own on-hit effects).
d3_patch_source("X/Server/Powers/PowerAPI.cpp"
    --replace "                sPowerAPI_CheckForOnHitProcs(*ptPower, *ptACDMainActor, tACDTarget, tPowerDamage.eKnockBack, tPayload.flProcScalar, flDamageDone, flHitPointDamage, &tPayload, NULL, tPowerDamage.bCriticalHit)$<SEMICOLON>"
              "                sPowerAPI_CheckForOnHitProcs(*ptPower, *ptACDMainActor, tACDTarget, tPowerDamage.eKnockBack, tPayload.flProcScalar, flDamageDone, flHitPointDamage, &tPayload, NULL, tPowerDamage.bCriticalHit)$<SEMICOLON> { void D3ModCorruptOnHit(ActorCommonData &, ActorCommonData &, float, SNO)$<SEMICOLON> D3ModCorruptOnHit(*ptACDMainActor, tACDTarget, tPayload.flProcScalar, ptPower->snoPower)$<SEMICOLON> }")
# Item tooltips (console): a line for the corruption, after the item's properties.
# (Patch text is one line: CMake drops newlines in a custom command's arguments.)
d3_patch_source("X/Client/UserInterface/Console/UIConsoleInventoryViewUtilities.cpp"
    --replace "        sTextSections[nCurrentSection] += sAffixes$<SEMICOLON>"
              "        sTextSections[nCurrentSection] += sAffixes$<SEMICOLON> { void D3ModCorruptTooltip(const ActorCommonData &, CRefString &)$<SEMICOLON> D3ModCorruptTooltip(*ptACDItem, sTextSections[nCurrentSection])$<SEMICOLON> }")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/corrupt.cpp")

# D3_MOD_EVENTS (setting events) turns on events Blizzard's servers ran, comma-separated
# (src/mods/events.cpp): Anniversary (the Darkening of Tristram and the anniversary buff) and
# CowLevel at the next start (they change the defaults of the cvars the lobby would have
# set), the DoubleBloodShards and DoubleRiftKeystones community buffs (through the season
# theme mod), SecretAreas (Development Hell and the Quality Well, two developer joke areas the
# data never spawns), and WorldBoss, our own event (src/mods/worldboss.cpp): every
# D3_MOD_WORLD_BOSS_MINUTES (setting world_boss_minutes) a rift guardian is announced and its
# spot in the hero's area marked on the minimap; it appears when the hero gets there.
set(D3_MOD_EVENTS "" CACHE STRING "Mod: events (Anniversary, CowLevel, DoubleBloodShards, DoubleRiftKeystones, SecretAreas, WorldBoss; comma-separated); empty for off")
set(D3_MOD_WORLD_BOSS_MINUTES "10" CACHE STRING "Mod: minutes between world bosses (with D3_MOD_EVENTS=WorldBoss)")
string(REPLACE "," ";" _events "${D3_MOD_EVENTS}")
foreach(_event IN LISTS _events)
    if(NOT _event MATCHES "^(Anniversary|CowLevel|DoubleBloodShards|DoubleRiftKeystones|SecretAreas|WorldBoss)$")
        message(FATAL_ERROR "D3_MOD_EVENTS: unknown event '${_event}' (Anniversary, CowLevel, DoubleBloodShards, DoubleRiftKeystones, SecretAreas, WorldBoss)")
    endif()
endforeach()
if(D3_MOD_WORLD_BOSS_MINUTES AND NOT D3_MOD_WORLD_BOSS_MINUTES MATCHES "^[1-9][0-9]*$")
    message(FATAL_ERROR "D3_MOD_WORLD_BOSS_MINUTES must be a whole number of minutes, got '${D3_MOD_WORLD_BOSS_MINUTES}'")
endif()
d3_patch_source("X/Common/OnlineService/OnlineService.cpp"
    --replace "DEFAULT_ANNIVERSARY_EVENT_STATUS = -1$<SEMICOLON>"
              "DEFAULT_ANNIVERSARY_EVENT_STATUS = d3_mod_start_has(\"events\", \"Anniversary\") ? 1 : -1$<SEMICOLON>")
d3_patch_source("X/Common/CommunityBuffs.cpp"
    --replace "\"AnniversaryEnabled\", false)" "\"AnniversaryEnabled\", d3_mod_start_has(\"events\", \"Anniversary\") != 0)"
    --replace "\"EasterEggWorldEnabled\", false)" "\"EasterEggWorldEnabled\", d3_mod_start_has(\"events\", \"CowLevel\") != 0)")
# SecretAreas: Development Hell and the Quality Well's entrance scripts' 0.0 chance becomes
# 2.0 as the script loads (src/mods/events.cpp, D3ModEventsScript).
d3_patch_source("X/Server/LuaScript/LuaScript.cpp"
    --replace "    int32 nError = lua_load(ptLuaState, sLuaReader, &tLuaReader, sFileName.str())$<SEMICOLON>"
              "    { void D3ModEventsScript(const ScriptDefinition *)$<SEMICOLON> D3ModEventsScript(ptScriptDef)$<SEMICOLON> } int32 nError = lua_load(ptLuaState, sLuaReader, &tLuaReader, sFileName.str())$<SEMICOLON>")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/events.cpp" "${PROJECT_SOURCE_DIR}/src/mods/worldboss.cpp")

# D3_MOD_RIFT_CLOSE=5 (setting rift_close) shortens the 30-second countdown after a Nephalem
# Rift is closed to that many seconds (1 to 30; empty or 0 keeps the game's 30). The adventure
# mode conductor's script both shows the countdown and waits it out from one number, which
# src/mods/rift_close.cpp changes as the script loads, so it applies from the next game.
set(D3_MOD_RIFT_CLOSE "" CACHE STRING "Mod: seconds a closed Nephalem Rift stays open, 1 to 30 (empty: the game's 30)")
if(D3_MOD_RIFT_CLOSE AND (NOT D3_MOD_RIFT_CLOSE MATCHES "^[0-9]+$" OR D3_MOD_RIFT_CLOSE GREATER 30))
    message(FATAL_ERROR "D3_MOD_RIFT_CLOSE must be a number of seconds from 0 to 30, got '${D3_MOD_RIFT_CLOSE}'")
endif()
d3_patch_source("X/Server/LuaScript/LuaScript.cpp"
    --replace "int32 nError = lua_load(ptLuaState, sLuaReader, &tLuaReader, sFileName.str())$<SEMICOLON>"
              "{ void D3ModRiftCloseScript(const ScriptDefinition *)$<SEMICOLON> D3ModRiftCloseScript(ptScriptDef)$<SEMICOLON> } int32 nError = lua_load(ptLuaState, sLuaReader, &tLuaReader, sFileName.str())$<SEMICOLON>")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/rift_close.cpp")

# D3_MOD_THEME (setting theme) turns on a season theme offline (src/mods/theme.cpp). 2.7.7's
# themes are community buffs that Blizzard's lobby switched on from its Config.txt; the value
# is the list of buff names it would have sent (CommunityBuff<Name> "1"), comma-separated, e.g.
# "SoulShards" or "ShadowClones,FourthKanaisCubeSlot". "Season" stands for the theme of the
# season D3_MOD_SEASON makes active (a table in theme.cpp); "Pick" starts with none. The
# buffs apply to every hero. The Mods menu switches it while the game runs, to any season's.
set(D3_MOD_THEME "" CACHE STRING "Mod: season theme (community buff names, comma-separated, Season, or Pick); empty for off")
if(D3_MOD_THEME AND NOT D3_MOD_THEME MATCHES "^[A-Za-z0-9]+(,[A-Za-z0-9]+)*$")
    message(FATAL_ERROR "D3_MOD_THEME must be buff names separated by commas, got '${D3_MOD_THEME}'")
endif()
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/theme.cpp")

# D3_MOD_CHALLENGE (setting challenge) turns on challenge rifts offline (src/mods/challenge.cpp).
# The game fetched each week's challenge from Blizzard's storage as two files; this reads them
# from a folder instead: $D3_CHALLENGE_DIR, else <game folder>/rift_data. The value is "rotate"
# (each challenge in the folder in turn, moving on when one is completed) or the number of
# one challengerift_NN.dat to always play. Rewards earned offline are tagged with the
# season, as they are online, so seasonal heroes find the reward chest.
set(D3_MOD_CHALLENGE "" CACHE STRING "Mod: challenge rifts offline from files: rotate, or a file number; empty for off")
if(D3_MOD_CHALLENGE AND NOT D3_MOD_CHALLENGE MATCHES "^(rotate|[0-9]+)$")
    message(FATAL_ERROR "D3_MOD_CHALLENGE must be rotate or a file number, got '${D3_MOD_CHALLENGE}'")
endif()
d3_patch_source("X/Client/Console/LobbyService.cpp"
    --replace "    GetChallengeRiftConfig(nUserIndex,"
              "    if (d3_mod_on(\"challenge\")) { void D3ModChallengeGetData(int32, OnlineService::Callback<void (StorageResult, const D3::ChallengeRifts::ChallengeData &, const D3::Leaderboard::WeeklyChallengeData &)>)$<SEMICOLON> D3ModChallengeGetData(nUserIndex, pfnCallback)$<SEMICOLON> return$<SEMICOLON> } GetChallengeRiftConfig(nUserIndex,")
d3_patch_source("X/Client/CHero.cpp"
    --replace "if (Console::Online::LobbyIsConnected(nUserIndex) &&"
              "if ((Console::Online::LobbyIsConnected(nUserIndex) || d3_mod_on(\"challenge\")) &&")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/challenge.cpp")
set_source_files_properties("${PROJECT_SOURCE_DIR}/src/mods/challenge.cpp" PROPERTIES COMPILE_DEFINITIONS
    "D3_MOD_CHALLENGE_DIR=\"${D3_GAME_DIR}/rift_data\"")

# Text size (setting text_size, at the next start; Options > Video): the game adds the
# global gnFontBoost to every text's font size (UIText::GetFontSize), and nothing in the
# game sets it. The fonts are drawn from fixed glyph sets, so a size between two of them
# takes the next one up; text that must fit its box (shrink-to-fit) still steps back down.
d3_patch_source("X/Client/UserInterface/Controls/UITextControl.cpp"
    --replace "    ptTextControlGlobals->tStringAllocator.Initialize(STRING_ALLOCATOR_BLOCK_SIZE, STRING_ALLOCATOR_BLOCK_COUNT, NULL)$<SEMICOLON>"
              "    ptTextControlGlobals->tStringAllocator.Initialize(STRING_ALLOCATOR_BLOCK_SIZE, STRING_ALLOCATOR_BLOCK_COUNT, NULL)$<SEMICOLON> gnFontBoost = d3_mod_start_int(\"text_size\", 0)$<SEMICOLON> if (gnFontBoost < 0 || gnFontBoost > 8) gnFontBoost = 0$<SEMICOLON>")

# D3_MOD_QOL (setting qol): quality-of-life tweaks for offline play, comma-separated:
#   InstantPortal  Town Portal skips its 3-second channel;
#   InstantIdentify  identifying an item, and the Book of Cain, take no time;
#   InstantCraft   the blacksmith, the Mystic and Kanai's Cube skip their wait;
#   InstantGemUpgrade  each legendary gem upgrade at the Urshi shows its result at once,
#                  without the animation or the Continue press, and the gem stays picked for
#                  the next upgrade (issue #282);
#   FreeCube       Kanai's Cube recipes keep their materials and gold (you still need
#                  them to start; the item being changed is still used up);
#   GemUpgrade     legendary gem upgrades at the Urshi always succeed;
#   GemMax         one Urshi upgrade takes a legendary gem straight to rank 150;
#   AnySocket      any gem fits any socket, legendary gems included;
#   AnySlot        armour and jewellery go in any armour or jewellery slot;
#   NoUniqueEquip  wear two of a unique-equipped legendary, such as a ring;
#   AutoPickup     walking over a legendary or set item picks it up;
#   AutoPickupAll  walking over any item picks it up (issue #100); a full bag only says so
#                  for the items the game or AutoPickup would pick up;
#   NoAchievementPopups  achievements are still earned (and their rewards given), but the
#                  banner the game shows for each is not, so a new game or world starts
#                  without a row of them;
#   QuietStart     the achievements a player's first moments in a game catch up on (bonus
#                  items, cosmetics and the like, a dozen or more on a new save) show no
#                  banner; achievements earned later still do (issue #76);
#   NoAutosaveNotice  the start-up notice about autosaving is not shown; the game goes on
#                  as soon as the loading it covered is done, instead of after 10 seconds.
#   NoTargetBar    the bar at the top of the screen with the targeted enemy's name, health
#                  and affixes (bosses' too) is not shown (issue #60);
#   NoHUD          the whole in-game HUD is hidden: health globe, skills, potion, the party,
#                  the target bar, the minimap and the quest tracker. Menus still show.
#   NoHitFlash     actors that are hit don't flash bright for a moment (photosensitivity,
#                  issue #133); the hit's jitter still plays.
#   HoldRepeat     with a controller, holding a skill the console fires at full range when
#                  held (Dashing Strike, Leap, Furious Charge, Blood Rush, the golem and
#                  skeleton commands) keeps firing it at full range for as long as it is
#                  held; a tap still fires on release (issue #155).
#   CoopEffects    local co-op keeps every effect: the game turns on its low-effects mode
#                  (the effects marked to drop on consoles) when a second player joins on
#                  the same screen, and with this it never does. PvP still uses it.
#   MysticStoryOrder  in the story (not adventure mode) the Mystic stays away until Act V,
#                  where she joins after her rescue, as before 2.x made her account-wide
#                  and put her in every act's town from Act I.
set(D3_MOD_QOL "" CACHE STRING "Mod: quality-of-life tweaks (InstantPortal, InstantIdentify, InstantCraft, InstantGemUpgrade, FreeCube, GemUpgrade, GemMax, AnySocket, AnySlot, NoUniqueEquip, AutoPickup, AutoPickupAll, NoAchievementPopups, QuietStart, NoAutosaveNotice, NoTargetBar, NoHUD, NoHitFlash, HoldRepeat, CoopEffects, MysticStoryOrder; comma-separated); empty for off")
string(REPLACE "," ";" _options "${D3_MOD_QOL}")
foreach(_option IN LISTS _options)
    if(NOT _option MATCHES "^(InstantPortal|InstantIdentify|InstantCraft|InstantGemUpgrade|FreeCube|GemUpgrade|GemMax|AnySocket|AnySlot|NoUniqueEquip|AutoPickup|AutoPickupAll|NoAchievementPopups|QuietStart|NoAutosaveNotice|NoTargetBar|NoHUD|NoHitFlash|HoldRepeat|CoopEffects|MysticStoryOrder)$")
        message(FATAL_ERROR "D3_MOD_QOL: unknown option '${_option}' (InstantPortal, InstantIdentify, InstantCraft, InstantGemUpgrade, FreeCube, GemUpgrade, GemMax, AnySocket, AnySlot, NoUniqueEquip, AutoPickup, AutoPickupAll, NoAchievementPopups, QuietStart, NoAutosaveNotice, NoTargetBar, NoHUD, NoHitFlash, HoldRepeat, CoopEffects, MysticStoryOrder)")
    endif()
endforeach()
set(_ui "X/Client/UserInterface/Console")
set(_crafting "X/Server/Crafting/SItemCrafting.cpp")
# Each tweak's test, as patched-in C++.
foreach(_option InstantPortal InstantIdentify InstantCraft InstantGemUpgrade FreeCube GemUpgrade GemMax AnySocket AnySlot NoUniqueEquip AutoPickup AutoPickupAll NoAchievementPopups QuietStart NoAutosaveNotice NoTargetBar NoHUD NoHitFlash HoldRepeat CoopEffects MysticStoryOrder)
    set(_qol_${_option} "d3_mod_has(\"qol\", \"${_option}\")")
endforeach()
# InstantPortal: the Town Portal button starts the Stone of Recall power. Its start effect
# (SPELL_RECALL_START) runs at once and its recall (SPELL_RECALL, which opens the portal and
# takes everyone local along) runs at the channel animation's contact frame: the channel is
# the animation, not a timer (issue #237; the old Hearth power's timer is unused). With the
# mod the recall runs on the next update and the power stops, so the animation can't run it
# a second time.
d3_patch_source("X/Server/Powers/SpellEffect.cpp"
    --replace "static void sSpellEffect_RecallStart(PowerID idPower, void * pData)"
              "static void sSpellEffect_Recall(PowerID idPower, void *)$<SEMICOLON>@D3_PATCH_NEWLINE@static void sSpellEffect_RecallStart(PowerID idPower, void * pData)"
    --replace "        ScriptEventOnPlayerTownPortal(ptACDOwner->id)$<SEMICOLON>@D3_PATCH_NEWLINE@    }@D3_PATCH_NEWLINE@    STrickleTriggerUpdate()$<SEMICOLON>"
              "        ScriptEventOnPlayerTownPortal(ptACDOwner->id)$<SEMICOLON>@D3_PATCH_NEWLINE@    }@D3_PATCH_NEWLINE@    STrickleTriggerUpdate()$<SEMICOLON> if (${_qol_InstantPortal} && ptPower->snoPower == GlobalSNOGet(GLOBALSNO_POWERS_USE_STONE_OF_RECALL)) { PowerTriggerAddTimerTrigger(idPower, 0, [](const PowerID id, void *) { sSpellEffect_Recall(id, NULL)$<SEMICOLON> PowerForceStop(id, TRUE)$<SEMICOLON> }, NULL)$<SEMICOLON> }"
    # InstantIdentify, the Book of Cain: identify at once, then stop the power on the next update.
    --replace "    PowerSetStoredInt(ptPower, \"idRopeLeft\", -1)$<SEMICOLON>"
              "    PowerSetStoredInt(ptPower, \"idRopeLeft\", -1)$<SEMICOLON> if (${_qol_InstantIdentify}) { sSpellEffect_IdentifyAll(idPower, NULL)$<SEMICOLON> PowerTriggerAddTimerTrigger(idPower, 0, [](const PowerID id, void *) { PowerForceStop(id, TRUE)$<SEMICOLON> }, NULL)$<SEMICOLON> }")
# InstantIdentify, single items: the client's progress bar (1, not 0: it divides by it). The
# durations are constants, so each becomes a macro asking the setting (after the constant's
# own definition, which the class still declares).
d3_patch_source("${_ui}/UIConsoleInventoryView.cpp"
    --replace "const uint32 UIInventoryView::IDENTIFYING_DURATION = 150$<SEMICOLON>"
              "const uint32 UIInventoryView::IDENTIFYING_DURATION = 150$<SEMICOLON>@D3_PATCH_NEWLINE@#define IDENTIFYING_DURATION (${_qol_InstantIdentify} ? 1u : 150u)")
d3_patch_source("${_ui}/UIConsoleJewelUpgrade.cpp"
    --replace "static const uint32 IDENTIFYING_DURATION = 150$<SEMICOLON>"
              "#define IDENTIFYING_DURATION (${_qol_InstantIdentify} ? 1u : 150u)")
# InstantGemUpgrade (issue #282): the Urshi's upgrade animation (a storyboard) plays until
# its end shows the result, then the rank reveal plays and the player presses Continue. With
# the mod the server's answer skips both storyboards to their end (their end callbacks still
# show the result, its sound and its effect) and the gem stays picked, so the next press
# upgrades again. If no answer comes (the server refused), the animation runs as usual. The
# screen's update goes back to the list once no upgrades are left or the gem is at its top
# rank (read there, after the server's attributes have arrived, not with the answer).
d3_patch_source("${_ui}/UIConsoleJewelUpgrade.cpp"
    --replace "    sgptJewelUpgradeGlobals->eState = bUpgraded ? JewelUpgradeState::UPGRADE_SUCCEEDED : JewelUpgradeState::UPGRADE_FAILED$<SEMICOLON>"
              "    sgptJewelUpgradeGlobals->eState = bUpgraded ? JewelUpgradeState::UPGRADE_SUCCEEDED : JewelUpgradeState::UPGRADE_FAILED$<SEMICOLON> if (${_qol_InstantGemUpgrade}) { UI_GetStoryboardFromID(UISTORYBOARD_JEWEL_UPGRADE_ONUPGRADE).SkipToEnd()$<SEMICOLON> }"
    --replace "    tRankRevealStoryboard.SetOnEndCallback(sOnRankRevealStoryboardEnded)$<SEMICOLON>"
              "    tRankRevealStoryboard.SetOnEndCallback(sOnRankRevealStoryboardEnded)$<SEMICOLON> if (${_qol_InstantGemUpgrade}) { tRankRevealStoryboard.SkipToEnd()$<SEMICOLON> }"
    --replace "    sgptJewelUpgradeGlobals->eState = JewelUpgradeState::WAITING_TO_CONTINUE$<SEMICOLON>"
              "    sgptJewelUpgradeGlobals->eState = ${_qol_InstantGemUpgrade} ? JewelUpgradeState::CONFIRMING_GEM : JewelUpgradeState::WAITING_TO_CONTINUE$<SEMICOLON>"
    --replace "    UI_GetWindowFromID(UIWND_JEWEL_UPGRADE_FOCUS_HIGHLIGHT).SetActive(bShowHighlight)$<SEMICOLON>"
              "    UI_GetWindowFromID(UIWND_JEWEL_UPGRADE_FOCUS_HIGHLIGHT).SetActive(bShowHighlight)$<SEMICOLON> if (${_qol_InstantGemUpgrade} && sgptJewelUpgradeGlobals->eState == JewelUpgradeState::CONFIRMING_GEM) { ActorCommonData * ptACDGem = ACDTryToGet(sGetSelectedItem())$<SEMICOLON> if (!ptACDGem || UIJewelUpgrade::IsJewelMaxRank(*ptACDGem) || UIJewelUpgrade::GetNumUpgradesLeftForPlayer(ptPlayer) <= 0) { sGoBack()$<SEMICOLON> } }")
# InstantCraft: all client-side waits; the server crafts as soon as it is asked.
# The blacksmith asks the server for the recipe of the crafting view's selected item, but
# CraftItem only requests that view's update (applied on its next Update). With no wait the
# ask comes first, finds no recipe and is never sent, so the screen stays on the item with
# no prompts (issue #292). With the mod on, ask for the recipe CraftItem stored instead.
d3_patch_source("${_ui}/UIConsoleBlacksmith.cpp"
    --replace "const uint32 PlayerBlacksmithScreen::CRAFTING_DURATION = 150$<SEMICOLON>"
              "const uint32 PlayerBlacksmithScreen::CRAFTING_DURATION = 150$<SEMICOLON>@D3_PATCH_NEWLINE@#define CRAFTING_DURATION (${_qol_InstantCraft} ? 0u : 150u)"
    --replace "            int32 nIndex = m_tRecipeItemsProvider.GetIndexOfItem(idSelectedItem)$<SEMICOLON>"
              "            int32 nIndex = m_tRecipeItemsProvider.GetIndexOfItem(idSelectedItem)$<SEMICOLON> if (${_qol_InstantCraft} && m_tCrafingItemProvider.GetRecipe() != GBID_NONE) { GBIDDataMessage tInstantMessage$<SEMICOLON> tInstantMessage.gbidData = m_tCrafingItemProvider.GetRecipe()$<SEMICOLON> MessageSendToServer(CMSG_TRY_CRAFT_ITEM, &tInstantMessage, sizeof(tInstantMessage), GetPlayer())$<SEMICOLON> nIndex = -1$<SEMICOLON> }")
d3_patch_source("${_ui}/UIConsoleEnchantView.cpp"
    --replace "static const uint32 REPLACEMENT_LIST_REVEAL_DURATION = 120$<SEMICOLON>"
              "#define REPLACEMENT_LIST_REVEAL_DURATION (${_qol_InstantCraft} ? 1u : 120u)")
d3_patch_source("${_ui}/UIConsoleTransmute.cpp"
    --replace "static const uint32 FX_DURATION = 120$<SEMICOLON>" "#define FX_DURATION (${_qol_InstantCraft} ? 2u : 120u)"
    --replace "static const uint32 FX_UBER_DURATION = 240$<SEMICOLON>" "#define FX_UBER_DURATION (${_qol_InstantCraft} ? 2u : 240u)"
    --replace "static const uint32 FX_COVERAGE_TIME = 60$<SEMICOLON>" "#define FX_COVERAGE_TIME (${_qol_InstantCraft} ? 1u : 60u)"
    --replace "static const uint32 FX_UBER_COVERAGE_TIME = 180$<SEMICOLON>" "#define FX_UBER_COVERAGE_TIME (${_qol_InstantCraft} ? 1u : 180u)")
# FreeCube: 2.7.7's materials (and gold) are currencies; items given to a recipe are still
# removed, or the cube would copy the item it changes.
# GemUpgrade, GemMax: SItemUpgradeJewel adds each rank's stats and unlocks rank 25's effect.
d3_patch_source("${_crafting}"
    --replace "                ptACDPlayer->ModifyCurrencyAmount(-nDeleteCount, eCurrency, GMR_CUBE_RECIPE, FALSE)$<SEMICOLON>"
              "                if (!${_qol_FreeCube}) ptACDPlayer->ModifyCurrencyAmount(-nDeleteCount, eCurrency, GMR_CUBE_RECIPE, FALSE)$<SEMICOLON>"
    --replace "            nUpgradeRanks = (flRandChance <= flUpgradeChance) ? 1 : 0$<SEMICOLON>"
              "            nUpgradeRanks = ${_qol_GemMax} ? Math::Max(150 - tACDItem.AttributesGetInt(ATTRIBUTE_JEWEL_RANK), 0) : (${_qol_GemUpgrade} || flRandChance <= flUpgradeChance) ? 1 : 0$<SEMICOLON>")
# GemUpgrade: the Urshi shows 100%, from the same function the server uses.
d3_patch_source("X/Common/Crafting/ItemCrafting.cpp"
    --replace "    if (nRiftLevel < 0 || nJewelRank >= 150)"
              "    if (${_qol_GemUpgrade} && nRiftLevel >= 0 && nJewelRank < 150) { return 1.0f$<SEMICOLON> } else if (nRiftLevel < 0 || nJewelRank >= 150)")
# AnySocket: any gem in any socket. A normal gem whose effects table has no row for the item
# gives no bonus there, instead of stopping the game (kept whatever the setting, for gems
# socketed while it was on).
d3_patch_source("X/Common/Items.cpp"
    --replace "    if (ItemIsJewel(tACDItemToSocket))"
              "    if (${_qol_AnySocket}) fFound = TRUE$<SEMICOLON> if (ItemIsJewel(tACDItemToSocket))"
    --replace "BOOL ItemRemoveSocketedItemAttributes(ActorCommonData & tACDItemToSocket, const ActorCommonData & tACDItemSocketedInto)"
              "static BOOL sD3ModGemHasEffect(GBID gbidGem, GBHandle hgbInto) { GBHandleList lstEffects(GBGetHandlePool())$<SEMICOLON> GBEnumerate(GB_SOCKETED_EFFECTS, lstEffects)$<SEMICOLON> BOOL bFound = FALSE$<SEMICOLON> POS pos = lstEffects.GetHeadPosition()$<SEMICOLON> while (pos && !bFound) { const GBHandle & hGB = lstEffects.GetNext(pos)$<SEMICOLON> const GameBalanceDefinition * pdefGB$<SEMICOLON> SocketedEffectsTableEntry * ptEffectDef = (SocketedEffectsTableEntry *)GBLockR(hGB, pdefGB, TRUE)$<SEMICOLON> bFound = ptEffectDef->gbidItemBeingSocketed == gbidGem && (ptEffectDef->gbidItemTypeSocketedInto == StringToGBID(\"All\") || ItemIsOfType(hgbInto, ptEffectDef->gbidItemTypeSocketedInto))$<SEMICOLON> GBUnlockR(pdefGB)$<SEMICOLON> } return bFound$<SEMICOLON> } static BOOL sD3ModRemoveSocketed(ActorCommonData &, const ActorCommonData &)$<SEMICOLON> BOOL ItemRemoveSocketedItemAttributes(ActorCommonData & a, const ActorCommonData & b) { if (ItemIsGem(a.hGB.gbid) && !ItemIsJewel(a.hGB.gbid) && !sD3ModGemHasEffect(a.hGB.gbid, b.hGB)) { return TRUE$<SEMICOLON> } return sD3ModRemoveSocketed(a, b)$<SEMICOLON> } static BOOL sD3ModRemoveSocketed(ActorCommonData & tACDItemToSocket, const ActorCommonData & tACDItemSocketedInto)"
    --replace "BOOL ItemAddSocketedItemAttributes(ActorCommonData & tACDItemToSocket, const ActorCommonData & tACDItemSocketedInto)"
              "static BOOL sD3ModAddSocketed(ActorCommonData &, const ActorCommonData &)$<SEMICOLON> BOOL ItemAddSocketedItemAttributes(ActorCommonData & a, const ActorCommonData & b) { if (ItemIsGem(a.hGB.gbid) && !ItemIsJewel(a.hGB.gbid) && !sD3ModGemHasEffect(a.hGB.gbid, b.hGB)) { return TRUE$<SEMICOLON> } return sD3ModAddSocketed(a, b)$<SEMICOLON> } static BOOL sD3ModAddSocketed(ActorCommonData & tACDItemToSocket, const ActorCommonData & tACDItemSocketedInto)")
# NoAchievementPopups, QuietStart: the client's handler for an awarded achievement: the banner
# (fanfare) and its console unlock note are skipped; the profile award above it still happens.
# src/mods/quiet_start.cpp decides and logs each award; SMSG_NEW_PLAYER tells it when each
# player joined, as QuietStart skips only the catch-up awarded in a player's first minute.
d3_patch_source("X/Client/Network/ClientMessageReceive.cpp"
    --replace "                        if (!(ptDef->m_flags & 0x500))"
              "                        int D3ModAchievementBanner(int, unsigned long long, const char *)$<SEMICOLON>@D3_PATCH_NEWLINE@                        if (!(ptDef->m_flags & 0x500) && D3ModAchievementBanner(ptPlayer->nPlayerIndex, (unsigned long long)idAchievement, ptDef->m_pszNameKey))"
    --replace "            CPlayerNewPlayer(*ptNewPlayerMsg, nControllerIndex)$<SEMICOLON>"
              "            CPlayerNewPlayer(*ptNewPlayerMsg, nControllerIndex)$<SEMICOLON> { void D3ModAchievementsOnJoin(int)$<SEMICOLON> D3ModAchievementsOnJoin(ptNewPlayerMsg->nPlayerIndex)$<SEMICOLON> }")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/quiet_start.cpp")
# Achievement repair (issue #182): older saves kept Solo Seasonal (set 1) awards under set 0, with
# their set-1 criteria already met, so the challenges stayed grey. sub_7100468fe0, run on the saved
# snapshot by the client and the server before loading it, first adds the missing set-1 records
# (src/mods/achievement_repair.cpp). Ours only; it adds nothing to a save without the problem.
d3_patch_source("X/Common/Achievements/Console/ConsoleAchievements.cpp"
    --replace "#include \"../../Protobuf/Achievements.pb.h\""
              "#include \"../../Protobuf/Achievements.pb.h\"@D3_PATCH_NEWLINE@void D3ModRepairAchievementSets(const OnlineService::AchievementsEngine::AchievementsStaticData *, D3::Achievements::Snapshot *)$<SEMICOLON>"
    --replace "extern \"C\" void sub_7100468fe0(const OnlineService::AchievementsEngine::AchievementsStaticData * ptStaticData, D3::Achievements::Snapshot * ptSnapshot) {"
              "extern \"C\" void sub_7100468fe0(const OnlineService::AchievementsEngine::AchievementsStaticData * ptStaticData, D3::Achievements::Snapshot * ptSnapshot) { D3ModRepairAchievementSets(ptStaticData, ptSnapshot)$<SEMICOLON>")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/achievement_repair.cpp")
# NoTargetBar: the console HUD's target bar (hp_bar_normal, _minion, _special and the rest),
# which the game already hides while a menu is open; it is hidden the same way.
d3_patch_source("X/Client/UserInterface/Interface/UIGame.cpp"
    --replace "        fDisplay = !Console::Screens::IsScreenSetOpen()$<SEMICOLON>"
              "        fDisplay = !Console::Screens::IsScreenSetOpen() && !${_qol_NoTargetBar}$<SEMICOLON>")
# NoHUD: the game hides its HUD, minimap and quest tracker while a menu is open and shows them
# again when it closes (sShowGameUI); with the setting on they stay hidden. A change made in
# Options shows when Options closes.
d3_patch_source("${_ui}/ConsoleScreenManager.cpp"
    --replace "    UI_GetWindowFromID( UIWND_CONSOLE_HUD ).SetActive( bShow )$<SEMICOLON>"
              "    const BOOL bD3ModShowHUD = bShow && !${_qol_NoHUD}$<SEMICOLON> UI_GetWindowFromID( UIWND_CONSOLE_HUD ).SetActive( bD3ModShowHUD )$<SEMICOLON>"
    --replace "    UI_GetWindowFromID( UIDLG_MINIMAP_ROOT ).SetActive( bShow )$<SEMICOLON>"
              "    UI_GetWindowFromID( UIDLG_MINIMAP_ROOT ).SetActive( bD3ModShowHUD )$<SEMICOLON>"
    --replace "    UI_GetWindowFromID( UISTACK_OBJHUD_MAINQUEST_REGION ).SetActive( bShow )$<SEMICOLON>"
              "    UI_GetWindowFromID( UISTACK_OBJHUD_MAINQUEST_REGION ).SetActive( bD3ModShowHUD )$<SEMICOLON>"
    --replace "    UI_GetWindowFromID( UISTACK_OBJHUD_SIDEQUEST_REGION ).SetActive( bShow )$<SEMICOLON>"
              "    UI_GetWindowFromID( UISTACK_OBJHUD_SIDEQUEST_REGION ).SetActive( bD3ModShowHUD )$<SEMICOLON>")
# A game that starts or loads shows the HUD from its layout without sShowGameUI, and the map
# turns the quest tracker back on, so with NoHUD the console HUD's per-frame update hides
# whichever of them is showing.
d3_patch_source_lines("${_ui}/UIConsoleHUD.cpp"
    [=[extern UIID UIWND_CONSOLE_HUD; BOOL PowerBuffIconDisplayDuration(]=]
    [=[extern UIID UIDLG_MINIMAP_ROOT, UISTACK_OBJHUD_MAINQUEST_REGION, UISTACK_OBJHUD_SIDEQUEST_REGION; extern UIID UIWND_CONSOLE_HUD; BOOL PowerBuffIconDisplayDuration(]=])
d3_patch_source_lines("${_ui}/UIConsoleHUD.cpp"
    [=[    uint32 dwFrameCount = sgtAppGlobals.dwFrameCounter;]=]
    "    uint32 dwFrameCount = sgtAppGlobals.dwFrameCounter;
    if (${_qol_NoHUD}) {
        for (const UIID * pid : { &UIWND_CONSOLE_HUD, &UIDLG_MINIMAP_ROOT, &UISTACK_OBJHUD_MAINQUEST_REGION, &UISTACK_OBJHUD_SIDEQUEST_REGION }) {
            if (UI_GetWindowFromID(*pid).IsActive()) {
                UI_GetWindowFromID(*pid).SetActive(FALSE);
            }
        }
    }")
# NoHitFlash (issue #133): no bright flash on actors that are hit, for photosensitive
# players. Every hit flash starts in RActorPlayHitFlash, from the attachments' HITFLASH trigger
# events; with no time left on either colour, RActorGfx.cpp draws the actor's normal colours.
# The hit's jitter, below in the same function, still plays.
d3_patch_source_lines("X/Client/RActors/RActors.cpp"
    "    ptRActor->flHitFlashAddDuration = flDurationAdd;"
    "    if (${_qol_NoHitFlash}) { flDurationAdd = 0.0f; flDurationMul = 0.0f; }
    ptRActor->flHitFlashAddDuration = flDurationAdd;")
# HoldRepeat (issue #155): the console marks a few movement skills "use at max range when
# held" (TAG_POWER_CONSOLE_USE_AT_MAX_RANGE_WHEN_HELD). Held past the globals' holdTime, such a
# skill fires once at full range in CPlayerConsoleProcessHeldButton, which then clears the
# hold, so it never repeats; a tap fires on release instead. With the tweak on, a successful
# hold fire leaves the hold in place, so the next held-button events fire it again whenever the
# game lets the power start (the same check that paces every other held skill), and the
# button's release, which would fire the tap's dash too, is swallowed. The flag is per
# controller and button and is dropped on a new press of that button (not its held events,
# which set the same down bit) and whenever the game clears the button's down bit.
d3_patch_source("X/Client/CPlayerInput.cpp"
    --replace "#include \"CPlayerInput.h\"" "#include \"CPlayerInput.h\"@D3_PATCH_NEWLINE@#include <stdio.h>")
d3_patch_source_lines("X/Client/CPlayerInput.cpp"
    "BOOL CPlayerConsoleProcessHeldButton(const BufferedInput & tInput)"
    "static uint32 sD3ModHoldFired[16];
static uint32 * sD3ModHoldFiredWord(const BufferedInput & tInput) { const uint32 c = (uint32)tInput.tBufControllerData.nControllerIndex; return c < 16 ? &sD3ModHoldFired[c] : NULL; }
static uint32 sD3ModHoldFiredBit(const BufferedInput & tInput) { return 1u << ((uint32)tInput.tBufControllerData.eInputButton & 31); }
static void sD3ModHoldFiredReset(const BufferedInput & tInput) { if (uint32 * p = sD3ModHoldFiredWord(tInput)) *p &= ~sD3ModHoldFiredBit(tInput); }
static void sD3ModHoldFiredMark(const BufferedInput & tInput) { if (uint32 * p = sD3ModHoldFiredWord(tInput)) *p |= sD3ModHoldFiredBit(tInput); }
static BOOL sD3ModHoldFiredIsMarked(const BufferedInput & tInput) { uint32 * p = sD3ModHoldFiredWord(tInput); return p && (*p & sD3ModHoldFiredBit(tInput)); }
static BOOL sD3ModHoldFiredTake(const BufferedInput & tInput) { uint32 * p = sD3ModHoldFiredWord(tInput); if (!p || !(*p & sD3ModHoldFiredBit(tInput))) return FALSE; *p &= ~sD3ModHoldFiredBit(tInput); return TRUE; }
BOOL CPlayerConsoleProcessHeldButton(const BufferedInput & tInput)")
d3_patch_source_lines("X/Client/CPlayerInput.cpp"
    "    if (bSet) ptControllingPlayer->tClientInfo.dwDownEventBits |="
    "    if (!bSet || tInput.eInputMsg == INPUTMSG_CONTROLLERBUTTONDOWN) sD3ModHoldFiredReset(tInput);
    if (bSet) ptControllingPlayer->tClientInfo.dwDownEventBits |=")
# Once a hold has dashed, a repeat waits quietly until the power can start (a charge back, the
# dash over) rather than asking and showing "requires a charge" for the rest of the hold.
d3_patch_source_lines("X/Client/CPlayerInput.cpp"
    "            Targeting::Console::TargetSetToGround(ptPlayer, tResolvedClick.tTarget, pdefPower);"
    "            Targeting::Console::TargetSetToGround(ptPlayer, tResolvedClick.tTarget, pdefPower);
            if (sD3ModHoldFiredIsMarked(tInput) && PowerACDCanStartPowerFailureReasons(*ptACDPlayer, AutoPowerDefinitionR(snoPower), NULL, FALSE, FALSE))
                return TRUE;")
d3_patch_source_lines("X/Client/CPlayerInput.cpp"
    [=[            if (CPlayerConsoleUseSkill(ptPlayer, tResolvedClick, FALSE, FALSE))
            {

                CPlayerInputClearHeldButton(tInput);
            }]=]
    [=[            if (CPlayerConsoleUseSkill(ptPlayer, tResolvedClick, FALSE, FALSE))
            {
                if (d3_mod_has("qol", "HoldRepeat"))
                {
                    sD3ModHoldFiredMark(tInput);
                    static int snD3ModHoldLogged = 0;
                    if (snD3ModHoldLogged < 40)
                    {
                        snD3ModHoldLogged++;
                        fprintf(stderr, "hold repeat: power %d fired while held (pad %d, button %d)\n", (int)snoPower, (int)tInput.tBufControllerData.nControllerIndex, (int)tInput.tBufControllerData.eInputButton);
                    }
                }
                else
                CPlayerInputClearHeldButton(tInput);
            }]=])
d3_patch_source_lines("X/Client/CPlayerInput.cpp"
    "            BOOL bHandled = CPlayerConsoleTryUseSkill(tInput);"
    "            BOOL bHandled = sD3ModHoldFiredTake(tInput) || CPlayerConsoleTryUseSkill(tInput);")
# CoopEffects: the low-effects mode is only ever turned on for a second local player
# (CPlayer.cpp's PlayersAddLocalPlayer), so its getter answers no while the tweak is on.
d3_patch_source("X/Client/Definitions/PreferencesDefinition.cpp"
    --replace "    return bLowFX$<SEMICOLON>"
              "    return bLowFX && !${_qol_CoopEffects}$<SEMICOLON>")
# MysticStoryOrder: the server hides town NPCs per player in NPCShouldBeHiddenForClient. A
# crafter's marker can be "hidden until unlocked", shown once its quest range is reached or
# the account has the crafter; since 2.x the Mystic is unlocked for the account from the
# start, so she stands in every town. In a story game the tweak hides her before Act V, and
# in Act V leaves it to her marker's quest range alone (not the account's unlock).
d3_patch_source("X/Server/SNPC.cpp"
    --replace "#include \"SNPC.h\"" "#include \"SNPC.h\"@D3_PATCH_NEWLINE@#include <stdio.h>@D3_PATCH_NEWLINE@#include \"../Common/Crafting/ItemCraftingSwig.h\"")
d3_patch_source_lines("X/Server/SNPC.cpp"
    [=[    if (eHirelingClass != HC_NONE)
    {

        Player * ptOwner = tACD.GetPetOwnerPlayer();]=]
    [=[    if (eHirelingClass == HC_NONE && d3_mod_has("qol", "MysticStoryOrder") && !GameIsOpenWorld() && NPCGetCrafterType(tACD) == CRAFTER_TYPE_MYSTIC)
    {
        const Act eD3ModAct = GameGetCurrentAct();
        static int32 snD3ModLogged = -2;
        if (snD3ModLogged != (int32)eD3ModAct * 4 + (bHideUntilUnlocked ? 2 : 0) + (snoQuestRangeUnlock != SNO_NONE ? 1 : 0))
        {
            snD3ModLogged = (int32)eD3ModAct * 4 + (bHideUntilUnlocked ? 2 : 0) + (snoQuestRangeUnlock != SNO_NONE ? 1 : 0);
            fprintf(stderr, "mystic story order: act %d, hidden until unlocked %d, quest range %d\n", (int)eD3ModAct, (int)bHideUntilUnlocked, (int)snoQuestRangeUnlock);
        }
        if (eD3ModAct >= ACT_1 && eD3ModAct < ACT_5)
            return TRUE;
        if (eD3ModAct == ACT_5 && bHideUntilUnlocked && snoQuestRangeUnlock != SNO_NONE)
            return !QuestRangeEvaluate(snoQuestRangeUnlock, NULL);
    }
    if (eHirelingClass != HC_NONE)
    {

        Player * ptOwner = tACD.GetPetOwnerPlayer();]=])

# NoAutosaveNotice: the last start-up screen drops its 600-tick (10-second) minimum: it closes
# as soon as the priority loading it covers is done (about half a second). Its window must
# still open, as its update is what moves the start-up on, but its contents (the text and
# the spinning save icon) are hidden.
d3_patch_source("${_ui}/UIConsoleStartupFlow.cpp"
    --replace "    tText.SetText(StringListFetch(\"ConsoleUI:AutosaveWarningScreenText_Switch\"), FALSE)$<SEMICOLON>"
              "    if (${_qol_NoAutosaveNotice}) UI_GetWindowFromID(UIIDCreate(\"Root.NormalLayer.Console_AutosaveWarning.LayoutRoot\")).SetActive(FALSE)$<SEMICOLON> else tText.SetText(StringListFetch(\"ConsoleUI:AutosaveWarningScreenText_Switch\"), FALSE)$<SEMICOLON>"
    --replace "    ::Console::UISaveIcon::ForceDraw(&vecIconCenter)$<SEMICOLON>"
              "    if (!${_qol_NoAutosaveNotice}) ::Console::UISaveIcon::ForceDraw(&vecIconCenter)$<SEMICOLON>"
    --replace "    if (CGameGetRealTicks() - sgtStartupFlowData.dwStartupScreenStartTicks > dwDelay &&"
              "    if (${_qol_NoAutosaveNotice} && sgtStartupFlowData.eStartupFlowScreen == AUTOSAVEWARNING_SCREEN) { dwDelay = 0$<SEMICOLON> } if (CGameGetRealTicks() - sgtStartupFlowData.dwStartupScreenStartTicks > dwDelay &&")
# AnySlot: armour and jewellery in any armour or jewellery slot (not the hands).
# NoUniqueEquip: wear more than one of a unique-equipped legendary, such as two of a ring.
# AutoPickup: walking over legendary and set items picks them up, like gold; AutoPickupAll: any
# item. Items the hero drops are marked so they stay on the ground.
d3_patch_source("X/Common/ActorInventory.cpp"
    --replace "    if (!ItemIsAllowedInSlot(tInvLoc.eSlot, pItemTypeDef))"
              "    if (!ItemIsAllowedInSlot(tInvLoc.eSlot, pItemTypeDef) && !(${_qol_AnySlot} && tInvLoc.eSlot >= SLOT_PLAYER_BODYSLOT_START && tInvLoc.eSlot < SLOT_PLAYER_BODYSLOT_END && tInvLoc.eSlot != SLOT_PLAYER_RIGHT_HAND && tInvLoc.eSlot != SLOT_PLAYER_LEFT_HAND && pItemTypeDef->eBodySlot1 >= SLOT_PLAYER_BODYSLOT_START && pItemTypeDef->eBodySlot1 < SLOT_PLAYER_BODYSLOT_END && pItemTypeDef->eBodySlot1 != SLOT_PLAYER_RIGHT_HAND && pItemTypeDef->eBodySlot1 != SLOT_PLAYER_LEFT_HAND))"
    --replace "    if (ItemIsUniqueEquipped(tACDItem))"
              "    if (!${_qol_NoUniqueEquip} && ItemIsUniqueEquipped(tACDItem))"
    --replace "        if (ItemIsUniqueEquipped(gbidItem))"
              "        if (!${_qol_NoUniqueEquip} && ItemIsUniqueEquipped(gbidItem))"
    --replace "                (gbidLinkedPowerOutter != GBID_NONE || gbidLinkedPowerInner != GBID_NONE))"
              "                !${_qol_NoUniqueEquip} && (gbidLinkedPowerOutter != GBID_NONE || gbidLinkedPowerInner != GBID_NONE))"
    --replace "        if (ItemIsAutoPickup(tACDItem))"
              "        if (ItemIsAutoPickup(tACDItem) || ${_qol_AutoPickupAll} || (${_qol_AutoPickup} && (ItemIsLegendary(tACDItem.hGB.gbid) || ItemIsSetItem(tACDItem.hGB.gbid))))")
d3_patch_source("${_ui}/UIConsoleInventoryFilters.cpp"
    --replace "    if (!ACDInventoryItemAllowedInThisSlotType(ptACDItem->hGB.gbid, eSlot)) return FALSE$<SEMICOLON>"
              "    if (!ACDInventoryItemAllowedInThisSlotType(ptACDItem->hGB.gbid, eSlot) && !(${_qol_AnySlot} && eSlot >= SLOT_PLAYER_BODYSLOT_START && eSlot < SLOT_PLAYER_BODYSLOT_END && eSlot != SLOT_PLAYER_RIGHT_HAND && eSlot != SLOT_PLAYER_LEFT_HAND && [&]() { for (int32 s = SLOT_PLAYER_BODYSLOT_START$<SEMICOLON> s < SLOT_PLAYER_BODYSLOT_END$<SEMICOLON> s++) { if (s != SLOT_PLAYER_RIGHT_HAND && s != SLOT_PLAYER_LEFT_HAND && ACDInventoryItemAllowedInThisSlotType(ptACDItem->hGB.gbid, (InventorySlotType)s)) { return true$<SEMICOLON> } } return false$<SEMICOLON> }())) return FALSE$<SEMICOLON>")
d3_patch_source("X/Common/ActorCommonData.cpp"
    --replace "            ItemIsAutoPickup(*ptACDItem) &&"
              "            (ItemIsAutoPickup(*ptACDItem) || (!ptACDItem->AttributesGetInt(ATTRIBUTE_NO_AUTO_PICKUP) && (${_qol_AutoPickupAll} || (${_qol_AutoPickup} && (ItemIsLegendary(ptACDItem->hGB.gbid) || ItemIsSetItem(ptACDItem->hGB.gbid)))))) &&"
    # AutoPickupAll: standing on common items with a full bag says nothing; legendary, set and
    # the game's own auto-pickup items (gold, globes) still say the bag is full.
    --replace "                if (eResponse != PICKUP_RESPONSE_OK && eResponse != PICKUP_RESPONSE_OWNED_BY_OTHER)"
              "                if (eResponse != PICKUP_RESPONSE_OK && eResponse != PICKUP_RESPONSE_OWNED_BY_OTHER && (ItemIsAutoPickup(*ptACDItem) || ItemIsLegendary(ptACDItem->hGB.gbid) || ItemIsSetItem(ptACDItem->hGB.gbid)))")

# D3_MOD_ANCIENTS (setting ancients) changes how legendary and set items roll ancient. All of
# the game's rolls (drops, Kadala, crafting, the cube) go through LootRollForAncientLegendary:
#   NoPrimals  ancients as normal, never primal ancient;
#   None       no ancients (so no primals either);
#   Ancient    every level-70 legendary and set item is ancient;
#   Primal     every level-70 legendary and set item is primal ancient.
set(D3_MOD_ANCIENTS "" CACHE STRING "Mod: ancient rolls (NoPrimals, None, Ancient, Primal); empty: the game's own")
if(D3_MOD_ANCIENTS AND NOT D3_MOD_ANCIENTS MATCHES "^(NoPrimals|None|Ancient|Primal)$")
    message(FATAL_ERROR "D3_MOD_ANCIENTS must be NoPrimals, None, Ancient or Primal, got '${D3_MOD_ANCIENTS}'")
endif()
# D3_MOD_ITEM_LEVEL=70 (setting item_level) makes monsters, chests and other world drops roll
# as if the area were that level (1 to 70): which items can drop, their stats and their level.
# Kadala, crafting and the cube keep their own levels.
set(D3_MOD_ITEM_LEVEL "" CACHE STRING "Mod: the level world drops roll at, 1 to 70 (empty: the area's level)")
if(D3_MOD_ITEM_LEVEL AND (NOT D3_MOD_ITEM_LEVEL MATCHES "^[0-9]+$" OR D3_MOD_ITEM_LEVEL LESS 1 OR D3_MOD_ITEM_LEVEL GREATER 70))
    message(FATAL_ERROR "D3_MOD_ITEM_LEVEL must be a level from 1 to 70, got '${D3_MOD_ITEM_LEVEL}'")
endif()
# D3_MOD_LOOT (setting loot) loosens the drop rules, comma-separated:
#   NoTormentGate      items marked Torment-only drop on every difficulty;
#   NoRestrictions     items kept for later acts, rifts, hardcore heroes or season unlocks
#                      drop anywhere;
#   KadalaLegendaries  every Kadala purchase is a legendary or set item.
set(D3_MOD_LOOT "" CACHE STRING "Mod: drop rules (NoTormentGate, NoRestrictions, KadalaLegendaries; comma-separated); empty for off")
string(REPLACE "," ";" _options "${D3_MOD_LOOT}")
foreach(_option IN LISTS _options)
    if(NOT _option MATCHES "^(NoTormentGate|NoRestrictions|KadalaLegendaries)$")
        message(FATAL_ERROR "D3_MOD_LOOT: unknown option '${_option}' (NoTormentGate, NoRestrictions, KadalaLegendaries)")
    endif()
endforeach()
set(_item_level "d3_mod_int(\"item_level\", 0)")
set(_no_restrictions "d3_mod_has(\"loot\", \"NoRestrictions\")")
set(_kadala "d3_mod_has(\"loot\", \"KadalaLegendaries\")")
d3_patch_source("X/Server/Loot/Loot.cpp"
    # Ancients. Ancient and Primal: after the level-70 and legendary checks, before the
    # ethereal and chance rolls.
    --replace "        if (idACDLooter != ACDID_INVALID && !tSpecifier.tLooteeParams.bDisablePrimalAncientDrops)"
              "        if (!d3_mod_has(\"ancients\", \"NoPrimals\") && idACDLooter != ACDID_INVALID && !tSpecifier.tLooteeParams.bDisablePrimalAncientDrops)"
    --replace "    if (GameIsSeasonal() && tSpecifier.tLooteeParams.nTieredLootRunLevel > 0 && NephalemRiftManager::RiftPlayerCount() == 1)"
              "    if (!d3_mod_has(\"ancients\", \"NoPrimals\") && GameIsSeasonal() && tSpecifier.tLooteeParams.nTieredLootRunLevel > 0 && NephalemRiftManager::RiftPlayerCount() == 1)"
    --replace "    if (tSpecifier.tLooteeParams.bDisableAncientDrops)"
              "    if (d3_mod_has(\"ancients\", \"None\") || tSpecifier.tLooteeParams.bDisableAncientDrops)"
    --replace "    if (sub_710050e910(tSpecifier.hGBItem.gbid))"
              "    if ((d3_mod_has(\"ancients\", \"Ancient\") || d3_mod_has(\"ancients\", \"Primal\")) && (ItemIsEquippableByPlayerOrHireling(tSpecifier.hGBItem.gbid) || sub_710050e910(tSpecifier.hGBItem.gbid))) { tSpecifier.eAncientRank = d3_mod_has(\"ancients\", \"Primal\") ? ANCIENT_RANK_PRIMAL_ANCIENT : ANCIENT_RANK_ANCIENT$<SEMICOLON> return$<SEMICOLON> } if (sub_710050e910(tSpecifier.hGBItem.gbid))"
    # Item level. The game raises legendaries rolled at 61 to 63 to 64; a chosen level stays.
    --replace "    if (tLooteeParams.nLevel <= 0)"
              "    if (${_item_level} > 0) tLooteeParams.nLevel = ${_item_level}$<SEMICOLON> if (tLooteeParams.nLevel <= 0)"
    --replace "            if (tLootee.tLooteeParams.nLevel >= 61 && tLootee.tLooteeParams.nLevel <= 63)"
              "            if (${_item_level} <= 0 && tLootee.tLooteeParams.nLevel >= 61 && tLootee.tLooteeParams.nLevel <= 63)"
    --replace "        if (tLooteeParams.nLevel >= 61 && tLooteeParams.nLevel <= 63)"
              "        if (${_item_level} <= 0 && tLooteeParams.nLevel >= 61 && tLooteeParams.nLevel <= 63)"
    # Loot rules.
    --replace "    if (!bDisableTormentCheck && (tItem.dwFlags & (1 << ITEM_TORMENT_ONLY_BIT)))"
              "    if (!d3_mod_has(\"loot\", \"NoTormentGate\") && !bDisableTormentCheck && (tItem.dwFlags & (1 << ITEM_TORMENT_ONLY_BIT)))"
    --replace "    if (tItem.eMinAct != ACT_INVALID && eCurrentAct != ACT_INVALID && tItem.eMinAct > eCurrentAct)"
              "    if (!${_no_restrictions} && tItem.eMinAct != ACT_INVALID && eCurrentAct != ACT_INVALID && tItem.eMinAct > eCurrentAct)"
    --replace "    if (tItem.dwFlags & (1 << ITEM_TIERED_LOOT_RUN_ONLY_BIT))"
              "    if (!${_no_restrictions} && (tItem.dwFlags & (1 << ITEM_TIERED_LOOT_RUN_ONLY_BIT)))"
    --replace "    if (!bIgnoreSeason && !sub_7100897970(tItem.gbid, ACDTryToGet(idACDLooter)))"
              "    if (!${_no_restrictions} && !bIgnoreSeason && !sub_7100897970(tItem.gbid, ACDTryToGet(idACDLooter)))"
    --replace "    BOOL bHardcore = FALSE$<SEMICOLON>" "    BOOL bHardcore = ${_no_restrictions} ? TRUE : FALSE$<SEMICOLON>"
    # KadalaLegendaries: only Kadala's purchases set bIgnoreClassLegendaryDropWeight. Her
    # treasure classes may pick one entry or roll each; both rolls are covered.
    --replace "                            float flChance = flNaturalChance$<SEMICOLON>"
              "                            float flChance = (${_kadala} && tLootee.tLooteeParams.bIgnoreClassLegendaryDropWeight) ? 1.0f : flNaturalChance$<SEMICOLON>"
    --replace "    BOOL bIsLegendary = sLootModifierIsLegendary(tLootDropModifier)$<SEMICOLON>"
              "    BOOL bIsLegendary = sLootModifierIsLegendary(tLootDropModifier)$<SEMICOLON> if (bIsLegendary && ${_kadala} && tLootee.tLooteeParams.bIgnoreClassLegendaryDropWeight) { flChance = 1.0f$<SEMICOLON> }")

# Shared hooks: decomp files that more than one mod needs are patched once here, to
# call src/mods/hooks.cpp, which calls each mod in D3_SHARED_HOOKS.
if(D3_SHARED_HOOKS)
    d3_patch_source("X/Server/SPlayer.cpp"
        --replace "    ServerUpdateWasCalled(ptServerPlayerGlobals->tPlayerUpdateData)$<SEMICOLON>"
                  "    ServerUpdateWasCalled(ptServerPlayerGlobals->tPlayerUpdateData)$<SEMICOLON> { void D3ModServerUpdate()$<SEMICOLON> D3ModServerUpdate()$<SEMICOLON> }")
    d3_patch_source("X/Common/Definitions/GameBalanceDefinition.cpp"
        --replace "        GBHeader * ptHeader = (GBHeader *)((uint8 *)pTable + i * nSize)$<SEMICOLON>"
                  "        if (i == 0) { void D3ModExtendGameBalance(GameBalanceDefinition *, int32 &, void *&)$<SEMICOLON> D3ModExtendGameBalance(pdefGB, nCount, pTable)$<SEMICOLON> } GBHeader * ptHeader = (GBHeader *)((uint8 *)pTable + i * nSize)$<SEMICOLON>")
    d3_patch_source("X/Common/Definitions/StringListDefinition.cpp"
        --replace "static LPCSTR sStringListFetchInternal(const SNO snoStringList, const CHAR * szLabel, BOOL & fFound) {"
                  "LPCSTR D3ModString(SNO, LPCSTR)$<SEMICOLON> static LPCSTR sStringListFetchInternal(const SNO snoStringList, const CHAR * szLabel, BOOL & fFound) { if (LPCSTR szMod = D3ModString(snoStringList, szLabel)) { fFound = TRUE$<SEMICOLON> return szMod$<SEMICOLON> }")
    set(_hook_defs)
    foreach(_mod IN LISTS D3_SHARED_HOOKS)
        list(APPEND _hook_defs "D3_HOOK_${_mod}=1")
    endforeach()
    list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/hooks.cpp")
    set_source_files_properties("${PROJECT_SOURCE_DIR}/src/mods/hooks.cpp" PROPERTIES COMPILE_DEFINITIONS "${_hook_defs}")
endif()

# Enemy nameplates: the PC version uses Blizzard's Exo (ExocetLight) font. Optional switch.
d3_patch_source_lines("X/Client/UserInterface/Interface/UIGame.cpp"
    [=[    tTextMonsterHPBar.SetText(usName, FALSE);]=]
    [=[    tTextMonsterHPBar.SetText(usName, FALSE);
    {
        // Remember the layout's own fonts, so turning PC Fonts off puts them back.
        static SNO s_snoNameFont = SNO_NONE, s_snoAffixFont = SNO_NONE;
        const SNO snoExo = GlobalSNOGet(GLOBALSNO_FONT_EXOCETLIGHT);
        if (s_snoNameFont == SNO_NONE && tTextMonsterHPBar.GetFont() != snoExo) s_snoNameFont = tTextMonsterHPBar.GetFont();
        if (s_snoAffixFont == SNO_NONE && tTextMonsterAffixes.GetFont() != snoExo) s_snoAffixFont = tTextMonsterAffixes.GetFont();
        if (d3_mod_on("pc_fonts")) {
            tTextMonsterHPBar.SetFont(snoExo);
            tTextMonsterAffixes.SetFont(snoExo);
        } else {
            if (s_snoNameFont != SNO_NONE) tTextMonsterHPBar.SetFont(s_snoNameFont);
            if (s_snoAffixFont != SNO_NONE) tTextMonsterAffixes.SetFont(s_snoAffixFont);
        }
    }]=])

# PC-style corner info (src/mods/mod_rows.h): location, difficulty + level, clock, top right.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleHUD.cpp"
    [=[                    UpdateBuffs(ptPlayer);]=]
    [=[                    UpdateBuffs(ptPlayer);
    static UIID s_idCorner = GetUIIDNone();
    static UIID s_idCornerInfo = GetUIIDNone();
    if (d3_mod_on("pcf_corner_info") && !GameIsPaused() && !GameIsSoftPaused() &&
        !(UI_TestID(UIWND_PAUSE_CONSOLE) && UI_GetWindowFromID(UIWND_PAUSE_CONSOLE).IsActive()) &&
        UI_GetControllerFocus() != UILIST_PAUSE_CONSOLE) {
        if (!UI_TestID(s_idCorner) || !UI_TestID(s_idCornerInfo)) {
            const UIID idRoot = cgUIIDNormalLayer;
            Rect2D rectRoot;
            UI_GetWindowFromID(idRoot).GetWindowRect(rectRoot);
            const float x = rectRoot.Width() > 100 ? rectRoot.right - 318.0f : 1602.0f;
            const float y = rectRoot.Height() > 100 ? rectRoot.top + 2.0f : 2.0f;
            TextCreationParams tParams(UIT_TEXT, "d3modcorner", idRoot);
            tParams.snoFont = GlobalSNOGet(GLOBALSNO_FONT_EXOCETLIGHT);
            tParams.nFontSize = 11;
            tParams.eJustifyHorizontal = UIJH_RIGHT;
            tParams.rgbaDropShadow = RGBAColor(0, 0, 0, 255);
            tParams.fUseDropShadow = TRUE;
            s_idCorner = CreateControl<UIText, TextCreationParams>(tParams, Vector2D(x + 1.0f, y), Vector2D(300.0f, 26.0f));
            TextCreationParams tInfo(UIT_TEXT, "d3modcornerinfo", idRoot);
            tInfo.snoFont = GlobalSNOGet(GLOBALSNO_FONT_SANS_SERIF);
            tInfo.nFontSize = 9;
            tInfo.eJustifyHorizontal = UIJH_RIGHT;
            tInfo.rgbaDropShadow = RGBAColor(0, 0, 0, 255);
            tInfo.fUseDropShadow = TRUE;
            s_idCornerInfo = CreateControl<UIText, TextCreationParams>(tInfo, Vector2D(x, y + 15.0f), Vector2D(300.0f, 26.0f));
            D3ModCornerSetIds(s_idCorner, s_idCornerInfo);
        }
        CRefString sArea;
        const SNO snoArea = RActorGetLevelArea(LocalPlayerRActorGet());
        if (snoArea != SNO_NONE) sArea = LevelAreaGetLocalizedName(snoArea);
        static const char * const kDifficulties[] = {"Normal", "Hard", "Expert", "Master"};
        const int nDiff = (int)GameGetHandicapLevel();
        CRefString sDiff;
        if (nDiff >= 0 && nDiff < 4) sDiff = kDifficulties[nDiff];
        else {
            static const struct { int value; const char * symbol; } kRoman[] = {
                {1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"},
                {100, "C"}, {90, "XC"}, {50, "L"}, {40, "XL"},
                {10, "X"}, {9, "IX"}, {5, "V"}, {4, "IV"}, {1, "I"},
            };
            int nTorment = nDiff - 3;
            if (nTorment < 0) nTorment = 0;
            if (nTorment > 3999) nTorment = 3999;
            char szRoman[64];
            szRoman[0] = 0;
            for (const auto & digit : kRoman)
            {
                while (nTorment >= digit.value)
                {
                    strcat(szRoman, digit.symbol);
                    nTorment -= digit.value;
                }
            }
            sDiff = CRefString().Format("Torment %s", szRoman);
        }
        struct tm tNow;
        time_t tRaw = time(NULL);
#ifdef _WIN32
        localtime_s(&tNow, &tRaw);
#else
        localtime_r(&tRaw, &tNow);
#endif
        char szTime[16];
        strftime(szTime, sizeof szTime, "%H:%M", &tNow);
        if (UI_TestID(s_idCorner)) {
            UIText & tCorner = UI_GetTextFromID(s_idCorner);
            tCorner.SetText(sArea, FALSE);
            tCorner.SetTextColor(crgbaWhite);
            tCorner.SetIgnoresClipping(TRUE);
            tCorner.SetActive(TRUE);
        }
        if (UI_TestID(s_idCornerInfo)) {
            UIText & tInfo = UI_GetTextFromID(s_idCornerInfo);
            char szTimeShown[32];
            snprintf(szTimeShown, sizeof szTimeShown, "%s", szTime);
            if (d3_mod_on("pcf_corner_show_time")) {
                if (d3_mod_str("pcf_corner_time_format")[0] == '1') {
                    const int32 nHour = atoi(szTime), nMinute = atoi(szTime + 3);
                    const int32 n12 = nHour % 12 == 0 ? 12 : nHour % 12;
                    snprintf(szTimeShown, sizeof szTimeShown, "%d:%02d %s", n12, nMinute,
                             nHour >= 12 ? "PM" : "AM");
                }
                tInfo.SetText(CRefString().Format("%s (%d) %s", sDiff.str(),
                                                  GameGetMonsterLevel(), szTimeShown), FALSE);
            } else {
                tInfo.SetText(CRefString().Format("%s (%d)", sDiff.str(),
                                                  GameGetMonsterLevel()), FALSE);
            }
            const RGBAColor rgbaGold = FontGetColorForFontSpecifier(FONTCOLOR_PALEYELLOW, FALSE);
            tInfo.SetTextColor(RGBAColor(rgbaGold.r, (uint8)((rgbaGold.g + 255) / 2),
                                         (uint8)((rgbaGold.b + 255) / 2), 255));
            tInfo.SetIgnoresClipping(TRUE);
            tInfo.SetActive(TRUE);
        }
    } else {
        if (UI_TestID(s_idCorner)) UI_GetWindowFromID(s_idCorner).SetActive(FALSE);
        if (UI_TestID(s_idCornerInfo)) UI_GetWindowFromID(s_idCornerInfo).SetActive(FALSE);
    }]=])

list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/hud_corner.cpp")

# Hide the corner info while the console pause menu is open; the HUD update stops then.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsolePause.cpp"
    [=[#include "../../../Sigma/RGBAColor.h"]=]
    [=[#include "../../../Sigma/RGBAColor.h"
extern "C" void D3ModCornerShow(BOOL);]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsolePause.cpp"
    [=[    ::Console::Screens::ShowModalDialog(nControllerIndex, UIWND_PAUSE_CONSOLE, TRUE, UIWND_CONSOLE_UIRACTOR_ROOT);]=]
    [=[    ::Console::Screens::ShowModalDialog(nControllerIndex, UIWND_PAUSE_CONSOLE, TRUE, UIWND_CONSOLE_UIRACTOR_ROOT);
    D3ModCornerShow(FALSE);]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsolePause.cpp"
    [=[    ::Console::Screens::CloseModalDialog(UIWND_PAUSE_CONSOLE);]=]
    [=[    ::Console::Screens::CloseModalDialog(UIWND_PAUSE_CONSOLE);
    D3ModCornerShow(TRUE);]=])

# Hide the corner info for any console menu: refresh after modal dialog and screen set changes.
d3_patch_source_lines("X/Client/UserInterface/Console/ConsoleScreenManager.cpp"
    [=[#include "ConsoleScreenManager.h"]=]
    [=[#include "ConsoleScreenManager.h"
extern "C" void D3ModCornerRefresh();]=])
d3_patch_source_lines("X/Client/UserInterface/Console/ConsoleScreenManager.cpp"
    [=[    UI_GetWindowFromID( idDialog ).SetActive( TRUE );]=]
    [=[    UI_GetWindowFromID( idDialog ).SetActive( TRUE );
    D3ModCornerRefresh();]=])
d3_patch_source_lines("X/Client/UserInterface/Console/ConsoleScreenManager.cpp"
    [=[        UI_GetWindowFromID( idDialog ).SetActive( FALSE );]=]
    [=[        UI_GetWindowFromID( idDialog ).SetActive( FALSE );
        D3ModCornerRefresh();]=])
d3_patch_source_lines("X/Client/UserInterface/Console/ConsoleScreenManager.cpp"
    [=[        gptScreenManagerData->m_listModalDialogInfoStack.RemoveTail();
    }
}]=]
    [=[        gptScreenManagerData->m_listModalDialogInfoStack.RemoveTail();
    }
    D3ModCornerRefresh();
}]=])
d3_patch_source_lines("X/Client/UserInterface/Console/ConsoleScreenManager.cpp"
    [=[    gptScreenManagerData->m_ptCurrentScreenSet->OpenToScreen( idScreen, nControllerOpening );]=]
    [=[    gptScreenManagerData->m_ptCurrentScreenSet->OpenToScreen( idScreen, nControllerOpening );
    D3ModCornerRefresh();]=])
d3_patch_source_lines("X/Client/UserInterface/Console/ConsoleScreenManager.cpp"
    [=[    Console::Screens::ShowButtonLegend( FALSE );]=]
    [=[    Console::Screens::ShowButtonLegend( FALSE );
    D3ModCornerRefresh();]=])

# Skills menu keybindings use the same plain-text Xbox button names as the skill bar.
d3_patch_source_lines("X/Client/UserInterface/Console/UISkillsConsole.cpp"
    [=[#include "../Controls/UITextControl.h"]=]
    [=[#include "../Controls/UITextControl.h"
extern "C" CRefString D3ModSkillIconName(const char *);]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UISkillsConsole.cpp"
    [=[        tTxtKeybinding.SetText(Controller::GetActionButtonIconName(nSlot, ptPlayer, TRUE), FALSE);]=]
    [=[        tTxtKeybinding.SetText(D3ModSkillIconName(Controller::GetActionButtonIconName(nSlot, ptPlayer, TRUE).str()).str(), FALSE);]=])

# Anointed item level (src/mods/mod_rows.h): show the real required level in parentheses when
# the Altar of Rites power lowers it to 1.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleInventoryViewUtilities.cpp"
    [=[        int32 nLevel = ItemGetLevelRequirement(tACDItem.hGB.gbid, &tACDItem, FALSE);
        if (nLevel > 0)]=]
    [=[        int32 nLevel = ItemGetLevelRequirement(tACDItem.hGB.gbid, &tACDItem, FALSE);
        const int32 nRawLevel = nLevel;
        if (nLevel > 0)]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleInventoryViewUtilities.cpp"
    [=[            sText = LocalizedSprintf(StringListFetch(sLabel.str()).str(), UnicodeText::FormatNumber(nLevel, TRUE, FNS_NORMAL, FALSE).str(), NULL);]=]
    [=[            sText = LocalizedSprintf(StringListFetch(sLabel.str()).str(), UnicodeText::FormatNumber(nLevel, TRUE, FNS_NORMAL, FALSE).str(), NULL);
            if (d3_mod_on("anointed_item_level") && nLevel == 1 && nRawLevel > 1)
                sText = CRefString().Format("%s {c:ffffffff}(%d)", sText.str(), nRawLevel);]=])

# Anointed level in the inventory detail/tooltip as well as the list row.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleInventoryViewUtilities.cpp"
    [=[    int32 nRequiredLevel = ItemGetLevelRequirement(ptACDItem->GetGBHandle().gbid, ptACDItem, FALSE);]=]
    [=[    int32 nRequiredLevel = ItemGetLevelRequirement(ptACDItem->GetGBHandle().gbid, ptACDItem, FALSE);
    const int32 nRawDetailLevel = nRequiredLevel;]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleInventoryViewUtilities.cpp"
    [=[        sRequiredLevel = LocalizedSprintf(
            StringListFetch("ConsoleInventory:ItemRequiredLevel").str(),
            UnicodeText::FormatNumber(nRequiredLevel, TRUE, FNS_NORMAL, FALSE).str(), NULL);]=]
    [=[        sRequiredLevel = LocalizedSprintf(
            StringListFetch("ConsoleInventory:ItemRequiredLevel").str(),
            UnicodeText::FormatNumber(nRequiredLevel, TRUE, FNS_NORMAL, FALSE).str(), NULL);
        if (d3_mod_on("anointed_item_level") && nRequiredLevel == 1 && nRawDetailLevel > 1)
            sRequiredLevel += CRefString().Format(" {c:ffffffff}(%d)", nRawDetailLevel);]=])

# PC Fonts: floating damage numbers and pickup text in the game's third font (Serif).
d3_patch_source_lines("X/Client/CPlayer.cpp"
    [=[    return GlobalSNOGet(GLOBALSNO_FONT_SANS_SERIF);  // Inference: both font sizes use GLOBALSNO_FONT_SANS_SERIF in surviving Switch code.]=]
    [=[    return GlobalSNOGet(d3_mod_on("pc_fonts") ? GLOBALSNO_FONT_SERIF : GLOBALSNO_FONT_SANS_SERIF);]=])
d3_patch_source_lines("X/Client/CPlayer.cpp"
    [=[    nFontSize = 14;
    return GlobalSNOGet(GLOBALSNO_FONT_SANS_SERIF);]=]
    [=[    nFontSize = 14;
    return GlobalSNOGet(d3_mod_on("pc_fonts") ? GLOBALSNO_FONT_SERIF : GLOBALSNO_FONT_SANS_SERIF);]=])

# PC Fonts: the on-floor item name is an RActorTag whose font is reset every update.
d3_patch_source_lines("X/Client/UserInterface/Interface/UIGame.cpp"
    [=[    tTag.SetFont(GlobalSNOGet(CWorldIsRetro() ? cgeDefaultFontForRetroText : cgeDefaultFontForInGameText));]=]
    [=[    tTag.SetFont(GlobalSNOGet(CWorldIsRetro() ? cgeDefaultFontForRetroText : (d3_mod_on("pc_fonts") ? GLOBALSNO_FONT_SERIF : cgeDefaultFontForInGameText)));]=])

# PC Fonts: all in-world nameplates/prompts (NPC names, items, containers, shrine tags).
# Same-string SetText early-outs without re-layout, so a nameplate laid out in the old
# font keeps its old rect after a live PC Fonts toggle and wider serif glyphs clip at
# both edges; clear the text once when the font actually changes so the following
# SetText re-measures with the new font.
d3_patch_source_lines("X/Client/UserInterface/Interface/UIGame.cpp"
    [=[            tText.SetFont(GlobalSNOGet(CWorldIsRetro() ? cgeDefaultFontForRetroText : cgeDefaultFontForInGameText));]=]
    [=[            const SNO snoPrevNameplateFont = tText.GetFont();
            tText.SetFont(GlobalSNOGet(CWorldIsRetro() ? cgeDefaultFontForRetroText : (d3_mod_on("pc_fonts") ? GLOBALSNO_FONT_SERIF : cgeDefaultFontForInGameText)));
            if (tText.GetFont() != snoPrevNameplateFont) tText.SetText("", FALSE);]=])
d3_patch_source_lines("X/Client/UserInterface/Interface/UIGame.cpp"
    [=[            TextRenderProperties tProps(GlobalSNOGet(cgeDefaultFontForInGameText), FONT_DEFAULT_SIZE, 1.0f, 1.0f);]=]
    [=[            TextRenderProperties tProps(GlobalSNOGet(d3_mod_on("pc_fonts") ? GLOBALSNO_FONT_SERIF : cgeDefaultFontForInGameText), FONT_DEFAULT_SIZE, 1.0f, 1.0f);]=])
# Issue 309: the 2.6.2 server took Kanai's Cube slots 0-2 only, so a power put in 2.7.7's fourth
# slot (Shades of the Nephalem theme, ATTRIBUTE_FOURTH_KANAIS_CUBE_SLOT) was dropped before
# sub_7100506d10's slot-3 check could allow it. Saved data and loadouts already hold four.
d3_patch_source_lines("X/Server/Network/ServerMessageReceive.cpp"
    [=[            if ((uint32)ptMessage->nSlot > 2)]=]
    [=[            if ((uint32)ptMessage->nSlot > 3)]=])
# Issue 303: 2.7.7's three countdown messages (Echoing Nightmare close, uber realm close, and the
# script-driven warning countdown that Visions of Enmity uses for "The Vision Ends In:") had no
# client case in the 2.6.2-based dispatcher, so the client dropped them. Cases as in the 2.7.7
# Switch client (0x71002bfac8, 0x71002c049c, 0x71002bfdbc): same Show call and closing-tick store
# as SMSG_GREED_REALM_CLOSING, with their own string keys.
d3_patch_source_lines("X/Client/Network/ClientMessageReceive.cpp"
    [=[    case SMSG_FORCE_UI_RESET:
        UI_Reset(false);]=]
    [=[    case SMSG_SWARM_RIFT_CLOSING:
        {
            IntDataMessage * ptMessage = (IntDataMessage *)pMessage;
            CRefString sDisplay = StringListFetch("General:SwarmRiftClosesWarning");
            uint32 dwEndTime = (uint32)ptMessage->nData;
            if (dwEndTime > CGameGetPredictedServerTime())
            {
                UICountDown::Show((dwEndTime - CGameGetPredictedServerTime()) / 60.0f, sDisplay.str(), NULL, NULL, FALSE, FALSE, SNO_NONE);
                CGameGet().ptUIGlobals->dwRiftClosingTick = dwEndTime;
            }
        }
        break;

    case SMSG_UBER_BOSS_WORLD_CLOSING:
        {
            UberBosssClosingMessage * ptMessage = (UberBosssClosingMessage *)pMessage;
            char szKey[64] = "General:UberBossWorldClosesWarning";
            {
                char szDigits[12];
                int nDigits = 0;
                uint32 dwIndex = (uint32)ptMessage->unk_0c;
                do { szDigits[nDigits++] = (char)('0' + dwIndex % 10); dwIndex /= 10; } while (dwIndex != 0 && nDigits < 11);
                size_t nLength = 0;
                while (szKey[nLength] != 0) ++nLength;
                while (nDigits > 0 && nLength < sizeof(szKey) - 1) szKey[nLength++] = szDigits[--nDigits];
                szKey[nLength] = 0;
            }
            CRefString sDisplay = StringListFetch(szKey);
            uint32 dwEndTime = (uint32)ptMessage->unk_08;
            if (dwEndTime > CGameGetPredictedServerTime())
            {
                UICountDown::Show((dwEndTime - CGameGetPredictedServerTime()) / 60.0f, sDisplay.str(), NULL, NULL, FALSE, FALSE, SNO_NONE);
                CGameGet().ptUIGlobals->dwRiftClosingTick = dwEndTime;
            }
        }
        break;

    case SMSG_WARNING_COUNTDOWN_NOTIFY:
        {
            WarningCountdownNotificationMessage tMessage = *(WarningCountdownNotificationMessage *)pMessage;
            tMessage.unk_0c[sizeof(tMessage.unk_0c) - 1] = 0;
            uint32 dwEndTime = (uint32)tMessage.unk_08;
            if (dwEndTime > CGameGetPredictedServerTime())
            {
                CRefString sDisplay = StringListFetch(tMessage.unk_0c);
                UICountDown::Show((dwEndTime - CGameGetPredictedServerTime()) / 60.0f, sDisplay.str(), NULL, NULL, FALSE, FALSE, SNO_NONE);
                CGameGet().ptUIGlobals->dwRiftClosingTick = dwEndTime;
            }
        }
        break;

    case SMSG_FORCE_UI_RESET:
        UI_Reset(false);]=])
# Shrine/pool reflection tags use serif at size 12 when PC Fonts is on
# (serif 16 renders much larger than sans-serif 16, as in the world-label fix below).
d3_patch_source_lines("X/Client/Network/ClientMessageReceive.cpp"
    [=[                        UIGame::AddTagToACD(idACDShrine, sUIControlName, sText, GlobalSNOGet(GLOBALSNO_FONT_SANS_SERIF), 16, crgbaWhite, crgbaBlack, SHRINE_TEXT_DURATION, 0.0f);]=]
    [=[                        UIGame::AddTagToACD(idACDShrine, sUIControlName, sText, GlobalSNOGet(d3_mod_on("pc_fonts") ? GLOBALSNO_FONT_SERIF : GLOBALSNO_FONT_SANS_SERIF), (d3_mod_on("pc_fonts") ? 12 : 16), crgbaWhite, crgbaBlack, SHRINE_TEXT_DURATION, 0.0f);]=])
d3_patch_source_lines("X/Client/Network/ClientMessageReceive.cpp"
    [=[                    UIGame::AddTagToACD(idACDShrine, sUIControlName, sText, GlobalSNOGet(GLOBALSNO_FONT_SANS_SERIF), 16, crgbaWhite, crgbaBlack, SHRINE_TEXT_DURATION, 0.0f);]=]
    [=[                    UIGame::AddTagToACD(idACDShrine, sUIControlName, sText, GlobalSNOGet(d3_mod_on("pc_fonts") ? GLOBALSNO_FONT_SERIF : GLOBALSNO_FONT_SANS_SERIF), (d3_mod_on("pc_fonts") ? 12 : 16), crgbaWhite, crgbaBlack, SHRINE_TEXT_DURATION, 0.0f);]=])

# PC Fonts: Serif's size 16 maps to a much larger glyph set than SansSerif's 16 in the
# primary world-label path; use a smaller size so labels keep their original scale.
d3_patch_source_lines("X/Client/UserInterface/Interface/UIGame.cpp"
    [=[    tTag.SetFont(GlobalSNOGet(CWorldIsRetro() ? cgeDefaultFontForRetroText : (d3_mod_on("pc_fonts") ? GLOBALSNO_FONT_SERIF : cgeDefaultFontForInGameText)));]=]
    [=[    tTag.SetFont(GlobalSNOGet(CWorldIsRetro() ? cgeDefaultFontForRetroText : (d3_mod_on("pc_fonts") ? GLOBALSNO_FONT_SERIF : cgeDefaultFontForInGameText)));
    if (d3_mod_on("pc_fonts") && !CWorldIsRetro()) tTag.SetFontSize(12);]=])
# Item labels: show ground item names as text instead of icons when the item_labels setting is on.
d3_patch_source_lines("X/Client/CPlayer.cpp"
    [=[    ptCPlayerGlobals->tItemPickup.nItemTextCount = 0;

    uint32 dwGameServerTime = CGameGetPredictedServerTime();]=]
    [=[    if (d3_mod_on("item_labels")) flAlpha = 1.0f;
    ptCPlayerGlobals->tItemPickup.nItemTextCount = 0;

    uint32 dwGameServerTime = CGameGetPredictedServerTime();]=])
d3_patch_source_lines("X/Client/CPlayer.cpp"
    [=[        tItemTag.SetItemOwnerIndex(tItem.nPlayerOwnerIndex);]=]
    [=[        tItemTag.SetItemOwnerIndex(tItem.nPlayerOwnerIndex);

        if (d3_mod_on("item_labels") && tItemTag.GetID() != CGameGet().ptCPlayerGlobals->tItemPickup.idHighlightedTag)
        {
            if (d3_mod_on("pc_fonts")) { tItemTag.SetFont(GlobalSNOGet(GLOBALSNO_FONT_SERIF)); tItemTag.SetFontSize(12); }  // Native authored entry at prompt size (no smaller Serif size is authored)
            else { tItemTag.SetFont(GlobalSNOGet(GLOBALSNO_FONT_SANS_SERIF)); tItemTag.SetFontSize(12); }  // Default font at prompt size unless PC Fonts is on
            tItemTag.SetDrawIcon(FALSE);
            tItemTag.UIWindow::SetTextureFrame(ImageTextureFrame(GlobalSNOGet(GLOBALSNO_TEXTURE_ITEM_TAG), -1));  // Prompt-style gradient plate as window background
            tItemTag.SetStereoDepth(1.0f);
            RActor * ptRActor = RActorTryToGet(tItem.idRActor);
            ActorCommonData * ptACDItem = ptRActor ? ACDTryToGet(ptRActor->idACD) : NULL;
            if (ptACDItem)
            {
                // Cache the computed name per tag slot (ACD + identified + gold amount),
                // so steady-state labels do not rebuild display-name strings every frame.
                static ACDID s_auiLabelACD[MAX_DISPLAYED_ITEM_TEXTS];
                static BOOL s_abLabelIdentified[MAX_DISPLAYED_ITEM_TEXTS];
                static int32 s_anLabelGold[MAX_DISPLAYED_ITEM_TEXTS];
                static BOOL s_abLabelInit[MAX_DISPLAYED_ITEM_TEXTS];
                static CRefString s_asLabelName[MAX_DISPLAYED_ITEM_TEXTS];
                const BOOL bIdentified = !ItemIsUnidentified(*ptACDItem);
                const int32 nGoldAmount = ItemIsGold(*ptACDItem) ? ptACDItem->AttributesGetInt(ATTRIBUTE_GOLD) : 0;
                const BOOL bUseCache = nItemIndex >= 0 && nItemIndex < MAX_DISPLAYED_ITEM_TEXTS;
                CRefString sLabel;
                if (bUseCache && s_abLabelInit[nItemIndex] && s_auiLabelACD[nItemIndex] == ptACDItem->id &&
                    s_abLabelIdentified[nItemIndex] == bIdentified && s_anLabelGold[nItemIndex] == nGoldAmount)
                {
                    sLabel = s_asLabelName[nItemIndex];
                }
                else
                {
                    if (ItemIsGold(*ptACDItem))
                    {
                        CRefString usGoldAmount = UnicodeText::FormatNumber(nGoldAmount, TRUE, FNS_NORMAL, 0);
                        sLabel = LocalizedSprintf(StringListFetch(GlobalSNOGet(GLOBALSNO_STRINGLIST_GENERAL), "GoldFormat"), usGoldAmount.str(), NULL);
                    }
                    else sLabel = ItemGetDisplayName(*ptACDItem, TRUE, FALSE, FALSE, TRUE);  // Unidentified items show the vanilla base type name in quality colour
                    if (bUseCache)
                    {
                        s_auiLabelACD[nItemIndex] = ptACDItem->id;
                        s_abLabelIdentified[nItemIndex] = bIdentified;
                        s_anLabelGold[nItemIndex] = nGoldAmount;
                        s_asLabelName[nItemIndex] = sLabel;
                        s_abLabelInit[nItemIndex] = TRUE;
                    }
                }
                tItemTag.SetText(sLabel.str(), FALSE);
            }
        }
        else { tItemTag.SetFont(GlobalSNOGet(GLOBALSNO_FONT_SANS_SERIF)); tItemTag.SetFontSize(16); tItemTag.SetDrawIcon(TRUE); tItemTag.SetText("", FALSE); tItemTag.UIWindow::SetTextureFrame(tFrame); }  // Labels off: clear text, restore icon background (SetAllTextureFrames early-outs on an unchanged frame)]=])

# Ground item labels need text mode. SetDrawIcon is declared in UIItemTagControl.h
# but never defined in the decomp; supply it, declare the text-measure helper in this TU,
# compute rectUICText at submit time, and switch tags to text with the item name in sUpdateItemTag.
d3_patch_source_lines("X/Client/UserInterface/Controls/UIItemTagControl.cpp"
    [=[inline void UIItemTag::sInit()  // line 30]=]
    [=[void UIItemTag::SetDrawIcon(const BOOL bDrawIcon) { m_fDrawIcon = bDrawIcon; }

inline void UIItemTag::sInit()  // line 30]=])
d3_patch_source_lines("X/Client/CPlayer.cpp"
    [=[static void sSubmitItemText(
    const RActorID idRActor,]=]
    [=[void FontStringGetRenderedSizeUIC(const TextRenderProperties &, const FormattedText &, Vector2D &);

// Label filters default on: unset counts as shown, "-" counts as off.
static BOOL sItemLabelFilterOn(const char * szName)
{
    const char * sz = d3_mod_str(szName);
    return !*sz || d3_mod_on(szName);
}

static void sSubmitItemText(
    const RActorID idRActor,]=])
d3_patch_source_lines("X/Client/CPlayer.cpp"
    [=[            tNewItem.rectUICIcon.Set(vecTL.x, vecTL.y, vecTL.x + ICON_SIZE, vecTL.y + ICON_SIZE);]=]
    [=[            tNewItem.rectUICIcon.Set(vecTL.x, vecTL.y, vecTL.x + ICON_SIZE, vecTL.y + ICON_SIZE);

            if (d3_mod_on("item_labels"))
            {
                CRefString sName = ItemGetDisplayName(*ptACD, TRUE, FALSE, FALSE, TRUE);  // Measure the same vanilla name that is drawn (type + quality colour when unidentified)
                TextRenderProperties tProps(GlobalSNOGet(d3_mod_on("pc_fonts") ? GLOBALSNO_FONT_SERIF : GLOBALSNO_FONT_SANS_SERIF), 12, 1.0f, 1.0f);  // Measure with the draw font/size (native authored entry at prompt size)
                Vector2D vecTextSize;
                FontStringGetRenderedSizeUIC(tProps, FormattedText(sName, PARSE_DEFAULT), vecTextSize);
                tNewItem.rectUICText.Set(wpUIC.x - vecTextSize.x * 0.5f - 6.0f, tNewItem.rectUICIcon.top - vecTextSize.y - 8.5f, wpUIC.x + vecTextSize.x * 0.5f + 6.0f, tNewItem.rectUICIcon.top + 0.5f);  // Vertical padding totals text height + 9, centred on the icon top
            }]=])
d3_patch_source_lines("X/Client/CPlayer.cpp"
    [=[        tItemTag.SetWindowRect(tItem.rectUICIcon);]=]
    [=[        tItemTag.SetWindowRect(d3_mod_on("item_labels") ? tItem.rectUICText : tItem.rectUICIcon);]=])

# Gold piles get labels too, through the same filter chain below.
d3_patch_source_lines("X/Client/CPlayer.cpp"
    [=[        if (!ItemHasLabel(ptACD->hGB.gbid, ITL_GOLD))]=]
    [=[        BOOL bShowItem = FALSE;
        if (d3_mod_on("item_labels"))
        {
            if (ItemHasLabel(ptACD->hGB.gbid, ITL_GOLD)) bShowItem = sItemLabelFilterOn("item_filter_gold");
            else if (ItemIsCraftingReagent(*ptACD)) bShowItem = sItemLabelFilterOn("item_filter_crafting");
            else if (ItemIsGem(*ptACD) || ItemIsJewel(*ptACD)) bShowItem = sItemLabelFilterOn("item_filter_gems");
            else if (ItemIsSetItem(ptACD->hGB.gbid)) bShowItem = sItemLabelFilterOn("item_filter_set");
            else
            {
                const ItemQualityLevel eIQL = ItemGetDisplayedQualityLevel(*ptACD);
                if (eIQL == IQL_INFERIOR) bShowItem = sItemLabelFilterOn("item_filter_inferior");
                else if (eIQL >= IQL_NORMAL && eIQL <= IQL_SUPERIOR) bShowItem = sItemLabelFilterOn("item_filter_normal");
                else if (eIQL == IQL_SPECIAL) bShowItem = sItemLabelFilterOn("item_filter_special");  // special items have their own toggle (valuable legacy items must not hide with Magic labels off)
                else if (eIQL >= IQL_MAGIC_1_AFFIX && eIQL <= IQL_MAGIC_AFFIX_END) bShowItem = sItemLabelFilterOn("item_filter_magic");
                else if (eIQL >= IQL_RARE_AFFIX_START && eIQL <= IQL_RARE_AFFIX_END) bShowItem = sItemLabelFilterOn("item_filter_rare");
                else if (eIQL == IQL_DISPLAY_AS_SET_ITEM) bShowItem = sItemLabelFilterOn("item_filter_set");  // presents as Set (green) though not a set member
                else if (eIQL == IQL_LEGENDARY) bShowItem = sItemLabelFilterOn("item_filter_legendary");
                else bShowItem = TRUE;  // Invalid/unknown quality: always show, never hide silently
            }
        }
        else if (!ItemHasLabel(ptACD->hGB.gbid, ITL_GOLD)) bShowItem = TRUE;
        if (bShowItem)]=])

# Text-mode item tags must not run the per-tag highlight targeting resolve in
# UIItemTag::Draw: it allocates from a sphere pool per tag per frame, and an
# exhausted pool crashes.
d3_patch_source_lines("X/Client/UserInterface/Controls/UIItemTagControl.cpp"
    [=[            if (CPlayerCanHighlightItem(LocalPlayerGet())) {]=]
    [=[            if (!d3_mod_on("item_labels") && CPlayerCanHighlightItem(LocalPlayerGet())) {  // Skip while labels are on: the highlighted item uses the prompt name instead]=])

# Compact inventory rows at 0.8 height. Remember each row element's original
# geometry and font sizes once, then set absolute 0.8 geometry on setup and after every row
# update (SetText resets fonts from the original, so the original is scaled too). Widths and
# X positions stay untouched everywhere except small icon windows (<=64px), which scale
# uniformly so icons are never stretched; the main icon slot keeps its default width.
# The highlight storyboard is scaled at its source so it cannot animate back to full height.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleInventoryListView.cpp"
    [=[#include "../Controls/UIWindowControl.h"]=]
    [=[#include "../Controls/UIWindowControl.h"
#include "../Controls/UITextControl.h"
#include <map>]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleInventoryListView.cpp"
    [=[void ListViewDataSource::InitializeItemUI(const UIConsoleListBox &, const UIID &, const int32)
{
}]=]
    [=[BOOL UI_TestID(const UIID & id);
UIControl & UI_GetControlFromID(const UIID & id);
UIText & UI_GetTextFromID(const UIID & id);
UIControl * UI_CreateControlFromTemplate(const UIControlSourceKey &, const DynamicControlCreationParams &, const Vector2D *);
struct RowGeom { Vector2D tl; Vector2D dim; int32 fontOrig; int32 fontCur; int32 fontFallback; };
static std::map<uint64, RowGeom> s_rowGeom;
static BOOL sCompactInvOn() { return d3_mod_on("compact_inventory"); }
static void sRememberRowChild(const UIID & id)
{
    if (!UI_TestID(id)) return;
    UIControl & tControl = UI_GetControlFromID(id);
    if (tControl.IsType(2))  // UIT_WINDOW, including its text and image children
    {
        UIWindow & tWnd = UI_GetWindowFromID(id);
        Vector2D vecTL, vecDim;
        tWnd.GetRelativePosition(vecTL, vecDim);
        const bool bNewGeom = s_rowGeom.find(id.nIDHash) == s_rowGeom.end();
        RowGeom & tStored = s_rowGeom[id.nIDHash];
        if (bNewGeom) { tStored.tl = vecTL; tStored.dim = vecDim; tStored.fontOrig = 0; tStored.fontCur = 0; tStored.fontFallback = 0; }
        if (tControl.IsType(4) && bNewGeom)  // capture pristine fonts; scaled/restored in sApplyCompactRow
        {
            UIText & tText = UI_GetTextFromID(id);
            tStored.fontOrig = tText.m_nFontSizeOriginal;
            tStored.fontCur = tText.m_nFontSize;
            tStored.fontFallback = tText.m_nFontSizeFallback;
        }
    }
    if (tControl.IsType(37))  // UIT_CONTROLGROUP
    {
        UIControlGroup & tGroup = static_cast<UIControlGroup &>(tControl);
        for (const UIControlItem & tChild : tGroup.GetChildList()) sRememberRowChild(tChild.id);
    }
}
static void sApplyCompactRow(const UIID & id, const float fScale, const UIID & idVisual, const UIID & idStat, const bool bUniform, const bool bRoot)
{
    if (!UI_TestID(id)) return;
    UIControl & tControl = UI_GetControlFromID(id);
    bool bSelfUniform = bUniform;
    bool bUniformRoot = false;  // root of a uniform (small-icon) subtree
    if (tControl.IsType(2) && !tControl.IsType(4))  // small icon windows keep their aspect ratio
    {
        const std::map<uint64, RowGeom>::const_iterator it0 = s_rowGeom.find(id.nIDHash);
        if (it0 != s_rowGeom.end() && it0->second.dim.x <= 64.0f && it0->second.dim.y <= 64.0f)
        {
            bSelfUniform = true;
            bUniformRoot = !bUniform;
        }
    }
    if (tControl.IsType(2))
    {
        const std::map<uint64, RowGeom>::const_iterator it = s_rowGeom.find(id.nIDHash);
        if (it != s_rowGeom.end())
        {
            UIWindow & tWnd = UI_GetWindowFromID(id);
            const RowGeom & tGeom = it->second;
            Vector2D vecTL, vecDim;
            const bool bOn = sCompactInvOn();
            if (bRoot)
            {
                tWnd.GetRelativePosition(vecTL, vecDim);
                vecDim = Vector2D(tGeom.dim.x, bOn ? tGeom.dim.y * fScale : tGeom.dim.y);
            }
            else if (!bOn)
            {
                vecTL = tGeom.tl;
                vecDim = tGeom.dim;
            }
            else if (bSelfUniform)
            {
                // Horizontal layout is not compressed (full width kept), so a
                // uniform subtree root keeps its centre X (or its right edge when
                // anchored at the parent right edge, e.g. the top-right
                // transmog/enchant/dye badges) instead of scaling TL.x toward the
                // row origin, which dragged corner icons left by 20% of their X.
                // Descendants keep origin scaling inside the shrunken subtree.
                float fTLx = tGeom.tl.x * fScale;
                if (bUniformRoot)
                {
                    fTLx = tGeom.tl.x + tGeom.dim.x * (1.0f - fScale) * 0.5f;
                    const UIID & idParent = tControl.GetParent();
                    const std::map<uint64, RowGeom>::const_iterator itP = s_rowGeom.find(idParent.nIDHash);
                    if (itP != s_rowGeom.end() && tGeom.tl.x >= 20.0f && tGeom.tl.x + tGeom.dim.x >= itP->second.dim.x * 0.75f && itP->second.dim.x - (tGeom.tl.x + tGeom.dim.x) <= 20.0f)
                        fTLx = tGeom.tl.x + tGeom.dim.x * (1.0f - fScale);
                }
                vecTL = Vector2D(fTLx, tGeom.tl.y * fScale);
                vecDim = Vector2D(tGeom.dim.x * fScale, tGeom.dim.y * fScale);
            }
            else if (!tControl.IsType(4) && tGeom.dim.x >= 150.0f && tGeom.dim.y <= 22.0f)
            {
                // Wide icon strip (sword/shield/plus): keep its height so its texture is not
                // squashed; centre it in the scaled bonus row.
                vecTL = Vector2D(tGeom.tl.x, tGeom.tl.y * fScale - tGeom.dim.y * 0.1f);
                vecDim = Vector2D(tGeom.dim.x, tGeom.dim.y);
            }
            else
            {
                vecTL = Vector2D(tGeom.tl.x, tGeom.tl.y * fScale);
                vecDim = Vector2D(tGeom.dim.x, tGeom.dim.y * fScale);
            }
            if (bOn && !bRoot && id == idStat)
            {
                vecTL.y -= 5.0f;  // stat number sits higher, as in vanilla
                // Never sit on the name text: three-line names reach further than the
                // scaled row expects. Keep the stat at least 1 unit below the name bottom.
                UIID idName;
                idName.SetFromParent(tControl.GetParent(), "ItemName");
                const std::map<uint64, RowGeom>::const_iterator itName = UI_TestID(idName) ? s_rowGeom.find(idName.nIDHash) : s_rowGeom.end();
                if (itName != s_rowGeom.end())
                {
                    Vector2D vecNameSize;
                    UI_GetTextFromID(idName).GetTextRenderedSizeUIC(vecNameSize, FALSE);
                    const float flNameBottom = itName->second.tl.y * fScale + vecNameSize.y;
                    if (vecTL.y < flNameBottom + 1.0f) vecTL.y = flNameBottom + 1.0f;
                }
            }
            // Twice: the first call lets anchor adjustment run, the second sets it exactly.
            tWnd.SetRelativePosition(vecTL, vecDim);
            tWnd.SetRelativePosition(vecTL, vecDim);
            if (tControl.IsType(4))
            {
                UIText & tText = UI_GetTextFromID(id);
                bool bFontChanged = false;
                if (tGeom.fontOrig > 1) { const int32 nNewFont = bOn ? (int32)(tGeom.fontOrig * 0.8f) : tGeom.fontOrig; if (tText.m_nFontSizeOriginal != nNewFont) { tText.m_nFontSizeOriginal = nNewFont; bFontChanged = true; } }
                if (tGeom.fontCur > 1) { const int32 nNewFont = bOn ? (int32)(tGeom.fontCur * 0.8f) : tGeom.fontCur; if (tText.m_nFontSize != nNewFont) { tText.m_nFontSize = nNewFont; bFontChanged = true; } }
                if (tGeom.fontFallback > 1) { const int32 nNewFont = bOn ? (int32)(tGeom.fontFallback * 0.8f) : tGeom.fontFallback; if (tText.m_nFontSizeFallback != nNewFont) { tText.m_nFontSizeFallback = nNewFont; bFontChanged = true; } }
                // Lines are formatted inside SetText at the then-current font/box, and
                // SetText early-outs on an unchanged string, so a row created or toggled
                // since keeps wraps made at the wrong size (the same name wrapping to
                // two lines in one row and three in another). Reformat at the current
                // font/box whenever this apply actually changed the font.
                if (bFontChanged)
                {
                    const LPCSTR szText = tText.GetText().GetText();
                    if (szText && *szText) { CRefString sText(szText); tText.SetText("", FALSE); tText.SetText(sText.str(), FALSE); }
                }
            }
        }
    }
    if (tControl.IsType(12))  // UIT_PROGRESSBAR (IdentifyProgress)
    {
        // This bar's fill is a clip rect on its foreground child, which
        // SetRelativePosition resets to full -- our per-child positioning painted
        // unidentified rows with a full bar. Skip the children (sOnReposition owns
        // them) and force the bar's own reposition by nudging pos away and back.
        UIProgressBar & tBar = UI_GetProgressBarFromID(id);
        const float flPos0 = tBar.GetPos();
        const float flTarget0 = tBar.GetTargetPos();
        tBar.SetPos(flPos0 + 1.0f, flTarget0);
        tBar.SetPos(flPos0, flTarget0);
        return;
    }
    if (tControl.IsType(37))
    {
        UIControlGroup & tGroup = static_cast<UIControlGroup &>(tControl);
        const bool bStack = tControl.IsType(38);  // UIT_STACKPANEL: its button cells keep aspect
        for (const UIControlItem & tChild : tGroup.GetChildList())
        {
            const bool bNext = bSelfUniform || (bStack && UI_TestID(tChild.id) && UI_GetControlFromID(tChild.id).IsType(3));
            sApplyCompactRow(tChild.id, fScale, idVisual, idStat, bNext, false);
        }
    }
}
static void sCompactWholeRow(const UIID & idItemUI)
{
    UIID idLayoutRoot;
    idLayoutRoot.SetFromParent(idItemUI, "LayoutRoot");
    UIID idVisual;
    idVisual.SetFromParent(idLayoutRoot, "ItemVisual");
    UIID idStat;
    idStat.SetFromParent(idLayoutRoot, "LargeStatContainer");
    sApplyCompactRow(idItemUI, 0.8f, idVisual, idStat, false, true);
}
static void sCompactBackground(const UIConsoleListBox & tListBox)
{
    // Scale the static slot background behind the list to the compact pitch, and clone it
    // one pitch lower so the fifth row has a slot frame too. The clone shows the texture's
    // first slot in the fifth row's area and is clipped by the panel. Also called from
    // UIInventoryListView::OnUpdate so empty lists (no items to initialise) compact too.
    static std::map<uint64, RowGeom> s_bgGeom;
    static std::map<uint64, RowGeom> s_bgParentGeom;
    static std::map<uint64, UIID> s_bgClone;
    const UIID & idParent = tListBox.GetParent();
    // If the setting flipped while this list is open (e.g. mods.txt edited), refresh
    // once so every visible row picks up the new layout, not only refreshed rows.
    static std::map<uint64, bool> s_bCompactLastOn;
    {
        const bool bNowOn = sCompactInvOn();
        std::map<uint64, bool>::iterator itFlip = s_bCompactLastOn.find(idParent.nIDHash);
        if (itFlip != s_bCompactLastOn.end() && itFlip->second != bNowOn)
        {
            itFlip->second = bNowOn;
            const_cast<UIConsoleListBox &>(tListBox).RefreshVisibleItems();
        }
        else if (itFlip == s_bCompactLastOn.end())
            s_bCompactLastOn[idParent.nIDHash] = bNowOn;
    }
    if (UI_TestID(idParent))
    {
        UIWindow & tParent = UI_GetWindowFromID(idParent);
        Vector2D vecParentTL, vecParentDim;
        tParent.GetRelativePosition(vecParentTL, vecParentDim);
        std::map<uint64, RowGeom>::iterator itParent = s_bgParentGeom.find(idParent.nIDHash);
        if (itParent == s_bgParentGeom.end())
            itParent = s_bgParentGeom.insert(std::make_pair(idParent.nIDHash, RowGeom{vecParentTL, vecParentDim})).first;
        const UIControlGroup & tParentGroup = static_cast<const UIControlGroup &>(tParent);
        for (uint32 nSiblingIndex = 0; nSiblingIndex < tParentGroup.GetChildList().size(); nSiblingIndex++)
        {
            const UIControlItem & tSibling = tParentGroup.GetChildList()[nSiblingIndex];
            if (!UI_TestID(tSibling.id) || tSibling.id == tListBox.GetID()) continue;
            UIControl & tControl = UI_GetControlFromID(tSibling.id);
            if (!tControl.IsType(2)) continue;
            UIWindow & tWnd = UI_GetWindowFromID(tSibling.id);
            Vector2D vecTL, vecDim;
            tWnd.GetRelativePosition(vecTL, vecDim);
            std::map<uint64, RowGeom>::iterator itBg = s_bgGeom.find(tSibling.id.nIDHash);
            if (itBg == s_bgGeom.end())
            {
                if (vecDim.x != 230.0f || vecDim.y < 400.0f) continue;
                itBg = s_bgGeom.insert(std::make_pair(tSibling.id.nIDHash, RowGeom{vecTL, vecDim})).first;
            }
            if (!sCompactInvOn())
            {
                tWnd.SetActive(TRUE);
                tWnd.SetRelativePosition(itBg->second.tl, itBg->second.dim);
                tWnd.SetRelativePosition(itBg->second.tl, itBg->second.dim);
                for (const UIControlItem & tAnySib : tParentGroup.GetChildList())
                {
                    if (!UI_TestID(tAnySib.id) || tAnySib.id == tSibling.id || tAnySib.id == tListBox.GetID()) continue;
                    if (!UI_GetControlFromID(tAnySib.id).IsType(2)) continue;
                    Vector2D vecAnyTL, vecAnyDim;
                    UI_GetWindowFromID(tAnySib.id).GetRelativePosition(vecAnyTL, vecAnyDim);
                    if (vecAnyDim.x == 230.0f && vecAnyDim.y == 368.0f) UI_GetWindowFromID(tAnySib.id).SetActive(FALSE);
                }
                continue;
            }
            tWnd.SetActive(TRUE);
            tWnd.SetRelativePosition(Vector2D(itBg->second.tl.x, itBg->second.tl.y * 0.8f),
                                     Vector2D(itBg->second.dim.x, itBg->second.dim.y * 0.8f));
            std::map<uint64, UIID>::iterator itClone = s_bgClone.find(idParent.nIDHash);
            if (itClone == s_bgClone.end() || !UI_TestID(itClone->second))
            {
                if (UIControl * ptClone = UI_CreateControlFromTemplate(tControl.GetUISrcKey(), DynamicControlCreationParams("bgdup", idParent), NULL))
                {
                    UIControlGroup & tParentGroupMut = static_cast<UIControlGroup &>(tParent);
                    tParentGroupMut.RemoveChild(ptClone->GetID());
                    tParentGroupMut.InsertChild(ptClone->GetID(), (int32)nSiblingIndex + 1);
                    s_bgClone[idParent.nIDHash] = ptClone->GetID();
                    itClone = s_bgClone.find(idParent.nIDHash);
                }
            }
            if (itClone != s_bgClone.end() && UI_TestID(itClone->second))
            {
                UIWindow & tClone = UI_GetWindowFromID(itClone->second);
                tClone.SetActive(TRUE);
                const Vector2D vecCloneTL(itBg->second.tl.x, itBg->second.tl.y + itBg->second.dim.y * 0.8f);
                const Vector2D vecCloneDim(itBg->second.dim.x, itBg->second.dim.y * 0.8f);
                tClone.SetRelativePosition(vecCloneTL, vecCloneDim);
                tClone.SetRelativePosition(vecCloneTL, vecCloneDim);
                tParent.SetRelativePosition(itParent->second.tl, itParent->second.dim);
                tParent.SetRelativePosition(itParent->second.tl, itParent->second.dim);
            }
        }
    }
}
void ListViewDataSource::InitializeItemUI(const UIConsoleListBox & tListBox, const UIID & idItemUI, const int32)
{
    if (!UI_TestID(idItemUI)) return;
    sCompactBackground(tListBox);
    sRememberRowChild(idItemUI);
    sCompactWholeRow(idItemUI);
}]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleInventoryListView.cpp"
    [=[    UpdateSelectionUI(m_tItemsProvider.GetProviderType(), idItemUI, fShowSelection);
}]=]
    [=[    UpdateSelectionUI(m_tItemsProvider.GetProviderType(), idItemUI, fShowSelection);
    sCompactWholeRow(idItemUI);
}]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleInventoryListView.cpp"
    [=[void UIInventoryListView::OnUpdate()
{
    if (m_tDataSource.GetProviderType() == UIInventoryViewItemsProvider::ITEM_PROVIDER_REAL_ITEMS)
    {
        UpdateIdentifyingProgressBar();
    }
}]=]
    [=[static void sCompactBackground(const UIConsoleListBox & tListBox);
void UIInventoryListView::OnUpdate()
{
    if (m_tDataSource.GetProviderType() == UIInventoryViewItemsProvider::ITEM_PROVIDER_REAL_ITEMS)
    {
        UpdateIdentifyingProgressBar();
    }
    sCompactBackground(GetListBox());
}]=])
d3_patch_source_lines("X/Client/UserInterface/UIStoryboard.cpp"
    [=[UIWindow & UI_GetWindowFromID(const UIID & id);
UIBlinker & UI_GetBlinkerFromID(const UIID & id);
BOOL UI_TestID(const UIID & id);]=]
    [=[UIWindow & UI_GetWindowFromID(const UIID & id);
UIBlinker & UI_GetBlinkerFromID(const UIID & id);
BOOL UI_TestID(const UIID & id);
UIControl & UI_GetControlFromID(const UIID & id);]=])
d3_patch_source_lines("X/Client/UserInterface/UIStoryboard.cpp"
    [=[static void sHandleInt32Animation(float flT, UIInt32Animation & tInt32Animation, UIAnimationProperty eProperty, const UIID & tControlId, float flScaleFactor)]=]
    [=[static BOOL sAncestorIsCosmeticsRow(const UIID & idAncestor)
{
    const UIID idBackgrounds = UIIDCreateFromParent(idAncestor, ".LayoutRoot.Backgrounds");
    if (!UI_TestID(idBackgrounds)) return FALSE;
    UIControl & tControl = UI_GetControlFromID(idBackgrounds);
    if (!tControl.IsType(37)) return FALSE;
    const UIControlGroup & tGroup = static_cast<const UIControlGroup &>(tControl);
    static const char * const s_aszCosmeticBackgrounds[] = {".Wings", ".Pets", ".Pennants", ".Portraits"};
    for (uint32 i = 0; i < tGroup.GetChildList().size(); i++)
    {
        const UIControlItem & tChild = tGroup.GetChildList()[i];
        if (!UI_TestID(tChild.id) || !UI_GetControlFromID(tChild.id).IsItselfActive()) continue;
        for (uint32 j = 0; j < 4; j++)
        {
            if (tChild.id == UIIDCreateFromParent(idBackgrounds, s_aszCosmeticBackgrounds[j])) return TRUE;
        }
    }
    return FALSE;
}
static BOOL sIsInventoryListControl(const UIID & tControlId)
{
    if (!d3_mod_on("compact_inventory")) return FALSE;
    static const UIID s_idInventoryList = UIIDCreate("Root.NormalLayer.ConsoleInventoryRing_main.LayoutRoot.InventoryList.ItemList");
    static const UIID s_idFollowerList = UIIDCreate("Root.NormalLayer.ConsoleFollowerInventoryRing_main.LayoutRoot.InventoryPanel.InventoryList.ItemList");
    static const UIID s_idStashList = UIIDCreate("Root.NormalLayer.ConsoleInventoryRing_main.LayoutRoot.MerchantList.ItemList");  // stash panel
    if (!UI_TestID(tControlId)) return FALSE;
    UIID idParent = UI_GetControlFromID(tControlId).GetParent();
    while (idParent != GetUIIDNone() && idParent != cgUIIDRoot)
    {
        if (sAncestorIsCosmeticsRow(idParent)) return FALSE;  // cosmetics rows keep vanilla size, selection animation included
        if (idParent == s_idInventoryList || idParent == s_idFollowerList || idParent == s_idStashList) return TRUE;
        if (!UI_TestID(idParent)) break;
        idParent = UI_GetControlFromID(idParent).GetParent();
    }
    return FALSE;
}
static void sHandleInt32Animation(float flT, UIInt32Animation & tInt32Animation, UIAnimationProperty eProperty, const UIID & tControlId, float flScaleFactor)]=])
d3_patch_source_lines("X/Client/UserInterface/UIStoryboard.cpp"
    [=[    nValue = Math::FloatToInt(flScaleFactor * nValue);]=]
    [=[    nValue = Math::FloatToInt(flScaleFactor * nValue);
    if (sIsInventoryListControl(tControlId) && (eProperty == APROP_TOP || eProperty == APROP_HEIGHT))
        nValue = Math::FloatToInt(nValue * 0.8f);]=])
d3_patch_source_lines("X/Client/UserInterface/UIStoryboard.cpp"
    [=[    flValue *= flScaleFactor;]=]
    [=[    flValue *= flScaleFactor;
    if (sIsInventoryListControl(tControlId) && (eProperty == APROP_TOP || eProperty == APROP_HEIGHT))
        flValue *= 0.8f;]=])
d3_patch_source_lines("X/Client/UserInterface/UIStoryboard.cpp"
    [=[    vecValue *= flScaleFactor;]=]
    [=[    vecValue *= flScaleFactor;
    if (sIsInventoryListControl(tControlId))
        vecValue.y *= 0.8f;]=])
# The list box sizes its visible rows from the template; use the same 80% height here so the
# extra rows are reachable. Other console lists are unchanged.
d3_patch_source_lines("X/Client/UserInterface/Controls/UIConsoleListboxControl.cpp"
    [=[    m_nMaxVisibleItems = (int32)(vecDim.y / (flItemHeight + tStackPanel.GetSpacing())) * m_nNumItemsPerRow;]=]
    [=[    static const UIID s_idInventoryList = UIIDCreate("Root.NormalLayer.ConsoleInventoryRing_main.LayoutRoot.InventoryList.ItemList");
    static const UIID s_idFollowerList = UIIDCreate("Root.NormalLayer.ConsoleFollowerInventoryRing_main.LayoutRoot.InventoryPanel.InventoryList.ItemList");
    static const UIID s_idStashList = UIIDCreate("Root.NormalLayer.ConsoleInventoryRing_main.LayoutRoot.MerchantList.ItemList");  // stash panel
    const bool bCompactList = (GetID() == s_idInventoryList || GetID() == s_idFollowerList || GetID() == s_idStashList) && d3_mod_on("compact_inventory");
    const float flRowHeight = bCompactList ? flItemHeight * 0.8f : flItemHeight;
    m_nMaxVisibleItems = (int32)(vecDim.y / (flRowHeight + tStackPanel.GetSpacing())) * m_nNumItemsPerRow;]=])

# Recalculate the visible count on refresh and on reopen with the same data source:
# setup alone only runs once, so toggling Compact Inventory mid-game kept the stale
# count (four rows after turning on; a fifth overflowing row after turning off).
d3_patch_source_lines("X/Client/UserInterface/Controls/UIConsoleListboxControl.cpp"
    [=[    if (m_dwFlags & (1 << UIWINDOW_RESIZE_TO_ENCLOSE_CHILDREN_BIT))
    {
        CalculateMaxNumberOfVisibleItems();
    }]=]
    [=[    static const UIID s_idInventoryList = UIIDCreate("Root.NormalLayer.ConsoleInventoryRing_main.LayoutRoot.InventoryList.ItemList");
    static const UIID s_idFollowerList = UIIDCreate("Root.NormalLayer.ConsoleFollowerInventoryRing_main.LayoutRoot.InventoryPanel.InventoryList.ItemList");
    static const UIID s_idStashList = UIIDCreate("Root.NormalLayer.ConsoleInventoryRing_main.LayoutRoot.MerchantList.ItemList");  // stash panel
    const bool bCompactList = (GetID() == s_idInventoryList || GetID() == s_idFollowerList || GetID() == s_idStashList);
    if ((m_dwFlags & (1 << UIWINDOW_RESIZE_TO_ENCLOSE_CHILDREN_BIT)) || bCompactList)
    {
        CalculateMaxNumberOfVisibleItems();
    }]=])
d3_patch_source_lines("X/Client/UserInterface/Controls/UIConsoleListboxControl.cpp"
    [=[void UIConsoleListBox::SetDataSource(ConsoleListBoxDataSource & tDataSource)
{
    if (m_ptDataSource == &tDataSource)
    {
        return;
    }]=]
    [=[void UIConsoleListBox::SetDataSource(ConsoleListBoxDataSource & tDataSource)
{
    if (m_ptDataSource == &tDataSource)
    {
        static const UIID s_idInventoryList = UIIDCreate("Root.NormalLayer.ConsoleInventoryRing_main.LayoutRoot.InventoryList.ItemList");
        static const UIID s_idFollowerList = UIIDCreate("Root.NormalLayer.ConsoleFollowerInventoryRing_main.LayoutRoot.InventoryPanel.InventoryList.ItemList");
        static const UIID s_idStashList = UIIDCreate("Root.NormalLayer.ConsoleInventoryRing_main.LayoutRoot.MerchantList.ItemList");  // stash panel
        if (GetID() == s_idInventoryList || GetID() == s_idFollowerList || GetID() == s_idStashList)
            CalculateMaxNumberOfVisibleItems();  // reopen still recalcs, so a live toggle applies without restart
        return;
    }]=])

# D3_MOD_MENU_WRAP (setting menu_wrap, issue #275; on unless set empty or 0): in a vertical
# console list (Options, the Mods pages, the main menu, inventory and stash lists), pressing
# up on the first entry goes to the last and down on the last goes to the first. Only a new
# press wraps: holding the D-pad or stick still stops at the end, so a held scroll doesn't
# loop. Lists that hand the edge to another list (the party screen's lists set an
# OnScrolledOff function) keep doing that. Disabled entries are skipped as the game does.
set(D3_MOD_MENU_WRAP "1" CACHE STRING "Mod: menu lists wrap from the top to the bottom and back; 1 for on (the default), empty or 0 for off")
d3_patch_source_lines("X/Client/UserInterface/Controls/UIConsoleListboxControl.cpp"
    [=[BOOL UIConsoleListBox::HandleStickInput(const BufferedInput & tInput)
{]=]
    [=[// Menu wrap (issue #275): whether the stick has been back in the dead zone since it last moved
// a list up or down, so only a new push wraps.
static BOOL s_bMenuWrapStickCentred = TRUE;
static BOOL sMenuWrapOn() { return d3_mod_on("menu_wrap"); }
// Selects the first (bBottom FALSE) or last enabled entry of a vertical list.
#define D3_MENU_WRAP_TO(bBottom) { int32 nWrapTo = (bBottom) ? GetNumItems() - 1 : 0; while (nWrapTo >= 0 && nWrapTo < GetNumItems() && m_ptDataSource != NULL && !m_ptDataSource->IsItemEnabled(*this, nWrapTo)) nWrapTo += (bBottom) ? -1 : 1; if (nWrapTo >= 0 && nWrapTo < GetNumItems() && nWrapTo != GetSelectedIndex()) { m_nDirection = (bBottom) ? 1 : -1; SetSelectedIndex(nWrapTo); PlaySelectionSound(); } }
BOOL UIConsoleListBox::HandleStickInput(const BufferedInput & tInput)
{]=])
d3_patch_source_lines("X/Client/UserInterface/Controls/UIConsoleListboxControl.cpp"
    [=[    if ((!bHasControllerFocus && m_bRequiresControllerFocus) || bInDeadZone)
    {
        return FALSE;
    }]=]
    [=[    if (bInDeadZone)
    {
        s_bMenuWrapStickCentred = TRUE;
    }
    if ((!bHasControllerFocus && m_bRequiresControllerFocus) || bInDeadZone)
    {
        return FALSE;
    }
    const BOOL bMenuWrapFreshPush = s_bMenuWrapStickCentred;]=])
d3_patch_source_lines("X/Client/UserInterface/Controls/UIConsoleListboxControl.cpp"
    [=[                if (nPrevSelectedIndex == GetSelectedIndex() && m_pfnOnScrolledOffBottom != NULL)
                {
                    m_pfnOnScrolledOffBottom(GetID());
                }]=]
    [=[                if (nPrevSelectedIndex == GetSelectedIndex() && m_pfnOnScrolledOffBottom != NULL)
                {
                    m_pfnOnScrolledOffBottom(GetID());
                }
                else if (nPrevSelectedIndex == GetSelectedIndex() && bMenuWrapFreshPush &&
                         m_eStyle == CONSOLE_LISTBOX_STYLE_LIST_VERTICAL && sMenuWrapOn())
                {
                    D3_MENU_WRAP_TO(FALSE);
                }
                s_bMenuWrapStickCentred = FALSE;]=])
d3_patch_source_lines("X/Client/UserInterface/Controls/UIConsoleListboxControl.cpp"
    [=[                if (nPrevSelectedIndex == GetSelectedIndex() && m_pfnOnScrolledOffTop != NULL)
                {
                    m_pfnOnScrolledOffTop(GetID());
                }]=]
    [=[                if (nPrevSelectedIndex == GetSelectedIndex() && m_pfnOnScrolledOffTop != NULL)
                {
                    m_pfnOnScrolledOffTop(GetID());
                }
                else if (nPrevSelectedIndex == GetSelectedIndex() && bMenuWrapFreshPush &&
                         m_eStyle == CONSOLE_LISTBOX_STYLE_LIST_VERTICAL && sMenuWrapOn())
                {
                    D3_MENU_WRAP_TO(TRUE);
                }
                s_bMenuWrapStickCentred = FALSE;]=])
d3_patch_source_lines("X/Client/UserInterface/Controls/UIConsoleListboxControl.cpp"
    [=[                        if (nPreviousRow == GetRowForIndex(GetSelectedIndex()) && m_pfnOnScrolledOffTop != NULL)
                        {
                            m_pfnOnScrolledOffTop(GetID());
                        }]=]
    [=[                        if (nPreviousRow == GetRowForIndex(GetSelectedIndex()) && m_pfnOnScrolledOffTop != NULL)
                        {
                            m_pfnOnScrolledOffTop(GetID());
                        }
                        else if (nPreviousRow == GetRowForIndex(GetSelectedIndex()) &&
                                 tInput.eInputMsg == INPUTMSG_CONTROLLERBUTTONDOWN &&
                                 m_eStyle == CONSOLE_LISTBOX_STYLE_LIST_VERTICAL && sMenuWrapOn())
                        {
                            D3_MENU_WRAP_TO(TRUE);
                        }]=])
d3_patch_source_lines("X/Client/UserInterface/Controls/UIConsoleListboxControl.cpp"
    [=[                        if (nPreviousRow == GetRowForIndex(GetSelectedIndex()) && m_pfnOnScrolledOffBottom != NULL)
                        {
                            m_pfnOnScrolledOffBottom(GetID());
                        }]=]
    [=[                        if (nPreviousRow == GetRowForIndex(GetSelectedIndex()) && m_pfnOnScrolledOffBottom != NULL)
                        {
                            m_pfnOnScrolledOffBottom(GetID());
                        }
                        else if (nPreviousRow == GetRowForIndex(GetSelectedIndex()) &&
                                 tInput.eInputMsg == INPUTMSG_CONTROLLERBUTTONDOWN &&
                                 m_eStyle == CONSOLE_LISTBOX_STYLE_LIST_VERTICAL && sMenuWrapOn())
                        {
                            D3_MENU_WRAP_TO(FALSE);
                        }]=])

# Same compact treatment for the BAG category tiles (same listbox, own datasource).
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleInventoryCategoryView.cpp"
    [=[#include "../UIStoryboard.h"]=]
    [=[#include "../UIStoryboard.h"
#include "../Controls/UIWindowControl.h"
#include "../Controls/UITextControl.h"
#include <map>]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleInventoryCategoryView.cpp"
    [=[void CategoryViewDataSource::InitializeItemUI(const UIConsoleListBox &, const UIID &, const int32) {}]=]
    [=[struct RowGeom { Vector2D tl; Vector2D dim; int32 fontOrig; int32 fontCur; int32 fontFallback; };
static std::map<uint64, RowGeom> s_rowGeom;
static BOOL sCompactInvOn() { return d3_mod_on("compact_inventory"); }
static BOOL sIsBagCategoryList(const UIConsoleListBox & tListBox)
{
    static const UIID s_idBagCategoryList = UIIDCreate("Root.NormalLayer.ConsoleInventoryRing_main.LayoutRoot.InventoryList.ItemList");
    return tListBox.GetID() == s_idBagCategoryList;
}
// The cosmetics subcategories are only four tiles, which fill the panel at vanilla
// height; squashing them (compact) would leave a partial empty row below.
static BOOL sIsCosmeticCategoryList(const CategoryViewDataSource & tSource)
{
    const CategoryArray & arCategories = tSource.GetCategories();
    if (arCategories.empty())
        return FALSE;
    for (uint32 i = 0; i < arCategories.size(); i++)
    {
        if (!IsCosmeticSubCategory(arCategories[i]))
            return FALSE;
    }
    return TRUE;
}
static void sRememberRowChild(const UIID & id)
{
    if (!UI_TestID(id)) return;
    UIControl & tControl = UI_GetControlFromID(id);
    if (tControl.IsType(2))
    {
        UIWindow & tWnd = UI_GetWindowFromID(id);
        Vector2D vecTL, vecDim;
        tWnd.GetRelativePosition(vecTL, vecDim);
        const bool bNewGeom = s_rowGeom.find(id.nIDHash) == s_rowGeom.end();
        RowGeom & tStored = s_rowGeom[id.nIDHash];
        if (bNewGeom) { tStored.tl = vecTL; tStored.dim = vecDim; tStored.fontOrig = 0; tStored.fontCur = 0; tStored.fontFallback = 0; }
        if (tControl.IsType(4) && bNewGeom)
        {
            UIText & tText = UI_GetTextFromID(id);
            tStored.fontOrig = tText.m_nFontSizeOriginal;
            tStored.fontCur = tText.m_nFontSize;
            tStored.fontFallback = tText.m_nFontSizeFallback;
        }
    }
    if (tControl.IsType(37))
    {
        UIControlGroup & tGroup = static_cast<UIControlGroup &>(tControl);
        for (const UIControlItem & tChild : tGroup.GetChildList()) sRememberRowChild(tChild.id);
    }
}
static void sApplyCompactRow(const UIID & id, const float fScale, const bool bUniform, const bool bRoot, const float fOffX, const float fOffY, const bool bSquash, const bool bAllowCompact)
{
    if (!UI_TestID(id)) return;
    UIControl & tControl = UI_GetControlFromID(id);
    bool bSelfUniform = bUniform;
    if (tControl.IsType(2) && !tControl.IsType(4))
    {
        const std::map<uint64, RowGeom>::const_iterator it0 = s_rowGeom.find(id.nIDHash);
        if (it0 != s_rowGeom.end() && it0->second.dim.x < 200.0f)
            bSelfUniform = true;
    }
    // Tile artwork windows are exactly the template's 230x115 windows (LayoutRoot, panel,
    // state windows). Applied geometry persists (post-update == later frame, no probe
    // snap, storyboard touches only the highlight frame), so earlier crop failures were
    // the clip rect being reset by SetRelativePosition itself.
    bool bTileArt = false;
    if (!bRoot && tControl.IsType(2) && !tControl.IsType(4))
    {
        const std::map<uint64, RowGeom>::const_iterator it1 = s_rowGeom.find(id.nIDHash);
        if (it1 != s_rowGeom.end() && it1->second.dim.x == 230.0f && it1->second.dim.y == 115.0f)
            bTileArt = true;
    }
    bool bHasTex = false;
    if (tControl.IsType(2))
    {
        const std::map<uint64, RowGeom>::const_iterator it = s_rowGeom.find(id.nIDHash);
        if (it != s_rowGeom.end())
        {
            UIWindow & tWnd = UI_GetWindowFromID(id);
            const RowGeom & tGeom = it->second;
            Vector2D vecTL, vecDim;
            const bool bOn = bAllowCompact && sCompactInvOn();
            if (bRoot)
            {
                tWnd.GetRelativePosition(vecTL, vecDim);
                vecDim = Vector2D(tGeom.dim.x, bOn ? tGeom.dim.y * fScale : tGeom.dim.y);
            }
            else if (!bOn)
            {
                vecTL = tGeom.tl;
                vecDim = tGeom.dim;
                if (bTileArt)
                {
                    tWnd.SetTextureFrameScale(Vector2D(1.0f, 1.0f));
                    tWnd.SetTextureFrameOffset(Vector2D(0.0f, 0.0f));
                }
            }
            else if (bTileArt)
            {
                // Full default width, compact height; clipped to the window below so
                // nothing bleeds across seams. Texture windows squash (inset-crop
                // trials cut emblem tips, so the full texture is squashed instead).
                tWnd.SetCenterOnParent(CP_DISABLED);
                bHasTex = tWnd.GetTextureFrame().snoTexture != SNO_NONE;
                if (bHasTex)
                {
                    // Full texture squashed into the 92px row at full
                    // width, so every part (borders, emblems, dividers) is visible with no
                    // crop, inset, or seam overlap. Descendants follow the same Y-squash map.
                    vecTL = Vector2D(tGeom.tl.x, tGeom.tl.y * fScale);
                    vecDim = Vector2D(tGeom.dim.x, tGeom.dim.y * fScale);
                    tWnd.SetTextureFrameScale(Vector2D(1.0f, 1.0f));
                    tWnd.SetTextureFrameOffset(Vector2D(0.0f, 0.0f));
                }
                else
                {
                    vecTL = Vector2D(tGeom.tl.x, tGeom.tl.y * fScale);
                    vecDim = Vector2D(tGeom.dim.x, tGeom.dim.y * fScale);
                    tWnd.SetTextureFrameScale(Vector2D(1.0f, 1.0f / fScale));
                    tWnd.SetTextureFrameOffset(Vector2D(0.0f, -tGeom.dim.y * (1.0f - fScale) * 0.5f));
                }
            }
            else if (bSelfUniform)
            {
                if (bSquash)
                {
                    // Under a squashed texture window: same Y-squash map as the texture,
                    // X untouched, so descendants stay registered with the artwork.
                    vecTL = Vector2D(tGeom.tl.x, tGeom.tl.y * fScale);
                    vecDim = Vector2D(tGeom.dim.x, tGeom.dim.y * fScale);
                }
                else
                {
                    // Descendants of tile windows scale uniformly about the tile centre
                    // (115,57.5) -> (115,46), plus the nearest tile-art ancestor's offset.
                    vecTL = Vector2D(tGeom.tl.x * fScale + fOffX, tGeom.tl.y * fScale + fOffY);
                    vecDim = Vector2D(tGeom.dim.x * fScale, tGeom.dim.y * fScale);
                    // Edge-flush elements (corner blinkers/badges) stay flush with the
                    // parent edge instead of scaling about the centre.
                    {
                        const UIID & idParent = tControl.GetParent();
                        const std::map<uint64, RowGeom>::const_iterator itP = s_rowGeom.find(idParent.nIDHash);
                        if (itP != s_rowGeom.end() && tGeom.tl.x >= 20.0f && tGeom.tl.x + tGeom.dim.x >= itP->second.dim.x * 0.75f && itP->second.dim.x - (tGeom.tl.x + tGeom.dim.x) <= 20.0f)
                            vecTL.x = tGeom.tl.x + tGeom.dim.x * (1.0f - fScale);
                        else if (tGeom.tl.x <= 4.0f)
                            vecTL.x = tGeom.tl.x;
                    }
                }
            }
            else if (!tControl.IsType(4) && tGeom.dim.x >= 150.0f && tGeom.dim.y <= 22.0f)
            {
                vecTL = Vector2D(bSquash ? tGeom.tl.x : tGeom.tl.x * fScale + fOffX, tGeom.tl.y * fScale - tGeom.dim.y * 0.1f + (bSquash ? 0.0f : fOffY));
                vecDim = Vector2D(tGeom.dim.x, tGeom.dim.y);
            }
            else
            {
                vecTL = Vector2D(tGeom.tl.x, tGeom.tl.y * fScale);
                vecDim = Vector2D(tGeom.dim.x, tGeom.dim.y * fScale);
            }
            tWnd.SetRelativePosition(vecTL, vecDim);
            tWnd.SetRelativePosition(vecTL, vecDim);
            if (bTileArt)
            {
                if (bOn)
                {
                    // After positioning: SetRelativePosition resets the clip rect to the full
                    // window, so the row clip must be (re)set here, with clipping enforced.
                    tWnd.SetIgnoresClipping(FALSE);
                    tWnd.SetRelativeClipRect(vecTL, vecDim);
                }
                else
                    tWnd.SetIgnoresClipping(TRUE);
            }
            if (tControl.IsType(4))
            {
                UIText & tText = UI_GetTextFromID(id);
                bool bFontChanged = false;
                if (tGeom.fontOrig > 1) { const int32 nNewFont = bOn ? (int32)(tGeom.fontOrig * 0.8f) : tGeom.fontOrig; if (tText.m_nFontSizeOriginal != nNewFont) { tText.m_nFontSizeOriginal = nNewFont; bFontChanged = true; } }
                if (tGeom.fontCur > 1) { const int32 nNewFont = bOn ? (int32)(tGeom.fontCur * 0.8f) : tGeom.fontCur; if (tText.m_nFontSize != nNewFont) { tText.m_nFontSize = nNewFont; bFontChanged = true; } }
                if (tGeom.fontFallback > 1) { const int32 nNewFont = bOn ? (int32)(tGeom.fontFallback * 0.8f) : tGeom.fontFallback; if (tText.m_nFontSizeFallback != nNewFont) { tText.m_nFontSizeFallback = nNewFont; bFontChanged = true; } }
                // Lines are formatted inside SetText at the then-current font/box, and
                // SetText early-outs on an unchanged string, so a row created or toggled
                // since keeps wraps made at the wrong size (the same name wrapping to
                // two lines in one row and three in another). Reformat at the current
                // font/box whenever this apply actually changed the font.
                if (bFontChanged)
                {
                    const LPCSTR szText = tText.GetText().GetText();
                    if (szText && *szText) { CRefString sText(szText); tText.SetText("", FALSE); tText.SetText(sText.str(), FALSE); }
                }
            }
        }
    }
    if (tControl.IsType(37))
    {
        UIControlGroup & tGroup = static_cast<UIControlGroup &>(tControl);
        const bool bStack = tControl.IsType(38);
        const float fNextOffX = bTileArt ? 115.0f * (1.0f - fScale) : fOffX;
        const float fNextOffY = bTileArt ? 0.0f : fOffY;
        const bool bNextSquash = bTileArt ? bHasTex : bSquash;
        for (const UIControlItem & tChild : tGroup.GetChildList())
        {
            const bool bNext = bSelfUniform || bTileArt || (bStack && UI_TestID(tChild.id) && UI_GetControlFromID(tChild.id).IsType(3));
            sApplyCompactRow(tChild.id, fScale, bNext, false, fNextOffX, fNextOffY, bNextSquash, bAllowCompact);
        }
    }
}
static void sCompactWholeRow(const UIID & idItemUI, const bool bAllowCompact)
{
    sApplyCompactRow(idItemUI, 0.8f, false, true, 0.0f, 0.0f, false, bAllowCompact);
}
void CategoryViewDataSource::InitializeItemUI(const UIConsoleListBox & tListBox, const UIID & idItemUI, const int32)
{
    if (!UI_TestID(idItemUI)) return;
    if (!sIsBagCategoryList(tListBox)) return;  // other lists sharing this datasource (the rift entry lists) keep the vanilla layout
    static std::map<uint64, RowGeom> s_bgGeom;
    static std::map<uint64, RowGeom> s_bgParentGeom;
    static std::map<uint64, UIID> s_bgClone;
    const UIID & idParent = tListBox.GetParent();
    // If the setting flipped while this list is open (e.g. mods.txt edited), refresh
    // once so every visible row picks up the new layout, not only refreshed rows.
    static std::map<uint64, bool> s_bCompactLastOn;
    {
        const bool bNowOn = sCompactInvOn();
        std::map<uint64, bool>::iterator itFlip = s_bCompactLastOn.find(idParent.nIDHash);
        if (itFlip != s_bCompactLastOn.end() && itFlip->second != bNowOn)
        {
            itFlip->second = bNowOn;
            const_cast<UIConsoleListBox &>(tListBox).RefreshVisibleItems();
        }
        else if (itFlip == s_bCompactLastOn.end())
            s_bCompactLastOn[idParent.nIDHash] = bNowOn;
    }
    if (UI_TestID(idParent))
    {
        UIWindow & tParent = UI_GetWindowFromID(idParent);
        Vector2D vecParentTL, vecParentDim;
        tParent.GetRelativePosition(vecParentTL, vecParentDim);
        std::map<uint64, RowGeom>::iterator itParent = s_bgParentGeom.find(idParent.nIDHash);
        if (itParent == s_bgParentGeom.end())
            itParent = s_bgParentGeom.insert(std::make_pair(idParent.nIDHash, RowGeom{vecParentTL, vecParentDim})).first;
        const UIControlGroup & tParentGroup = static_cast<const UIControlGroup &>(tParent);
        for (uint32 nSiblingIndex = 0; nSiblingIndex < tParentGroup.GetChildList().size(); nSiblingIndex++)
        {
            const UIControlItem & tSibling = tParentGroup.GetChildList()[nSiblingIndex];
            if (!UI_TestID(tSibling.id) || tSibling.id == tListBox.GetID()) continue;
            UIControl & tControl = UI_GetControlFromID(tSibling.id);
            if (!tControl.IsType(2)) continue;
            UIWindow & tWnd = UI_GetWindowFromID(tSibling.id);
            Vector2D vecTL, vecDim;
            tWnd.GetRelativePosition(vecTL, vecDim);
            std::map<uint64, RowGeom>::iterator itBg = s_bgGeom.find(tSibling.id.nIDHash);
            if (!sCompactInvOn() || sIsCosmeticCategoryList(*this))
            {
                tWnd.SetActive(TRUE);
                if (itBg != s_bgGeom.end())
                {
                    tWnd.SetRelativePosition(itBg->second.tl, itBg->second.dim);
                    tWnd.SetRelativePosition(itBg->second.tl, itBg->second.dim);
                }
                else if (vecDim.x == 230.0f && vecDim.y == 368.0f)
                {
                    const Vector2D vecOrigTL(vecTL.x, vecTL.y / 0.8f);
                    const Vector2D vecOrigDim(230.0f, 460.0f);
                    tWnd.SetRelativePosition(vecOrigTL, vecOrigDim);
                    tWnd.SetRelativePosition(vecOrigTL, vecOrigDim);
                }
                else if (vecDim.x == 230.0f && vecDim.y >= 400.0f)
                    s_bgGeom[tSibling.id.nIDHash] = RowGeom{vecTL, vecDim};
                for (const UIControlItem & tAnySib : tParentGroup.GetChildList())
                {
                    if (!UI_TestID(tAnySib.id) || tAnySib.id == tSibling.id || tAnySib.id == tListBox.GetID()) continue;
                    if (!UI_GetControlFromID(tAnySib.id).IsType(2)) continue;
                    Vector2D vecAnyTL, vecAnyDim;
                    UI_GetWindowFromID(tAnySib.id).GetRelativePosition(vecAnyTL, vecAnyDim);
                    if (vecAnyDim.x == 230.0f && vecAnyDim.y == 368.0f) UI_GetWindowFromID(tAnySib.id).SetActive(FALSE);
                }
                continue;
            }
            if (itBg == s_bgGeom.end())
            {
                if (vecDim.x == 230.0f && vecDim.y == 368.0f)
                {
                    // Already scaled by the item-list path (or the clone); just show it.
                    tWnd.SetActive(TRUE);
                    continue;
                }
                if (vecDim.x != 230.0f || vecDim.y < 400.0f) continue;
                itBg = s_bgGeom.insert(std::make_pair(tSibling.id.nIDHash, RowGeom{vecTL, vecDim})).first;
            }
            // Show the static slot background scaled to the compact pitch so its baked-in
            // slot frames (borders, rivets, dividers) sit behind the full-width tiles,
            // as in vanilla. The item-list path re-shows/re-scales it the same way.
            tWnd.SetActive(TRUE);
            tWnd.SetRelativePosition(Vector2D(itBg->second.tl.x, itBg->second.tl.y * 0.8f),
                                     Vector2D(itBg->second.dim.x, itBg->second.dim.y * 0.8f));
            tWnd.SetRelativePosition(Vector2D(itBg->second.tl.x, itBg->second.tl.y * 0.8f),
                                     Vector2D(itBg->second.dim.x, itBg->second.dim.y * 0.8f));
            std::map<uint64, UIID>::iterator itClone = s_bgClone.find(idParent.nIDHash);
            if (itClone == s_bgClone.end() || !UI_TestID(itClone->second))
            {
                for (const UIControlItem & tAny : tParentGroup.GetChildList())
                {
                    if (!UI_TestID(tAny.id) || tAny.id == tSibling.id) continue;
                    UIControl & tAnyControl = UI_GetControlFromID(tAny.id);
                    if (!tAnyControl.IsType(2)) continue;
                    Vector2D vecAnyTL, vecAnyDim;
                    UI_GetWindowFromID(tAny.id).GetRelativePosition(vecAnyTL, vecAnyDim);
                    if (vecAnyDim.x == 230.0f && vecAnyDim.y == 368.0f && vecAnyTL.y >= 360.0f)
                    {
                        s_bgClone[idParent.nIDHash] = tAny.id;
                        itClone = s_bgClone.find(idParent.nIDHash);
                        break;
                    }
                }
            }
            UIControl * ptClone = NULL;
            if ((itClone == s_bgClone.end() || !UI_TestID(itClone->second)) &&
                (ptClone = UI_CreateControlFromTemplate(tControl.GetUISrcKey(), DynamicControlCreationParams("bgdup", idParent), NULL)) != NULL)
            {
                UIControlGroup & tParentGroupMut = static_cast<UIControlGroup &>(tParent);
                tParentGroupMut.RemoveChild(ptClone->GetID());
                tParentGroupMut.InsertChild(ptClone->GetID(), (int32)nSiblingIndex + 1);
                s_bgClone[idParent.nIDHash] = ptClone->GetID();
                itClone = s_bgClone.find(idParent.nIDHash);
            }
            if (itClone != s_bgClone.end() && UI_TestID(itClone->second))
            {
                UIWindow & tClone = UI_GetWindowFromID(itClone->second);
                tClone.SetActive(TRUE);
                const Vector2D vecCloneTL(itBg->second.tl.x, itBg->second.tl.y + itBg->second.dim.y * 0.8f);
                const Vector2D vecCloneDim(itBg->second.dim.x, itBg->second.dim.y * 0.8f);
                tClone.SetRelativePosition(vecCloneTL, vecCloneDim);
                tClone.SetRelativePosition(vecCloneTL, vecCloneDim);
                tParent.SetRelativePosition(itParent->second.tl, itParent->second.dim);
                tParent.SetRelativePosition(itParent->second.tl, itParent->second.dim);
            }
        }
    }
    sRememberRowChild(idItemUI);
    sCompactWholeRow(idItemUI, !sIsCosmeticCategoryList(*this));
}]=])
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleInventoryCategoryView.cpp"
    [=[    UpdateSelectionUI(idItemUI, fShowSelection);
}
} }]=]
    [=[    UpdateSelectionUI(idItemUI, fShowSelection);
    if (sIsBagCategoryList(tListBox)) sCompactWholeRow(idItemUI, !sIsCosmeticCategoryList(*this));
}
} }]=])

# SetCenterOnParent and the texture-frame setters are declared in UIWindowControl.h but
# have no definitions in the decomp build; supply the trivial ones the BAG tiles rely on.
# Remove these definitions if the decomp ever provides its own.
d3_patch_source("X/Client/UserInterface/Controls/UIWindowControl.cpp"
    --append "void UIWindow::SetCenterOnParent(UICenterOnParent eCenter) { m_eCenterOnParent = eCenter$<SEMICOLON> }")
d3_patch_source("X/Client/UserInterface/Controls/UIWindowControl.cpp"
    --append "void UIWindow::SetTextureFrameScale(Vector2D vecScale) { m_vecTexScale = vecScale$<SEMICOLON> }")
d3_patch_source("X/Client/UserInterface/Controls/UIWindowControl.cpp"
    --append "void UIWindow::SetTextureFrameOffset(Vector2D vecOffset) { m_vecTexOffset = vecOffset$<SEMICOLON> }")

d3_apply_patches()
add_library(d3_decomp OBJECT EXCLUDE_FROM_ALL ${D3_DECOMP_SOURCES})
get_property(_patched_sources GLOBAL PROPERTY D3_PATCHED_SOURCES)
foreach(_entry IN LISTS _patched_sources)
    string(REPLACE "|" ";" _pair "${_entry}")
    list(GET _pair 0 _file)
    list(GET _pair 1 _dir)
    set_source_files_properties("${_file}" TARGET_DIRECTORY d3_decomp PROPERTIES INCLUDE_DIRECTORIES "${_dir}")
endforeach()
target_link_libraries(d3_decomp PRIVATE d3_decomp_flags)
if(D3_NO_SWITCH)
    target_sources(d3_decomp PRIVATE "${_desktop_header}")
    set_property(SOURCE "${_desktop_header_root}/${_desktop_auth_source}"
                        "${_desktop_header_root}/X/Client/Console/LobbyService.cpp"
        TARGET_DIRECTORY d3_decomp APPEND PROPERTY INCLUDE_DIRECTORIES "${_src}/${_desktop_auth_dir}")
endif()


# Libraries the original built with `char` unsigned (recorded in its debug info).
file(GLOB_RECURSE _unsigned_char CONFIGURE_DEPENDS
    "${_contrib}/BlizzardProtoBuf/*.cc" "${_contrib}/DemonWare/*.cpp" "${_contrib}/lua/src/*.c"
    "${_src}/Externals/curl/*.c")
if(D3_NO_SWITCH)
    list(APPEND _unsigned_char "${_desktop_header_root}/${_desktop_auth_source}")
endif()
set_property(SOURCE ${_unsigned_char} TARGET_DIRECTORY d3_decomp APPEND PROPERTY COMPILE_OPTIONS -funsigned-char)

file(GLOB _pcre CONFIGURE_DEPENDS "${_contrib}/PCRE/*.c")
set_source_files_properties(${_pcre} TARGET_DIRECTORY d3_decomp PROPERTIES
    COMPILE_DEFINITIONS HAVE_CONFIG_H
    INCLUDE_DIRECTORIES "${_contrib}/PCRE")

set(_ogg "${_contrib}/OggVorbis")
file(GLOB_RECURSE _ogg_sources CONFIGURE_DEPENDS "${_ogg}/*.c")
set_source_files_properties(${_ogg_sources} TARGET_DIRECTORY d3_decomp PROPERTIES
    COMPILE_OPTIONS "-std=gnu89;-funsigned-char;-ffast-math"
    INCLUDE_DIRECTORIES "${_ogg}/libogg/include;${_ogg}/libvorbis/include;${_ogg}/libvorbis/lib;${_ogg}/libtheora/include")

# LibTomCrypt 1.10 / LibTomMath 0.38, configured as in the decomp.
set(_tom "${_contrib}/DemonWare/external")
file(GLOB_RECURSE _tom_sources CONFIGURE_DEPENDS "${_tom}/libtomcrypt/src/*.c" "${_tom}/libtommath/*.c")
if(D3_NO_SWITCH)
    set(_desktop_link_data "${PROJECT_SOURCE_DIR}/src/desktop/link_data.c")
    target_sources(d3_decomp PRIVATE "${_desktop_link_data}")
    list(APPEND _tom_sources "${_desktop_link_data}")
endif()
set_source_files_properties(${_tom_sources} TARGET_DIRECTORY d3_decomp PROPERTIES
    COMPILE_DEFINITIONS "LTC_SOURCE;ARGTYPE=3;LTC_NO_TEST;LTM_DESC;LTC_NO_CIPHERS;DES;RIJNDAEL;LTC_NO_HASHES;SHA512;SHA384;SHA256;SHA224;SHA1;MD5;TIGER;LTC_NO_PRNGS;YARROW;FORTUNA;YARROW_AES=3;FORTUNA_POOLS=32;FORTUNA_WD=10;XMALLOC=libTomCryptMalloc;XREALLOC=libTomCryptRealloc;XCALLOC=libTomCryptCalloc;XFREE=libTomCryptFree;XQSORT=libTomCryptQsort"
    INCLUDE_DIRECTORIES "${_tom}/libtomcrypt/upstream-headers;${_tom}/libtommath")

# Sources that embed the Switch libc's 32-byte pthread mutex (see the header).
file(GLOB_RECURSE _nnmusl_mutex CONFIGURE_DEPENDS "${_contrib}/Domino/*.cpp" "${_contrib}/blz/src/linux/mutex_linux.cpp")
set_property(SOURCE ${_nnmusl_mutex} TARGET_DIRECTORY d3_decomp APPEND PROPERTY
    COMPILE_OPTIONS "--include=${PROJECT_SOURCE_DIR}/src/compat/d3_nnmusl_mutex_rename.h")
set_property(SOURCE "${_contrib}/BlizzardProtoBuf/2.6.0/src/src/google/protobuf/stubs/common.cc"
    TARGET_DIRECTORY d3_decomp APPEND PROPERTY
    COMPILE_OPTIONS "--include=${PROJECT_SOURCE_DIR}/src/compat/d3_nnmusl_mutex_protobuf.h")
