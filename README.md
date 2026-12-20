# LeviLauncher Native Mod — Hardware-Key Observer (C++20 / ARM64)

A native C++20 mod for **LeviLauncher Android** using the official **Preloader Android SDK** (`LiteLDev/preloader-android`).

## Features
- Observes physical **Volume Up** (`AKEYCODE_VOLUME_UP = 24`) and **Volume Down** (`AKEYCODE_VOLUME_DOWN = 25`) events via `pl::input::registerKeyCallback`.
- Lock-free `std::atomic` observer state machine (`ACTIVE` / `INACTIVE`).
- Single-registration guard (no `pl::input` unregister API currently exists).
- Non-consuming (`return false`) so system volume and touch controls remain unaffected.
- Zero Accessibility Services, zero floating overlays, zero extra permissions, zero game-memory hooks or click injection.
- Android 16 16 KB page-size alignment configured (`-Wl,-z,max-page-size=16384` + NDK r28+).

## Scope Note
This mod does **not** perform automated clicking (11–12 CPS). The documented public `<pl/Input.hpp>` API provides event observation callbacks and soft-keyboard visibility only—not synthetic touch/click injection.

## Quick Build
See `BUILD_INSTRUCTIONS.md` for local (Linux/macOS/Windows) and GitHub Actions CI build instructions.
