#include "mod/KeyObserverMod.hpp"

#include <android/keycodes.h>
#include <filesystem>

namespace {
// Verified Android NDK constants (android/keycodes.h & android.view.KeyEvent)
constexpr int kKeyVolumeUp   = AKEYCODE_VOLUME_UP;   // 24
constexpr int kKeyVolumeDown = AKEYCODE_VOLUME_DOWN; // 25
} // namespace

KeyObserverMod& KeyObserverMod::instance() {
    static KeyObserverMod mod;
    return mod;
}

KeyObserverMod::KeyObserverMod() : mSelf(*ll::mod::NativeMod::current()) {}

bool KeyObserverMod::load() {
    try {
        auto& self = getSelf();
        std::filesystem::create_directories(self.getConfigDir());
        std::filesystem::create_directories(self.getDataDir());
        self.getLogger().info("Loaded {} v{} (id={})", self.getName(), self.getVersion(), self.getId());
        return true;
    } catch (const std::exception& e) {
        try {
            getSelf().getLogger().error("load() failed: {}", e.what());
        } catch (...) {}
        return false;
    } catch (...) {
        return false;
    }
}

bool KeyObserverMod::enable() {
    try {
        mEnabled.store(true, std::memory_order_release);

        // Per official pl::input docs, there is currently no unregister API.
        // Register the callback exactly once per process and gate with mEnabled.
        bool expected = false;
        if (mCallbackRegistered.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
            pl::input::registerKeyCallback([this](const pl::input::KeyEvent& event) {
                return handleKeyEvent(event);
            });
            getSelf().getLogger().info("Registered pl::input key callback (non-consuming observer)");
        }
        return true;
    } catch (const std::exception& e) {
        mEnabled.store(false, std::memory_order_release);
        try {
            getSelf().getLogger().error("enable() failed: {}", e.what());
        } catch (...) {}
        return false;
    } catch (...) {
        mEnabled.store(false, std::memory_order_release);
        return false;
    }
}

bool KeyObserverMod::disable() {
    mEnabled.store(false, std::memory_order_release);
    mActive.store(false, std::memory_order_release);
    try {
        getSelf().getLogger().info(
            "Disabled observer (volUpCount={}, volDownCount={})",
            volumeUpCount(),
            volumeDownCount()
        );
    } catch (...) {}
    return true;
}

bool KeyObserverMod::unload() {
    mEnabled.store(false, std::memory_order_release);
    mActive.store(false, std::memory_order_release);
    try {
        getSelf().getLogger().info("Unloaded {}", getSelf().getName());
    } catch (...) {}
    return true;
}

bool KeyObserverMod::handleKeyEvent(const pl::input::KeyEvent& event) noexcept {
    if (!mEnabled.load(std::memory_order_acquire)) {
        return false;
    }

    // React only on key-down transitions.
    // Note: pl::input::KeyEvent does not expose repeatCount, so state transitions
    // are deduplicated using atomic exchange.
    if (!event.isKeyDown) {
        return false;
    }

    if (event.keyCode == kKeyVolumeUp) {
        mVolumeUpCount.fetch_add(1, std::memory_order_relaxed);
        const bool wasActive = mActive.exchange(true, std::memory_order_acq_rel);
        if (!wasActive) {
            try {
                getSelf().getLogger().info("Volume Up (24) observed -> observer state=ACTIVE");
            } catch (...) {}
        }
        // Return false so ordinary system volume and game controls remain unaffected.
        return false;
    }

    if (event.keyCode == kKeyVolumeDown) {
        mVolumeDownCount.fetch_add(1, std::memory_order_relaxed);
        const bool wasActive = mActive.exchange(false, std::memory_order_acq_rel);
        if (wasActive) {
            try {
                getSelf().getLogger().info("Volume Down (25) observed -> observer state=INACTIVE");
            } catch (...) {}
        }
        return false;
    }

    return false;
}
