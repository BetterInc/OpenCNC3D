/* ====================================================================================
 *  water_mod.h -- THE SEA'S SURFACE UNDER ENHANCED: a shore field, a flow and foam.
 *
 *  TIER 2 ONLY, AND OURS. The cartridge's water is two 32x32 tiles multiplied together
 *  and slid over the terrain's own corners (draw_water, and the decode above it); that
 *  pass is untouched and is still what CLASSIC draws, what Win98 draws, and what draws
 *  here the moment anything in this file cannot run. Nothing below is decoded from the
 *  ROM. It is registered with the known gaps as an authored addition, the same standing
 *  as the sun, the clouds and the occlusion.
 *
 *  WHAT IT ADDS, in the order the complaint came:
 *
 *   1. A SHORE FIELD. The shoreline is not a cell edge: it is the alpha hole punched
 *      in the terrain tile art at texel resolution, and the rocks standing in the sea
 *      are islands in it. At load the cartridge atlas (kept as g_pack.terrainCart) is
 *      sampled through every holed cell's own UV rectangle into a map-wide mask, and
 *      a Euclidean distance transform turns that into a SIGNED distance to the nearest
 *      coast, positive on the water side. It goes up as one RGBA texture:
 *          R  signed distance, 0.5 on the coast, +-WATER_FIELD_RANGE cells at 1 / 0
 *          GB the direction out to sea (the blurred gradient), 0.5 = no direction
 *          A  1 on water, 0 on land
 *      Bilinear sampling of R crosses the coast continuously, so a band drawn at
 *      "sd < 0.7 cells" hugs the art's own edge and rings every rock.
 *
 *   2. A FLOW. The tiles no longer slide as one sheet. Each pixel's UV is pushed
 *      along a flow vector: the current's bearing out at sea, turned toward the coast
 *      inside the foam band, which is what a wave does. Pushing a UV along a field
 *      that varies in space stretches the texture, so the push is done twice half a
 *      cycle apart and the two are cross-faded (the two-phase flow-map trick), which
 *      keeps the stretch bounded and the seam invisible.
 *
 *   3. FOAM AND SHALLOWS. Inside the band, crests roll toward the coast at a fixed
 *      spacing, broken up by the water art itself so no two stretches foam alike, and
 *      a thin wet rim sits right on the edge. The wash thins over the shallows so the
 *      sea floor shows through, and darkens slowly out in deep water.
 *
 *  DETERMINISM. The only clock is g_fxTime, the post chain's, which the host sets from
 *  the ENGINE frame: two --shot runs of the same script are the same picture. The field
 *  is built once per pack from data the pack already carries.
 *
 *  EVERY NUMBER IS A DIAL in fx_state.h ("3c  WATER  (ours)"); water_fx 0 draws the
 *  cartridge's pass through the same binary, which is what the gate uses as its trap.
 *
 *  TWO GROUNDS, ONE SEA. Everything above reads a SOURCE rather than the pack directly:
 *  the cells (their atlas rectangles and which are holed), the cut those holes come from,
 *  the sheet the ground draws (for the land under the water), and the sea's base texture.
 *  Under Tiberian Dawn the source is the pack, exactly as before: the cartridge atlas's
 *  alpha is the cut. Enhanced Temperate shares RA’s W2 painting; other theatres and
 *  missing-asset fallbacks retain WATER1 x WATER2. Under the Red Alert module's Enhanced
 *  ground (ra3d_terrain.h) the source is Red Alert's map: its cut is read off the 1995
 *  tiles' palette indices, the sheet is Red Alert's own, and the base is the painting
 *  Red Alert's ground draws for its open water (W2, or W1), alone, sampled at its own
 *  scale (WATER_RA_BASE below). Every dial, the field, the foam and the waves
 *  are the same code for both. What differs on Red Alert's ground, each
 *  because its art is a painting rather than a cut tile:
 *   - the floor under the sea is the painted ground itself, not the cartridge's BOTTOM;
 *   - the soft coast fades the painted water out into the sea rather than straddling
 *     the cut, and the wash and foam lie only where the ground lets the sea through;
 *   - THE HUE IS THE PAINTING'S. water_natural (the ease of the cartridge's cobalt toward
 *     a greyer, greener sea) is compiled out of the Red Alert variant: on Red Alert's
 *     already grey-blue painting it turned the sea teal. Its dial still drives Tiberian
 *     Dawn's sea exactly as before; the darkening, the depth, the rim and the rain's grey
 *     change no hue and apply to both;
 *   - where the 1995 cut says sea over a painting's land, the painting decides: a floor
 *     that is not blue against its own brightness is left as painted, and the pale rim
 *     fades out where the painted water is not blue (WATER_FS, SHORE_FS).
 * ==================================================================================== */
#ifndef OPENCNC3D_WATER_MOD_H
#define OPENCNC3D_WATER_MOD_H

#include "rain_glsl.h"
#include "water_reflection.h"
/* Banded texture reads, for the builds below that need pixels only the card holds; the
   ground surface (terrain_surface.h, included later) reads its coast alpha through it too. */
#include "gl_readback.h"

/* ---------------------------------------------------------------------------------- *
 *  THE SOURCE. Red Alert's ground fills g_waterRa when it builds its sheet; Tiberian
 *  Dawn's is the pack and needs nothing filled. water_src_ra() decides per call, and it
 *  is the same test that decides whose ground draw_frame lays.
 * ---------------------------------------------------------------------------------- */
struct WaterRaSource {
    bool ok = false;                    /* a sea can be drawn on this map             */
    std::vector<int> grassMasks; // native mask slot for each RA map cell
    std::vector<unsigned char> swashRivers; // native RV/ford/falls/bridge cells
    std::vector<int> bedMasks; // explicit source ground mattes for cliff material samples
    std::vector<unsigned char> bedCliffs; // native cliff families, for submerged material continuity
    std::vector<PackCell> cell;         /* one per map cell, holed where it has water */
    /* THE CUT, at the 1995 tile's 24 texels a cell, laid out exactly as the ground's
       sheet is at 1/k of its size (so a cell's normalised rectangle addresses both):
       0 water, 255 land, one byte a texel. */
    std::vector<unsigned char> cut;
    int cutW = 0, cutH = 0;
    PackTex sheet = PackTex();          /* the sheet the ground draws: gl, w, h, uw, uh */
    int sheetKey = -1;                  /* stands in for terrain_atlas_index()        */
    GLuint base = 0;                    /* the open water's painting, GL_REPEAT       */
    GLuint white = 0;                   /* the second layer's stand-in: one white texel */
    float baseRepeats = 0.5f;           /* repeats of the base a cell                 */
    float grainMean = 0.5f, grainInv = 2.0f;
    int wetCells = 0;
};
extern WaterRaSource g_waterRa;
static inline bool water_src_ra(void) { return ra3d_own_ground(); }

