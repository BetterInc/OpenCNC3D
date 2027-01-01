/* ====================================================================================
 *  fx_post.h -- the Tier 2 post chain: sun shadows, occlusion, dynamic light, bloom,
 *               grade, the VI gamma, supersampling and the CRT.
 *
 *  TIER 2 ONLY. See the header of fx_gl.h and the row this feature owns in
 *  docs/tier1-gap.md. On Win98 none of this runs and the picture is the shipped one.
 *
 *  ---------------------------------------------------------------------------------
 *  THE SHAPE OF IT, because the order is the whole design.
 *
 *      draw_frame()
 *        fx_world_begin()      bind sceneRT (ss x the window), viewport scaled
 *        ... every existing world pass, UNCHANGED ...
 *        fx_world_end()        the chain runs, result lands in a NATIVE-sized target
 *        ... sidebar, radar, band select, cursor: native pixels, untouched ...
 *        fx_present()          blit to the real framebuffer, CRT if asked
 *
 *  Two things fall out of that and both are deliberate:
 *
 *  1. NOT ONE WORLD DRAW CALL CHANGES. The chain reads the finished colour and depth
 *     buffers. That is why a feature this size can be added to a renderer measured
 *     this carefully: every existing gate draws the identical geometry in the
 *     identical order, and with the chain off it draws it to the identical place.
 *
 *  2. THE SIDEBAR IS NEVER POST-PROCESSED. It is 1995 pixel art at 1:1 and blooming
 *     or occluding it would be vandalism. The ONE exception is the CRT, which covers
 *     the sidebar when crt_hud is set, because a real tube does not stop at the edge
 *     of the tactical view. That is a switch, not an assumption.
 *
 *  ---------------------------------------------------------------------------------
 *  WHAT IS OURS HERE, stated plainly because this project's rule is that invention
 *  gets named rather than smuggled:
 *
 *  EVERYTHING except the VI gamma. The sun does not exist in the cartridge -- no N64
 *  model carries dynamic shadow geometry, the console's own shadows are the baked
 *  quads this renderer already draws -- so a shadow map is an addition, and when it is
 *  on the cartridge's four shadow mechanisms are switched OFF rather than drawn twice.
 *  Occlusion, dynamic light, bloom, the grade and the CRT are likewise ours.
 *
 *  The VI gamma is not ours: VI_CTRL = 0x0000320E sets GAMMA_ON in all four of the
 *  cartridge's mode structs and nothing clears it. Applying it is closing a gap this
 *  project has had recorded against itself since wave 4.
 *
 *  DETERMINISM. Every pass is a pure function of the CURRENT frame: no temporal
 *  accumulation, no history buffer, and no clock the chain reads for itself. The
 *  visibility kernels have fixed orientations and reconstruct depth at texel centres.
 *  The cloud deck DOES move, and it is the one thing here that
 *  advances with time: it is driven by g_fxTime, which the host sets from the engine
 *  tick and not from the wall or from a frame count, so the same scenario at the same
 *  tick is the same picture. Two --shot runs stay byte identical with the chain on,
 *  and gate G36c proves it -- five runs, one digest.
 *
 *  (That reference used to read G32, which is the move-order marker and has nothing to
 *  do with this file. Corrected rather than left standing: a cross-reference to the
 *  wrong gate is worse than none, because it invites someone to trust a green G32.)
 * ==================================================================================== */
#ifndef OPENCNC3D_FX_POST_H
#define OPENCNC3D_FX_POST_H

#include "fx_gl.h"
#include "fx_state.h"
#include "fx_cloud.h"
#include "rain_glsl.h"   /* the drop-impact ripple, shared with the water surface */
#include "pbr_glsl.h"    /* the buildings' and vehicles' material model            */
#include "ground_material_glsl.h" /* snow, wet shore, sand and grass in the light pass */

/* ---- What the host hands us ------------------------------------------------------ */

#define FX_MAX_LIGHTS 24

struct FxLight {
    float x, y, z;      /* world cells, y is up   */
    float radius;       /* cells                  */
    float r, g, b;      /* colour, 0..1           */
    float power;        /* intensity multiplier   */
    int   blast;        /* an explosion, which may cast a shadow (glint_glsl.h) */
    float lift;         /* cells from y up to the heart of its flame, where its       */
                        /* highlight and shadow come from (glint_glsl.h)              */
    float flame;        /* radius of its flame, cells; 0 puts no highlight (glint_glsl.h) */
};

extern FxLight g_fxLight[FX_MAX_LIGHTS];
extern int     g_fxNLight;

/* THE VEHICLES' LAMPS (evhc_mod.h): spot lights, apart from the 24 point lights above,
   with slots of their own. Each is a cone: full strength inside its inner half angle,
   nothing past its outer one (a smoothstep between the two cosines), fading to nothing
   at its range as (1 - (d / range)^2)^2, and taking a wrapped Lambert, (N.L + 0.5) / 1.5;
   what a surface receives is ADDED as that surface's own colour times the light, as the
   remaster lab draws it, so a headlight on dark ground lights it and does not paint it.
   The colour carries the lamp's strength, the lab's gain and its fade in and out. A lamp
   that may cast shadows (a headlight) is stopped by whatever stands between it and the
   surface, found by a short march through the depth buffer toward the lamp. */
#define FX_MAX_SPOTS 48
struct FxSpot {
    float x, y, z, range;        /* world cells */
    float dx, dy, dz;            /* the way it points, unit */
    float cosOuter, cosInner;    /* of the half angles */
    float r, g, b;               /* linear colour times strength */
    int   shadows;
};
extern FxSpot g_fxSpot[FX_MAX_SPOTS];
extern int    g_fxNSpot;
extern float  g_fxSpotSteps;     /* the shadow march's steps, 0 for none */

#include "glint_glsl.h"   /* flash glints and blast shadows: the point lights' highlight and shadow */

/* The shadow-caster callback. cnc_eyes.cpp sets this to a function that re-draws the
   opaque and cutout world from whatever matrices are current. It is called ONCE per
   frame, into a depth-only target, with colour writes already off. */
