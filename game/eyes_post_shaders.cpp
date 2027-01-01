/* eyes_post_shaders.cpp -- the shaders of the light and colour passes.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

FxLight g_fxLight[FX_MAX_LIGHTS];
int     g_fxNLight = 0;
FxSpot g_fxSpot[FX_MAX_SPOTS];
int    g_fxNSpot = 0;
float  g_fxSpotSteps = 10.0f;
FxCasterFn g_fxCasters = 0;
FxCasterFn g_fxGroundNormals = 0;
FxRT g_fxGNorm;
FxRT g_fxBake;
FxCasterFn g_fxMeshBake = 0;
FxRT g_fxSpec;
FxCasterFn g_fxSpecDraw = 0;
bool (*g_fxSpecWant)(void) = 0;
float g_fxSunR = 1.0f;
float g_fxSunEye[3] = { 0.0f, 0.0f, 0.0f };
float g_fxSunS[3]   = { 1.0f, 0.0f, 0.0f };
float g_fxSunU[3]   = { 0.0f, 1.0f, 0.0f };
float g_fxSunNear = 0.0f, g_fxSunFar = 0.0f;
int   g_fxCasterPass   = FXCAST_SUN;
float g_fxCasterPlaneY = 0.0f;
float g_fxViewX0 = 0, g_fxViewX1 = 64, g_fxViewZ0 = 0, g_fxViewZ1 = 64;
float g_fxTime = 0.0f;
int g_fxStructOn = 0;
int g_fxVehicleOn = 0;
void (*g_fxVehicleCards)(void) = NULL;
FxRT g_fxVehicleMask;
int (*g_fxCloakMask)(float* pix, int* step, int colour) = NULL;
FxRT g_fxCloakMaskRT, g_fxCloakOut;
int g_fxCloakShimmered = 0;
int   g_fxHdrLive = 0;
int   g_fxHdrSaid  = 0;
FxRT  g_fxScene;
FxRT g_fxFogMask;
int g_fxFogReady=0;
float g_fxFogClear[4];
GLuint g_fxFogGrid=0;
int g_fxFogGridW=0,g_fxFogGridH=0;
unsigned g_fxFogGridGen=0;
unsigned long g_fxFogGridSent=0,g_fxFogGridKept=0;
FxRT  g_fxLit;
FxRT g_fxExplosion;
FxCasterFn g_fxExplosionDraw = 0;
bool (*g_fxExplosionWant)(void) = 0;
FxRT  g_fxBloomA, g_fxBloomB;
FxRT  g_fxNativeA, g_fxNativeB;
FxRT  g_fxShadow;
FxRT  g_fxTerrainShadow;
int   g_fxTerrainShadowLive = 0;
unsigned g_fxTerrainShadowSerial = 0;
FxCasterFn g_fxInfCasters = 0;
int   g_fxInfWant = 0, g_fxInfLive = 0;
int   g_fxInfSoldiers = 0;
FxRT  g_fxInfShadow;
float g_fxInfSunVP[16];
float g_fxInfR = 1.0f, g_fxInfSpan = 1.0f;
GLuint g_fxPLight, g_fxPBright, g_fxPBlur, g_fxPResolve, g_fxPCrt, g_fxPCopy,g_fxPFog;
GLuint g_fxCloudTex = 0;
int   g_fxBooted = 0;
int   g_fxBuilt  = 0;
int   g_fxUsable = 0;
int   g_fxActive = 0;
int   g_fxHudRT  = 0;
int   g_fxW = 0, g_fxH = 0;
float g_fxVP[16], g_fxInvVP[16], g_fxCamPos[3];
float g_fxSunVP[16], g_fxSunDir[3], g_fxSecondSunDir[3];
float g_fxSunSpan = 1.0f;

const char* FX_COMMON =
    "uniform mat4 uInvVP;\n"
    "uniform mat4 uVP;\n"
    "vec3 fx_world(vec2 t, float d) {\n"
    "    vec4 c = vec4(t.x*2.0-1.0, t.y*2.0-1.0, d*2.0-1.0, 1.0);\n"
    "    vec4 w = uInvVP * c;\n"
    "    return w.xyz / w.w;\n"
    "}\n";

/* Fog samples the world surface behind each pixel. Ground-only coverage has holes
   where an upright unit wins the depth test, letting its graded silhouette glow. */
const char* FX_FS_FOG_BODY =
    "varying vec2 uv;\n"
    "uniform sampler2D uDepth,uField;\n"
    "uniform vec2 uGridSize,uClamp;\n"
    "uniform int uSoft,uSmooth;\n"
    "uniform float uFalloff;\n"
    "float corner(vec2 cell){return texture2D(uField,(cell+0.5)/uGridSize).r;}\n"
    "float cap(float a){return a>uClamp.x && a<uClamp.y?uClamp.x:a;}\n"
    "void main(){\n"
    " float depth=texture2D(uDepth,uv).r;\n"
    " if(depth>=1.0)discard;\n"
    " vec2 world=fx_world(uv,min(depth,0.999989)).xz;\n"
    " vec2 cell=floor(world),f=fract(world);\n"
    " float a;\n"
    " if(uSoft==0) a=texture2D(uField,(cell+0.5)/uGridSize).g;\n"
    " else if(uSmooth!=0){\n"
    "  a=texture2D(uField,(world+0.5)/uGridSize).r;\n"
    "  if(a>0.0 && a<1.0)a=pow(a,uFalloff);\n"
    " }else{\n"
    "  float ac=cap(texture2D(uField,(cell+0.5)/uGridSize).g);\n"
    "  float a00=cap(corner(cell)),a10=cap(corner(cell+vec2(1,0)));\n"
    "  float a01=cap(corner(cell+vec2(0,1))),a11=cap(corner(cell+vec2(1,1)));\n"
    "  if(f.y<=min(f.x,1.0-f.x)) a=ac*2.0*f.y+a00*(1.0-f.x-f.y)+a10*(f.x-f.y);\n"
    "  else if(f.x>=max(f.y,1.0-f.y)) a=ac*2.0*(1.0-f.x)+a10*(f.x-f.y)+a11*(f.x+f.y-1.0);\n"
    "  else if(f.y>=max(f.x,1.0-f.x)) a=ac*2.0*(1.0-f.y)+a11*(f.x+f.y-1.0)+a01*(f.y-f.x);\n"
    "  else a=ac*2.0*f.x+a01*(f.y-f.x)+a00*(1.0-f.x-f.y);\n"
    " }\n"
    " a=clamp(a,0.0,1.0);gl_FragColor=vec4(a,a,a,1);\n"
    "}\n";

const char* FX_FS_LIGHT =
    "#version 120\n"
    "varying vec2 uv;\n"
    "uniform sampler2D uColor;\n"
    "uniform sampler2D uDepth;\n"
    FX_OVERLAY_AT_GLSL
    "uniform sampler2D uShadow;\n"
    "uniform sampler2D uTerrainShadow, uTerrainVisibility, uTerrainWater;\n"
    "uniform int uTerrainWaterOn, uTerrainArtShadeOn;\n"
    "uniform vec2 uTerrainWaterScale;\n"
    "uniform float uTerrainDryEdge;\n"
    "uniform vec2 uTerrainDryFade;\n"
    "uniform vec2 uTerrainVisSize;\n"
    "uniform int uTerrainShadowOn, uTerrainGradeOn;\n"
    "uniform float uTerrainStrength;\n"
    "uniform vec2 uTerrainGrade; uniform float uTerrainSaturation;\n"
    "uniform vec3 uTerrainBalance;\n"
    "uniform mat4 uSunVP;\n"
    "uniform vec3 uCamPos;\n"
    "uniform vec3 uSunDir, uSecondSunDir; uniform float uSecondSunOn, uSecondSunEnergy; uniform vec2 uSecondSunPower;\n"
    "uniform int   uUnified; uniform float uSunEnergy, uSkyEnergy, uTerrainAmbient;\n"
    "uniform int   uShadowOn;\n"
    "uniform float uSStrength, uSSoft, uSBias, uSTexel;\n"
    "uniform vec3  uSTint;\n"
    "uniform sampler2D uGNorm;\n"
    "uniform sampler2D uBake;\n"
    "uniform int   uBakeOn;\n"
    "uniform sampler2D uSpecMap;\n"
    "uniform int   uSpecOn;\n"
    "uniform float uSpecSun, uSpecSky, uSpecGloss;\n"
    "uniform float uReRough, uReSun, uReAmb, uReFloor, uReSpec, uReClamp;\n"
    "uniform float uAoFoliage;\n"
    "uniform float uTreeShadowFill;\n"
    "uniform float uObjectShadowFill;\n"
    "uniform float uAoObject;\n"
    "uniform int   uGNormOn;\n"
    "uniform float uSNormOff, uSPen, uAoGround, uSunFloor;\n"
    "uniform float uSlopeWhite, uSlopeKnee;\n"
    "uniform int   uSunLambert, uTerrainSmooth;\n"
    "uniform sampler2D uCloudTex;\n"
    "uniform int   uCloudOn;\n"
    "uniform float uCStrength, uCEdge, uCWidth, uCInvScale, uCDrift, uCHeight;\n"
    "uniform vec2  uCDir;\n"
    "uniform int   uAoOn, uAoSamples;\n"
    "uniform int   uCtOn, uCtSteps;\n"
    "uniform float uCtLen, uCtThick, uCtBias, uCtStrength;\n"
    "uniform sampler2D uInfShadow;\n"
    "uniform int   uInfShOn;\n"
    "uniform mat4  uInfSunVP;\n"
    "uniform float uInfBias, uInfRad, uInfNOff;\n"
    "uniform int   uCtSkipInf;\n"     /* 1 only while 3D soldiers are drawn */
    "uniform vec2  uGNormSize, uDepthSize;\n"
    "uniform float uAoRadius, uAoIntensity, uAoBias, uAoPower;\n"
    "uniform int   uNLights;\n"
    "uniform vec4  uLightPos[24];\n"
    "uniform vec4  uLightCol[24];\n"
    "uniform float uLightFalloff;\n"
    "uniform vec4  uSpotA[48];\n"    /* position, range (negative: it casts shadows) */
    "uniform vec4  uSpotB[48];\n"    /* direction, cos of the outer half angle */
    "uniform vec4  uSpotC[48];\n"    /* colour, cos of the inner half angle */
    "uniform int   uNSpots, uSpotSteps;\n"
    "uniform float uSpotNear, uSpotThick, uSpotStart;\n"
    /* THE STRUCTURES GROUP (fx_state.h, 12p). uStOn is 1 while a structure dial or the
       independent object self-shadow fill needs the class mask. With both neutral its
       blocks below are a uniform branch not taken. uStGrade is gamma, gain, contrast
       and saturation; uStLight is shade depth, sun strength, glow and occlusion. */
    "uniform int   uStOn;\n"
    "uniform vec4  uStGrade, uStLight;\n"
    "uniform int   uVhOn;\n"
    "uniform vec4  uVhGrade, uVhLight;\n"
    /* 1 where the relight below leaves the structure and vehicle groups' shade and sun
       dials out (Red Alert: see vhRelit). Unset it is 0, the dials apply, as Tiberian
       Dawn's always did. */
    "uniform int   uVhRelitPlain;\n"
    /* The vehicle cards' mask. The FX_GTAO builds read it from the alpha of GTAO's result
       instead (FX_LIGHT_UNITS says why), so they declare no sampler for it. */
    "#ifndef FX_GTAO\n"
    "uniform sampler2D uVhCards;\n"
    "#endif\n"
    "uniform int uVhCardsOn;\n"
    /* THE RAIN (rain_mod.h sets these; all zero when it is off, so every rain branch
       below is a uniform branch that costs nothing). uRainWater is the sea's own field,
       its alpha 1 over water: the surface draws its own rain and must not be wetted
       again as if it were ground. */
    "uniform float uRainWet, uRainDark, uRainGloss, uRainSpec, uRainRipple;\n"
    "uniform float uRainRippleScale, uRainRippleRate, uRainPuddle, uRainHaze, uRainHazeNear, uRainOvercast, uRainTime;\n"
    "uniform vec3  uRainSky;\n"
    "uniform sampler2D uRainWater; uniform int uRainWaterOn; uniform vec2 uRainWaterScale;\n"
    "uniform float uRainRippleDensity, uRainRippleShade, uRainSheen, uRainPuddleInv;\n"
    "uniform float uRainRelief, uRainReliefBody, uRainPuddleMirror;\n"
    "uniform float uRainPuddleEdge, uRainPuddleFlat, uRainPuddleSSR;\n"
    "uniform float uRainFog, uRainFogHeight, uRainFogBase, uRainFogInvScale, uRainFogDetail, uRainFogDrift1, uRainFogDrift2;\n"
    "uniform vec2  uRainFogDir;\n"
    /* THE DISTANCE FOG (distfog_mod.h sets these; uFogAmt is zero when it is off, so
       its block is a uniform branch that costs nothing). uFogNear is the eye's distance
       to the ground it looks at plus the start dial, uFogInvDepth one over the cells
       the haze thickens over. */
    "uniform float uFogAmt, uFogNear, uFogInvDepth;\n"
    "uniform vec3  uFogCol;\n"
    /* THE TIBERIUM'S LIGHT AND FOG (tibglow_mod.h sets these; uTibLight and uTibFog are
       zero when off, so both blocks are uniform branches that cost nothing). uTibField
       is the whole map, two texels a cell: red the glow for lighting, green the glow for
       the fog, blue the ground's height between uTibH.x and uTibH.x + uTibH.y. */
    "uniform sampler2D uTibField;\n"
    "uniform float uTibInv, uTibLight, uTibLightH, uTibFog, uTibFogH, uTibFogGlow, uTibFogAmb;\n"
    "uniform float uTibFogWisp, uTibFogDrift, uTibFogTop, uTibPulse, uTibTime;\n"
    "uniform int   uTibFogSteps;\n"
    "uniform vec3  uTibCol;\n"
    "uniform vec2  uTibH;\n"
    /* ---- GTAO: what the light pass reads from the occlusion pass ---------------------
       EVERY GTAO LINE IN THIS PROGRAM SITS BEHIND FX_GTAO, and the program is built
       twice: without it, token for token the program it was before GTAO existed, and
       with it (g_fxPLightGtao), used on a frame where the GTAO pass ran. Merely adding
       the new terms to one program moved a handful of pixels by a level or two with GTAO
       switched off, because the compiler then rounds the shared light terms differently;
       two programs keep the old method's picture exact. Every GTAO line is a plain
       statement inside an #ifdef block, never a function-like macro whose arguments span
       lines: the base build is the one the whole chain depends on, and how far a driver's
       GLSL preprocessor follows C on such macros is not something to stake it on.
       uGtaoTex holds the blurred visibility in red. The three helpers are the occlusion's
       own shading, written in linear light:
         gtao_decode      the sRGB transfer function, to read an albedo out of this
                          pass's gamma-encoded colour for the bounce term (with
                          linear light on, vlBase is decoded already and used as is).
         gtao_multibounce the bounce fit of Jimenez et al., "Practical Real-Time
                          Strategies for Accurate Indirect Occlusion": light that
                          bounced inside a crease off a pale surface fills it back in.
         gtao_share       how much of a pixel's light is a given part of it, by
                          luminance, which is what tells the sky's share from the sun's. */
    "#ifdef FX_GTAO\n"
    "uniform sampler2D uGtaoTex;\n"
    "uniform float uGtaoStrength, uGtaoBounce, uGtaoDirect;\n"
    "uniform vec4  uGtaoClass;\n"
    "vec3 gtao_decode(vec3 c) {\n"
    "    c = clamp(c, 0.0, 1.0);\n"
    "    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));\n"
    "}\n"
    "vec3 gtao_multibounce(float v, vec3 albedo) {\n"
    "    vec3 a = 2.0404 * albedo - 0.3324;\n"
    "    vec3 b = -4.7951 * albedo + 0.6417;\n"
    "    vec3 c = 2.7552 * albedo + 0.6903;\n"
    "    return max(vec3(v), ((v * a + b) * v + c) * v);\n"
    "}\n"
    "float gtao_share(vec3 part, vec3 whole) {\n"
    "    vec3 w = vec3(0.2126, 0.7152, 0.0722);\n"
    "    return clamp(dot(max(part, vec3(0.0)), w) / max(dot(max(whole, vec3(0.0)), w), 1e-4), 0.0, 1.0);\n"
    "}\n"
    /* gtao_share_bounce: a share of `total` that also counts an added bounce as part of
       the shared light, by luminance. The bounce can be negative (over water the ground
       gives back less than the grey it replaces), which lowers the share as it should. */
    "float gtao_share_bounce(float share, float total, vec3 bounce) {\n"
    "    float b = dot(bounce, vec3(0.2126, 0.7152, 0.0722));\n"
    "    return clamp((share * total + b) / max(total + b, 1e-4), 0.0, 1.0);\n"
    "}\n"
    "#endif\n";

/* ---- LINEAR LIGHT: the helpers every pass that works in radiance shares --------------
   The scene target holds what the world pass drew: textures modulated by vertex colours,
   all of it gamma encoded, because nothing in the fixed-function pipeline linearises
   anything. Light adds and multiplies as RADIANCE, so with linear_on the light pass
   decodes that colour once, lights it in linear, and writes linear high range values to
   a float target; the resolve maps them to the screen through a film curve.

   fx_lin_decode / fx_lin_encode are a pure 2.2 power, not the piecewise sRGB curve, and
   that is a fidelity choice. Every light factor in this chain (sun, sky, shadow tint,
   occlusion, the relight ratio) was tuned by eye against gamma encoded colour, and
   fx_lin_gain turns each finished factor into its radiance equivalent with the same
   power. One power on both sides makes that conversion exact: below the film curve's
   shoulder a frame lit only by those factors is the frame the gamma chain drew. The
   piecewise curve differs from it by under one level above a value of 0.04, and below
   that its linear toe would darken every multiplied shadow by up to a fifth.

   uLinK is the power fx_lin_gain uses (linear_light_k). At 2.2 the tuned factors keep
   the look they were tuned for; at 1 they are read as linear irradiance directly, which
   is the physically plain reading and lifts every shadow, because those values were
   chosen for the other space. Light whose strength was tuned as so much ADDED to the
   gamma colour (point lights, the vehicles' lamps, specular lobes) goes through
   fx_lin_add and haze through fx_lin_over, below, so both keep their tuned look; new
   physical light is written in radiance directly, with any authored colour decoded
   first. With uLinOn at 0 every helper returns its input, so the gamma chain is computed
   exactly as it was. */
const char* FX_LINEAR_GLSL =
    "uniform int   uLinOn;\n"
    "uniform float uLinK, uLampCore;\n"
    "vec3  fx_lin_decode(vec3 c) { return uLinOn == 1 ? pow(max(c, vec3(0.0)), vec3(2.2)) : c; }\n"
    "vec3  fx_lin_encode(vec3 c) { return uLinOn == 1 ? pow(max(c, vec3(0.0)), vec3(1.0 / 2.2)) : c; }\n"
    "float fx_lin_gain(float f) { return uLinOn == 1 ? pow(max(f, 0.0), uLinK) : f; }\n"
    "vec3  fx_lin_gain(vec3 f)  { return uLinOn == 1 ? pow(max(f, vec3(0.0)), vec3(uLinK)) : f; }\n"
    /* A HAZE IS LAID OVER IN THE SPACE IT WAS TUNED IN. Fog, mist and haze densities and
       colours were chosen against gamma encoded colour, and the same opacity laid over in
       linear reads several times thicker over dark ground (measured: a temperate base
       went from a mean of 44 to 60 under its mist). So each such mix encodes, mixes and
       decodes: the look is the tuned one and the radiance underneath keeps its range. */
    "vec3  fx_lin_over(vec3 colLin, vec3 cDisplay, float t) {\n"
    "    return fx_lin_decode(mix(fx_lin_encode(colLin), cDisplay, t));\n"
    "}\n"
    /* A TUNED ADDITION KEEPS ITS TUNED LOOK the same way: a sheen, a glint or a lamp's
       pool whose strength was chosen as so much added to a gamma encoded colour is added
       there, and decoded. Unlike the eight bit chain the sum is not clipped: a glint on a
       pale hull or a headlight on snow goes past white and the film curve rolls it off. */
    "vec3  fx_lin_add(vec3 colLin, vec3 addDisplay) {\n"
    "    return uLinOn == 1 ? fx_lin_decode(fx_lin_encode(colLin) + addDisplay) : colLin + addDisplay;\n"
    "}\n";

/* ---- GROUND BOUNCE: the light pass's half (bounce_mod.h owns the rest) -----------------
   Every surface below has an ambient made of two halves: the sky over it and, below
   the horizon, a FIXED GREY a fifth of the sky's level, the same over sand, snow and
   grass. These replace that grey with the light the ground under the pixel actually
   throws back.

   A SECOND PROGRAM, NOT A BRANCH. Everything the bounce adds sits between
   #ifdef BOUNCE_LIGHT and #endif, and bounce_mod.h builds the pass a second time with
   that defined (fx_light_source). With the switch off the chain draws with the program
   fx_boot built, whose source after the preprocessor is the pass exactly as it was, so
   the picture cannot move on any driver. A uniform branch was tried first: with it not
   taken, sharing arithmetic with the relight let one compiler regroup the relight, and
   single pixels moved by a level with the switch off.
   The same holds for linear light, so the bounce has a build for each state of uLinOn:
   BOUNCE_LIGHT alone is the bounce on the gamma pass, and BOUNCE_LIGHT with
   BOUNCE_LINEAR the one written in radiance. A uniform branch between the two moved
   single pixels of the gamma bounce by a level or two, so the linear statements are
   compiled only into the build that runs them.

   uBounceMap  the whole map's ground, two texels a cell, its albedo blurred (on linear
               light) over the spread dial and stored sRGB: a hull sees the ground
               around it.
   uBounceXf   turns a world position in cells into that map's coordinate.
   uBounceE    x the sun's light on level ground over the sky's, y the second sun's,
               z the strength dial times the grey the lower half had (0.2 of the sky),
               w one over the reference ground's albedo times its daylight ratio.
   uBounceL    the linear build's rule: x the strength dial, y the reference ground's
               decoded albedo times its daylight ratio converted as below.

   TWO CONVENTIONS, ONE PER BUILD. With linear light off the pass multiplies
   gamma-encoded colour by its light, so the ground's light is its sRGB albedo times its
   daylight, over the same for the reference ground (bounce_mod.h says why that is
   grass), as a difference from the fixed grey. With it on the pass lights radiance, so
   the ground's light is its DECODED albedo times its daylight, in units of the sky's
   radiance, less the reference ground's: physical light written in linear, which a
   caller scales by the sky converted to radiance and adds unwrapped. The daylight ratio
   is converted with fx_lin_gain, because that is how the pass lights the ground itself:
   level ground's sky plus sun is a tuned sum raised to uLinK, so sunlit sand is that
   power of the ratio brighter than the same sand under the sky alone, and the bounce
   has to come off the ground the player sees. Taken as a plain ratio the bounce came
   out at a third to a half of the gamma build's on sunlit desert and indoors. Over the
   reference grass both builds add nothing, so the grass maps keep the lower half they
   were tuned with and only other grounds move. */
