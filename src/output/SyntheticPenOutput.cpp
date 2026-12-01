#include "SyntheticPenOutput.h"
#include <string>
namespace mp {
SyntheticPenOutput::~SyntheticPenOutput() {
    cancel();
    if (device_)
        DestroySyntheticPointerDevice(device_);
}
bool SyntheticPenOutput::open() {
    if (device_)
        return true;
    device_ = CreateSyntheticPointerDevice(PT_PEN, 1, POINTER_FEEDBACK_NONE);
    if (!device_)
        error_ = GetLastError();
    return device_ != nullptr;
}
bool SyntheticPenOutput::send(Point p, POINTER_FLAGS flags, double pressure) {
    if (!device_ || !finite(p))
        return false;
    POINTER_TYPE_INFO info{};
    info.type = PT_PEN;
    auto &pen = info.penInfo;
    auto &pointer = pen.pointerInfo;
    pointer.pointerType = PT_PEN;
    pointer.pointerId = 1;
    pointer.pointerFlags = flags;
    pointer.ptPixelLocation = {LONG(std::lround(p.x)), LONG(std::lround(p.y))};
    pointer.ptPixelLocationRaw = pointer.ptPixelLocation;
    pen.penMask = PEN_MASK_PRESSURE;
    pen.pressure = UINT32(std::lround(std::clamp(pressure, 0.0, 1.0) * 1024));
    pen.penFlags = tool_ == Tool::Eraser ? (PEN_FLAG_ERASER | PEN_FLAG_INVERTED) : PEN_FLAG_NONE;
    if (!InjectSyntheticPointerInput(device_, &info, 1)) {
        error_ = GetLastError();
        errorFlags_=flags;errorPoint_=p;
        OutputDebugStringW(
            (L"MousePen InjectSyntheticPointerInput error " + std::to_wstring(error_) + L"\n").c_str());
        return false;
    }
    last_ = p;
    return true;
}
bool SyntheticPenOutput::hover(Point p) {
    if (!open() || contact_)
        return false;
    bool ok = send(p, POINTER_FLAG_INRANGE | POINTER_FLAG_UPDATE, 0);
    if (ok)
        inRange_ = true;
    return ok;
}
bool SyntheticPenOutput::begin(uint64_t, Tool t, InkPoint p) {
    if (contact_ && !end(last_))
        return false;
    tool_ = t;
    if (!inRange_ && !hover(p.position))
        return false;
    bool ok = send(p.position,
                   POINTER_FLAG_INRANGE | POINTER_FLAG_INCONTACT | POINTER_FLAG_DOWN |
                       POINTER_FLAG_FIRSTBUTTON,
                   p.pressure);
    if (ok)
        contact_ = true;
    return ok;
}
bool SyntheticPenOutput::move(InkPoint p) {
    return contact_ && send(p.position,
                            POINTER_FLAG_INRANGE | POINTER_FLAG_INCONTACT | POINTER_FLAG_UPDATE |
                                POINTER_FLAG_FIRSTBUTTON,
                            p.pressure);
}
bool SyntheticPenOutput::end(Point) {
    if (!contact_)
        return true;
    bool ok = send(last_, POINTER_FLAG_INRANGE | POINTER_FLAG_UP, 0);
    if (ok)
        contact_ = false;
    return ok;
}
void SyntheticPenOutput::cancel() {
    if (!device_)
        return;
    if (contact_)
        send(last_, POINTER_FLAG_UP | POINTER_FLAG_CANCELED, 0);
    else if (inRange_)
        send(last_, POINTER_FLAG_UPDATE, 0);
    contact_ = inRange_ = false;
    // Destroy on cancellation even if the release API failed.
    DestroySyntheticPointerDevice(device_);
    device_ = nullptr;
}
} // namespace mp
