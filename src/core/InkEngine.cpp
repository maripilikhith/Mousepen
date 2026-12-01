#include "InkEngine.h"
namespace mp {
void InkEngine::resetMotion() {
    accumulator_ = direction_ = landingMotion_ = {};
    velocity_ = 0;
    lastMotionTime_ = time_;
    landingTravel_ = 0;
    landingSamples_ = 0;
    mapper_.anchor(tip_);
    filter_.reset(tip_);
    resampler_.reset(tip_);
}
bool InkEngine::check(bool ok) {
    if (!ok) {
        ++diagnostics_.outputFailures;
        output_.cancel();
        active_ = false;
        state_.disable();
        resetMotion();
    }
    return ok;
}
void InkEngine::finish() {
    if (active_) {
        active_ = false;
        check(output_.end(tip_));
    }
    resetMotion();
}
void InkEngine::configure(Settings s) {
    finish();
    state_.cancel();
    s.validate();
    settings_ = s;
}
void InkEngine::enable(Point p) {
    finish();
    state_.enable();
    device_ = 0;
    mapper_.anchor(p);
    tip_ = mapper_.position();
    resetMotion();
    check(output_.hover(tip_));
}
void InkEngine::disable() {
    finish();
    output_.cancel();
    state_.disable();
    resetMotion();
}
void InkEngine::cancel() {
    ++diagnostics_.cancellations;
    finish();
    output_.cancel();
    state_.cancel();
    resetMotion();
}
void InkEngine::setBounds(Bounds b) {
    cancel();
    mapper_.setBounds(b);
    tip_ = mapper_.bounds().clamp(tip_);
    resetMotion();
}
void InkEngine::recenter(Point p) {
    if (state_.state() != State::Hover)
        return;
    mapper_.anchor(p);
    tip_ = mapper_.position();
    resetMotion();
    check(output_.hover(tip_));
}
void InkEngine::process(const Sample &s) {
    ++diagnostics_.received;
    if (s.sequence <= sequence_ || !std::isfinite(s.seconds) || s.seconds < time_) {
        ++diagnostics_.stale;
        return;
    }
    sequence_ = s.sequence;
    time_ = s.seconds;
    if (!state_.enabled())
        return;
    if (s.absolute) {
        ++diagnostics_.absolute;
        cancel();
        return;
    }
    if (!finite(s.delta)) {
        cancel();
        return;
    }
    if (!device_ && s.device)
        device_ = s.device;
    if (device_ && s.device != device_) {
        ++diagnostics_.ignoredDevices;
        return;
    }
    if (s.buttons) {
        Tool previous = state_.tool();
        state_.buttons(s.buttons);
        Tool now = state_.tool();
        if (now != previous) {
            finish();
            if (!state_.enabled())
                return;
            if (now != Tool::Hover) {
                resetMotion();
                startTime_ = s.seconds;
                landingDone_ = !settings_.landing || now != Tool::Pen;
                active_ = check(output_.begin(++stroke_, now, {tip_, .5}));
            }
        }
        return; // Transition packets never contribute ambiguous motion.
    }
    Tool tool = state_.tool();
    Point d = mapper_.calibrated(s.delta, settings_);
    if (tool == Tool::Pen && !landingDone_) {
        const bool inWindow = (s.seconds - startTime_) * 1000 < settings_.landingMs;
        landingMotion_ = landingMotion_ + d;
        landingTravel_ += length(d);
        if (length(d) > 0)
            ++landingSamples_;
        const double advance = length(landingMotion_);
        // Several consistent motions establish a fine downstroke, even inside the click guard.
        const bool enoughEvidence =
            landingSamples_ >= 3 || (landingSamples_ >= 2 && advance > settings_.landingTolerance);
        const bool intentional = inWindow && enoughEvidence && length(d) <= settings_.landingTolerance &&
                                 advance >= .5 * settings_.landingTolerance &&
                                 advance >= .94 * landingTravel_ && length(d) > 0;
        if (intentional)
            d = landingMotion_;
        else if (inWindow && advance <= settings_.landingTolerance)
            return;
        landingDone_ = true;
        landingMotion_ = {};
    }
    accumulator_ = accumulator_ + d;
    if (tool == Tool::Pen && length(accumulator_) < settings_.jitter)
        return;
    d = accumulator_;
    accumulator_ = {};
    if (length(d) < 1e-12)
        return;
    // Tiny packets accumulated below the jitter threshold share one filter interval.
    double dt = std::clamp(s.seconds - lastMotionTime_, .0001, .05);
    lastMotionTime_ = s.seconds;
    double speed = length(d) / dt;
    velocity_ += -std::expm1(-dt / .012) * (speed - velocity_);
    double adaptive = (settings_.adaptiveGain && tool == Tool::Pen)
                          ? (.85 + .25 * std::min(1.0, velocity_ / 1200))
                          : 1;
    const Point previousTarget = mapper_.position();
    Point target = mapper_.move(d, tool, settings_, adaptive);
    if (tool == Tool::Hover) {
        tip_ = target;
        check(output_.hover(tip_));
        return;
    }
    if (!active_)
        return;
    Point step = target - previousTarget;
    const double stepLength = length(step), headingLength = length(direction_);
    // Remember direction over about one page pixel so single noisy counts cannot define a corner.
    const bool cornerEvidence = stepLength >= 1.5 || (stepLength > 0 && filter_.settledHeading());
    const bool sharp = settings_.corners && tool == Tool::Pen && headingLength >= .7 && cornerEvidence &&
                       dot(direction_, step) < .25 * headingLength * stepLength;
    if (sharp)
        direction_ = {};
    direction_ = direction_ * std::exp(-stepLength / 1.25) + step;
    Point next = tool == Tool::Pen
                     ? filter_.update(target, dt, settings_.stabilization, settings_.oneEuro, sharp)
                     : target;
    double pressure = settings_.simulatedPressure ? std::clamp(.65 - velocity_ / 5000, .25, .75) : .5;
    if (sharp) {
        // Include the measured vertex before moving along the new segment.
        if (settings_.oneEuro && settings_.stabilization > 0 && distance(previousTarget, tip_) > .35) {
            if (!check(output_.move({previousTarget, pressure})))
                return;
            tip_ = previousTarget;
        }
        resampler_.reset(tip_);
    }
    for (Point p :
         resampler_.update(next, settings_.spacing, settings_.resampling && tool == Tool::Pen)) {
        if (!check(output_.move({p, pressure})))
            return;
        tip_ = p;
    }
    // Show the fractional tail immediately, before release; never append it on up.
    if (distance(tip_, next) > 1e-9) {
        if (!check(output_.move({next, pressure})))
            return;
        tip_ = next;
    }
}
} // namespace mp