const char* BOUNCE_GLSL =
    "#ifdef BOUNCE_LIGHT\n"
    "uniform sampler2D uBounceMap;\n"
    "uniform vec2  uBounceXf;\n"
    "uniform vec4  uBounceE;\n"
    "#ifdef BOUNCE_LINEAR\n"
    "uniform vec2  uBounceL;\n"
    "#endif\n"
    /* The map is stored with the sRGB curve (bounce_mod.h encodes it so, which keeps
       eight bits enough for dark grass), so it is decoded with that curve's exact
       inverse rather than fx_lin_decode's 2.2 power: what comes back is the blurred
       linear albedo the map was built from. */
    "#ifdef BOUNCE_LINEAR\n"
    "vec3 bounce_decode(vec3 c) {\n"
    "    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));\n"
    "}\n"
    "#endif\n"
    /* THE CHANGE TO THE LOWER HEMISPHERE, in units of the sky light above: the ground's
       albedo times all the light falling on it over the sky's share of that light, less
       the fixed grey it replaces, weighted by how much of the ground a surface facing n
       sees (all of it facing down, half of it on a wall, none facing up). A cloud over
       the pixel is taken as the cloud over the ground beside it; `cloud` is the share
       of the sun it takes, already scaled by its strength.
       The ground is read a cell out along the face's level normal: a wall sees the
       ground in front of it, not the ground at its own foot. Read at the foot, the face
       of a ledge over an indoor pit took half its light from the floor behind it, and a
       building's wall from its own cells. */
    "vec3 bounce_lower(vec3 P, vec3 n, float cloud) {\n"
    "    vec3 alb = texture2D(uBounceMap, (P.xz + n.xz) * uBounceXf).rgb;\n"
    "    float e = 1.0 + uBounceE.x * (1.0 - cloud) + uBounceE.y;\n"
    "#ifdef BOUNCE_LINEAR\n"
    "    return uBounceL.x * (bounce_decode(alb) * fx_lin_gain(e) - vec3(uBounceL.y)) * (0.5 - 0.5 * clamp(n.y, -1.0, 1.0));\n"
    "#else\n"
    "    return uBounceE.z * (alb * (e * uBounceE.w) - vec3(1.0)) * (0.5 - 0.5 * clamp(n.y, -1.0, 1.0));\n"
    "#endif\n"
    "}\n"
    "#endif\n";

