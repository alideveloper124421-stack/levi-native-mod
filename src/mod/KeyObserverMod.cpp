#include "mod/KeyObserverMod.hpp"

#include <android/keycodes.h>
#include <array>
#include <chrono>
#include <filesystem>

namespace {
// Verified Android NDK constants (android/keycodes.h & android.view.KeyEvent)
constexpr int kKeyVolumeUp   = AKEYCODE_VOLUME_UP;   // 24
constexpr int kKeyVolumeDown = AKEYCODE_VOLUME_DOWN; // 25

constexpr const char* kModuleId          = "volume_key_observer";
constexpr const char* kModuleDisplayName = "Volume Key Observer";
constexpr const char* kModuleDesc =
    "Press Volume Up (24) to toggle ON/OFF (Volume Down ignored). "
    "Shows a corner HUD toggle badge (state observer only, no click injection).";
constexpr const char* kButtonId          = "volume_key_observer_btn";
constexpr const char* kButtonDisplayName = "Key Observer Toggle";
constexpr const char* kCfgShowButton     = "show_corner_button";
constexpr const char* kCfgConsumeKeys    = "consume_volume_keys";

bool parseBool(std::string_view value) noexcept {
    return value == "true" || value == "1" || value == "on" || value == "ON";
}
} // namespace

KeyObserverMod& KeyObserverMod::instance() {
    static KeyObserverMod mod;
    return mod;
}

KeyObserverMod::KeyObserverMod() : mSelf(*ll::mod::NativeMod::current()) {}

extern "C" void glitch_ac_kick(bool);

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

        // Register hardware-key callback once per process (no unregister API in pl::input).
        bool keyExpected = false;
        if (mCallbackRegistered.compare_exchange_strong(keyExpected, true, std::memory_order_acq_rel)) {
            pl::input::registerKeyCallback([this](const pl::input::KeyEvent& event) {
                return handleKeyEvent(event);
            });
            getSelf().getLogger().info("Registered pl::input key callback");
        }

        // Register module card in LeviLauncher's Modules -> External tab.
        bool modExpected = false;
        if (mModuleRegistered.compare_exchange_strong(modExpected, true, std::memory_order_acq_rel)) {
            const bool ok = pl::modmenu::ModuleBuilder(kModuleId, kModuleDisplayName)
                                .description(kModuleDesc)
                                .modId(getSelf().getId())
                                .defaultEnabled(true)
                                .hideInHudEditor(false)
                                .config(kCfgShowButton, "Corner HUD Button", pl::modmenu::ConfigType::Toggle, "true")
                                .config(kCfgConsumeKeys, "Consume Volume Keys", pl::modmenu::ConfigType::Toggle, "false")
                                .onToggle([this](std::string_view id, bool enabled) {
                                    handleModuleToggle(id, enabled);
                                })
                                .onConfigChanged([this](std::string_view id, std::string_view key, std::string_view val) {
                                    handleConfigChanged(id, key, val);
                                })
                                .registerModule();
            if (!ok) {
                mModuleRegistered.store(false, std::memory_order_release);
                getSelf().getLogger().error("pl::modmenu::registerModule() returned false");
            }
        }

        if (mShowCornerButton.load(std::memory_order_acquire)) {
            registerHudButton();
        }
        updateStatusBadge();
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
    clearStatusBadge();
    unregisterHudButton();

    if (mModuleRegistered.exchange(false, std::memory_order_acq_rel)) {
        try {
            pl::modmenu::unregisterModule(kModuleId);
        } catch (...) {}
    }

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
    (void)disable();
    try {
        getSelf().getLogger().info("Unloaded {}", getSelf().getName());
    } catch (...) {}
    return true;
}

bool KeyObserverMod::handleKeyEvent(const pl::input::KeyEvent& event) noexcept {
    if (!mEnabled.load(std::memory_order_acquire)) {
        return false;
    }

    static std::atomic<bool> sVolUpHeld{false};
    static std::atomic<std::int64_t> sLastToggleMs{0};

    // Only react to Volume Up (24). Volume Down (25) is completely ignored.
    if (event.keyCode != kKeyVolumeUp) {
        return false;
    }

    if (!event.isKeyDown) {
        sVolUpHeld.store(false, std::memory_order_release);
        return false;
    }

    // Ignore key-repeat while held down
    if (sVolUpHeld.exchange(true, std::memory_order_acq_rel)) {
        return mConsumeVolumeKeys.load(std::memory_order_acquire);
    }

    // 200 ms debounce guard
    const auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()
    ).count();
    const auto prevMs = sLastToggleMs.load(std::memory_order_relaxed);
    if (nowMs - prevMs < 200) {
        return mConsumeVolumeKeys.load(std::memory_order_acquire);
    }
    sLastToggleMs.store(nowMs, std::memory_order_relaxed);

    mVolumeUpCount.fetch_add(1, std::memory_order_relaxed);
    const bool nextState = !mActive.load(std::memory_order_acquire);
    setActiveState(nextState, "Volume Up (24) toggle");

    return mConsumeVolumeKeys.load(std::memory_order_acquire);
}

