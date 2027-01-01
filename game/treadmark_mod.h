/* ====================================================================================
 *  treadmark_mod.h -- GROUND TRACKS: the two bands a vehicle leaves on the ground
 *                     behind it, laid along the path it actually took.
 *
 *  TIER 2 ONLY, AND OURS. Neither the cartridge nor the 1995 game marks the ground
 *  where a vehicle has driven; nothing here is decoded from the ROM. It is registered
 *  with the known gaps as an authored addition, the same standing as the rain, the sun
 *  and the sea's surface. CLASSIC and the Win98 build never record a point and never
 *  draw a triangle: both halves return on the tier switch.
 *
 *  IT IS TIER 2 BY CHOICE, NOT BY MECHANISM, which is worth saying because the two are
 *  usually the same sentence in this tree. The pass is one texture unit, one blend and
 *  one env mode, fixed function, immediate mode, with the polygon offset the scorch
 *  marks already use. A Voodoo 2 could draw it. The Win98 fallback is therefore
 *  "absent", not "impossible", and it is written down that way.
 *
 *  WHAT IT IS NOT. It is not the grass crush field, which presses BLADES flat where a
 *  vehicle drove and is a map-wide render target sampled by the grass shader. That
 *  field marks grass and only grass; a map with no grass on it, which is every desert
 *  mission and most of the rest, shows nothing for it. This file marks THE GROUND. The
 *  HULL is the same measurement off the same mesh (crush_hull_for_mesh), so the two
 *  features agree about which vehicle is wide and the marks lie along each other rather
 *  than beside each other. The width DIALS are separate and deliberately carry
 *  different numbers: the field's stamp has a one-texel floor under it which is what
 *  sets its width in practice, and a decal has no such floor.
 *
 *  It is also not the running track on the hull. That is the tank's own tread texture
 *  scrolling as it drives (the tread phase, around the SimObject draw), and it shares
 *  nothing with this but the word.
 *
 *  THE TICK HALF AND THE DRAW HALF ARE SEPARATE, and this is the same ruling the tread
 *  phase and the crush field both had to learn: a draw does not happen on every tick
 *  under a script, so anything that advances per DRAWN frame makes two runs of one
 *  script disagree. So the path is recorded once per ENGINE tick, from the object
 *  refresh, deduplicated on the frame number; the draw half only reads it. The only
 *  clock either half reads is the engine's own (g_engineFrame for the birth of a point,
 *  engine_time() for the fade), so two --shot runs of one script are one picture.
 *
 *  THE TWO FADES, which are what a track needs to not become graffiti:
 *
 *    THE TIMER      a mark is laid at full strength and fades linearly to nothing over
 *                   tmark_life seconds of SIMULATED time. A vehicle that stops leaves
 *                   its whole trail behind to fade on this clock.
 *    THE DISTANCE   the trail is only drawn for tmark_dist cells behind the vehicle,
 *                   and the last 40 per cent of that is a ramp, so the oldest end
 *                   thins away instead of ending at a line across the ground.
 *
 *  They multiply, so whichever runs out first is the one the player sees.
 *
 *  THE JOINT IS MITRED, and that is not decoration either. Two quads butted end to end
 *  around a turn leave a wedge of bare ground on the outside of the corner and overlap
 *  on the inside, and an overlap under a multiply is a DOUBLE darkening: a bright notch
 *  and a dark notch at every corner. Mitring means consecutive quads share their
 *  two edge vertices exactly, so there is neither. The mitre scale is capped, because a
 *  reversal (a vehicle turning on the spot) sends 1/cos to infinity.
 *
 *  THE ART IS GENERATED, NOT BAKED, and that is a decision rather than a shortcut. A
 *  pack is a build product that ships beside the binaries and is versioned apart from
 *  them, so art in a pack is art that is missing from an install somebody updated the
 *  binaries in. Sixty-four texels of cleat pattern are cheaper to compute at first draw
 *  than to ship, and an old install draws them.
 *
 *  ONE ENTRY POINT PER JOB, and the host calls four lines:
 *
 *    treadmark_note_tick()  once per engine tick, in the object refresh, beside the
 *                           crush field's own observer. Touches no GL.
 *    treadmark_draw()       in draw_frame, over the ground and the tiberium ground and
 *                           UNDER the scorch marks, which is where a crater belongs
 *                           over a track rather than the other way round.
 *    treadmark_reset()      a scenario change or a save load: the trails belong to the
 *                           timeline just abandoned and the frame numbers restart.
 *    treadmark_free()       the mission teardown, which also drops the texture.
 * ==================================================================================== */
#ifndef OPENCNC3D_TREADMARK_MOD_H
#define OPENCNC3D_TREADMARK_MOD_H

/* THE PATH IS SAMPLED, NOT RECORDED TICK BY TICK. A Medium Tank moves about 0.05 cells
   a tick, so one point a tick is twenty points a cell and a trail of any length is
   thousands of triangles for a curve the eye cannot tell from a third of that. A point
   every TMARK_STEP cells is the same curve at a twentieth the cost; the engine turns
   units on eight facings, so the corner it rounds off is a corner the vehicle did not
   take smoothly either. */