const char* FX_FS_LIGHT_BODY =
    "\n"
    "void main() {\n"
    "#ifdef CNC3D_SSR_MRT\n"
    "    gl_FragData[1]=vec4(0);gl_FragData[2]=vec4(0);gl_FragData[3]=vec4(0);\n"
    "#endif\n"
    "    float ssrVisibility=1.,ssrEnvWeight=0.;vec3 ssrF0=vec3(0),ssrTint=vec3(1);\n"
    "    vec3 col = texture2D(uColor, uv).rgb;\n"
    "    float d  = texture2D(uDepth, uv).r;\n"
    /* THE POSITION AND THE NORMAL ARE COMPUTED BEFORE ANY BRANCH, AND THAT ORDER IS
       LOAD BEARING. dFdx and dFdy are evaluated across a 2x2 quad of fragments, so
       taking them after a non-uniform early return is undefined behaviour in GLSL: at
       the horizon, where one fragment of a quad is sky and its neighbour is ground, the
       surviving fragment reads a derivative from an invocation that has already exited.
       It was written that way first and it cost a real bug -- one pixel of a 1280x720
       shot, one level of green, flipping about half the time across runs, which is
       exactly the kind of "it passed twice" failure gate G36c exists to catch. The
       far-plane fragments still return early, just AFTER the derivative is taken.
       d is clamped for the reconstruction so a sky fragment cannot divide by a zero w
       and hand its neighbours a NaN, which would be the same bug wearing a hat. */
    "    vec3 P = fx_world(uv, min(d, 0.999989));\n"
    "    vec3 dPx = dFdx(P), dPy = dFdy(P);\n"
    "    vec3 n = normalize(cross(dPx, dPy));\n"
    "    if (dot(n, uCamPos - P) < 0.0) n = -n;\n"
    /* Geometry owns visibility tests. Authored smooth normals still own lighting. */
    "    vec3 geometricN = n;\n"
    "    float pixelReach = max(length(dPx),length(dPy));\n"
    /* ---- SURFACE RELIEF FOR EVERYTHING, AND WHERE IT COMES FROM -------------------
       Nothing in this game carries a normal map. The terrain writes one normal per
       cell corner off the heightfield, a mesh vertex carries a position, a texture
       coordinate and a baked colour and nothing else, and a sprite is a flat card.
       So a per-texel normal has to be DERIVED, and the only per-texel surface signal
       every one of those has in common is the art itself: the tile, the hull texture
       and the sprite were all painted with their own relief already shaded into them.

       This reads that painting back. The scene's luminance is treated as a height
       field and its gradient across the surface tilts the normal, which is the
       oldest bump-map trick there is. It is a derivation and not a measurement, and
       it is honest about what it can be wrong about: a painted stripe with no relief
       under it tilts the normal as a real groove would. At the strength a wet sheen
       wants, that reads as surface texture rather than as error, and the dial goes
       to zero.

       The screen-space gradient becomes a surface gradient through the same two
       derivatives that built the normal: dPx and dPy span the tangent plane, so
       dividing each by its own squared length turns "per pixel across" into "per
       cell across". Clamped, because at a silhouette the two taps straddle a depth
       cliff and the luminance step there is a cliff too. */
    "    float relL = dot(col, vec3(0.299, 0.587, 0.114));\n"
    "    float relX = dFdx(relL), relY = dFdy(relL);\n"
    "    float lx2 = max(dot(dPx, dPx), 1e-6), ly2 = max(dot(dPy, dPy), 1e-6);\n"
    "    vec3  relG = dPx * (relX / lx2) + dPy * (relY / ly2);\n"
    "    relG -= n * dot(n, relG);\n"
    "    float relLen = length(relG);\n"
    "    if (relLen > 6.0) relG *= 6.0 / relLen;\n"
    /* THE SURFACE'S OWN NORMAL, when the host drew one, and the alpha says WHOSE.
       This channel used to answer one question, "is this ground", and it now answers
       two, because they turned out to be different questions:

         0.00  nothing drew here. Walls, sprites and water keep the flat reconstruction.
         0.28  planar WATER. Own sun/sky response; no land grade or opaque SSAO.
         0.35  an AUTHORED OBJECT. Use this normal, treat the surface as a hull.
         0.50  FOLIAGE. Use this normal, but it is not ground.
         0.78  generated gravel. Ground lighting plus per-pixel wet roughness.
         0.92  generated rock. Ground lighting plus its dry dielectric material.
         1.00  other ground. Use this normal and the ground's own one-sun slope.

       THE THIRD BAND WAS ADDED WITHOUT MOVING EITHER OF THE OTHER TWO, deliberately:
       foliage still writes 0.50 and lands in the foliage test, ground still writes 1.00
       and lands in the ground test, so a frame that holds no authored model holds the
       identical picture it held before. The band exists because an authored vehicle is
       the first thing in this scene carrying a real per-pixel normal that is NOT a
       field: it wants the normal used, and the occlusion and the wetness of rolled
       steel, which is what a hull got back when it had no normal at all.

       The split exists because a canopy needs the first without the second. The
       reconstruction above is cross(dFdx(P), dFdy(P)), which is right on a hull because
       a hull is a few large connected faces, and noise on a tree because a canopy is
       hundreds of independently angled alpha-cut cards: it gave every card its own plane
       and fired the sun's terminator per card at random. Marking foliage as ground
       instead would have fixed the normal and then lit the tree twice, once by its own
       shader and once by the ground's lambert. */
    "    vec4 gn = texture2D(uGNorm, uv);\n"
    "    float materialClass=texture2D(uGNorm,(floor(uv*uGNormSize)+0.5)/uGNormSize).a;\n"
    "    float waterSurface = (uGNormOn == 1 && materialClass > 0.26 && materialClass < 0.30) ? 1.0 : 0.0;\n"
    "    bool rawStone = uUnified == 1 && materialClass > 0.86 && materialClass < 0.89;\n"
    "    float haveN  = (uGNormOn == 1 && gn.a > 0.25) ? 1.0 : 0.0;\n"
    "    float ground = (uGNormOn == 1 && gn.a > 0.75) ? 1.0 : 0.0;\n"
    "    float rock = (uGNormOn == 1 && gn.a > 0.82 && gn.a < 1.0)\n"
    "                 ? clamp((1.0-gn.a)/0.08,0.0,1.0) : 0.0;\n"
    "    float gravel = (uGNormOn == 1 && gn.a > 0.755 && gn.a <= 0.82) ? 1.0 : 0.0;\n"
    "    bool cartTree = uGNormOn == 1 && materialClass > 0.242 && materialClass < 0.25;\n"
    "    float foliage = (uGNormOn == 1 && (cartTree || (gn.a > 0.40 && gn.a <= 0.75))) ? 1.0 : 0.0;\n"
    "    if(cartTree) n=vec3(0.0,1.0,0.0);\n"
    "    float object  = haveN * (1.0 - ground) * (1.0 - foliage) * (1.0-waterSurface);\n"
    "    if (haveN > 0.5) { vec3 g = gn.xyz * 2.0 - 1.0; if (dot(g, g) > 0.01 && (ground < 0.5 || uTerrainSmooth == 1 || rawStone)) n = normalize(g); }\n"
    "    if (waterSurface > 0.5) n = vec3(0.0,1.0,0.0);\n"
    /* A SELF-LIT PIXEL (class 0.15, a remastered building's glowing pool, lit lens or
       status light, ebld_mod.h): it makes its own light, so the sun's shadow, the back-
       face term, the contact march, the cloud deck, the relight and the occlusion all
       leave it as it is; the grade, the rolloff and the bloom after this pass still
       reach it. Read at the texel's centre so a filtered edge between two classes cannot
       pass through this band. Everything below is still computed for every pixel and
       only its effect is withheld, so no derivative is taken inside a branch. */
    "    float selfLit = 0.0;\n"
    "    vec4 illumination = uBakeOn == 1 ? texture2D(uBake, (floor(uv*uDepthSize)+0.5)/uDepthSize) : vec4(0.0);\n"
    /* A STRUCTURE'S PIXEL, for the STRUCTURES group, from the same texel-centre read:
       a remastered surface (0.38) or its self-lit part (0.15), both written by the
       remasters' own normals (ebld_mod.h), or 0.05, which marks a building or wall the
       cartridge's model draws (str_draw_class in cnc_eyes.cpp). 0.05 sits under every
       band above that reads as a normal, so such a pixel keeps the plane rebuilt from
       depth, as it did before it was marked; and it is only written while the group is
       in use. Only read while the group is in use, so a frame at its neutral settings
       computes nothing new. */
    "    float stc = 0.0, vhc = 0.0, authoredVehicle = 0.0;\n"
    "    if (uGNormOn == 1) {\n"
    "        float sa = texture2D(uGNorm, (floor(uv * uGNormSize) + 0.5) / uGNormSize).a;\n"
    "        authoredVehicle = (sa > 0.335 && sa < 0.355) ? 1.0 : 0.0;\n"
    "        float stEmit = (sa > 0.10 && sa < 0.20) ? 1.0 : 0.0;\n"
    "        float vhEmit = (sa > 0.20 && sa < 0.24) ? 1.0 : 0.0;\n"
    "        selfLit = max(stEmit, vhEmit);\n"
    "        if (uVhOn == 1)\n"
    "            vhc = ((sa > 0.08 && sa < 0.10) || vhEmit > 0.5\n"
    "                   || (sa > 0.335 && sa < 0.345)) ? 1.0 : 0.0;\n"
    "        if (uStOn == 1)\n"
    "            stc = ((sa > 0.03 && sa < 0.08) || stEmit > 0.5\n"
    "                   || (sa > 0.365 && sa < 0.395)) ? 1.0 : 0.0;\n"
    "    }\n"
    /* Cards use a separate painter-order mask so their lighting and normals stay intact. */
    "#ifdef FX_GTAO\n"
    "    if (uVhOn == 1 && uVhCardsOn == 1 && texture2D(uGtaoTex, (floor(uv * uDepthSize) + 0.5) / uDepthSize).a > 0.5) vhc = 1.0;\n"
    "#else\n"
    "    if (uVhOn == 1 && uVhCardsOn == 1 && texture2D(uVhCards, uv).a > 0.5) vhc = 1.0;\n"
    "#endif\n"
    /* Apply the existing bounded painted-shade response uniformly. Whole-cell
       cliff eligibility made otherwise identical ground brighter only beside
       cliffs. Ground class, visibility and water remain the actual boundaries. */
    "    if (uTerrainArtShadeOn == 1) {\n"
    "        float tc = texture2D(uGNorm, (floor(uv * uGNormSize) + 0.5) / uGNormSize).a;\n"
    "        if (tc > 0.75) {\n"
    "            float vis = texture2D(uTerrainVisibility, (P.xz + 0.5) / uTerrainVisSize).r;\n"
    "            if (uTerrainWaterOn == 1) {\n"
    "                float shore = texture2D(uTerrainWater, P.xz * uTerrainWaterScale).r;\n"
    "                if (uTerrainDryFade.y > uTerrainDryFade.x)\n"
    "                    vis *= 1.0-smoothstep(uTerrainDryFade.x,uTerrainDryFade.y,shore);\n"
    "                else if (shore >= uTerrainDryEdge) vis = 0.0;\n"
    "            }\n"
    "            float peak = max(col.r, max(col.g, col.b));\n"
    "            float dark = 1.0 - smoothstep(0.10, 0.25, peak);\n"
    "            float green = (col.g-max(col.r,col.b))/max(peak,0.001);\n"
    "            float stone = 1.0 - smoothstep(0.05,0.20,green);\n"
    "            float shadeGain = inversesqrt(max(peak, 0.04));\n"
    "            col *= 1.0 + vis * dark * stone * (1.0-uTerrainStrength) * (shadeGain-1.0);\n"
    "        }\n"
    "    }\n"
    /* Grade only terrain-class pixels, before sun, fire and tiberium lighting.
       A texel-centre class read keeps a filtered normal edge off adjacent objects.
       Gate the additive contrast term on visibility so black shroud stays black. */
    "    if (uTerrainGradeOn == 1) {\n"
    "        float tc = texture2D(uGNorm, (floor(uv * uGNormSize) + 0.5) / uGNormSize).a;\n"
    "        if (tc > 0.75) {\n"
    "            float vis = texture2D(uTerrainVisibility, (P.xz + 0.5) / uTerrainVisSize).r;\n"
    "            vis *= smoothstep(0.015, 0.150, max(col.r, max(col.g, col.b)));\n"
    "            if (uTerrainWaterOn == 1) {\n"
    "                float shore = texture2D(uTerrainWater, P.xz * uTerrainWaterScale).r;\n"
    "                if (uTerrainDryFade.y > uTerrainDryFade.x)\n"
    "                    vis *= 1.0-smoothstep(uTerrainDryFade.x,uTerrainDryFade.y,shore);\n"
    "                else if (shore >= uTerrainDryEdge) vis = 0.0;\n"
    "            }\n"
    "            vec3 graded = col;\n"
    "            if (uTerrainSaturation != 1.0) graded = mix(vec3(dot(graded,vec3(0.299,0.587,0.114))),graded,uTerrainSaturation);\n"
    "            if (uTerrainGrade.x != 1.0) graded *= uTerrainGrade.x;\n"
    "            if (uTerrainGrade.y != 1.0) graded = (graded - 0.5) * uTerrainGrade.y + 0.5;\n"
    "            graded *= uTerrainBalance;\n"
    "            col = mix(col, max(graded, vec3(0.0)), vis);\n"
    "        }\n"
    "    }\n"
    /* ---- THE STRUCTURE'S OWN COLOUR (STRUCTURES group) -------------------------------
       Graded here, before anything lights it, so the sun, the shadow and the occlusion
       below fall on the graded colour as they fell on the painted one. The order and
       the luminance weights are the colour grade's (FX_FS_RESOLVE), so the dials read
       as that grade does, applied to the structures alone. Weighted by the scene's
       luminance as the other additive terms here are, so the shroud's black over the
       part of a building it covers stays black when the contrast is lowered. Each step,
       and each block below, is skipped while its own dial is at 1, so a dial left
       neutral is exact while another one is moved. */
    "    if (stc > 0.5 && uStGrade != vec4(1.0)) {\n"
    "        float stLum = smoothstep(0.015, 0.150, max(col.r, max(col.g, col.b)));\n"
    "        vec3 g = max(col, vec3(0.0));\n"
    "        if (uStGrade.x != 1.0) g = pow(g, vec3(1.0 / uStGrade.x));\n"
    "        if (uStGrade.y != 1.0) g *= uStGrade.y;\n"
    "        if (uStGrade.z != 1.0) g = (g - 0.5) * uStGrade.z + 0.5;\n"
    "        if (uStGrade.w != 1.0) {\n"
    "            float gLum = dot(g, vec3(0.2126, 0.7152, 0.0722));\n"
    "            g = mix(vec3(gLum), g, uStGrade.w);\n"
    "        }\n"
    "        col = mix(col, max(g, vec3(0.0)), stLum);\n"
    "    }\n"
    /* Vehicle colour uses the same grade, before the shared light. */
    "    if (vhc > 0.5 && uVhGrade != vec4(1.0)) {\n"
    "        float vhLum = smoothstep(0.015, 0.150, max(col.r, max(col.g, col.b)));\n"
    "        vec3 g = max(col, vec3(0.0));\n"
    "        if (uVhGrade.x != 1.0) g = pow(g, vec3(1.0 / uVhGrade.x));\n"
    "        if (uVhGrade.y != 1.0) g *= uVhGrade.y;\n"
    "        if (uVhGrade.z != 1.0) g = (g - 0.5) * uVhGrade.z + 0.5;\n"
    "        if (uVhGrade.w != 1.0) {\n"
    "            float gLum = dot(g, vec3(0.2126, 0.7152, 0.0722));\n"
    "            g = mix(vec3(gLum), g, uVhGrade.w);\n"
    "        }\n"
    "        col = mix(col, max(g, vec3(0.0)), vhLum);\n"
    "    }\n"
    /* THE RAIN'S TWO MASKS, read here for the same derivative reason as P and n: the
       puddle mask is the cloud deck's own tiling noise at a finer scale (it is
       histogram equalised, so a threshold on it is a coverage), and the water bit is
       the sea's shore field. Both are sampled by every fragment, and only the rain
       block below decides whether they mean anything. */
    /* THE PUDDLE'S OUTLINE, two octaves of the deck's own tiling noise. One octave is
       a blob and a blob is what a stain looks like; the second breaks the outline into
       the thin, branching shape water makes when it lies in the dips of a surface. */
    "    float rainPm = rn_puddle_mask(texture2D(uCloudTex, rn_puddle_uv1(P.xz, uRainPuddleInv)).r,\n"
    "                                  texture2D(uCloudTex, rn_puddle_uv2(P.xz, uRainPuddleInv)).r);\n"
    "    float rainWater = texture2D(uRainWater, P.xz * uRainWaterScale).a * float(uRainWaterOn);\n"
    "\n"
    /* The far plane is the sky and the shroud's black: nothing there has a surface. */
    "    if (d >= 0.99999) { CNC3D_LIT_OUTPUT = vec4(fx_lin_decode(col), 1.0); return; }\n"
    "\n"
    /* ---- the rain, part one: a wet surface is darker, and its top rings ------------
       Before the sun, so a cast shadow on wet ground is a shadow on the darker colour.
       The darkening is a power curve, which is what wetting does to a diffuse surface
       (the water film traps light, so dark pigment gets darker and saturation rises),
       plus a plain dimming. Flat ground (ground class, normal near vertical) gathers
       puddles where the noise is above the coverage; a puddle is darker still and is
       mirrored below. Drops landing on anything that faces up bend its normal with
       the impact rings, into nw; the shadow lookup keeps the smooth n. The sea keeps
       none of this: its own shader rains on it. */
    "    float wet = uRainWet * (1.0 - rainWater);\n"
    "    float rainLum = smoothstep(0.015, 0.150, max(col.r, max(col.g, col.b)));\n"
    "    float pud = 0.0;\n"
    "    vec3 nw = n;\n"
    /* THE RELIEF GOES ON THE WET NORMAL ONLY, never on the one the sun and the
       shadow map use: the ground's own lambert and the shadow lookup are geometry
       questions and this is a surface-detail answer. Ground and foliage get one
       strength, everything else -- an authored hull, and anything the target does not
       claim at all, walls and sprites -- gets its own, because a rolled steel plate is
       smoother than a field. Driven off ground and foliage rather than off haveN so an
       authored hull, which now DOES carry a normal, still reads as steel. */
    "    if (uRainWet > 0.0) {\n"
    "        float rel = mix(uRainReliefBody, uRainRelief, max(ground, foliage));\n"
    "        nw = normalize(n - relG * rel);\n"
    "    }\n"
    "    if (uRainWet > 0.0) {\n"
    "        float up = clamp(n.y, 0.0, 1.0);\n"
    /* WATER LIES WHERE THE GROUND IS FLAT, and on a desert map the whole board is
       flat, which is how a tenth of the noise field became a rash of grey patches
       across every dune. The flatness test is a dial now and it is asked of the
       GEOMETRY normal, never of the relief-bent one, or the derived detail would
       carve puddles out of the art's own grain. */
    "        pud = rn_puddle_cover(rainPm, uRainPuddle, uRainPuddleEdge)\n"
    "              * ground * smoothstep(uRainPuddleFlat, uRainPuddleFlat + 0.02, n.y) * wet;\n"
    "        vec3 wetc = pow(col, vec3(1.0 + 0.5 * uRainDark)) * (1.0 - 0.30 * uRainDark);\n"
    "        col = mix(col, wetc, wet * (0.55 + 0.45 * up));\n"
    "        col = mix(col, col * 0.55, pud);\n"
    "        if (uRainRipple > 0.0 && up > 0.3) {\n"
    /* A RING IS SHARPEST ON STANDING WATER and is a faint dimple on wet ground, which
       is what the eye expects: the rings a downpour draws are the ones in the puddles. */
    "            vec2 g = rn_ripple(P.xz, uRainTime, uRainRippleScale, uRainRippleRate, uRainRippleDensity);\n"
    "            nw = normalize(nw + vec3(g.x, 0.0, g.y) * (uRainRipple * 0.06 * up * wet * (1.0 + 24.0 * pud)));\n"
    /* A RING HAS TO SHADE OR IT IS NOT THERE. From this rig the sun sits too low
       and the eye too high for a wet ring's glint to fire on level ground, and the
       sheen barely moves with a tilt, so the rings were computed and never seen.
       This is the ring's own diffuse shading: the ratio of the bent normal's
       lambert to the flat one's, so the side of a ring turned to the sun is
       lighter and the far side darker, the way a bump map reads at any exposure.
       Bounded, and scaled by the wetness, so a dry surface keeps its own light. */
    "            float lf = max(dot(n,  -uSunDir), 0.08);\n"
    "            float lb = max(dot(nw, -uSunDir), 0.0);\n"
    "            float rs = 0.45 * uRainRippleShade;\n"
    "            col *= mix(1.0, clamp(lb / lf, 1.0 - rs, 1.0 + rs), wet);\n"
    "        }\n"
    "    }\n"
    "\n"
    /* ---- the sun ---- */
    "    float sh = 0.0;\n"
    "    if (uShadowOn == 1) {\n"
    /* NORMAL OFFSET: the receiver is looked up a little way out along its normal, so a
       surface never tests against the shadow texel it is itself standing in. */
    "        vec4 sc = uSunVP * vec4(P + n * uSNormOff, 1.0);\n"
    "        vec3 s  = (sc.xyz / sc.w) * 0.5 + 0.5;\n"
    "        if (s.x > 0.001 && s.x < 0.999 && s.y > 0.001 && s.y < 0.999 && s.z < 1.0) {\n"
    "            float ndl  = dot(n, -uSunDir);\n"
    /* Slope-scaled bias: a face nearly edge-on to the sun spans many depth units
       across one shadow texel and needs more room than a face square to it. */
    "            float bias = uSBias * (1.0 + 3.0 * (1.0 - clamp(ndl, 0.0, 1.0)));\n"
    /* THE PENUMBRA: twelve Poisson taps on a disc whose radius is the larger of the
       texel softness and the penumbra dial converted from world cells, with a fixed
       orientation because this pass has neither temporal accumulation nor a denoiser. The 3x3 grid it replaces reached 0.01 of a cell at
       4096 texels and drew every cliff's shadow as a polygon. */
    "            float rad = max(uSSoft, uSPen) * uSTexel;\n"
    /* No temporal accumulation or denoiser follows this pass. Rotating a sparse
       kernel independently at every pixel stamped salt-and-pepper onto vehicles
       and snow. Keep the same twelve-disc coverage with a stable orientation. */
    "            float ang = 0.0;\n"
    "            float ca = cos(ang), sa = sin(ang);\n"
    "            vec2 pd[12];\n"
    "            pd[0]=vec2(-0.326,-0.406); pd[1]=vec2(-0.840,-0.074); pd[2]=vec2(-0.696, 0.457); pd[3]=vec2(-0.203, 0.621);\n"
    "            pd[4]=vec2( 0.962,-0.195); pd[5]=vec2( 0.473,-0.480); pd[6]=vec2( 0.519, 0.767); pd[7]=vec2( 0.185,-0.893);\n"
    "            pd[8]=vec2( 0.507, 0.064); pd[9]=vec2( 0.896, 0.412); pd[10]=vec2(-0.322,-0.933); pd[11]=vec2(-0.792,-0.598);\n"
    "            float sum  = 0.0;\n"
    "            for (int i = 0; i < 12; i++) {\n"
    "                vec2 o = vec2(pd[i].x * ca - pd[i].y * sa, pd[i].x * sa + pd[i].y * ca) * rad;\n"
    "                float dz = texture2D(uShadow, s.xy + o).r;\n"
    "                float blocked = (s.z - bias > dz) ? 1.0 : 0.0;\n"
    "                if (uTerrainShadowOn == 1) {\n"
    "                    float td = texture2D(uTerrainShadow, s.xy + o).r;\n"
    "                    blocked = max(blocked, (s.z - bias > td) ? uTerrainStrength : 0.0);\n"
    "                }\n"
    "                sum += blocked;\n"
    "            }\n"
    "            sh = sum / 12.0;\n"
    /* A surface turned away from the sun is unlit whether or not anything stands
       between them. Without this the dark side of a building is as bright as the lit
       one and only the cast shadow reads, which looks like a decal rather than light. */
    /* Terrain's unlit face must follow the terrain dial too: it can dominate
       the cast map at max(), otherwise zero still leaves the whole cliff dark.
       Object and foliage faces retain their own sun shading. */
    "            float faceShade = 1.0 - smoothstep(-0.10, 0.30, ndl);\n"
    "            if (ground > 0.5 && uTerrainStrength != 1.0) faceShade *= uTerrainStrength;\n"
    "            if (uUnified == 0) sh = max(sh, faceShade);\n"
    "        }\n"
    /* ---- THE 3D SOLDIERS' OWN MAP -------------------------------------------------
       The same sun and the same test, from a map that holds nothing but the posed
       soldiers. Its softness is its own texel softness with a one texel floor and
       nothing more: the penumbra dial above is 0.08 of a cell, right for a cliff or a
       canopy and wider than a soldier's leg, and through it a man's shadow was a
       smudge. That is the reason for a second map at all, since one map cannot soften
       one kind of caster and not another. Folded in with max() like everything else in
       this block. Eight taps rather than twelve: the kernel is a texel or two wide. */
    "        if (uInfShOn == 1) {\n"
    "            vec4 ic = uInfSunVP * vec4(P + n * uInfNOff, 1.0);\n"
    "            vec3 is = (ic.xyz / ic.w) * 0.5 + 0.5;\n"
    "            if (is.x > 0.001 && is.x < 0.999 && is.y > 0.001 && is.y < 0.999 && is.z < 1.0) {\n"
    "                float indl = clamp(dot(n, -uSunDir), 0.0, 1.0);\n"
    "                float ib = uInfBias * (1.0 + 3.0 * (1.0 - indl));\n"
    "                float ia = 0.0;\n"
    "                float ica = cos(ia), isa = sin(ia);\n"
    "                float isum = 0.0;\n"
    "                for (int k = 0; k < 8; k++) {\n"
    "                    float a = float(k) * 0.785398 + 0.39;\n"
    "                    float r = (k < 4) ? 0.5 : 1.0;\n"
    "                    vec2 o = vec2(cos(a) * ica - sin(a) * isa, cos(a) * isa + sin(a) * ica) * r * uInfRad;\n"
    "                    float dz = texture2D(uInfShadow, is.xy + o).r;\n"
    "                    isum += (is.z - ib > dz) ? 1.0 : 0.0;\n"
    "                }\n"
    "                sh = max(sh, isum / 8.0);\n"
    "            }\n"
    "        }\n"
    /* ---- CONTACT SHADOWS ------------------------------------------------------------
       The shadow map is one 4096 square fitted to everything the camera can see, so a
       texel of it is several centimetres of world and its bias is tuned to stop a
       hillside shadowing itself. Both of those together mean it cannot draw the few
       pixels of darkness directly under a hull, and that darkness is most of what makes
       an object look like it is standing on the ground rather than hovering above it.
       This walks a short way from the surface toward the sun THROUGH THE DEPTH BUFFER
       and asks whether anything is in the way. It is screen space, so it only knows
       about what the camera can see, and it reaches a fraction of a cell -- which is
       exactly the range the shadow map is worst at and the range that matters here.

       INSIDE uShadowOn, so "sun shadows off" still means no sun shadows of any kind and
       the existing A/B keeps its meaning. OUTSIDE the in-bounds test above, so a pixel
       beyond the edge of the sun's box still gets one.

       FOLDED IN WITH max(), like the back-face term and the cloud deck, so it cannot
       double-darken what the shadow map already found: the darkest of the answers wins
       rather than the product of them.

       The midpoint samples are fixed, so two runs of one script are one picture. */
    /* ITS OWN ndl. The one above is declared inside the sun box's in-bounds branch,
       and this block deliberately sits outside that branch so a pixel beyond the edge
       of the box still gets a contact shadow. Reaching into the other scope is what
       made the whole light program fail to compile, which the chain reports and then
       carries on without -- so every frame came out looking untouched rather than
       broken. */
    "        float ctNdl = dot(n, -uSunDir);\n"
    "        if (uCtOn == 1 && ctNdl > 0.0) {\n"
    /* Fixed midpoints preserve the full ray length and sample count. A randomized
       first step followed by a binary any-hit test gave adjacent identical pixels
       unrelated full-strength shadows. */
    "            float j = 0.5;\n"
    "            vec3 planeN = dot(geometricN,n)>0.5 ? geometricN : n;\n"
    "            vec3 sp = P + planeN * uCtBias;\n"
    "            float occ = 0.0;\n"
    /* FOUR STEPS ARE READ TOGETHER, then judged in order: read inside the tests that
       follow, each step waited for the last one's two reads before asking for its own. */
    "            for (int b = 0; b < 4; b++) {\n"
    "            if (b * 4 >= uCtSteps) break;\n"
    "            vec4 ctP[4]; vec2 ctS[4]; float ctD[4]; vec4 ctG[4];\n"
    "            for (int k = 0; k < 4; k++) {\n"
    "                float t = (float(b * 4 + k) + j) / float(uCtSteps);\n"
    "                vec3  wp = sp - uSunDir * (t * uCtLen);\n"
    "                vec4  cp = uVP * vec4(wp, 1.0);\n"
    "                ctP[k] = vec4(wp, cp.w); ctS[k] = (cp.xy / cp.w) * 0.5 + 0.5;\n"
    "                ctD[k] = texture2D(uDepth, (floor(ctS[k]*uDepthSize)+0.5)/uDepthSize).r;\n"
    "                ctG[k] = texture2D(uGNorm, (floor((floor(ctS[k]*uDepthSize)+0.5)/uDepthSize * uGNormSize) + 0.5) / uGNormSize);\n"
    "            }\n"
    "            for (int k = 0; k < 4; k++) {\n"
    "                if (b * 4 + k >= uCtSteps) break;\n"
    "                vec3  wp = ctP[k].xyz;\n"
    "                if (ctP[k].w <= 0.0) continue;\n"
    "                vec2  suv = ctS[k];\n"
    "                if (suv.x < 0.0 || suv.x > 1.0 || suv.y < 0.0 || suv.y > 1.0) continue;\n"
    /* The nearest depth belongs to its texel centre, not the continuous ray UV.
       Reconstructing it at a different UV displaced flat panels off their plane. */
    "                suv = (floor(suv*uDepthSize)+0.5)/uDepthSize;\n"
    "                vec3 scene = fx_world(suv, min(ctD[k], 0.999989));\n"
    "                if (dot(scene-P,planeN) <= max(0.0005,pixelReach*0.25)) continue;\n"
    /* A 3D SOLDIER IS NOT A BLOCKER HERE. The thickness below is a hull's; a man is a
       seventh of a cell deep, and taking his silhouette as a 0.6 cell solid drew a
       hard-edged slab on the ground beside him. His own map above casts him. */
    /* Read at the texel's centre: the target is linearly filtered, and between a hull's
       0.35 and the empty 0 a blend passes through the soldier's band at every edge. */
    /* Vehicle self-shadowing comes from the sun map. Treating the nearest visible
       vehicle surface as a thick contact blocker overlaid a second, stippled copy of
       its seats and rails on its panels. Keep vehicle contact on ground and contact
       from other surface classes; reject only vehicle-to-vehicle screen-depth hits. */
    "                if (uGNormOn == 1) {\n"
    "                    float gc = ctG[k].a;\n"
    /* NOR A HEALTH BAR, A PIP ROW OR A WRENCH (fx_overlay_stamp): they stand in the
       world to be hidden by what is in front of them, not to shadow the ground. */
    "                    if (fx_overlay_is(ctG[k])) continue;\n"
    "                    if (uCtSkipInf == 1 && gc > 0.27 && gc < 0.33) continue;\n"
    "                    if (authoredVehicle > 0.5 && gc > 0.335 && gc < 0.355) continue;\n"
    /* NOR IS A CLOAKING VEHICLE: drawn as a screen door on its share of the pixels, any
       one of them on the march would shadow the ground as the whole tank does. It is
       marked one level under the vehicle class (EvhcGhostClass, evhc_mod.h). */
    "                    if (abs(gc - 86.0/255.0) < 0.0015 || abs(gc - 88.0/255.0) < 0.0015) continue;\n"
    "                }\n"
    /* THE THICKNESS TEST IS WHAT STOPS A SKYLINE SHADOWING THE WHOLE MAP. A depth
       buffer records a surface, not a solid, so a sample that lands far behind the
       recorded surface is behind a thin thing and must not count: without this every
       pixel under the horizon reads as occluded by the horizon. */
    "                float dz = length(scene - uCamPos) - length(wp - uCamPos);\n"
    "                float edge = max(0.002, pixelReach);\n"
    "                float hit = smoothstep(0.0005, edge+0.0005, -dz)\n"
    "                          * (1.0-smoothstep(max(0.0,uCtThick-edge),uCtThick,-dz));\n"
    "                occ = max(occ, hit);\n"
    "            } }\n"
    "            sh = max(sh, occ * uCtStrength);\n"
    "        }\n"
    "    }\n"
    /* Fill only object receivers. The same caster still makes its full shadow on the
       ground; this dial lifts the sun shadow on tree/structure surfaces themselves. */
    "    sh *= 1.0 - uObjectShadowFill * max(stc, foliage);\n"
    "\n"
    /* ---- the weather ----------------------------------------------------------------
       Where does the sun's ray through THIS pixel cross the cloud deck? Walk back from
       the surface point along -uSunDir until y reaches uCHeight, and read the mask
       there. That one step is the difference between a cloud shadow and a texture
       pasted onto the ground: sampled at P.xz a roof would carry a different piece of
       cloud from the ground it stands on, and the shadow would break at every wall.

       THE CLAMP ON dy IS NOT DEFENSIVE, it is a design limit. sun_el goes down to 8
       degrees, where 1/sin(el) is 7.2, and a 12-cell deck would then be sampled 86
       cells away from the pixel being shaded -- two and a half screens. The pattern
       stops being anchored to anything the player can see and simply swims. Holding
       the ray no shallower than about 14 degrees keeps the slide bounded; the cost is
       that at a very low sun the cloud shadows stop lengthening, which is a smaller
       lie than the alternative and is written down as one.

       This is a uniform branch, so the implicit derivative in texture2D below is taken
       by every fragment or by none. That is the rule the note above P and n is about,
       and it is why this block can afford to look like ordinary code. */
    "    float cl = 0.0;\n"
    "    if (uCloudOn == 1) {\n"
    "        float dy = max(-uSunDir.y, 0.25);\n"
    "        float t  = max(uCHeight - P.y, 0.0) / dy;\n"
    "        vec2  g  = P.xz - uSunDir.xz * t;\n"
    "        vec2  q  = vec2(dot(g, uCDir), dot(g, vec2(-uCDir.y, uCDir.x)))\n"
    "                   * uCInvScale;\n"
    "        q.x -= uCDrift;\n"
    "        float m = texture2D(uCloudTex, q).r;\n"
    "        cl = smoothstep(uCEdge - uCWidth, uCEdge + uCWidth, m);\n"
    /* A cloud cannot darken what the sun is not reaching in the first place. The
       shroud is drawn in the WORLD pass and writes no depth, so shrouded ground arrives
       here looking to the depth buffer exactly like ground: without this gate a cloud
       crossing the reveal edge modulates the fog's own grey and the fog appears to
       drift. Keyed on the scene's luminance, which costs nothing and is the same
       reasoning a real overcast follows. It does not close the case -- the 45% dark
       band over bright grass is still bright enough to shadow -- and the remainder is
       registered as a known gap rather than left to be discovered. */
    "        cl *= uUnified == 1 ? texture2D(uTerrainVisibility,(P.xz+0.5)/uTerrainVisSize).r : smoothstep(0.015,0.150,max(col.r,max(col.g,col.b)));\n"
    "    }\n"
    "\n"
    /* MAX, not a sum and not a product. Ground already inside a hard cast shadow does
       not get darker still when a cloud crosses it -- there is only so much sun to
       take away, and taking it twice is what makes stacked shadow terms read as dirt.
       One tint for both, for the same reason: they are the same sun. */
    /* THE SURFACE'S OWN COLOUR for the vehicles' lamps below, before the sun's shadow
       and the cloud take their share: a headlight lights the ground in a building's
       shadow as brightly as the ground in the sun. */
    /* LINEAR LIGHT: THE DECODE IS HERE. Everything above edits the surface's own colour
       (the terrain and structure grades, the rain's wetting) and stays in the space it
       was tuned in; from here on col is radiance whenever uLinOn is 1. */
    "    col = fx_lin_decode(col);\n"
    "    vec3 vlBase = col;\n"
    "    sh *= 1.0 - selfLit;\n"
    "    cl *= 1.0 - selfLit;\n"
    /* ON A STRUCTURE (STRUCTURES group) the same tint, taken apart into the two things
       it is: the shadow colour, tint, and what the sun adds above it where it reaches,
       (1 - a)(1 - tint), so that mix(1, tint, a) = tint + (1 - a)(1 - tint). Shade depth
       scales how far the shadow colour sits below white, sun strength scales what the
       sun adds above it; at 1 and 1 this is the line below. A self-lit pixel has a of
       zero and keeps its colour, as it does there. */
    "    float secondPower=stc>0.5?uSecondSunPower.x:vhc>0.5?uSecondSunPower.y:1.0;\n"
    "    vec3 treeSkyFill = vec3(0.0);\n"
    /* GTAO: the sky's share of this pixel's light, set by each branch below that can
       tell its sky from its sun. Occlusion hides sky, not sun, so that is the part GTAO
       darkens. 1 where a branch cannot separate the two: there it darkens all of it, as
       the hemisphere occlusion always did. */
    "#ifdef FX_GTAO\n"
    "    float gtaoAmb = 1.0;\n"
    "#endif\n"
    "    bool splitLight = uUnified == 1 && !rawStone && illumination.a > 0.19 && illumination.a < 0.45;\n"
    "    bool legacyLight = uUnified == 1 && illumination.a > 0.9;\n"
    "    if(uUnified == 1 && waterSurface > 0.5) {\n"
    "        float visibility=1.0-max(sh*uSStrength,cl*uCStrength);\n"
    "        if (uLinOn == 1) col *= fx_lin_gain(uTerrainAmbient*uSkyEnergy + uSunEnergy*max(dot(n,-uSunDir),0.0)*visibility\n"
    "                                    + (uSecondSunOn>0.5 ? uSecondSunEnergy*max(dot(n,-uSecondSunDir),0.0) : 0.0));\n"
    "        else {\n"
    "        col *= uTerrainAmbient*uSkyEnergy + uSunEnergy*max(dot(n,-uSunDir),0.0)*visibility;\n"
    "        if(uSecondSunOn>0.5) col+=vlBase*uSecondSunEnergy*max(dot(n,-uSecondSunDir),0.0);\n"
    "        }\n"
    "    } else if (splitLight && selfLit < 0.5) {\n"
    "        float visibility = 1.0 - max(sh*uSStrength,cl*uCStrength);\n"
    "        vec3 share = clamp(illumination.rgb,0.0,1.0);\n"
    "        float fillDial = stc > 0.5 ? max(0.0,2.0-uStLight.x) : vhc > 0.5 ? max(0.0,2.0-uVhLight.x) : 1.0;\n"
    "        float sunDial = stc > 0.5 ? uStLight.y : vhc > 0.5 ? uVhLight.y : 1.0;\n"
    "        vec3 attenuation = (1.0-share)*fillDial + share*visibility*sunDial;\n"
    "#ifdef FX_GTAO\n"
    "        gtaoAmb = gtao_share((1.0-share)*fillDial, attenuation);\n"
    "#endif\n"
    "        col *= fx_lin_gain(illumination.a < 0.31 ? pow(max(attenuation,vec3(0.0)),vec3(1.0/2.2)) : attenuation);\n"
    "    } else if (uUnified == 1 && ground < 0.5 && !legacyLight && selfLit < 0.5) {\n"
    "        // Native primitive-colour faces have no separable baked shade. Treat their colour as reflectance.\n"
    "        float visibility=1.0-max(sh*uSStrength,cl*uCStrength);\n"
    "        if (uLinOn == 1) col *= fx_lin_gain(uReAmb*uSkyEnergy*(0.6+0.4*max(n.y,0.0)) + uReSun*uSunEnergy*max(dot(n,-uSunDir),0.0)*visibility\n"
    "                                    + (uSecondSunOn>0.5 ? uReSun*uSecondSunEnergy*secondPower*max(dot(n,-uSecondSunDir),0.0) : 0.0));\n"
    "        else {\n"
    "        col *= uReAmb*uSkyEnergy*(0.6+0.4*max(n.y,0.0)) + uReSun*uSunEnergy*max(dot(n,-uSunDir),0.0)*visibility;\n"
    "        if(uSecondSunOn>0.5) col+=vlBase*uReSun*uSecondSunEnergy*secondPower*max(dot(n,-uSecondSunDir),0.0);\n"
    "        }\n"
    "#ifdef FX_GTAO\n"
    "        {\n"
    "            float gSky = uReAmb*uSkyEnergy*(0.6+0.4*max(n.y,0.0));\n"
    "            float gSun = uReSun*uSunEnergy*max(dot(n,-uSunDir),0.0)*visibility;\n"
    "            gSun += uSecondSunOn*uReSun*uSecondSunEnergy*secondPower*max(dot(n,-uSecondSunDir),0.0);\n"
    "            gtaoAmb = gtao_share(vec3(gSky), vec3(gSky + gSun));\n"
    "        }\n"
    "#endif\n"
    /* GROUND BOUNCE: the same change to the lower half as the relight below makes, on the
       sky converted the same way. */
    "#ifdef BOUNCE_LINEAR\n"
    "        col += vlBase*fx_lin_gain(uReAmb*uSkyEnergy)*bounce_lower(P, n, cl*uCStrength);\n"
    "#elif defined(BOUNCE_LIGHT)\n"
    "        col += vlBase*(uReAmb*uSkyEnergy)*bounce_lower(P, n, cl*uCStrength);\n"
    "#endif\n"
    /* GROUND BOUNCE UNDER GTAO: the bounce is indirect light, the same kind as the sky's
       fill, so the occlusion takes it with the sky's share (gtao_share_bounce); the sun's
       share stays under uGtaoDirect alone. Units: the light this face was multiplied by,
       and the bounce in the same terms (a ratio of the encoded colour in the gamma
       build, radiance in the linear one). */
    "#if defined(FX_GTAO) && defined(BOUNCE_LIGHT)\n"
    "        {\n"
    "            float gT = uReAmb*uSkyEnergy*(0.6+0.4*max(n.y,0.0)) + uReSun*uSunEnergy*max(dot(n,-uSunDir),0.0)*visibility\n"
    "                     + uSecondSunOn*uReSun*uSecondSunEnergy*secondPower*max(dot(n,-uSecondSunDir),0.0);\n"
    "#ifdef BOUNCE_LINEAR\n"
    "            gtaoAmb = gtao_share_bounce(gtaoAmb, fx_lin_gain(gT), fx_lin_gain(uReAmb*uSkyEnergy)*bounce_lower(P, n, cl*uCStrength));\n"
    "#else\n"
    "            gtaoAmb = gtao_share_bounce(gtaoAmb, gT, (uReAmb*uSkyEnergy)*bounce_lower(P, n, cl*uCStrength));\n"
    "#endif\n"
    "        }\n"
    "#endif\n"
    "    } else if (uUnified == 1 && (ground > 0.5 || legacyLight)) {\n"
    "        // Direct visibility is consumed once by the terrain/legacy BRDF below.\n"
    "    } else\n"
    "    if (stc > 0.5 && selfLit < 0.5 && (uStLight.x != 1.0 || uStLight.y != 1.0)) {\n"
    "        float a = max(sh * uSStrength, cl * uCStrength);\n"
    "        vec3 shc = max(vec3(1.0) - uStLight.x * (vec3(1.0) - uSTint), vec3(0.0));\n"
    "        col *= fx_lin_gain(shc + uStLight.y * (1.0 - a) * (vec3(1.0) - shc));\n"
    "    } else\n"
    "    if (vhc > 0.5 && selfLit < 0.5 && (uVhLight.x != 1.0 || uVhLight.y != 1.0)) {\n"
    "        float a = max(sh * uSStrength, cl * uCStrength);\n"
    "        vec3 shc = max(vec3(1.0) - uVhLight.x * (vec3(1.0) - uSTint), vec3(0.0));\n"
    "        col *= fx_lin_gain(shc + uVhLight.y * (1.0 - a) * (vec3(1.0) - shc));\n"
    "    } else\n"
    "    col *= fx_lin_gain(mix(vec3(1.0), uSTint, max(sh * uSStrength, cl * uCStrength)));\n"
    /* ONE SUN: the ground's slope shading, once, per pixel, from the smooth normal, and
       normalised to level ground so a flat field keeps exactly the brightness it had
       (the host drew it at the flat baked shade). Capped at 1.35 so a slope turned
       into the sun brightens a little and never blows out; the far side falls to the
       sun_floor dial, and the shadow tint does the rest.

       THAT FLOOR WAS 0.25 AND READ AS BLACK. A slope facing away is shaded twice for one
       geometric fact -- the shadow pass tints it as well, with nothing casting -- and the
       product landed near a tenth of level brightness before occlusion and the grade's
       black point finished it off. Nothing else in the chain has an ambient floor, so
       this literal was the whole of it, and it is a dial now. */
    "    if ((uSunLambert == 1 || uUnified == 1) && ground > 0.5) {\n"
    "        float flatL = max(-uSunDir.y, 0.05);\n"
    "        float lam = clamp(dot(n, -uSunDir), 0.0, 1.0) / flatL;\n"
    /* Scale only the shaded side. Sun-facing slopes keep their existing boost,
       and neutral skips the interpolation to preserve the original pixels. */
    "        float slopeLight = clamp(lam, uSunFloor, 1.35);\n"
    "        if (slopeLight < 1.0 && uTerrainStrength != 1.0)\n"
    "            slopeLight = mix(1.0, slopeLight, uTerrainStrength);\n"
    "        if (uUnified == 1) {\n"
    "            float visibility = 1.0-max(sh*uSStrength,cl*uCStrength);\n"
    "            float sky = uTerrainAmbient*uSkyEnergy*(0.65+0.35*max(n.y,0.0));\n"
    "            float direct = uSunEnergy*max(dot(n,-uSunDir),0.0)*visibility;\n"
    "            if(uSecondSunOn>0.5) direct+=uSecondSunEnergy*max(dot(n,-uSecondSunDir),0.0);\n"
    "            slopeLight = sky+direct;\n"
    "#ifdef FX_GTAO\n"
    "            gtaoAmb = gtao_share(vec3(sky), vec3(sky+direct));\n"
    "#endif\n"
    "        }\n"
    /* A SUN-FACING SLOPE OF PALE GROUND KEEPS ITS PAINTING (uSlopeWhite > 0, Red Alert's
       ground only). Snow on level ground already sits a little under the level the grade
       turns into white, so 1.35 times more on a slope went straight through it and the
       grade clipped broad hillsides to flat white with no texture left. The extra light
       here rolls off into the headroom that is actually left: uSlopeWhite is the value
       this buffer may reach before the grade clips (fx_grade_white_in), and above
       uSlopeKnee of it the boost bends towards that level without reaching it, the way
       the highlight rolloff bends the finished picture. Never darker than the same
       ground lying level; one factor on all three channels, so the hue stays; and below
       the knee nothing moves, so darker ground lights as before. The unified branch
       supplies its final sky/direct factor first, so it cannot overwrite this bound. */
    "        if (uSlopeWhite > 0.0 && slopeLight > 1.0) {\n"
    "            vec3 cs = fx_lin_encode(col);\n"
    "            float m0 = max(cs.r, max(cs.g, cs.b));\n"
    "            float k = max(m0, uSlopeKnee * uSlopeWhite);\n"
    "            float m1 = m0 * slopeLight;\n"
    "            if (m1 > k) {\n"
    "                float s = uSlopeWhite - k;\n"
    "                slopeLight = s > 1e-4 ? (k + s * (1.0 - exp(-(m1 - k) / s))) / max(m0, 1e-4) : 1.0;\n"
    "            }\n"
    "        }\n"
    /* GROUND MATERIALS (ground_material_glsl.h): snow, wet shore, sand and grass each
       lit as that material, in place of the plain multiply below. Rock, gravel and the
       stone materials pass in as stone: they keep their own dielectric response further
       down and take only the snow map's sky, so a snowfield crossing the class edge
       stays one surface. */
    "        if (uGmOn == 1 && uUnified == 1)\n"
    "            col = gm_ground(col, slopeLight, P, n, relG, sh, cl, pixelReach,\n"
    "                            smoothstep(0.85, 0.97, dot(geometricN, n)),\n"
    "                            max(max(rock, gravel), rawStone ? 1.0 : 0.0));\n"
    "        else\n"
    "        col *= fx_lin_gain(slopeLight);\n"
    "    }\n"
    /* Dry cliffs and damp gravel share dielectric lighting. The gravel alpha band
       carries its authored roughness: compacted wet ruts are smoother, while loose
       stones keep a broad response. Its per-pixel normal reaches this same pass. */
    "    bool stoneSpec = rawStone && uSpecOn==1 && texture2D(uSpecMap,uv).a>0.5;\n"
    "    if ((rock > 0.5 || gravel > 0.5) && !stoneSpec) {\n"
    "        float roughness = gravel > 0.5 ? clamp((gn.a-0.76)/0.06,0.48,0.82) : (rawStone ? 0.48+0.42*clamp((gn.a-0.861)/0.028,0.0,1.0) : 0.82);\n"
    "        const float metallic = 0.0;\n"
    "        vec3 V = normalize(uCamPos - P), L = -uSunDir, H = normalize(V + L);\n"
    "        float NoL = max(dot(n,L),0.0), NoV = max(dot(n,V),0.001), NoH = max(dot(n,H),0.0);\n"
    "        float VoH = max(dot(V,H),0.0);\n"
    "        float a = roughness*roughness, a2 = a*a;\n"
    "        float den = NoH*NoH*(a2-1.0)+1.0;\n"
    "        float D = a2/max(3.14159265*den*den,0.00001);\n"
    "        float k = (roughness+1.0)*(roughness+1.0)*0.125;\n"
    "        float G = (NoL/(NoL*(1.0-k)+k))*(NoV/(NoV*(1.0-k)+k));\n"
    "        vec3 F0 = mix(vec3(mix(0.04,0.055,gravel)), col, metallic);\n"
    "        vec3 F = F0+(1.0-F0)*pow(1.0-VoH,5.0);\n"
    "        float sunlit = 1.0-max(sh*uSStrength,cl*uCStrength);\n"
    "        col = fx_lin_add(col, (uUnified == 1 ? uSunEnergy : 1.0)*max(rock,gravel)*F*D*G*NoL*sunlit/max(4.0*NoL*NoV,0.001));\n"
    "    }\n"
    "\n"
    /* ---- THE RELIGHT: the cartridge's own art, lit by this sun ---------------------
       Everything above this point darkens or adds to a colour the world pass already
       finished. For a cartridge mesh that colour is the texture multiplied by the
       Nintendo 64's baked vertex shade, and no amount of darkening turns a 1995 bake
       into a light that answers a dial. This replaces it.

           albedo = colour / bakedShade            (the bake target holds the shade)
           colour = albedo x BRDF(sun, sky, this surface)

       The albedo recovered that way is exactly what the requirement asked for: the
       asset's own texture as a flat base colour, with roughness and metalness as
       constants off two dials rather than per-texel maps the cartridge never had.

       WHAT IT DELIBERATELY DOES NOT TOUCH. Alpha in the bake target is 1 only where a
       TEXTURED MESH TRIANGLE drew. Terrain, sprites, water, decals, the shroud and
       every effect leave it zero and fall through with the picture they already had, so
       this cannot erase the things composited over the world -- which is the failure
       that makes a naive deferred pass unshippable in this renderer.

       THE DIVISION IS FLOORED, not because of a corner case but because the shade goes
       to almost nothing in the cartridge's own deep shadow, and dividing by almost
       nothing turns film grain into a supernova.

       THE NORMAL IS THE RECONSTRUCTED ONE. A pack vertex carries no normal and none can
       be decoded, but cross(dFdx(P), dFdy(P)) is the exact face normal of a flat
       triangle, and a cartridge hull is a few dozen flat plates. So the hull comes out
       FACETED, which is a fidelity ceiling and is registered as one. */
    /* THE MATERIALS (pbr_glsl.h): what the relight below hands on to the specular step
       after the occlusion, for the pixels it lit as a material. */
    "    bool pbrDone = false; vec3 pbrSun = vec3(0.0), pbrSky = vec3(0.0);\n"
    "    float pbrNoV = 1.0, pbrRough = 1.0, pbrGate = 0.0;\n"
    /* and what the material is, for the flash glints further down */
    "    float pbrMetal = 0.0, pbrF0 = 0.04; bool pbrMapped = false;\n"
    /* THE VEHICLE DIALS THIS RELIGHT APPLIES (shade depth, sun strength): Tiberian Dawn's
       remastered vehicles were tuned under them. Red Alert's joined this relight only to
       take the reflections and the headlight glints; the dials, tuned on Tiberian Dawn's
       art, never lit them, and taking them (sun 0.68) left a red seat's tanks about a
       third darker and their red at 0.39 of the N64 look's chroma against 0.52 before.
       So under Red Alert they stay at 1 here and the vehicles keep the light they had.
       The structure dials (shade 1.32, sun 0.61) left Red Alert's buildings about 8 per
       cent darker the same way, so they stay at 1 for its buildings too. */
    "    vec2 vhRelit = uVhRelitPlain == 1 ? vec2(1.0) : uVhLight.xy;\n"
    "    vec2 stRelit = uVhRelitPlain == 1 ? vec2(1.0) : uStLight.xy;\n"
    "    if (uBakeOn == 1) {\n"
    "        vec4 bk = uUnified == 1 ? illumination : texture2D(uBake, uv);\n"
    "        if (bk.a > 0.9 && selfLit < 0.5 && !rawStone) {\n"
    "            vec3 shade = max(bk.rgb, vec3(uReFloor));\n"
    "            vec3 V2    = normalize(uCamPos - P);\n"
    "            vec3 L2    = -uSunDir;\n"
    "            vec3 H2    = normalize(L2 + V2);\n"
    "            float NoL2 = max(dot(n, L2), 0.0);\n"
    "            float NoV2 = max(dot(n, V2), 1e-4);\n"
    "            float NoH2 = max(dot(n, H2), 0.0);\n"
    "            float VoH2 = max(dot(V2, H2), 0.0);\n"
    "            float a2   = max(uReRough * uReRough, 1e-4);\n"
    "            float dd   = NoH2 * NoH2 * (a2 * a2 - 1.0) + 1.0;\n"
    "            float D2   = (a2 * a2) / max(3.14159265 * dd * dd, 1e-7);\n"
    "            float gv2  = NoL2 * sqrt(NoV2 * NoV2 * (1.0 - a2 * a2) + a2 * a2);\n"
    "            float gl2  = NoV2 * sqrt(NoL2 * NoL2 * (1.0 - a2 * a2) + a2 * a2);\n"
    "            float Vs   = 0.5 / max(gv2 + gl2, 1e-6);\n"
    "            float F2   = 0.04 + 0.96 * pow(1.0 - VoH2, 5.0);\n"
    /* The sun arrives already shadowed: sh is what the shadow map, the contact march,
       the cloud deck and the back-face term between them decided, so a relit hull sits
       in the same shadow as the ground it stands on rather than in one of its own. */
    "            float sun2 = (1.0 - sh * uSStrength);\n"
    "            float lnew = uReSun * NoL2 * sun2\n"
    "                       + uReAmb * (0.6 + 0.4 * n.y)\n"
    "                       + F2 * D2 * Vs * NoL2 * sun2 * uReSpec;\n"
    "#ifdef FX_GTAO\n"
    "            gtaoAmb = gtao_share(vec3(uReAmb * (0.6 + 0.4 * n.y)), vec3(lnew));\n"
    "#endif\n"
    /* A RATIO, NOT A REPLACEMENT, and that is the whole reason this works at all.
       The colour in the buffer is gamma encoded -- nothing in the world pass
       linearises anything -- so computing a linear radiance here and writing it back
       crushes the picture: measured, it took this frame's buildings to near black.
       Dividing the console's own shade out and multiplying a new one in leaves the
       encoding on both sides of the division, where it cancels. What changes is
       WHERE THE LIGHT COMES FROM, which is the entire point; what does not change is
       the colour space the frame is in.
       Clamped, because the baked shade goes to almost nothing in the cartridge's own
       deep shadow and a ratio against almost nothing is how grain becomes a supernova. */
    "#ifdef BOUNCE_LIGHT\n"
    "            vec3 bounceAdd = vec3(0.0);\n"
    "#endif\n"
    "            if (uUnified == 1) {\n"
    "                float visibility = 1.0-max(sh*uSStrength,cl*uCStrength);\n"
    "                float skyDial = stc > 0.5 ? max(0.0,2.0-stRelit.x) : vhc > 0.5 ? max(0.0,2.0-vhRelit.x) : 1.0;\n"
    "                float sunDial = stc > 0.5 ? stRelit.y : vhc > 0.5 ? vhRelit.y : 1.0;\n"
    "                lnew = uReAmb*uSkyEnergy*(0.6+0.4*n.y)*skyDial\n"
    "                    + uSunEnergy*visibility*sunDial*(uReSun*NoL2+F2*D2*Vs*NoL2*uReSpec);\n"
    /* GROUND BOUNCE. 0.6 + 0.4 n.y above is a sky of 1 over the upper half and a grey
       ground of 0.2 under the lower; this swaps that grey for the ground's own light,
       on the same sky dial, so a structure's shade depth still governs all of its fill.
       With linear light on, that sky is the tuned one converted to radiance, as every
       tuned factor is, and the ground's share measured against it is radiance too. */
    "#ifdef BOUNCE_LINEAR\n"
    "                bounceAdd = bounce_lower(P, n, cl*uCStrength) * fx_lin_gain(uReAmb*uSkyEnergy*skyDial);\n"
    "#elif defined(BOUNCE_LIGHT)\n"
    "                bounceAdd = bounce_lower(P, n, cl*uCStrength) * (uReAmb*uSkyEnergy*skyDial);\n"
    "#endif\n"
    "                if(uSecondSunOn>0.5) {\n"
    "                    vec3 Ls=-uSecondSunDir,Hs=normalize(Ls+V2);\n"
    "                    float nl=max(dot(n,Ls),0.0),nh=max(dot(n,Hs),0.0),vh=max(dot(V2,Hs),0.0);\n"
    "                    float ds=nh*nh*(a2*a2-1.0)+1.0;\n"
    "                    float D=(a2*a2)/max(3.14159265*ds*ds,1e-7);\n"
    "                    float vis=0.5/max(nl*sqrt(NoV2*NoV2*(1.0-a2*a2)+a2*a2)+NoV2*sqrt(nl*nl*(1.0-a2*a2)+a2*a2),1e-6);\n"
    "                    float F=0.04+0.96*pow(1.0-vh,5.0);\n"
    "                    lnew+=uSecondSunEnergy*secondPower*sunDial*(uReSun*nl+F*D*vis*nl*uReSpec);\n"
    "                }\n"
    "#ifdef FX_GTAO\n"
    "                gtaoAmb = gtao_share(vec3(uReAmb*uSkyEnergy*(0.6+0.4*n.y)*skyDial), vec3(lnew));\n"
    "#endif\n"
    "            }\n"
    /* Current remastered trees use this legacy-shade-removal path, not TREE_FS.
       Add reflected sky light in their shaded regions, before the display grade.
       Keep this minimum indirect contribution outside screen-space AO so packed
       branches cannot reduce the control to zero. It neither removes casters nor
       restores sunlight: no sky energy means no fill, and source/shroud colour
       remains multiplicative. The legacy bushes' separate shader is unchanged. */
    "            if (uUnified == 1 && foliage > 0.5 && uTreeShadowFill > 0.0) {\n"
    "                float shaded = uSunEnergy > 0.0 ? 1.0-clamp(NoL2*(1.0-max(sh*uSStrength,cl*uCStrength)),0.0,1.0) : 1.0;\n"
    "                treeSkyFill = fx_lin_encode(col) * clamp(vec3(uSkyEnergy*uTreeShadowFill*shaded*texture2D(uTerrainVisibility,(P.xz+0.5)/uTerrainVisSize).r)/shade,vec3(0.0),vec3(uReClamp));\n"
    "            }\n"
    "            vec3 ratio = vec3(lnew) / shade;\n"
    /* ---- BUILDING AND VEHICLE MATERIALS (pbr_glsl.h) ----------------------------------
       The same relight, as a material. The diffuse is today's ratio without the old
       lobe, decoded, with the fill's share of it taking the sky's hue and a metal's
       share taken away; the sun's lobe and the sky's reflection are worked out here
       and added after the occlusion, where the occlusion can hold the reflection out
       of the creases. Only what the normal target names a building or a vehicle (a
       remastered one by its own normals, a cartridge one by the structure and vehicle
       groups' marks): foliage, props and fields keep the relight they had.
       Named by class band, not by the normal target's general object test: that test
       also takes the crates, haystack fields, wrecks and ore (0.36) and Red Alert's
       indoor walls, which are not buildings or vehicles and keep the old relight.

       WITH LINEAR LIGHT ON, col is already radiance here, and the material is the same
       material read through the same conversion the plain relight below uses: the
       diffuse is the colour times the converted light over the decoded shade (which at
       uLinK 2.2 is exactly the gamma figure decoded), the lobes are added to it with no
       decode and no encode, and what the material and the gate read as a display value
       (albG, the luminance gate) is the encoded colour, so both see the numbers they
       were tuned on. With it off, every line below is the gamma model as it was. */
    "            bool pbrBody = stc > 0.5 || vhc > 0.5\n"
    "                        || (uGNormOn == 1 && materialClass > 0.365 && materialClass < 0.395)\n"
    "                        || (uGNormOn == 1 && materialClass > 0.335 && materialClass < 0.355);\n"
    "            if (uPbrOn == 1 && uUnified == 1 && foliage < 0.5 && pbrBody) {\n"
    "                float visP = 1.0-max(sh*uSStrength,cl*uCStrength);\n"
    "                float skyP = stc > 0.5 ? max(0.0,2.0-stRelit.x) : vhc > 0.5 ? max(0.0,2.0-vhRelit.x) : 1.0;\n"
    "                float sunP = stc > 0.5 ? stRelit.y : vhc > 0.5 ? vhRelit.y : 1.0;\n"
    "                float ambUp = uReAmb*uSkyEnergy*skyP;\n"
    "                float lAmb = ambUp*(0.6+0.4*n.y);\n"
    "                float lSun = uSunEnergy*visP*sunP*uReSun*NoL2;\n"
    "                vec3 colG = fx_lin_encode(col);\n"
    "                vec3 albG = min(colG / shade, vec3(1.0));\n"
    "                float sheen;\n"
    "                vec4 mat = pbr_material(uv, albG, sheen);\n"
    /* A SURFACE NO MAP DESCRIBES (a cartridge mesh, a wall, a model without a .spec)
       keeps today's light whole, the old lobe and relight_spec with it: nothing says
       what it is made of, so it gains only the sky's colour in its fill. A mapped
       surface's diffuse is that light without the old lobe; its own lobes follow. */
    "                float lDiff = lnew;\n"
    "                if (mat.w > 0.5) {\n"
    "                    lDiff = lAmb + lSun;\n"
    "                    if (uSecondSunOn > 0.5) lDiff += uSecondSunEnergy*secondPower*sunP*uReSun*max(dot(n,-uSecondSunDir),0.0);\n"
    "                }\n"
    /* The reflection's level from the scene's own sky and sun, not from the structure
       and vehicle groups' shade and sun dials: those say how dark a shaded side is
       painted, and a mirror does not see its own shaded side, it sees the sky. */
    "                float skyUp = uReAmb*uSkyEnergy;\n"
    "                vec3 E = pbr_irradiance(lDiff, lAmb, lSun, skyUp, skyUp + uSunEnergy*uReSun*max(-uSunDir.y,0.0));\n"
    "                float ambShare = clamp(lAmb / max(lDiff, 1e-4), 0.0, 1.0);\n"
    "                vec3 hue = vec3(1.0 - ambShare) + pbr_sky_hue(n) * ambShare;\n"
    "                vec3 diffL;\n"
    /* GROUND BOUNCE ON A MATERIAL: the bounce swaps the hemisphere's grey ground for the
       ground's own light, which is the lower half of lAmb, so it joins the diffuse here in
       the units the plain relight below gives it, and is not counted again anywhere else.
       It takes no share of the sky's hue: ambShare is measured against the light with the
       bounce in it. */
    "#ifdef BOUNCE_LINEAR\n"
    "                diffL = col * clamp((vec3(fx_lin_gain(lDiff)) + bounceAdd) / fx_lin_decode(shade), vec3(0.0), vec3(fx_lin_gain(uReClamp)));\n"
    "                float bncL = dot(max(bounceAdd, vec3(0.0)), vec3(0.2126, 0.7152, 0.0722));\n"
    "                ambShare *= fx_lin_gain(lDiff) / max(fx_lin_gain(lDiff) + bncL, 1e-4);\n"
    "                hue = vec3(1.0 - ambShare) + pbr_sky_hue(n) * ambShare;\n"
    "#elif defined(BOUNCE_LIGHT)\n"
    "                diffL = pbr_to_linear(col * clamp((vec3(lDiff) + bounceAdd) / shade, vec3(0.0), vec3(uReClamp)));\n"
    "                float bncL = dot(max(bounceAdd, vec3(0.0)), vec3(0.2126, 0.7152, 0.0722));\n"
    "                ambShare *= lDiff / max(lDiff + bncL, 1e-4);\n"
    "                hue = vec3(1.0 - ambShare) + pbr_sky_hue(n) * ambShare;\n"
    "#else\n"
    "                if (uLinOn == 1)\n"
    "                    diffL = col * clamp(vec3(fx_lin_gain(lDiff)) / fx_lin_decode(shade), vec3(0.0), vec3(fx_lin_gain(uReClamp)));\n"
    "                else\n"
    "                    diffL = pbr_to_linear(col * clamp(vec3(lDiff) / shade, vec3(0.0), vec3(uReClamp)));\n"
    "#endif\n"
    /* GTAO ON A MATERIAL: the occlusion's sky share is the material's own fill over the
       material's own diffuse light (lDiff, which leaves out the old lobe that lnew
       carries), plus the bounce where it is built in. */
    "#ifdef FX_GTAO\n"
    "                gtaoAmb = gtao_share(vec3(lAmb), vec3(lDiff));\n"
    "#if defined(BOUNCE_LINEAR)\n"
    "                gtaoAmb = gtao_share_bounce(gtaoAmb, fx_lin_gain(lDiff), bounceAdd);\n"
    "#elif defined(BOUNCE_LIGHT)\n"
    "                gtaoAmb = gtao_share_bounce(gtaoAmb, lDiff, bounceAdd);\n"
    "#endif\n"
    "#endif\n"
    "                if (mat.w > 0.5) {\n"
    /* A METAL'S REFLECTANCE IS ITS PAINTED VALUE, not that value decoded. The remasters'
       steel was painted to look right as a lit diffuse surface, a mid grey, and decoded
       that is a reflectance of 0.2, a third of what steel, zinc or aluminium actually
       reflect (0.55 to 0.9); read as it is displayed it lands in that range. */
    "                    vec3 f0 = mix(vec3(mat.z), albG, mat.y);ssrF0=f0;\n"
    /* THE UPRIGHT SHEEN (the map's blue; Red Alert's steel drums): the sun lobe widens
       toward a broad one and gains weight, as the old lobe did, so a round upright side
       still catches a highlight at the game camera's steep half vector. The lobe takes
       the sun's warm white the old highlight took: the light pass's sun has no colour of
       its own, and a pure white lobe on yellow paint read as a cold film. */
    "                    float rs =mix(mat.x, max(mat.x, 0.6), sheen);\n"
    "                    pbrSun = pbr_fresnel(f0, VoH2) * (pbr_ggx(NoH2, rs * rs) * pbr_vis(NoV2, NoL2, rs * rs) * 3.14159265 * E.y)\n"
    "                           * (vec3(1.0, 0.96, 0.88) * (uPbrSun * uSpecSun * (1.0 + 3.0 * sheen)));\n"
    "                    float wSky = mix(pbr_sheen_weight(mat.x), 1.0, mat.y);\n"
    "                    pbrSky = pbr_sky_radiance(reflect(-V2, n), mat.x) * pbr_env_spec(f0, mat.x, NoV2)\n"
    "                           * (E.z * uPbrDial.z * uSpecSky * wSky);\n"
    "                    float cavity = pbr_cavity(albG, mat.x);\n"
    "                    pbrSun *= cavity; pbrSky *= cavity;ssrEnvWeight=E.z*uPbrDial.z*uSpecSky*wSky*cavity;\n"
    /* What a dielectric reflects is not also scattered: the share of the reflection
       that is added comes off the diffuse, so a glossy texel keeps its brightness and
       gains direction instead of light. A metal has no diffuse to take it from. */
    "                    float keep = (1.0 - mat.y) * (1.0 - pbr_sheen_weight(mat.x) * pbr_env_spec(vec3(mat.z), mat.x, NoV2).x);\n"
    "                    diffL *= keep;\n"
    "                }\n"
    "                pbrNoV = NoV2; pbrRough = mat.x;\n"
    "                pbrMetal = mat.y; pbrF0 = mat.z; pbrMapped = mat.w > 0.5;\n"
    /* Gated on the scene's own luminance as the other added terms are, so a hull under
       the shroud's black takes no highlight. */
    "                pbrGate = smoothstep(0.015, 0.150, max(colG.r, max(colG.g, colG.b)));\n"
    "                col = uLinOn == 1 ? diffL * hue : pbr_to_display(diffL * hue);\n"
    "                pbrDone = true;\n"
    "            } else {\n"
    /* GROUND BOUNCE: divided by the same baked shade as the light it joins. */
    "#if defined(BOUNCE_LIGHT) && !defined(BOUNCE_LINEAR)\n"
    "                ratio += bounceAdd / shade;\n"
    "#endif\n"
    /* LINEAR LIGHT: the same ratio in radiance. The colour was decoded, so the shade it
       is divided by is decoded too, and the new light is the tuned factor converted as
       every other one is; at uLinK 2.2 this is the gamma ratio raised to that power. */
    "                if (uLinOn == 1) ratio = vec3(fx_lin_gain(lnew)) / fx_lin_decode(shade);\n"
    /* GROUND BOUNCE with linear light: bounceAdd is radiance, so it joins the linear
       ratio, over the decoded shade. */
    "#ifdef BOUNCE_LINEAR\n"
    "                ratio += bounceAdd / fx_lin_decode(shade);\n"
    "#endif\n"
    "                col *= clamp(ratio, vec3(0.0), vec3(fx_lin_gain(uReClamp)));\n"
    /* GROUND BOUNCE UNDER GTAO: the bounce joins the sky's share of what the occlusion
       takes, in the units it joined the ratio in. */
    "#if defined(FX_GTAO) && defined(BOUNCE_LINEAR)\n"
    "                gtaoAmb = gtao_share_bounce(gtaoAmb, fx_lin_gain(lnew), bounceAdd);\n"
    "#elif defined(FX_GTAO) && defined(BOUNCE_LIGHT)\n"
    "                gtaoAmb = gtao_share_bounce(gtaoAmb, lnew, bounceAdd);\n"
    "#endif\n"
    "            }\n"
    "        }\n"
    "    }\n"
    /* Original tree cards have baked art but no separable illumination target. */
    "    if(uUnified==1 && cartTree && !legacyLight && uTreeShadowFill>0.0) {\n"
    "        float shaded=1.0-clamp(max(dot(n,-uSunDir),0.0)*(1.0-max(sh*uSStrength,cl*uCStrength)),0.0,1.0);\n"
    "        treeSkyFill=fx_lin_encode(col)*uSkyEnergy*uTreeShadowFill*shaded;\n"
    "    }\n"
    /* ---- occlusion ---- */
    "    float ao = 1.0;\n"
    /* GTAO (the FX_GTAO build): the visibility its own pass found and blurred, read at
       this texel, in place of the hemisphere occlusion. The strength is an exponent
       rather than a scale, so a deep crease darkens towards black without reaching it.
       Everything that weighs it is a factor on that exponent: the intensity, the class
       weights (ground, hull, canopy), the STRUCTURES and VEHICLES groups' occlusion
       dials, and GTAO's own weights for vehicles, structures, canopies and the remaining
       modelled objects (props, soldiers, ore, indoor walls) in uGtaoClass. GTAO has its
       own weights because the two methods do not darken the classes in the same
       proportion, so the weights the theaters were tuned with do not carry over one for
       one (fx_defaults has the measured balance). The groups' dials scaled the old
       method's darkening rather than an exponent, which at their usual setting of 2 took
       any visibility under a half straight to black; as factors on an exponent they
       deepen a crease without flattening it. An exponent of zero (any of those dials at
       0) is no occlusion, settled here because pow(0, 0) is undefined in GLSL. */
    "#ifdef FX_GTAO\n"
    "    {\n"
    "        float gv = texture2D(uGtaoTex, (floor(uv * uDepthSize) + 0.5) / uDepthSize).r;\n"
    "        float gk = uGtaoStrength * uAoIntensity\n"
    "                 * mix(mix(mix(1.0, uAoObject, object), uAoFoliage, foliage), uAoGround, ground);\n"
    "        if (stc > 0.5) gk *= uStLight.w * uGtaoClass.y;\n"
    "        if (vhc > 0.5) gk *= uVhLight.w * uGtaoClass.x;\n"
    "        if (foliage > 0.5) gk *= uGtaoClass.z;\n"
    "        if (object > 0.5 && stc < 0.5 && vhc < 0.5) gk *= uGtaoClass.w;\n"
    "        ao = gk > 0.0 ? pow(clamp(gv, 1e-4, 1.0), gk) : 1.0;\n"
    "    }\n"
    "#else\n"
    "    if (uAoOn == 1) {\n"
    "        vec3 t = abs(n.y) < 0.99 ? normalize(cross(vec3(0.0,1.0,0.0), n))\n"
    "                                 : vec3(1.0,0.0,0.0);\n"
    "        vec3 b = cross(n, t);\n"
    /* Fixed hemisphere samples; independently rotating them per pixel requires a
       denoiser that this pass does not have. */
    "        float rot = 0.0;\n"
    "        float occ = 0.0, cnt = 0.0;\n"
    "        for (int i = 0; i < 24; i++) {\n"
    "            if (i >= uAoSamples) break;\n"
    "            float fi = (float(i) + 0.5) / float(uAoSamples);\n"
    "            float z  = fi;\n"
    "            float r  = sqrt(max(0.0, 1.0 - z*z));\n"
    "            float a  = 2.39996323 * float(i) + rot;\n"
    "            vec3 h   = vec3(r*cos(a), r*sin(a), z);\n"
    "            vec3 sp  = P + (t*h.x + b*h.y + n*h.z) * uAoRadius * (0.35 + 0.65*fi);\n"
    "            vec4 cp  = uVP * vec4(sp, 1.0);\n"
    "            if (cp.w <= 0.0) continue;\n"
    "            vec2 st  = (cp.xy / cp.w) * 0.5 + 0.5;\n"
    "            if (st.x < 0.0 || st.x > 1.0 || st.y < 0.0 || st.y > 1.0) continue;\n"
    "            st = (floor(st*uDepthSize)+0.5)/uDepthSize;\n"
    /* (an overlay's pixel is no occluder: fx_overlay_stamp) */
    "            if (uGNormOn == 1 && fx_overlay_at(uGNorm, (floor(st*uGNormSize)+0.5)/uGNormSize)) continue;\n"
    "            float sd = texture2D(uDepth, st).r;\n"
    "            cnt += 1.0;\n"
    /* THE OCCLUSION TEST IS IN WORLD CELLS, AND IT USED TO BE IN WINDOW DEPTH. That is
       the whole of why this pass did nothing. Window depth is what the depth buffer
       stores and it is not linear in distance: perspective crushes the far half of the
       scene into the last sliver of the range, so one fixed epsilon there is a hair's
       breadth near the eye and an enormous gap further out. Compared that way the shipped
       bias of 0.02 was larger than any depth difference this camera produces, and nothing
       ever counted as occluding anything.

       MEASURED BEFORE THE CHANGE, on a 1280x800 frame with a base in shot: toggling the
       feature at the shipped dials moved ZERO pixels. It only began to move the picture
       at all at a bias of 0.001, the very bottom of the slider, and the ladder in between
       was 9,051 pixels at 0.001, 4,567 at 0.002, 741 at 0.005, 36 at 0.010 and nothing
       from 0.020 up. A dial whose only useful setting is its own minimum is a dial that
       does not work.

       Both points are now reconstructed to world space and compared as distances from the
       eye, so the bias is a length in CELLS and means the same thing everywhere in the
       frame. The cost is one reconstruction per SAMPLE rather than one per hit: a matrix
       multiply and a divide, inside a loop that already fetches a texture each time
       round. */
    "            vec3 sw = fx_world(st, sd);\n"
    "            vec3 planeN = dot(geometricN,n)>0.5 ? geometricN : n;\n"
    "            if (dot(sw-P,planeN)>max(0.0005,pixelReach*0.25)\n"
    "                && length(sw-uCamPos)<length(sp-uCamPos)-uAoBias) {\n"
    /* The range check stops a distant wall behind a unit from occluding it: only a
       surface within the sample radius counts as contact. */
    "                float dist = length(sw - P);\n"
    "                float depthGap = length(sp-uCamPos)-length(sw-uCamPos)-uAoBias;\n"
    "                occ += smoothstep(0.0,max(0.002,pixelReach),depthGap)\n"
    "                     * (1.0-smoothstep(uAoRadius*0.5,uAoRadius,dist));\n"
    "            }\n"
    "        }\n"
    "        if (cnt > 0.0) {\n"
    "            float f = pow(clamp(occ / cnt, 0.0, 1.0), uAoPower) * uAoIntensity\n"
    "                      * mix(mix(mix(1.0, uAoObject, object), uAoFoliage, foliage),\n"
    "                            uAoGround, ground);\n"
    "            ao = clamp(1.0 - f, 0.0, 1.0);\n"
    "        }\n"
    "    }\n"
    "#endif\n"
    /* the STRUCTURES group's occlusion and glow: the darkening scaled on a structure,
       and a self-lit structure pixel's colour scaled where the line below leaves it */
    "#ifndef FX_GTAO\n"
    "    if (stc > 0.5 && uStLight.w != 1.0) ao = clamp(1.0 - (1.0 - ao) * uStLight.w, 0.0, 1.0);\n"
    "#endif\n"
    "    if (stc > 0.5 && selfLit > 0.5 && uStLight.z != 1.0) col *= fx_lin_gain(uStLight.z);\n"
    "#ifndef FX_GTAO\n"
    "    if (vhc > 0.5 && uVhLight.w != 1.0) ao = clamp(1.0 - (1.0 - ao) * uVhLight.w, 0.0, 1.0);\n"
    "#endif\n"
    "    if (vhc > 0.5 && selfLit > 0.5 && uVhLight.z != 1.0) col *= fx_lin_gain(uVhLight.z);\n"
    "    ao = mix(ao, 1.0, uObjectShadowFill * max(stc, foliage));\n"
    /* GTAO's darkening, in linear light: the bounce lifts the visibility by the
       surface's own albedo, and only the sky's share of the light (plus the panel's
       share of the sun) is taken. The factor is linear. With linear light on, col is
       radiance here and vlBase the decoded albedo, so both are used as they are. In the
       gamma chain col is still encoded, so the factor f is applied as f^(1/2.2), which is
       what scaling the light by f does to an encoded value, and the albedo is decoded
       from vlBase first. The two give one picture below the film curve's shoulder: the
       factor is not passed through fx_lin_gain, because it is linear already. */
    "#ifdef FX_GTAO\n"
    "    {\n"
    "        vec3 gAlb = uLinOn == 1 ? clamp(vlBase, 0.0, 1.0) : gtao_decode(vlBase);\n"
    "        vec3 gOcc = mix(vec3(ao), gtao_multibounce(ao, gAlb), uGtaoBounce);\n"
    "        float gAmb = clamp(gtaoAmb + (1.0 - gtaoAmb) * uGtaoDirect, 0.0, 1.0);\n"
    "        vec3 gLin = mix(vec3(1.0), gOcc, gAmb * (1.0 - max(selfLit, waterSurface)));\n"
    "        col *= uLinOn == 1 ? gLin : pow(max(gLin, vec3(1e-4)), vec3(1.0 / 2.2));\n"
    "    }\n"
    "#else\n"
    "    col *= fx_lin_gain(mix(ao, 1.0, max(selfLit,waterSurface)));\n"
    "#endif\n"
    "    col = fx_lin_add(col, treeSkyFill);\n"
    /* ---- THE SPECULAR MAPS: a remastered vehicle's own shine --------------------------
       Where a vehicle with a specular map drew (the target's alpha), its red says how
       strongly the surface reflects and its green how tight the highlight is. The sun's
       highlight is a normalised Blinn-Phong lobe on this pixel's normal (the export's
       smooth normal, from the normal target), so it slides over a round tank as the hull
       turns; it lies only where the sun reaches (the shadow map, the contact march and the
       cloud deck, as decided above) and takes the sun's warm white. The sky's sheen is a
       Schlick Fresnel term of a pale sky blue at grazing angles, kept out of the occlusion.
       Added after the occlusion, before the rain and the fog, so the haze still covers it.
       Read at the texel's centre: a filtered edge would smear a chrome rim onto the ground. */
    /* A pixel lit as a material takes its own lobe and reflection here instead, the
       reflection held out of the creases by the occlusion (pbr_glsl.h). Both are linear
       light: with linear light on they are added to the radiance as they are, and in the
       gamma chain the colour is decoded for the sum and encoded back. */
    "    if (pbrDone) {\n"
    "        float so = pbr_spec_occlusion(pbrNoV, ao, pbrRough);\n"
    "        if (uLinOn == 1) col += (pbrSun + pbrSky * so) * pbrGate;\n"
    "        else col = pbr_to_display(pbr_to_linear(col) + (pbrSun + pbrSky * so) * pbrGate);\n"
    "    } else\n"
    "    if (uSpecOn == 1) {\n"
    "        vec4 sp = texture2D(uSpecMap, (floor(uv * uGNormSize) + 0.5) / uGNormSize);\n"
    "        if (sp.a > 0.5 && sp.r > 0.004) {\n"
    "            vec3 Vs = normalize(uCamPos - P);\n"
    "            vec3 Ls = -uSunDir;\n"
    "            vec3 Hs = normalize(Ls + Vs);\n"
    "            float NoLs = max(dot(n, Ls), 0.0);\n"
    "            float NoHs = max(dot(n, Hs), 0.0);\n"
    "            float NoVs = max(dot(n, Vs), 0.0);\n"
    "            float pw = exp2(mix(3.0, 9.0, sp.g)) * uSpecGloss;\n"
    /* THE UPRIGHT SHEEN (the map's blue, 0 everywhere but where a model asks for it: Red
       Alert's steel drums, ore and gems). The half vector between the sun and the game
       camera is steep, so an upright side's normal never comes within the tight lobe and a
       glossy drum (or a nugget's knob, a crystal's facet) showed little highlight. Its blue
       widens the lobe toward a broad one and raises the highlight's weight, so the sun's
       highlight lies where the surface turns toward the half vector and moves with the sun. */
    "            float hiK = 0.12;\n"
    "            if (sp.b > 0.002) {\n"
    "                pw = mix(pw, 6.0, sp.b);\n"
    "                hiK = 0.12 + 0.9 * sp.b;\n"
    "            }\n"
    "            float lobe = pow(NoHs, pw) * (pw + 8.0) / 25.13274;\n"
    "            float lit = 1.0 - max(sh * uSStrength, cl * uCStrength);\n"
    "            float fres = 0.04 + 0.96 * pow(1.0 - NoVs, 5.0);\n"
    "            vec3 sunHi = vec3(1.0, 0.96, 0.88) * (lobe * NoLs * lit * uSpecSun * (uUnified == 1 ? uSunEnergy : 1.0));\n"
    "            vec3 skyHi = vec3(0.55, 0.64, 0.76) * (fres * uSpecSky * 0.45 * ao * (uUnified == 1 ? uSkyEnergy : 1.0));\n"
    "            col = fx_lin_add(col, sp.r * (sunHi * hiK + skyHi));\n"
    "        }\n"
    "    }\n"
    "\n"
    /* ---- the rain, part two: what shines off a wet surface --------------------------
       A Fresnel sheen of the overcast sky at grazing angles, a Blinn glint of the sun
       where the sun reaches (the shadow and cloud terms already computed), and the
       puddles mirroring the sky. A camera-facing card is a sprite, not a surface: its
       reconstructed normal looks straight at the eye, which would glint everywhere, so
       the mirror terms fade out on it and it keeps the darkening alone. Every additive
       term is gated on the scene's own luminance the way the cloud term is, so nothing
       shines under the shroud's black. */
    "    if (uRainWet > 0.0) {\n"
    "        vec3 V = normalize(uCamPos - P);\n"
    "        float ndv = max(dot(nw, V), 0.0);\n"
    "        float fres = pow(1.0 - ndv, 4.0);\n"
    "        float bill = 1.0 - smoothstep(0.985, 0.999, max(dot(n, V), 0.0));\n"
    "        vec3 H = normalize(V - uSunDir);\n"
    "        float sunlit = 1.0 - max(sh * uSStrength, cl * uCStrength);\n"
    "        float glint = pow(max(dot(nw, H), 0.0), uRainGloss) * uRainSpec * wet * sunlit\n"
    "                      * (0.5 + 0.5 * clamp(nw.y, 0.0, 1.0)) * (1.0 + 6.0 * pud) * bill;\n"
    /* THE SHEEN IS THE WET LOOK. A film of water is a glossy layer over whatever is
       under it: it mirrors the sky, more at a glancing angle (the Fresnel term) but
       never nothing, because a wet surface's reflectance floor is well above a dry
       one's, and games lift that floor further than physics does so the eye reads
       it. The sky it mirrors is a hemisphere, brighter overhead, read along the
       reflected view ray off the ring-bent normal, so a hull's roof and a road both
       take a grey gloss and a wall takes it where it turns away from the eye. */
    "        vec3 Rv = reflect(-V, nw);\n"
    "        vec3 skyR = uRainSky * (0.75 + 0.35 * clamp(Rv.y, 0.0, 1.0));\n"
    "        float fresW = 0.12 + 0.88 * pow(1.0 - ndv, 5.0);\n"
    "        float sheen = wet * bill * uRainSheen * fresW;\n"
    /* STANDING WATER IS A MIRROR, and the thing that makes one read is CONTRAST: a
       bright sky held inside a dark wet outline, with the rings breaking it up. A
       broad soft blend of a mid grey is a stain, which is what the first one was.
       So the puddle takes the sky almost entirely, brightened where the ring-bent
       normal turns it up, and the ground it sits in is already the darkest thing
       around it. */
    /* AND IT MUST STAY INSIDE THE PICTURE. At the sky's own value and a lift on top
       the puddles came out blown to white and read as snow rather than water: the
       sky this camera sees is already bright against ground the rain has just
       darkened, so the mirror only has to be brighter than what surrounds it. */
    /* WHAT MAKES A PUDDLE READ IS WHAT IS IN IT, and a flat fill has nothing in it.
       The reflected ray is marched against the depth buffer this pass already has
       bound, exactly as the occlusion marches its hemisphere: where it runs into
       something, that pixel's colour is what the water shows; where it runs out into
       nothing, the water shows the sky. From a camera looking down at this angle the
       ray leaves almost vertically, so most of it finds sky and the rest finds the
       tall things standing beside the water -- a tree, a cliff, a hull -- as dark
       shapes against it. That contrast is the whole of the effect.

       The step grows geometrically so twelve taps cover a useful distance without
       crawling; the hit test wants the sample to be BEHIND the stored depth by more
       than the bias and not by a mile, because a ray passing far in front of a distant
       cliff has not hit it. Note the taps are inside a branch that is not uniform
       across a quad: that is legal here for the same reason the occlusion's is, the
       two targets carry no mipmaps at all, so the implicit derivative selects a level
       that does not exist and level zero is sampled either way. */
    /* A PUDDLE SEEN FROM ABOVE IS MOSTLY SKY, and that is geometry rather than a
       shortcoming: the reflected ray leaves a level surface at the angle the view
       arrived on, which from this rig is steeply upward, so it finds open air within
       a cell or two and only rarely a tree or a cliff. A photograph taken standing on
       a road shows a puddle full of trees because THAT ray runs nearly flat.

       So what makes this one read as water is not the content of the reflection, it
       is the RIPPLES breaking it. The sky is given a steep gradient between a bright
       zenith and a dark horizon, and the ring-bent normal then swings the sample
       across that gradient: a millimetre of tilt becomes a visible light or dark
       band, which is exactly how still water announces that it is not a painted
       patch. On damp ground the same term is a whisper, because the bend there is a
       twenty-fourth of the one a puddle gets. */
    "        float pupR = clamp(Rv.y, 0.0, 1.0);\n"
    "        vec3 pudC = mix(uRainSky * 0.30, uRainSky * 1.25, pupR * pupR);\n"
    "        if (uRainPuddleSSR > 0.0 && pud > 0.002) {\n"
    "            float rt = 0.12, rstep = 0.12;\n"
    "            for (int i = 0; i < 12; i++) {\n"
    "                vec3 sp = P + Rv * rt;\n"
    "                vec4 cp = uVP * vec4(sp, 1.0);\n"
    "                if (cp.w <= 0.0) break;\n"
    "                vec2 st = (cp.xy / cp.w) * 0.5 + 0.5;\n"
    "                if (st.x < 0.0 || st.x > 1.0 || st.y < 0.0 || st.y > 1.0) break;\n"
    "                float sd = texture2D(uDepth, st).r;\n"
    "                float sz = (cp.z / cp.w) * 0.5 + 0.5;\n"
    "                if (sz > sd + 0.00002 && sz < sd + 0.004) {\n"
    "                    vec3 hitc = texture2D(uColor, st).rgb;\n"
    "                    pudC = mix(pudC, hitc * 0.75, uRainPuddleSSR);\n"
    "                    break;\n"
    "                }\n"
    "                rstep *= 1.45;\n"
    "                rt += rstep;\n"
    "            }\n"
    "        }\n"
    /* THE OUTLINE FADES, THE MIRROR DOES NOT. A puddle with a hard cut round it reads
       as a decal laid on the ground, so the coverage now ramps over a real band and the
       darkening follows it all the way out. The MIRROR cannot follow it: a broad soft
       wash of pale sky is the grey stain this went round twice already, and it is what
       an ungated soft mask always turns into. So the sky is held to the CORE, a
       smoothstep of the same coverage with no second noise fetch, and what reaches the
       rim is the darkening and the wetting alone. Water is dark at its edge and bright
       in its middle, which is the right way round anyway.

       the mirror is gated on luminance like the additive terms: ground the shroud has
       darkened (the rim ring, the dark band) is drawn black and carries the ground
       class, and an ungated puddle painted pale sky over it */
    "        float pudCore = smoothstep(0.35, 1.0, pud);\n"
    "        col = fx_lin_over(col, pudC, pudCore * uRainPuddleMirror * rainLum);\n"
    "        col = fx_lin_add(col, (skyR * sheen + vec3(1.0, 0.97, 0.90) * glint) * rainLum);\n"
    "    }\n"
    "\n"
    /* ---- the things that are actually burning ---- */
    "    vec3 add = vec3(0.0);\n"
    "    for (int i = 0; i < 24; i++) {\n"
    "        if (i >= uNLights) break;\n"
    "        vec3  L    = uLightPos[i].xyz - P;\n"
    "        float dist = length(L);\n"
    "        float rad  = uLightPos[i].w;\n"
    "        if (dist >= rad) continue;\n"
    "        float att = pow(max(0.0, 1.0 - dist / rad), uLightFalloff);\n"
    "        float ndl = max(0.0, dot(n, L / max(dist, 1e-4)));\n"
    /* 0.35 of the light lands whatever way the surface faces. A pure N.L term makes a
       fireball light the ground and leave the unit beside it black, because the
       reconstructed normal on a vertical face points away from a light at its feet. */
    "        add += uLightCol[i].rgb * uLightCol[i].w * att * (0.35 + 0.65 * ndl);\n"
    "    }\n"
    /* LINEAR LIGHT: each light's strength was tuned as so much added to a gamma encoded
       colour, so the sum is added there (fx_lin_add) and only then decoded, with no clip.
       Decoding each light's add on its own and adding that in linear was tried and
       measured: an add of 0.2 on a surface at 0.3 then raises it by about 0.05, so a
       burning building lost nine tenths of its flame light and the orange spill it
       throws on its own walls. Added this way a fire lights every surface exactly as
       tuned, and where it used to clip at white it now runs on into the film curve. */
    "    col = fx_lin_add(col, add);\n"
    /* ---- FLASH GLINTS AND BLAST SHADOWS (glint_glsl.h) --------------------------------
       The same lights again, for what the loop above leaves out: the highlight each one
       puts on this surface, and the share of a big blast's light that something standing
       between it and this surface stops. The material is the one the sun's highlight
       uses on this class of pixel: a specular map's own lobe and weight where one drew,
       the relight's roughness on a relit cartridge mesh, rock's and gravel's own, and a
       fixed one per class elsewhere (a hull's paint fairly glossy, foliage and ground
       broad and faint). A camera-facing card is a sprite, whose rebuilt normal looks
       straight at the eye and would glint everywhere, so the highlight fades out on one,
       as the rain's does; and nothing shines on the shroud's black. METAL TAKES THE
       FLAME'S FULL BRIGHTNESS AND PAINT A SHARE OF IT (uGlintPaint): a surface that
       carries no metal in a specular map (a hull's paint, a charred beam, stone) took
       the full gain once, and a black beam beside a fire came out pale tan, plastic
       rather than burnt. Ground and foliage keep the faint weights they were tuned at.
       The lobe carries a
       factor of pi the sun's does not, because the loop above adds its light as the
       colour of a white surface, which is the light over pi, and a highlight is measured
       against the light itself. */
    "    if (uGlintOn == 1 && uNLights > 0 && selfLit < 0.5 && waterSurface < 0.5) {\n"
    "        float gRough = 0.9, gF0 = 0.02, gW = 1.0;\n"
    "        bool  gMap = false;\n"
    "        if (uSpecOn == 1) {\n"
    "            vec2 gst = 1.0 / uGNormSize;\n"
    "            vec2 gsc = (floor(uv * uGNormSize) + 0.5) * gst;\n"
    "            vec4 gsp = texture2D(uSpecMap, gsc);\n"
    "            if (gsp.a > 0.5) {\n"
    "                gMap = true;\n"
    /* THE MAP AVERAGED OVER THE PIXEL AND ITS FOUR NEIGHBOURS, for this highlight only.
       A flame is a far stronger light than its spill suggests (GLINT_GAIN), and on a map
       with a fine pattern (the Barracks' camouflage net) a per-texel lobe made a white
       glitter of the pattern under any blast near it. Only neighbours that drew a map
       count, so a chrome rim beside paint keeps its own value at its edge. */
    "                vec4 gs1 = texture2D(uSpecMap, gsc + vec2(gst.x, 0.0));\n"
    "                vec4 gs2 = texture2D(uSpecMap, gsc - vec2(gst.x, 0.0));\n"
    "                vec4 gs3 = texture2D(uSpecMap, gsc + vec2(0.0, gst.y));\n"
    "                vec4 gs4 = texture2D(uSpecMap, gsc - vec2(0.0, gst.y));\n"
    "                vec4 gk  = step(vec4(0.5), vec4(gs1.a, gs2.a, gs3.a, gs4.a));\n"
    "                gsp.rgb = (gsp.rgb + gs1.rgb * gk.x + gs2.rgb * gk.y + gs3.rgb * gk.z + gs4.rgb * gk.w)\n"
    "                        / (1.0 + gk.x + gk.y + gk.z + gk.w);\n"
    /* the map's tightness as the sun's Blinn-Phong exponent, carried over to the
       roughness that lobe matches, alpha = sqrt(2 / (exponent + 2)); its weight is the
       reflectance, so the Fresnel term is left out of it as the sun's highlight leaves it */
    "                if (gsp.r > 0.004) {\n"
    "                    float pw = exp2(mix(3.0, 9.0, gsp.g)) * uSpecGloss;\n"
    "                    gW  = 0.12;\n"
    "                    if (gsp.b > 0.002) { pw = mix(pw, 6.0, gsp.b); gW = 0.12 + 0.9 * gsp.b; }\n"
    "                    gW *= gsp.r;\n"
    "                    gRough = sqrt(sqrt(2.0 / (pw + 2.0)));\n"
    "                    gF0 = 1.0;\n"
    "                } else { gRough = 0.85; gF0 = 0.02; gW = uGlintPaint; }\n"
    "            }\n"
    "        }\n"
    "        float gBill = 1.0;\n"
    "        vec3  gV = normalize(uCamPos - P);\n"
    "        if (!gMap) {\n"
    "            if (uBakeOn == 1 && illumination.a > 0.9 && !rawStone) { gRough = uReRough; gF0 = 0.04; gW = uReSpec * uGlintPaint; }\n"
    "            else if (rock > 0.5 || gravel > 0.5) {\n"
    "                gRough = gravel > 0.5 ? clamp((gn.a-0.76)/0.06,0.48,0.82) : (rawStone ? 0.48+0.42*clamp((gn.a-0.861)/0.028,0.0,1.0) : 0.82);\n"
    "                gF0 = mix(0.04, 0.055, gravel); gW = uGlintPaint;\n"
    "            }\n"
    "            else if (object > 0.5) { gRough = 0.45; gF0 = 0.04; gW = uGlintPaint; }\n"
    "            else if (foliage > 0.5) { gRough = 0.8; gF0 = 0.03; gW = 0.3; }\n"
    "            else if (ground > 0.5) gW = 0.15;\n"
    "            else {\n"
    "                gRough = 0.6; gF0 = 0.04; gW = uGlintPaint;\n"
    "                gBill = 1.0 - smoothstep(0.985, 0.999, max(dot(n, gV), 0.0));\n"
    "            }\n"
    "        }\n"
    /* ON A MATERIAL (a pixel the relight lit as one, from a specular map) the flash's
       highlight is the material's, the same surface the sun's lobe and the sky's
       reflection see: its roughness, with pbr_rough_scale in it, and its metalness
       choosing between the two weights above. What the material calls metal keeps the
       map's metal weight with no Fresnel term; what it calls paint (a painted panel on a
       steel part, the camouflage on a plate roof) takes the paint share and paint's
       reflectance, where on its own the glint lit every texel with a strength in the map
       as metal. */
    "        if (pbrDone && pbrMapped) {\n"
    "            gRough = pbrRough;\n"
    "            gW  = mix(uGlintPaint, gF0 > 0.5 ? gW : uGlintPaint, pbrMetal);\n"
    "            gF0 = mix(pbrF0, 1.0, pbrMetal);\n"
    "        }\n"
    "        float gJit = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));\n"
    "        vec3 gSpec = vec3(0.0), gLost = vec3(0.0);\n"
    "        for (int i = 0; i < 24; i++) {\n"
    "            if (i >= uNLights) break;\n"
    "            float gR   = abs(uGlintPos[i].w);\n"
    "            if (gR <= 0.0) continue;\n"
    "            vec3  Lv   = uLightPos[i].xyz - P;\n"
    "            float dist = length(Lv);\n"
    "            float rad  = uLightPos[i].w;\n"
    "            if (dist >= rad) continue;\n"
    "            vec3  L    = Lv / max(dist, 1e-4);\n"
    "            float att  = pow(max(0.0, 1.0 - dist / rad), uLightFalloff);\n"
    "            vec3  Gv   = uGlintPos[i].xyz - P;\n"
    "            float Gd   = max(length(Gv), 1e-4);\n"
    "            vec3  GL   = Gv / Gd;\n"
    /* (the shadow comes in over the first few degrees a surface turns toward the blast
       rather than at once: on a dome's rim a march that starts at a grazing angle finds
       the dome's own curve and came out as a ring of black speckle) */
    "            float vis  = 1.0;\n"
    "            float gNL  = dot(n, GL);\n"
    "            if (uGlintPos[i].w < 0.0 && gNL > 0.05)\n"
    "                vis = 1.0 - uGlintShadow * smoothstep(0.05, 0.3, gNL)\n"
    "                          * (1.0 - glint_blast_vis(P, n, GL, Gd, gR, gJit));\n"
    "            if (vis < 1.0) gLost += glint_point_diffuse(i, n, L, att) * (1.0 - vis);\n"
    /* LINEAR LIGHT (uLinOn 1). The light's colour is a display value, the flame's own
       colour on screen, so its radiance is that colour decoded: the highlight then shows
       the flame's hue rather than a paler, whiter one. fx_lin_decode returns it as it is
       when the pass works in display colour, as the highlight was tuned. */
    "            gSpec += fx_lin_decode(uLightCol[i].rgb) * (3.14159265 * uLightCol[i].w * att * vis * glint_lobe(n, gV, Gv, gR, gRough, gF0));\n"
    "        }\n"
    /* THE SHADOW TAKES BACK WHAT THE LOOP GAVE, IN THE SPACE IT GAVE IT IN. The point
       lights are summed onto the display colour (fx_lin_add) even when the pass works in
       linear light, so the lost share is taken off the display colour too and decoded
       again; subtracted as radiance it would take back a different amount from a pale
       wall than from a dark one. */
    "        if (uLinOn == 1) {\n"
    "            if (max(gLost.r, max(gLost.g, gLost.b)) > 0.0)\n"
    "                col = fx_lin_decode(max(fx_lin_encode(col) - gLost, vec3(0.0)));\n"
    "        } else col = max(col - gLost, vec3(0.0));\n"
    /* nothing glints on the shroud's black: the test is on the display value of the
       surface's colour, whichever space the pass works in */
    "        float gM = max(vlBase.r, max(vlBase.g, vlBase.b));\n"
    "        if (uLinOn == 1) gM = pow(max(gM, 0.0), 1.0 / 2.2);\n"
    "        float gLum = smoothstep(0.0, 0.012, gM);\n"
    "        gSpec *= gW * uGlintSpec * gBill * gLum;\n"
    /* The highlight is linear light: added as it is to a pass that works in linear, and
       through glint_decode / glint_encode to one that works in display colour. */
    "        if (max(gSpec.r, max(gSpec.g, gSpec.b)) > 0.0)\n"
    "            col = uLinOn == 1 ? col + gSpec : glint_encode(glint_decode(col) + gSpec);\n"
    "    }\n"
    /* ---- the vehicles' lamps (FxSpot above) ---- */
    "    if (uNSpots > 0 && selfLit < 0.5) {\n"
    "        vec3 vl = vec3(0.0),lampSpec=vec3(0.0);\n"
    "        float lampDark = 0.0;\n"
    "        if (uLinOn == 1 && ground > 0.5)\n"
    "            lampDark = 1.0 - smoothstep(0.10, 0.35,\n"
    "                dot(fx_lin_encode(vlBase), vec3(0.2126, 0.7152, 0.0722)));\n"
    "        float vj = fract(sin(dot(floor(gl_FragCoord.xy), vec2(12.9898,78.233))) * 43758.5453);\n"
    "        for (int i = 0; i < 48; i++) {\n"
    "            if (i >= uNSpots) break;\n"
    "            vec4  sa  = uSpotA[i];\n"
    "            vec3  Lv  = sa.xyz - P;\n"
    "            float d   = length(Lv);\n"
    "            float rng = abs(sa.w);\n"
    "            if (d >= rng || d < 1e-4) continue;\n"
    "            vec3  L   = Lv / d;\n"
    "            vec4  sb  = uSpotB[i];\n"
    "            float cs  = dot(sb.xyz, -L);\n"
    "            if (cs <= sb.w) continue;\n"
    "            vec4  sc  = uSpotC[i];\n"
    "            float q   = clamp(1.0 - (d / rng) * (d / rng), 0.0, 1.0);\n"
    "            float k   = smoothstep(sb.w, sc.w, cs) * q * q\n"
    "                      * clamp((dot(n, L) + 0.5) / 1.5, 0.0, 1.0);\n"
    /* THE HEADLIGHT'S SHADOW: from a little way off the surface toward the lamp,
       stopping short of it so the lamp's own housing does not shadow its beam, through
       the depth buffer; a step that lands behind something nearer the camera, by less
       than a hull's thickness, is in its shadow. Jittered per pixel by the hash the
       occlusion uses (never a clock). Only on a surface turned toward the lamp: one
       turned away takes the wrapped Lambert's last light and no shadow, which marched
       would find its own back and come out as speckle. */
    "            if (sa.w < 0.0 && k > 0.004 && uSpotSteps > 0 && dot(n, L) > 0.05) {\n"
    "                vec3  sp    = P + n * 0.04 + L * uSpotStart;\n"
    "                float reach = max(d - uSpotNear - uSpotStart, 0.0);\n"
    "                for (int s = 0; s < 16; s++) {\n"
    "                    if (s >= uSpotSteps) break;\n"
    "                    float t  = (float(s) + vj) / float(uSpotSteps);\n"
    "                    vec3  wp = sp + L * (t * reach);\n"
    "                    vec4  cp = uVP * vec4(wp, 1.0);\n"
    "                    if (cp.w <= 0.0) continue;\n"
    "                    vec2  su = (cp.xy / cp.w) * 0.5 + 0.5;\n"
    "                    if (su.x < 0.0 || su.x > 1.0 || su.y < 0.0 || su.y > 1.0) continue;\n"
    "                    if (uGNormOn == 1 && fx_overlay_at(uGNorm, (floor(su*uGNormSize)+0.5)/uGNormSize)) continue;\n"
    "                    vec3  sw = fx_world(su, min(texture2D(uDepth, su).r, 0.999989));\n"
    "                    float dz = length(sw - uCamPos) - length(wp - uCamPos);\n"
    "                    if (dz < -0.0005 && dz > -uSpotThick) { k = 0.0; break; }\n"
    "                }\n"
    "            }\n"
    /* LINEAR LIGHT: THE BEAM'S HOT CORE (lamp_core). A headlight is brightest along its
       axis, and with room above white that can be drawn: the light is raised toward the
       axis, by up to 1 + uLampCore on it, while the cone's edge and the range falloff stay
       as tuned. Only on DARK GROUND, where the tuned pool is dim enough that a brighter
       centre reads as a beam: on mid-tone sand the boost merged a convoy's two beams into
       one near-white blob, and a hull standing in another vehicle's beam was lifted by
       about a fifth and washed out. So ground that is already bright, and everything that
       is not ground, keeps the light as tuned (lampDark, from the display value of the
       surface's own colour). */
    "            if (uLinOn == 1) {\n"
    "                float ax = clamp((cs - sb.w) / max(1.0 - sb.w, 1e-4), 0.0, 1.0);\n"
    "                k *= 1.0 + uLampCore * lampDark * ax * ax * ax;\n"
    "            }\n"
    "            vl += sc.rgb * k;\n"
    "            if(pbrMapped){vec3 V=normalize(uCamPos-P),H=normalize(V+L);float nl=max(dot(n,L),0.),nv=max(dot(n,V),.001),r=sqrt(min(1.,pbrRough*pbrRough+.000625/max(d*d,.01)));float attenuation=k/max(clamp((dot(n,L)+.5)/1.5,0.,1.),.001);lampSpec+=pbr_to_linear(sc.rgb)*attenuation*nl*pbr_fresnel(ssrF0,max(dot(V,H),0.))*pbr_ggx(max(dot(n,H),0.),r*r)*pbr_vis(nv,nl,r*r)*3.14159265*pbrGate;}\n"
    "        }\n"
    "        col = fx_lin_add(col, fx_lin_encode(vlBase) * vl);\n"
    "        if(pbrMapped&&pbrDone)col=uLinOn==1?col+lampSpec:pbr_to_display(pbr_to_linear(col)+lampSpec);\n"
    "    }\n"
    "\n"
    /* ---- the light a tiberium field gives off ----------------------------------------
       Read under the pixel from the field texture, so every crystal contributes and the
       glow follows the field's own outline. It is light from the ground, so it falls off
       with height above the ground under the pixel (a tank's hull takes it, its turret
       top less), lands mostly on surfaces that face up, and breathes slowly, each part
       of the field on its own phase from the cloud deck's noise. Added, like the other
       lights; gated on luminance so a shrouded cell stays black. */
    "    if (uTibLight > 0.0) {\n"
    "        vec4 tf = texture2D(uTibField, P.xz * uTibInv);\n"
    "        float above = max(P.y - (uTibH.x + tf.b * uTibH.y), 0.0);\n"
    "        float ph = texture2D(uCloudTex, P.xz * 0.025).r;\n"
    "        float br = 1.0 - uTibPulse * 0.3 + uTibPulse * 0.3 * sin(6.2831853 * (0.21 * uTibTime + ph));\n"
    "        float g = tf.r * exp(-above / uTibLightH) * br * uTibLight * (0.40 + 0.60 * max(n.y, 0.0));\n"
    /* mostly a light ON the surface, so dark grass takes a tint and a pale hull takes
       more, with a little added on top so it still reads on black */
    "        if (uLinOn == 1)\n"
    /* LINEAR LIGHT: light on the surface in radiance, in the crystals' decoded colour;
       the small floor that keeps it visible on black is decoded as the colour it adds. */
    "            col = col * fx_lin_gain(vec3(1.0) + 2.2 * uTibCol * (g * rainLum))\n"
    "                + fx_lin_decode(vec3(0.05) * uTibCol * (g * rainLum));\n"
    "        else\n"
    "        col += (col * 2.2 + vec3(0.05)) * uTibCol * (g * rainLum);\n"
    "    }\n"
    /* ---- the glowing fog over a field ------------------------------------------------
       A march along the view ray from where it enters the fog's ceiling down to the
       surface. The density at each sample is the field's fog spread under it, times a
       falloff with height above the ground there, times wisps from two octaves of the
       cloud deck's noise drifting on the engine clock. Each sample is lit by the field's
       glow under it in the crystals' colour, plus a grey of its own; the light it adds
       is blocked by the fog in front of it (front to back), and the surface behind is
       dimmed by all of it. Jittered per pixel by the same deterministic hash the rain
       fog uses, so a short march reads as grain rather than bands. */
    "    if (uTibFog > 0.0) {\n"
    "        vec3 rd = P - uCamPos;\n"
    "        float len = length(rd);\n"
    "        rd /= max(len, 1e-4);\n"
    "        float t0 = 0.0;\n"
    "        if (uCamPos.y > uTibFogTop && rd.y < -1e-4) t0 = (uTibFogTop - uCamPos.y) / rd.y;\n"
    "        t0 = clamp(t0, 0.0, len);\n"
    "        float dt = (len - t0) / float(uTibFogSteps);\n"
    "        float jit = fract(sin(dot(floor(gl_FragCoord.xy), vec2(12.9898,78.233))) * 43758.5453);\n"
    "        float trans = 1.0;\n"
    "        vec3  inl = vec3(0.0);\n"
    "        vec3  grey = vec3(0.62, 0.66, 0.64) * uTibFogAmb;\n"
    /* the fog is paler than the light it carries: a glowing mist reads as mist only
       where it is lighter than the lit ground under it */
    "        vec3  tibFogC = mix(uTibCol, vec3(1.0), 0.40);\n"
    "        for (int i = 0; i < 32; i++) {\n"
    "            if (i >= uTibFogSteps) break;\n"
    "            vec3 sp = uCamPos + rd * (t0 + (float(i) + jit) * dt);\n"
    "            vec4 tf = texture2D(uTibField, sp.xz * uTibInv);\n"
    "            float hgt = sp.y - (uTibH.x + tf.b * uTibH.y);\n"
    "            float hf = hgt < 0.0 ? 1.0 : exp(-hgt * 1.0986 / uTibFogH);\n"
    "            vec2 q = sp.xz * 0.06;\n"
    "            float n1 = texture2D(uCloudTex, q + vec2(uTibFogDrift * 0.031, uTibFogDrift * 0.011)).r;\n"
    "            float n2 = texture2D(uCloudTex, q * 2.9 - vec2(uTibFogDrift * 0.047, -uTibFogDrift * 0.023)).r;\n"
    "            float nz = n1 * 0.6 + n2 * 0.4;\n"
    "            float wisp = mix(1.0, smoothstep(0.38, 0.68, nz) * 2.2, uTibFogWisp);\n"
    "            float dens = tf.g * hf * wisp * uTibFog;\n"
    "            float a = 1.0 - exp(-dens * dt);\n"
    "            vec3 c = grey + tibFogC * (uTibFogGlow * 0.40 * (0.25 + 0.75 * tf.r));\n"
    "            inl += trans * a * c;\n"
    "            trans *= 1.0 - a;\n"
    "        }\n"
    "        vec3 ce = fx_lin_encode(col);\n"
    "        col = fx_lin_decode(mix(ce, ce * trans + inl, rainLum));\n"
    "    }\n"
    "\n"
    /* ---- the distance fog ------------------------------------------------------------
       Every lit pixel past a set distance from the eye is drawn toward the theater's
       haze colour, rising smoothly over a set depth to its fullest. Under this tilted
       camera the far pixels are the top of the screen, so the top sinks into the haze
       and the middle keeps its colour; a unit standing out there fades with the ground
       under it, because the test is on the pixel's own position. Gated on luminance,
       the same gate the rain uses, so the shroud and the void past the map edge stay
       black rather than turning into a pale fog bank. */
    "    if (uFogAmt > 0.0) {\n"
    "        float fd = clamp((length(P - uCamPos) - uFogNear) * uFogInvDepth, 0.0, 1.0);\n"
    "        float fog = fd * fd * (3.0 - 2.0 * fd) * uFogAmt * rainLum;\n"
    "        col = fx_lin_over(col, uFogCol, fog);\n"
    "    }\n"
    "\n"
    /* ---- the rain, part three: the air -----------------------------------------------
       THE GROUND FOG is a short march along the view ray from where it enters the
       fog's ceiling down to the surface, through the cloud deck's own tiling noise
       read as two octaves drifting on the wind: eight steps, jittered per pixel by
       the same deterministic hash the occlusion uses, so the banding an eight-step
       march would otherwise draw becomes grain that never moves between runs. The
       density thins upward from the mainland level, so hills stand out of it and
       the sea sits deeper in it. It is a uniform branch and the taps take implicit
       derivatives, which is the rule the note above P and n is about. Gated on
       luminance so the shroud stays black. Then the distance haze toward the
       overcast, and a cool grey over everything, gated the same way. */
    "    if (uRainFog > 0.0) {\n"
    "        vec3 rd = P - uCamPos;\n"
    "        float len = length(rd);\n"
    "        rd /= max(len, 1e-4);\n"
    "        float top = uRainFogBase + 4.0 * uRainFogHeight;\n"
    "        float t0 = 0.0;\n"
    "        if (uCamPos.y > top && rd.y < -1e-4) t0 = (top - uCamPos.y) / rd.y;\n"
    "        t0 = clamp(t0, 0.0, len);\n"
    "        float dt = (len - t0) / 8.0;\n"
    "        float jit = fract(sin(dot(floor(gl_FragCoord.xy), vec2(12.9898,78.233))) * 43758.5453);\n"
    "        vec2 fdx = uRainFogDir, fdy = vec2(-uRainFogDir.y, uRainFogDir.x);\n"
    "        float trans = 1.0;\n"
    "        for (int i = 0; i < 8; i++) {\n"
    "            vec3 sp = uCamPos + rd * (t0 + (float(i) + jit) * dt);\n"
    "            vec2 q = vec2(dot(sp.xz, fdx), dot(sp.xz, fdy)) * uRainFogInvScale;\n"
    "            float n1 = texture2D(uCloudTex, q - vec2(uRainFogDrift1, 0.0)).r;\n"
    "            float n2 = texture2D(uCloudTex, q * 2.7 - vec2(uRainFogDrift2, -0.37)).r;\n"
    "            float nz = n1 * 0.65 + n2 * 0.35;\n"
    "            float dens = mix(1.0, nz * nz * 2.2, uRainFogDetail);\n"
    "            float hgt = exp(-max(sp.y - uRainFogBase, 0.0) / uRainFogHeight);\n"
    "            trans *= exp(-uRainFog * 0.30 * dens * hgt * dt);\n"
    "        }\n"
    "        trans = mix(1.0, trans, rainLum);ssrVisibility*=trans;\n"
    /* The gamma path keeps the operand order it always had: mix(col, sky, 1 - trans) is
       the same algebra, but it rounds differently, and with every master off a rain
       scene has to be the picture it was, bit for bit. */
    "        col = uLinOn == 1 ? fx_lin_over(col, uRainSky * 0.92, 1.0 - trans)\n"
    "                          : mix(uRainSky * 0.92, col, trans);\n"
    "    }\n"
    "    if (uRainHaze > 0.0 || uRainOvercast > 0.0) {\n"
    "        float dist = length(P - uCamPos);\n"
    "        float fog = (1.0 - exp(-max(dist - uRainHazeNear, 0.0) * uRainHaze * 0.12)) * rainLum;\n"
    "        col = fx_lin_over(col, uRainSky * 0.85, fog);ssrVisibility*=1.-fog;\n"
    "        ssrTint=mix(vec3(1.),vec3(.80,.82,.86),uRainOvercast);col *= fx_lin_gain(ssrTint);\n"
    "    }\n"
    "\n"
    "    CNC3D_LIT_OUTPUT = vec4(col, 1.0);\n"
    "#ifdef CNC3D_SSR_MRT\n"
    "    if(pbrMapped&&pbrDone){float weight=pbr_spec_occlusion(pbrNoV,ao,pbrRough)*pbrGate*ssrVisibility;gl_FragData[1]=vec4(ssrF0,pbrRough);gl_FragData[2]=vec4(pbrSky*weight*ssrTint,weight);gl_FragData[3]=vec4(n*.5+.5,ssrEnvWeight);}\n"
    "#endif\n"
    "}\n";

