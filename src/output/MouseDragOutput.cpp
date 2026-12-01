#include "MouseDragOutput.h"
namespace mp {
namespace {
POINT pixel(Point p) {
    return {LONG(std::lround(p.x)), LONG(std::lround(p.y))};
}
} // namespace
bool MouseDragOutput::overPage(POINT p) const {
    return GetForegroundWindow() == target_ && GetAncestor(WindowFromPoint(p), GA_ROOT) == target_;
}
bool MouseDragOutput::button(DWORD flag) {
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = flag;
    input.mi.dwExtraInfo = tag;
    if (SendInput(1, &input, sizeof(input)) == 1)
        return true;
    error_ = GetLastError();
    if (!error_)
        error_ = ERROR_ACCESS_DENIED;
    return false;
}
bool MouseDragOutput::moveTo(POINT p) {
    int width = GetSystemMetrics(SM_CXVIRTUALSCREEN), height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (width < 1 || height < 1) {
        error_ = ERROR_INVALID_PARAMETER;
        return false;
    }
    auto coordinate = [](int px, int origin, int size) {
        return LONG(std::clamp(((px - origin + .5) * 65536.0) / size, 0., 65535.));
    };
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwExtraInfo = tag;
    input.mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK | MOUSEEVENTF_MOVE;
    input.mi.dx = coordinate(p.x, GetSystemMetrics(SM_XVIRTUALSCREEN), width);
    input.mi.dy = coordinate(p.y, GetSystemMetrics(SM_YVIRTUALSCREEN), height);
    if (SendInput(1, &input, sizeof(input)) != 1) {
        error_ = GetLastError();
        if (!error_)
            error_ = ERROR_ACCESS_DENIED;
        return false;
    }
    last_ = p;
    positioned_ = true;
    return true;
}
bool MouseDragOutput::begin(uint64_t, Tool tool, InkPoint point) {
    if (tool != Tool::Pen)
        return true; // Select the destination's eraser and use the left button.
    auto p = pixel(point.position);
    if (!overPage(p)) {
        error_ = ERROR_INVALID_WINDOW_HANDLE;
        return false;
    }
    if (!moveTo(p) || !overPage(p) || !button(MOUSEEVENTF_LEFTDOWN))
        return false;
    held_ = true;
    return true;
}
bool MouseDragOutput::move(InkPoint point) {
    return hover(point.position);
}
bool MouseDragOutput::hover(Point point) {
    auto p = pixel(point);
    if (!overPage(p)) {
        error_ = ERROR_INVALID_WINDOW_HANDLE;
        return false;
    }
    return (positioned_ && p.x == last_.x && p.y == last_.y) || moveTo(p);
}
bool MouseDragOutput::end(Point) {
    if (held_ && !button(MOUSEEVENTF_LEFTUP))
        return false;
    held_ = false;
    return true;
}
void MouseDragOutput::cancel() {
    end({});
}
} // namespace mp
