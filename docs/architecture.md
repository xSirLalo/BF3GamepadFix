# Architecture

The project separates offline resource generation from the runtime DLL. The
resource builder never loads the game DLL. The game DLL never parses release
manifests, compresses UI movies, or runs the builder.

## Runtime

`proxy.cpp` owns the exported `getBuildInfo` wrapper. It preserves incoming x86
registers and flags, initializes the mod once, and jumps to the original export.
The original DLL location is the same as in the private 0.22.2 installation.

`bootstrap.cpp` coordinates startup. `engine.cpp` owns the supported executable
identity and all runtime RVAs. The executable must have the expected PE timestamp,
image size, x86 machine type, and fixed image base. Hook targets and platform
strings also have exact byte guards.

### Supported builds (local MP fork)

`engine.cpp` holds one `BuildProfile` per executable, selected only by PE timestamp plus
SizeOfImage (`detect_build`); an unknown pair changes nothing. Every hook target, guard,
data address and UI scaling table comes from the selected profile. Functions without a
profile argument keep the retail values, so the retail behaviour and its tests are unchanged.

| Build | Timestamp | SizeOfImage |
| --- | --- | --- |
| Retail 1147186 (`bf3.exe`, BF-Portable `lanbf3.exe`) | `0x511C9356` | `0x208A000` / `0x2089000` |
| `bf3_lan.exe` (VeniceXpack5 `Final_server`, co-op) | `0x52396791` | `0x28F3000` |

`bf3_lan.exe` is an internal DICE build with asserts. Its routines were located statically by
comparing each retail routine with operands masked, then reading the result:

| Item | Retail | `bf3_lan.exe` | Evidence |
| --- | --- | --- | --- |
| CAS reader / `call [ReadFile]` / import | `0xb16a0` / `0xb1763` / `0x1fbd668` | `0x123220` / `0x123386` / `0x27cf6e8` | same reader plus an assert block (frame `0x148`); import resolved by name |
| SHA1 finalization | `0xebdd40` | `0x1273310` | identical 64 bytes |
| Button-text formatter | `0x50c550` | `0xb359b0` | identical function; its empty result calls the String thunk `0x25bd` -> `0xd2b0` |
| Pad type interval | `0x1ff604c/4e` | `0x280a194/96` | `PadInputActionData` TypeInfo (VA `0x2c0a180`) +0x14/+0x16, read by the formatter itself |
| UI platform push / `win32` / `xenon` | `0x46540b` / `0x1c70f8c` / `0x1c70f84` | `0x96b49b` / `0x2054440` / `0x2054438` | same message handler |
| GFx memory-file ctor | `0x1367f00` | `0x1769e30` | same ABI (`ret 0Ch`), vtable operand differs |
| Tooltip text return | `0x530594` | `0xb64524` | identical routine; `EntryInputAction` enum identical |
| `AimAssistAllowed` jz / caller | `0xcc256a` / `0xcd70cc` | `0x76702a` / `0x77fc85` | same gate; `fb::Level::isMultiPlayer` (assert string) reads LevelData+0x62 |
| Audio focus node jz / `hasFocus()` | `0x21c8ef` / `0xa7430` | `0x2c4943` / `0x1137c0` | same sound-graph node; `bf3_lan.exe` adds the debug variable `audio-debug-ignore-window-focus` |