const char* FX_FS_BRIGHT =
    "#version 120\n"
    "varying vec2 uv;\n"
    "uniform sampler2D uTex, uExplosion;\n"
    "uniform float uExplosionGain, uMuzzleGain;\n"
    "uniform int uExplosionOn;\n"
    "uniform float uThreshold, uKnee, uClampIn;\n"
    /* LINEAR LIGHT (uLinOn 1): THE BLOOM IS CUT FROM THE PICTURE IT WAS TUNED ON. The
       source is linear radiance, but the threshold, the knee and the strength were all
       chosen against gamma encoded values that stopped at white, so the exposure trim is
       applied, the radiance is held at uHotCeil (bloom_hot_ceiling, decoded), and the
       result is encoded before the threshold. At the default ceiling of white that is
       the eight bit chain's own clip, so a lamp pool, a sunlit dome or a glint on a hull
       blooms exactly as it did. Cutting the bloom from the raw radiance was tried and
       measured: a vehicle lamp's halo on the grass beside it went from about 3 levels to
       about 22, and pale structures wore a glow veil, because values the old chain had
       clipped at one now reached several. The isolated explosion and muzzle particles
       carry their heat past that ceiling (fx_lin_emissive), so a fireball's core blooms
       harder than anything that is merely pale. The resolve adds the halo in the same
       display space. */
    "uniform int uLinOn;\n"
    "uniform float uLinExposure, uHotCeil;\n"
    FX_LIN_EMISSIVE_GLSL
    "void main() {\n"
    "    vec3 c = texture2D(uTex, uv).rgb;\n"
    "    if (uLinOn == 1) {\n"
    "        c = min(c * uLinExposure, vec3(uHotCeil));\n"
    "        if (uExplosionOn == 1) c = fx_lin_emissive(c, texture2D(uExplosion, uv).rgb);\n"
    "        c = pow(max(c, vec3(0.0)), vec3(1.0 / 2.2));\n"
    "    }\n"
    /* A CEILING ON WHAT MAY BLOOM, which an eight bit buffer used to provide for free at
       1.0. A microfacet highlight on an authored hull can reach the tens where the
       specular lobe is narrow and the surface is smooth, and one such texel smeared by
       four blur passes is a disc across the frame rather than a glint. Clamped rather
       than thresholded, so the highlight still blooms at full strength; only its
       runaway tail is cut. */
    "    c = min(c, vec3(uClampIn));\n"
    "    float l = max(c.r, max(c.g, c.b));\n"
    /* Soft knee, so a slider crossing the threshold fades things in instead of
       switching them on. A hard cut reads as popping when a unit drives into sunlight. */
    "    float k = max(uKnee, 1e-4);\n"
    "    float w = clamp((l - uThreshold + k) / (2.0 * k), 0.0, 1.0);\n"
    "    w = w * w * max(l - uThreshold + k, 0.0);\n"
    "    w = max(w, l - uThreshold);\n"
    "    w = max(w, 0.0);\n"
    "    vec3 halo = c * (w / max(l, 1e-4));\n"
    "    if (uExplosionOn == 1) {\n"
    "        vec3 ep = texture2D(uExplosion, uv).rgb;\n"
    "        float coverage = smoothstep(0.01, 0.35, ep.r);\n"
    "        halo *= mix(1.0, uExplosionGain, coverage);\n"
    "        halo *= mix(1.0, uMuzzleGain, smoothstep(0.01,0.35,ep.g));\n"
    "    }\n"
    "    gl_FragColor = vec4(halo, 1.0);\n"
    "}\n";

