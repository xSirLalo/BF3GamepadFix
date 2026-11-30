# Verified results

## Local MP fork: expansion maps (XP1–XP5) — 2026-11-29

- `herramientas-analisis/dlc/scan_all.py` walked every bundle the game reads for the
  20 expansion maps (Patch full/delta bundles with their Xpack2–4 bases, Xpack5
  directly). Delta mapping was validated by the SHA1 of every EBX that lies in patch
  pieces (`check_delta.py`, no mismatch) and of every copy that lies in base pieces.
- 663 copies of 12 patched resources, all raw EBX, unsplit, byte-identical to the base
  originals: xpack1 136, xpack2 76, xpack3 144, xpack4 143, xpack5 164. Per resource:
  38 uispawnmenumplogic 135, 40 spawnbuttongraph 20, 39 mpsoldier 135,
  0 animationfreelook 135, 2–7 input concepts 20 each, 34 tooltipsair 43,
  35 tooltipsland 75. No compressed resource (36/37) and no SP/frontend resource
  appears in an expansion bundle.
- `make_dlc_spec.py` generated `release_dlc_data.inc` (5 groups, 68 files, 663 copies)
  and re-read every copy against the pinned original bytes.
- Five Release Win32 CTest checks pass, including new optional-group cases (complete
  group with shared buffers; missing package, changed `.toc`, changed copy and changed
  size each skip only their group) and stream reads without `OVERLAPPED`.
- Real-memory verifier against the installed game: all five groups active; 704
  resources (41 base + 663 copies) read through the native hook as full, straddling,
  partial and stream reads; the 3 CAS files, 32 expansion `.sb` and 36 `.toc` SHA256
  unchanged. The hash-rule generator output stays text-identical (41 rules).
- Not yet checked in game: that BF3 reads these `.sb` ranges through the hooked
  `ReadFile` import on a synchronous handle. The log line
  `Expansion archive first patched-range read: …` confirms it per archive.

## Local MP fork: gadget tooltip and spawn button — 2026-11-29

- Two new EBX resources, built by `herramientas-analisis/make39_40.py` (CAS entry
  SHA1 and every before-value asserted): 39 `characters/soldiers/mpsoldier`
  (two splitter source events swapped) and 40 `ui/flow/graph/spawn/spawnbuttongraph`
  (one UI connection retargeted). The whitelist has 41 entries.
- `patch_tests.cpp` against all 41 staged resources: 41/41 rebuilt byte-identical.
  Generator output is text-identical to `hash_rules_data.inc`. Patched-archive
  SHA256 values for `Data/cas_09.cas` and `Update/Patch/Data/cas_01.cas`/`cas_02.cas`
  were recomputed with every patch applied.
- Five Release Win32 CTest checks pass; the real-memory verifier reads all 41
  embedded resources and confirms the three original CAS hashes.
- Not yet checked in game: the console tooltip row and the console spawn-timer
  screen (modal) on PC.

## Local MP fork: tab bars and KitBar — 2026-11-29

- Both PC UI libraries now carry six edits each: five 28-byte `xenon`
  assignments (the four upstream widgets plus `Widget.Bar.KitBar`) and the
  68-byte `Widget.Button.TabBar` LB/RB gate (two bytes differ). Every span is
  found exactly once; all other movie bytes are unchanged.
- The libraries were rebuilt with the repo's own `prompt_widgets.cpp` and
  `cas_blocks.cpp` against zlib 1.3.1 sources. Plain level-9 streams no longer
  fit the second library's stored size, so the packer also tries one
  `Z_BLOCK` split per 64 KiB block (see `architecture.md`).
- `patch_tests.cpp` against a staged copy of all 39 resources: 39/39 rebuilt
  byte-identical, twelve local UI edits, unrelated UI bytes preserved, PS3 path
  six edits per library, whitelist text-identical to the generator output.
- Five Release Win32 CTest checks pass. The real-memory verifier reads all 39
  embedded resources through the native read hook; the three original CAS
  hashes stay intact. The prompt-hook test passes with both new Xbox libraries
  as fixtures.
- No in-game test yet: whether the engine delivers `Action_TabLeft/TabRight`
  to PC tab bars from the pad is inferred from the shared dispatcher, not seen.

## 0.24.0 ASI runtime — 2026-11-01

- Five Release Win32 CTest checks pass: deferred bootstrap, native resource I/O,
  guarded ASI loading, prompt hooks and runtime/config/UI behavior.
- The two API hook paths pass on threads with a 64 KiB stack reserve, covering
  the stack overflow observed in the 0.23.2 trial.
- All 38 embedded patches reproduce the expected resource identities through
  full and fragmented native reads. All three original CAS hashes remain intact.
- All 14 UI guards match the actual unpacked supported BF3 image.
- UIScalingFix defaults to 1. Tests cover 0/1, missing and invalid values, disabled
  writes, already-applied patches and rejection of unknown or mixed UI bytes.