typedef void (*FxCasterFn)(void);
extern FxCasterFn g_fxCasters;
/* The host's ground-normal draw (fx_draw_terrain_normals), rendered by fx_world_end
   into g_fxGNorm and read by the light pass for ground pixels. */
extern FxCasterFn g_fxGroundNormals;
extern FxRT g_fxGNorm;
/* THE BAKE TARGET: what the CARTRIDGE'S OWN LIGHTING did to each mesh pixel.
   The world pass writes texture times a per-vertex colour, and that colour is the
   Nintendo 64's baked shade. This target holds the shade alone, from a second draw of
   the same meshes with the textures unbound, which is the one piece of information
   needed to undo the console's lighting and put a real one in its place:

       forward colour = albedo x bakedShade      so      albedo = colour / bakedShade

   Alpha is the class and is 1 exactly where a mesh wrote. Everything else in the frame
   -- terrain, sprites, water, every decal and every effect -- leaves it at zero and is
   passed through untouched, which is what keeps this from erasing the things drawn on
   top of the world. */
extern FxRT g_fxBake;
extern FxCasterFn g_fxMeshBake;
/* THE SPECULAR TARGET: per pixel of a remastered vehicle that carries a specular map, how
   strongly it reflects (red) and how tight its highlight is (green), alpha 1 where one
   drew (evhc_draw_spec, evhc_mod.h). Drawn against the scene's depth like the two above,
   only when g_fxSpecWant says a vehicle with a map is loaded, so a frame without one
   allocates nothing and lights as it did. Tier 2 only. */
extern FxRT g_fxSpec;
extern FxCasterFn g_fxSpecDraw;
extern bool (*g_fxSpecWant)(void);
extern float g_fxSunR;           /* the sun box's half-width, in cells */
/* THE SUN BOX AS NUMBERS, not just as a matrix. fx_sun_matrix already builds an eye, an
   orthonormal basis and a near/far pair on its way to the matrix; keeping them means the
   HOST can ask whether a given caster is inside the box before it submits one, which is
   the only cull a shadow pass may use. The camera's own frustum is the wrong question
   here: a wood standing behind the player still casts into the frame in front of them. */
extern float g_fxSunEye[3];
extern float g_fxSunS[3];
extern float g_fxSunU[3];
extern float g_fxSunNear, g_fxSunFar;

/* WHICH PASS IS ASKING FOR THE CASTERS. g_fxCasters is called from two places with two
   entirely different matrices loaded -- the sun's orthographic box, and the camera's own
   projection with the modelview mirrored about the sea -- and until the host is told
   which, it cannot cull either one. Set immediately before the call and left alone
   otherwise; the sun is the default because it is the one that existed first. */
#define FXCAST_SUN     0
#define FXCAST_REFLECT 1
extern int   g_fxCasterPass;
extern float g_fxCasterPlaneY;    /* the sea's plane, for FXCAST_REFLECT */

/* The ground rectangle the camera can currently see, in cells, set by the host from
   its own view_ground_bounds. The sun's box is fitted to this, which is what keeps the
   shadow texels dense no matter how far the player has zoomed out. */
extern float g_fxViewX0, g_fxViewX1, g_fxViewZ0, g_fxViewZ1;

/* THE ONLY CLOCK THE CHAIN IS ALLOWED, in seconds, and it is the host's job to make it
   a deterministic one. Nothing in here calls SDL_GetTicks or counts rendered frames.

   THIS FIELD IS WHERE THE DETERMINISM PROMISE AT THE TOP OF THIS FILE IS KEPT OR LOST,
   so it is worth being exact about. The cloud deck has to move, and a moving thing
   needs a clock; the rule is not that the chain may not read time, it is that the
   chain may not read a clock a second run of the same input cannot reproduce. The host
   sets this from the ENGINE frame -- the brain's own Frame counter, which advances once
   per simulated tick and not once per drawn frame -- so two --shot runs of the same
   scenario at the same tick get the same number, and the clouds do not speed up on a
   faster machine either. A rendered-frame counter would satisfy neither. */
extern float g_fxTime;

/* WHETHER THE LAST LIGHT PASS TOOK THE STRUCTURES GROUP'S PATH (fx_state.h, 12p): one of
   its dials off neutral and a normal target to tell the structures' pixels by. Read by
   the host's dump line, never by the chain. */
extern int g_fxStructOn;
extern int g_fxVehicleOn;
/* Optional card mask: Red Alert sprites keep their existing underlying normals. */
extern void (*g_fxVehicleCards)(void);
extern FxRT g_fxVehicleMask;
/* THE CLOAKING SHIMMER (fx_cloak_shimmer_apply). The host draws every cloaking vehicle
   into the mask target bound for it and answers how many it drew, and the size on screen
   of one 1995 pixel, in this target's pixels, and the shimmer's step for the frame.
   Called with no pointers it draws nothing and answers whether it would draw any, so a
   frame with no cloaking vehicle on it costs no target and no clear. `colour` 0 is the
   depth pass, which only draws; 1 is the colour pass, which sets the blend and the
   constants itself. */
extern int (*g_fxCloakMask)(float* pix, int* step, int colour);
extern FxRT g_fxCloakMaskRT, g_fxCloakOut;
extern int g_fxCloakShimmered;   /* vehicles the last frame's shimmer reached */

/* ---- Internal state -------------------------------------------------------------- */

/* HIGH RANGE: WANTED, AND SEPARATELY, ACHIEVED. The dial says what the player asked
   for; g_fxHdrLive says what the driver gave, and the tonemap keys off the second. A
   machine that cannot make a float target gets the picture it had before rather than a
   tonemap applied to values that were clipped at white before it ever saw them, which
   would be worse than not having the feature. */
extern int   g_fxHdrLive;
extern int   g_fxHdrSaid;   /* the report above has been made at least once */
static inline int fx_hdr_want(void);

extern FxRT  g_fxScene;                 /* world colour + depth, ss resolution        */
extern FxRT g_fxFogMask;
extern int g_fxFogReady;
extern float g_fxFogClear[4];
extern GLuint g_fxFogGrid;
extern int g_fxFogGridW,g_fxFogGridH;
/* The shroud field generation the grid texture holds, 0 for none: fx_fog_mask_render
   sends the field only when it is handed a different one. And how often it sent it. */
