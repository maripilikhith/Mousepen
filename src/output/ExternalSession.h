#pragma once
#include <windows.h>
#include <mutex>
#include <thread>
#include <atomic>
#include "SyntheticPenOutput.h"
#include "MouseDragOutput.h"
#include "core/InkEngine.h"
#include "input/MouseSuppression.h"
namespace mp {
class ExternalSession {
    SyntheticPenOutput pen_;
    MouseDragOutput drag_;
    InkEngine penEngine_{pen_}, dragEngine_{drag_};
    InkEngine *engine_ = &penEngine_;
    MouseSuppression suppression_;
    mutable std::mutex mutex_;
    std::atomic<bool> enabled_{}, running_{};
    std::thread watchdog_;
    HWND owner_{}, target_{};
    UINT stopMessage_{};
    RECT targetRect_{};
    DWORD targetPid_{};
    double acceptAfter_{};
    bool testMode_{};
    std::atomic<uint64_t> processed_{};
    std::wstring targetTitle_;
    uint64_t sequence_{};
    uint64_t inputSequence_{};
    bool demo_{};
    double motionScale_{1};
    unsigned demoStep_{};
    bool validTarget() const;

  public:
    ~ExternalSession() { shutdown(); }
    bool initialize(HWND owner, UINT stopMessage, bool testMode = false);
    bool start(HWND target, Point tip, Settings settings, std::wstring &error,
               const Bounds *selected = nullptr, double motionScale = 1);
    void stop();
    void shutdown();
    void process(const Sample &);
    void heartbeat() { suppression_.heartbeat(); }
    bool active() const { return enabled_; }
    Point tip() const;
    void beginDemo();
    bool demoTick();
    uint64_t processed() const { return processed_; }
    uint64_t blocked() const { return suppression_.blocked(); }
    DWORD error() const {
        std::lock_guard lock(mutex_);
        return engine_ == &dragEngine_ ? drag_.error() : pen_.error();
    }
    POINTER_FLAGS errorFlags() const {
        std::lock_guard lock(mutex_);
        return pen_.errorFlags();
    }
    Point errorPoint() const {
        std::lock_guard lock(mutex_);
        return pen_.errorPoint();
    }
};
} // namespace mp