const char* FX_FS_BLUR =
    "#version 120\n"
    "varying vec2 uv;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec2 uDir;\n"
    "void main() {\n"
    /* Nine-tap gaussian, separable, run once per axis per ping-pong. */
    "    vec3 c = texture2D(uTex, uv).rgb * 0.2270270270;\n"
    "    c += texture2D(uTex, uv + uDir * 1.3846153846).rgb * 0.3162162162;\n"
    "    c += texture2D(uTex, uv - uDir * 1.3846153846).rgb * 0.3162162162;\n"
    "    c += texture2D(uTex, uv + uDir * 3.2307692308).rgb * 0.0702702703;\n"
    "    c += texture2D(uTex, uv - uDir * 3.2307692308).rgb * 0.0702702703;\n"
    "    gl_FragColor = vec4(c, 1.0);\n"
    "}\n";

/* ---- Pass 4: resolve ---------------------------------------------------------------
   Supersample down, add the bloom, grade, and apply the VI gamma LAST.

   THE GAMMA GOES HERE AND NOT IN fx_present, and the reason is a fidelity one. It is
   the console's OUTPUT transform, and what it is entitled to transform is what the
   console drew. The sidebar is 1995 MS-DOS art off a PC CD that never went near an
   N64's video interface, so putting the gamma after the sidebar would apply a console
   correction to PC pixels. It stops at the edge of the tactical view, which is exactly
   where the cartridge's own picture stops. */