static const std::vector<PackCell>& water_cells(void)
{
    return water_src_ra() ? g_waterRa.cell : g_pack.cell;
}
#include "water_plane.h"

/* The atlas the ground is drawing, as an index (Tiberian Dawn's own; Red Alert's stands in
   for one) and as the texture behind it. */
static int water_atlas_index(void)
{
    return water_src_ra() ? g_waterRa.sheetKey : terrain_atlas_index();
}
static const PackTex& water_atlas(int ai)
{
    return water_src_ra() ? g_waterRa.sheet : g_pack.tex[ai];
}
/* THE BASE. Red Alert's painting is one texture repeating every 1 / baseRepeats cells and
   is the sea's colour by itself, so it takes the first unit and the second layer
   multiplies by white. WATER_RA_BASE compiles the shaders' Red Alert variant: the motion
   that slides the base is scaled to the base's own repeat, so the sea moves as far on the
   ground per second as Tiberian Dawn's does. */
/* The approved RA Temperate W2 painting is also TD Enhanced's sea material.
   This source changes only colour/detail sampling: TD retains its own coast cut,
   sand, islands, water geometry, simulation and Classic/N64 water.
   WINTER and SNOW each take their OWN bank's approved W2 instead (waterbase_<BANK>.pack,
   tools/bakery/pack_coast_masks.py): the sea there is the colour its painted tiles were
   approved in, not temperate's. The pack loaded is kept by name, so a session that
   moves between banks loads the one the map needs. */
struct WaterTdPainting {
    bool tried = false;
    GLuint base = 0, white = 0;
    float grainMean = 0.5f, grainInv = 2.0f;
    const char* file = 0;
};
extern WaterTdPainting g_waterTdPainting;
static const char* water_td_painting_file(void)
{
    if (!strcmp(g_pack.theater, "TEMPERAT") || !strcmp(g_pack.theater, "DESERT") || !strcmp(g_pack.theater, "SAND")) return "waterbase_RA_TEMPERAT.pack";
    if (!strcmp(g_pack.theater, "WINTER")) return "waterbase_WINTER.pack";
    if (!strcmp(g_pack.theater, "SNOW")) return "waterbase_SNOW.pack";
    return 0;
}
bool water_td_painting(void);
static bool water_painted_base(void) { return water_src_ra() || water_td_painting(); }
float water_reference_look(void);

static GLuint water_base1(void) { return water_src_ra() ? g_waterRa.base : water_td_painting() ? g_waterTdPainting.base : g_pack.tex[g_pack.waterTex1].gl; }
static GLuint water_base2(void) { return water_src_ra() ? g_waterRa.white : water_td_painting() ? g_waterTdPainting.white : g_pack.tex[g_pack.waterTex2].gl; }
/* The level ground's light, 160/255 (terrain_shade's flat value), which a painting made
   to be drawn as ground is seen under. */
#define WATER_RA_BASE_GAIN (160.0f / 255.0f)
static float  water_base_repeats(void) { return water_src_ra() ? g_waterRa.baseRepeats : water_td_painting() ? 0.5f : WATER_REPEATS_PER_CELL; }

/* THE RAIN'S SIDE OF THE SEA, defined in rain_mod.h (included by the host right after
   this file). Forward-declared the way draw_terrain declares this file's own hooks. */
void  rain_wave_uniforms(GLuint prog, int step);
void  rain_water_uniforms(GLuint prog);

/* Texels of shore field per world cell, at most. A 64-cell map gets 12 (the tile art is
   24 to the cell, so the coast is placed to half a texel); bigger maps halve it until
   the field is no wider than WATER_FIELD_MAXW, so an XL map cannot ask for a texture
   the driver will refuse. */
#define WATER_FIELD_RES    12
#define WATER_FIELD_MAXW   1536
/* THE LARGEST TERRAIN SHEET THE COAST IS BUILT FROM (the land under the water and the
   soft coast both read the whole sheet back once per map). It was 4096 x 4096, which every
   sheet fitted until the Enhanced terrain: 144 texels a cell makes a sheet 4212 to 4992
   wide, and over the limit the coast quietly had neither the sand under the water nor the
   fade. 8192 x 8192 holds them with room; the read-back is a temporary copy of 75 to 97 MB
   for the Enhanced sheets, and the soft coast keeps a second sheet of that size. */
#define WATER_ATLAS_MAX_TEXELS (8192L * 8192L)

/* The distance the field can express, in cells, either side of the coast. */
#define WATER_FIELD_RANGE  16.0f

extern GLuint g_waterFieldTex;
/* THE NEAREST LAND'S COLOUR, per field texel, read from the atlas that is drawn: what
   the sand under the water looks like, wherever the coast is. */
extern GLuint g_waterLandTex;
extern GLuint g_waterBedPatternTex;
extern int    g_waterFieldAtlas;      /* terrain_atlas_index() it was read from */
extern GLuint g_waterFieldAtlasGL;
extern int    g_waterFieldW, g_waterFieldH, g_waterFieldRes;
extern char   g_waterFieldScen[20];
extern int    g_waterFieldRect[4];   /* the play rectangle it was built for */
extern int    g_waterFieldWet, g_waterFieldShore, g_waterFieldCells, g_waterFieldRiver;
extern float  g_waterFieldBearing, g_waterFieldRiverW;   /* the dials the rivers were run with */
extern float  g_waterGrainMean, g_waterGrainInv, g_waterMean2;
/* 1 for a cell that is holed or touches a holed cell: the cells the shore pass draws. */
extern std::vector<unsigned char> g_waterCoastCell;
float water_swash_coast_at(float wx,float wz);
#include "water_shore_cache.h"
/* CPU acoustic map: 0 dry, 1 ocean/lake, 2 river, from the same wet/component mask. */
struct WaterAudioSource { float x, z; bool river; };
extern std::vector<unsigned char> g_waterAudioClass;
extern std::vector<WaterAudioSource> g_waterAudioSources;
/* THE FOAM ITSELF: one tileable RGBA texture, generated from the same value noise the
   cloud deck uses (fx_cloud.h), never shipped. R is the broad wisps (base lattice 4),
   G the finer ones (base 8), two octaves each, both histogram-equalised so a threshold
   on them means a coverage. Built once per process; nothing a dial does can
   invalidate it. */
