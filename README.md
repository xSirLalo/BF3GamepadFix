# BF3GamepadFix

| Feature | Status |
| :--- | :---: |
| **Xbox 360 Prompts** | ✅ Supported |
| **PlayStation 3 Prompts** | ✅ Supported |
| **QTE Controls & Prompts** | ✅ Supported |
| **Game Version** | Build **1147186** |

Gamepad controls and Xbox 360 / PlayStation button prompts for the **Battlefield 3 single-player campaign on PC**. Keeps the PC menus and graphics settings, with UI scaling included.

**Version 0.24.0 uses ASI Loader.** Full campaign verification is ongoing.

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

**Upgrading from the EXE version:** restore the previous installation using its installer before copying the ASI files. Close the game, keep the old backup folder, and run the previous EXE with your game path:

```powershell
.\BF3GamepadFix.exe remove "C:\Games\Battlefield 3"
```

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

## Credits

Includes [BF3-UI-Scaling-Fix v1.04](https://github.com/IlIHydraIlI/BF3-UI-Scaling-Fix). A separate UI Scaling Fix installation is not required. See [third-party notices](docs/THIRD_PARTY_NOTICES.md) for credits and licenses.

[Build instructions](docs/build.md) · [Verification details](docs/verification.md)
