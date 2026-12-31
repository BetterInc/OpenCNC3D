/* ====================================================================================
 *  rain_mod.h -- RAIN UNDER ENHANCED: streaks in the air, wet ground and hulls, drops
 *                on the water.
 *
 *  TIER 2 ONLY, AND OURS. The cartridge has no weather of any kind; nothing here is
 *  decoded from the ROM. It is registered with the known gaps as an authored addition,
 *  the same standing as the sun, the clouds and the sea's surface. CLASSIC, Win98 and
 *  any frame the post chain cannot run draw exactly what they drew before this file
 *  existed: every entry point below returns at once, or sets every rain uniform to
 *  zero, unless the chain is live and the rain switch is on.
 *
 *  THREE THINGS, IN THREE PLACES, ONE SWITCH:
 *
 *   1. THE STREAKS (this file, rain_streaks_draw). A fixed lattice of thin quads,
 *      each one drop's motion blur, drawn once per frame with a vertex shader that
 *      places every quad from the engine clock alone. The CPU uploads nothing per
 *      frame: the vertex array is built once and holds only SEEDS; the shader turns a
 *      seed and the time into a world position. A streak lives on a periodic lattice
 *      and the shader picks the copy nearest the camera's view, so panning the camera
 *      does not drag the rain with it: a drop is where it is in the world, and the
 *      lattice only re-tiles a whole period away, outside the view. Density on screen
 *      is constant at every zoom because the period follows the visible rectangle.
 *      Depth-tested against the world, depth writes OFF: a hill hides the rain behind
 *      it and the shroud blanket, drawn later, covers rain over ground nobody has seen.
 *      Drawn INSIDE the world pass, so the light pass shades a streak's pixels as the
 *      ground behind them (a streak in a cast shadow is darker): accepted, because the
 *      paint is thin and the alternative is a second depth-attached target.
 *
 *   2. THE WET LOOK (fx_post.h, the light pass; the uniforms are set here). Every
 *      surface the chain shades gets darker and richer, a Fresnel sheen of the sky, and
 *      a sun glint off a normal bent by drop-impact rings wherever it faces up. Flat
 *      ground gathers puddles that mirror the sky. Distance haze and an overcast tint
 *      finish it. The light pass already reconstructs a position and a normal for every
 *      pixel, which is why this costs no new pass and no new draw call. The sea is
 *      masked out of it through its own shore field (bound on unit 5 here): the
 *      surface below draws its own rain, and the post chain would otherwise wet the
 *      seabed it sees under the water a second time.
 *
 *   3. THE WATER (water_mod.h; the uniforms are set here). Drops land in the wave
 *      field as random presses each step, so the sea rings the way it rings for a
 *      hull, and the surface shader adds the same impact ripple the ground has and
 *      mirrors the overcast instead of a clear sky.
 *
 *  DETERMINISM. The only clock is g_fxTime (engine ticks), FOLDED to each consumer's
 *  own period before it is handed over (rain_time_streaks, rain_time_ripple), so a
 *  long session cannot coarsen a phase; the only random numbers are a fixed LCG at
 *  boot and hashes of cell coordinates and step counters in the shaders. Two --shot
 *  runs of one script are one picture.
 *
 *  EVERY NUMBER IS A DIAL in fx_state.h ("3d  RAIN  (ours)"). rain_fx 0 draws nothing
 *  and sets every rain uniform to zero, which is the gate's trap.
 * ==================================================================================== */
#ifndef OPENCNC3D_RAIN_MOD_H
#define OPENCNC3D_RAIN_MOD_H

#include "rain_glsl.h"

/* The lattice. 6000 quads is 24000 vertices in one client array, drawn in one call;
   the dial scales how many of them are drawn, never the array. */
#define RAIN_MAX_STREAKS 6000

extern GLuint g_rainProg;
extern int    g_rainProgTried;
extern std::vector<float> g_rainVerts;    /* 4 floats a vertex: three seeds and one more */
extern std::vector<float> g_rainCorners;  /* 2 floats a vertex: across (-1..1), along (0..1) */
extern int    g_rainLogged;          /* last state written to stderr, so it is once */

/* ---- is the rain on at all ------------------------------------------------------- */

static int rain_live(void)
{
    /* the chain must be running this frame: no chain, no rain, whatever the dial says */
    return g_fx.enabled && g_fx.rain_fx && g_fxActive && fx_gl_ready && g_fx.rain_amount > 0.0f;
}

/* The wetness the surfaces see, 0..1. Amount is the master; wet is how much of it
   reaches the ground. Kept as one function so every consumer agrees. */
static float rain_wetness(void)
{
    if (!rain_live()) return 0.0f;
    float w = g_fx.rain_amount * g_fx.rain_wet;
    return w < 0.0f ? 0.0f : (w > 1.0f ? 1.0f : w);
}

/* How overcast the world is, 0..1: the sea's reflection and the light pass both ask. */
static float rain_overcast(void)
{
    if (!rain_live()) return 0.0f;
    float o = g_fx.rain_overcast * g_fx.rain_amount;
    return o < 0.0f ? 0.0f : (o > 1.0f ? 1.0f : o);
}

/* ---- the clocks, folded ---------------------------------------------------------------
   Each consumer gets the engine clock folded to ITS period, so every phase built from
   it is exactly the phase an unfolded clock would give and never coarsens. The streaks
   fall at one of four speeds (0.8, 1.0, 1.2, 1.4 times the dial), so over 5H/speed
   seconds each completes 4, 5, 6 or 7 whole falls; the rings' period is in
   rain_glsl.h. fmodf of a negative clock (before the first engine dump) is negative
   and the shaders' fract() is happy with that. */
