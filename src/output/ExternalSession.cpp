#include "ExternalSession.h"
#include "input/RawMouseInput.h"
#include <chrono>
namespace mp {
bool ExternalSession::initialize(HWND owner, UINT stopMessage, bool testMode) {
    owner_ = owner;
    stopMessage_ = stopMessage;
    testMode_ = testMode;
    if (!suppression_.initialize(owner, stopMessage, testMode))
        return false;
    running_ = true;
    watchdog_ = std::thread([this] {
        while (running_) {
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
            if (!enabled_)
                continue;
            std::lock_guard lock(mutex_);
            if (enabled_ && (!suppression_.active() || !suppression_.healthy() || !validTarget())) {
                enabled_ = false;
                suppression_.disable();
                engine_->disable();
                PostMessageW(owner_, stopMessage_, 0, 0);
            }
        }
    });
    return true;
}
bool ExternalSession::validTarget() const {
    if (!IsWindow(target_) || GetForegroundWindow() != target_ || IsIconic(target_))
        return false;
    DWORD pid{};
    GetWindowThreadProcessId(target_, &pid);
    if (pid != targetPid_)
        return false;
    wchar_t title[1024]{};
    InternalGetWindowText(target_, title, 1024);
    if (targetTitle_ != title)
        return false;
    RECT rect{};
    GetWindowRect(target_, &rect);
    return EqualRect(&rect, &targetRect_);
}
bool ExternalSession::start(HWND target, Point tip, Settings settings, std::wstring &error,
                            const Bounds *selected, double motionScale) {
    stop();
    std::lock_guard lock(mutex_);
    DWORD pid{};
    GetWindowThreadProcessId(target, &pid);
    if (!target || (!testMode_ && pid == GetCurrentProcessId()) || GetForegroundWindow() != target) {
        error = L"Open the note drawing area, put the pointer on it, then press F8.";
        return false;
    }
    // Do not steal an existing drag or start with a physically held button.
    if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) || (GetAsyncKeyState(VK_RBUTTON) & 0x8000)) {
        error = L"Release both mouse buttons before starting external writing.";
        return false;
    }
    RECT client{};
    if (!GetClientRect(target, &client))
        return false;
    MapWindowPoints(target, nullptr, reinterpret_cast<POINT *>(&client), 2);
    if (tip.x < client.left || tip.x >= client.right || tip.y < client.top || tip.y >= client.bottom) {
        error = L"Move the pointer onto the note page before pressing F8.";
        return false;
    }
    HWND hit = WindowFromPoint({LONG(tip.x), LONG(tip.y)});
    if (GetAncestor(hit, GA_ROOT) != target) {
        error = L"The chosen note is covered by another window.";
        return false;
    }
    target_ = target;
    targetPid_ = pid;
    GetWindowRect(target_, &targetRect_);
    wchar_t title[1024]{};
    InternalGetWindowText(target_, title, 1024);
    targetTitle_ = title;
    Bounds limit{double(client.left), double(client.top), double(client.right - 1),
                 double(client.bottom - 1)};
    if (selected) {
        if (!selected->valid() ||
            limit.clamp({selected->left, selected->top}) != Point{selected->left, selected->top} ||
            limit.clamp({selected->right, selected->bottom}) !=
                Point{selected->right, selected->bottom}) {
            error = L"Choose both corners inside the same drawing page.";
            return false;
        }
        limit = *selected;
    }
    motionScale_ = motionScale;
    engine_ = selected ? &dragEngine_ : &penEngine_;
    if (selected)
        drag_.select(target);
    engine_->configure(settings);
    engine_->setBounds(limit);
    if (!suppression_.enable(target, error)) {
        return false;
    }
    acceptAfter_ = RawMouseInput::now();
    engine_->enable(tip);
    if (!engine_->enabled()) {
        suppression_.disable();
        error = selected
                    ? L"Could not position the pointer on the drawing (error " +
                          std::to_wstring(drag_.error()) + L")."
                    : L"Windows rejected pen injection (error " + std::to_wstring(pen_.error()) + L").";
        return false;
    }
    enabled_ = true;
    error = L"Writing into the selected app. Esc or F8 releases the mouse.";
    return true;
}
void ExternalSession::process(const Sample &s) {
    if (!enabled_)
        return;
    std::lock_guard lock(mutex_);
    if (!enabled_ || s.seconds < acceptAfter_ || s.sequence <= inputSequence_)
        return;
    inputSequence_ = s.sequence;
    if (!suppression_.active() || !validTarget()) {
        enabled_ = false;
        suppression_.disable();
        engine_->disable();
        PostMessageW(owner_, stopMessage_, 0, 0);
        return;
    }
    if (demo_)
        return;
    auto sample = s;
    sample.delta = sample.delta * motionScale_;
    sample.sequence = ++sequence_;
    engine_->process(sample);
    ++processed_;
    if (!engine_->enabled()) {
        enabled_ = false;
        suppression_.disable();
        PostMessageW(owner_, stopMessage_, 0, 0);
    }
}
void ExternalSession::stop() {
    // Fail open before waiting for the engine lock.
    suppression_.disable();
    enabled_ = false;
    std::lock_guard lock(mutex_);
    demo_ = false;
    engine_->disable();
}
void ExternalSession::beginDemo() {
    std::lock_guard lock(mutex_);
    if (!enabled_ || engine_->state() != State::Hover)
        return;
    demo_ = true;
    demoStep_ = 0;
}
bool ExternalSession::demoTick() {
    std::lock_guard lock(mutex_);
    if (!enabled_ || !demo_ || !validTarget()) {
        demo_ = false;
        return false;
    }
    Sample s{{}, RawMouseInput::now(), ++sequence_, 0, 0, false};
    if (demoStep_ == 0) {
        engine_->disable();
        engine_->enable(engine_->tip());
        s.buttons = LeftDown;
    } else if (demoStep_ <= 60)
        s.delta = {12, (demoStep_ % 30 < 15) ? -10.0 : 10.0};
    else
        s.buttons = LeftUp;
    engine_->process(s);
    ++processed_;
    if (++demoStep_ > 61) {
        demo_ = false;
        engine_->disable();
        engine_->enable(engine_->tip());
    }
    if (!engine_->enabled()) {
        enabled_ = false;
        suppression_.disable();
        demo_ = false;
        PostMessageW(owner_, stopMessage_, 0, 0);
    }
    return demo_;
}
void ExternalSession::shutdown() {
    stop();
    running_ = false;
    if (watchdog_.joinable())
        watchdog_.join();
    suppression_.shutdown();
}
Point ExternalSession::tip() const {
    std::lock_guard lock(mutex_);
    return engine_->tip();
}
} // namespace mp
