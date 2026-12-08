#pragma once

#include "optics.hpp"

#include <cstdint>
#include <iosfwd>
#include <vector>

namespace optics {

using Pixel = std::uint32_t;

class Image {
public:
    Image();
    Pixel* row(int y);
    const Pixel* row(int y) const;
    static constexpr int strideBytes = width * sizeof(Pixel);

private:
    std::vector<Pixel> pixels;
};

struct Views {
    Image clear;
    Image refracted;
};

void fillViews(Views& views, const Scene& scene);
double measuredShift(const Views& views);
void checkModel(std::ostream& output);

}
