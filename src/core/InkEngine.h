#pragma once
#include "TabletMapper.h"
#include "PenStateMachine.h"
#include "OneEuroFilter.h"
#include "StrokeResampler.h"
#include "output/IInkOutput.h"
namespace mp {
struct EngineDiagnostics {
    uint64_t received{}, stale{}, ignoredDevices{}, absolute{}, cancellations{}, outputFailures{};
};
class InkEngine {
    IInkOutput &output_;
    Settings settings_;
    TabletMapper mapper_;
    PenStateMachine state_;
    OneEuroFilter filter_;
    StrokeResampler resampler_;
    Point tip_{600, 400}, accumulator_{}, direction_{}, landingMotion_{};
    double time_{}, startTime_{}, lastMotionTime_{}, velocity_{}, landingTravel_{};
    unsigned landingSamples_{};
    uint64_t sequence_{}, stroke_{}, device_{};
    bool landingDone_{}, active_{};
    EngineDiagnostics diagnostics_;
    void resetMotion();
    bool check(bool success);
    void finish();

  public:
    explicit InkEngine(IInkOutput &output) : output_(output) {}
    void configure(Settings s);
    const Settings &settings() const { return settings_; }
    void enable(Point anchor);
    void disable();
    void cancel();
    void setBounds(Bounds b);
    void recenter(Point p);
    void process(const Sample &sample);
    State state() const { return state_.state(); }
    bool enabled() const { return state_.enabled(); }
    Point tip() const { return tip_; }
    const EngineDiagnostics &diagnostics() const { return diagnostics_; }
};
} // namespace mp