extern GLuint g_waterFoamTex;
extern GLuint g_waterFoamGreyTex;
#define WATER_FOAM_SIZE 256
void water_foam_boot(void);
/* THE SURFACE'S NORMAL MAP, generated like the foam sheet: a height field of the same
   value noise (a broad octave and a finer one), its slopes turned into a tangent-space
   normal, tileable by construction. Two reads of it at different scales, drifting in
   different directions, are what make the surface ripple; the Half-Life 2 water the
   director pointed at is built the same way, a scrolled normal map under a Fresnel
   blend of what is below the surface and what is above it, with a sun glint. */
extern GLuint g_waterNormalTex;
#define WATER_NORMAL_SIZE 256
void water_normal_boot(void);

void water_textures_prepare(void);
extern GLuint g_waterSceneTex;
extern int    g_waterSceneW, g_waterSceneH;
void water_scene_grab(int* outW, int* outH);
/* Retained only for script capture compatibility. Water reflections are retired:
   no target is allocated and no mirrored scene is rendered. */
static const FxRT g_waterReflRT = {};
extern GLuint g_waterProg;
extern int    g_waterProgTried;

/* One-dimensional squared Euclidean distance transform (Felzenszwalb & Huttenlocher).
   f is the per-sample cost (0 on a source, WATER_EDT_INF elsewhere); d gets the
   squared distance to the nearest source and arg the index of the sample that won.
   v and z are scratch of n and n+1. */
#define WATER_EDT_INF 1.0e12
void water_edt_1d(const double* f, double* d, int* arg, int n, int* v, double* z);

void water_edt_2d(const unsigned char* src, float* out, int* nearest, int w, int h);

void water_box_blur(float* a, int w, int h, int r);

#include "water_coast_feather.h"

static void water_land_forget(void);

void water_field_free(void);

void water_grain_measure(void);

/* THE LAND UNDER THE WATER, AND WHY IT IS ITS OWN STEP. Everything else in the field is
   read from the CARTRIDGE atlas's alpha, which is the same whatever the ground draws
   with, so it is built once per map. This step alone reads the atlas on screen, and the
   graphics modes change that atlas: rebuilding the whole field for it cost 0.55 to 0.68 s
   of one frame on SCG01EA, on every SPACE into Enhanced. So the arrays
   this step needs are kept after the build, and each atlas's land texture is kept in a
   small cache (water_land_for). */
extern std::vector<unsigned char> g_wfWet, g_wfRiver, g_wfSwashRiver;
extern std::vector<int>           g_wfNearLand, g_wfNearWater;
extern std::vector<float>         g_wfDDry;
extern int                        g_wfW, g_wfH, g_wfRes;

/* WHAT THE LAND TEXTURE'S BUILD HOLDS in system memory at once, its own vectors and
   the bed material's, for the memory ledger: water_land_cpu_peak is the most it has held
   at any moment in this process. */
extern long long g_waterLandHeld;
static void water_land_held(long long delta)
{
    g_waterLandHeld += delta;
    memledger_peak("water_land_cpu_peak", g_waterLandHeld);
}
/* The rows read at a time when the sheet is read in bands. */
#define WATER_LAND_BAND_ROWS 256

#include "water_bed_material.h"

GLuint water_land_make(int ai);

struct WaterLandSlot { GLuint tex, bedPattern; int atlas; GLuint gl; unsigned stamp; };
extern WaterLandSlot g_waterLandSlot[3];
extern unsigned      g_waterLandStamp;

static void water_land_forget(void)
{
    for (int k = 0; k < 3; k++) {
        if (g_waterLandSlot[k].tex) glDeleteTextures(1, &g_waterLandSlot[k].tex);
        if (g_waterLandSlot[k].bedPattern) glDeleteTextures(1,&g_waterLandSlot[k].bedPattern);
        memset(&g_waterLandSlot[k], 0, sizeof g_waterLandSlot[k]);
    }
}

GLuint water_land_for(int ai);

/* Build the field for the loaded pack. False when the pack cannot supply one (no
   atlas kept, no holed cell), in which case the cartridge's pass draws. */
#include "coast_mask.h"
/* The banks whose Enhanced sheet takes its sea cut from the saved coast coverage
   (coast_mask.h) rather than from the cartridge atlas's alpha. WINTER and SNOW are here
   because they have no other cut: the console has no winter theater, and their 1995
   tiles paint the water, so without the coverage no cell is wet, the field is never
   built and the sea stays the painted tiles, square seams and all. */
static bool water_coast_mask_bank(void)
{
    return !strcmp(g_pack.theater,"TEMPERAT") || !strcmp(g_pack.theater,"DESERT") || !strcmp(g_pack.theater,"SAND")
        || !strcmp(g_pack.theater,"WINTER") || !strcmp(g_pack.theater,"SNOW");
}
static bool water_painted_cut_td(void)
{
    return !water_src_ra() && terrain_atlas_index()==g_pack.terrainTexEnh && water_coast_mask_bank();
}

static GLuint water_coast_atlas_gl(int ai);
extern bool g_waterFieldPaintedCut;
/* THE FLOOR UNDER A PAINTED BANK'S SEA. Tiberian Dawn's floor is the cartridge's BOTTOM
   tile, a pale gravel bed, and under the surface's translucency it turned WINTER's and
   SNOW's blue painted sea a milky green (the same thing Red Alert's ground found, which is
   why its floor is its own painted water: ra3d_draw_floor). These two banks have no
   cartridge sea of their own; the colour their maps were approved in is their painted open
   water. So their floor is that painting (the bank's W2, the sea's base texture, at the
   base's own scale), lit exactly as level ground is, and the surface, the wash and the
   refraction draw over it as everywhere else. A plain repeating texture, not each cell's
   own painted tile, so the floor cannot carry the tiles' square seams back under the sea.
   TEMPERAT and DESERT keep BOTTOM under their own approved looks. */