extern unsigned g_fxFogGridGen;
extern unsigned long g_fxFogGridSent,g_fxFogGridKept;
extern FxRT  g_fxLit;                   /* after shadow/AO/light, ss resolution       */
// Actual luminous explosion-particle isolation, sharing scene depth. No world grade changes.
extern FxRT g_fxExplosion;
extern FxCasterFn g_fxExplosionDraw;
extern bool (*g_fxExplosionWant)(void);
extern FxRT  g_fxBloomA, g_fxBloomB;    /* half of ss, ping-pong                      */
extern FxRT  g_fxNativeA, g_fxNativeB;  /* window resolution                          */
extern FxRT  g_fxShadow;                /* depth only, square                         */
extern FxRT  g_fxTerrainShadow;         /* terrain-only depth when its strength differs */
extern int   g_fxTerrainShadowLive;
/* Moves whenever that target is made again or freed, so a target that is new (its
   contents undefined, its name perhaps a recycled one) can never pass for the one the
   host's terrain cache last drew into (terrain_shadow_cached). */
extern unsigned g_fxTerrainShadowSerial;
/* THE 3D SOLDIERS' SUN MAP (fx_state.h, m3inf_shadow). The host sets g_fxInfWant each
   frame and supplies g_fxInfCasters, which draws the posed soldiers and nothing else;
   g_fxInfLive says the map was drawn this frame, which is what the shared caster pass
   reads to leave the soldiers out of its own map. */
extern FxCasterFn g_fxInfCasters;
extern int   g_fxInfWant, g_fxInfLive;
extern int   g_fxInfSoldiers;       /* 3D soldiers may be drawn this frame at all */
extern FxRT  g_fxInfShadow;
extern float g_fxInfSunVP[16];
extern float g_fxInfR, g_fxInfSpan;

extern GLuint g_fxPLight, g_fxPBright, g_fxPBlur, g_fxPResolve, g_fxPCrt, g_fxPCopy,g_fxPFog;

/* The cloud mask. One texture for the life of the process: it is generated arithmetic,
   not art, so nothing a dial does can invalidate it -- scale, rotation, drift, coverage
   and edge width are all applied when it is READ. See fx_cloud.h. */
extern GLuint g_fxCloudTex;

extern int   g_fxBooted;        /* booted for this mission                        */
extern int   g_fxBuilt;        /* programs compiled, once per process            */
extern int   g_fxUsable;        /* the chain can run at all                       */
extern int   g_fxActive;        /* it IS running this frame (world begin said so) */
extern int   g_fxHudRT;        /* which native RT the HUD is being drawn into    */

static bool fx_unified_lighting(void)
{ return g_fxActive && g_fx.unified_lighting && !g_fx.dos_classic; }
static float fx_sun_energy(void) { return fx_unified_lighting() ? g_fx.sun_energy : 1.0f; }
static float fx_sky_energy(void) { return fx_unified_lighting() ? g_fx.sky_energy : 1.0f; }
extern int   g_fxW, g_fxH;  /* the native window size this frame              */

/* Camera matrices captured after the world's own set_camera, for the depth-to-world
   reconstruction every screen-space pass needs. */
extern float g_fxVP[16], g_fxInvVP[16], g_fxCamPos[3];
extern float g_fxSunVP[16], g_fxSunDir[3], g_fxSecondSunDir[3];
static int fx_second_sun_on(void) { return fx_unified_lighting() && g_fx.second_sun_on && g_fx.second_sun_energy>0.0f; }
static float fx_second_sun_energy(void) { return fx_second_sun_on()?g_fx.second_sun_energy:0.0f; }

/* How many WORLD CELLS the sun's depth buffer spans, end to end. The shadow bias is a
   distance in cells on the panel, and the shader compares normalised depths, so one of
   them has to know this number to convert. It is not a constant: the sun's box is
   fitted to the view rectangle every frame, so its depth range grows with the zoom.

   THIS IS THE BUG THIS FIELD EXISTS TO PREVENT, and it was a real one. The bias was
   first written as a raw normalised figure, 0.0028. At the zoom the game opens on, the
   sun's range is about 580 cells, so 0.0028 of it is 1.6 cells of world depth -- taller
   than most of the buildings casting the shadows. Every cast shadow was biased out of
   existence and what was left on screen was the terminator rim on the objects
   themselves, which looks close enough to "shadows are working" to be believed. */
extern float g_fxSunSpan;

/* ---- Shaders --------------------------------------------------------------------- */

/* Depth to world, once, shared by every pass that needs it. GLSL 1.20 has no
   #include, so this is a string the programs below are built from. */
extern const char* FX_COMMON;

extern const char* FX_FS_FOG_BODY;

/* ---- Pass 1: shadow, occlusion and dynamic light, all in one -----------------------
   One pass rather than three because all three want the same two things -- the world
   position behind this pixel and the surface normal there -- and reconstructing those
   three times over would be three times the arithmetic for the same answer.

   THE NORMAL IS RECONSTRUCTED FROM DEPTH, not read from a G-buffer, and that is what
   lets the chain leave 12,000 lines of glBegin alone. The cost is honest and is worth
   writing down: across a silhouette the two derivatives straddle a depth cliff and the
   normal there is meaningless. It shows as a one-pixel rim on the occlusion term. A
   real normal buffer would need every draw call in the renderer to emit one. */
/* A pixel a health bar or another per-object overlay drew (fx_overlay_stamp): a zero
   class over magenta in the ground-normal target. Read at a texel centre. */
#define FX_OVERLAY_AT_GLSL \
    "bool fx_overlay_is(vec4 o){return o.a<0.01&&o.r>0.9&&o.g<0.1&&o.b>0.9;}\n" \
    "bool fx_overlay_at(sampler2D g, vec2 tc){return fx_overlay_is(texture2D(g,tc));}\n"
extern const char* FX_FS_LIGHT;

extern const char* FX_LINEAR_GLSL;

