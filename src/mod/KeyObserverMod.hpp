#pragma once

#include <atomic>
#include <cstdint>

#include <pl/Input.hpp>
#include <pl/Mod.hpp>

class KeyObserverMod {
public:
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

    // Exposed so host unit tests can exercise event-handling state transitions directly.
    bool handleKeyEvent(const pl::input::KeyEvent& event) noexcept;

private:
    ll::mod::NativeMod&        mSelf;
    std::atomic<bool>          mEnabled{false};
    std::atomic<bool>          mCallbackRegistered{false};
    std::atomic<bool>          mActive{false};
    std::atomic<std::uint64_t> mVolumeUpCount{0};
    std::atomic<std::uint64_t> mVolumeDownCount{0};
};