static bool water_fx_wanted(void);
bool water_painted_floor(void);

/* Counts the builds, so a reader of the field (the ambience's ocean coverage) can tell a
   rebuilt field from the one it last read even where the storage is reused. */
extern unsigned g_waterFieldBuilds;
bool water_field_build(void);

/* THE LAST BUILD THAT FOUND NO WATER, and exactly what it was asked with. A map with no
   holed cell answers "no field" on every frame, and finding that out costs two full-grid
   masks and a pass over every cell, so the answer is kept until something it depends on
   moves: any input the positive check in water_field_sync compares, or g_cellHolesGen,
   which is how a map that gains water in the editor still builds its field on the next
   frame. A failed build has already freed the field, so skipping the retry leaves every
   global exactly as the retry would have left it. */
struct WaterFieldNone {
    bool     valid;
    char     scen[sizeof g_pack.scen];
    int      gridW, gridH, rect[4], atlas;
    GLuint   atlasGL;
    float    bearing, riverW;
    unsigned holesGen, groundGen;
};
extern WaterFieldNone g_waterFieldNone;

static GLuint water_field_atlas_gl(int ai)
{
    if (water_src_ra()) return water_atlas(ai).gl;
    return (ai >= 0 && ai < (int)g_pack.tex.size()) ? g_pack.tex[ai].gl : 0;
}

bool water_field_none_holds(void);

void water_field_none_note(void);

bool water_field_sync(void);

/* ---------------------------------------------------------------------------------- *
 *  THE WAVE FIELD: a light physics simulation on the surface, and the boats' wakes.
 *
 *  The director, on the first wake: "the wake has clear hard lines and doesn't look
 *  like it's actually affecting the water either. You could add some light physics
 *  simulation to the water as well, to make it bounce more realistically." So the
 *  wake is no longer a strip painted on the sea: it is the sea. A height field over the
 *  whole map (four texels a cell, two floats a texel: this step's height and the last
 *  step's) runs the wave equation once per ENGINE tick on the GPU,
 *
 *      h[t+1] = (2 h[t] - h[t-1] + c2 * laplacian(h[t])) * damping
 *
 *  with every boat pressing on it where the hull is DRAWN (the smoothed position, so
 *  the source glides), harder the faster it goes. Land damps the height to nothing, so
 *  a ripple reaching the shore reflects off it, which is the bounce. Two textures
 *  ping-pong; a step is one quad through one small shader. The water shader then reads
 *  the height field's gradient into its normal (so the wake ripples, refracts and
 *  catches the sun like the rest of the surface) and its crests into a soft white,
 *  and nothing about it has an edge, because a wave equation has none.
 *
 *  DETERMINISM. One step per engine tick, and only when the tick advances: a paused
 *  game holds the sea still and two --shot runs step the same number of times. The
 *  arithmetic is half-float on the GPU, so the field is bit-identical on one machine
 *  and close on another, which is the same footing the rest of the chain stands on.
 * ---------------------------------------------------------------------------------- */
/* Texels a cell. It was 4, and that is the whole reason the wake broke into patches:
   the press had been narrowed to 0.045 cells, which is a FIFTH of a texel at that
   resolution, so the Gaussian fell between the samples and the field picked it up only
   where a texel happened to sit near the hull. A press must never be smaller than the
   grid that carries it: 12 texels a cell resolves a tenth of a cell, and the radius
   below is floored at one texel whatever the dial says. */
#define WAVE_RES      12        /* texels a cell */
#define WAVE_MAXW     1024
#define WAVE_MAXBOATS 8
#ifndef GL_RGBA16F_ARB
#define GL_RGBA16F_ARB 0x881A
#endif
extern FxRT   g_waveRT[2];
extern int    g_waveCur;
extern int    g_waveW, g_waveH;
extern int    g_waveFrame;
extern int    g_waveStepped;         /* steps taken since the field was cleared */
extern GLuint g_waveProg;
extern int    g_waveProgTried;
extern char   g_waveScen[20];

/* One boat as the simulation sees it: where it is drawn, and how fast it moves. */
struct WaveBoat { int id; float x, z; float lx, lz; int lastFrame; int have; };
extern std::vector<WaveBoat> g_waveBoats;

/* WHAT FLOATS IN PLACE AND BOBS (Red Alert's water crate): a source that presses the field
   where it stands, harder and softer with its bob, and never leaves the white water a
   moving hull does, so the rings it throws off are the sea's own ripples. Filled for one
   engine frame by ra3d_props_wave_sources (ra3d_props_mod.h): (x, z) in field uv, the
   press, the radius in field uv. */
#define WAVE_MAXBOBS 8
int ra3d_props_wave_sources(int frame, float out[][4], int max);
extern int g_waveBobs;                /* the sources the last step pressed with */

int water_is_boat(const SimObject& o);

extern const char* WAVE_FS;

int wave_rt_init(FxRT* rt, int w, int h);

void wave_clear(void);

int water_wave_sim(void);

float water_wave_ring(float cx, float cz, float r0, float r1);

/* The world-space programs. fx_program's vertex half is a clip-space quad for the post
   passes; the sea is geometry under the fixed pipe's own camera, so these carry their
   own vertex shaders and link the pairs here.

   THE SURFACE (WATER_VS/FS) draws the holed cells between the seabed and the terrain,
   exactly where draw_water draws, and takes with it everything draw_terrain would know
   about the cell: its atlas rectangle, the per-corner light and tint. Near the coast it
   walks back along the field to the LAND texel and lets that colour show through the
   wash, still carrying the ripple pattern: sand seen through shallow water. That is the
   "shore going into the water and fading away"; the first two drafts painted the sand
   OVER the wash and it read as a pale halo.

   THE SHORE (SHORE_VS/FS) draws after the terrain over every holed cell and its eight
   neighbours: the wash lapping a little way UP the sand (fading to nothing
   water_foam_cross cells inland), and the foam, whose crests roll over the edge. The
   opaque art edge is then a soft tone change inside a band of water rather than the
   one-texel step it used to be. */
