// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "PrinterFace.h"
#include "PrinterMotion.h"
class CGraph;
namespace printer {
RECT paperBounds(Frame f, PrintPass pass, int scroll);
void compose(Frame f, const Face &face, uint32_t *dest, RECT dirty,
             const CGraph &graph, PrintPass pass, int scroll);
}