#define TMARK_STEP        0.35f
/* The cap on one trail, and with the step above it is what the distance dial can
   actually reach: 63 segments at 0.35 cells is 22 cells of ground. The dial's own
   ceiling is below that on purpose, so the dial is never the thing that is lying. */
#define TMARK_MAX_POINTS  64
/* How many vehicles' trails are kept at once. A trail outlives its vehicle, because a
   destroyed tank's tracks are still on the ground, so this is not the same number as
   the vehicle count: 256 trails is a full skirmish plus everything that has died in the
   last minute of it. Past it the least recently moved trail goes, which is the one
   closest to fading out anyway. */
#define TMARK_MAX_TRAILS  256
/* The pattern tile. 64 across the band and 64 along it, mipmapped down to 1x1: a band
   is about five pixels wide on screen at the usual zoom, so this is minified eight
   times over and without mip levels it crawls. */
#define TMARK_TEX         64

/* One sampled point of one vehicle's path. NO across-vector is stored: the mitre needs
   the NEXT point to be known, and computing it at draw time from the neighbours is both
   simpler and correct for the last point of a trail that is still growing. */
struct TMarkPoint {
    float x, z;      /* engine truth, in cells                                    */
    float run;       /* path distance since this trail began, in cells            */
    int   frame;     /* the engine tick it was laid on                            */
    float red;       /* how much of it is laid in blood, 0..1 (tmark_blood)       */
};

struct TMarkTrail {
    std::vector<TMarkPoint> pts;
    float beam;          /* the hull, in cells, from its own mesh                 */
    float run;           /* path distance so far, in cells                        */
    int   lastFrame;     /* the last tick a point was added                       */
    int   bloodAt;       /* 1 + the last tick it drove through blood, 0 never     */
};

/* KEYED ON smooth_key, NEVER ON o.id, and the reason is recorded where the crush field
   records it: units and aircraft are separate heaps sharing one integer id space, and a
   heap slot is recycled into a new object on the tick after the old one died. Keyed on
   the bare id, the first tick of a replacement tank finds its predecessor's trail and
   draws a track from the war factory door to wherever that one was killed. The jump
   guard below is the second defence against the same thing, and against a reinforcement
   drop and a harvester coming back out of a refinery. */
extern std::map<int, TMarkTrail> g_tmTrail;
extern int    g_tmNoteFrame;
extern GLuint g_tmTex;
/* THE SAME PATTERN AS COVERAGE, for the blood: a track laid through a body is painted
   dark red over the ground as well as pressed into it. Paint and not the multiply,
   because a multiply toward red over dark green grass comes out brown-black and reads as
   the ordinary track; the blood under the bodies learned the same thing. */
extern GLuint g_tmTexA;
extern int    g_tmRedSegs, g_tmBloodHits;
bool infdeath_blood_at(float x, float z, float rad);   /* infdeath_mod.h */
static bool shover_unseen(const SimObject& o);                 /* foliage3d_mod.h */
extern int    g_tmDrawnSegs;    /* last drawn frame, for the dump line */

/* ---- the tier switch, asked once so both halves agree -------------------------- */

/* NOT g_fxActive. That flag means "the post chain is running RIGHT NOW" and it is
   raised by the world pass and lowered when the chain presents, so the tick half --
   which runs between frames, from the object refresh -- would see it down on every tick
   a mission ever ran and record nothing at all, for ever, while the draw half kept
   working. That is the exact shape of a bug this tree has already shipped once. And the
   draw half does not want it either: these are ordinary blended triangles and they do
   not need a chain, only the tier. g_fx.enabled IS the Enhanced switch and it is stable
   across a frame. */
static int treadmark_live(void)
{
    return g_fx.enabled && g_fx.tmark_on && g_fx.tmark_dark > 0.0f;
}

static void treadmark_reset(void)
{
    g_tmTrail.clear();
    g_tmNoteFrame = -1;
    g_tmDrawnSegs = 0;
}

static void treadmark_free(void)
{
    treadmark_reset();
    if (g_tmTex) { glDeleteTextures(1, &g_tmTex); g_tmTex = 0; }
    if (g_tmTexA) { glDeleteTextures(1, &g_tmTexA); g_tmTexA = 0; }
}

/* ====================================================================================
 *  THE TICK HALF. No GL. Called once per engine tick from refresh_objects.
 * ==================================================================================== */

/* ====================================================================================
 *  THE DRAW HALF.
 * ==================================================================================== */

void tmark_build_tex(void);

/* Is there ground here to mark at all: on the map, out from under the shroud, and not a
   holed cell, which is where the sea is drawn and where a track would float on the
   water. */
static int tmark_cell_ok(float wx, float wz)
{
    const int cx = (int)floorf(wx), cz = (int)floorf(wz);
    if (cx < 0 || cz < 0 || cx >= g_gridW || cz >= g_gridH) return 0;
    if (g_cellHoles[cz * g_gridW + cx]) return 0;
    return cell_shown(cx, cz) ? 1 : 0;
}

void treadmark_draw(void);

void treadmark_dump(int fbw, int fbh);

#endif /* OPENCNC3D_TREADMARK_MOD_H */