const char* FX_FS_RESOLVE =
    "#version 120\n"
    "varying vec2 uv;\n"
    "uniform sampler2D uTex;\n"
    "uniform sampler2D uBloom;\n"
    "uniform sampler2D uFogMask;\n"
    "uniform float uFogFinal, uFogNoise;\n"
    "uniform vec2  uDstTexel;\n"
    "uniform int   uTapN;\n"
    "uniform int   uBloomOn;\n"
    "uniform float uBloomI;\n"
    "uniform int   uGradeOn;\n"
    "uniform float uShadowBlackLimit;\n"
    "uniform float uExposure, uContrast, uSaturation, uTemperature, uTint, uLift, uGain;\n"
    "uniform int   uGammaOn;\n"
    "uniform float uGamma;\n"
    "uniform int   uDither;\n"
    "uniform float uHdrPeak;\n"
    "uniform int   uToneOn;\n"
    "uniform float uToneKnee;\n"
    /* ---- LINEAR LIGHT: THE FILM CURVE --------------------------------------------------
       With uLinOn 1 the lit target holds linear radiance that may be far above white.
       The order below is chosen so every tuned grade slider keeps its meaning:

           emissive heat (linear) -> exposure trim (linear) -> encode (unbounded)
           -> bloom, as tuned (display) -> the grade, as tuned (display)
           -> the shadow toe -> decode -> FILM CURVE -> encode -> clamp -> VI gamma
           -> fog of war

       The grade stays where it was tuned, in display space, but it is no longer the last
       thing before a clamp: it works on unclamped values, and the curve after it bends
       whatever the grade pushed past white into the range a screen can show. Putting the
       curve first and the grade after it was tried on paper and rejected: this grade's
       gain and contrast lift everything above about 0.7 back past white, so the curve's
       rolloff would be clipped flat again, which is the defect this exists to remove.

       uToneCurve 1 is the Khronos PBR Neutral shoulder: the identity below uToneStart
       (tone_start, linear), so every colour that never reached the shoulder comes out as
       it went in, and above it a rational shoulder that approaches white without
       reaching it, so a value four times over white still reads brighter than one just
       over it. Khronos starts it at 0.76; this chain starts it at 0.88 by default,
       because graded snow sits at about 0.8 and a shoulder under it squeezed a
       headlight pool and the snow round it into the same few levels. uToneHue says how
       much of the shoulder keeps hue. At 1 it is the Khronos curve exactly: the pixel is
       scaled by its brightest channel and desaturated toward white. At 0 the same
       shoulder bends each channel on its own, so a saturated hot colour runs to yellow
       and then white as film and the eye see a fire, where the hue-preserving form drew
       a fireball's core salmon pink and kept a headlight pool on snow the same pink as
       the snow around it (both measured on the before/after set). Its first step
       subtracts up to 0.04 to remove the Fresnel floor a physically based renderer adds
       to every surface; this chain adds no such floor, so the step is scaled by
       uNeutralToe and is off by default. uToneCurve 2 is AgX (the minimal
       sigmoid fit, default look), which reshapes the whole range and is offered for
       comparison. uToneCurve 0 keeps the legacy per-channel rolloff below, applied in
       display space after the grade, as it was when the chain last had high range. */
    "uniform int   uLinOn, uToneCurve, uExplosionOn;\n"
    "uniform float uLinExposure, uNeutralToe, uToneHue, uToneStart;\n"
    "uniform sampler2D uExplosion;\n"
    FX_LIN_EMISSIVE_GLSL
    "float fx_shoulder(float x) {\n"
    "    float d = 1.0 - uToneStart;\n"
    "    return x < uToneStart ? x : 1.0 - d * d / (x + d - uToneStart);\n"
    "}\n"
    "vec3 fx_neutral(vec3 color, float toe, float hue) {\n"
    "    float x = min(color.r, min(color.g, color.b));\n"
    "    float offset = x < 0.08 ? x - 6.25 * x * x : 0.04;\n"
    "    color -= offset * toe;\n"
    "    vec3 perChannel = vec3(fx_shoulder(color.r), fx_shoulder(color.g), fx_shoulder(color.b));\n"
    "    float peak = max(color.r, max(color.g, color.b));\n"
    "    if (peak < uToneStart) return color;\n"
    "    float newPeak = fx_shoulder(peak);\n"
    "    vec3 kept = color * (newPeak / peak);\n"
    "    float g = 1.0 - 1.0 / (0.15 * (peak - newPeak) + 1.0);\n"
    "    return mix(perChannel, mix(kept, vec3(newPeak), g), hue);\n"
    "}\n"
    "vec3 fx_agx(vec3 v) {\n"
    "    const mat3 m = mat3(0.842479062253094, 0.0423282422610123, 0.0423756549057051,\n"
    "                        0.0784335999999992, 0.878468636469772, 0.0784336,\n"
    "                        0.0792237451477643, 0.0791661274605434, 0.879142973793104);\n"
    "    const mat3 mi = mat3(1.19687900512017, -0.0528968517574562, -0.0529716355144438,\n"
    "                         -0.0980208811401368, 1.15190312990417, -0.0980434501171241,\n"
    "                         -0.0990297440797205, -0.0989611768448433, 1.15107367264116);\n"
    "    v = clamp(log2(max(m * v, vec3(1e-10))), -12.47393, 4.026069);\n"
    "    v = (v + 12.47393) / 16.499999;\n"
    "    vec3 v2 = v * v, v4 = v2 * v2;\n"
    "    v = 15.5 * v4 * v2 - 40.14 * v4 * v + 31.96 * v4 - 6.868 * v2 * v\n"
    "        + 0.4298 * v2 + 0.1191 * v - 0.00232;\n"
    "    return mi * v;\n"
    "}\n"
    /* THE HIGHLIGHT ROLLOFF, AND WHY IT IS NOT ACES.
       (This is the gamma chain's rolloff. With linear light on, the light pass does
       decode the picture to radiance and the film curve above replaces this function,
       which then runs only when tone_curve asks for it by name. What follows is about
       the buffer the gamma chain holds.)
       A film curve like ACES or AgX maps SCENE RADIANCE onto a screen, and it is only
       the right transform if the buffer holds radiance. This one does not. Nothing in
       the world pass linearises anything: the terrain atlas, the 1995 sprites and every
       pack texture are uploaded and modulated as they were authored, so what lands in
       the scene target is a gamma-encoded picture that happens now to have room above
       white. Putting a film curve on that is not colour science, it is a curve chosen
       by eye, and it costs a fifth of the frame's brightness for nothing: measured on
       the test map, a fitted ACES curve took the mean from 30.1 to 7.5 and the median
       to zero.
       So this is the honest transform for the buffer that actually exists. Below the
       knee it is the IDENTITY, to the bit, which is what keeps every frame that never
       exceeds white exactly as it was and what keeps the gates that classify by
       absolute colour meaning what they meant. Above the knee it bends what used to be
       clipped flat into the remaining headroom, approaching white without reaching it.
       Continuous and with slope 1 at the knee, so there is no visible seam where it
       starts.
       When the world pass does one day linearise, THIS is the function that should be
       replaced by a real film curve, and not before. */
    "float fx_roll1(float x, float k) {\n"
    "    if (x <= k) return x;\n"
    "    float s = max(1.0 - k, 1e-4);\n"
    "    return k + s * (1.0 - exp(-(x - k) / s));\n"
    "}\n"
    "vec3 fx_rolloff(vec3 c, float k) {\n"
    "    return vec3(fx_roll1(c.r, k), fx_roll1(c.g, k), fx_roll1(c.b, k));\n"
    "}\n"
    "void main() {\n"
    "    vec3 c = vec3(0.0);\n"
    "    if (uTapN <= 1) {\n"
    "        c = texture2D(uTex, uv).rgb;\n"
    "    } else {\n"
    /* A grid of taps over exactly ONE destination pixel's footprint. For an integer
       render scale this is the exact box filter; for 1.5 or 2.5 it is a close one. */
    "        float w = 0.0;\n"
    "        for (int y = 0; y < 4; y++) {\n"
    "            if (y >= uTapN) break;\n"
    "            for (int x = 0; x < 4; x++) {\n"
    "                if (x >= uTapN) break;\n"
    "                vec2 o = ((vec2(float(x), float(y)) + 0.5) / float(uTapN) - 0.5)\n"
    "                         * uDstTexel;\n"
    "                c += texture2D(uTex, uv + o).rgb;\n"
    "                w += 1.0;\n"
    "            }\n"
    "        }\n"
    "        c /= max(w, 1.0);\n"
    "    }\n"
    "\n"
    /* LINEAR LIGHT: the particles' own heat, then the exposure trim, and the encode that
       hands the grade the display values it was tuned on, unclamped. The bloom was cut
       in display space (FX_FS_BRIGHT says why) and joins after the encode, as it always
       did; added to linear values instead, the same halo reads several times brighter
       over dark ground. */
    "    if (uLinOn == 1) {\n"
    "        if (uExplosionOn == 1) c = fx_lin_emissive(c, texture2D(uExplosion, uv).rgb);\n"
    "        c = pow(max(c * uLinExposure, vec3(0.0)), vec3(1.0 / 2.2));\n"
    "    }\n"
    "    if (uBloomOn == 1) c += texture2D(uBloom, uv).rgb * uBloomI;\n"
    "\n"
    "    vec3 toeInput=max(c,vec3(0.0));\n"
    "    if (uGradeOn == 1) {\n"
    "        c *= exp2(uExposure);\n"
    /* Temperature and tint as plain channel gains: warm lifts red and drops blue,\n"
       tint trades green against magenta. Kept simple on purpose, because the day a\n"
       real film curve is wanted it arrives as a LUT and replaces this block whole. */
    "        c *= vec3(1.0 + 0.30 * uTemperature - 0.10 * uTint,\n"
    "                  1.0 + 0.20 * uTint,\n"
    "                  1.0 - 0.30 * uTemperature - 0.10 * uTint);\n"
    "        c = c * uGain + uLift;\n"
    "        c = (c - 0.5) * uContrast + 0.5;\n"
    "        float l = dot(c, vec3(0.2126, 0.7152, 0.0722));\n"
    "        c = mix(vec3(l), c, uSaturation);\n"
    "    }\n"
    /* A C1 toe replaces destructive negative clipping. It preserves ordering,
       texture chroma and zero radiance; the available sky scales its reach. */
    "    if (uShadowBlackLimit > 0.0) {\n"
    "        vec3 x=max(c,vec3(0.0));\n"
    "        vec3 t=vec3(uShadowBlackLimit)*(vec3(1.0)-exp(-toeInput*32.0));\n"
    "        c=max(c,x+t*exp(-x/max(t,vec3(0.00001))));\n"
    "    }\n"
    /* THE ROLLOFF IS LAST, immediately before the clamp, and it took a gate to establish
       that it belongs there. It was first placed between the grade's exposure and its
       contrast, on the reasoning that a film curve consumes scene light and the rest is
       a statement about the finished picture. That reasoning is correct for a film
       curve and this is not one: the contrast and gain that ran after it pushed every
       highlight it had just rescued straight back onto the clamp, and the measured
       rescue was ONE PIXEL in a frame with eighteen hundred clipped.
       Its job is to be the last thing between the pipeline and a display that stops at
       white. So it goes where the clamp is, and the clamp becomes the thing that only
       catches what is still out of range afterwards. */
    /* HDR SCREEN (hdr_present.h): a second run of this pass writes the GAIN, how far the
       brightest channel rises above what the shoulder below leaves of it. The same shoulder
       with its ceiling at uHdrPeak whites, so it is 1 up to tone_start and grows from there. */
    "    if (uHdrPeak > 1.0) {\n"
    "        float hp = pow(max(max(c.r, max(c.g, c.b)), 0.0), 2.2), hd = uHdrPeak - uToneStart;\n"
    "        float hg = hp < uToneStart ? 1.0 : (uHdrPeak - hd * hd / (hp + hd - uToneStart)) / fx_shoulder(hp);\n"
    "        if (uGammaOn == 1) hg = pow(hg, uGamma);\n"
    "        gl_FragColor = vec4(vec3(hg), 1.0);\n"
    "        return;\n"
    "    }\n"
    "    if (uLinOn == 1 && uToneCurve == 1)\n"
    "        c = pow(max(fx_neutral(pow(max(c, vec3(0.0)), vec3(2.2)), uNeutralToe, uToneHue), vec3(0.0)), vec3(1.0 / 2.2));\n"
    "    else if (uLinOn == 1 && uToneCurve == 2)\n"
    "        c = fx_agx(pow(max(c, vec3(0.0)), vec3(2.2)));\n"
    "    else\n"
    "    if (uToneOn == 1) c = fx_rolloff(c, uToneKnee);\n"
    "    c = clamp(c, 0.0, 1.0);\n"
    "    if (uGammaOn == 1) c = pow(c, vec3(uGamma));\n"
    /* Fog is cosmetic coverage, sampled after all light/grade/toe operations. */
    "    if (uFogFinal > 0.0 || uFogNoise > 0.0) {\n"
    "        float fog=texture2D(uFogMask,uv).r;\n"
    "        c *= 1.0 - fog*uFogFinal;\n"
    "        float grain=fract(sin(dot(gl_FragCoord.xy,vec2(12.9898,78.233)))*43758.5453)-0.5;\n"
    "        c += grain*(uFogNoise/255.0)*4.0*fog*(1.0-fog);\n"
    "        c = max(c,vec3(0.0));\n"
    "    }\n"
    /* Triangular noise two steps wide, the least that hides every step, from two draws of
       interleaved gradient noise. Fixed to the pixel, so a still picture stays still.
       Black stays black: an OLED pixel that is off should stay off. */
    "    if (uDither == 1) {\n"
    "        float a = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));\n"
    "        float b = fract(52.9829189 * fract(dot(gl_FragCoord.yx + 31.7, vec2(0.06711056, 0.00583715))));\n"
    "        c += (a - b) / 255.0 * step(vec3(1.0 / 255.0), c);\n"
    "    }\n"
    "    gl_FragColor = vec4(c, 1.0);\n"
    "}\n";