- The original BuildInfo DLL retains its stock hash; no CAS cache is generated.

Actual gameplay validation of this ASI build and full campaign coverage remain
pending. Earlier gameplay confirmation of prompt artwork does not establish
startup or campaign coverage for the new loader path.

## 0.22.4 single-EXE installer

The release embeds the existing verified 0.22.3 runtime and all 38 XOR patches in
the GUI executable. The embedded-package test validates every file checksum,
both prompt settings, preservation of unrelated INI keys and a failed write.
The transaction and CLI fixture suites continue to verify install, rollback,
exact restore, configuration preservation and rejection of altered input files.

The GUI has been used to install on a local supported game. The compact layout,
radio selection, icon repaint and disabled Installed button were reviewed locally.
Full campaign coverage is ongoing. This installer change does not alter the
runtime DLL, patched resources, user sensitivity or camera response settings.

## 0.22.3 original ZIP package

The publishable tree includes a standalone C++ installer in addition to the
unchanged runtime and resource generator. Eight offline checks pass: four runtime
checks, two resource checks and two installer checks. The installer CLI fixture
exercises fresh install, repeated install, status, restore, migration from an
existing UI fix, preserving a PS3 config, and refusing altered archives, metadata
or patch data. The transaction test exercises real file writes and rollback after
an injected range-write failure or a blocked DLL replacement.

All 38 XOR patches reproduce the existing payload identities in both directions.
The package retains the exact installed 0.22.3 DLL SHA256
`a2c97811f0548bab3d0060be9bf23b901c68a05b04e29f3bcc4e92c160da7d13`.
The public installer also successfully verified all three real installed archives,
15 metadata files and 38 XOR patches in read-only status mode. It has not been run
in install/remove mode on the working development game. PS3 in-game presentation
and full campaign coverage still require gameplay verification.

## 0.22.3 prompt configuration

Verified offline on 2026-10-07 with Release Win32 runtime and x64 tools builds:

- All 38 Xbox resources and the SHA1 whitelist still reproduce 0.22.2 exactly.
- Original binding-hook code, native pad IDs, all 14 scaling patches and stored
  archive/metadata bytes are unchanged.
- INI reads, case/whitespace handling, absent files/keys, invalid values and the
  Xbox fallback pass tests.
- Two PS3 libraries retain their decoded lengths. Four local assignments and
  one QTE lookup per library are the only edited spans; 73 bytes differ in each.
- Independent AVM1 execution verifies balanced stacks and local `ps3` values.
  All other 264/base and 232/patched classes, constant pools, instruction offsets
  and the shared Win32 platform remain unchanged.
- Both QTE dictionaries are retained verbatim. The PS3 lookup uses the six
  existing Xbox physical-button IDs.
- A synthetic native-ABI constructor is actually detoured in a separate process.
  Tests cover argument/return preservation, both real local movie fixtures,
  source immutability, stable copy lifetime, corrupt data, reused addresses,
  access-fault fallback with lock release, and clean hook removal.
- Proxy export forwarding and original file I/O/signature behavior pass.

Six CTest tests cover the runtime/configuration and resource generation when
private fixtures are supplied. No game binaries or fixture movies are included
in the source project. These tests do not replace a visual/input test inside BF3.

## Original C++ migration

The C++ migration was checked on 2026-10-07 using MSVC 19.44 / Visual Studio 2022,
a Release x86 DLL build, a Release x64 tools build, and zlib 1.3.1.

| Check | Result |
| --- | --- |
| Own C++ code compiled with `/W4 /WX` | Passed |
| Original input/scenario/configuration resource reproduction | 36/36 byte-identical |
| Both compressed PC UI libraries | 2/2 byte-identical |
| Full patched resource SHA256 and SHA1 | 38/38 exact matches |
| Generated runtime whitelist | Text-identical to the checked-in C++ table |
| Local UI assignments | Four per library, eight total |
| UI bytes outside the assignments | Unchanged |
| CAS multi-block roundtrip, size budget, truncation guards | Passed |
| Wrong original-resource identity and missing UI assignment guards | Passed |
| Native pad selection with keyboard/pad mixed vectors and different contexts | Passed |
| Shared Win32 UI guard and truncated/mismatched image rejection | Passed |
| Original UI scaling patch bytes and page-protection restoration | All 14 passed |
| Exact whitelist entries and rejection of near misses/original digests | Passed |
| Isolated proxy `getBuildInfo` forwarding | Passed |
| Synthetic file I/O and original valid/invalid RSA verification | Passed |

Four CTest tests were run: `patch-unit`, `release-parity`, `runtime-unit`, and
`proxy-forwarding`. The standalone C++ CLI also generated a complete output stage.

The existing source project and installed 0.22.2 binary were preserved. The new
DLL was not installed into the game during migration.

These checks establish source/build parity and offline behavior. They do not
exercise runtime detours inside BF3, mission loading, every campaign prompt, or
the game's actual controller processing. In-game verification remains pending.
