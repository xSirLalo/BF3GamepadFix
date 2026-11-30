# BF3GamepadFix 0.24.0 — controller and UI scaling ASI

0.23.3 fixes the 0.23.2 startup stack overflow (0xC00000FD) observed in four
local BF3 dumps. The resolver now checks the loaded module handle without a
64 KiB local filename buffer. Large CAS handle-path buffers live on the heap.
Both hook paths have regression coverage on threads with a 64 KiB stack reserve.

Runtime-only x86 package for Battlefield 3 build 1147186. Copy four files beside
bf3.exe: BF3GamepadFix.asi, BF3Controller.ini, winmm.dll and winmm.ini.
The ASI includes 14 guarded UI Scaling Fix patches.
The original Engine.BuildInfo DLL keeps its original name;
no external UI Scaling DLL, proxy replacement or installer is needed.

```ini
[Controller]
PromptStyle=Xbox360
UIScalingFix=1
```

UIScalingFix defaults to 1, including old INIs without the key. Set 0 to disable
integrated UI scaling after restarting the game; controller support stays active.
Invalid values select the documented default 1 and are logged. A compatible fix
already applied by another module is detected without rewriting its patches.
Unknown or mixed UI code is left unchanged and logged; controller hooks retain
their own independent guards. This setting does not revert another module's
patches. It changes HUD/prompt scaling, not display mode, resolution or saves.

No installer, CAS cache or game archive writes. The ASI embeds 38 XOR patches
(1,735,860 bytes), reads only the corresponding original resource ranges, checks
their full SHA256 identities, then checks each generated patch's SHA256 and SHA1.
The original resource and replacement buffers occupy about 3.3 MiB in total,
apart from normal runtime/module overhead. Game metadata identities and CAS sizes
are checked before enabling the hooks. Complete original game files are not
embedded or distributed.

The native CAS stream uses the private ReadFile import at RVA 0x1FBD668, called
from RVA 0xB1763. The import pointer is atomically exchanged; the callback only
patches reads from that exact guarded call-site. Original imports/code elsewhere
are preserved. NtQueryInformationFile confirms synchronous handle mode before a
read is eligible. GetOverlappedResult supplies the actual completed byte count.
Pending/asynchronous reads are passed through without modifying their buffers.
Canonical handle paths identify each source archive on every eligible read;
reused handles cannot retain stale path identities. All intersecting fragments
are compared with the verified original/target buffers before any replacement.
Partial reads, multiple resources in one read, unchanged surrounding data and
repeated reads are supported. Reads from other call-sites and archives pass
through. The existing exact 38-entry SHA1 whitelist and Xbox controller hooks
are retained. Resource-hook installation failure rolls back the controller hooks.

MP fork: the hook now serves every call-site of that import and also plain stream
reads on synchronous handles. Expansion maps (XP1–XP5) keep their own uncompressed
copies of 12 of the patched EBX inside their level superbundles; 663 such copies
(`src/patch/release_dlc_data.inc`) reuse the base deltas and SHA1 rules. Each
expansion pack is an optional group: if its package is missing or a `.toc`, `.sb`
size or copy differs, only that group is skipped and logged. See
`docs/architecture.md` ("Expansion maps").

InitializeASI runs outside DllMain. When unpacked target bytes are already ready,
it initializes immediately. Otherwise a guarded GetProcAddress resolver intercept
returns an ABI-preserving wrapper for the real Engine.BuildInfo module's
getBuildInfo export. Initialization then occurs at the same engine call used by
the previous proxy, outside DllMain. The original export is forwarded with entry
registers/flags and stack arguments preserved. The game's original BuildInfo
module remains in place. The ASI exports only InitializeASI. After unpacking,
the configured UI patches are applied in memory before the controller hooks.

PromptStyle=Xbox360 is the default. PS3 selects the existing optional artwork
overlay; input remains Xbox/XInput. Restart after changing BF3Controller.ini.
The only generated disk output is BF3GamepadFix.log.

Build with MSVC, CMake and a MinHook source directory:

```powershell
cmake -S . -B build -A Win32 -DBF3_MINHOOK_SOURCE_DIR=C:/deps/minhook
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Five automated checks cover deferred resolver startup/ABI, real Windows file
completion and import routing, asynchronous exclusion, rollback, exhaustive small
fragment boundaries, atomic mismatch rejection, supported prompt/config/input
behavior, exact hash rules, UIScalingFix INI defaults/toggle/invalid values,
UI patch enable/disable/repeated application and controller guards after scaling.
The private bf3-real-memory-verification tool accepts GAME ASI [--allow-missing-dlc]
and verifies all 41 real local resource reads plus every expansion copy through the
same native import callback (complete, straddling, fragmented and stream reads), and
unchanged SHA256 of the three original CAS and every expansion .sb/.toc involved.

Local tests passed. Actual BF3 startup and gameplay require the user's in-game
test. Check main menus, infantry,
vehicles, QTE and both prompt styles. Failed guards are reported in the root log.
Licenses/credits are in licenses/ and THIRD_PARTY_NOTICES.txt.
