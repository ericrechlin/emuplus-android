// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace printer {
struct PrintPass {
    int rows = 0;       // Includes the blank leader.
    int columns = 0;    // Ink revealed on the last band.
    double head = 0;    // Left stop = 0, right stop = 1.
};
class PrintMotion {
    int row = 8;
    double elapsed = 0;
public:
    PrintPass pass;
    void restore(int completed, int pending);
    bool tick(double milliseconds, int completed, int pending);
};
}
