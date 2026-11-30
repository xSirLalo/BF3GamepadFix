# Build and verification

The 0.24.0 source builds the ASI runtime and its offline tests.
Use Windows, MSVC, CMake 3.24 or newer and **Win32/x86**.

The implementation, 41 embedded XOR patches (reused by 663 expansion-map copies), tests, default INI and loader INI
are under `source/`. The original game archives and BuildInfo DLL are not shipped.

## Dependencies

Set `BF3_MINHOOK_SOURCE_DIR` to an external MinHook source directory containing
`include/MinHook.h`, `src/buffer.c`, `src/hook.c`, `src/trampoline.c` and
`src/hde/hde32.c`. The runtime uses Windows CNG for hashing and does not need zlib.

## Build from the repository root

```powershell
cmake -S . -B build -A Win32 -DBF3_MINHOOK_SOURCE_DIR=C:/deps/minhook
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The output is `build/source/Release/BF3GamepadFix.asi`. Use the official Win32/x86
[Ultimate ASI Loader 9.7.4](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/tag/v9.7.4)
under its supported `winmm.dll` filename, alongside the ASI and the two INIs.
The release ZIP includes that unchanged loader binary and its license.

The five tests check deferred startup/ABI, resource I/O, prompt hooks, config/UI
behavior and safe loading in unsupported processes. Both API hook paths are
exercised on threads with a 64 KiB reserved stack.

## Optional local game verification

With a clean supported installation, the private verifier can check all 41
embedded resources and every expansion copy (`release_dlc_data.inc`) via the native
read-hook ABI, then hash the three original CAS archives and every expansion `.sb`/
`.toc` involved. It fails if an expansion group is skipped, unless
`--allow-missing-dlc` is given. It does not write game files:

```powershell
build/source/Release/bf3-real-memory-verification.exe `
  "C:/Games/Battlefield 3" "C:/path/to/BF3GamepadFix.asi" [--allow-missing-dlc]
```

To regenerate the expansion table after a game or patch change (read-only, Python 3;
the game folder is `ROOT` in `herramientas-analisis/dlc/fbformat.py`):

```powershell
python -I herramientas-analisis/dlc/make_dlc_spec.py
```

This helper is for local verification and is not part of the downloadable runtime
package. Offline checks do not replace startup and campaign tests in BF3.
