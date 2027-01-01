#ifndef OPENCNC3D_CLEAR_BLEND_H
#define OPENCNC3D_CLEAR_BLEND_H

#include "clear_blend_field.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <map>

#ifndef GL_CURRENT_PROGRAM
#define GL_CURRENT_PROGRAM 0x8B8D
#endif
#ifndef GL_MAX_TEXTURE_IMAGE_UNITS
#define GL_MAX_TEXTURE_IMAGE_UNITS 0x8872
#endif
#ifndef GL_TEXTURE_MAX_LEVEL
#define GL_TEXTURE_MAX_LEVEL 0x813D
#endif

/* Enhanced biome clear ground. It layers three independent material families
   over original clear cells and explicitly outlined feature ground. The normal terrain cache, map data, collision, ground
   normals and depth remain authoritative; the same draw also runs in reflections.

   The installed clearblend_<THEATER>.pack is selected by default. OPENCNC3D_CLEARBLEND
   overrides its path; off/none explicitly disable it. Missing/invalid packs or unavailable
   shaders leave the existing renderer unchanged. The file is:
   8 bytes "C3DCLR\0\0", LE u32 version, cell, width (4 or 8 cells), count, seed.
   v1: count=3; v2: count=15; v3: three extra LE u32 family counts followed by
   their family-major RGB fields. Original family albedos and selected additional layouts
   retain their exact pixels; randomized source-preserving patches break up their repeats.
   Every field is width*width RGB8. No alpha or mask
   is inferred from colour. Coverage comes solely from original map topology. */

struct ClearBlendCell {
    int x, z;
    int grassMask;                    /* zero is full clear ground */
    float groundEdges[4];              /* W/E/N/S neighbouring ground-mask slot + 1; zero disables */
    float height[4], light[4];           /* NW NE SE SW */
    unsigned char tint[4][3];
};

struct ClearBlendState {
    bool tried = false, ok = false, fieldFailed = false;
    std::string theater;
    GLuint material[3] = {0, 0, 0}, weights = 0, program = 0;
    unsigned seed = 0, fieldSignature = 0;
    int cell = 144, width = 0, gridW = 0, gridH = 0;
    int variants = 1, layouts[3] = {1,1,1};
    float saturation = 0.70f;
    float means[3][4] = {{0,0,0,0},{0,0,0,0},{0,0,0,0}};
    int columns = 1, rows = 1, pitch = 0, atlasW = 0, atlasH = 0;
    /* Immutable positions are kept by map cell, independently of the visible list.
       Only first use or an actually changed pad/corner height rewrites a cell. */
    std::vector<float> geometry, colours, heights, maskUV, groundEdges;
    std::vector<unsigned char> known, control;
    GLuint gpu[4]={};
    size_t gpuSize[4]={},gpuLo[4]={},gpuHi[4]={};
    bool gpuFailed=false;
};
extern ClearBlendState g_clearBlend;
#include "clear_blend_gpu.h"
void terrain_surface_clear_draw(const std::vector<ClearBlendCell>& cells);

const char* clear_blend_path(void);
static bool clear_blend_requested(void) { return clear_blend_path()!=NULL; }
/* Cells wholly under the shroud are left out (draw_clear_blend_td); 0 draws them, to compare. */
static bool clear_blend_skip_dark(void)
{
    static const bool on = [](){ const char* e = getenv("OPENCNC3D_GROUND_SKIP_DARK"); return !(e && *e == '0'); }();
    return on;
}
/* Set while the frame hook builds the clear ground's field ahead of a switch to Enhanced
   (gmw_prewarm): the draws below then stop once the field is made, outside any frame. */
extern bool g_clearBlendPrepareOnly;

void clear_blend_free(void);

static unsigned cb_u32(const unsigned char* p)
{ return (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24); }

#include "terrain_grass_mask.h"

bool cb_upload_family(const unsigned char* source, int width, int variants,
                              int columns, int rows);

GLuint cb_program(void);

bool cb_load(void);

bool clear_blend_prepare(int width, int height,
                                const std::vector<unsigned char>& eligible, unsigned mapSeed,
                                float saturation = 0.70f);

/* Grass roots use the same map-wide material and saturation as the surface,
   rather than inheriting the old two-cell colour cycle from the unchanged atlas. */
static unsigned clear_blend_colour_signature(void)
{ return g_clearBlend.ok && g_clearBlend.weights
       ? clear_blend_hash(g_clearBlend.fieldSignature ^ (unsigned)std::floor(g_clearBlend.saturation*1000+0.5f)) : 0; }
bool clear_blend_grass_colour(int x,int z,unsigned char* colour);

void clear_blend_draw(const std::vector<ClearBlendCell>& cells, bool tinted);
#endif
