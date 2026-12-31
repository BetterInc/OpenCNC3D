/* laser_mod.h -- THE OBELISK OF LIGHT'S BEAM, in all three graphics modes.
 *
 * WHAT THE ENGINE DOES. The 1995 game does not draw the Obelisk's shot as an anim or as a
 * projectile. TechnoClass::Fire_At (techno.cpp, the BULLET_LASER block) stores three lines
 * on the firer in tactical pixels: two outer ones in palette colour 0x7D starting one pixel
 * either side of the source, and the core in 0x7F, all running from Fire_Coord to
 * As_Coord(target), and TechnoClass::Draw_It draws them on each of the next LineMaxFrames
 * (5) frames. The shot's damage is a real projectile (BULLET_LASER, invisible, light speed)
 * and arrives on its own; the lines are only the picture.
 *
 * WHY NOTHING WAS DRAWN. Neither half of that reaches a 3D picture: the pixels belong to the
 * 2D view they were measured against, and LineFrame advances only when Draw_It runs against
 * the 2D layer export, which only the Classic scene calls, and Classic ignored the lines.
 * The brain now copies each beam out in world coordinates (OpenCNC3D_Note_Line, printed as
 * EFX|LINE and parsed by effects_mod.h), and this module keeps it for its five frames.
 *
 * THE CLOCK IS THE ENGINE'S. A beam is stamped with the engine frame of the dump that
 * carried it and shows while (frame - born) < frames: the first picture after the shot and
 * the four after it, which is the 1995 count (Logic.AI fires in frame N, Map.Render draws
 * it in frames N+1..N+5, Main_Loop renders once per logic frame). Under N64 it is the
 * cartridge's count, six. No wall clock, so two --shot runs agree.
 *
 * THE THREE PICTURES.
 *   Classic   the engine's three lines, Bresenham in 1995 pixels, in the engine's own palette
 *             colours, drawn with the firer (dosclassic_mod.h, dos2d_draw_lasers).
 *   N64       the cartridge's own beam, decoded from the ROM: one flat opaque red
 *             triangle from high on the spire down to the target on the ground
 *             (laser_draw_n64 below; every address in docs/n64-laser.md). Fixed function.
 *   Enhanced  a bright camera-facing beam in a shader, white-hot core in a red glow, with a
 *             flare at each end, in the scene target so the bloom takes it, kept out of the
 *             light pass by the self-lit class (laser_draw_normals), and a red light where it
 *             lands (laser_gather_lights, called from fx_gather_lights). Tier 2 only, like
 *             everything under Enhanced; the Tier 1 answer for the other two modes is that
 *             both are fixed-function geometry with no shader at all (docs/tier1-gap.md).
 *
 * THE ENDS UNDER ENHANCED ARE OURS where the engine has nothing to say (N64's are the
 * cartridge's, above). The engine's two coordinates are ground positions. The source is put
 * on the model the Obelisk is drawn with, at its highest vertex (the tip of the spire, where
 * the remaster's red crystal is), because the engine's Fire_Coord is the sprite's tip moved
 * north 0xA8 leptons and west 0x18, a 2D projection of a height. The far end is the target's
 * own engine coordinate at a body height chosen per kind, where the cartridge puts it on the
 * ground. Both are written down in laser_source and laser_target.
 */
#ifndef OPENCNC3D_LASER_MOD_H
#define OPENCNC3D_LASER_MOD_H

/* The cartridge's own count of frames a beam shows: Laser_Add(src, dst, 444, 0, 6), the one
   call to it (ROM 0x03F3C4, BuildingClass::Fire_At). */
#define LASER_N64_FRAMES 6
struct LaserBeam {
    EfxLine l;
    int born;                 /* engine frame of the dump that carried it; -1 until stamped */
};
extern std::vector<LaserBeam> g_lasers;
extern bool g_laserOn;          /* --nolaser and the `laser 0` verb, the A/B */
extern long g_laserNoted;          /* beams parsed this run                     */
extern long g_laserDrawn;          /* beam draws (any mode) in the last frame   */
extern int  g_laserDrawnMode;     /* the mode that last drew one               */
/* the colours the Classic lines were last drawn in, as the palette gave them, per line */
extern int  g_laserClassicRGB[3][3];

static void laser_on_line(const EfxLine& l)
{
    LaserBeam b;
    b.l = l;
    b.born = -1;
    g_lasers.push_back(b);
    g_laserNoted++;
}

/* HOW MANY FRAMES A BEAM SHOWS, which is the one thing the modes disagree on: the engine's
   LineMaxFrames (5) in Classic and Enhanced, the cartridge's own count (LASER_N64_FRAMES, 6)
   under N64. */
static int laser_frames(const LaserBeam& b)
{
    if (!g_fx.dos_classic && fx_mode_of(&g_fx) == FX_MODE_N64) return LASER_N64_FRAMES;
    return b.l.frames;
}

bool laser_live(const LaserBeam& b, float* life);

static int laser_live_count(void)
{
    int n = 0;
    for (size_t i = 0; i < g_lasers.size(); i++)
        if (laser_live(g_lasers[i], NULL)) n++;
    return n;
}

