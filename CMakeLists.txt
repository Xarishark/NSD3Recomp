cmake_minimum_required(VERSION 3.24)
project(NSD3Recomp LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJCXX)   # the Metal driver (src/gfx/metal/nvn_metal.mm)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    enable_language(OBJC)     # SDL's UIKit code (.m), built here for iOS; else compiled as Objective-C++
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Windows is LLP64 (`long` is 32 bits); the game is written for LP64 (64 bits, as on the
# Switch, macOS and Linux). Every file is compiled through tools/lp64_launcher.py, which
# turns the project's own `long` into `long long` and leaves system headers alone.
if(WIN32)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(CMAKE_C_COMPILER_LAUNCHER "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/lp64_launcher.py")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/lp64_launcher.py")
    # MinGW lays out bit-fields of mixed types the Microsoft way; the game's structures
    # (ActorCommonData and others, checked by the decomp's layout asserts) need the
    # GCC/Switch layout. Windows' own structures use bit-fields of one type, which come
    # out the same either way.
    add_compile_options(-mno-ms-bitfields)
    # A rewritten (64-bit) long going into a Windows structure's own 32-bit long, such
    # as timespec.tv_nsec, is narrowing to C++; the values fit.
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wno-c++11-narrowing>)
endif()

# A private copy of the C++ standard library.
#
# The game defines the global operator new and delete on its own heap, as it does on
# the Switch, where the C++ library is linked into the program. With the system's
# shared C++ library that cannot work: either the system's libraries end up
# allocating from the game's heap, or memory allocated on one side is freed on the
# other. So this program gets its own static C++ library, built against the same
# headers, and shares no C++ symbols with the system. It comes from an LLVM
# installation (on macOS: `brew install llvm`; on Ubuntu:
# `apt install libc++-18-dev libc++abi-18-dev`, root /usr/lib/llvm-18).
# On Windows the llvm-mingw toolchain's own libc++ is used, linked statically (-static
# below): a Windows program's symbols are never shared with the system's DLLs.
# On Android the NDK's own libc++ is linked statically (ANDROID_STL=c++_static, the
# android-* presets), and libmain.so exports only SDL_main (cmake/android_exports.map).
# iOS and the iOS Simulator have no such LLVM installation: tools/ios_setup.py builds libc++
# and libc++abi from LLVM's source for the iOS SDK (docs/IOS.md) into build/ios-deps/.
if(WIN32 OR ANDROID)
    set(D3_LIBCXX_LIB "")
