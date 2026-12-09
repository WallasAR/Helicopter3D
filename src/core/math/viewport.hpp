#pragma once

#include <algorithm>

namespace h3d {

struct ViewportRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    int scale = 1;
};

/// Computes a centered integer-scaled viewport inside (window_w, window_h) for (target_w,
/// target_h). Falls back to aspect-preserving fit when the window is smaller than the target
/// resolution.
inline ViewportRect compute_integer_viewport(int window_w, int window_h, int target_w, int target_h,
                                             int max_scale = 0) {
    if (window_w <= 0 || window_h <= 0 || target_w <= 0 || target_h <= 0) {
        return ViewportRect{};
    }

    const int scale_x = window_w / target_w;
    const int scale_y = window_h / target_h;
    int int_scale = std::min(scale_x, scale_y);
    if (max_scale > 0) {
        int_scale = std::min(int_scale, max_scale);
    }

    if (int_scale >= 1) {
        const int w = target_w * int_scale;
        const int h = target_h * int_scale;
        return ViewportRect{(window_w - w) / 2, (window_h - h) / 2, w, h, int_scale};
    }

    // Window is smaller than target: preserve aspect ratio without clipping.
    const float target_aspect = static_cast<float>(target_w) / static_cast<float>(target_h);
    const float win_aspect = static_cast<float>(window_w) / static_cast<float>(window_h);
    int w = window_w;
    int h = window_h;
    if (win_aspect > target_aspect) {
        w = std::max(1, static_cast<int>(static_cast<float>(window_h) * target_aspect));
    } else {
        h = std::max(1, static_cast<int>(static_cast<float>(window_w) / target_aspect));
    }
    return ViewportRect{(window_w - w) / 2, (window_h - h) / 2, w, h, 0};
}

} // namespace h3d
