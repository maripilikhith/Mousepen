#pragma once
#include <windows.h>
#include <atomic>
#include <functional>
#include <thread>
#include "SampleQueue.h"
namespace mp {
class RawMouseInput {
    SampleQueue<> queue_;
    HANDLE wake_{}, ready_{};
    std::thread receiver_, consumer_;
    std::atomic<bool> running_{};
    std::atomic<HWND> window_{};
    std::atomic<int> fault_{};
    std::atomic<DWORD> error_{};
    std::function<void(const Sample &)> onSample_;
    std::function<void(int)> onFault_;
    uint64_t sequence_{};
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    void receiveLoop();
    void consumeLoop();

  public:
    ~RawMouseInput() { stop(); }
    bool start(std::function<void(const Sample &)>, std::function<void(int)>);
    void stop();
    DWORD error() const { return error_; }
    static double now();
};
} // namespace mp
