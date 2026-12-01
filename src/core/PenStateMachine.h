#pragma once
#include "Types.h"
namespace mp {
class PenStateMachine {
    State state_{State::Disabled};
    bool left_{}, right_{}, leftBlocked_{}, rightBlocked_{};

  public:
    State state() const { return state_; }
    Tool tool() const {
        return state_ == State::Writing   ? Tool::Pen
               : state_ == State::Erasing ? Tool::Eraser
                                          : Tool::Hover;
    }
    bool enabled() const { return state_ != State::Disabled; }
    void enable() {
        state_ = State::Hover;
        left_ = right_ = leftBlocked_ = rightBlocked_ = false;
    }
    void disable() {
        state_ = State::Disabled;
        left_ = right_ = leftBlocked_ = rightBlocked_ = false;
    }
    void cancel() {
        if (enabled()) {
            state_ = State::Hover;
            leftBlocked_ = left_;
            rightBlocked_ = right_;
        }
    }
    void buttons(uint16_t flags);
};
} // namespace mp
