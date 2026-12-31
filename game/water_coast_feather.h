#ifndef OPENCNC3D_WATER_COAST_FEATHER_H
#define OPENCNC3D_WATER_COAST_FEATHER_H

#include <algorithm>
#include <cstring>
#include <vector>

size_t water_coast_feather_rgb(unsigned char* pixels, int w, int h,
        size_t row, int pixel, const unsigned char* alpha, size_t alphaRow,
        int alphaPixel, const unsigned char* occupied = NULL);

/* An atlas region's actual cell pixels and their location in the logical
   authored template. Row/pixel strides may address an RGB tile or an RGBA
   atlas. Call once with every available icon of ONE template and variant.
   Refresh each destination slot's own gutters after this function returns. */
struct WaterCoastFeatherRegion {
    unsigned char* pixels;
    const unsigned char* alpha;
    size_t row, alphaRow;
    int pixel, alphaPixel, x, y, w, h;
};

size_t water_coast_feather_template(const std::vector<WaterCoastFeatherRegion>& regions,
                                          int w, int h);

#endif
