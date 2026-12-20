# Volume Key Observer (LeviLauncher Android Native Mod v0.2.0)

Built with C++20 and the verified **Preloader Android SDK `0.2.2`** (`pl::Mod`, `pl::Input`, `pl::ModMenu`).

## What Shows Up In-Game
- **Modules → External → Volume Key Observer**: Toggle card with description (`Volume Up (24) = ON | Volume Down (25) = OFF`).
- **Config options**:
  - `Corner HUD Button` (default: `true`)
  - `Consume Volume Keys` (default: `false`)
- **Corner HUD Toggle Button (`OBS`)**: Built with `pl::modmenu::ButtonBuilder` (`ButtonBehavior::Toggle`, `ButtonStylePreset::Accent`). Tap to toggle `ON` / `OFF`.
- **Corner Status Badge**: Built with `pl::modmenu::submitDrawCommands`, showing `KEY OBS: ON` (green) or `KEY OBS: OFF` (dark gray).

## Minecraft Versions
Configured for `["1.21.*","1.26.*","1.26.71.1"]` with Android 16 16 KB ELF alignment (`-Wl,-z,max-page-size=16384`).

## Scope Note
This mod does **not** perform 11–12 CPS automated gameplay clicking (public `<pl/Input.hpp>` only exposes observation callbacks, not touch injection).
