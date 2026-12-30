#pragma once
#include <algorithm>
#include <cmath>
#include <numbers>

namespace mountains::loading {
// Project horizontal camera rays onto the four walls of a cube. At the
// chosen FOV even a corner ray stays on a wall (no pole textures needed).
template<class Paint>
void projectPanorama(double width, double height, double yaw, Paint paint) {
    constexpr double quarter = std::numbers::pi / 2;
    const double halfX = std::min(1.45, .68 * width / height);
    const double halfY = halfX * height / width;
    const int strips = std::clamp(int(width / 3), 64, 192);
    yaw = std::remainder(yaw, 4 * quarter);
    int face = int(std::floor((yaw - std::atan(halfX)) / quarter + .5));
    double left = 0;
    for (int i = 1; i <= strips; ++i) {
        const double end = width * i / strips;
        while (left < end) {
            double rotation = yaw - face * quarter;
            double limit = quarter * .5 - rotation;
            bool cross = limit < std::atan(halfX * (2 * end / width - 1));
            double right = cross ? std::clamp((1 + std::tan(limit) / halfX) * width / 2, left, end) : end;
            double c = std::cos(rotation), s = std::sin(rotation);
            auto ray = [&](double x) { return halfX * (2 * x / width - 1); };
            auto u = [&](double x) {
                double r = ray(x);
                return std::clamp(.5 + .5 * (s + r * c) / (c - r * s), 0., 1.);
            };
            double span = halfY / (c - ray((left + right) / 2) * s);
            if (right > left)
                paint((face + 4) % 4, float(left), float(right), float(u(left)), float(u(right)), float(span));
            left = right;
            if (cross) ++face;
        }
    }
}
}