**Audio in unfocused windows (`SoundUnfocused`).** The sound-graph node at retail `0x21c830`
(vtable slot `0x1c893e4`) writes `focused ? 1.0 : 0.0` to one of its outputs, with
`focused = EntitySettings.ExecutionMode == ExecutionMode_GameView (1) || hasFocus()`.
`hasFocus()` (`0xa7430`) is the window-active flag (set by the input window procedure on
`WM_ACTIVATEAPP` and clicks) and `GetForegroundWindow() == game window` (or `parentHwnd`).
It is the only audio reader of `hasFocus()` (the other callers are input, cursor, movie and
swap-chain code); its 0.0 output matches the observed silence of every unfocused window.
Message filters on the queue do not stop it: `WM_ACTIVATEAPP` is sent, not posted, so it
reaches the window procedure directly and clears the flag. `SoundUnfocused=1` turns the
GameView `jz` into `jmp` (one byte, guarded by the 41-byte gate including the `hasFocus` call
and the 1.0/0.0 select, plus the 65-byte `hasFocus()` body). No console variable covers it in
retail: `audio-debug-ignore-window-focus` exists only in `bf3_lan.exe` (debug variable,
default off, not a `-Section.Field` setting), and forcing `EntitySettings.ExecutionMode` to
GameView would also change the other routines that read it (editor game-view paths). The window procedures and `hasFocus()` are identical in
both builds, so the reason co-op keeps sounding is not in this code path (most likely the
co-op audio data); the patch is applied there too and only removes the same dependency.

The reflection layouts used by the runtime (`PadInputActionData`, `InputActionData`,
`LevelDescription`) and the 70-entry `EntryInputActionEnum` are identical in both builds.
The 14 UI scaling fixes are relocated in `ui_scaling_data_bf3lan.inc` (each guard includes
unchanged context bytes; the two code caves use the incremental-link thunk padding at
`0x3000`). Two needed more than relocation:

- Commo rose cave: retail reads `g_dxRenderer` (`0x23577d4`) +0x1a4/+0x1a6. The 2011 open
  beta PDB names the global and gives `DxRenderer::m_viewport`/`m_preferredDisplayRect`
  (`ViewportRect {x, y, width, height}`); in `bf3_lan.exe` the renderer fields sit 0x10 later
  (adjacent accessors `lea +0x1a0`/`lea +0x1b0`, `internalSetViewport` writes +0x1a0), so the
  cave reads `g_dxRenderer` (`0x2b13f48`) +0x1b4/+0x1b6.
- Flicker fix: retail chose 1024 or 2048 for the font cache texture with immediates; this build
  reads `UI.FontCacheTexture*` (frontend, default 2048) or `UI.LevelFontCacheTexture*` (in
  game, default 1024). `jz` -> `jmp` keeps the 2048 frontend size in game, as retail does.

The co-op levels (`COOP_*`, Data and Update/Patch) are CAS bundles; every patched resource
they list has the catalog SHA1 and CAS range of the pinned base resource, so they need no
extra copies. `bf3-build-table-tests` checks the table, synthetic images per build, the
`bf3_lan.exe` read-hook ABI and, when the files exist, every guard against `bf3_lan.exe` and
the retail `lanbf3.exe` image on disk (`bf3lan-file-guards`, `retail-file-guards`).
`bf3-real-memory-verification ... --bf3lan` drives the real resources through the co-op reader ABI.

`ui_scaling.cpp` contains the 14 retained upstream scaling patches. It checks all
expected bytes before the first write, restores page protection after writes, and
attempts rollback on an OS write failure. These addresses and replacement bytes
are identical to the previous source. See `licenses/UI-Scaling.txt`.

`hooks.cpp` installs two MinHook detours:

1. SHA1 finalization remaps only an exact digest from the 41-entry release
   whitelist to its original catalog identity. Other hashes are untouched.
2. Button-text formatting returns the native GFx frame from the active
   `PadInputActionData`. It calls the game's own String constructor and falls back
   to the original formatter when no supported pad frame exists.

`input_frames.cpp` isolates the game vector ABI, type interval, action field
offsets, and original frame names. Static assertions require the 32-bit layout.
Keyboard actions are skipped when choosing a pad frame. No label matching,
translated-text matching, or hardcoded tank/gunner keyboard aliases are used.

`hash_rules_data.inc` is a checked-in generated C++ table. Its generator lives in
the C++ patch module. Tests require regeneration to produce the exact same text.
The generator emits one rule per distinct (patched, original) SHA1 pair and rejects a
patched digest mapped to two originals; expansion copies add no rules.

