# BF3GamepadFix

> **Multiplayer fork.** This is a fork of [TheTronuo/BF3GamepadFix](https://github.com/TheTronuo/BF3GamepadFix) v0.24.0. All the original work (native Xbox actions, prompt artwork, QTE, in-memory resource patches, UI scaling) is by **TheTronuo**; see the [upstream releases](https://github.com/TheTronuo/BF3GamepadFix/releases) for the original builds. This fork adds console-style controller support for **local multiplayer** (BF-Portable / LAN server, split-screen with Nucleus Co-op):
>
> - Accepts the BF-Portable `lanbf3.exe` (same build 1147186, dumped without the DRM stub).
> - Accepts `bf3_lan.exe` (DICE VeniceXpack5 `Final_server` build, PE timestamp 2013-09-18), the executable used for split-screen **co-op**. Every hook, guard and UI scaling position has its own entry in a per-build table selected by PE timestamp + SizeOfImage; the game data (and so the resource patches) are the same.
> - Console deploy screen (`UISpawnMenuMPLogic`), console spawn button with countdown, console KitBar (D-pad class, LB/RB slots).
> - LB/RB tab switching on PC tab bars (Options, customization); Back: tap = spot, hold = scoreboard (console `InputListener`).
> - D-pad glyphs next to gadget tooltips (gadget 1 = D-pad left, gadget 2 = D-pad right).
> - Console aim assist (slowdown/snap) allowed in multiplayer and co-op: `[Controller] AimAssistMP=1` in `BF3Controller.ini` (default 1, set 0 to disable).
> - Sound in every split-screen window: the retail build silences a window as soon as it loses focus (audio focus node of the sound graph). `[Controller] SoundUnfocused=1` (default) keeps all windows audible; `0` restores the original behaviour. `bf3_lan.exe` (co-op) already plays sound in every window; the same guarded byte is applied there with no audible change.
> - Patches also cover the copies inside the expansion maps (Back to Karkand, Close Quarters, Armored Kill, Aftermath, End Game); each expansion is optional.
> - Resource reads are patched from any call-site of the CAS reader import (synchronous reads only).
> - **Co-op (since mp.2):** also runs on `bf3_lan.exe`, the co-op split-screen build (official R40 dedicated server, changelist 1427727, with 24 bytes patched to read Win32 data). The fix picks the right addresses per build.
> - **Sound in every window (since mp.2):** `[Controller] SoundUnfocused=1` (default) keeps audio playing in unfocused split-screen windows; `0` restores the original focus-only audio.
>
> Multiplayer releases are tagged `v0.24.0-mp.N` in this fork. Tested on a local server only; not intended for official/online servers.

| Feature | Status |
| :--- | :---: |
| **Xbox 360 Prompts** | ✅ Supported |
| **PlayStation 3 Prompts** | ✅ Supported |
| **QTE Controls & Prompts** | ✅ Supported |
| **Game Version** | Build **1147186** |

Gamepad controls and Xbox 360 / PlayStation button prompts for the **Battlefield 3 single-player campaign on PC**. Keeps the PC menus and graphics settings, with UI scaling included.

**Version 0.24.0 uses ASI Loader.**

## In-game preview

<table width="100%">
  <tr>
    <td width="50%" align="center">
      <a href="https://raw.githubusercontent.com/TheTronuo/BF3GamepadFix/main/assets/screenshots/xbox360-infantry.png" target="_blank" rel="noopener noreferrer"><img src="assets/screenshots/xbox360-infantry-preview.webp" alt="Battlefield 3 weapon controls tutorial with Xbox 360 controls" width="100%"></a>
      <br><em>Xbox 360</em>
    </td>
    <td width="50%" align="center">
      <a href="https://raw.githubusercontent.com/TheTronuo/BF3GamepadFix/main/assets/screenshots/playstation3-infantry.png" target="_blank" rel="noopener noreferrer"><img src="assets/screenshots/playstation3-infantry-preview.webp" alt="Battlefield 3 weapon controls tutorial with PlayStation 3 controls" width="100%"></a>
      <br><em>PlayStation 3</em>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center">
      <a href="https://raw.githubusercontent.com/TheTronuo/BF3GamepadFix/main/assets/screenshots/xbox360-qte.png" target="_blank" rel="noopener noreferrer"><img src="assets/screenshots/xbox360-qte-preview.webp" alt="Battlefield 3 knife QTE with Xbox 360 controls" width="100%"></a>
      <br><em>Xbox 360</em>
    </td>
    <td width="50%" align="center">
      <a href="https://raw.githubusercontent.com/TheTronuo/BF3GamepadFix/main/assets/screenshots/playstation3-qte.png" target="_blank" rel="noopener noreferrer"><img src="assets/screenshots/playstation3-qte-preview.webp" alt="Battlefield 3 knife QTE with PlayStation 3 controls" width="100%"></a>
      <br><em>PlayStation 3</em>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center">
      <a href="https://raw.githubusercontent.com/TheTronuo/BF3GamepadFix/main/assets/screenshots/xbox360-tank.png" target="_blank" rel="noopener noreferrer"><img src="assets/screenshots/xbox360-tank-preview.webp" alt="Battlefield 3 tank controls tutorial with Xbox 360 controls" width="100%"></a>
      <br><em>Xbox 360</em>
    </td>
    <td width="50%" align="center">
      <a href="https://raw.githubusercontent.com/TheTronuo/BF3GamepadFix/main/assets/screenshots/playstation3-tank.png" target="_blank" rel="noopener noreferrer"><img src="assets/screenshots/playstation3-tank-preview.webp" alt="Battlefield 3 tank controls tutorial with PlayStation 3 controls" width="100%"></a>
      <br><em>PlayStation 3</em>
    </td>
  </tr>
</table>

## Install

1. Close Battlefield 3.
2. [Download **BF3GamepadFix-0.24.0-ASI.zip**](https://github.com/TheTronuo/BF3GamepadFix/releases/download/v0.24.0/BF3GamepadFix-0.24.0-ASI.zip) and extract it.
3. Copy these four files into the game folder, next to `bf3.exe`:
   - `BF3GamepadFix.asi`
   - `BF3Controller.ini`
   - `winmm.dll`
   - `winmm.ini`
4. Launch the game normally.

Requires Battlefield 3 resource build **1147186** on Windows. The package includes the x86 ASI Loader and UI Scaling Fix. No installer or file renaming is needed. Original CAS archives and the BuildInfo DLL stay unchanged; resource patches are applied in memory without a large disk cache.

To uninstall the ASI version, close the game and remove the four copied files. You can also remove `BF3GamepadFix.log`. No archive restoration is needed after the ASI version.

## Settings

Edit `BF3Controller.ini` next to `bf3.exe`, then restart the game:

```ini
[Controller]
PromptStyle=Xbox360
UIScalingFix=1
```

| Setting | Values |
| :--- | :--- |
| `PromptStyle` | `Xbox360` (default) or `PS3` |
| `UIScalingFix` | `1` enables the built-in HUD and prompt scaling fix (default); `0` disables it |

Older INI files without `UIScalingFix` use `1`. This setting does not change fullscreen mode or screen resolution. Disabling it keeps gamepad support active.

Prompt style changes the button icons; controls use XInput in both modes. PlayStation controllers must be available to the game through XInput.

## Menu tabs and the class bar (local MP fork)

- PC tab bars (Options, customization) switch tabs with the pad's tab-left/tab-right UI actions (LB/RB on the console layout). Mouse clicks on tabs keep working, and the bars keep their PC look (no LB/RB icons).
- The deploy-screen class bar uses its console layout: D-pad arrows and LB/RB icons, D-pad left/right to change class, LB/RB to change slot. Kit buttons still accept the mouse; the slot buttons under the bar no longer react to mouse hover or clicks.
- Soldier tooltips use the console logic, so the gadget row shows its D-pad icon (for example "[D-pad] DEFIBRILLATOR" above "RT REVIVE").
- Back/Select works as on 360: a tap spots, holding it opens the scoreboard. The commo rose no longer opens (the 360 version has none); keyboard Tab also waits 300 ms and Q no longer opens it.
- The deploy screen uses the console deploy-timer screen: the DEPLOY countdown sits at the top right instead of over the game-menu prompt. A deploys as before; the PC auto-deploy option no longer applies there.

## Credits

Includes [BF3-UI-Scaling-Fix v1.04](https://github.com/IlIHydraIlI/BF3-UI-Scaling-Fix). A separate UI Scaling Fix installation is not required. See [third-party notices](docs/THIRD_PARTY_NOTICES.md) for credits and licenses.

[Build instructions](docs/build.md) · [Verification details](docs/verification.md)