elseif(IOS)
    if(CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator")
        set(_libcxx_root "${PROJECT_SOURCE_DIR}/build/ios-deps/libcxx-iossim")
    else()
        set(_libcxx_root "${PROJECT_SOURCE_DIR}/build/ios-deps/libcxx-ios")
    endif()
elseif(APPLE)
    set(_libcxx_root "/opt/homebrew/opt/llvm")
else()
    # Debian and Ubuntu's newest /usr/lib/llvm-*, if any (the Linux release names its own).
    set(_libcxx_root "")
    file(GLOB _llvm_roots "/usr/lib/llvm-*")
    if(_llvm_roots)
        list(SORT _llvm_roots COMPARE NATURAL ORDER DESCENDING)
        list(GET _llvm_roots 0 _libcxx_root)
    endif()
endif()
if(NOT WIN32 AND NOT ANDROID)
set(D3_LIBCXX_ROOT "${_libcxx_root}" CACHE PATH "LLVM installation providing a static libc++")
# Homebrew keeps the archives in lib/c++/, Debian and Ubuntu in lib/, LLVM's own release
# (the Linux release's toolchain) in lib/<target>/.
set(D3_LIBCXX_LIB "")
file(GLOB _libcxx_target_dirs "${D3_LIBCXX_ROOT}/lib/*-linux-gnu")
foreach(_dir "${D3_LIBCXX_ROOT}/lib/c++" "${D3_LIBCXX_ROOT}/lib" ${_libcxx_target_dirs})
    if(NOT D3_LIBCXX_LIB AND EXISTS "${_dir}/libc++.a")
        set(D3_LIBCXX_LIB "${_dir}")
    endif()
endforeach()
if(NOT D3_LIBCXX_LIB AND IOS)
    message(FATAL_ERROR "No static libc++ for iOS in ${D3_LIBCXX_ROOT}. Build it with "
        "python3 tools/ios_setup.py --libcxx-only (docs/IOS.md) or set D3_LIBCXX_ROOT.")
endif()
if(NOT D3_LIBCXX_LIB)
    message(FATAL_ERROR "No static libc++ in ${D3_LIBCXX_ROOT}. Install LLVM's libc++ (macOS: brew install llvm; "
        "Ubuntu: apt install libc++-18-dev libc++abi-18-dev) or set D3_LIBCXX_ROOT.")
endif()
add_compile_options(
    "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:-nostdinc++>"
    # Quoted: SHELL: splits on spaces, and the path can hold one (RecompLauncher's
    # "Recomp Library" folder, issue #30).
    "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:SHELL:-isystem \"${D3_LIBCXX_ROOT}/include/c++/v1\">")
endif()

# Android: everything is linked into one shared library, libmain.so, that SDL's Java
# activity loads (android/, docs/ANDROID.md).
if(ANDROID)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    # The NDK's default flags fortify the C library's string functions, which turns them into
    # inline wrappers; the middleware declares functions of those names itself (see
    # _FORTIFY_SOURCE=0 in cmake/DecompSources.cmake).
    foreach(_flags CMAKE_C_FLAGS CMAKE_CXX_FLAGS)
        string(REPLACE "-D_FORTIFY_SOURCE=2" "" ${_flags} "${${_flags}}")
    endforeach()
endif()

# iOS and iPadOS (the ios-sim and ios-arm64 presets, docs/IOS.md): an app bundle drawing with
# the Metal renderer, its files in the app's Documents folder (src/host/ios.mm).
if(IOS)
    add_compile_definitions(D3_IOS=1)
endif()

option(D3_NO_SWITCH "Build offline from desktop v1 inputs, without the Switch executable or RomFS" OFF)
option(D3_DEDICATED_PROBE "Build only the private, no-network dedicated simulation probe" OFF)
if(D3_DEDICATED_PROBE AND (NOT D3_NO_SWITCH OR WIN32))
    message(FATAL_ERROR "The dedicated probe requires a POSIX PS4-backed desktop build (D3_NO_SWITCH=ON)")
endif()
option(D3_HEADLESS_HOST "Build a headless LAN host: no window or sound, hosts Local Communication and enters the game by itself" OFF)
if(D3_HEADLESS_HOST AND D3_DEDICATED_PROBE)
    message(FATAL_ERROR "D3_HEADLESS_HOST and D3_DEDICATED_PROBE are separate builds")
endif()
option(D3_PCM_BANKS "Do not use executable-derived FMOD Vorbis setups; use PCM banks" OFF)
include(cmake/Decomp.cmake)
# This branch builds game version 2.7.7 (the decomp's dev branch); the 2.6.2 branches of
# both repositories build 2.6.2. 2.7.7 ships no debug file, so symbol names and addresses
# come from the decomp's data/2.7.7 folder and data sizes from the 2.6.2 debug file.
# Where the game's data is read from by default. Never inside version control.
if(D3_NO_SWITCH)
    set(_default_game_dir "${PROJECT_SOURCE_DIR}/game/desktop-v1")
    set(_default_save_dir "${PROJECT_SOURCE_DIR}/save/desktop-v1")
else()
    set(_default_game_dir "${PROJECT_SOURCE_DIR}/game/2.7.7")
    set(_default_save_dir "${PROJECT_SOURCE_DIR}/save/2.7.7")
endif()
set(D3_GAME_DIR "${_default_game_dir}" CACHE PATH "Private runtime asset directory for the selected profile")
if(NOT EXISTS "${D3_DECOMP_ROOT}/data/2.7.7/functions.csv")
    message(FATAL_ERROR "The decomp at ${D3_DECOMP_ROOT} has no data/2.7.7: this branch builds 2.7.7, "
        "so check out the decomp's dev branch there (for 2.6.2, use the 2.6.2 branch of both repositories).")
endif()
# Target d3_decomp: the decomp's sources (game and middleware).
include(cmake/DecompSources.cmake)

# The host program is defined at the end of this file, once every part exists.

# The platform layer: everything that replaces the Switch underneath the game.
file(GLOB_RECURSE D3_PLATFORM_SOURCES CONFIGURE_DEPENDS
    src/nn/*.c src/nn/*.cpp src/gfx/*.c src/gfx/*.cpp
    src/libc/*.c src/replace/*.c src/host/unimplemented.c src/host/crash.c src/host/window.cpp src/host/keys.cpp src/host/audio.cpp
    src/host/mod_settings.cpp src/host/startup.cpp src/host/frame_log.cpp src/host/game_clock.cpp src/host/pack.cpp src/host/restart.cpp src/host/tommath_cutoffs.c src/host/touch.cpp src/host/zar.cpp src/host/discord.cpp
    src/gfx/*.mm src/host/android.cpp)
# The renderer: Metal on macOS, Vulkan elsewhere (src/gfx/vulkan/; it needs only the
# Vulkan headers, the GPU driver supplies the rest). Without the headers a stand-in with
# the same entry points leaves the do-nothing driver to run alone (src/gfx/headless/).
list(FILTER D3_PLATFORM_SOURCES EXCLUDE REGEX "/src/gfx/(metal|headless|vulkan)/")
# D3_MAC_VULKAN=ON draws with the Vulkan renderer on macOS too, through MoltenVK (Homebrew's
# molten-vk, vulkan-loader and vulkan-headers), to test it without a Windows or Linux machine.
# Run with SDL_VULKAN_LIBRARY=/opt/homebrew/lib/libvulkan.dylib.
option(D3_MAC_VULKAN "macOS: draw with the Vulkan renderer through MoltenVK (for testing it)" OFF)
if(NOT APPLE OR D3_MAC_VULKAN)
    file(GLOB _vk_headers "${PROJECT_SOURCE_DIR}/build/win-tools/vulkan-headers/*/include")
    find_path(D3_VULKAN_INCLUDE vulkan/vulkan.h HINTS ${_vk_headers}
        DOC "Folder holding vulkan/vulkan.h (Vulkan-Headers, the Vulkan SDK, or libvulkan-dev)")
endif()
if(D3_DEDICATED_PROBE)
    list(APPEND D3_PLATFORM_SOURCES src/gfx/headless/nvn_headless.cpp src/host/dedicated_probe.cpp)
elseif(D3_HEADLESS_HOST)
    message(STATUS "Renderer: none (headless LAN host)")
    list(APPEND D3_PLATFORM_SOURCES src/gfx/headless/nvn_headless.cpp)
elseif(IOS)
    list(APPEND D3_PLATFORM_SOURCES src/gfx/metal/nvn_metal.mm src/host/ios.mm)
elseif(APPLE AND NOT D3_MAC_VULKAN)
    list(APPEND D3_PLATFORM_SOURCES src/gfx/metal/nvn_metal.mm)
elseif(D3_VULKAN_INCLUDE)
    message(STATUS "Renderer: Vulkan (headers in ${D3_VULKAN_INCLUDE})")
    list(APPEND D3_PLATFORM_SOURCES src/gfx/vulkan/nvn_vulkan.cpp src/gfx/vulkan/vk_post.cpp src/gfx/vulkan/vk_fsr3.cpp)
else()
    message(STATUS "Renderer: none (no Vulkan headers found; set D3_VULKAN_INCLUDE)")
    list(APPEND D3_PLATFORM_SOURCES src/gfx/headless/nvn_headless.cpp)
endif()
# Default entry points of the do-nothing graphics driver, from the decomp's NVN header.
set(D3_NVN_NULL "${CMAKE_BINARY_DIR}/generated/nvn_null_defaults.c")
# NSDiablo3Decomp's bootstrap writes the entry-point names to this file instead of the header.
set(_nvn_entries "${D3_DECOMP_ROOT}/src/X/Common/generated-game-data/nvn_entry_points.inc")
if(NOT EXISTS "${_nvn_entries}")
    set(_nvn_entries "")
endif()
add_custom_command(OUTPUT "${D3_NVN_NULL}"
    COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/tools/gen_nvn_null.py" "${D3_DECOMP_ROOT}" "${D3_NVN_NULL}"
    DEPENDS tools/gen_nvn_null.py "${D3_DECOMP_ROOT}/src/NintendoSDK/Include/nvn/nvn_CppFuncPtrImpl.h"
            "${D3_DECOMP_ROOT}/src/NintendoSDK/Include/nvn/nvn_Cpp.h" ${_nvn_entries}
    COMMENT "Generating the do-nothing graphics driver's entry points")
add_library(d3_platform OBJECT ${D3_PLATFORM_SOURCES} "${D3_NVN_NULL}")
if(WIN32)
    # POSIX names MinGW lacks (pread, gmtime_r, ...), for this repository's own code.
    target_compile_options(d3_platform PRIVATE -include "${PROJECT_SOURCE_DIR}/src/compat/win32/d3_posix.h")
    target_include_directories(d3_platform PRIVATE src/compat/win32)
endif()
# Window and input. SDL2 must be installed (on macOS: Homebrew's sdl2). For Android it is
# built here from SDL's source, downloaded at configure time, as the shared library
# libSDL2.so that SDL's Java activity loads; the Gradle project (android/) takes SDL's Java
# files from the same download. For iOS it is built here the same way, as a static library
# with SDL2main, whose UIKit start-up calls the game's SDL_main.
if(ANDROID OR IOS)
    include(FetchContent)
    set(D3_SDL2_URL "https://github.com/libsdl-org/SDL/releases/download/release-2.30.12/SDL2-2.30.12.tar.gz"
        CACHE STRING "SDL2 source archive for Android")
    set(D3_SDL2_SHA256 "ac356ea55e8b9dd0b2d1fa27da40ef7e238267ccf9324704850d5d47375b48ea"
        CACHE STRING "SHA-256 of D3_SDL2_URL")
    FetchContent_Declare(SDL2 URL "${D3_SDL2_URL}" URL_HASH "SHA256=${D3_SDL2_SHA256}" DOWNLOAD_EXTRACT_TIMESTAMP ON)
    if(IOS)
        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
        set(SDL_STATIC ON CACHE BOOL "" FORCE)
    else()
        set(SDL_SHARED ON CACHE BOOL "" FORCE)
        set(SDL_STATIC OFF CACHE BOOL "" FORCE)
    endif()
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(SDL2)
    if(IOS AND NOT TARGET SDL2::SDL2)
        add_library(SDL2::SDL2 ALIAS SDL2-static)
    endif()
    # Where the Gradle project finds SDL's Java files (android/app/build.gradle).
    file(WRITE "${CMAKE_BINARY_DIR}/sdl2-source.txt" "${sdl2_SOURCE_DIR}")
else()
    find_package(SDL2 REQUIRED)
endif()
# GPUs without BC texture formats (most phones' and some emulators') get BC textures decoded
# on the CPU at upload (src/gfx/vulkan/nvn_vulkan.cpp), with bcdec (MIT or the Unlicense),
# downloaded here at a fixed version.
if(ANDROID OR IOS)
    set(_bc_decode_default ON)
else()
    set(_bc_decode_default OFF)
endif()
option(D3_BC_DECODE "Decode BC textures on the CPU where the GPU lacks them (downloads bcdec.h)" ${_bc_decode_default})
if(D3_BC_DECODE AND (D3_VULKAN_INCLUDE OR IOS))
    set(_bcdec "${CMAKE_BINARY_DIR}/generated/bcdec/bcdec.h")
    if(NOT EXISTS "${_bcdec}")
        file(DOWNLOAD "https://raw.githubusercontent.com/iOrange/bcdec/80859ed3b7afb1c527a2a99d70c61457bea72d0c/bcdec.h"
            "${_bcdec}" EXPECTED_HASH SHA256=134520764d96f70a27db814173616c89ad85db95fbd3328417c7a8c77e7ca189 STATUS _bcdec_status)
        list(GET _bcdec_status 0 _bcdec_code)
        if(NOT _bcdec_code EQUAL 0)
            message(FATAL_ERROR "Could not download bcdec.h (${_bcdec_status}); or configure with -DD3_BC_DECODE=OFF")
        endif()
    endif()
    target_include_directories(d3_platform PRIVATE "${CMAKE_BINARY_DIR}/generated/bcdec")
    target_compile_definitions(d3_platform PRIVATE D3_BC_DECODE)
endif()
# A PS4 copy kept as a ZArchive (.zar, as shadPS4 runs it) is read in place (src/host/zar.cpp):
# its blocks are zstd frames, decompressed with zstd's decoder (BSD-3-Clause), built here from
# its source: the release's toolchain/zstd (tools/release/make_release*.py; D3_ZSTD_DIR), or
# downloaded at configure time at a fixed version. Phones and tablets run Switch copies only.
if(ANDROID OR IOS)
    set(_zar_default OFF)
else()
    set(_zar_default ON)
endif()
option(D3_ZAR "Read a PS4 copy kept as a .zar (builds zstd's decoder)" ${_zar_default})
set(D3_ZSTD_DIR "" CACHE PATH "zstd's source (the folder holding lib/zstd.h); empty: downloaded")
if(D3_ZAR)
    set(_zstd "${D3_ZSTD_DIR}")
    if(NOT _zstd)
        set(_zstd "${CMAKE_BINARY_DIR}/generated/zstd-1.6.0")
        if(NOT EXISTS "${_zstd}/lib/zstd.h")
            set(_zstd_archive "${CMAKE_BINARY_DIR}/generated/zstd-1.6.0.tar.gz")
            file(DOWNLOAD "https://github.com/facebook/zstd/releases/download/v1.6.0/zstd-1.6.0.tar.gz" "${_zstd_archive}"
                EXPECTED_HASH SHA256=2ba599ae2a257976278e7e71e998433a387bfd18aa7b78678229fd5d84f5e9b8 STATUS _zstd_status)
            list(GET _zstd_status 0 _zstd_code)
            if(NOT _zstd_code EQUAL 0)
                message(FATAL_ERROR "Could not download zstd (${_zstd_status}); set D3_ZSTD_DIR to its source, or configure with -DD3_ZAR=OFF")
            endif()
            file(ARCHIVE_EXTRACT INPUT "${_zstd_archive}" DESTINATION "${CMAKE_BINARY_DIR}/generated")
        endif()
    endif()
    if(NOT EXISTS "${_zstd}/lib/zstd.h")
        message(FATAL_ERROR "No zstd source in ${_zstd} (it needs lib/zstd.h)")
    endif()
    set(_zstd_sources)
    foreach(_f common/debug common/entropy_common common/error_private common/fse_decompress common/xxhash
            common/zstd_common decompress/huf_decompress decompress/zstd_ddict decompress/zstd_decompress
            decompress/zstd_decompress_block)
        list(APPEND _zstd_sources "${_zstd}/lib/${_f}.c")
    endforeach()
    add_library(d3_zstd STATIC ${_zstd_sources})
    target_include_directories(d3_zstd PUBLIC "${_zstd}/lib")
    target_compile_definitions(d3_zstd PRIVATE ZSTD_DISABLE_ASM ZSTD_LEGACY_SUPPORT=0 XXH_NAMESPACE=D3_ZSTD_)
    set_target_properties(d3_zstd PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(d3_platform PRIVATE d3_zstd)   # its headers; d3 links it (below)
    target_compile_definitions(d3_platform PRIVATE D3_ZAR)
    message(STATUS "PS4 .zar copies: read in place (zstd from ${_zstd})")
endif()
target_include_directories(d3_platform PRIVATE src)
if(NOT D3_DEDICATED_PROBE AND NOT D3_HEADLESS_HOST AND (NOT APPLE OR D3_MAC_VULKAN) AND D3_VULKAN_INCLUDE)
    target_include_directories(d3_platform PRIVATE "${D3_VULKAN_INCLUDE}")
    target_compile_definitions(d3_platform PRIVATE D3_VULKAN)
endif()
target_link_libraries(d3_platform PRIVATE SDL2::SDL2)
include(cmake/Overlay.cmake)   # the overlay menu (F10)
if(D3_DEDICATED_PROBE)
    target_compile_definitions(d3_platform PRIVATE D3_DEDICATED_PROBE=1)
endif()
set_source_files_properties(src/gfx/metal/nvn_metal.mm src/host/ios.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
# Where saves go until milestone 7 settles it. Ignored by git.
set(D3_SAVE_DIR "${_default_save_dir}" CACHE PATH "Folder for save data")
# Translated shaders, made from the player's own game data. Ignored by git.
set(D3_SHADER_CACHE "${PROJECT_SOURCE_DIR}/cache/shaders-2.7.7" CACHE PATH "Folder for translated shaders")
# PS4 shaders translated by tools/ps4shader, named after the Switch shaders they replace.
# Empty: the Switch shaders only. The environment's D3_PS4_SHADERS overrides it.
set(D3_PS4_SHADERS "" CACHE PATH "Folder of PS4 shaders translated by tools/ps4shader (empty: none)")
target_compile_definitions(d3_platform PRIVATE D3_DEFAULT_GAME_DIR="${D3_GAME_DIR}" D3_DEFAULT_SAVE_DIR="${D3_SAVE_DIR}"
    D3_DEFAULT_SHADER_CACHE="${D3_SHADER_CACHE}" D3_DEFAULT_PS4_SHADERS="${D3_PS4_SHADERS}")
# The PS4 pack (D3_PS4_PACK, cmake/DecompSources.cmake): tools/ps4/ps4pack.py writes the chosen
# parts to the save folder's loose/ when the choice (or the tool) changes, deleting the files
# of parts no longer chosen; with none chosen, a pack made before is removed.
if(D3_NO_SWITCH)
    include(cmake/DesktopPack.cmake)
else()
    string(MD5 _ps4_key "${D3_PS4_PACK}|${D3_PS4_DIR}|${D3_SAVE_DIR}")
    set(_ps4_stamp "${CMAKE_BINARY_DIR}/ps4pack-${_ps4_key}.stamp")
    file(GLOB _ps4_old_stamps "${CMAKE_BINARY_DIR}/ps4pack-*.stamp")
    list(REMOVE_ITEM _ps4_old_stamps "${_ps4_stamp}")
    if(_ps4_old_stamps)
        file(REMOVE ${_ps4_old_stamps})
    endif()
    if(D3_PS4_PACK)
        set(_ps4_dir "${D3_PS4_DIR}")
        if(NOT _ps4_dir)
            set(_ps4_dir "${PROJECT_SOURCE_DIR}/game/ps4")
        endif()
        # Either the game folder holding CPKs/, or a folder holding the base game's and the
        # update's side by side (ps4pack.py reads the base, then the update's archives and patches).
        # A copy kept as a .zar (tools/ps4/zar.py), or a folder holding them, is read in place.
        file(GLOB _ps4_games "${_ps4_dir}/*/CPKs" "${_ps4_dir}/*.zar")
        if(NOT EXISTS "${_ps4_dir}/CPKs" AND NOT _ps4_games AND NOT _ps4_dir MATCHES "\\.[zZ][aA][rR]$")
            message(FATAL_ERROR "D3_PS4_PACK needs your PS4 copy in D3_PS4_DIR (or game/ps4): the folder holding CPKs/, or one holding the base game's and the update's folders; ${_ps4_dir} has neither")
        endif()
        set(_ps4_args --ps4 "${_ps4_dir}")
        string(REPLACE "," ";" _ps4_parts "${D3_PS4_PACK}")
        foreach(_part IN LISTS _ps4_parts)
            string(TOLOWER "${_part}" _part)
            if(NOT _part MATCHES "^(textures|video|sound|fonts)$")
                message(FATAL_ERROR "D3_PS4_PACK: '${_part}' is not Textures, Video, Sound or Fonts")
            endif()
            list(APPEND _ps4_args "--${_part}")
        endforeach()
        message(STATUS "Mod: PS4 pack (${D3_PS4_PACK}) from ${_ps4_dir}")
    elseif(EXISTS "${D3_SAVE_DIR}/loose/ps4pack.txt")
        set(_ps4_args --remove)
    endif()
    if(_ps4_args)
        add_custom_command(OUTPUT "${_ps4_stamp}"
            COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/tools/ps4/ps4pack.py" ${_ps4_args} --out "${D3_SAVE_DIR}/loose"
            COMMAND ${CMAKE_COMMAND} -E touch "${_ps4_stamp}"
            DEPENDS "${PROJECT_SOURCE_DIR}/tools/ps4/ps4pack.py"
            COMMENT "PS4 pack: ${_ps4_args}"
            USES_TERMINAL VERBATIM)
        add_custom_target(d3_ps4_pack ALL DEPENDS "${_ps4_stamp}")
    endif()
endif()
set_target_properties(d3_platform PROPERTIES CXX_STANDARD 17)
# Mods of the platform layer. As with the game's mods (cmake/DecompSources.cmake), each
# D3_MOD_* option is only its setting's starting value; the game's Mods menu changes it.
# D3_MOD_FPS=1 (setting fps) shows a frame-rate counter in the window's corner
# (src/gfx/metal/nvn_metal.mm); D3_FPS=1 or 0 when starting the game shows or hides it.
set(D3_MOD_FPS "" CACHE STRING "Mod: frame-rate counter; 1 to turn on, empty for off")
# D3_MOD_FPS_CAP=N (setting fps_cap) paces presenting at N frames a second instead of the
# Switch's 60 (src/gfx/null/nvn_null.cpp); 0 leaves only the game's own limit of 150.
# D3_FPS_CAP=N when starting the game overrides it.
set(D3_MOD_FPS_CAP "" CACHE STRING "Mod: frame-rate cap; empty for the Switch's 60, 0 for none")
if(D3_MOD_FPS_CAP AND NOT D3_MOD_FPS_CAP MATCHES "^[0-9]+$")
    message(FATAL_ERROR "D3_MOD_FPS_CAP must be a number")
endif()
# D3_MOD_LAN (setting lan, at the next start; on unless set empty or 0) carries the game's
# local wireless play (Network Settings > Local Communication) between copies of the game on
# one LAN or VPN (src/nn/ldn/ldn.cpp, docs/LAN-COOP.md); off, local wireless stays
# unavailable as before. D3_LDN_PEERS names hosts a scan cannot reach by broadcast.
set(D3_MOD_LAN "1" CACHE STRING "LAN play through Local Communication; 1 for on (the default), empty or 0 for off")
# Local co-op tells Switch builds and PS4-only builds apart (they number the game's data
# differently and cannot play together).
if(D3_NO_SWITCH)
    target_compile_definitions(d3_platform PRIVATE D3_NO_SWITCH=1)
    # Built with the console's own message formats: its games are the Switch builds' kind.
    if(D3_CONSOLE_FORMATS)
        target_compile_definitions(d3_platform PRIVATE D3_CONSOLE_FORMATS=1)
    endif()
endif()
# D3_MOD_VSYNC=1 (setting vsync) presents in step with the display (src/gfx/metal/nvn_metal.mm),
# which then paces the game at its refresh rate; D3_VSYNC=1 or 0 when starting the game
# overrides it.
set(D3_MOD_VSYNC "" CACHE STRING "Mod: vsync; 1 to turn on, empty for off")
# D3_MOD_ITEM_LABELS=1 (setting item_labels) shows item names on the ground. It starts
# off; the item_filter_* settings start on, so turning it on shows every label type at
# once. The menu writes "-" for a filter the user turns off.
set(D3_MOD_ITEM_LABELS "" CACHE STRING "Mod: item labels on the ground; 1 to turn on, empty for off")
set(D3_MOD_ITEM_FILTER_GOLD "1" CACHE STRING "Mod: label gold piles; 1 for on (the default)")
set(D3_MOD_ITEM_FILTER_CRAFTING "1" CACHE STRING "Mod: label crafting materials; 1 for on (the default)")
set(D3_MOD_ITEM_FILTER_GEMS "1" CACHE STRING "Mod: label gems and jewels; 1 for on (the default)")
set(D3_MOD_ITEM_FILTER_INFERIOR "1" CACHE STRING "Mod: label Inferior items; 1 for on (the default)")
set(D3_MOD_ITEM_FILTER_NORMAL "1" CACHE STRING "Mod: label Normal items; 1 for on (the default)")
set(D3_MOD_ITEM_FILTER_MAGIC "1" CACHE STRING "Mod: label Magic items; 1 for on (the default)")
set(D3_MOD_ITEM_FILTER_SPECIAL "1" CACHE STRING "Mod: label special items; 1 for on (the default)")
set(D3_MOD_ITEM_FILTER_RARE "1" CACHE STRING "Mod: label Rare items; 1 for on (the default)")
set(D3_MOD_ITEM_FILTER_LEGENDARY "1" CACHE STRING "Mod: label Legendary items; 1 for on (the default)")
set(D3_MOD_ITEM_FILTER_SET "1" CACHE STRING "Mod: label set items; 1 for on (the default)")
# D3_MOD_GRAPHICS (set in cmake/DecompSources.cmake): the choices the renderer draws:
#   Anisotropic    16x anisotropic filtering, so slanted textures such as the floor stay sharp;
#   TextureDetail  textures use a sharper mip level (a bias of -0.5);
#   Sharpen        a sharpening filter on the finished picture.
# The first two apply at the next start, Sharpen at once.

if(D3_DEDICATED_PROBE)
    # No LAN, even if the normal default or the build cache enables it.
    set(D3_MOD_LAN "")
endif()

# The mods' settings start from the D3_MOD_* options' values (src/host/mod_settings.cpp);
# the game's Mods menu changes them from there, in <save>/mods.txt.
set(_mod_defaults "")
foreach(_name RUN_SPEED RENDER_SIZE FILTERS GRAPHICS CAMERA_DISTANCE CHASE_CAMERA SEASON SEASON_ROTATE
        CONTROLLER_ICONS CHEATS LOAD_WORLD BLIZZCON DEV_TOOLS MOUSE VENDOR HIDEOUT EXCLUSIVES EDITION_COSMETICS BONUS_ITEMS PVP CORRUPT
        EVENTS WORLD_BOSS_MINUTES RIFT_CLOSE THEME CHALLENGE QOL ANCIENTS ITEM_LEVEL LOOT FPS FPS_CAP LAN VSYNC FXAA TARGET_MARKER MENU_WRAP
        DISCORD DISCORD_APP DISCORD_IMAGE ITEM_LABELS ITEM_FILTER_GOLD ITEM_FILTER_CRAFTING ITEM_FILTER_GEMS
        ITEM_FILTER_INFERIOR ITEM_FILTER_NORMAL ITEM_FILTER_MAGIC ITEM_FILTER_SPECIAL
        ITEM_FILTER_RARE ITEM_FILTER_LEGENDARY ITEM_FILTER_SET)
    string(TOLOWER "${_name}" _key)
    set(_value "${D3_MOD_${_name}}")
    string(REPLACE "\\" "\\\\" _value "${_value}")
    string(REPLACE "\"" "\\\"" _value "${_value}")
    string(APPEND _mod_defaults "    {\"${_key}\", \"${_value}\"},\n")
endforeach()
file(WRITE "${CMAKE_BINARY_DIR}/generated/mod_defaults.inc.new" "${_mod_defaults}")
configure_file("${CMAKE_BINARY_DIR}/generated/mod_defaults.inc.new" "${CMAKE_BINARY_DIR}/generated/mod_defaults.inc" COPYONLY)
set_property(SOURCE src/host/mod_settings.cpp APPEND PROPERTY INCLUDE_DIRECTORIES "${CMAKE_BINARY_DIR}/generated")

# Data that exists in the original program but that the decomp does not define yet,
# written out as C from the player's own dump. The output is game content and stays
# in the build directory.
set(D3_EXTRACTED "${CMAKE_BINARY_DIR}/generated/extracted_data.c")
# 2.7.7 has no debug file: symbol names and addresses from the decomp's data/2.7.7
# folder, and data sizes from the 2.6.2 debug file (your cartridge dump in game/) where known.
set(D3_SYMBOLS_CSV "${D3_DECOMP_ROOT}/data/2.7.7" CACHE PATH "Decomp data/<version> folder to use instead of the dump's debug file")
set(D3_SIZE_HINTS "${PROJECT_SOURCE_DIR}/game/romfs/DiabloIIINX64r.nss" CACHE FILEPATH "The 2.6.2 DiabloIIINX64r.nss, for data sizes")
set(D3_EXTRACTED_FROM "" CACHE PATH "A Switch build's generated/ folder whose extracted_data.c and vorbis_setups.c to use when D3_GAME_DIR has no exefs/main")
set(_extract_args)
# The NDK has llvm-nm but no `nm` on PATH.
set(_extract_nm)
if(ANDROID AND CMAKE_NM)
    set(_extract_nm --nm "${CMAKE_NM}")
endif()
if(D3_SYMBOLS_CSV)
    list(APPEND _extract_args --symbols-csv "${D3_SYMBOLS_CSV}")
    if(D3_SIZE_HINTS)
        list(APPEND _extract_args --size-hints "${D3_SIZE_HINTS}")
    endif()
endif()
if(D3_NO_SWITCH)
    if(D3_SIZE_HINTS)
        message(FATAL_ERROR "D3_NO_SWITCH requires -DD3_SIZE_HINTS=")
    endif()
    if(EXISTS "${D3_GAME_DIR}/exefs/main" OR EXISTS "${D3_GAME_DIR}/romfs/DiabloIIINX64r.nss")
        message(FATAL_ERROR "D3_NO_SWITCH requires a private game root without Switch inputs")
    endif()
elseif(EXISTS "${D3_GAME_DIR}/exefs/main" AND (D3_SYMBOLS_CSV OR EXISTS "${D3_GAME_DIR}/romfs/DiabloIIINX64r.nss"))
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_custom_command(OUTPUT "${D3_EXTRACTED}"
        COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tools/extract_data.py"
                --game "${D3_GAME_DIR}" --out "${D3_EXTRACTED}" ${_extract_args}
                --skip-defined-in "${CMAKE_BINARY_DIR}/decomp_objects.txt" ${_extract_nm}
        DEPENDS tools/extract_data.py config/extract_symbols.txt "${D3_GAME_DIR}/exefs/main"
                $<TARGET_OBJECTS:d3_decomp>
        COMMENT "Extracting data definitions from the game dump")
    # The objects of this build exactly: the object directory can also hold leftovers
    # from source files the decomp has since removed.
    file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/decomp_objects.txt" CONTENT "$<JOIN:$<TARGET_OBJECTS:d3_decomp>,\n>\n")
    add_library(d3_extracted OBJECT "${D3_EXTRACTED}")
    target_compile_options(d3_extracted PRIVATE -w)
elseif(D3_EXTRACTED_FROM AND EXISTS "${D3_EXTRACTED_FROM}/extracted_data.c" AND EXISTS "${D3_EXTRACTED_FROM}/vorbis_setups.c")
    # Another build's extraction from the same copy (the online server's build takes the game's,
    # tools/release.py): for when the copy's program is no longer where the game was set up from
    # (issue #52). Game content, kept in the build directory.
    message(STATUS "Extracted data definitions from ${D3_EXTRACTED_FROM}")
    configure_file("${D3_EXTRACTED_FROM}/extracted_data.c" "${D3_EXTRACTED}" COPYONLY)
    add_library(d3_extracted OBJECT "${D3_EXTRACTED}")
    target_compile_options(d3_extracted PRIVATE -w)
else()
    message(STATUS "No game dump in ${D3_GAME_DIR}: extracted data definitions are not built")
endif()

# PCM banks do not use these FMOD Vorbis headers. Ogg streams have their own headers.
if(D3_NO_SWITCH OR D3_PCM_BANKS)
    add_library(d3_vorbis_setups OBJECT src/audio/vorbis_setups_pcm.c)
elseif(TARGET d3_extracted AND NOT EXISTS "${D3_GAME_DIR}/exefs/main")
    set(D3_VORBIS_SETUPS "${CMAKE_BINARY_DIR}/generated/vorbis_setups.c")
    configure_file("${D3_EXTRACTED_FROM}/vorbis_setups.c" "${D3_VORBIS_SETUPS}" COPYONLY)
    add_library(d3_vorbis_setups OBJECT "${D3_VORBIS_SETUPS}")
elseif(TARGET d3_extracted)
    set(D3_VORBIS_SETUPS "${CMAKE_BINARY_DIR}/generated/vorbis_setups.c")
    add_custom_command(OUTPUT "${D3_VORBIS_SETUPS}"
        COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tools/extract_vorbis_setups.py"
                "${D3_GAME_DIR}/exefs/main" "${D3_VORBIS_SETUPS}"
        DEPENDS tools/extract_vorbis_setups.py tools/extract_data.py "${D3_GAME_DIR}/exefs/main"
        COMMENT "Extracting Vorbis setup packets from the game dump")
    add_library(d3_vorbis_setups OBJECT "${D3_VORBIS_SETUPS}")
endif()

# Gap-fillers written against the decomp's own headers (src/replace/README.md).
file(GLOB D3_REPLACE_SOURCES CONFIGURE_DEPENDS src/replace/*.cc src/replace/*.cpp)
add_library(d3_replace OBJECT ${D3_REPLACE_SOURCES})
target_link_libraries(d3_replace PRIVATE d3_decomp_flags)
set_source_files_properties(src/replace/protobuf_field_skipper.cc PROPERTIES COMPILE_OPTIONS -funsigned-char)   # protobuf's setting

# Sound: the FMOD functions (src/audio/fmod_host.cpp) with a private copy of the
# decomp's Ogg Vorbis decoder, whose memory comes from the host and not from the
# game's heap (src/audio/ogg_alloc.c). The pieces are joined into one object in
# which everything but the FMOD functions is local, so the copy does not collide
# with the one the game itself links for its videos.
set(_d3_ogg "${D3_DECOMP_ROOT}/src/Contrib/Contrib/OggVorbis")
file(GLOB D3_SOUND_VORBIS CONFIGURE_DEPENDS "${_d3_ogg}/libogg/src/*.c" "${_d3_ogg}/libvorbis/lib/*.c")
# The PS4's sound banks are ATRAC9, decoded with LibAtrac9 (MIT; src/audio/libatrac9), kept
# private with the rest of the sound code.
file(GLOB D3_SOUND_ATRAC9 CONFIGURE_DEPENDS src/audio/libatrac9/*.c)
add_library(d3_sound OBJECT src/audio/fmod_host.cpp src/audio/atrac9_bank.cpp src/audio/sound_effects.cpp src/audio/ogg_alloc.c ${D3_SOUND_VORBIS}
    ${D3_SOUND_ATRAC9})
target_link_libraries(d3_sound PRIVATE d3_decomp_flags)
target_compile_options(d3_sound PRIVATE -fvisibility=hidden -w)
set_source_files_properties(${D3_SOUND_VORBIS} PROPERTIES COMPILE_OPTIONS "-std=gnu89;-funsigned-char;-ffast-math")   # as in cmake/DecompSources.cmake
set_source_files_properties(${D3_SOUND_ATRAC9} PROPERTIES COMPILE_OPTIONS "-std=gnu11")
target_include_directories(d3_sound PRIVATE "${_d3_ogg}/libogg/include" "${_d3_ogg}/libvorbis/include" "${_d3_ogg}/libvorbis/lib")
set(D3_SOUND_OBJECT "${CMAKE_BINARY_DIR}/generated/sound.o")
# Apple's ld -r makes the hidden symbols local by itself. GNU ld keeps them global (but
# hidden), and Windows objects have no hidden symbols at all; either way they would
# collide with the game's own Vorbis. So objcopy makes everything local except the
# FMOD functions and the d3_ hooks the rest of the program calls.
set(_d3_sound_localize)
if(NOT APPLE)
    get_filename_component(_cc_dir "${CMAKE_C_COMPILER}" DIRECTORY)
    find_program(D3_OBJCOPY NAMES llvm-objcopy objcopy HINTS "${_cc_dir}" REQUIRED)
    set(_d3_sound_localize COMMAND "${D3_OBJCOPY}" --wildcard "--keep-global-symbol=FMOD_*"
        "--keep-global-symbol=d3_*" "${D3_SOUND_OBJECT}")
endif()
if(WIN32)
    # Windows' linker cannot join objects (-r). The sound objects' own symbols are renamed
    # instead (tools/sound_archive.py) and linked from an archive.
    find_program(D3_NM NAMES llvm-nm nm HINTS "${_cc_dir}" REQUIRED)
    set(D3_SOUND_ARCHIVE "${CMAKE_BINARY_DIR}/generated/sound.a")
    add_custom_command(OUTPUT "${D3_SOUND_ARCHIVE}"
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/sound_archive.py" --objcopy "${D3_OBJCOPY}"
            --nm "${D3_NM}" --ar "${CMAKE_AR}" --out "${D3_SOUND_ARCHIVE}" $<TARGET_OBJECTS:d3_sound>
        DEPENDS d3_sound $<TARGET_OBJECTS:d3_sound> tools/sound_archive.py
        COMMAND_EXPAND_LISTS
        COMMENT "Archiving the sound code with its Vorbis decoder kept private")
    add_custom_target(d3_sound_archive DEPENDS "${D3_SOUND_ARCHIVE}")
    set(D3_SOUND_OBJECT "")
else()
# A cross compiler (the NDK's) is told its target: the clang driver alone defaults to the host's.
set(_d3_sound_target)
if(CMAKE_C_COMPILER_TARGET)
    set(_d3_sound_target "--target=${CMAKE_C_COMPILER_TARGET}")
elseif(IOS)
    # CMake passes the iOS target as -arch, -isysroot and a minimum version, not --target.
    if(CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator")
        set(_d3_sound_target "--target=arm64-apple-ios${CMAKE_OSX_DEPLOYMENT_TARGET}-simulator")
    else()
        set(_d3_sound_target "--target=arm64-apple-ios${CMAKE_OSX_DEPLOYMENT_TARGET}")
    endif()
    list(APPEND _d3_sound_target -isysroot "${CMAKE_OSX_SYSROOT}")
endif()
add_custom_command(OUTPUT "${D3_SOUND_OBJECT}"
    COMMAND "${CMAKE_C_COMPILER}" ${_d3_sound_target} -r -nostdlib -o "${D3_SOUND_OBJECT}" $<TARGET_OBJECTS:d3_sound>
    ${_d3_sound_localize}
    DEPENDS d3_sound $<TARGET_OBJECTS:d3_sound>
    COMMAND_EXPAND_LISTS
    COMMENT "Joining the sound code and its Vorbis decoder")
set_source_files_properties("${D3_SOUND_OBJECT}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
endif()

# No game assets or audio hardware: exercise the same backend with synthetic banks.
if(APPLE AND (D3_NO_SWITCH OR D3_PCM_BANKS))
    add_executable(d3_pcm_probe EXCLUDE_FROM_ALL tools/test_desktop_pcm.cpp
        $<TARGET_OBJECTS:d3_sound> $<TARGET_OBJECTS:d3_vorbis_setups>)
    target_include_directories(d3_pcm_probe PRIVATE "${D3_DECOMP_ROOT}/src")
endif()

# The program: host entry point + game + middleware + platform layer + gap-fillers
# + the selected data profile. Without a profile, only the data check is defined.
if(NOT ANDROID AND NOT IOS)
add_executable(d3_check src/host/main.cpp)
target_compile_definitions(d3_check PRIVATE D3_DEFAULT_GAME_DIR="${D3_GAME_DIR}")
endif()
if(ANDROID OR IOS)
elseif(WIN32)
    target_link_options(d3_check PRIVATE -static)
elseif(NOT APPLE)
    # Compiled against the private libc++'s headers (above), so link that library too;
    # on macOS the system's C++ library is libc++ already.
    target_link_options(d3_check PRIVATE -nostdlib++)
    target_link_libraries(d3_check PRIVATE "${D3_LIBCXX_LIB}/libc++.a" "${D3_LIBCXX_LIB}/libc++abi.a" pthread)
endif()
if(D3_NO_SWITCH OR TARGET d3_extracted)
    set(_data_objects "")
    if(TARGET d3_extracted)
        set(_data_objects $<TARGET_OBJECTS:d3_extracted>)
    endif()
    # The platform layer is linked first so that its start-up code (the crash
    # reporter) runs before the game's static initialisers.
    set(_d3_parts $<TARGET_OBJECTS:d3_platform> src/host/main.cpp
        $<TARGET_OBJECTS:d3_decomp>
        $<TARGET_OBJECTS:d3_replace> ${_data_objects} $<TARGET_OBJECTS:d3_vorbis_setups> "${D3_SOUND_OBJECT}")
    if(ANDROID)
        # libmain.so, beside libSDL2.so in the APK (android/).
        add_library(d3 SHARED ${_d3_parts})
        set_target_properties(d3 PROPERTIES OUTPUT_NAME main)
    elseif(IOS)
        # D3.app: the program and cmake/ios/Info.plist.in. Nothing of the game goes into the
        # bundle; its files are copied into the app's Documents folder (tools/ios_setup.py).
        add_executable(d3 MACOSX_BUNDLE ${_d3_parts})
        set(D3_IOS_BUNDLE_ID "com.nsd3recomp.game" CACHE STRING "iOS app bundle identifier")
        set_target_properties(d3 PROPERTIES
            OUTPUT_NAME D3
            MACOSX_BUNDLE_INFO_PLIST "${PROJECT_SOURCE_DIR}/cmake/ios/Info.plist.in"
            MACOSX_BUNDLE_GUI_IDENTIFIER "${D3_IOS_BUNDLE_ID}"
            MACOSX_BUNDLE_BUNDLE_NAME "Diablo III"
            MACOSX_BUNDLE_BUNDLE_VERSION "1"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "0.1")
    else()
        add_executable(d3 ${_d3_parts})
    endif()
    target_compile_definitions(d3 PRIVATE D3_DEFAULT_GAME_DIR="${D3_GAME_DIR}" D3_WITH_GAME)
    # The version the game prints first in its log (src/host/main.cpp): a release's release.txt
    # (tools/release/make_release.py: its version, then both repositories' commits; this source
    # is <release>/src/recomp), else the checkouts' commits as configured. A report's log then
    # shows which build ran, also one an older release built (issue #32).
    set(_d3_release_txt "${PROJECT_SOURCE_DIR}/../../release.txt")
    get_filename_component(_d3_source_parent "${PROJECT_SOURCE_DIR}/.." ABSOLUTE)
    get_filename_component(_d3_source_parent "${_d3_source_parent}" NAME)
    if(_d3_source_parent STREQUAL "src" AND EXISTS "${_d3_release_txt}")
        file(STRINGS "${_d3_release_txt}" _d3_version_lines)
        string(REPLACE ";" ", " D3_RECOMP_VERSION "${_d3_version_lines}")
    else()
        find_package(Git QUIET)
        set(D3_RECOMP_VERSION "checkout")
        foreach(_d3_repo_name IN ITEMS NSD3Recomp NSDiablo3Decomp)
            set(_d3_repo "${PROJECT_SOURCE_DIR}")
            if(_d3_repo_name STREQUAL "NSDiablo3Decomp")
                set(_d3_repo "${D3_DECOMP_ROOT}")
            endif()
            if(GIT_EXECUTABLE)
                execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${_d3_repo}" describe --tags --always --dirty
                    OUTPUT_VARIABLE _d3_describe OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
            endif()
            if(NOT _d3_describe)
                set(_d3_describe "unknown")
            endif()
            string(APPEND D3_RECOMP_VERSION ", ${_d3_repo_name} ${_d3_describe}")
            unset(_d3_describe)
        endforeach()
    endif()
    string(REGEX REPLACE "[\"\\]" "" D3_RECOMP_VERSION "${D3_RECOMP_VERSION}")
    target_compile_definitions(d3 PRIVATE D3_RECOMP_VERSION="${D3_RECOMP_VERSION}")
    if(D3_DEDICATED_PROBE)
        target_compile_definitions(d3 PRIVATE D3_DEDICATED_PROBE=1)
    endif()
    if(D3_HEADLESS_HOST)
        target_compile_definitions(d3 PRIVATE D3_HEADLESS_HOST=1)
    endif()
    if(D3_NO_SWITCH)
        target_compile_definitions(d3 PRIVATE D3_NO_SWITCH=1 D3_DEFAULT_SAVE_DIR="${D3_SAVE_DIR}"
            D3_DEFAULT_SNO_DIR="${D3_DESKTOP_PACK_DIR}")
        # The console's own save format (cmake/Decomp.cmake): desktop v1 saves are upgraded once.
        if(D3_CONSOLE_FORMATS)
            target_sources(d3 PRIVATE src/desktop/save_upgrade.cpp)
            target_compile_definitions(d3 PRIVATE D3_CONSOLE_FORMATS=1)
            set_property(SOURCE src/desktop/save_upgrade.cpp TARGET_DIRECTORY d3 APPEND PROPERTY
                COMPILE_DEFINITIONS "D3_SAVE_UPGRADE_INC=\"${D3_SAVE_UPGRADE_INC}\"")
        endif()
    endif()
    # zstd's decoder, for a PS4 copy kept as a .zar (D3_ZAR above): d3_platform is an object
    # library taken in as its objects, so its own link items don't reach this link line.
    if(TARGET d3_zstd)
        target_link_libraries(d3 PRIVATE d3_zstd)
    endif()
    # Link the private C++ library and export nothing but main, so that no C++ symbol
    # of this program is shared with the system's libraries (see D3_LIBCXX_ROOT above).
    if(NOT WIN32 AND NOT ANDROID)
        target_link_libraries(d3 PRIVATE "${D3_LIBCXX_LIB}/libc++.a" "${D3_LIBCXX_LIB}/libc++abi.a")
    endif()
    if(ANDROID)
        # The NDK's static libc++ is linked in by the toolchain (ANDROID_STL=c++_static) and
        # kept out of the dynamic table; only SDL_main is exported. 16 KB pages, as Android 15
        # devices may use.
        target_link_options(d3 PRIVATE "-Wl,--exclude-libs,ALL" "-Wl,--version-script=${PROJECT_SOURCE_DIR}/cmake/android_exports.map"
            "-Wl,-z,max-page-size=16384" "-Wl,--no-undefined")
        set_property(TARGET d3 APPEND PROPERTY LINK_DEPENDS "${PROJECT_SOURCE_DIR}/cmake/android_exports.map")
        target_link_libraries(d3 PRIVATE SDL2::SDL2 android log dl m)
    elseif(WIN32)
        # libc++, libunwind and winpthreads linked in, so the .exe needs only SDL2.dll
        # beside it. A Windows program exports nothing unless asked.
        target_link_options(d3 PRIVATE -static)
        add_dependencies(d3 d3_sound_archive)
        target_link_libraries(d3 PRIVATE "${D3_SOUND_ARCHIVE}" SDL2::SDL2 pthread ws2_32 bcrypt)
        target_link_options(d3 PRIVATE -Wl,--error-limit=0)
        add_custom_command(TARGET d3 POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE_DIR:d3>)
        if(D3_HEADLESS_HOST)
            # A console program, so Ctrl-C and closing its window reach it (and it closes the
            # router's ports first). Last on the line, after SDL2's -mwindows.
            target_link_libraries(d3 PRIVATE -Wl,--subsystem,console)
        endif()
    elseif(IOS)
        # main is SDL2main's, which starts UIKit and calls the game's SDL_main.
        target_link_options(d3 PRIVATE -nostdlib++ "-Wl,-exported_symbol,_main")
        target_link_libraries(d3 PRIVATE SDL2::SDL2main SDL2::SDL2 "-framework Metal" "-framework QuartzCore"
            "-framework Foundation" "-framework UIKit" "-framework ImageIO" "-framework CoreGraphics" "-framework CoreText")
        if(NOT CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator")
            target_link_libraries(d3 PRIVATE "-framework MetalFX")   # not in the Simulator's SDK
        endif()
    elseif(APPLE)
        target_link_options(d3 PRIVATE -nostdlib++ "-Wl,-exported_symbol,_main")
        target_link_libraries(d3 PRIVATE SDL2::SDL2 "-framework Metal" "-framework QuartzCore" "-framework Foundation" "-framework AppKit"
            "-framework ImageIO" "-framework CoreGraphics" "-framework CoreText" "-framework MetalFX")
    else()
        # An ELF program exports nothing unless asked; keep libc++'s symbols out of the
        # dynamic table so the system's libraries never bind to them.
        target_link_options(d3 PRIVATE -nostdlib++ "-Wl,--exclude-libs,ALL"
            "-Wl,--version-script=${PROJECT_SOURCE_DIR}/cmake/linux_exports.map")
        set_property(TARGET d3 APPEND PROPERTY LINK_DEPENDS "${PROJECT_SOURCE_DIR}/cmake/linux_exports.map")
        target_link_libraries(d3 PRIVATE SDL2::SDL2 pthread dl m)
    endif()
    set_target_properties(d3_decomp PROPERTIES EXCLUDE_FROM_ALL OFF)
endif()