The shared UI platform is inspected, never rewritten: it stays **win32**. Xbox
presentation is selected inside six local widgets in the offline UI patch, and
the PC tab bar gets a local LB/RB gate (see `prompt_widgets.cpp` below).

### Optional PS3 presentation (0.22.3)

`config.cpp` reads `[Controller] PromptStyle` from `BF3Controller.ini`, relative
to the DLL directory. It is read once outside DllMain, after the existing runtime
hooks succeed. Xbox360 is the default, including for absent or invalid settings.
The Xbox path installs no extra hook.

For PS3, `prompt_hook.cpp` detours the guarded native GFx memory-file constructor
at RVA `0x1367f00`. Disassembly establishes the x86 `thiscall` ABI: a name pointer,
a borrowed data pointer, and a byte count, returning `this` and popping 12 bytes.
The game's derived file wrapper owns its original allocation in separate fields;
the overlay changes only the pointer passed to its base constructor.

`prompt_movie.cpp` requires the exact size and full SHA256 of either installed
Xbox library. It creates a separate immutable copy and verifies the complete PS3
output SHA256. The source buffer stays unchanged. Two cached copies remain alive
until process exit. Unrelated, corrupt or unsupported movies pass through, as do
allocation/parse/access failures. Hook installation failure retains both Xbox
hooks. No archive writes, SHA whitelist changes or global platform changes occur.

`switch_prompt_widgets_to_ps3` replaces the same six 28-byte local assignments
with `ps3`, maintaining stack balance and instruction offsets. It changes one
constant-pool operand in the PS3 QTE lookup to `m_gamepadTranslationXenon`.
The TabBar gate is platform-neutral and stays as in the Xbox library (it is only
verified there). Both dictionary definitions remain unchanged: the active Xbox
inputs and PS3 artwork use the same physical button IDs. No native PS3 input profile is selected.
Changing the INI during a running game takes effect only on the next launch.

## Resource generation

`release_0222.cpp` is the single pinned release specification. Each resource has:

- Its game resource name, archive path, range, catalog SHA1, and before/after SHA256.
- Its expected patched SHA1 for the runtime whitelist.
- For EBX edits: byte offset, before/after signed 32-bit value, field name, and owner GUID.
- For GFx libraries: expected decoded size, with class discovery delegated to the UI module.

This is a release-specific editor. It intentionally does not claim to be a generic
EBX authoring tool or to support arbitrary game revisions.

The 36 uncompressed resource patches comprise six input maps, 14 input
configurations, and 16 scenario/tooltip resources. The input maps preserve their
Win32 primary map containers and reference the native Xbox Actions array. This is
the 0.22.1 compatibility approach carried into 0.22.2. The selected campaign
platform-event links and console input configuration references are unchanged.

Three multiplayer EBX patches (local fork) follow the same guarded-scalar model:

| Index | Resource | Edit |
| --- | --- | --- |
| 38 | `ui/flow/logic/uispawnmenumplogic` | Deploy-screen `PlatformSplitter`: Win32/Xenon source events swapped, so PC opens the console spawn graph. |
| 39 | `characters/soldiers/mpsoldier` | Soldier tooltip `PlatformSplitter` c1c1b538 (`EventConnections[217]/[219]`): Win32 now reaches `UIWeaponTooltipLogic_Console` instead of `UIWeaponTooltipLogic`. The console logic supplies the gadget-selection row with its D-pad binding ("[D-pad] DEFIBRILLATOR" above "RT REVIVE"); `TooltipMessage` (already `xenon`) draws it as a pad frame. |
| 40 | `ui/flow/graph/spawn/spawnbuttongraph` | The platform `ComparisonLogicNode` sends `win32` to `SpawnButtonScreen` (SpawnTimer widget placed at y=649 px, bottom right, under the console "game menu" prompt). `UINodeConnection[31]` is retargeted to `SpawnButtonconsoleScreen` and its In port, which the `xenon` port already uses: same widget, placed at y=71 px, modal, without the PC auto-deploy binding. Deploying with A stays in the console spawn graph. |