extern const char* BOUNCE_GLSL;

extern const char* FX_FS_LIGHT_BODY;

/* ---- LINEAR LIGHT: THE PARTICLES' HEAT (emissive_hdr), shared by the bright pass and the
   resolve so both brighten exactly the same pixels.
   The isolation target (efx_particle_colour's bloom mask) holds each explosion and muzzle
   particle's coverage, red and green, and in a float target overlapping additive
   particles keep adding, so a dense core reads higher than its rim.
   HEAT IS MORE OF THE SAME LIGHT. The particle's own colour is scaled by its heat, so a
   dim ember stays a saturated red and only gets brighter, while a bright core passes white
   in its strongest channel first and the film curve's per-channel shoulder (FX_FS_RESOLVE,
   uToneHue 0) runs it to yellow and white. Adding a warm white instead was tried and
   washed every dim red fire pale pink.
   ONLY WHAT THE PARTICLE MAKES BRIGHT TAKES HEAT. A semi-transparent sprite leaves the
   background under it in the same pixel, and the coverage alone cannot tell the two
   apart: scaling the whole pixel lifted a burnt wreck under a fire from a luminance of
   34 to 43 and tinted it brown. A fire's light is what makes its pixels bright, so the
   heat is weighted by the pixel's brightest channel, encoded: none below uEmisFloor
   (emissive_floor), all of it from 0.4 above. Dark ground, a wreck and grey smoke under
   a flame stay as they were; an ember's saturated red still clears it. */
#define FX_LIN_EMISSIVE_GLSL \
    "uniform float uEmissive, uEmisFloor;\n" \
    "vec3 fx_lin_emissive(vec3 c, vec3 ep) {\n" \
    "    float e = pow(max(max(c.r, max(c.g, c.b)), 0.0), 1.0 / 2.2);\n" \
    "    return c * (1.0 + uEmissive * (ep.r + ep.g) * smoothstep(uEmisFloor, uEmisFloor + 0.4, e));\n" \
    "}\n"

extern const char* FX_FS_BRIGHT;

extern const char* FX_FS_BLUR;

extern const char* FX_FS_RESOLVE;

extern const char* FX_FS_CRT;

extern const char* FX_FS_COPY;

extern const char* FX_FS_GTAO_BODY;

extern const char* FX_FS_GTAO_BLUR;

/* The GTAO programs and their two targets (A holds the pass and, after the blur's second
   axis, the result the light pass reads; B is the blur's middle). A program that fails to
   build leaves its handle 0 and the light pass keeps the hemisphere occlusion; nothing
   else in the chain depends on them. g_fxGtaoFrame turns the noise pattern per frame for a
   temporal accumulator to average; left at 0 the pattern stands still and two runs of one
   script are one picture. */
extern GLuint g_fxPGtao, g_fxPGtaoBlur, g_fxPLightGtao;
extern FxRT   g_fxGtaoA, g_fxGtaoB;
extern int    g_fxGtaoFrame;
#define FX_GTAO_RANGE 256.0f      /* cells the packed eye distance spans */
#define FX_GTAO_UNIT  13          /* the light pass's unit for the result (FX_LIGHT_UNITS) */

/* The host owns theatre and visibility; air volumes run before bloom. */
const FxRT* atmosphere_apply(const FxRT* source, int w, int h);
void atmosphere_shutdown(void);

/* ==================================================================================== *
 *  TEMPORAL ANTI-ALIASING (TAA). Dials aa_mode, taa_feedback, taa_sharpen, taa_reactive.
 *
 *  WHAT IT DOES. The world camera is moved by a different fraction of a pixel every
 *  frame (a Halton 2,3 sequence of eight offsets, added to the projection in set_camera),
 *  so over eight frames every pixel has seen eight different points inside its own
 *  square. Each frame is then blended with the picture the frames before it built up,
 *  fetched from where that same piece of ground was on screen last frame. A still edge
 *  converges on the average of its eight samples, which is what eight-times
 *  supersampling would have drawn; a texture that shimmered as the view scrolled stops,
 *  because what reaches the screen is that average and not one sample of it.
 *
 *  WHERE IT RUNS, and why there. On the finished view, after the resolve (grade, gamma,
 *  fog of war) and after the layer the host lays over it, and before the CRT and the
 *  HUD. Three reasons:
 *    - The values it blends are display referred, between 0 and 1. That is the space
 *      the neighbourhood clamp below behaves in: a lit pass that holds values far above
 *      white has to weight its samples by brightness or a single hot pixel flickers
 *      through the clamp, and this pass does not have to care whether the light pass
 *      before it is in eight bits or in linear float.
 *    - Everything the world draws is in it, the overlaid explosion layer included, so
 *      nothing world-side keeps the jitter without the blend that undoes it.
 *    - The HUD is drawn after it, so the sidebar, the cursor and the panels are never
 *      jittered, never blended and never fed into the history.
 *
 *  HOW THE HISTORY IS FOUND. Only the camera moves the history: there is no per-object
 *  motion buffer. Every pixel's depth gives its world position, which the previous
 *  frame's camera puts somewhere on last frame's screen; the history is read there
 *  (Catmull-Rom, five bilinear taps, so a scrolling view does not blur a little more
 *  every frame). Both camera matrices are taken WITHOUT their jitter, so a still camera
 *  reads its history at exactly the pixel it writes. A unit that moves on its own is
 *  held to the truth by the clamp: the history is pulled into the box of colours the
 *  current frame's 3x3 neighbourhood spans (a variance box in YCoCg, inside the min/max
 *  box), so a colour that is no longer anywhere near the pixel cannot linger as a
 *  ghost. A pixel whose history falls off last frame's screen, the first frame of a
 *  mission, a resize, and any frame after one drawn without the chain all start over
 *  from the current frame alone.
 *
 *  WHAT THE CLIP CANNOT HOLD, A MASK DOES. The world pass copies its scene target at
 *  three moments (before the effects, after them and the rain, before the overlays), and
 *  the differences between the copies say which pixels the overlays (the pointer, the
 *  brackets, the bars, the placement marks) and the effects drew this frame. Those
 *  pixels are REACTIVE: the blend takes the current frame there, fully where an overlay
 *  covers solidly or where anything arrived or left since last frame (kept in the
 *  history's alpha), and by the taa_reactive dial where fire, smoke and rain lit them.
 *  The overlays themselves are drawn without the jitter, so taking them from one frame
 *  shows them as crisp and as still as they are with the blend off.
 *
 *  PICKING IS NOT JITTERED. Clicks, the edge scroll and every world-to-screen question
 *  the host asks go through its own hand-written projection (project / unproject in the
 *  renderer), which never reads the GL matrix; the jitter exists only on the GL stack
 *  and in the matrices this chain captures from it.
 *
 *  DETERMINISM. The jitter index is a count of frames this pass has run, so the same
 *  script draws the same sequence and two runs are the same picture. A scripted still
 *  draws fx_taa_warm_frames() frames first with nothing else moving, which is the
 *  converged picture a player sees whenever the camera stops.
 *
 *  AT 0 it does nothing at all: no jitter, no target, no pass, no extra frame before a
 *  shot, and the picture is the one the chain drew without it, byte for byte.
 * ==================================================================================== */