/* Attenuate planar foam near projected opaque banks. This filter does NOT
   define the water colour feather: the complete native terrain matte composites
   after live water. Exact pixel-centre ownership still protects opaque land. */
#define WATER_CONTACT_COVERAGE_GLSL \
    "float waterProjectedCoverage(vec2 world,float sd) {\n" \
    "    vec2 uv=(floor(gl_FragCoord.xy)+0.5)/uViewport;\n" \
    "    if(texture2D(uOpaqueLand,uv).a>0.5)return 0.0;\n" \
    "    if(sd>1.0)return 1.0;\n" \
    "    vec2 scale=vec2(max(length(dFdx(world)),0.0001),max(length(dFdy(world)),0.0001));\n" \
    "    vec2 radius=clamp(vec2(0.08)/scale,vec2(1.0),vec2(12.0))/uViewport;\n" \
    "    float blocked=0.0;\n" \
    "    for(int i=1;i<=4;i++) {\n" \
    "        vec2 d=radius*(float(i)*0.25);\n" \
    "        float x=max(texture2D(uOpaqueLand,uv+vec2(d.x,0.0)).a,texture2D(uOpaqueLand,uv-vec2(d.x,0.0)).a);\n" \
    "        float y=max(texture2D(uOpaqueLand,uv+vec2(0.0,d.y)).a,texture2D(uOpaqueLand,uv-vec2(0.0,d.y)).a);\n" \
    "        blocked+=max(x,y);\n" \
    "    }\n" \
    "    return clamp(1.0-blocked*0.25,0.004,1.0);\n" \
    "}\n"

extern const char* WATER_VS;

/* Shared by water and shore film. Positive field distance is water; its negative
   gradient points inland. The sea uses its smoothly blurred GB gradient; at river mouths GB stores downstream
   flow there. The inner band excludes offshore pan and vertex UV warp entirely.
   Fixed world X/Z and signed distance form two overlapping shore coordinates. Their
   spatial weights suppress the degenerate projection; both travel continuously along
   -distance. Travel accelerates with the film's run-up and eases down during retreat.
   The integral of that smooth speed stays forward across every cycle boundary.
   Six-cell coastal sections span most of the cycle, with a C2 blend between
   their clocks and a soft opacity overlap at their sides.
   The short sea band leaves offshore UVs untouched, and blends sampled colours and
   slopes instead of deforming their coordinates. Unlike local direction*time or a
   temporal two-phase reset, this cannot accumulate UV shear or reverse during a
   crossfade. The periodic sampler loops the texture itself. No angular branch is
   needed around bays and islands.
   No "#version" line: assembled by rain_glsl_source, see WAVE_FS. */