### Expansion maps (local MP fork)

Expansion levels do not use the CAS catalog: each level superbundle (`.sb`) carries
its own copy of shared EBX such as `uispawnmenumplogic`. Loading such a map replaced
the patched copy in memory with the unpatched one, which then persisted on base maps
too. The fork therefore overlays those copies as well. Layout, verified read-only
with `herramientas-analisis/dlc/scan_all.py`:

- A level present in `Update/Patch` is read through the Patch `.toc`. XP1 bundles are
  complete non-CAS bundles (header `0x970D1C13`; 12-byte ebx/res entries
  `{nameOffset, storedSize, originalSize}`; payloads back to back; **EBX raw**, only
  `res` block-compressed). XP2–XP4 bundles are deltas (`0xDE17AAAA`): `tableEnd/16`
  pieces `{size, source, offset}` from byte 16; source-0 pieces are consumed in order
  from the Patch `.sb` after the table, source-1 offsets are absolute in
  `Update/XpackN/.../<level>.sb`. `base` bundles are read from the XpackN `.sb`.
- XP5 is not in `Update/Patch`; its levels are read from `Update/Xpack5` (complete bundles).
- `Update/Xpack1` level `.sb` files hold an older version and are not read (the
  authoritative Patch package replaces every XP1 bundle).

Every copy of a patched resource found there is raw, unsplit and byte-identical to
the base original (same SHA1 as the catalog), so it reuses the base `ResourceSpec`,
XOR delta and SHA1 rule. 663 copies of 12 resources (0, 2–7, 34, 35, 38, 39, 40) live
in 32 `.sb` files; no compressed resource (36/37) appears in any expansion bundle.

`release_dlc_data.inc` (generated by `herramientas-analisis/dlc/make_dlc_spec.py`)
lists five optional groups (`xpack1`..`xpack5`), their files and the copies. At
start-up `prepare_dlc_resources` checks, per group: the package's `package.mft`, the
SHA256 of every involved level `.toc` (Patch and XpackN), the size of every `.sb`, and
the bytes of every copy against the shared base original. Any mismatch skips that group
only (logged as `Expansion xpackN skipped: <reason>`); base resources and other groups
stay active. Copies share the base buffers (`std::shared_ptr`), so memory does not grow
with the number of copies. Full `.sb` SHA256 values are checked by the offline verifier.

The read hook keeps one sorted overlap index for all ranges (O(log n) prefilter per
`ReadFile`) and resolves the handle path only for overlapping reads. Besides positioned
`OVERLAPPED` reads it now patches plain stream reads on synchronous handles
(`lpOverlapped == NULL`, start offset from `SetFilePointerEx(…, FILE_CURRENT)`), as
BF3 also has a generic stream reader. The first read touching a patched range of each
expansion `.sb` is logged with call-site RVA, sync, OVERLAPPED, offset and size.

`prompt_widgets.cpp` parses the original PC GFx tag stream and each class's AVM1
constant pool. It finds exactly one original platform-cache assignment in each of:

| Class | Local field |
| --- | --- |
| `Widget.Hud.QuickTimeEvent` | `m_platform` |
| `Widget.Icon3D.Interaction.InteractionTag` | `m_platform` |
| `Widget.Message.TooltipMessage` | `m_platform` |
| `Widget.Button.ConsoleButtonBar` | `m_Platform` |
| `Widget.Bar.KitBar` | `m_platform` |
| `Widget.Input.InputListener` | `m_platform` |

Each 28-byte assignment is rebuilt with a literal `xenon` and stack-neutral AVM1
padding. `KitBar` (deploy-screen class bar) then uses its console branch: D-pad
arrows (`consoleLeftBtn`/`consoleRightBtn`), `IDB_Ltrigger2`/`IDB_Rtrigger2` slot
glyphs and the A/`IDB_Rdown` change-item glyph, `Action_NavigateLeft/Right` to
step the kit, `Action_TabLeft/Right` to step the slot and `Action_Deactivate` to
toggle the item grid. Its kit buttons keep their mouse handlers; the win32-only
slot-button hover/click handlers are no longer attached.

