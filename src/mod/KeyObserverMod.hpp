#pragma once

#include <atomic>
#include <cstdint>
#include <string_view>

#include <pl/Input.hpp>
#include <pl/Mod.hpp>
#include <pl/ModMenu.hpp>

class KeyObserverMod {
public:
    bool isActive() const noexcept { return mActive.load(std::memory_order_acquire); }
    JavaVM* javaVm() noexcept { return getSelf().getJavaVM(); }
    static KeyObserverMod& instance();

    KeyObserverMod();
    ~KeyObserverMod() = default;

    KeyObserverMod(const KeyObserverMod&) = delete;
    KeyObserverMod& operator=(const KeyObserverMod&) = delete;

    [[nodiscard]] ll::mod::NativeMod& getSelf() const noexcept { return mSelf; }

    bool load();
    bool enable();
    bool disable();
    bool unload();

    [[nodiscard]] bool isEnabled() const noexcept { return mEnabled.load(std::memory_order_acquire); }
    [[nodiscard]] bool isObserverActive() const noexcept { return mActive.load(std::memory_order_acquire); }
    [[nodiscard]] std::uint64_t volumeUpCount() const noexcept { return mVolumeUpCount.load(std::memory_order_relaxed); }
    [[nodiscard]] std::uint64_t volumeDownCount() const noexcept { return mVolumeDownCount.load(std::memory_order_relaxed); }

    bool handleKeyEvent(const pl::input::KeyEvent& event) noexcept;
    void handleModuleToggle(std::string_view moduleId, bool enabled) noexcept;
    void handleConfigChanged(std::string_view moduleId, std::string_view key, std::string_view value) noexcept;
    void handleButtonEvent(std::string_view buttonId, pl::modmenu::ButtonEvent event, float value) noexcept;

private:
    void setActiveState(bool active, const char* source) noexcept;
    void registerHudButton() noexcept;
    void unregisterHudButton() noexcept;
    void updateStatusBadge() noexcept;
    void clearStatusBadge() noexcept;

    ll::mod::NativeMod&        mSelf;
    std::atomic<bool>          mEnabled{false};
    std::atomic<bool>          mCallbackRegistered{false};
    std::atomic<bool>          mModuleRegistered{false};
    std::atomic<bool>          mButtonRegistered{false};
    std::atomic<bool>          mActive{false};
    std::atomic<bool>          mShowCornerButton{true};
    std::atomic<bool>          mConsumeVolumeKeys{false};
    std::atomic<std::uint64_t> mVolumeUpCount{0};
    std::atomic<std::uint64_t> mVolumeDownCount{0};
};