const char* FX_FS_CRT =
    "#version 120\n"
    "varying vec2 uv;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec2  uSize;\n"
    "uniform float uScan, uMask, uCurve, uBleed, uVig;\n"
    "void main() {\n"
    "    vec2 t = uv;\n"
    "    if (uCurve > 0.0) {\n"
    "        vec2 p = t * 2.0 - 1.0;\n"
    "        float r2 = dot(p, p);\n"
    "        p *= 1.0 + uCurve * r2;\n"
    "        t = p * 0.5 + 0.5;\n"
    "        if (t.x < 0.0 || t.x > 1.0 || t.y < 0.0 || t.y > 1.0) {\n"
    "            gl_FragColor = vec4(0.0, 0.0, 0.0, 1.0); return;\n"
    "        }\n"
    "    }\n"
    "    vec3 c = texture2D(uTex, t).rgb;\n"
    /* Composite bleed smears to the RIGHT only, the way a real signal's rise time
       does: the beam is still catching up with the last transition. A symmetric blur
       is just a blur and reads as an out-of-focus monitor instead of a cable. */
    "    if (uBleed > 0.0) {\n"
    "        float px = 1.0 / uSize.x;\n"
    "        vec3 s1 = texture2D(uTex, t - vec2(px, 0.0)).rgb;\n"
    "        vec3 s2 = texture2D(uTex, t - vec2(px * 2.0, 0.0)).rgb;\n"
    "        c = mix(c, c * 0.55 + s1 * 0.30 + s2 * 0.15, uBleed);\n"
    "    }\n"
    /* Scanlines off the OUTPUT row, so they stay one pixel apart whatever the window
       size and never alias into a moire against the render scale. */
    "    float sl = abs(sin(t.y * uSize.y * 3.14159265));\n"
    "    c *= mix(1.0, sl, uScan * 0.85);\n"
    /* The aperture grille: three-phosphor triads across the screen. */
    "    float ph = floor(mod(floor(gl_FragCoord.x) + 0.5, 3.0));\n"
    "    vec3 mask = vec3(ph == 0.0 ? 1.0 : 0.72,\n"
    "                     ph == 1.0 ? 1.0 : 0.72,\n"
    "                     ph == 2.0 ? 1.0 : 0.72);\n"
    "    c *= mix(vec3(1.0), mask, uMask);\n"
    /* Scanlines and the mask both take light away; give it back so moving the slider
       changes the TEXTURE of the picture and not its exposure. */
    "    c *= 1.0 + 0.55 * uScan + 0.25 * uMask;\n"
    "    if (uVig > 0.0) {\n"
    "        vec2 p = uv * 2.0 - 1.0;\n"
    "        c *= 1.0 - uVig * 0.6 * dot(p, p);\n"
    "    }\n"
    "    gl_FragColor = vec4(clamp(c, 0.0, 1.0), 1.0);\n"
    "}\n";

