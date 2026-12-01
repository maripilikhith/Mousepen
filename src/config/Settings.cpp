#include "Settings.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
namespace mp {
using nlohmann::json;
void Settings::validate() {
    auto range = [](double &v, double lo, double hi, double fallback) {
        v = std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
    };
    range(magnification, 1, 10, 3);
    range(gainX, .05, 4, 1);
    range(gainY, .05, 4, 1);
    range(hoverGain, .1, 5, 1.2);
    range(eraserGain, .1, 5, 1);
    range(unitsPerCountX, .0001, 10, .25);
    range(unitsPerCountY, .0001, 10, .25);
    range(stabilization, 0, 100, 25);
    range(penWidth, .5, 20, 2);
    range(eraserSize, 4, 100, 24);
    range(jitter, 0, 3, .2);
    range(tension, 0, 1, .65);
    range(spacing, .05, 5, .4);
    range(landingMs, 0, 60, 25);
    range(landingTolerance, 0, 5, 1.5);
    paper = std::clamp(paper, 0, 3);
    curve = std::clamp(curve, 0, 2);
    color = std::clamp(color, 0, 4);
    if (linkedAxes)
        gainY = gainX;
    schemaVersion = 1;
}
void Settings::profile(int index) {
    static constexpr double gains[] = {1.0 / 3, .15, .45, .5, .75};
    index = std::clamp(index, 0, 4);
    magnification = 1.0 / gains[index];
    gainX = gainY = 1;
    linkedAxes = true;
    stabilization = index == 2 ? 35 : index == 3 ? 15 : index == 4 ? 10 : 25;
    penWidth = index == 1 ? 1.25 : 2;
    jitter = index == 1 ? .1 : .2;
    spacing = index == 1 ? .2 : .4;
    precision = false;
    validate();
}
#define MP_FIELDS(F)                                                                                    \
    F(magnification)                                                                                    \
    F(gainX)                                                                                            \
    F(gainY) F(hoverGain) F(eraserGain) F(unitsPerCountX) F(unitsPerCountY) F(stabilization)            \
        F(penWidth) F(eraserSize) F(jitter) F(tension) F(spacing) F(landingMs) F(landingTolerance)      \
            F(linkedAxes) F(precision) F(corners) F(oneEuro) F(resampling) F(landing) F(adaptiveGain)   \
                F(simulatedPressure) F(wheelZoom) F(calibrated) F(paper) F(curve) F(color)
bool Settings::load(const std::filesystem::path &p, std::string &diagnostic) {
    if (!std::filesystem::exists(p)) {
        diagnostic = "Using defaults; calibrate your mouse.";
        return true;
    }
    try {
        if (std::filesystem::file_size(p) > 65536)
            throw std::runtime_error("Settings exceed 64 KiB");
        std::ifstream in(p);
        json j;
        in >> j;
        if (!j.is_object() || j.value("schemaVersion", 0) != 1)
            throw std::runtime_error("Unsupported settings version");
        Settings next;
#define READ_FIELD(name)                                                                                \
    if (j.contains(#name))                                                                              \
        j.at(#name).get_to(next.name);
        MP_FIELDS(READ_FIELD)
#undef READ_FIELD
        next.validate();
        *this = next;
        diagnostic = "Settings loaded.";
        return true;
    } catch (const std::exception &e) {
        diagnostic = e.what();
        return false;
    }
}
bool Settings::save(const std::filesystem::path &p, std::string &diagnostic) const {
    try {
        Settings safe = *this;
        safe.validate();
        json j;
        j["schemaVersion"] = 1;
#define WRITE_FIELD(name) j[#name] = safe.name;
        MP_FIELDS(WRITE_FIELD)
#undef WRITE_FIELD
        auto tmp = p;
        tmp += ".tmp";
        {
            std::ofstream out(tmp, std::ios::trunc);
            out << j.dump(2) << '\n';
            out.flush();
            if (!out)
                throw std::runtime_error("Cannot write settings");
        }
#ifdef _WIN32
        if (!MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Cannot replace settings file");
#else
        std::filesystem::rename(tmp, p);
#endif
        diagnostic = "Settings saved.";
        return true;
    } catch (const std::exception &e) {
        diagnostic = e.what();
        return false;
    }
}
} // namespace mp
