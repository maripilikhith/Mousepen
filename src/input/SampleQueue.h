#pragma once
#include "core/Types.h"
#include <array>
#include <mutex>
#include <optional>
namespace mp {
// Bounded producer/consumer queue. Overflow is an explicit cancellation barrier.
template <size_t Capacity = 2048> class SampleQueue {
    std::array<Sample, Capacity> data_{};
    size_t head_{}, size_{};
    bool overflow_{};
    std::mutex mutex_;

  public:
    bool push(const Sample &s) {
        std::lock_guard lock(mutex_);
        if (size_ == Capacity) {
            head_ = size_ = 0;
            overflow_ = true;
            return false;
        }
        data_[(head_ + size_) % Capacity] = s;
        ++size_;
        return true;
    }
    bool takeOverflow() {
        std::lock_guard lock(mutex_);
        bool o = overflow_;
        overflow_ = false;
        return o;
    }
    std::optional<Sample> pop() {
        std::lock_guard lock(mutex_);
        if (!size_ || overflow_)
            return {};
        auto s = data_[head_];
        head_ = (head_ + 1) % Capacity;
        --size_;
        return s;
    }
    void reset() {
        std::lock_guard lock(mutex_);
        head_ = size_ = 0;
        overflow_ = false;
    }
};
} // namespace mp
