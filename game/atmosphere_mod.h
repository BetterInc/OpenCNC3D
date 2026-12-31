/* Enhanced moving mist and desert dust. The host supplies theatre and shroud state.
   Twelve samples at half resolution integrate extinction and local in-scattering;
   a depth-aware resolve keeps air in front of the surface that ended the ray.
   Classic and Tier 1 skip the entire pass. No external texture or simulation state. */
#ifndef OPENCNC3D_ATMOSPHERE_MOD_H
#define OPENCNC3D_ATMOSPHERE_MOD_H
#include "atmosphere_glsl.h"

extern GLuint g_airProgram, g_airComposite, g_airVisibility;
extern int g_airTried, g_airVisW, g_airVisH;
/* LIGHT SHAFTS: the same two programs with ATMOSPHERE_SHAFTS_FS compiled in. Separate
   programs rather than a uniform switch, so the shafts dial off runs the very program
   the air ran before they existed. */
extern GLuint g_shaftProgram, g_shaftComposite;
extern int g_shaftTried;
extern FxRT g_airVolume, g_airResult;

GLuint atmosphere_program(const char* head, const char* body, const char* name,
                                 const char* extra = "");

/* ---- LIGHT SHAFTS ----------------------------------------------------------------
   The haze each theater carries in its lower air when shafts are on, before the
   shafts_haze multiple: extinction per cell at the ground, and the height in cells
   over which it thins by e. It has no colour, because it draws no light of its own
   (atmosphere_glsl.h): where the sun reaches it, it leaves the picture as it was, and
   where the sun does not, it takes away the sunlit glow the picture was tuned with.
   So these numbers set only how deep a beam's shadow reads, never the view's colour.

   The densities are low on purpose. At 0.12 a cell in temperate and winter, the
   shadowed haze laid broad dark bands over ground that was itself in full sun, up to
   half its brightness on a sunlit tiberium field with no caster near it, which reads
   as a wrong ground shadow and not as air; it also took one to one and a half levels
   off whole views. So every outdoor theater now carries the desert's thin haze, and
   snow a little more, because bright snow shows the same fraction as more levels and
   the snow maps showed no phantom bands. A beam still shows where there is weather to
   carry it: the mist and the dust lose the sun's share in shadow whatever this haze
   is. Red Alert's interiors have no sun to
   make a beam with and take none. They hold unchanged under linear light, because the
   air is laid over the encoded picture there too (atmosphere_glsl.h). */
struct ShaftHaze { float density, height; };
static int shafts_indoor(void)
{
    /* Red Alert's interior scenes load the RAINT pack; INTERIOR is the engine's own
       name for the same theater. ("INT" alone would also match WINTER.) */
    return !strcmp(g_pack.theater, "RAINT") || strstr(g_pack.theater, "INTERIOR") != 0;
}
ShaftHaze shafts_theater_haze(void);

/* Whether this frame's air takes the shafts programs. Needs the sun's map: with sun
   shadows off there is nothing to cut the air with, so the feature stands down whole
   and the air is the one drawn before. So does a strength of 0, which would leave the
   shafts programs nothing to add but a different march pattern. */
static int shafts_live(void)
{
    return g_fx.shafts_on && g_fx.shafts_strength > 0.0f && g_fx.shadow_on && g_fxShadow.depth &&
           !shafts_indoor();
}

void shafts_uniforms(GLuint prog, const ShaftHaze& haze);

void shafts_unbind(void);

GLuint atmosphere_visibility_update(void);

#endif
