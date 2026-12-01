#define CATCH_CONFIG_MAIN
#include <new>
#include <catch2/catch.hpp>
#include "core/InkEngine.h"
#include "output/CanvasOutput.h"
#include "input/SampleQueue.h"
#include "input/SuppressionPolicy.h"
#include "core/PadMapping.h"
#include <limits>
#include <fstream>
using namespace mp;
TEST_CASE("Floating pad maps corners and center of an offset page without distortion") {
    auto map = PadMapping::fit({-900, 150, -300, 450}, {10, 30, 310, 230});
    REQUIRE(map.scale == Approx(.5));
    REQUIRE(map.padTip({-900, 150}) == Point{10, 55});
    REQUIRE(map.padTip({-600, 300}) == Point{160, 130});
    REQUIRE(map.padTip({10, 1000}) == Point{310, 205});
    auto portrait = PadMapping::fit({0, 0, 100, 300}, {0, 0, 200, 150});
    REQUIRE(portrait.padTip({0, 0}) == Point{75, 0});
    REQUIRE(portrait.padTip({100, 300}) == Point{125, 150});
}
TEST_CASE("Mouse suppression fails open outside a live physical target lease") {
    REQUIRE(shouldSuppressMouse(true, false, true, 1000, 501));
    REQUIRE_FALSE(shouldSuppressMouse(true, false, true, 1000, 500));
    REQUIRE_FALSE(shouldSuppressMouse(false, false, true, 1000, 900));
    REQUIRE_FALSE(shouldSuppressMouse(true, true, true, 1000, 900));
    REQUIRE_FALSE(shouldSuppressMouse(true, false, false, 1000, 900));
    REQUIRE_FALSE(shouldSuppressMouse(true, false, true, 800, 900));
}
struct Spy : IInkOutput {
    struct Event {
        char kind;
        Point p;
        Tool tool;
    };
    std::vector<Event> events;
    bool fail{};
    Tool tool{};
    bool begin(uint64_t, Tool t, InkPoint p) override {
        tool = t;
        events.push_back({'B', p.position, t});
        return !fail;
    }
    bool hover(Point p) override {
        events.push_back({'H', p, Tool::Hover});
        return !fail;
    }
    bool move(InkPoint p) override {
        events.push_back({'M', p.position, tool});
        return !fail;
    }
    bool end(Point p) override {
        events.push_back({'E', p, tool});
        return !fail;
    }
    void cancel() override { events.push_back({'C', {}, Tool::Hover}); }
    int count(char kind) const {
        return static_cast<int>(
            std::count_if(events.begin(), events.end(), [&](auto &e) { return e.kind == kind; }));
    }
};
struct Rig {
    Spy out;
    InkEngine engine{out};
    uint64_t seq{};
    double time{};
    Rig() {
        Settings s;
        s.gainX = s.gainY = 1;
        s.unitsPerCountX = s.unitsPerCountY = 1;
        s.landing = false;
        s.oneEuro = false;
        s.jitter = 0;
        engine.configure(s);
        engine.setBounds({-10000, -10000, 10000, 10000});
        engine.enable({0, 0});
    }
    void send(Point delta = {}, uint16_t buttons = 0) {
        time += .01;
        engine.process({delta, time, ++seq, 7, buttons, false});
    }
};
TEST_CASE("300 calibrated units map to 100 output units without duplicate gain") {
    Rig r;
    r.send({}, LeftDown);
    r.send({300, 0});
    REQUIRE(r.engine.tip().x == Approx(100));
}
TEST_CASE("fractional movement is retained") {
    Rig r;
    r.send({}, LeftDown);
    for (int i = 0; i < 300; ++i)
        r.send({.01, 0});
    REQUIRE(r.engine.tip().x == Approx(1));
}
TEST_CASE("hover speed is independent of zoom and never inks") {
    Rig r;
    r.send({10, 5});
    REQUIRE(r.engine.tip().x == Approx(12));
    REQUIRE(r.out.count('M') == 0);
    REQUIRE(r.out.count('B') == 0);
}
TEST_CASE("100 taps produce exactly 100 dots and no moving segments") {
    CanvasOutput out;
    InkEngine e(out);
    e.enable({100, 100});
    for (uint64_t i = 1; i <= 200; ++i)
        e.process({{}, i * .01, i, 1, uint16_t(i % 2 ? LeftDown : LeftUp), false});
    REQUIRE(out.strokeCount() == 100);
    for (auto &s : out.snapshot())
        REQUIRE(s->points.size() == 1);
}
TEST_CASE("transition deltas never draw connecting lines") {
    Rig r;
    r.send({500, 0});
    auto tip = r.engine.tip();
    r.send({999, 999}, LeftDown);
    REQUIRE(r.engine.tip() == tip);
    REQUIRE(r.out.events.back().p == tip);
    r.send({30, 0});
    auto end = r.engine.tip();
    int before = r.out.count('M');
    r.send({900, 900}, LeftUp);
    REQUIRE(r.engine.tip() == end);
    REQUIRE(r.out.count('M') == before);
}
TEST_CASE("release does not flush pending filter or resampling motion") {
    Rig r;
    auto s = r.engine.settings();
    s.oneEuro = true;
    r.engine.configure(s);
    r.send({}, LeftDown);
    r.send({900, 50});
    int n = r.out.count('M');
    auto p = r.engine.tip();
    r.send({}, LeftUp);
    REQUIRE(r.out.count('M') == n);
    REQUIRE(r.out.events.back().kind == 'E');
    REQUIRE(r.out.events.back().p == p);
    for (int i = 0; i < 100; ++i)
        r.send();
    REQUIRE(r.out.count('M') == n);
}
TEST_CASE("subspacing movement is visible before release and release adds nothing") {
    Rig r;
    r.send({}, LeftDown);
    r.send({.3, 0});
    REQUIRE(r.engine.tip().x == Approx(.1));
    int n = r.out.count('M');
    REQUIRE(n == 1);
    r.send({}, LeftUp);
    REQUIRE(r.out.count('M') == n);
}
TEST_CASE("right has priority and releasing it cannot resume a held left") {
    Rig r;
    r.send({}, LeftDown);
    r.send({}, RightDown);
    REQUIRE(r.engine.state() == State::Erasing);
    r.send({10, 0});
    REQUIRE(r.out.events.back().tool == Tool::Eraser);
    r.send({}, RightUp);
    REQUIRE(r.engine.state() == State::Hover);
    r.send({}, LeftUp);
    r.send({}, LeftDown);
    REQUIRE(r.engine.state() == State::Writing);
}
TEST_CASE("simultaneous button down selects only eraser") {
    Rig r;
    r.send({}, LeftDown | RightDown);
    REQUIRE(r.out.count('B') == 1);
    REQUIRE(r.out.events.back().tool == Tool::Eraser);
}
TEST_CASE("ambiguous down and up is not an invented stroke") {
    Rig r;
    r.send({100, 0}, LeftDown | LeftUp);
    REQUIRE(r.out.count('B') == 0);
}
TEST_CASE("cancellation needs fresh button press") {
    Rig r;
    r.send({}, LeftDown);
    r.send({30, 0});
    r.engine.cancel();
    auto n = r.out.count('M');
    r.send({30, 0});
    REQUIRE(r.out.count('M') == n);
    r.send({}, LeftUp);
    r.send({}, LeftDown);
    REQUIRE(r.engine.state() == State::Writing);
}
TEST_CASE("disable discards strokes and subsequent events cannot start ink") {
    Rig r;
    r.send({}, LeftDown);
    r.engine.disable();
    r.send({30, 0}, LeftDown);
    REQUIRE(r.engine.state() == State::Disabled);
    REQUIRE(r.out.count('B') == 1);
}
TEST_CASE("cancelled held eraser cannot restart on an unrelated left press") {
    Rig r;
    r.send({}, RightDown);
    r.engine.cancel();
    r.send({}, LeftDown);
    REQUIRE(r.engine.state() == State::Hover);
    r.send({}, LeftUp | RightUp);
    r.send({}, RightDown);
    REQUIRE(r.engine.state() == State::Erasing);
}
TEST_CASE("old timestamps and sequences cannot start new strokes") {
    Rig r;
    r.send();
    r.engine.process({{}, 0, 0, 7, LeftDown, false});
    REQUIRE(r.out.count('B') == 0);
    REQUIRE(r.engine.diagnostics().stale == 1);
}
TEST_CASE("devices are not combined") {
    Rig r;
    r.send();
    r.engine.process({{}, 1, 99, 8, LeftDown, false});
    REQUIRE(r.out.count('B') == 0);
    REQUIRE(r.engine.diagnostics().ignoredDevices == 1);
}
TEST_CASE("absolute packets cancel instead of becoming giant deltas") {
    Rig r;
    r.send({}, LeftDown);
    r.engine.process({{65000, 65000}, 1, 99, 7, 0, true});
    REQUIRE(r.engine.state() == State::Hover);
    REQUIRE(r.engine.diagnostics().absolute == 1);
}
TEST_CASE("output failure disables engine") {
    Rig r;
    r.out.fail = true;
    r.send({}, LeftDown);
    REQUIRE(r.engine.state() == State::Disabled);
    REQUIRE(r.engine.diagnostics().outputFailures == 1);
}
TEST_CASE("bounds do not accumulate invisible excess movement") {
    TabletMapper m;
    m.setBounds({-100, -100, 100, 100});
    m.anchor({90, 0});
    Settings s;
    s.magnification = 1;
    s.gainX = 1;
    m.move({1000, 0}, Tool::Pen, s);
    REQUIRE(m.position().x == 100);
    m.move({-1, 0}, Tool::Pen, s);
    REQUIRE(m.position().x == 99);
}
TEST_CASE("independent axes precision and negative desktop coordinates") {
    TabletMapper m;
    Settings s;
    s.gainX = 2;
    s.gainY = .5;
    s.precision = true;
    m.setBounds({-1000, -500, 1000, 500});
    m.anchor({-100, 0});
    auto p = m.move({60, 60}, Tool::Pen, s);
    REQUIRE(p.x == Approx(-80));
    REQUIRE(p.y == Approx(5));
}
TEST_CASE("DPI conversion roundtrips physical positions") {
    for (double dpi : {96, 120, 144, 192}) {
        Point p{-1400, 800};
        auto q = TabletMapper::dipToPhysical(TabletMapper::physicalToDip(p, dpi), dpi);
        REQUIRE(q.x == Approx(p.x));
        REQUIRE(q.y == Approx(p.y));
    }
}
TEST_CASE("landing protection discards small click jitter") {
    Rig r;
    auto s = r.engine.settings();
    s.landing = true;
    r.engine.configure(s);
    r.send({}, LeftDown);
    r.send({.5, 0});
    REQUIRE(r.out.count('M') == 0);
    r.send({.5, 0});
    r.send({3, 0});
    REQUIRE(r.engine.tip().x == Approx(1));
}
TEST_CASE("large intentional motion passes landing immediately") {
    Rig r;
    auto s = r.engine.settings();
    s.landing = true;
    r.engine.configure(s);
    r.send({}, LeftDown);
    r.send({9, 0});
    REQUIRE(r.engine.tip().x == Approx(3));
}
TEST_CASE("Fine deliberate downstrokes survive landing while alternating click wobble stays a dot") {
    Rig r;
    auto s = r.engine.settings();
    s.landing = true;
    r.engine.configure(s);
    auto packet = [&](double x, uint16_t button = 0) {
        r.time += .001;
        r.engine.process({{x, 0}, r.time, ++r.seq, 7, button, false});
    };
    packet(0, LeftDown);
    for (int i = 0; i < 12; ++i)
        packet(i % 2 ? -.25 : .25);
    packet(0, LeftUp);
    REQUIRE(r.out.count('M') == 0);
    packet(0, LeftDown);
    for (int i = 0; i < 4; ++i)
        packet(.25);
    REQUIRE(r.engine.tip().x == Approx(1. / 3));
    auto moves = r.out.count('M');
    packet(0, LeftUp);
    REQUIRE(r.out.count('M') == moves);
}
TEST_CASE("Fine motion below the per-packet threshold keeps its elapsed time") {
    auto draw = [](int packets) {
        Rig r;
        auto s = r.engine.settings();
        s.oneEuro = true;
        s.jitter = .2;
        r.engine.configure(s);
        r.send({}, LeftDown);
        for (int k = 0; k < 12 * packets; ++k) {
            r.time += .008 / packets;
            r.engine.process({{.25 / packets, 0}, r.time, ++r.seq, 7, 0, false});
        }
        return r.engine.tip().x;
    };
    REQUIRE(draw(4) == Approx(draw(1)));
}
TEST_CASE("Fast corners retain the measured vertex before the new leg") {
    Rig r;
    auto s = r.engine.settings();
    s.oneEuro = true;
    r.engine.configure(s);
    r.send({}, LeftDown);
    for (int i = 0; i < 8; ++i)
        r.send({6, 0});
    REQUIRE(r.engine.tip().x < 16);
    REQUIRE(r.engine.tip().x >= 15.2);
    r.send({0, 6});
    REQUIRE(std::any_of(r.out.events.begin(), r.out.events.end(),
                        [](auto &e) { return e.kind == 'M' && e.p == Point{16, 0}; }));
    REQUIRE(r.engine.tip() == Point{16, 2});
}
TEST_CASE("Default smoothing damps subpixel tremor without leaving fast strokes behind") {
    OneEuroFilter filter;
    filter.reset({});
    for (int i = 0; i < 100; ++i) {
        Point target{0, (i % 2 ? -.45 : .45)};
        REQUIRE(std::abs(filter.update(target, .001, 25, true, false).y) < .15);
    }
    for (int i = 1; i < 50; ++i) {
        Point target{double(i) * 2, 0};
        auto p = filter.update(target, .002, 25, true, false);
        REQUIRE(distance(p, target) <= .800001);
        REQUIRE(p.x <= target.x);
    }
}
TEST_CASE("One Euro bypass and sharp corner respond without lag") {
    OneEuroFilter f;
    f.reset({});
    REQUIRE(f.update({10, 5}, .01, 0, true, false) == Point{10, 5});
    f.reset({});
    REQUIRE(f.update({10, 5}, .01, 25, true, true) == Point{10, 5});
}
TEST_CASE("Unsteady diagonal strokes are smoothed in page coordinates across mouse reporting rates") {
    for (int hz : {125, 500, 1000}) {
        Rig r;
        auto s = r.engine.settings();
        s.oneEuro = true;
        s.unitsPerCountX = s.unitsPerCountY = .25;
        s.gainX = s.gainY = 2;
        r.engine.configure(s);
        r.engine.process({{}, 0, ++r.seq, 1, LeftDown, false});
        const Point tangent{-.6, .8}, perp{-.8, -.6};
        Point last{};
        double squaredInk = 0, squaredInput = 0;
        for (int i = 1; i <= hz; ++i) {
            double t = double(i) / hz;
            auto p = tangent * (130 * t) + perp * (.85 * std::sin(95 * t) + .55 * std::sin(191 * t));
            Point counts{std::round(6 * p.x), std::round(6 * p.y)};
            r.engine.process({counts - last, t, ++r.seq, 1, 0, false});
            last = counts;
            if (t > .1) {
                squaredInk += std::pow(dot(r.engine.tip(), perp), 2);
                squaredInput += std::pow(dot(counts / 6., perp), 2);
            }
        }
        CAPTURE(hz);
        REQUIRE(std::sqrt(squaredInk / squaredInput) < .74);
        auto before = r.engine.tip();
        r.engine.process({{}, 1.01, ++r.seq, 1, LeftUp, false});
        REQUIRE(r.engine.tip() == before);
    }
}
TEST_CASE("resampler preserves remainder and caps large jumps") {
    StrokeResampler r;
    r.reset({});
    REQUIRE(r.update({.3, 0}, .4, true).empty());
    auto v = r.update({.9, 0}, .4, true);
    REQUIRE(v.size() == 2);
    REQUIRE(v[0].x == Approx(.4));
    REQUIRE(v[1].x == Approx(.8));
    REQUIRE(r.remainder() == Approx(.1));
    REQUIRE(r.update({1e6, 0}, .4, true).size() <= 512);
}
TEST_CASE("overflow explicitly cancels and resets queue") {
    SampleQueue<2> q;
    REQUIRE(q.push({}));
    REQUIRE(q.push({}));
    REQUIRE_FALSE(q.push({{}, 0, 0, 0, LeftUp}));
    REQUIRE(q.takeOverflow());
    REQUIRE_FALSE(q.pop().has_value());
    REQUIRE_FALSE(q.takeOverflow());
}
TEST_CASE("stroke eraser geometry and undo redo") {
    CanvasOutput c;
    c.begin(1, Tool::Pen, {{0, 0}, .5});
    c.move({{100, 0}, .5});
    c.end({});
    c.begin(2, Tool::Eraser, {{50, -100}, .5});
    c.move({{50, 100}, .5});
    c.end({});
    REQUIRE(c.strokeCount() == 0);
    REQUIRE(c.undo());
    REQUIRE(c.strokeCount() == 1);
    REQUIRE(c.redo());
    REQUIRE(c.strokeCount() == 0);
}
TEST_CASE("clear can be undone and hover cannot alter document") {
    CanvasOutput c;
    c.begin(1, Tool::Pen, {{1, 1}, .5});
    c.end({});
    auto rev = c.revision();
    c.hover({100, 100});
    REQUIRE(c.revision() == rev);
    c.clear();
    REQUIRE(c.strokeCount() == 0);
    c.undo();
    REQUIRE(c.strokeCount() == 1);
}
TEST_CASE("configuration rejects invalid values and profiles show intended gain") {
    Settings s;
    s.magnification = 0;
    s.gainX = std::numeric_limits<double>::quiet_NaN();
    s.validate();
    REQUIRE(s.magnification == 1);
    REQUIRE(s.gainX == 1);
    s.profile(1);
    REQUIRE(s.effectiveGainX() == Approx(.15));
    s.profile(4);
    REQUIRE(s.effectiveGainX() == Approx(.75));
}
TEST_CASE("configuration schema and atomic save roundtrip") {
    auto p = std::filesystem::temp_directory_path() / "mousepen-test-settings.json";
    Settings s;
    s.profile(1);
    std::string d;
    REQUIRE(s.save(p, d));
    Settings loaded;
    REQUIRE(loaded.load(p, d));
    REQUIRE(loaded.magnification == Approx(s.magnification));
    {
        std::ofstream f(p);
        f << "{\"schemaVersion\":99}";
    }
    REQUIRE_FALSE(loaded.load(p, d));
    std::filesystem::remove(p);
}