extern FxRT     g_fxTaaHist[2];              /* the blended picture, ping-pong      */
extern int      g_fxTaaCur;              /* which of the two this frame writes  */
extern int      g_fxTaaValid;            /* the other one holds last frame      */
extern int      g_fxTaaFmt;    /* float history unless the driver refuses */
extern int      g_fxTaaW, g_fxTaaH;  /* the size the history was built at   */
extern unsigned g_fxTaaFrame;            /* frames blended: the jitter index    */
extern float    g_fxTaaJit[2];   /* this frame's offset, NDC units */
extern float    g_fxTaaVP[16];               /* this frame's view-projection, no jitter */
extern float    g_fxTaaPrevVP[16];           /* last frame's, the same way          */
extern int      g_fxTaaCaptured;         /* g_fxTaaVP was taken this frame      */
extern GLuint   g_fxPTaa, g_fxPTaaSharpen, g_fxPTaaMask;
extern int      g_fxTaaBuilt;            /* 1 built, -1 failed: never retried   */
extern FxRT     g_fxTaaOut;                  /* the sharpened view, swapped in      */
extern FxRT     g_fxTaaMask;                 /* this frame's reactive mask          */
/* THE SCENE AS IT STOOD at three moments of the world pass, copied out of the scene
   target: before the effects, after them (and the rain), and before the overlays. */
enum { FX_TAA_SNAP_FX0 = 0, FX_TAA_SNAP_FX1 = 1, FX_TAA_SNAP_OVERLAY = 2, FX_TAA_SNAPS = 3 };
extern GLuint   g_fxTaaSnap[FX_TAA_SNAPS];
extern int      g_fxTaaSnapW[FX_TAA_SNAPS], g_fxTaaSnapH[FX_TAA_SNAPS];
extern int      g_fxTaaSnapOk[FX_TAA_SNAPS];  /* taken this frame                  */
extern int      g_fxTaaSync;             /* an automated run: finish each blend */
/* A SCRIPTED STILL'S SETTLE FRAMES are being drawn (fx_taa_settle). They exist only to
   fill the blend's history, so the per-frame housekeeping that has nothing to do with the
   picture (the mode switch's hidden warm-up, the background ground build, the frame
   counter's clock) holds still while they run, and the frame that is kept meets the same
   state that a run without the blend meets on its one frame. */
extern int      g_fxTaaSettling;
extern float    g_fxTaaProjSave[16];         /* the jittered projection, put back   */
extern int      g_fxTaaUnjit;            /* the overlays are drawn without it   */
#ifndef GL_FRAMEBUFFER_BINDING
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#endif

/* Whole drawable pixels per window point: 2 on a Retina panel with the hidpi dial on,
   1 otherwise. The host sets it every frame beside its own pointer scale; the HUD's
   whole-number zoom and the F5 panel's scale are worked out in POINTS and multiplied by
   it, so a 2x window shows them at the physical size a 1x window does and not, through
   the rounding of a bigger number, one step larger. */
extern int g_fxHidpi;

static float fx_taa_halton(int i, int b)
{
    float f = 1.0f, r = 0.0f;
    while (i > 0) { f /= (float)b; r += f * (float)(i % b); i /= b; }
    return r;
}

/* Is the blend running this frame. Answerable once fx_world_begin has decided whether
   the chain draws at all, which is before set_camera asks. */
static int fx_taa_live(void)
{
    return g_fxActive && g_fx.aa_mode >= 0.5f && g_fxTaaBuilt >= 0;
}

void fx_taa_jitter_projection(void);

void fx_taa_capture(const float* vp);

void fx_taa_snapshot(int k);

void fx_taa_overlays_begin(void);

/* THE WORLD'S DEPTH BEFORE THE PER-OBJECT OVERLAYS (fx_overlay_depth_keep). The health
   bars, the pip rows and the repair wrenches stand in the world as the cartridge's own
   quads do, depth tested AND written, so a building in front hides them and the light
   pass leaves their pixels unlit as it leaves a wall's. But the passes that look at the
   pixels AROUND a pixel then took a bar for a solid object standing on the ground: the
   contact march drew a dark slab on the ground beside every bar, the occlusion a halo
   round it, and the cloaking shimmer copied the bar's colour into the tank beside it.
   So the depth is copied as it stands just before those overlays are drawn, and the
   chain marks the pixels whose depth they changed (fx_overlay_stamp): the contact march,
   the headlights' march and the occlusion skip them, the occlusion pass reads the copy,
   and the shimmer never takes a colour from one. Nothing is copied when the chain is
   off, and the copy is skipped with OPENCNC3D_OVERLAY_DEPTH=0, to see the old picture. */
extern GLuint g_fxOvDepth;
extern int    g_fxOvDepthW, g_fxOvDepthH;
extern int    g_fxOvDepthOk;     /* taken this frame, from the scene target         */
void fx_overlay_depth_keep(void);