#define WATER_COAST_FLOW_GLSL \
    "// Shared verbatim by WATER_FS, SHORE_FS and isolated swash study.\n" \
    "// No texture dependency: every consumer uses this one fixed spatial clock.\n" \
    "float coastHash(vec2 i) {\n" \
    "    return fract(sin(dot(i,vec2(127.1,311.7)))*43758.5453);\n" \
    "}\n" \
    "float coastS5(float x) {\n" \
    "    x=clamp(x,0.0,1.0);\n" \
    "    return x*x*x*(x*(x*6.0-15.0)+10.0);\n" \
    "}\n" \
    "float coastClock(vec2 world) {\n" \
    "    vec2 p=(world+vec2(2.71,-1.93))/6.0, i=floor(p), f=fract(p);\n" \
    "    vec2 edge=clamp((f-vec2(0.22))/0.56,0.0,1.0);\n" \
    "    vec2 s=edge*edge*edge*(edge*(edge*6.0-15.0)+10.0);\n" \
    "    float n=mix(mix(coastHash(i),coastHash(i+vec2(1.0,0.0)),s.x),\n" \
    "                mix(coastHash(i+vec2(0.0,1.0)),coastHash(i+vec2(1.0)),s.x),s.y);\n" \
    "    return n*0.90;\n" \
    "}\n" \
    "// Adjacent regions overlap gently; the sides lose opacity as their clocks blend.\n" \
    "float coastSectionFade(vec2 world) {\n" \
    "    vec2 f=fract((world+vec2(2.71,-1.93))/6.0);\n" \
    "    vec2 e=clamp((f-vec2(0.22))/0.56,0.0,1.0);\n" \
    "    vec2 s=e*e*e*(e*(e*6.0-15.0)+10.0);\n" \
    "    return sqrt(max(s.x,1.0-s.x)*max(s.y,1.0-s.y));\n" \
    "}\n" \
    "// Quadratic run-up and backwash reverse promptly; only Hold parks the crest.\n" \
    "// Their exact integral has area .32 before the optional peak interval.\n" \
    "float coastSurgeArea(float phase) {\n" \
    "    float up=clamp((phase-0.04)/0.24,0.0,1.0);\n" \
    "    if(phase<0.28) return 0.08*up*up*up;\n" \
    "    float back=clamp((phase-0.28)/0.72,0.0,1.0);\n" \
    "    return 0.08+0.72*(back-back*back+back*back*back/3.0);\n" \
    "}\n" \
    "float coastHeldArea(float position,float hold) {\n" \
    "    if(position<0.28) return coastSurgeArea(position);\n" \
    "    if(position<0.28+hold) return 0.08+position-0.28;\n" \
    "    return hold+coastSurgeArea(position-hold);\n" \
    "}\n" \
    "// Shared swash clock: continuous positive speed, strongest at maximum run-up.\n" \
    "// Return phase, beach surge, accumulated travel in cells, speed in cells/sec.\n" \
    "vec4 coastCycle(vec2 world,float time,float baseSpeed) {\n" \
    "    float rate=max(uWaveSpeed,0.0)/(6.0*0.35);\n" \
    "    float hold=clamp(uSwashHold,0.0,10.0)*rate, cycle=1.0+hold;\n" \
    "    float origin=coastClock(world)*cycle, tau=time*rate+origin;\n" \
    "    float position=fract(tau/cycle)*cycle;\n" \
    "    float phase=position<0.28?position:max(0.28,position-hold);\n" \
    "    float u=clamp((phase-0.04)/0.24,0.0,1.0);\n" \
    "    float advance=u*u, back=clamp((phase-0.28)/0.72,0.0,1.0);\n" \
    "    float surge=phase<0.28?advance:(1.0-back)*(1.0-back);\n" \
    "    float speed=max(baseSpeed,0.0);\n" \
    "    float travel=time*speed;\n" \
    "    if(rate>0.00001) {\n" \
    "        float mean=(0.32+hold)/cycle, gain=0.80/mean;\n" \
    "        float correction=coastHeldArea(position,hold)-mean*position-coastHeldArea(origin,hold)+mean*origin;\n" \
    "        travel=speed*(time+gain*correction/rate);\n" \
    "        speed*=0.20+gain*surge;\n" \
    "    }\n" \
    "    return vec4(phase,surge,travel,speed);\n" \
    "}\n" \
    "// Fade the whole shore chart back to the ordinary ocean between surges.\n" \
    "float coastPresence(vec4 wave) {\n" \
    "    return wave.w>0.0 && uWaveSpeed/(6.0*0.35)>0.00001?wave.y:0.0;\n" \
    "}\n" \
    "float coastInfluence(float spatial,float river,vec4 wave) {\n" \
    "    return spatial*mix(coastPresence(wave),1.0,river);\n" \
    "}\n" \
    "vec3 waterCoast(vec2 pos, vec4 field, float river) {\n" \
    "    float sd=(field.r-0.5)*2.0*uRange;\n" \
    "    float inner=mix(uAlignLength,0.10,river),outer=mix(uAlignLength+uAlignBlend,0.65,river);\n" \
    "    if(sd>=outer) return vec3(0.0);\n" \
    "    float band=1.0-coastS5((max(sd,0.0)-inner)/(outer-inner));\n" \
    "    if(river<0.01) {\n" \
    "        vec2 sea=field.gb*2.0-1.0;\n" \
    "        return vec3(-sea/max(length(sea),0.25),band);\n" \
    "    }\n" \
    "    vec2 uv=pos*uFieldScale,du=uFieldScale*0.25;\n" \
    "    vec2 grad=vec2(texture2D(uField,uv+vec2(du.x,0.0)).r-texture2D(uField,uv-vec2(du.x,0.0)).r,\n" \
    "                   texture2D(uField,uv+vec2(0.0,du.y)).r-texture2D(uField,uv-vec2(0.0,du.y)).r)*(uRange/0.25);\n" \
    "    float g=length(grad);\n" \
    "    vec2 inward=g>0.015?-grad/g:vec2(0.0);\n" \
    "    return vec3(inward,band*smoothstep(0.05,0.25,g));\n" \
    "}\n" \
    "// Keep chart weights continuous where opposing shores cancel the sea gradient.\n" \
    "float coastChartWeight(vec2 n) { return clamp(0.5*(1.0-dot(n,n))+n.y*n.y,0.0,1.0); }\n" \
    "vec3 waterCoastColour(vec2 x,vec2 z,float weight) {\n" \
    "    vec3 a=texture2D(uW1,x).rgb*texture2D(uW2,x).rgb;\n" \
    "    vec3 b=texture2D(uW1,z).rgb*texture2D(uW2,z).rgb;\n" \
    "    return mix(b,a,weight);\n" \
    "}\n" \
    "// Environment-only diagnostic: same UV paths, stable asymmetric markers.\n" \
    "vec3 waterFlowMarker(vec2 p) {\n" \
    "    float a=uCoastAuditRotation; p=mat2(cos(a),sin(a),-sin(a),cos(a))*p;\n" \
    "    vec2 cell=floor(p*5.0);vec2 f=fract(p*5.0);\n" \
    "    float h=fract(sin(dot(cell,vec2(127.1,311.7)))*43758.5453);\n" \
    "    float grain=fract(sin(dot(cell+19.7,vec2(269.5,183.3)))*21341.5331);\n" \
    "    return vec3(0.12+0.76*h)*mix(0.65,1.0,smoothstep(0.02,0.15,min(f.x,f.y)))+vec3(grain*.08);\n" \
    "}\n" \
    "vec3 waterCoastMarker(vec2 x,vec2 z,float weight) { return mix(waterFlowMarker(z),waterFlowMarker(x),weight); }\n"

#include "water_virtual_bed.h"

extern const char* WATER_FS;

extern const char* SHORE_VS;
extern const char* SHORE_VS_RA;

// Foam has its own material clock: it follows the reversible lip and leaves
// a widening, shore-anchored residue. Ocean travel must never advect this layer.
#define WATER_SWASH_FOAM_GLSL \
    "// Return backwash age, growing lip width, lip life and deposited-foam life.\n" \
    "vec4 coastFoamLife(float phase) {\n" \
    "    float up=clamp((phase-0.04)/0.24,0.0,1.0);\n" \
    "    float back=clamp((phase-0.28)/0.72,0.0,1.0);\n" \
    "    float build=smoothstep(0.30,1.0,up), spread=smoothstep(0.0,0.42,back);\n" \
    "    float width=mix(0.018,0.052,build)+0.085*spread;\n" \
    "    float lip=smoothstep(0.0,0.12,up)*(1.0-smoothstep(0.45,0.95,back));\n" \
    "    float deposit=smoothstep(0.0,0.05,back)*(1.0-smoothstep(0.08,0.85,back));\n" \
    "    return vec4(back,width,lip,deposit);\n" \
    "}\n" \
    "// Dense bubble clusters with lace between them, eroding as backwash drains.\n" \
    "float coastFoamCells(vec2 x,vec2 z,float weight,float age) {\n" \
    "    vec4 a=mix(texture2D(uFoamTex,z),texture2D(uFoamTex,x),weight);\n" \
    "    vec4 b=mix(texture2D(uFoamTex,z*1.91+vec2(.29,.61)),texture2D(uFoamTex,x*1.91+vec2(.29,.61)),weight);\n" \
    "    float bubbles=clamp(a.b*0.78+b.b*0.46,0.0,1.0);\n" \
    "    float clusters=smoothstep(0.30+age*0.20,0.64+age*0.20,a.r*0.55+b.g*0.45);\n" \
    "    return clamp(bubbles*0.80+clusters*0.60,0.0,1.0);\n" \
    "}\n"

extern const char* SHORE_FS;

extern GLuint g_shoreProg;
extern int    g_shoreProgTried;
/* THE RED ALERT VARIANTS of both programs (WATER_RA_BASE), built the first time Red
   Alert's ground asks; Tiberian Dawn's programs are compiled from the same text with the
   define absent, which the preprocessor makes the text they always were. */
