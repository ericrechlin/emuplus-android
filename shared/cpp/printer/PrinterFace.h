// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "PrinterGeometry.h"
#include <cstdint>
#include <vector>
extern "C" {
#include "face/face.h"
}

namespace printer {
class Face {
    np_face *body = nullptr, *carriage = nullptr;
    np_face_layout layout{};
    int offset = 0;
    bool power = false, ready = false;
public:
    std::vector<uint32_t> pixels, headPixels;
    ~Face();
    bool load(const char *bodyBytes, size_t bodySize, const char *headBytes, size_t headSize,
              char *error, size_t size);
    bool prepare(Frame frame, bool on, double switchPosition);
};
}
