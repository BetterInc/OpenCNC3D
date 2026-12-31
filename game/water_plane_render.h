/* The post chain's water normal, independent of the bank's native heightfield.
   Include at the end of water_mod.h after water_link/source/coast helpers. */
#ifndef OPENCNC3D_WATER_PLANE_RENDER_H
#define OPENCNC3D_WATER_PLANE_RENDER_H

extern GLuint g_waterPlaneNormalProgram;
extern bool g_waterPlaneNormalTried;
extern FxRT g_waterOpaqueLand;
static GLuint water_opaque_land_texture(void) { return g_waterOpaqueLand.tex; }

/* A render serial, not the engine tick: two draws of a paused frame still need
   independent ownership. g_drawFrameSerial is declared before this header and
   advances at draw_frame entry; the later foliage serial is not in scope here.
   Store the composed current matrix as well as the captured camera: the normal
   callback uses identity P + g_fxVP MV, unlike the colour pass's P/MV stacks. */
struct WaterOpaqueLandKey {
    unsigned frame, ground, holes, pad, surface, plane, details;
    GLuint sceneFbo, sceneTex, sceneDepth, maskFbo, maskTex;
    GLuint terrainAtlas, sourceAtlas, softAtlas;
    int sceneW, sceneH, maskW, maskH, viewport[4];
    int gridW, gridH, rect[4], margin, clip, cullOn, cullValid;
    int ra, sheetKey, sheetW, sheetH, sheetUW, sheetUH, texset, bilinear;
    int active, water, relief, experimentalRelief, experimentalTextures, unified;
    float base, reliefHeight, cull[4], capturedVP[16], currentVP[16];
    char scene[sizeof g_pack.scen];
};
extern WaterOpaqueLandKey g_waterOpaqueLandKey;
extern bool g_waterOpaqueLandKeyValid;

WaterOpaqueLandKey water_opaque_land_key(void);

static bool water_opaque_land_key_equal(const WaterOpaqueLandKey& a, const WaterOpaqueLandKey& b)
{
    return memcmp(&a, &b, sizeof a) == 0;
}

static bool water_opaque_land_can_reuse(const WaterOpaqueLandKey& key, bool cacheOn)
{
    return cacheOn && key.frame && g_waterOpaqueLandKeyValid && g_waterOpaqueLand.fbo
        && g_waterOpaqueLand.tex && water_opaque_land_key_equal(key, g_waterOpaqueLandKey);
}

void water_opaque_land_dump(void);

GLuint water_plane_normal_program(void);

void water_plane_draw_normals(void);

#endif
