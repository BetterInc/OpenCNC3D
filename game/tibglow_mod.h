/* ====================================================================================
 *  tibglow_mod.h -- the tiberium's colour, the light a field gives off, and the glowing
 *                   fog that hangs over it. Enhanced only, all of it OURS.
 *
 *  THREE THINGS, ONE COLOUR.
 *
 *  1  THE COLOUR. Two dials, a hue on the colour wheel and a saturation, repaint the
 *     crystal sheet and the ground-crack tile on the CPU from the copies tib3d_mod.h
 *     keeps of the originals, and upload them again. Only the crystal part of the sheet
 *     moves: the sheet also carries the brown rock of the pods, and a texel takes the
 *     new hue in proportion to how close its own hue is to the crystals' measured one,
 *     so the rock stays rock. The same turn of the wheel is applied to the colour of
 *     the field's light and of its fog, so the four always agree. At the crystals' own
 *     hue and full saturation nothing is repainted at all, which keeps the default
 *     picture byte-identical to the one before these dials existed.
 *
 *  2  THE GLOW FIELD. The light a field gives off used to be point lights, one per 4x4
 *     block of cells, the densest first, competing with explosions for 24 slots. A large
 *     field came out as two or three bright blobs and a small one as nothing. It is now
 *     a texture instead: two texels a cell over the whole 64x64 map, each cell's growth
 *     stage splatted in and blurred, and the light pass reads it under every pixel. So
 *     every crystal contributes, the glow follows the field's real outline, and it
 *     fades out past the edge by a dial measured in cells. The texture holds three
 *     things: the glow spread for lighting (red), the glow spread for the fog (green),
 *     and the height of the ground (blue), which the fog march needs to know how far
 *     above the ground each of its samples is.
 *
 *  3  THE FOG. A short march along the view ray through a layer that sits on the
 *     ground over and around each field: thick near the ground, thinning upward, broken
 *     into wisps by the same tiling noise the cloud shadows use, drifting slowly on the
 *     engine clock. Every sample is lit by the field's own glow, so the fog shines in
 *     the crystals' colour where a field is dense and goes grey where it is thin.
 *
 *  DETERMINISM. The texture is rebuilt only when the field, the shroud over it or a
 *  dial changes, from the engine's own cell data, and the fog's drift and the glow's
 *  breathing run off the engine clock (g_fxTime). The march's per pixel jitter is
 *  hashed from gl_FragCoord. Two --shot runs stay byte-identical.
 *
 *  TIER 1. The colour is fixed-function work (a repainted texture), so the Voodoo 2
 *  keeps it. The glow field and the fog live in the post chain's light pass and are
 *  Tier 2 only; on Win98 a field glows through its own crystals and lights nothing
 *  around it, and there is no fog. Both are written up in docs/tier1-gap.md.
 * ==================================================================================== */
#ifndef OPENCNC3D_TIBGLOW_MOD_H
#define OPENCNC3D_TIBGLOW_MOD_H

/* The engine's map is 64x64 cells; two texels a cell keeps a one-cell field round
   rather than square without making the blur expensive. */
enum { TIBF_CELLS = 64, TIBF_RES = 2, TIBF_SIDE = TIBF_CELLS * TIBF_RES };

/* The colour every consumer starts from before the hue dial turns it: the light's and
   the fog's. Matched to the crystals' own art, which measures a little yellow of pure
   green. */
static const float TIBG_BASE_R = 0.36f, TIBG_BASE_G = 1.00f, TIBG_BASE_B = 0.30f;

/* ---- the colour --------------------------------------------------------------------- */

extern float  g_tibcolNative;      /* the crystals' measured hue, degrees     */
extern float  g_tibcolDoneHue, g_tibcolDoneSat;
extern bool   g_tibcolDoneIdentity; /* the textures hold the original art      */
extern GLuint g_tibcolDoneTex;         /* which upload the done-values describe   */

void tibcol_rgb2hsv(float r, float g, float b, float* h, float* s, float* v);

void tibcol_hsv2rgb(float h, float s, float v, float* r, float* g, float* b);

/* THE DIALS AS THE SHEET SEES THEM. The shipped dials (hue 73.93, saturation 1.16) were
   tuned on the version 1/2 sheet, whose crystals sit at 105 degrees, and turn ANY sheet's
   crystals to 73.9 and richer. On the remastered sheet (a version 3 pack, the rings rule)
   that reads too yellow and loud, so while the dials stand at those shipped values the
   rings pack is drawn at its own: TIB3D_RINGS_HUE and _SAT (tib3d_mod.h), a little
   yellower than the painted crystals, as tuned against game shots. A value moved by hand
   is used as it is, and an old pack never sees the substitution. */
static bool tibcol_dials_shipped(void)
{
    return fabsf(g_fx.tib_hue - 73.92857f) < 0.01f && fabsf(g_fx.tib_sat - 1.16071f) < 0.01f;
}
static float tibcol_hue(void)
{ return (g_tib3dRings && tibcol_dials_shipped()) ? TIB3D_RINGS_HUE : g_fx.tib_hue; }
static float tibcol_sat(void)
{ return (g_tib3dRings && tibcol_dials_shipped()) ? TIB3D_RINGS_SAT : g_fx.tib_sat; }

float tibcol_native(void);

/* How far round the wheel the dial asks the crystals to turn, in degrees. */
static float tibcol_turn(void)
{
    float t = tibcol_hue() - tibcol_native();
    while (t > 180.0f) t -= 360.0f;
    while (t < -180.0f) t += 360.0f;
    return t;
}

/* At the crystals' own hue (within half a degree) and full saturation, nothing moves.
   That tolerance is what lets the default draw the original sheets untouched. */
static bool tibcol_is_identity(void)
{
    return fabsf(tibcol_turn()) < 0.5f && fabsf(tibcol_sat() - 1.0f) < 0.005f;
}

void tibcol_apply_rgb(float r, float g, float b, float* o);

void tibcol_repaint(const unsigned char* src, unsigned char* dst, size_t n, bool band);

void tibcol_update(void);

/* ---- the glow field ----------------------------------------------------------------- */

extern GLuint   g_tibfTex;
extern unsigned g_tibfSig;
extern bool     g_tibfSigOk;
extern int      g_tibfCells;          /* tiberium cells the last build counted       */
extern float    g_tibfHBase, g_tibfHRange;

/* Live when Enhanced's chain is on and either the light or the fog wants the field. */
static bool tibf_wanted(void)
{
    if (!g_fx.enabled || fx_mode_of(&g_fx) != FX_MODE_ENHANCED)
        return false;
    const bool light = g_fx.lights_on && g_fx.light_tiberium && g_fx.tib_light > 0.0f;
    const bool fog = g_fx.tibfog_on && g_fx.tibfog_density > 0.0f;
    return light || fog;
}

void tibf_blur(std::vector<float>& f, float sigma);

void tibf_update(void);

static void tibglow_frame(void)
{
    tibcol_update();
    tibf_update();
}

static void tibglow_light_bind(void)
{
    glActiveTexture(GL_TEXTURE7);
    glBindTexture(GL_TEXTURE_2D, g_tibfTex);
    glActiveTexture(GL_TEXTURE0);
}

static void tibglow_light_unbind(void)
{
    glActiveTexture(GL_TEXTURE7);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
}

#endif /* OPENCNC3D_TIBGLOW_MOD_H */