/* AND THE WORLD'S PICTURE BEFORE THEM, on a frame with a cloaking vehicle only. The
   selection brackets, the range rings and the pointer write no depth, so the copy above
   says nothing of them, and the shimmer smeared a pointer over a cloaked Stealth Tank into
   dashes and drew bits of the box beside it on the tank. A pixel whose colour is not the
   one kept here belongs to an overlay: the shimmer neither moves it nor takes from it. */
extern GLuint g_fxOvColour;
extern int    g_fxOvColourOk;
void fx_overlay_colour_keep(void);

/* The pixels the overlays changed the depth of, marked in the ground-normal target the
   light pass and the occlusion read: alpha 0, as nothing drew there (so the pixel itself
   is lit exactly as before), and the colour magenta, which no normal writer leaves under
   a zero class (FX_OVERLAY_AT reads it). One full-screen pass, only on a frame that took
   the copy. Called with the target bound and its viewport set. */
/* Set while the ground-normal target is bound with the scene's depth attached and the
   host draws into it (g_fxGroundNormals). The planar water's normal pass writes the
   water surface's depth there; it also writes it into the copy above (water_plane_render.h),
   so the stamp below does not take the water for an overlay. */
extern int    g_fxInGroundNormals;
extern GLuint g_fxPOvStamp;
extern int    g_fxOvStampTried;
extern int    g_fxOvStamped;     /* the last frame's mark was drawn (renderdump)     */
void fx_overlay_stamp(void);

void fx_taa_overlays_end(void);

/* How many frames a scripted still draws before the one it keeps, so its history has
   settled: enough that the first frame's share of the blend is under two percent.
   Zero with the blend off, which keeps that path drawing exactly one frame. */
extern int g_fxTaaShotWarm;   /* the script's taawarm verb */
int fx_taa_warm_frames(void);

int fx_taa_settle_begin(void);
static void fx_taa_settle_end(void) { g_fxTaaSettling = 0; }

extern const char* FX_FS_TAA;

extern const char* FX_FS_TAA_MASK;

extern const char* FX_FS_TAA_SHARPEN;

int fx_taa_build(void);

void fx_taa_free(void);

void fx_taa_apply(void);
/* ---- end of TEMPORAL ANTI-ALIASING ------------------------------------------------- */

/* ---- Boot ------------------------------------------------------------------------ */

void fx_cloud_boot(void);

char* fx_light_source(const char* defines);

/* ---- THE LIGHT PASS'S TEXTURE UNITS ---------------------------------------------------
   Every sampler any build of the light program declares has a unit of its own, and every
   build has to fit the fragment stage's units: Apple's GL 2.1 gives sixteen, 0 to 15, and
   the build with every feature compiled in uses all sixteen.

       0 uColor        4 uGNorm        8 uTerrainShadow      12 uRainWater
       1 uDepth        5 uBake         9 uTerrainVisibility  13 uVhCards, or uGtaoTex
       2 uShadow       6 uInfShadow   10 uTerrainWater       14 uSpecMap
       3 uCloudTex     7 uTibField    11 uBounceMap          15 uPbrEnv (a cube)

   Unit 13 is shared, never in one build: the vehicle cards' mask is one bit a pixel
   (its alpha), and a frame that ran GTAO carries that bit in the alpha of GTAO's own
   result (the blur's second axis writes it there, FX_FS_GTAO_BLUR), so the FX_GTAO
   builds read both from one texture and declare no uVhCards. fx_light_units_audit
   checks the table against what the driver reports for each build.

   THE BUDGET IS FULL. uPbrEnv is declared by every build, the one with every master off
   included, so the chain needs all sixteen units on any driver, and the next sampler the
   light pass wants needs a unit given back first (as unit 13 was, by sharing it), or a
   build that leaves another feature's sampler out. */
static const struct { const char* name; int unit; } FX_LIGHT_UNITS[] = {
    { "uColor", 0 }, { "uDepth", 1 }, { "uShadow", 2 }, { "uCloudTex", 3 },
    { "uGNorm", 4 }, { "uBake", 5 }, { "uInfShadow", 6 }, { "uTibField", 7 },
    { "uTerrainShadow", 8 }, { "uTerrainVisibility", 9 }, { "uTerrainWater", 10 },
    { "uBounceMap", 11 }, { "uRainWater", 12 }, { "uVhCards", 13 }, { "uGtaoTex", 13 },
    { "uSpecMap", 14 }, { "uPbrEnv", 15 },
};

void fx_light_units_audit(GLuint prog, const char* label, int atDraw);

/* THE LIGHT PROGRAM'S BUILDS, one per combination of the features that are compiled in
   rather than branched on, because a uniform branch moved pixels of the build without
   them (the GTAO note in FX_FS_LIGHT, the bounce's in BOUNCE_GLSL): GTAO (FX_GTAO) and
   the ground bounce (BOUNCE_LIGHT, with BOUNCE_LINEAR as well under linear light).
   Indexed [gtao][bounce], bounce 0 none, 1 gamma, 2 linear. [0][0] and [1][0] are
   fx_boot's g_fxPLight and g_fxPLightGtao; every other build is made the first time a
   frame wants it and kept for the process, so no frame builds a program twice. */
extern GLuint        g_fxLightVar[2][3];
extern unsigned char g_fxLightVarTried[2][3], g_fxLightVarAudited[2][3];

GLuint fx_light_variant(int gtao, int bounce);

/* Which bounce build a light program is: 0 none (or not a light program), 1 gamma,
   2 linear. */
static int fx_light_variant_bounce(GLuint prog)
{
    if (!prog) return 0;
    for (int g = 0; g < 2; g++)
        for (int b = 1; b < 3; b++)
            if (g_fxLightVar[g][b] == prog) return b;
    return 0;
}

void fx_light_units_audit_draw(GLuint prog);

int fx_boot(void);

#include "screen_reflections_post.h"
#include "eyes_light_mask.h"
extern FxRT g_fxHdrGain, g_fxHdrSnap;   /* for an HDR screen: hdr_present.h */
extern int g_fxHdrReady;
extern int g_fxDither;    /* spread the last rounding to eight bits (deck_mod.h) */