const char* FX_FS_COPY =
    "#version 120\n"
    "varying vec2 uv;\n"
    "uniform sampler2D uTex;\n"
    "void main() { gl_FragColor = vec4(texture2D(uTex, uv).rgb, 1.0); }\n";

/* ==== GTAO: GROUND-TRUTH AMBIENT OCCLUSION =============================================
   Jimenez, Wu, Pesce and Jarabo, "Practical Real-Time Strategies for Accurate Indirect
   Occlusion" (2016), in the form Intel's XeGTAO later made widely known. It replaces the
   hemisphere occlusion in the light pass when ao_mode is 1.

   WHAT IT ASKS. For a pixel, cut the scene with a few planes that contain the eye ray
   (the SLICES, each one a direction across the screen), and in each one walk outward
   both ways through the depth buffer to find how high the surroundings rise above the
   pixel: the HORIZON on each side. The sky this pixel can see in that slice is the arc
   between the two horizons, clipped to the surface's own hemisphere, and the integral of
   the cosine over that arc has a closed form. The average over the slices is the
   visibility, 1 on open ground, about a half in the corner where a wall meets a floor.
   Unlike the hemisphere test it does not count samples that happen to land behind
   something; it measures an angle, so it darkens a corner by how much sky the corner
   actually loses and grades softly into open ground.

   ONLY THE SKY ABOVE THE PIXEL'S HORIZON COUNTS (gtao_sky, on by default). The plain
   search measures the hemisphere around the normal, and on anything that is not level
   ground part of that hemisphere faces the ground: a hull's flank in the open was
   darkened by the ground beside it, which the light pass's own sky term already accounts
   for by lighting a flank less than a roof, and the plane rebuilt from depth tilted along
   a flat wall top's edge enough to read the top's own surface as an occluder there. Cut
   to the half of each slice above the horizontal plane, the floor still darkens at a
   wall's foot (the wall rises above it) and the wall's foot is left alone (the floor
   does not).

   AN OCCLUDER FURTHER THAN THE RADIUS DOES NOT COUNT, faded over the last part of it
   (the falloff), which is what stops a hull standing in front of distant ground from
   shadowing that ground: the depth buffer holds surfaces, not solids.

   ITS OWN TARGET, AT THE SCENE'S OWN RESOLUTION. The radius is 0.6 of a cell, which from
   this camera is thirty to sixty pixels: a half-resolution pass would put the contact
   line under a tank on two-pixel blocks and need a depth-aware upsample, a third pass,
   to put it back. Measured at 1600x900 the pass and its blur cost 0.7 to 1.3 ms more
   than the hemisphere occlusion they replace, which the edge is worth.

   NOISE, AND WHY IT IS STILL DETERMINISTIC. Three slices and four steps a side is far
   too few on their own; each pixel turns its slices by interleaved gradient noise and
   offsets its steps by a 4x4 ordered pattern, both functions of the pixel's position
   only, and the blur after it averages neighbouring pixels' different answers into one.
   uFrame turns the pattern from frame to frame for a temporal accumulator to average;
   it is 0, a fixed pattern, unless something sets g_fxGtaoFrame.

   THE TARGET is RGBA8: red the visibility, green and blue the pixel's distance from the
   eye as a 16-bit fixed point number over uRange cells, which the blur needs and could
   otherwise only have by reconstructing every tap. */
const char* FX_FS_GTAO_BODY =
    "varying vec2 uv;\n"
    "uniform sampler2D uDepth;\n"
    "uniform sampler2D uGNorm;\n"
    "uniform int   uGNormOn;\n"
    "uniform vec3  uCamPos;\n"
    "uniform vec2  uSize;\n"
    "uniform float uRadius, uFalloff, uFrame, uRange, uSkyOnly;\n"
    "uniform int   uSlices, uSteps;\n"
    /* The cosine-weighted integral of the slice from V to angle t, signed, so the arc
       from a to b is gtao_arc(b) - gtao_arc(a) wherever a and b lie (the closed form of
       Jimenez et al. holds on both sides of V once the sign of t is put back). */
    "float gtao_arc(float t, float nAng, float cosN, float sinN) {\n"
    "    return sign(t) * 0.25 * (cosN - cos(2.0 * t - nAng) + 2.0 * t * sinN);\n"
    "}\n"
    "vec2 gtao_pack(float z) {\n"
    "    float v = floor(clamp(z / uRange, 0.0, 1.0) * 65535.0 + 0.5);\n"
    "    float hi = floor(v / 256.0);\n"
    "    return vec2(hi, v - hi * 256.0) / 255.0;\n"
    "}\n"
    "float gtao_ign(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }\n"
    "float gtao_bayer2(vec2 a) { return mod(3.0 * a.x + 2.0 * a.y, 4.0); }\n"
    "float gtao_bayer4(vec2 p) { return 4.0 * gtao_bayer2(mod(p, 2.0)) + gtao_bayer2(mod(floor(p * 0.5), 2.0)); }\n"
    /* The depth texture is nearest-filtered, so a tap's depth belongs to its texel's
       centre and is reconstructed there; anywhere else it lands off its own plane. */
    "vec3 gtao_pos(vec2 t, out float dt) {\n"
    "    t = (floor(t * uSize) + 0.5) / uSize;\n"
    "    dt = texture2D(uDepth, t).r;\n"
    "    return fx_world(t, min(dt, 0.999989));\n"
    "}\n"
    "void main() {\n"
    "    vec2 px = floor(uv * uSize);\n"
    "    vec2 tc = (px + 0.5) / uSize;\n"
    "    float d = texture2D(uDepth, tc).r;\n"
    "    vec3 P = fx_world(tc, min(d, 0.999989));\n"
    "    float dist = length(P - uCamPos);\n"
    "    vec2 zpk = gtao_pack(dist);\n"
    "    if (d >= 0.99999) { gl_FragColor = vec4(1.0, zpk, 1.0); return; }\n"
    "    vec3 V = (uCamPos - P) / max(dist, 1e-5);\n"
    /* THE NORMAL. A hull or a canopy that wrote its own smooth normal into the class
       target keeps it (a canopy's cards would otherwise each be a plane of their own);
       the cartridge's tree cards face up, as the light pass treats them; everything
       else, the ground included, takes the plane rebuilt from depth, from whichever
       neighbour on each axis is nearer in depth so a silhouette does not tilt it. The
       ground's smooth normal is not used here on purpose: the horizon search walks the
       faceted surface the depth buffer holds, and measured against a normal that is not
       that facet's, half of every facet reads as an occluder of the other half. */
    "    vec3 N = vec3(0.0);\n"
    "    bool haveN = false;\n"
    "    if (uGNormOn == 1) {\n"
    "        vec4 gn = texture2D(uGNorm, tc);\n"
    "        if (gn.a > 0.242 && gn.a < 0.25) { N = vec3(0.0, 1.0, 0.0); haveN = true; }\n"
    "        else if (gn.a > 0.30 && gn.a <= 0.75) {\n"
    "            vec3 g = gn.xyz * 2.0 - 1.0;\n"
    "            if (dot(g, g) > 0.01) { N = normalize(g); haveN = true; }\n"
    "        }\n"
    "    }\n"
    "    if (!haveN) {\n"
    "        vec2 e = 1.0 / uSize;\n"
    "        float dd;\n"
    "        vec3 Pr = gtao_pos(tc + vec2(e.x, 0.0), dd), Pl = gtao_pos(tc - vec2(e.x, 0.0), dd);\n"
    "        vec3 Pu = gtao_pos(tc + vec2(0.0, e.y), dd), Pd = gtao_pos(tc - vec2(0.0, e.y), dd);\n"
    "        vec3 ax = abs(dot(Pr - P, V)) < abs(dot(P - Pl, V)) ? Pr - P : P - Pl;\n"
    "        vec3 ay = abs(dot(Pu - P, V)) < abs(dot(P - Pd, V)) ? Pu - P : P - Pd;\n"
    "        N = normalize(cross(ax, ay));\n"
    "        if (dot(N, V) < 0.0) N = -N;\n"
    "    }\n"
    /* The radius on screen: one pixel to the side at this depth is pw cells. */
    "    float pw = length(fx_world(tc + vec2(1.0 / uSize.x, 0.0), min(d, 0.999989)) - P);\n"
    "    float rpx = min(uRadius / max(pw, 1e-6), 256.0);\n"
    "    if (rpx < 1.0) { gl_FragColor = vec4(1.0, zpk, 1.0); return; }\n"
    "    float noiseA = gtao_ign(px + 5.588238 * uFrame);\n"
    "    float noiseB = fract((gtao_bayer4(px) + 0.5) / 16.0 + 0.6180339887 * uFrame);\n"
    "    float minS = 1.3 / rpx;\n"
    "    float fallInv = 1.0 / max(uFalloff * uRadius, 1e-4);\n"
    "    float vis = 0.0, skyVis = 0.0, skyRef = 0.0;\n"
    "    for (int s = 0; s < 4; s++) {\n"
    "        if (s >= uSlices) break;\n"
    "        float phi = (float(s) + noiseA) * 3.14159265 / float(uSlices);\n"
    "        vec2 dir = vec2(cos(phi), sin(phi));\n"
    /* The slice in the world: the eye ray and the direction one pixel along dir at
       this depth span it. Angles are measured from V, positive toward +dir. */
    "        vec3 dirW = fx_world(tc + dir / uSize, min(d, 0.999989)) - P;\n"
    "        vec3 ortho = dirW - V * dot(dirW, V);\n"
    "        ortho /= max(length(ortho), 1e-6);\n"
    "        vec3 axis = cross(ortho, V);\n"
    "        vec3 projN = N - axis * dot(N, axis);\n"
    "        float projLen = length(projN);\n"
    "        float cosN = clamp(dot(projN, V) / max(projLen, 1e-4), 0.0, 1.0);\n"
    "        float nAng = sign(dot(ortho, projN)) * acos(cosN);\n"
    "        float lowP = cos(nAng + 1.5707963), lowM = cos(nAng - 1.5707963);\n"
    "        float hcP = lowP, hcM = lowM;\n"
    "        for (int j = 0; j < 8; j++) {\n"
    "            if (j >= uSteps) break;\n"
    "            float sN = (float(j) + noiseB) / float(uSteps);\n"
    "            sN = sN * sN + minS;\n"
    "            vec2 off = dir * (sN * rpx) / uSize;\n"
    "            float dp;\n"
    "            vec2 tp = tc + off;\n"
    "            if (tp.x > 0.0 && tp.x < 1.0 && tp.y > 0.0 && tp.y < 1.0) {\n"
    "                vec3 H = gtao_pos(tp, dp) - P;\n"
    "                float hl = length(H);\n"
    "                if (dp < 0.99999 && hl > 1e-5) {\n"
    "                    float w = clamp((uRadius - hl) * fallInv, 0.0, 1.0);\n"
    "                    hcP = max(hcP, mix(lowP, dot(H, V) / hl, w));\n"
    "                }\n"
    "            }\n"
    "            tp = tc - off;\n"
    "            if (tp.x > 0.0 && tp.x < 1.0 && tp.y > 0.0 && tp.y < 1.0) {\n"
    "                vec3 H = gtao_pos(tp, dp) - P;\n"
    "                float hl = length(H);\n"
    "                if (dp < 0.99999 && hl > 1e-5) {\n"
    "                    float w = clamp((uRadius - hl) * fallInv, 0.0, 1.0);\n"
    "                    hcM = max(hcM, mix(lowM, dot(H, V) / hl, w));\n"
    "                }\n"
    "            }\n"
    "        }\n"
    /* The visible arc, clipped to the hemisphere, and its cosine-weighted integral. */
    "        projLen = mix(projLen, 1.0, 0.05);\n"
    "        float h0 = -acos(clamp(hcM, -1.0, 1.0));\n"
    "        float h1 =  acos(clamp(hcP, -1.0, 1.0));\n"
    "        h0 = nAng + clamp(h0 - nAng, -1.5707963, 1.5707963);\n"
    "        h1 = nAng + clamp(h1 - nAng, -1.5707963, 1.5707963);\n"
    "        float sinN = sin(nAng);\n"
    "        float i0 = (cosN + 2.0 * h0 * sinN - cos(2.0 * h0 - nAng)) * 0.25;\n"
    "        float i1 = (cosN + 2.0 * h1 * sinN - cos(2.0 * h1 - nAng)) * 0.25;\n"
    "        vis += projLen * (i0 + i1);\n"
    /* THE SKY'S PART OF THE SAME SLICE. World up, projected into the slice, sits at
       upA from V; the half of the slice within a right angle of it is above the
       horizontal plane through P, and only that half was ever sky. The same visible arc
       is cut to it, and so is the arc an open surface would see, and the slices' sums
       of the two are divided below. So the floor a wall stands on, the ground beside a
       hull's flank and a flat top's own surface, which all lie at or below that plane,
       hide no sky; a wall rising beside the floor, a hull beside the ground and a turret
       on a deck still do. */
    "        float uo = ortho.y, uvv = V.y;\n"
    "        if (uo * uo + uvv * uvv > 1e-6) {\n"
    "            float upA = atan(uo, uvv);\n"
    "            float sa = max(h0, upA - 1.5707963), sb = min(h1, upA + 1.5707963);\n"
    "            float ra = max(nAng - 1.5707963, upA - 1.5707963);\n"
    "            float rb = min(nAng + 1.5707963, upA + 1.5707963);\n"
    "            if (sb > sa) skyVis += projLen * max(gtao_arc(sb, nAng, cosN, sinN) - gtao_arc(sa, nAng, cosN, sinN), 0.0);\n"
    "            if (rb > ra) skyRef += projLen * max(gtao_arc(rb, nAng, cosN, sinN) - gtao_arc(ra, nAng, cosN, sinN), 0.0);\n"
    "        } else {\n"
    "            skyVis += projLen * (i0 + i1);\n"
    "            skyRef += projLen * (gtao_arc(nAng + 1.5707963, nAng, cosN, sinN) - gtao_arc(nAng - 1.5707963, nAng, cosN, sinN));\n"
    "        }\n"
    "    }\n"
    "    vis = clamp(vis / float(uSlices), 0.0, 1.0);\n"
    /* A surface that faces the ground sees almost no sky to lose: the small constant
       takes such a pixel smoothly to fully visible rather than dividing by nothing. */
    "    float skyK = 0.05 * float(uSlices);\n"
    "    float visSky = clamp((skyVis + skyK) / (skyRef + skyK), 0.0, 1.0);\n"
    "    vis = mix(vis, visSky, clamp(uSkyOnly, 0.0, 1.0));\n"
    "    gl_FragColor = vec4(vis, zpk, 1.0);\n"
    "}\n";

/* THE BLUR: one axis per pass, run twice. A Gaussian in pixels, with each tap weighed
   by how far its depth sits from where the centre's own surface would be at that tap
   (the centre's depth plus its slope along this axis, taken from whichever neighbour is
   nearer). So a tap on the same surface counts in full even on ground seen at a glancing
   angle, and a tap on a hull standing in front of it, or on ground behind a hull's edge,
   counts for nothing: the occlusion is smoothed along surfaces and never across them.
   With uVhPack 1 (the second axis, on a frame the vehicle cards drew their mask) the
   alpha it writes is that mask's, copied texel for texel: the light pass then reads the
   occlusion and the mask from one unit (FX_LIGHT_UNITS). Nothing reads this alpha
   otherwise; the pass writes 1 there. */
const char* FX_FS_GTAO_BLUR =
    "#version 120\n"
    "varying vec2 uv;\n"
    "uniform sampler2D uTex, uVhMask;\n"
    "uniform vec2  uSize, uDir;\n"
    "uniform float uSigma, uRange;\n"
    "uniform int   uVhPack;\n"
    "float gtao_unpack(vec2 p) { p = floor(p * 255.0 + 0.5); return (p.x * 256.0 + p.y) / 65535.0 * uRange; }\n"
    "void main() {\n"
    "    vec2 tc = (floor(uv * uSize) + 0.5) / uSize;\n"
    "    vec4 c = texture2D(uTex, tc);\n"
    "    if (uVhPack == 1) c.a = texture2D(uVhMask, tc).a;\n"
    "    float z0 = gtao_unpack(c.gb);\n"
    "    if (uSigma <= 0.0 || z0 >= uRange * 0.9999) { gl_FragColor = c; return; }\n"
    "    vec2 st = uDir / uSize;\n"
    "    float zp = gtao_unpack(texture2D(uTex, tc + st).gb);\n"
    "    float zm = gtao_unpack(texture2D(uTex, tc - st).gb);\n"
    "    float g = abs(zp - z0) < abs(z0 - zm) ? zp - z0 : z0 - zm;\n"
    "    float tol = max(0.02, 0.004 * z0);\n"
    "    float k = -0.5 / (uSigma * uSigma);\n"
    "    float reach = ceil(2.0 * uSigma);\n"
    "    float sum = c.r, wsum = 1.0;\n"
    "    for (int i = 1; i <= 6; i++) {\n"
    "        float fi = float(i);\n"
    "        if (fi > reach) break;\n"
    "        float gw = exp(k * fi * fi);\n"
    "        vec4 a = texture2D(uTex, tc + st * fi);\n"
    "        vec4 b = texture2D(uTex, tc - st * fi);\n"
    "        float wa = gw * clamp(1.0 - abs(gtao_unpack(a.gb) - (z0 + g * fi)) / tol, 0.0, 1.0);\n"
    "        float wb = gw * clamp(1.0 - abs(gtao_unpack(b.gb) - (z0 - g * fi)) / tol, 0.0, 1.0);\n"
    "        sum += a.r * wa + b.r * wb;\n"
    "        wsum += wa + wb;\n"
    "    }\n"
    "    gl_FragColor = vec4(sum / wsum, c.gba);\n"
    "}\n";

GLuint g_fxPGtao = 0, g_fxPGtaoBlur = 0, g_fxPLightGtao = 0;
FxRT   g_fxGtaoA, g_fxGtaoB;
int    g_fxGtaoFrame = 0;
FxRT     g_fxTaaHist[2];
int      g_fxTaaCur = 0;
int      g_fxTaaValid = 0;
int      g_fxTaaFmt = FX_RT_FLOAT;
int      g_fxTaaW = 0, g_fxTaaH = 0;
unsigned g_fxTaaFrame = 0;
float    g_fxTaaJit[2] = { 0.0f, 0.0f };
float    g_fxTaaVP[16];
float    g_fxTaaPrevVP[16];
int      g_fxTaaCaptured = 0;
GLuint   g_fxPTaa = 0, g_fxPTaaSharpen = 0, g_fxPTaaMask = 0;
int      g_fxTaaBuilt = 0;
FxRT     g_fxTaaOut;
FxRT     g_fxTaaMask;
GLuint   g_fxTaaSnap[FX_TAA_SNAPS];
int      g_fxTaaSnapW[FX_TAA_SNAPS], g_fxTaaSnapH[FX_TAA_SNAPS];
