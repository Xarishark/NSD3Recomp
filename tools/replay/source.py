"""Build only the functions under test from a local, trusted Decomp checkout."""
import os
from pathlib import Path
import re
import subprocess


def block(source, declaration):
    # Deliberately narrow: no forward declarations, no indentation of closing braces.
    matches = re.findall(r"^" + declaration + r"[^;{]*\{.*?^\};?", source, re.M | re.S)
    if len(matches) != 1:
        raise ValueError(f"expected one definition matching {declaration!r}, found {len(matches)}")
    return matches[0]


def generate(decomp):
    src = decomp / "src"
    common = src / "X/Common"
    player = (common / "Player.cpp").read_text()
    loot = (src / "X/Server/Loot/Loot.cpp").read_text()
    sno = (common / "SNO/SNOFiles.cpp").read_text()
    archive = (common / "Console/IO/ConsoleIO_Archive.cpp").read_text()
    hashes = (src / "BlizzardCore/Source/Packages/Util/Package_Util.cpp").read_text()
    random = (src / "X/Sigma/Random.cpp").read_text()
    global_ids = (common / "GlobalSNO.h").read_text()
    # Same enum values as the current checkout, not an embedded copy of the table.
    enum = block(global_ids, r"enum (?=\{\s*GLOBALSNO_INVALID)")
    return "\n".join([
        '#include "fixture.hpp"',
        block(random, r"void RandSetSeed_Internal\("),
        block(random, r"uint32 RandGetDWord\("),
        block((common / "Player.h").read_text(), r"struct HandicapLevelLimitation "),
        block(player, r"struct GameHandicapLevelLimitation "),
        block(player, r"static const GameHandicapLevelLimitation scgarGameHandicapLevelLimitations\["),
        "static_assert(HC_NUM_HANDICAP_LEVELS == 20);",
        block(player, r"bool PlayerCanPlayHandicap\("),
        enum,
        block(loot, r"struct CatchupTreasureClass "),
        block(loot, r"static const CatchupTreasureClass ctCatchupTreasureClasses\["),
        next(line for line in loot.splitlines() if line.startswith("static const int32 scgNumCatchupTreasureClasses =")),
        "static_assert(sizeof(ctCatchupTreasureClasses)/sizeof(*ctCatchupTreasureClasses) == 16);",
        block(loot, r"SNO LootGetCatchupLootTreasureClass\("),
        "namespace Blizzard { namespace Util {",
        block(hashes, r"namespace DefaultHashValues "),
        block(hashes, r"uint64 Hash64More\("),
        block(hashes, r"uint64 Hash64\(const void"),
        block(hashes, r"uint64 Hash64\(char"),
        "}}",
        "namespace Console { namespace IO {",
        block(archive, r"uint64 CPKArchive::GetFileHash\("),
        "}}",
        block(sno, r"static BOOL cgsfSNOGroupNeedsName\["),
        block(sno, r"static BOOL sSNOGroupNeedsName\("),
        block(sno, r"static void sSet8BytesStringFromHash\("),
        block(sno, r"static uint64 sSNOFileToHash\("),
        next(line for line in sno.splitlines() if line.startswith("LPCSTR cgszInvalidSnoName =")),
        block(sno, r"SNO SNOFileLookupGUID\("),
        '#include "driver.hpp"',
    ])


def build(decomp, scratch):
    unit = scratch / "runner.cpp"
    unit.write_text(generate(decomp))
    exe = scratch / ("candidate.exe" if os.name == "nt" else "candidate")
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O2", "-I",
                    str(Path(__file__).resolve().parent), "-I", str(decomp / "src"),
                    str(unit), "-o", str(exe)], check=True)
    return exe
