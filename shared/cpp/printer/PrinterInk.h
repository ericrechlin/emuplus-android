// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "PrinterGeometry.h"

// The browser already decodes the IR byte stream. Add the printer's blank
// leader when exposing that ink to the native paper compositor.
class CGraph {
public:
    static constexpr int columns = printer::paperDots - 12;
    static constexpr int maxRows = 8192;
    unsigned char ink[columns * maxRows]{};
    int rows = 0;
    static constexpr COLORREF m_rgbTextColor = RGB(0,0,0);
    int Width() const { return columns; }
    bool Ink(int column, int row) const {
        row -= printer::bandRows;
        return row >= 0 && row < rows && ink[row * columns + column];
    }
};