`Widget.Button.TabBar` keeps its win32 cache. Its `onInputConceptReleased` only
handles `Action_TabLeft/TabRight` when
`m_platform != PLATFORM_WIN32 && m_platform != "" && !HideOnConsole`, which is
never true on PC. The 68-byte condition is rebuilt from the class pool and found
exactly once; two bytes change: the `Not` after `Equals2` becomes `ToNumber`, and
the `HideOnConsole` operand becomes `HideOnPC`. The gate is therefore
`m_platform == win32 && m_platform != "" && !HideOnPC`, the PC mirror of the
console gate. Mouse press/release/hover handlers, `HideOnPC` visibility and tab
layout stay PC; no shoulder icons are attached (their positioning code has no
win32 spacing).

`KitView`/`KitViewSlot` are not changed: on win32 `KitView` already turns
`Action_Activate` into `BTN_1_RELEASED` and navigates with the pad, while the
console branch of `KitViewSlot` hides the PC slot buttons. `InputListener` (in `TabListenerScreen`) is set to `xenon` too: `defaultinputconcepts`
binds pad Back to both the Tab concept (scoreboard) and the Q concept (spot/commo rose),
so on win32 one Back press opened both. Its console branch delays `Action_Tab` by
300 ms (hold Back = scoreboard; a tap stays a native spot) and ignores `Action_Com`,
as on 360, where BF3 has no commo rose. Keyboard Tab gets the same delay and Q no
longer opens the commo rose.

`hooks.cpp` logs each distinct binding vector seen by the button-text formatter once
(max. 64 lines, `Button text: <frame|fallback> <- n bindings: type:button/axis/pov`),
to trace prompts that stay empty. The soldier tooltip text routine (guarded call-site,
return RVA `0x530594`, 38 code bytes compared at install) passes an empty vector for the
gadget header rows; for EntryInputAction 26/27 (gadget 1, console/PC) and 29/20 (gadget 2)
the hook then returns
`IDB_Lleft`/`IDB_Lright`, the D-pad buttons that `Input/VeniceSoldierInputMapping`
(26 -> concept 39, 29 -> concept 42) and the native Xbox Actions array assign. Only
the prompt text changes; gadget switching input is untouched. The PC actions still arrive
because the tooltip `PlatformSplitter` in `mpsoldier` (resource 39) has Realm=1 (server):
an unpatched PC server keeps routing to `UIWeaponTooltipLogic`.

Function lengths, branch offsets, constant pools and all bytes outside those six
spans retain their original values. Both PC UI library variants are processed.
Original Buttons and QuickTimeEvent artwork is not part of the patch set.

`cas_blocks.cpp` owns 64 KiB CAS block framing. For each block it tries zlib
memory levels 5–9 at compression level 9, first as one stream and then with one
`deflate(Z_BLOCK)` split at each 1 KiB boundary, retaining the first smallest
result. The split only ends a deflate block (history is kept, no marker bytes),
so any inflater returns the same bytes; it is needed because the second UI
library had a 5-byte budget left by plain streams. Only the final zlib tail
is padded to preserve the resource's stored size. The output is decompressed again
and compared with the input movie. zlib 1.3.1 and exact output digest checks prevent
silent compressor drift.

`resource_builder.cpp` validates source identities, applies guarded edits, checks
the rebuilt payloads, and creates manifests and hash tables. The CLI publishes a
new output directory after all 41 resources succeed. It refuses an existing output
directory and an output inside the source tree.

## Future changes

For a new release, update the pinned specification, regenerate the hash table with
the C++ builder, and validate against new local reference fixtures. Runtime
addresses stay centralized in `engine.hpp`; controller frame selection stays in
`input_frames.cpp`; UI presentation selectors stay in `prompt_widgets.cpp`.

Native DualShock input and alternate controller layouts are not implemented.
The configuration changes prompt artwork while preserving Xbox/XInput actions.
