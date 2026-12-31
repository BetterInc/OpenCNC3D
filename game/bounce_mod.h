/* ====================================================================================
 *  bounce_mod.h -- the light the ground throws back up. Enhanced only, all of it OURS.
 *
 *  WHAT IT CHANGES. Every lit surface's ambient has an upper half, the sky, and a lower
 *  half, the ground. The lower half used to be one fixed grey: a fifth of the sky for
 *  the relit models and buildings, a fixed olive for the foliage, a fixed warm grey for
 *  the 3D soldiers. The same over white snow, orange sand and dark grass. With this on,
 *  the lower half is the light the ground under the surface actually reflects: its own
 *  colour times the sun and sky falling on it. A tank on sand gets a warm orange belly,
 *  a building on snow is lit from below, the eaves over grass go faintly green.
 *
 *  THE MAP. One texture over the whole map, two texels a cell, holding the ground's
 *  albedo softened over the spread dial (three quarters of a cell): the light a hull
 *  sees comes from the ground around it, not from the single cell under its centre, and
 *  the light pass reads it a cell out in front of each face. It is built on the
 *  CPU from data the renderer already has: each cell's mean colour off the terrain sheet
 *  that is actually drawn, taken at load for the radar (PackCell::avg, and Red Alert's
 *  own sheet through ra3d_radar_cell). The ground's colour grade (brightness, contrast,
 *  saturation and the biome balance the light pass applies to terrain pixels) is applied
 *  here too, so the bounce agrees with the ground on screen. The blur is done on LINEAR
 *  light, decoded from sRGB, which is where averaging light belongs; the result is
 *  stored sRGB-encoded again, which keeps eight bits enough for dark grass.
 *
 *  WHAT READS IT.
 *    the light pass (fx_post.h, BOUNCE_GLSL): relit models, remastered buildings and
 *      vehicles, remastered trees, untextured faces. Per pixel, under the pixel's own
 *      world position, with the cloud over it taken as the cloud over the ground. It
 *      is a second build of the pass with the bounce compiled in, so with the switch
 *      off the pass runs exactly the code it ran before (bounce_light_select).
 *    the foliage (TREE_FS in cnc_eyes.cpp): per pixel, the same texture.
 *    the 3D soldiers and authored models (model3d_mod.h): once per draw, on the CPU,
 *      from the copy of the map this file keeps.
 *  The terrain's own lighting is not reached: a slope already lights by its own normal
 *  and its own sky, and a valley lit by itself would only lift contrast that was tuned.
 *  (The bloom still spreads a brighter wall's glow a level or two onto the ground
 *  beside it.)
 *
 *  THE UNITS. What the ground throws up is its colour times the light falling on it:
 *  sun on level ground plus sky on level ground, over the sky part alone. That product
 *  is divided by the same product for a reference ground, BOUNCE_REF, which is Tiberian
 *  Dawn's temperate grass under its own daylight, the ground every fixed fill below was
 *  tuned over. So T, the ground's light over the reference's, is about 1 on grass, 3
 *  to 4 on snow and on sand (and orange there), and well under 1 on water. What the
 *  ground adds is then the SAME light for every reader, against its own sky:
 *
 *      lower = old + strength x 0.2 x grey(sky) x (T - 1)
 *
 *  0.2 being the relit models' old ground, a fifth of their sky. So over grass every
 *  reader keeps the lower half it was tuned with (only its hue leans green), and over
 *  sand or snow each gains the same light, whatever fill it was given by eye before:
 *  the foliage's old ground is half its sky, and scaling that by T rather than adding
 *  to it turned a desert bush orange.
 *
 *  LINEAR LIGHT. Today's light pass multiplies gamma-encoded colour by its light, and
 *  the ground on screen is its sRGB colour times its light. T is taken the same way, off
 *  the sRGB albedo, so the bounce is in the same convention as everything beside it,
 *  and in it a ratio reads stronger than the same ratio of linear light. THE STRENGTH
 *  DEFAULT, 0.75, is set by linear light: a shaded wall sees half sky and half ground,
 *  so on linear light its irradiance is 0.5 + 0.5 x albedo x daylight, in units of the
 *  level sky. Over the maps' own decoded ground that wall comes out about 1.75 times
 *  as bright over snow and 1.67 times over sand as over grass, which on screen (the
 *  2.2 power) is 29% and 26% brighter. The rule above gives a wall (half its lower
 *  half, against 0.6 of the sky) those same lifts at a strength of 0.74 on snow and
 *  0.72 on sand. 1 is a third more than that.
 *  WITH linear_on the light pass lights radiance and builds its bounce separately
 *  (BOUNCE_LINEAR in fx_post.h): the map is decoded on read, the ground's light is its
 *  decoded albedo times its daylight converted as the pass converts the ground's own
 *  light, the reference is BOUNCE_REF_LIN_ALBEDO under the same conversion, and the sum
 *  is radiance added to the surface's light, not a ratio of gamma colour. The same dial
 *  at the same 0.75 then gives about the gamma build's lift: measured over the shot
 *  set, a little more on the deepest shade over snow, less on sunlit faces, where in
 *  radiance a small addition to a bright face barely shows. The foliage and the 3D
 *  soldiers light in their own shaders before the light pass and write display colour
 *  in both modes, so their share of the bounce is the same with linear light on or off.
 *
 *  REBUILT when the cells' colours, the map's size or a dial that colours the ground
 *  changes, found by hashing those each frame (a few thousand bytes). Not on time:
 *  two runs of one script build the same map on the same frames.
 *
 *  KNOWN GAPS. The concrete under buildings (pads and bibs), tiberium, scorch marks and
 *  water's own reflection are not in the cell colours, so they do not tint the bounce.
 *  The ground's light ignores the shadows of the objects standing on it.
 * ==================================================================================== */
