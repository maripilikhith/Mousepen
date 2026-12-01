#pragma once
#include <filesystem>
#include <string>
namespace mp {
struct Settings {
    int schemaVersion{1};
    double magnification{3}, gainX{2}, gainY{2}, hoverGain{1.2}, eraserGain{1};
    double unitsPerCountX{0.25}, unitsPerCountY{0.25};
    double stabilization{25}, penWidth{2}, eraserSize{24}, jitter{0.2};
    double tension{0.65}, spacing{0.4}, landingMs{25}, landingTolerance{1.5};
    bool linkedAxes{true}, precision{}, corners{true}, oneEuro{true}, resampling{true};
    bool landing{true}, adaptiveGain{}, simulatedPressure{}, wheelZoom{};
    bool calibrated{};
    int paper{}, curve{}, color{}; // 0 grid, 1 ruled, 2 dots, 3 blank; curve 0 linear.
    void validate();
    void profile(int index);
    double effectiveGainX() const { return gainX / magnification * (precision ? 0.5 : 1); }
    bool load(const std::filesystem::path &, std::string &diagnostic);
    bool save(const std::filesystem::path &, std::string &diagnostic) const;
};
} // namespace mp
