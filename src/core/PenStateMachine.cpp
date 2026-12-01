#include "PenStateMachine.h"
namespace mp {
void PenStateMachine::buttons(uint16_t f) {
    if (!enabled())
        return;
    // An ambiguous down+up for the same button ends it; never invent an ink interval.
    if (f & LeftDown) {
        left_ = true;
        if (!right_)
            leftBlocked_ = false;
    }
    if (f & RightDown) {
        right_ = true;
        rightBlocked_ = false;
        if (left_)
            leftBlocked_ = true;
    }
    if (f & LeftUp) {
        left_ = false;
        leftBlocked_ = false;
    }
    if (f & RightUp) {
        right_ = false;
        rightBlocked_ = false;
        if (left_)
            leftBlocked_ = true;
    }
    // Cancellation must not resume from an unrelated button transition.
    if (state_ == State::Hover && !(f & (LeftDown | RightDown)))
        return;
    state_ = right_ ? (rightBlocked_ ? State::Hover : State::Erasing)
                    : (left_ && !leftBlocked_ ? State::Writing : State::Hover);
}
} // namespace mp