extern GLuint g_waterProgPaint, g_shoreProgPaint;
extern int g_waterProgPaintTried, g_shoreProgPaintTried;
extern GLuint g_waterProgRa, g_shoreProgRa;
extern int    g_waterProgRaTried, g_shoreProgRaTried;

GLuint water_link(const char* vs_src, const char* fs_src, const char* label);

GLuint water_prog_get(void);
/* SHORE_FS carries one %s right after its #version line for the variant's define. */
static GLuint shore_prog_build(const char* define, const char* label, const char* vs)
{
    std::string src(SHORE_FS);
    const size_t at = src.find("%s");
    if (at != std::string::npos) src.replace(at, 2, define);
    return water_link(vs, src.c_str(), label);
}
GLuint shore_prog_get(void);

/* Is this pass the one drawing the sea this frame? Enhanced with the chain running (so
   Classic and every measuring gate keep the cartridge's picture), the dial on, and a
   pack that carries the console's two water tiles. */
static bool water_fx_wanted(void)
{
    if (water_src_ra()) return g_fxActive && g_fx.water_fx && g_waterRa.ok;
    return g_fxActive && g_fx.water_fx && g_pack.waterTex1 >= 0 && g_pack.waterTex2 >= 0;
}

void water_terrain_corner(int cx, int cz, bool tinted, bool oneSun,
                                 float* light, float* vis, float tint[3]);

/* Draw the sea through the shader. Returns false, having drawn nothing, when the
   cartridge's pass should run instead. Enhanced water meets the native water
   heights, while the native UV law and shroud are retained. */
bool water_opaque_land_mask(void);
static GLuint water_opaque_land_texture(void);
extern bool g_waterSurfaceDeferred;

#include "water_bed.h"

/* THE SEA AND THE SHORE GO TO GL AS ARRAYS. Both were immediate mode, five or six calls
   a vertex (a texture coordinate per unit, the colour, the position), which on a map with
   much coast or open sea came to a quarter of a million GL calls a frame; a driver that
   charges for every call spends milliseconds on that alone, while the GPU waits. The loops
   now write the very same floats, in the same order, into one interleaved array, drawn
   with one glDrawArrays where each glBegin/glEnd stood, so the rasteriser receives the
   same triangles with the same attributes.
   GL leaves the current colour and texture coordinates undefined after an array draw,
   where glEnd left them at the last vertex's. They are set back to the last vertex's
   afterwards, so whatever draws next starts from the state it always had. */
struct WaterArrayTex { GLenum unit; int size, offset; };   /* offset in floats */
/* The array is filled one vertex at a time by a plain copy into storage that only ever
   grows, and g_waterArrayN counts the floats in use. A std::vector range insert per vertex
   is an out-of-line library call that checks capacity and moves the tail each time; at
   tens of thousands of vertices a frame it cost more than the GL calls it replaced on a
   driver whose immediate mode is cheap. */
extern std::vector<float> g_waterArray;
extern size_t g_waterArrayN;
static inline void water_array_put(const float* v, size_t n)
{
    if (g_waterArray.size() < g_waterArrayN + n) g_waterArray.resize((g_waterArrayN + n) * 2);
    memcpy(&g_waterArray[g_waterArrayN], v, n * sizeof(float));
    g_waterArrayN += n;
}
int grass_buf_load(void);                         /* grass_bake.h, included later */
static inline void gls_bind_buffer(GLenum t, GLuint b);  /* likewise */
GLuint water_array_cached_vbo(int slot,const float* data,size_t count);
static void water_array_cache_free();
static void water_array_cache_dump();
static bool water_shore_film_allowed(); /* editor state is defined later */
static bool water_array_snapshot_enabled();

#include "water_shore_frame_cache.h"

void water_array_draw_data(const WaterArrayTex* tex,int ntex,int stride,int colour,int position,const float* a,size_t floats,GLuint cached);

static void water_array_draw(const WaterArrayTex* tex,int ntex,int stride,int colour,int position,int slot=-1)
{
    const GLuint cached=grass_buf_load()&&slot>=0?water_array_cached_vbo(slot,g_waterArray.data(),g_waterArrayN):0;
    water_array_draw_data(tex,ntex,stride,colour,position,g_waterArray.data(),g_waterArrayN,cached);
}
static bool water_array_draw_snapshot(const WaterArrayTex* tex,int ntex,int stride,int colour,int position,int slot)
{
    const float* data=NULL;size_t count=0;GLuint vbo=0;
    if(!water_array_snapshot(slot,data,count,vbo,true))return false;
    water_array_draw_data(tex,ntex,stride,colour,position,data,count,vbo);return true;
}

bool water_fx_draw_surface(bool lateSurface);

bool water_fx_draw(void);

static void water_fx_draw_after_terrain(void)
{
    if(!g_waterSurfaceDeferred)return;
    g_waterSurfaceDeferred=false;
    water_fx_draw_surface(true);
}

void water_shore_draw(void);

/* THE SOFT COAST. The terrain is alpha-cut art: a texel is sand or it is hole, and the
   cut between them is a stair-stepped line at texel resolution with the art's own dark
   rim on it. Every overlay above is field-resolution and smooth, so none of them could
   follow that line, and it stayed: the director's "harsh line from the coast / shore textures
   is still there and not fading out". So under ENHANCED the terrain pass draws the
   coast from THIS copy of its atlas instead, in which every holed tile's alpha is a
   ramp about the original cut (a signed distance to it, WATER_SOFT_RADIUS texels to
   each side), and draws it BLENDED with the test lowered to nearly nothing: the sand
   itself fades into the sea over a few texels, and the 0.5 line, which is where the
   ramp crosses half, is exactly where the cut was, so nothing moves. Interior texels
   are alpha 1 and the blend is a no-op there. The ramp is computed per TILE RECTANGLE
   (the cells' own UV rectangles, one pass per distinct one) and never across it, so a
   tile packed beside a water tile in the atlas cannot inherit a soft edge it does not
   own. Classic and Win98 never see this texture. */