void fx_shutdown(void);

/* Is the chain going to run this frame? Asked by the renderer to decide whether to
   draw the cartridge's own shadows, so it must be answerable BEFORE fx_world_begin. */
static int fx_shadows_replace_cartridge(void)
{
    return g_fx.enabled && g_fxUsable && (g_fx.shadow_on || (g_fx.unified_lighting && !g_fx.dos_classic));
}

/* ---- Matrices --------------------------------------------------------------------- */

void fx_capture_camera(void);

/* An orthographic look-at, built by hand into GL's column-major order. Written out
   rather than composed from glOrtho and gluLookAt because the sun's matrix has to
   exist as NUMBERS for the shader uniform as well as on the matrix stack, and reading
   it back off the stack to get it would be the same arithmetic twice. */
/* The direction light TRAVELS: down from the sky, on the given bearing. Its own
   function because the ground's one-sun term wants it whether or not the
   shadow pass runs this frame; with it computed only inside the shadow matrix, a
   chain with shadows off lit every field against no direction at all. */
/* Does the chain want a float target this frame. Its own function because three
   allocations ask it and they must never disagree: a scene target in float beside a
   bloom target in fixed would tonemap one and clip the other.
   THE ANSWER IS linear_on (LINEAR LIGHT). hdr_on, the switch that used to ask, stays
   retired and does nothing; it is in the dial table only so older settings files still
   read cleanly. With linear_on the lit target, the air volume and the bloom ping-pong
   are float, because they hold linear radiance that may be far above white. The SCENE
   target is not among them: it holds what the fixed-function world pass drew, which is
   gamma encoded and never above white, and keeping it eight bit keeps every blend the
   world pass makes exactly as it was. With linear_on off every target is the eight bit
   one it was, and the chain is the gamma chain to the bit. */
static inline int fx_hdr_want(void)
{
    return g_fx.linear_on ? FX_RT_FLOAT : 0;
}
/* Whether THIS frame's light pass really is in linear: asked for, and the lit target the
   driver gave is float. A driver that refuses the float format gets the gamma chain, not
   linear values squeezed into eight bits, which would band every shadow. Set by
   fx_world_end, read by the bloom and the resolve so all three agree. */
extern int g_fxLinLive;

void fx_sun_dir(void);

void fx_sun_matrix(float* out);

/* ---- THE RECEIVER WINDOW ------------------------------------------------------------
   The sun's box is fitted to the view and then made generous (shadow_span, the offset,
   and a low sun that stretches it four times its width along the light), so on a
   shipped map it reaches every revealed caster there is. But the three sun maps have
   exactly one reader, the light pass, and that pass reads a map only at pixels that
   carry depth, at the texel under the pixel's own world point (pushed out along its
   normal by the normal offset) plus a kernel of bounded radius. Every such world point
   lies inside the camera's frustum, which the light pass rebuilds from the very matrix
   kept here (g_fxInvVP), and on or above the lowest ground anything is drawn on (the
   host's floor, g_fxRecvFloor). So the texels any pixel can read all lie inside the
   map's projection of that clipped frustum, padded by the kernel, the normal offset and
   half a texel. That convex polygon is the window.

   A caster whose box projects wholly outside one of the window's edges has no fragment
   on any texel that is read. Depth-only rasterisation writes only the texel centres a
   primitive covers, and polygon offset moves the stored value, never the coverage. So
   leaving such a caster out changes the map only where nothing looks, and every texel
   that is looked at receives exactly the fragments it received before, in the same
   order and with the same state. The box, its resolution, the bias, the kernel and the
   shaders are untouched.

   The window is worked out in double from the float matrices the GPU is given, and
   padded by a texel and a half more than the reach needs, which is far beyond either
   precision's rounding. It fails open (culls nothing) whenever the host cannot vouch
   for a floor (the editor, a scene with no ground yet), when anything is not finite,
   and when the window would cover the whole box anyway.

   It is armed only around the sun casters' object loop and the soldiers' caster pass
   (g_fxRecvArmed), and asked only at reviewed sites, so the reflection, the normal
   target, the bake and the colour picture never see it.
   OPENCNC3D_SUN_RECV_CULL=0 restores the old path exactly. */
struct FxRecvWin {
    int on;                     /* planes valid and narrower than the box               */
    int n;                      /* planes: a*x + b*y <= c inside, in the map's own NDC   */
    double a[24], b[24], c[24];
    int nh;                     /* the unpadded hull, for the capture and the log        */
    double hx[24], hy[24];
    double m, need;             /* the pad, and the part of it a read actually reaches   */
    double area;                /* the padded hull's bounding box, as a share of the map */
};
extern FxRecvWin g_fxRecvSun, g_fxRecvInf;
extern const FxRecvWin* g_fxRecvArmed;
extern float g_fxRecvFloor;
extern int   g_fxRecvFloorOk;   /* the host vouches for a floor this frame */
/* this frame's work, for the SUNRECV line */
extern unsigned long g_fxRecvObjTested, g_fxRecvObjCulled;
extern unsigned long g_fxRecvChunkTested, g_fxRecvChunkCulled;
extern unsigned long g_fxRecvPieceCulled;

static bool fx_recv_on(void) { return mesh_perf_switch("OPENCNC3D_SUN_RECV_CULL"); }
bool fx_recv_verify_on(void);

void fx_recv_window(const float* vp, double kernel, double tap, double noff, double res,
                           FxRecvWin* w);

bool fx_recv_box_outside(const float lo[3], const float hi[3], const float* clip);
/* A whole object's box, at the object-level sites (aux_object_outside, ebld_draw_object),
   against the current matrices. */
static bool fx_recv_object_outside(const float lo[3], const float hi[3])
{
    if (!g_fxRecvArmed || !g_fxRecvArmed->on) return false;
    g_fxRecvObjTested++;
    if (!fx_recv_box_outside(lo, hi, gls_clip())) return false;
    g_fxRecvObjCulled++;
    return true;
}

void fx_recv_verify(void);

void fx_recv_log(void);