ObjKind laser_kind_of_rtti(int rtti);

const SimObject* laser_object(int rtti, int id);

bool laser_mesh_tip(int mi, float out[3]);

/* The same for a remastered building's standing model (ebld_mod.h): the pack mesh its
   intact set was built into, which is drawn from the same anchor as the cartridge's. -1
   when Enhanced would not draw a remaster for this type. */
static int laser_ebld_mesh(const SimObject& o)
{
    if (!ebld_rule_now() || o.kind != K_BUILDING) return -1;
    const int m = ebld_model_of(o.type);
    if (m < 0 || object_model3d(o) >= 0) return -1;
    return g_ebld[m].mesh[EBM_INTACT];
}

void laser_source(const LaserBeam& b, bool enhanced, float out[3], const char** how);

void laser_target(const LaserBeam& b, float out[3]);

void laser_ribbon(const float* a, const float* b, float h, float q[4][3]);

/* ======================================================================== ENHANCED */
extern const char* LASER_VS;
extern const char* LASER_FS;
extern GLuint g_laserProg;
extern bool g_laserProgTried;

GLuint laser_prog(void);

/* The beam's strength over its five frames: whole for the first two, then gone by the end
   along a square, so the last picture still carries a thin trace. */
static float laser_enh_strength(float life)
{
    if (life < 0.4f) return 1.0f;
    const float k = 1.0f - (life - 0.4f) / 0.6f;
    return k <= 0.0f ? 0.0f : 0.15f + 0.85f * k * k;
}

/* Widths in cells: the beam's quad (its glow reaches the edge) and the two flares. */
#define LASER_ENH_HALF     0.16f
#define LASER_ENH_FLARE_S  0.22f
#define LASER_ENH_FLARE_T  0.34f
#define LASER_ENH_I        5.0f

static bool laser_tesla(const LaserBeam& beam)
{
    return !strcmp(beam.l.type, "TTNK") || !strcmp(beam.l.type, "SHOK");
}

void laser_enh_quads(const LaserBeam& b, float I, bool classPass);

void laser_draw_enhanced(void);

void laser_draw_normals(void);

/* ============================================================================= N64 */
/* THE CARTRIDGE'S BEAM, as its own laser loop draws it (decoded from the ROM; the write-up
   with every address and word is docs/n64-laser.md). The console moved the 1995 laser out of
   TechnoClass::Fire_At into BuildingClass::Fire_At, which hands a world-space beam to a pool
   of twenty that Map.Render draws and counts down. Per beam, ONE TRIANGLE standing in the
   vertical plane through its two ends (not turned to the camera, so a beam fired due north
   or south is seen nearly edge on, as on the console):

     A  the source, 444 leptons above the ground there
     C  straight under A by w = 25 * (1 + 444 / sqrt(d*d + 444*444)) leptons, d the beam's
        length along the ground: 50 under the Obelisk, about 31 at its full range
     B  the target's own coordinate, ON the ground

   The source is the Obelisk's footprint centre moved 22 leptons west and 29 south (its
   Fire_Coord on the cartridge, which replaced the 1995 sprite lift with that height), and it
   does not turn toward the target. One flat colour, (255, 10, 10), opaque, both faces,
   depth tested and written; no texture, no shading, no glow at either end. Six frames at
   full colour, then gone (LASER_N64_FRAMES, where the 1995 engine says five). The console
   antialiases the triangle's edges (G_RM_RA_ZB_OPA_SURF); this draws them hard, as every
   cartridge model here is drawn. Fixed function throughout, so Tier 1 draws it exactly. */
#define LASER_N64_MAX     20         /* the pool at RAM 0x801FDD90: a 21st is not drawn    */
#define LASER_N64_HEIGHT  444.0f     /* leptons, *0x80096A54 from Fire_Coord's Obelisk arm */
#define LASER_N64_WIDTH   25.0f      /* *0x80097A28                                        */
#define LASER_N64_WEST    22.0f      /* Fire_Coord: Coord_Move(DIR_W, 0x16)                */
#define LASER_N64_SOUTH   29.0f      /* then Coord_Move(DIR_S, 0x1D)                       */

void laser_n64_tri(const LaserBeam& b, float A[3], float B[3], float C[3]);

void laser_draw_n64(void);

void laser_draw_3d(void);

/* THE LIGHT WHERE IT LANDS, Enhanced's dynamic light, red, for the beam's five frames and
   then gone with it (no afterglow: the 1995 beam has none). Appended to the candidates the
   explosions rank against, through the host's own push. */
static int laser_light_count(void)
{
    return (g_fx.enabled && g_fx.lights_on) ? laser_live_count() : 0;
}
bool laser_light(int n, float* x, float* y, float* z, float* power);

/* LASER| lines for the gate: the beams on the list, whether each is on the picture, and
   both ends in world cells and, where the camera can see them, in window pixels. */
static bool laser_project(const float* p, float* sx, float* sy)
{
    return project_point(p[0], p[1], p[2], g_fbW, g_fbH, sx, sy);
}
void laser_dump(void);

#endif
