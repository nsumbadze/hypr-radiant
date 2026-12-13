#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace hypr_radiant {

// Zero selects the configured scale. Saved percentages are independent of button order.
inline constexpr std::array FONT_PERCENTAGES{0, 75, 100, 125, 150, 175, 200};

inline double fontScaleFor(int percent, double configured) {
    if (percent != 0 && std::ranges::find(FONT_PERCENTAGES, percent) != FONT_PERCENTAGES.end())
        return percent / 100.0;
    return std::isfinite(configured) ? std::clamp(configured, 0.75, 2.0) : 1.0;
}

inline int scaledPointSize(int base, double scale) {
    return std::max(1, static_cast<int>(std::round(base * scale)));
}

} // namespace hypr_radiant