/* ---- The shadow map --------------------------------------------------------------
   Depth only, colour writes off, and drawn by the HOST's own caster function, which
   calls the same draw_terrain / draw_object_mesh / draw_walls the tactical view uses.
   That matters: a shadow cast by a different mesh from the one on screen is a bug
   waiting to be found on the one model where the two disagree. */
float fx_terrain_shadow_strength(void);

void fx_render_shadow_map(void);

void fx_inf_sun_matrix(float* out);

void fx_render_inf_shadow_map(void);

/* A MEASURING INSTRUMENT, not a debug leftover. The shadow map is the one buffer in
   the chain whose contents cannot be inferred from the picture: a map drawn from the
   wrong matrix and a map drawn correctly but biased away both look like "no shadows".
   Written as a plain PGM so nothing has to be linked to read it. */
extern const char* g_fxShadowDump;

void fx_dump_shadow_map(void);

void fx_shadow_stage(void);

/* ---- The seams the renderer calls ------------------------------------------------ */

void fx_world_begin(int fbw, int fbh, int* outW, int* outH);

static void fx_draw_with(GLuint prog, const FxRT* dst)
{
    fx_rt_bind(dst);
    fx_glUseProgram(prog);
    fx_fullscreen_quad();
    fx_glUseProgram(0);
}

/* Everything between the last world draw and the first sidebar draw. */
/* THE RAIN'S SIDE OF THE LIGHT PASS, defined in rain_mod.h (included by the host after
   the sea, whose field it binds). Forward-declared here the way the terrain declares
   the coast's hooks: the light program is this file's, the rain's numbers are not. */
void rain_light_uniforms(GLuint prog);
void distfog_light_uniforms(GLuint prog);   /* distfog_mod.h */
void tibglow_light_uniforms(GLuint prog);   /* tibglow_mod.h */
static void tibglow_light_bind(void);
void tibglow_reach(float* light, float* fog);   /* the two strengths it sets */
static void tibglow_light_unbind(void);
/* GROUND BOUNCE (bounce_mod.h): picks the pass's program with the bounce compiled in
   or the one without, then the ground's light map on unit 11, and its numbers */
static void bounce_light_select(int gtao);
void bounce_light_uniforms(GLuint prog);
static void bounce_light_bind(void);
static void bounce_light_unbind(void);
int terrain_visibility_bind(GLuint prog); /* atmosphere_mod.h */
void rain_light_bind(GLuint prog);
void ground_material_uniforms(GLuint prog, int shoreBound); /* ground_material_mod.h */
static void rain_light_unbind(void);
void pbr_light_uniforms(GLuint prog, int bakeOn);   /* pbr_mod.h */
static void pbr_light_bind(void);
static void pbr_light_unbind(void);

extern void (*g_fxAfterResolve)(void);

static bool fx_desert_terrain(void);
static bool fx_snow_terrain(void);
void fx_terrain_colour_balance(float out[3]);
static inline bool ra3d_own_ground(void);   /* cnc_eyes.cpp: Red Alert draws its own ground */

float fx_grade_white_in(void);

int fx_fog_mask_begin(void);
static void fx_fog_mask_end(void) {
    fx_glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,0,0);
    glClearColor(g_fxFogClear[0],g_fxFogClear[1],g_fxFogClear[2],g_fxFogClear[3]);
    fx_rt_bind(&g_fxScene);g_fxFogReady=1;
}

void fx_fog_mask_render(const float* field,int w,int h,int soft,float maxa,float opaque,
                               unsigned gen=0);

int fx_fog_mask_hole_begin(void);
static void fx_fog_mask_hole_end(void) {
    fx_glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,0,0);
    fx_rt_bind(&g_fxScene);
    glPopAttrib();
}

/* ---- THE CLOAKING SHIMMER: the ground wobbling through a cloaking vehicle -------------
   The 1995 engine draws a cloaking unit's last stages, and the player's own fully cloaked
   one, with SHAPE_PREDATOR: every pixel under the unit's shape takes the colour already
   on the screen a few pixels away, 1 3 2 5 2 3 4 1 to the right along its row, the step
   moving on one place per pixel and starting at the game frame modulo 8, and to the left
   along the row below when the unit stands right of the middle of the view (Classic
   draws it exactly, dos2d_shimmer). Here the same rule runs on the lit scene, at scene
   resolution and before the bloom, so the shimmered pixels are bloomed, resolved and
   blended over time like every other.

   The host draws each cloaking vehicle's model into a mask target with a depth of its
   own, twice: once for the depth alone, so the target holds each pixel's nearest vehicle
   surface, and once more for the colour, a hair nearer and storing its own depth, so
   every pixel is marked once however many of the model's layers cover it (each layer
   would multiply the mask again). The pass then reads the mask only where that surface
   is not behind the scene's own depth: the parts of a vehicle the scene really shows
   (the screen door left the ground's depth wherever the tank was not drawn, and the tank
   is in front of that). The mask is cleared to white and each vehicle multiplies it by
   a constant whatever its own colours: red by one less its shimmer's strength,
   green by 0 when it stands right of the middle, blue by the shade the 1995 engine
   darkens the ground under a SHADOWY unit's shape by (Map.FadingShade), which only the
   player's own ghost asks for. As in 1995 the darkening is laid down first and the
   shimmer then reads the darkened picture, so the dark shape's edges wobble with the
   ground through it. The shade is a share of the displayed brightness, raised to the
   light's power when the scene is in linear light. The pass then copies the scene into a
   target of its own, every pixel the mask does not mark as it is.

   One 1995 pixel is a twenty-fourth of a cell on screen, measured from the camera at the
   vehicle; the steps are taken on that grid, so the wobble is as coarse as it was then at
   any zoom. The step comes from the engine's frame, so two runs of one script draw one
   picture. Nothing else is drawn on a frame with no cloaking vehicle. */
extern GLuint g_fxPCloakShimmer;
extern int g_fxCloakShimmerTried;
const FxRT* fx_cloak_shimmer_apply(const FxRT* src, int rw, int rh);

void fx_world_end(void);

void fx_present(void);

#endif /* OPENCNC3D_FX_POST_H */
