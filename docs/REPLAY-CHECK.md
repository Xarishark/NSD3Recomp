# Replay check

Compare one function at a time, without a game boot, graphics, network or saves.
The host side compiles the current C++ definitions and their tables from a trusted
NSDiablo3Decomp checkout. The reference side runs the original Switch 2.7.7
AArch64 instructions from **your own** main.elf using Unicorn's dynamic
recompiler. NSD3Recomp builds from source; running that executable twice would
not give an independent oracle. This is a function-level check, not an assertion
of full gameplay parity or a byte-matching compiler test.

## Run locally

From the NSD3Recomp root, with Python 3.10+, a C++17 compiler (set CXX to a
compiler executable if needed), and NSDiablo3Decomp alongside this checkout:

```sh
export D3_DECOMP_DIR=../NSDiablo3Decomp
work=$(mktemp -d)
python3 -m venv "$work/venv"
"$work/venv/bin/python" -m pip install unicorn==2.1.3 pyelftools==0.33
"$work/venv/bin/python" -B tools/replay/check.py \
  --decomp "$D3_DECOMP_DIR" --elf "$D3_DECOMP_DIR/data/2.7.7/main.elf" \
  --case all --seed 42 --out "$work/comparison"
```

Use a **new directory outside Git** for each run. Keep all traces and local
game files private. No ROM filesystem is needed. The ELF digest must match
the public 2.7.7 fingerprint in the Decomp README; the ABI offsets are not
portable to other versions. On Apple silicon Unicorn needs the OS cache-size
query to work. If a sandbox blocks it, use a regular local terminal.

`--case` accepts `rng`, `difficulty`, `loot`, `sno` or `all` (default). The
unsigned 32-bit seed accepts decimal or hex and resets **before each case**.
`inputs.txt` includes the seed and fixture registrations. `decomp.txt` and
`switch.txt` each contain one line per call: request, arrow, return value,
post-call RNG seed and carry. Setup commands don't emit records. The CLI
reports the first differing one-based line and both records, including early
EOF. Exit 0 means equal (or completed source-only run), 1 means a difference,
2 means invalid arguments, setup failure or an execution error. A compiler
failure or unsupported ELF is never counted as a pass.

## Coverage and limits

| Case | Records | What is exercised |
| --- | ---: | --- |
| rng | 64 | RandSetSeed_Internal and sequential RandGetDWord calls on the same RNG. |
| difficulty | 4,200 | PlayerCanPlayHandicap for all 20 tiers, five hero levels, 21 rift values and both privacy modes. Includes private level 70 eligibility through Torment XVI and public rift boundaries (#167). Not menu navigation or the separate in-game one-step rule. |
| loot | 515 | LootGetCatchupLootTreasureClass: low level, exhausted index, active cooldown, then 32 passes through 16 slots at the eligibility boundary. Checks guaranteed and random rolls, including whether a draw was consumed. Not the complete loot generator. |
| sno | 12 | SNOFileLookupGUID on synthetic Actor and Particle maps. Distinguishes G_GoldPickup from G_Gold_Pickup (#144), wrong groups, case changes and misses. A separate source-only test checks the actual desktop registration generator with both names present. |

For loot the harness provides one actor, level/index/cooldown attributes, a clock
and a pointer to the seeded RNG. GlobalSNOGet returns the selected **slot**;
there is no real treasure database, item creation or save. For SNO the harness
supplies short ASCII names and made-up IDs, not a CoreTOC. Both implementations
compute their own particle lookup hashes. The C++ side uses standard containers
and string adapters; the ELF side uses a one-bucket collision chain, a fixture
group name and limited libc callbacks. Neither side is testing an archive
reader. See `fixture.hpp` and `oracle.py` for the precise dependency boundaries.

## Source-only checks and CI

```sh
export D3_DECOMP_DIR=../NSDiablo3Decomp
work=$(mktemp -d)
python3 -B tools/replay/check.py --candidate-only --decomp "$D3_DECOMP_DIR" --out "$work/source"
python3 -B -m unittest discover -s tools/replay -v
```

The GitHub Actions job pins the public Decomp source revision, compiles and
exercises the four C++ fixtures and tests the comparator and failure modes.
It requires neither Unicorn nor player data, uploads nothing and **does not**
establish console parity. Run the local comparison against the Decomp revision
under review. Record the two source revisions, seed, case, counts and exit code
when reporting a regression; don't post the generated files.

## Add a case

1. In `tools/replay/check.py`, extend `CASES` and `commands`. Use bounded,
   deterministic requests with explicit input units. Use a shared seed, not
   precomputed outputs. Specify the observable state before implementing either side.
2. In `source.py`, select the real definitions and tables by declaration. The
   extractor expects a single definition and a closing brace at column zero;
   fail on source drift instead of substituting a hand-written algorithm.
   Include required headers or boundary adapters in `fixture.hpp`, and parse
   and validate the request in `driver.hpp`. Never commit generated C++.
3. Look up the original symbol in Decomp's functions.csv. Add an `Oracle.run`
   branch in `oracle.py` that sets up matching arguments, memory layout and
   signedness. Let the guest execute the function and any logic under test.
   Hook only external services, document each boundary and bound execution.
4. Add source-only tests covering success, rejection and side effects. Run the
   local comparison both alone and in `all`. As a negative control, change one
   result in a throwaway source copy and check that exit 1 names the right line.
   Update the counts and limitations here.