#define WATER_SOFT_RADIUS 2.5f
extern GLuint g_waterSoftTex;
extern int    g_waterSoftAtlas;
extern GLuint g_waterSoftSrc;
extern int    g_waterSoftLinear;
/* AND WHICH MAP IT WAS BUILT FOR, which is the key this cache spent a while without.
   The three above cannot tell two missions apart. The atlas INDEX is the same slot in
   every pack the bakery makes, so it is 0 or 1 on every map of every theater. The source
   GL NAME is worse than useless: pack_free returns all of the old pack's texture names
   before load_pack takes new ones, the atlas is the first texture in the bank, and a
   driver that hands back the lowest free name gives the new atlas the SAME name the old
   one had. So on a second mission the guard matched, the sheet was not rebuilt, and
   draw_terrain drew the whole ground of the new map through the OLD map's tile packing:
   every cell addressing the right rectangle of the wrong sheet, and black wherever the
   new map's rectangle fell past the old sheet's used region onto cleared padding.
   The scenario settles it, and the used size is kept beside it because that is the part
   the addressing actually depends on: 832x624 on temperate, 832x806 on desert. The
   sibling cache in this file, water_field_sync, has keyed on the scenario and the map
   rectangle from the day it was written; this one is now the same shape. */
extern char   g_waterSoftScen[20];

void water_soft_ramp(const unsigned char* solid, const unsigned char* hole, int bw, int bh,
                            float softR, unsigned char* dst, size_t row, int px,
                            bool waterSide = false);
/* Native coast coverage is authored across a complete template, never inferred per cell. */

void water_coast_gutter(std::vector<unsigned char>& a,int aw,int ah,int x0,int y0,int w,int h);

extern int    g_waterSoftUW;
extern int    g_waterSoftUH;

/* THE SHEETS BUILT FOR THE OTHER ATLASES, kept rather than thrown away. The graphics
   modes change which atlas the ground draws from (SPACE cycles them live), and without
   this every return to a mode rebuilt its sheet: about a tenth of the 0.6 s first frame
   measured on a coastal map. Two slots, keyed exactly as the live one is, and any slot
   built for another scenario is dropped at the next sync. */
struct WaterSoftSlot { GLuint tex; int atlas; GLuint src; int linear, uw, uh; char scen[20]; };
extern WaterSoftSlot g_waterSoftSlot[2];

static void water_soft_slot_drop(WaterSoftSlot* s)
{
    if (s->tex) glDeleteTextures(1, &s->tex);
    memset(s, 0, sizeof *s);
}

/* Every soft-coast sheet held: the live one and both slots, with the keys that describe
   them, so the next sync builds afresh. */
static void water_soft_forget_all(void)
{
    for (int k = 0; k < 2; k++) water_soft_slot_drop(&g_waterSoftSlot[k]);
    if (g_waterSoftTex) glDeleteTextures(1, &g_waterSoftTex);
    g_waterSoftTex = 0; g_waterSoftAtlas = -1; g_waterSoftSrc = 0; g_waterSoftLinear = -1;
    g_waterSoftUW = g_waterSoftUH = -1; g_waterSoftScen[0] = 0;
}

size_t water_soft_material_td(std::vector<unsigned char>& atlas,const PackTex& at,bool enhanced);

bool water_soft_sync_for(int ai, int linear);

static GLuint water_coast_atlas_gl(int ai)
{
    return water_soft_sync_for(ai,g_fx.bilinear?1:0)?g_waterSoftTex:0;
}

static bool water_soft_atlas_sync(void)
{
    return water_soft_sync_for(terrain_atlas_index(), g_fx.bilinear ? 1 : 0);
}

void water_soft_prepare_loading(bool editing);

void water_soft_prepare(int ai, int linear);

/* The two the terrain pass asks. The texture to bind in place of its atlas (its own when
   the soft coast is not in play), and whether it should blend. */
static GLuint water_terrain_gl(GLuint def)
{
    /* Tiberian Dawn's terrain only: Red Alert's ground carries its soft coast in its own
       sheet (ra3d_terrain.h), and the scene pack's atlas drawn for its depth has no cut. */
    if (water_src_ra()) return def;
    if (!water_fx_wanted() || !water_soft_atlas_sync()) return def;
    return g_waterSoftTex;
}
static bool water_terrain_soft(void)
{
    if (water_src_ra()) return false;
    return water_fx_wanted() && g_waterSoftTex != 0 && g_waterSoftAtlas == terrain_atlas_index();
}

#include "water_static_material.h"
#include "water_plane_render.h"

/* THE WATER BELONGS TO THE MISSION. Nothing gave its textures back when a mission ended:
   the field, the land textures in their three slots (and the bed patterns beside them)
   and the soft-coast sheets in theirs were all kept, and every one of those caches tells
   its entries apart by the scenario's name and a GL texture NAME. A restart of the same
   mission therefore kept a dead copy of the soft-coast sheet in a slot (98 MB on Tiberian
   Dawn's first mission, a second copy for the second mission and two from then on), and
   a recycled texture name could make a stale entry match a new atlas. Called from
   game_shutdown: the field and its kept arrays, the land slots, every soft-coast sheet
   and the band reader's framebuffer go, then glFlush hands the freed storage back to
   the driver before the next mission allocates its own. The next mission builds all of
   them again on its first frame, exactly as the first mission of a process does.
   OPENCNC3D_WATER_SHUTDOWN_KEEP=1 (read once) keeps them as before, for comparing. */
inline bool water_shutdown_keep(void)
{
    static const bool on = [](){ const char* p = getenv("OPENCNC3D_WATER_SHUTDOWN_KEEP"); return p && *p && strcmp(p, "0"); }();
    return on;
}
void water_mission_free(void);

long long water_tex_bytes(GLuint tex);
/* water_gl: what the water's mission caches hold on the card now (the field, the land
   slots and their bed patterns, the live soft-coast sheet and both slots). */
static void water_memledger_note(void)
{
    long long b = water_tex_bytes(g_waterFieldTex) + water_tex_bytes(g_waterSoftTex);
    for (int k = 0; k < 3; k++) b += water_tex_bytes(g_waterLandSlot[k].tex) + water_tex_bytes(g_waterLandSlot[k].bedPattern);
    for (int k = 0; k < 2; k++) b += water_tex_bytes(g_waterSoftSlot[k].tex);
    memledger_bytes("water_gl", b);
}

#endif /* OPENCNC3D_WATER_MOD_H */
