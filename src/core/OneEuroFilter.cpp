#include "OneEuroFilter.h"
#include <numbers>
namespace mp {
void OneEuroFilter::measureRoughness(Point from, Point to, double dt) {
    // Compare changes of acceleration at equal time intervals across mouse polling rates.
    constexpr double interval = .008;
    phase_ += dt;
    while (phase_ >= interval) {
        phase_ -= interval;
        const Point q = mix(from, to, 1 - phase_ / dt);
        if (historySize_ == 3) {
            const double departure = length(q - history_[0] * 3 + history_[1] * 3 - history_[2]);
            roughness_ += .30 * (departure - roughness_);
        }
        history_[2] = history_[1];
        history_[1] = history_[0];
        history_[0] = q;
        historySize_ = std::min(3u, historySize_ + 1);
    }
}
double OneEuroFilter::alpha(double cutoff, double dt) {
    return 1.0 / (1.0 + 1.0 / (2 * std::numbers::pi * cutoff * dt));
}
Point OneEuroFilter::update(Point p, double dt, double strength, bool enabled, bool sharp) {
    dt = std::clamp(dt, 0.0001, 0.05);
    const Point step = p - previous_;
    const Point from = previous_;
    if (!enabled || strength <= 0 || sharp) {
        reset(p);
        return p;
    }
    derivative_ = mix(derivative_, step / dt, alpha(1.5, dt));
    previous_ = p;
    measureRoughness(from, p, dt);
    // A deliberate bend turns progressively in one direction. A wobble repeatedly
    // turns back. Compare signed and total turning over the same short interval.
    const Point oldVelocity = recentVelocity_;
    recentVelocity_ = mix(recentVelocity_, step / dt, -std::expm1(-dt / .006));
    const double signedArea = oldVelocity.x * recentVelocity_.y - oldVelocity.y * recentVelocity_.x;
    const double angle = std::atan2(signedArea, dot(oldVelocity, recentVelocity_));
    const double weight = -std::expm1(-dt / .030);
    signedRate_ += weight * (angle / dt - signedRate_);
    totalRate_ += weight * (std::abs(angle) / dt - totalRate_);
    const double wobble = std::clamp((totalRate_ - std::abs(signedRate_) - 2.) / 12., 0., 1.);
    const double amount = std::clamp(strength / 25., 0., 4.);
    const double gain = -std::expm1(-dt / (.015 * amount));
    center_ = mix(center_, p, gain);
    smoothCenter_ = mix(smoothCenter_, center_, gain);
    // Leave clean inflections alone when their changes of acceleration are subpixel.
    const double irregularity = std::clamp((roughness_ - .25) / .50, 0., 1.);
    // A quick sweep out of a shaky mark must catch up on the first substantial packet.
    double speed = length(recentVelocity_);
    const double stepLength = length(step);
    if (stepLength >= 1.5)
        speed = std::max(speed, stepLength / dt);
    const double fineMotion = std::clamp((800. - speed) / 400., 0., 1.);
    Point correction = (smoothCenter_ - p) * (wobble * irregularity * fineMotion);
    const double limit = 2.25 * amount;
    if (length(correction) > limit)
        correction = correction * (limit / length(correction));
    Point guided = p + correction;
    // 25% -> min cutoff 25 Hz, beta .035 (output units / second).
    double cutoff =
        std::clamp(25.0 * 25.0 / std::max(1.0, strength), 1.0, 120.0) + .035 * length(derivative_);
    double a = alpha(cutoff, dt);
    filtered_ = mix(filtered_, guided, a);
    // Bound the additional tracking distance relative to the stabilized sample.
    const double maxLag = .25 + .022 * std::clamp(strength, 0., 100.);
    const Point behind = filtered_ - guided;
    const double lag = length(behind);
    if (lag > maxLag)
        filtered_ = guided + behind * (maxLag / lag);
    return filtered_;
}
} // namespace mp
