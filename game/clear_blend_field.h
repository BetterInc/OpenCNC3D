#ifndef OPENCNC3D_CLEAR_BLEND_FIELD_H
#define OPENCNC3D_CLEAR_BLEND_FIELD_H

/* Presentation-only, deterministic continuous ground weights. No simulation RNG,
   camera, shroud, unit or building state enters this field. Four samples per cell
   describe the shapes; they do not replace the high-resolution material images. */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

static unsigned clear_blend_hash(unsigned x)
{
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

static unsigned clear_blend_seed(const char* name)
{
    unsigned h = 2166136261u;
    if (name) for (; *name; ++name) h = (h ^ (unsigned char)*name) * 16777619u;
    return h;
}

static float cb_random(unsigned key, unsigned salt)
{ return (clear_blend_hash(key ^ (salt * 0x9e3779b9u)) & 0xffffffu) / 16777216.0f; }

static float cb_smooth(float lo, float hi, float x)
{
    float t = std::max(0.0f, std::min(1.0f, (x - lo) / (hi - lo)));
    return t * t * (3.0f - 2.0f * t);
}

float cb_noise(float x, float z, unsigned seed);

struct ClearBlendField {
    int w = 0, h = 0, samples = 4;
    unsigned signature = 0;
    int clumps[2] = {0, 0};
    std::vector<unsigned char> rgba; /* R CLEAR2, G CLEAR3, B overlay coverage, A 255 */
};

static unsigned cb_mask_signature(int w, int h, const std::vector<unsigned char>& mask,
                                  unsigned seed)
{
    unsigned hash = clear_blend_hash(seed ^ (unsigned)w ^ ((unsigned)h << 16));
    for (size_t i = 0; i < mask.size(); ++i) hash = (hash ^ mask[i]) * 16777619u;
    return hash;
}

static bool cb_is_clear(int x, int z, int w, int h, const std::vector<unsigned char>& mask)
{ return x >= 0 && z >= 0 && x < w && z < h && mask[(size_t)z * w + x] != 0; }

float cb_edge_distance(float x, float z, int w, int h,
                              const std::vector<unsigned char>& mask);

float cb_landscape(float x, float z, unsigned seed);

ClearBlendField cb_make_field(int w, int h,
                                     const std::vector<unsigned char>& mask, unsigned seed);
void cb_desert_material_weights(ClearBlendField& field,unsigned seed);
#endif
