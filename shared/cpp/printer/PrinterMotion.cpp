// SPDX-License-Identifier: GPL-2.0-or-later
#include "PrinterMotion.h"
#include "PrinterGeometry.h"
#include <algorithm>
#include <cmath>

namespace printer {
constexpr int columns = paperDots-12;
constexpr double sweep = 530, cycle = 660;
void PrintMotion::restore(int completed, int pending) {
    row = std::max(bandRows,completed);
    elapsed = sweep*pending/columns;
    pass = {pending ? row+bandRows : completed, pending ? pending : columns,
            pending/double(columns)};
}
bool PrintMotion::tick(double milliseconds, int completed, int pending) {
    if (!completed || row>completed) restore(completed,pending);
    while (row < completed || pending) {
        // At normal load a line takes 0.66 seconds. A burst can drain at
        // up to eight times that rate without dropping an intermediate band.
        double speed = std::clamp((completed-row)/(4.0*bandRows),1.0,8.0);
        double limit = row<completed ? cycle : sweep*pending/columns;
        double step = std::min(milliseconds*speed,std::max(0.0,limit-elapsed));
        milliseconds -= step/speed;
        elapsed += step;
        double written = std::min(1.0,elapsed/sweep);
        pass = {row+bandRows,int(std::lround(columns*written)),
                elapsed<=sweep ? written : (cycle-elapsed)/(cycle-sweep)};
        if (elapsed<cycle) return elapsed<limit;
        row += bandRows;
        elapsed = 0;
        if (milliseconds<=0) break;
    }
    return row<completed || (pending && elapsed<sweep*pending/columns);
}
}
