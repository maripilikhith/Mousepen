#pragma once
#include "Types.h"
namespace mp {
class OneEuroFilter {
    Point previous_{}, filtered_{}, derivative_{};
    Point center_{}, smoothCenter_{};
    Point recentVelocity_{};
    double signedRate_{}, totalRate_{};
    Point history_[3]{};
    double phase_{}, roughness_{};
    unsigned historySize_{};
    void measureRoughness(Point from, Point to, double dt);

  public:
    static double alpha(double cutoff, double dt);
    bool settledHeading() const {
        return historySize_ == 3 && roughness_ < .25 && totalRate_ - std::abs(signedRate_) < 2.;
    }
    void reset(Point p) {
        previous_ = filtered_ = center_ = smoothCenter_ = p;
        derivative_ = recentVelocity_ = {};
        signedRate_ = totalRate_ = 0;
        history_[0] = p;
        historySize_ = 1;
        phase_ = roughness_ = 0;
    }
    Point update(Point p, double dt, double strength, bool enabled, bool sharp);
};
} // namespace mp