void KeyObserverMod::handleModuleToggle(std::string_view /*moduleId*/, bool enabled) noexcept {
    mEnabled.store(enabled, std::memory_order_release);
    if (enabled) {
        if (mShowCornerButton.load(std::memory_order_acquire)) {
            registerHudButton();
        }
        updateStatusBadge();
    } else {
        mActive.store(false, std::memory_order_release);
        clearStatusBadge();
        unregisterHudButton();
    }
}

void KeyObserverMod::handleConfigChanged(
    std::string_view /*moduleId*/,
    std::string_view key,
    std::string_view value
) noexcept {
    if (key == kCfgShowButton) {
        const bool show = parseBool(value);
        mShowCornerButton.store(show, std::memory_order_release);
        if (show && mEnabled.load(std::memory_order_acquire)) {
            registerHudButton();
        } else {
            unregisterHudButton();
        }
    } else if (key == kCfgConsumeKeys) {
        mConsumeVolumeKeys.store(parseBool(value), std::memory_order_release);
    }
}

void KeyObserverMod::handleButtonEvent(
    std::string_view /*buttonId*/,
    pl::modmenu::ButtonEvent event,
    float value
) noexcept {
    if (!mEnabled.load(std::memory_order_acquire)) {
        return;
    }

    if (event == pl::modmenu::ButtonEvent::StateChanged) {
        setActiveState(value > 0.5f, "Corner HUD Button");
    } else if (event == pl::modmenu::ButtonEvent::Click) {
        const bool next = !mActive.load(std::memory_order_acquire);
        setActiveState(next, "Corner HUD Button");
    }
}

void KeyObserverMod::setActiveState(bool active, const char* source) noexcept {
    const bool prev = mActive.exchange(active, std::memory_order_acq_rel);
    if (prev != active) {
        try {
            getSelf().getLogger().info("{} -> observer state={}", source, active ? "ON" : "OFF");
        } catch (...) {}
        updateStatusBadge();
        glitch_ac_kick(active);
    }
}

void KeyObserverMod::registerHudButton() noexcept {
    bool expected = false;
    if (!mButtonRegistered.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
        return;
    }

    try {
        const bool ok = pl::modmenu::ButtonBuilder(kButtonId, kButtonDisplayName)
                            .moduleId(kModuleId)
                            .modId(getSelf().getId())
                            .label("OBS")
                            .behavior(pl::modmenu::ButtonBehavior::Toggle)
                            .defaultVisible(true)
                            .stylePreset(pl::modmenu::ButtonStylePreset::Accent)
                            .styleColors(0xCC1F2937u, 0xCC16A34Au, 0xFF9CA3AFu)
                            .textColor(0xFFFFFFFFu)
                            .activeTextColor(0xFFFFFFFFu)
                            .sizeScale(1.8f, 1.0f)
                            .onEvent([this](std::string_view id, pl::modmenu::ButtonEvent ev, float val) {
                                handleButtonEvent(id, ev, val);
                            })
                            .registerButton();
        if (!ok) {
            mButtonRegistered.store(false, std::memory_order_release);
            getSelf().getLogger().error("pl::modmenu::registerButton() returned false");
        }
    } catch (...) {
        mButtonRegistered.store(false, std::memory_order_release);
    }
}

void KeyObserverMod::unregisterHudButton() noexcept {
    if (mButtonRegistered.exchange(false, std::memory_order_acq_rel)) {
        try {
            pl::modmenu::unregisterButton(kButtonId);
        } catch (...) {}
    }
}

void KeyObserverMod::updateStatusBadge() noexcept {
    if (!mEnabled.load(std::memory_order_acquire)) {
        clearStatusBadge();
        return;
    }

    const bool active = mActive.load(std::memory_order_acquire);
    const std::uint32_t bgColor   = active ? 0xCC166534u : 0xCC1F2937u;
    const std::uint32_t textColor = 0xFFFFFFFFu;
    const char* statusText        = active ? "KEY OBS: ON" : "KEY OBS: OFF";

    std::array<pl::modmenu::DrawCommand, 2> cmds{};
    cmds[0].type  = pl::modmenu::DrawCommandType::RectFilled;
    cmds[0].x     = 16.0f;
    cmds[0].y     = 16.0f;
    cmds[0].w     = 148.0f;
    cmds[0].h     = 28.0f;
    cmds[0].color = bgColor;

    cmds[1].type  = pl::modmenu::DrawCommandType::Text;
    cmds[1].x     = 24.0f;
    cmds[1].y     = 22.0f;
    cmds[1].size  = 14.0f;
    cmds[1].color = textColor;
    cmds[1].text  = statusText;

    try {
        pl::modmenu::submitDrawCommands(kModuleId, cmds);
    } catch (...) {}
}

void KeyObserverMod::clearStatusBadge() noexcept {
    try {
        pl::modmenu::submitDrawCommands(kModuleId, {});
    } catch (...) {}
}
