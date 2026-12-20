// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

struct RECT { long left, top, right, bottom; };
using COLORREF = uint32_t;
constexpr COLORREF RGB(int r, int g, int b) { return r | g << 8 | b << 16; }
constexpr int GetRValue(COLORREF color) { return color & 255; }
constexpr int GetGValue(COLORREF color) { return (color >> 8) & 255; }
constexpr int GetBValue(COLORREF color) { return (color >> 16) & 255; }

inline int MulDiv(int value, int numerator, int denominator) {
    return std::lround(double(value) * numerator / denominator);
}
inline bool IntersectRect(RECT *result, const RECT *a, const RECT *b) {
    *result = {std::max(a->left, b->left), std::max(a->top, b->top),
               std::min(a->right, b->right), std::min(a->bottom, b->bottom)};
    return result->left < result->right && result->top < result->bottom;
}

namespace printer {
constexpr int designWidth = 800, designHeight = 1644;
constexpr int paperDots = 178, paperUnits = 512, bandRows = 8;
struct Frame {
    int w, h;
    RECT rect(int l, int t, int r, int b) const {
        return {MulDiv(l,w,designWidth), MulDiv(t,h,designHeight),
                MulDiv(r,w,designWidth), MulDiv(b,h,designHeight)};
    }
    RECT outlet() const {
        RECT area = rect(151,0,663,742);
        area.right = area.left + MulDiv(w,paperUnits,designWidth);
        return area;
    }
    RECT head(double position) const {
        int x = 151 + int(std::lround(position * (paperUnits - 66)));
        return rect(x,714,x+66,775);
    }
};
}
