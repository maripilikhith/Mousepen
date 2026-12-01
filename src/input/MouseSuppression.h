#pragma once
#include <windows.h>
#include <atomic>
#include <thread>
#include <string>
#include "SuppressionPolicy.h"
namespace mp {
class MouseSuppression {
    static inline MouseSuppression *instance_{};
    std::thread thread_;
    HANDLE ready_{}, probeAck_{};
    DWORD probeTag_{};
    std::atomic<DWORD> threadId_{};
    HHOOK mouse_{}, keyboard_{};
    HWND notify_{};
    UINT stopMessage_{};
    std::atomic<HWND> target_{};
    std::atomic<bool> active_{}, readyOk_{};
    std::atomic<ULONGLONG> heartbeat_{}, probeSeen_{};
    std::atomic<uint64_t> blocked_{};
    bool testMode_{};
    static LRESULT CALLBACK mouseProc(int, WPARAM, LPARAM);
    static LRESULT CALLBACK keyProc(int, WPARAM, LPARAM);
    void run();
    bool probe() const;

  public:
    static constexpr ULONG_PTR ProbeTag = 0x4D505052, TestTag = 0x4D505453;
    ~MouseSuppression() { shutdown(); }
    bool initialize(HWND notify, UINT stopMessage, bool testMode = false);
    bool enable(HWND target, std::wstring &error);
    void disable() {
        active_ = false;
        target_ = nullptr;
    }
    void shutdown();
    void heartbeat() { heartbeat_ = GetTickCount64(); }
    bool active() const { return active_; }
    bool healthy() const { return readyOk_ && GetTickCount64() - probeSeen_.load() < 450; }
    uint64_t blocked() const { return blocked_; }
};
} // namespace mp