#ifndef OPENCNC3D_BOUNCE_MOD_H
#define OPENCNC3D_BOUNCE_MOD_H

bool write_png(const char* path, int w, int h, const unsigned char* rgb);

/* Two texels a cell, so a one-cell patch of road blurs round rather than square; a map
   wider than 128 cells drops to one. */
enum { BOUNCE_RES = 2, BOUNCE_MAX_SIDE = 256 };
/* The grey the lower hemisphere held before, relative to the sky above it: the relight's
   0.6 + 0.4 n.y is a sky of 1 and a ground of 0.2. */
static const float BOUNCE_OLD_GREY = 0.2f;
/* THE REFERENCE GROUND: Tiberian Dawn's temperate grass, its graded sRGB luminance
   (0.20, measured over the base mission's whole map) times its daylight ratio (about 2:
   the sun at 31 degrees and 0.96 over a level-ground sky of 0.55, plus the second sun). */
static const float BOUNCE_REF = 0.40f;
/* THE SAME GROUND WITH LINEAR LIGHT ON: the luminance of its decoded albedo, measured
   over the same map as the mean of each cell's decoded colour, and the daylight ratio
   inside BOUNCE_REF. The light pass's linear build measures a ground against their
   product with the ratio raised to linear_light_k, as it raises the ground's own light
   (BOUNCE_GLSL in fx_post.h). */
static const float BOUNCE_REF_LIN_ALBEDO = 0.0363f;
static const float BOUNCE_REF_DAYLIGHT = 2.0f;

extern GLuint   g_bounceTex;
extern unsigned g_bounceSig;
extern bool     g_bounceSigOk;
extern int      g_bounceCellsW, g_bounceCellsH;   /* cells the map spans   */
extern int      g_bounceW, g_bounceH, g_bounceRes;
extern std::vector<float> g_bounceAlb;   /* sRGB albedo per texel, the CPU's copy */

static bool bounce_wanted(void)
{
    return g_fx.enabled && !g_fx.dos_classic && fx_mode_of(&g_fx) == FX_MODE_ENHANCED
        && g_fx.bounce_on && fx_unified_lighting();
}

/* The mission is over: the map's texture goes back with the chain's own targets, and the
   next mission builds its own (the signature test is what decides that). */
static void bounce_shutdown(void)
{
    if (g_bounceTex) glDeleteTextures(1, &g_bounceTex);
    g_bounceTex = 0;
    g_bounceSigOk = false;
}

/* The map is there and the switch is on: what every reader asks first. */
static bool bounce_live(void)
{
    return bounce_wanted() && g_bounceTex && !g_bounceAlb.empty();
}

static float bounce_srgb_to_linear(float c)
{
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}
static float bounce_linear_to_srgb(float c)
{
    if (c <= 0.0f) return 0.0f;
    if (c >= 1.0f) return 1.0f;
    return c <= 0.0031308f ? c * 12.92f : 1.055f * powf(c, 1.0f / 2.4f) - 0.055f;
}

void bounce_ground_light(float* sunR, float* sun2R);

void bounce_blur(std::vector<float>& f, int w, int h, float sigma);

void bounce_frame(void);

void bounce_albedo_at(float wx, float wz, float out[3]);

/* ---- the light pass's side, forward-declared in fx_post.h --------------------------
   The pass has a build with BOUNCE_LIGHT defined, for the gamma pass, and one with
   BOUNCE_LINEAR as well, for linear light (fx_post.h says why builds and not a branch),
   each with and without GTAO: fx_light_variant makes and keeps them, each the first time
   it is wanted (a mission's first frame; a player who never turns the bounce on never
   pays for any). g_fxPLight is pointed at the one this frame draws with, just before the
   pass uses it and after g_fxLinLive is settled for the frame; with the bounce off it
   stays the build the pass already chose, so the pass runs exactly the code it ran
   before. */
static void bounce_light_select(int gtao)
{
    if (!g_fxPLight || !bounce_live()) return;
    const GLuint p = fx_light_variant(gtao, g_fxLinLive ? 2 : 1);
    if (p) g_fxPLight = p;
}

/* The pass is drawing with the bounce compiled in, in any build. */
static bool bounce_light_active(void)
{
    return fx_light_variant_bounce(g_fxPLight) != 0;
}

static void bounce_light_bind(void)
{
    if (!bounce_light_active()) return;
    glActiveTexture(GL_TEXTURE0 + 11);
    glBindTexture(GL_TEXTURE_2D, g_bounceTex);
    glActiveTexture(GL_TEXTURE0);
}

static void bounce_light_unbind(void)
{
    if (!bounce_light_active()) return;
    glActiveTexture(GL_TEXTURE0 + 11);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
}

/* The daylight ratio of level ground with no cloud mask to hand: the deck's mean cover
   takes its share off the sun, so a cloudy map bounces a little less everywhere. */
static float bounce_mean_ratio(void)
{
    float sunR, sun2R;
    bounce_ground_light(&sunR, &sun2R);
    const float cloud = g_fx.cloud_on ? fx_clampf(g_fx.cloud_cover, 0.0f, 1.0f) * g_fx.cloud_strength : 0.0f;
    return 1.0f + sunR * (1.0f - cloud) + sun2R;
}

static float bounce_grey(const float c[3])
{
    return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
}

#endif /* OPENCNC3D_BOUNCE_MOD_H */