static float rain_time_streaks(void)
{
    const float h = g_fx.rain_height > 0.5f ? g_fx.rain_height : 0.5f;
    const float v = g_fx.rain_speed > 0.1f ? g_fx.rain_speed : 0.1f;
    return fmodf(g_fxTime, 5.0f * h / v);
}
static float rain_time_ripple(void)
{
    const float r = g_fx.rain_ripple_rate > 0.05f ? g_fx.rain_ripple_rate : 0.05f;
    return fmodf(g_fxTime, 4.0f / r);
}

/* ---- the streaks ----------------------------------------------------------------- */

extern const char* RAIN_VS;

/* Soft across, brightest at the drop and fading down the tail. */
extern const char* RAIN_FS;

GLuint rain_link(const char* vs_src, const char* fs_src, const char* label);

void rain_boot(void);

void rain_streaks_draw(void);

/* ---- the splashes ---------------------------------------------------------------- *
 *
 *  A CROWN WHERE A DROP LANDS IN STANDING WATER, and nowhere else. Rain on dry ground
 *  throws a ring and no crown; rain into a puddle throws both. So a crown is placed only
 *  where the light pass would shade a puddle, which is why the rule for where a puddle
 *  IS lives in rain_glsl.h and is asked by both: if the two ever disagreed, crowns would
 *  stand on dry sand and no pixel count could tell, because a crown in the wrong place
 *  is exactly as many pixels as a crown in the right one. That is what G225 measures.
 *
 *  THE PLACING IS ON THE CPU AND THE CULLING IS ON THE GPU, which is the opposite way
 *  round from the streaks and there is a reason. A streak hangs in the air, so the whole
 *  lattice can live in the vertex shader off a flat y = 0 plane and be depth tested
 *  against whatever it passes in front of. A crown stands ON THE GROUND, so it needs the
 *  terrain's height at its own point, and that is a heightfield lookup no vertex shader
 *  has. The CPU therefore walks a world lattice, asks terrain_y for the height and the
 *  terrain's own corner normals for the slope, and hands up a few hundred points; the
 *  shader then asks the shared puddle rule at each and collapses the quad where there is
 *  no water. The expensive question is answered once a site, the cheap one costs two
 *  vertex fetches.
 *
 *  A SITE IS WORLD LOCKED, by the same nearest-copy round the streaks use, because a
 *  puddle is world locked: a crown that slid with the camera would be standing where
 *  there is no water a moment later.
 *
 *  DETERMINISM. The seeds are a hash of the site index and nothing else, so site 400 is
 *  in the same place whatever was drawn before it, and the clock is folded to exactly
 *  one splash period before it is handed over. Two --shot runs are one picture.
 *
 *  VERTEX TEXTURE FETCH is required and is asked for once. A GL that reports no vertex
 *  texture units draws no splashes and says so. Tier 2 only, like the rest of the rain. */

#define RAIN_MAX_SPLASH 1500

extern GLuint g_rainSplashProg;
extern int    g_rainSplashTried;
extern int    g_rainSplashVTex;      /* vertex texture units, asked once          */
extern std::vector<float> g_rainSplashV;  /* 4 floats a vertex: world xyz and a seed   */
extern std::vector<float> g_rainSplashC;  /* 2 floats a vertex: the corner, built once */

/* The crown's own clock. One rate for every site, so the period is exactly one splash
   and each site's own phase offset folds with it. */
static float rain_time_splash(void)
{
    const float r = g_fx.rain_splash_rate > 0.05f ? g_fx.rain_splash_rate : 0.05f;
    return fmodf(g_fxTime, 1.0f / r);
}

/* A hash of the site index, not a running generator: the sites must not depend on the
   order they were asked for, and every build must place them identically. */
static float rain_splash_hash(unsigned i, unsigned k)
{
    unsigned h = i * 0x9E3779B1u + k * 0x85EBCA77u;
    h ^= h >> 15; h *= 0x2C1B3C6Du;
    h ^= h >> 12; h *= 0x297A2D39u;
    h ^= h >> 15;
    return (float)(h >> 8) * (1.0f / 16777216.0f);
}

extern const char* SPLASH_VS_BODY;

extern const char* SPLASH_FS;

void rain_splash_boot(void);

void rain_splash_draw(void);

/* THE SEA'S OWN MASK for the light pass, on unit 12, which nothing else in that pass
   uses: 0 colour, 1 depth, 2 shadow, 3 cloud, 4 ground normal, 5 the sky bake, 6 the
   soldiers' shadow, 7 the tiberium field, 8 the terrain shadow, 9 to 11 the terrain
   visibility, water and cliff masks. The shore field's alpha is 1 over water, and the
   light pass zeroes the wet term where it reads 1. The field only exists once the
   Enhanced sea has built it for this map; with no field the pass is told so and the
   sea, if any, is wetted like ground, which is the pre-existing gap and not a new one.

   IT MUST NOT SHARE A UNIT. This mask once sat on unit 5 and the sky bake was later
   given the same unit, bound after this call, so on every map with a sea the wet term
   read the bake (or an empty unit, whose alpha is also 1) as water everywhere: the
   darkening, the glint, the sheen, the relief and the puddles all vanished from the
   ground with no error anywhere. The rain's per-term gate is what saw it. No glEnable
   here: the unit is read by a shader, and fixed-function enables stop at fewer units
   than this on some drivers. */
#define RAIN_WATER_UNIT 12
static void rain_light_unbind(void)
{
    glActiveTexture(GL_TEXTURE0 + RAIN_WATER_UNIT); glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
}

#endif /* OPENCNC3D_RAIN_MOD_H */
