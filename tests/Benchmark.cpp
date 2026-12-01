#include "core/InkEngine.h"
#include <chrono>
#include <iostream>
#include <vector>
#include <numbers>
using namespace mp;
class TraceOutput final : public IInkOutput {
    Point previous{};

  public:
    size_t moves{}, strokes{};
    double pathLength{};
    bool begin(uint64_t, Tool, InkPoint p) override {
        previous = p.position;
        ++strokes;
        return true;
    }
    bool hover(Point) override { return true; }
    bool move(InkPoint p) override {
        pathLength += distance(previous, p.position);
        previous = p.position;
        ++moves;
        return true;
    }
    bool end(Point) override { return true; }
    void cancel() override {}
};
// Deterministic handwriting traces in page pixels with the default writing gain.
void handwritingReplay(int hz) {
    TraceOutput output;
    InkEngine engine(output);
    Settings s;
    engine.configure(s);
    engine.setBounds({-1000, -1000, 1000, 1000});
    engine.enable({});
    uint64_t seq{};
    auto send = [&](Point d, uint16_t flags = 0) {
        ++seq;
        engine.process({d, double(seq) / hz, seq, 1, flags, false});
    };
    send({}, LeftDown);
    std::vector<double> errors;
    Point prev{};
    for (int i = 1; i <= hz / 2; ++i) {
        double t = double(i) / hz;
        Point ideal{220 * t, 9 * std::sin(2 * std::numbers::pi * 6 * t)};
        send((ideal - prev) / (s.unitsPerCountX * s.effectiveGainX()));
        errors.push_back(distance(engine.tip(), ideal));
        prev = ideal;
    }
    send({}, LeftUp);
    std::sort(errors.begin(), errors.end());
    engine.enable({});
    send({}, LeftDown);
    int first = 0;
    for (int i = 1; i <= hz / 10; ++i) {
        send({240. / hz, 0});
        if (!first && engine.tip().x >= .5)
            first = i;
    }
    std::cout << "Handwriting " << hz << " Hz: loop tracking p95 "
              << errors[size_t(.95 * (errors.size() - 1))] << " px, first half-pixel on slow downstroke "
              << 1000. * first / hz << " ms\n";
}
// Model a diagonal stem and a small circular letter, using integer raw counts as a mouse does.
// The error is measured after rounding to the pixels delivered by the Keep drag backend.
void noisyReplay(int hz, bool loop) {
    TraceOutput output;
    InkEngine engine(output);
    Settings s;
    engine.configure(s);
    engine.setBounds({-500, -500, 500, 500});
    engine.enable({});
    engine.process({{}, 0, 1, 1, LeftDown, false});
    const double scale = s.unitsPerCountX * s.effectiveGainX();
    const Point tangent{.8, .6}, normal{-.6, .8};
    Point oldCounts{};
    double squared = 0;
    int measured = 0;
    for (int i = 1; i <= hz; ++i) {
        const double t = double(i) / hz, a = t * 2 * std::numbers::pi * 2;
        Point n = loop ? Point{std::cos(a), std::sin(a)} : normal;
        Point ideal = loop ? Point{8 * (n.x - 1), 8 * n.y} : tangent * (160 * t);
        double wobble =
            .9 * std::sin(2 * std::numbers::pi * 13 * t) + .5 * std::sin(2 * std::numbers::pi * 37 * t);
        Point input = ideal + n * wobble;
        Point counts{std::round(input.x / scale), std::round(input.y / scale)};
        engine.process({counts - oldCounts, t, uint64_t(i + 1), 1, 0, false});
        oldCounts = counts;
        auto p = engine.tip();
        Point pixel{std::round(p.x), std::round(p.y)};
        if (i > hz / 10) {
            double error = loop ? distance(pixel, {-8, 0}) - 8 : dot(pixel, normal);
            squared += error * error;
            ++measured;
        }
    }
    std::cout << hz << " Hz noisy " << (loop ? "loop" : "stem") << " RMS error "
              << std::sqrt(squared / measured) << " page px\n";
}
int main() {
    for (int hz : {125, 500, 1000}) {
        noisyReplay(hz, false);
        noisyReplay(hz, true);
    }
    for (int hz : {125, 500, 1000})
        handwritingReplay(hz);
    using Clock = std::chrono::steady_clock;
    for (bool filtered : {false, true}) {
        TraceOutput output;
        InkEngine engine(output);
        Settings s;
        s.gainX = s.gainY = 1;
        s.unitsPerCountX = s.unitsPerCountY = 1;
        s.oneEuro = filtered;
        s.resampling = filtered;
        s.landing = false;
        s.jitter = 0;
        engine.configure(s);
        engine.setBounds({-1e6, -1e6, 1e6, 1e6});
        engine.enable({});
        std::vector<double> times;
        times.reserve(100000);
        uint64_t sequence = 0;
        double timestamp = 0;
        auto send = [&](Point d, uint16_t flags) {
            timestamp += .001;
            auto start = Clock::now();
            engine.process({d, timestamp, ++sequence, 1, flags, false});
            times.push_back(std::chrono::duration<double, std::micro>(Clock::now() - start).count());
        };
        for (int stroke = 0; stroke < 200; ++stroke) {
            send({}, LeftDown);
            for (int i = 0; i < 500; ++i) {
                double t = i * .04;
                send({3 * std::cos(t), 3 * std::sin(t)}, 0);
            }
            send({}, LeftUp);
        }
        std::sort(times.begin(), times.end());
        std::cout << (filtered ? "filtered" : "raw") << ": samples=" << times.size()
                  << ", process_p50_us=" << times[times.size() / 2]
                  << ", process_p95_us=" << times[size_t((times.size() - 1) * .95)]
                  << ", strokes=" << output.strokes << ", output_moves=" << output.moves
                  << ", path_length=" << output.pathLength << '\n';
    }
    std::cout << "Synthetic deterministic replay; engine processing only. Not device-to-render or "
                 "handwriting-quality measurement.\n";
}
