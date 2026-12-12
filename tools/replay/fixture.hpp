// Boundary adapters only. source.py supplies all four game functions from Decomp.
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <unordered_map>
#include "X/Sigma/Random.h"
#include "X/Common/GameSwig.h"

using X1HandicapLevel = int32;
using GlobalSNO = int32;
using SNO = int32;
using SNOGroup = int32;
using LPCSTR = const char*;
constexpr int SNO_NONE = -1, INVALID_SNO = -2, SNOGROUP_NONE = -1;

static RNG draws;
static uint32 now;
struct Player { int idPlayerACD; };
enum Attr { ATTRIBUTE_LEVEL, ATTRIBUTE_BOOST_TREASURE_CLASS_INDEX,
            ATTRIBUTE_BOOST_TREASURE_CLASS_NEXT_TIME };
struct ActorCommonData {
    int values[3];
    int AttributesGetInt(Attr key) const { return values[key]; }
};
static ActorCommonData actor;
static ActorCommonData* ACDTryToGet(int id) { return id == 0 ? &actor : nullptr; }
static uint32 GameGetServerTime() { return now; }
static RNG& SGameGetRNG() { return draws; }
// Stop at the chosen treasure-class slot: no actor creation or game databases.
static int GlobalSNOGet(int slot) { return slot; }

namespace Blizzard { namespace String {
static uint Length(const char* s) { return std::strlen(s); }
static void Copy(char* out, const char* s, size_t n) { std::snprintf(out, n, "%s", s); }
static void ToLower(char* s) {
    for (; *s; ++s) *s = static_cast<char>(std::tolower(static_cast<unsigned char>(*s)));
}
}}
namespace Console { namespace IO {
struct CPKArchive { static uint64 GetFileHash(const char*); };
}}
static void strcat_safe(char* out, size_t n, const char* s) {
    std::strncat(out, s, n - std::strlen(out) - 1);
}
static const char* SNOGroupGetName(int group) { return group == 27 ? "Particle" : "Actor"; }
static const char* SNOGetGroupExtension(int) { std::abort(); } // not used without extension
struct SNOFilenameHash {
    std::string value;
    explicit SNOFilenameHash(const uint8* p) : value(reinterpret_cast<const char*>(p), 8) {}
};
struct SNOFilename {
    std::string value;
    explicit SNOFilename(const char* p) : value(p) { Blizzard::String::ToLower(value.data()); }
};
template <typename Key> struct FixtureMap {
    std::unordered_map<std::string, int> entries;
    bool Lookup(const Key& key, SNO& found) const {
        auto i = entries.find(key.value);
        if (i == entries.end()) return false;
        found = i->second;
        return true;
    }
};
using MapStringToSNOHash = FixtureMap<SNOFilenameHash>;
using MapStringToSNO = FixtureMap<SNOFilename>;
static struct Globals {
    MapStringToSNOHash tStringToSNOMapHash[70];
    MapStringToSNO tStringToSNOMap[70];
} globals;
static Globals* sgptSNOGlobals = &globals;
