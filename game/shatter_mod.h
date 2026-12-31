/* ================================================================================
 * SHATTER -- a killed structure, vehicle or aircraft comes apart into its own pieces,
 * which fly, bounce, roll down the terrain, settle, and sink into the ground as they fade.
 *
 * TWO CUTTING RULES SHARE ONE PHYSICS. shatter_mesh cuts a BUILDING (display-list
 * sections, with a weld that keeps a closed sub-body whole); shatter_mesh_unit cuts a
 * VEHICLE OR AIRCRAFT (sections again, but a TURRET or ROTOR part stays whole and the
 * rest split along their own connected components). Everything after the cut -- launch,
 * gravity, bounce, roll, settle, linger, sink-fade -- is one code path.
 *
 * WHAT IS THE CARTRIDGE'S AND WHAT IS OURS. Stated first, because this is the one
 * feature in the renderer with no cartridge original to copy: the N64 has no authored
 * building collapse at all. It swaps to FRAG3 debris and that is the whole event.
 *
 *   THE CARTRIDGE'S: the pieces themselves (the PK7 section tables, one entry per
 *   G_VTX batch, already in every shipped pack -- these are the display list's own
 *   seams, not a decomposition we invented); the gravity (-2.0 u/tick^2), all decoded from the
 *   chunk visual record at RAM 0x801C95F0; the launch SPEED law (SOURCE_Debris2's
 *   20.0 + rand8/256 * 5.0 u/tick); the tumble law (0.05 * (byte - 127) per euler
 *   axis, the same three-byte extraction efx_step already uses); the 8-tick death
 *   window (BuildingClass::Take_Damage's CountDown = 8); and the pulse's art and
 *   every number in it (SOURCE_Shock, EFX_SRC[29]).
 *
 *   OURS, and every one of them is marked OURS at its site below: the decision to fly
 *   the sections at all -- and for VEHICLES that decision is ours ENTIRELY, because
 *   neither original ever breaks a vehicle into its own geometry: 1995 plays one
 *   AnimClass and calls Delete_This (unit.cpp:966, aircraft.cpp:1641), and the cartridge
 *   fires seven GENERIC debris display lists that are not the victim's mesh. Those chunks
 *   keep firing alongside these pieces rather than being replaced -- the gravel is the
 *   cartridge's, the wreck is ours; the WELD rule that keeps a closed sub-body whole; the launch
 *   ELEVATION (45 degrees, where the cartridge's chunk cone is near-horizontal); the
 *   mass proxy; the ROLL and the settle, which the cartridge's chunks do not have; the
 *   decision to fire SOURCE_Shock, which the cartridge's own 66-recipe table never
 *   instantiates; and the fade timing.
 *
 * THE CLOCK. Everything here is driven by the ENGINE TICK, never by frames and never
 * by a wallclock, and shatter_step is called from the deduplicated tick edge and never
 * from a draw. That is the same lesson the death shed's comment records: under
 * --script a plain `tick` advances the sim without drawing, so a frame-clocked pool
 * would not survive two --shot runs. Sub-tick smoothness is a lerp at DRAW time only.
 *
 * TIER 1. This is TIER 2 ONLY, and the degradation is honest rather than broken: Win98
 * gets the section SHED alone, so the building still visibly disassembles over its
 * eight ticks in the display list's own order and is gone. What it does not get is the
 * pieces continuing to exist after the building does.
 * THE BLOCKER IS NOT THE PER-VERTEX MATRIX, and an earlier version of this note said it
 * was. The extra 3x4 is 12 multiplies and 9 adds on a vertex that already pays a
 * bilinear shroud lookup -- the smallest cost in the feature. The real blocker is
 * COUNT x DURATION x DRAW CALLS: a full pool is 128 pieces, about twelve buildings'
 * worth, and each piece is a separate draw_mesh that opens with curtex = -2 and so
 * re-binds its texture. That is up to 384 draw calls and 128-plus binds per frame, for
 * five to six seconds after the buildings are already gone, on a Pentium II.
 * The PULSE is the exception and ships on both tiers: it is one particle in the existing
 * sprite pool, and it is fired ABOVE the shatter's early-outs so that switching the
 * shatter off does not take it with them. See docs/tier1-gap.md.
 * ================================================================================ */
#ifndef SHATTER_MOD_H
#define SHATTER_MOD_H

#define SHATTER_MAX_PIECES 128      /* about ten buildings' worth */
#define SHATTER_MAX_TRIS   2048     /* hard triangle ceiling, checked at launch */
#define SHATTER_FADE_TICKS 30       /* ticks from full to gone once the linger ends */
/* HOW LONG A PIECE MAY STAY IN CONTACT BEFORE IT IS MADE TO STOP. This is not only an
   anti-hang device, it is a LOOK: a piece on ground that runs downhill for a long way
   never satisfies any rest threshold, because the slope keeps feeding it exactly as fast
   as friction drains it. MEASURED on SCG90EA: two of the Power Plant's nine pieces were
   still rolling after 150 ticks, ten seconds, and would have kept going. Four seconds is
   "it rolled around a bit and settled", which is the event; ten is a piece of scenery
   wandering off. So the cap is deliberate and the gate expects it to fire sometimes. */
#define SHATTER_ROLL_MAX   60

/* ---- the decomposition, computed once per mesh and cached ---------------------- */
struct ShatterPiece {                /* a piece of a MESH; no world state here */
    int   tri0, tri1;                /* [tri0, tri1) into the mesh's triangle list */
    int   sec0, sec1;                /* the section indices it came from, for the log */
    float cx, cy, cz;                /* centroid, MESH units */
    float r;                         /* bounding-sphere radius, MESH units: the ROLL radius */
    float low;                       /* centroid.y - lowest vertex: how high it RESTS */
    float high;                      /* highest vertex - centroid.y: how deep it SINKS */
    float diag;                      /* bbox diagonal, MESH units */
    /* HOW HEAVY THIS PIECE FLIES, 0..1, and the two rules choose it DIFFERENTLY because
       the same proxy is right for one and useless for the other.
       A BUILDING uses the bbox-diagonal share, which spreads its pieces 0.11 to 0.70 and
       makes a floor slab barely leave the ground.
       A UNIT uses the TRIANGLE share, because a vehicle's every piece is a thin panel
       spanning most of the model's box: measured on the Medium Tank, the diagonal proxy
       gives 0.724, 0.818 and 0.845 for a 6-triangle panel, the 41-triangle turret and a
       16-triangle panel -- all heavy, all within a fifth of each other, so every piece
       launches at the same speed and lands 0.12 to 0.17 cells away on a tank that is a
       full cell long. That is a slump, not a shatter. The triangle share gives 0.066,
       0.451 and 0.176 for the same three, ranges of 0.65, 0.33 and 0.55 cells, and it
       correctly makes the turret the heaviest thing on the tank. */
    float mass;
    bool  flat;                      /* a panel, not a lump: slides, does not roll */
};
struct ShatterMesh { std::vector<ShatterPiece> pieces; float diag; bool done; };
extern std::map<int, ShatterMesh> g_shatMesh;
/* UNITS GET THEIR OWN CACHE AND THEIR OWN RULE, and the separation is not tidiness.
   The building rule applied to a unit leaves a Mammoth's turret in five pieces; the unit
   rule applied to a building is a REGRESSION -- measured, it takes HAND from 11 pieces to
   14 and in doing so loses the ball, which is the one thing this whole feature was asked
   for by name. Buildings must come out bit-identical or G91 goes red. */
extern std::map<int, ShatterMesh> g_shatMeshUnit;

/* ---- a piece in flight --------------------------------------------------------- */
struct ShatterLive {
    int   mi, tri0, tri1, house, face;
    int   id, k, serial;             /* owning object, piece index, death serial */
    /* WHAT KIND OF OBJECT DIED. Heap ids are numbered per kind, from 0 in each pool, so
       a vehicle's id alone says nothing about which building shares it. Only a building's
       pieces stand in for an object that is still in the heap (shatter_owns); a vehicle
       or an aircraft has left the heap by the time its pieces spawn. */
    bool  unit;
    std::uint64_t buildingTicket = 0, vehicleTicket = 0;
    int   launchTick;                /* it hangs in place until this tick */
    float px, py, pz, vx, vy, vz;    /* world, cells and cells/tick */
    float ppx, ppy, ppz;             /* previous tick, for the sub-tick lerp */
    float ex, ey, ez, pex, pey, pez; /* euler, radians */
    /* TWO ROTATIONS, AND THEY MUST NOT SHARE STORAGE. The tumble is a per-tick euler
       RATE, the cartridge's 0.05 * (byte - 127) law, which at the shipped
       shatter_spin of 0.295 (fx_state.h:432) is bounded by 0.033 rad/tick, about
       1.9 degrees per axis. It reaches the dial's 0.11 rad/tick only at spin = 1.0,
       which is the cartridge's own chunk rate and not what anybody plays.
       The roll is a UNIT-LENGTH AXIS that the angle accumulated in rolled turns about
       at draw time. One triple used to hold whichever of the two had been written
       last, and the cost was this: a piece that had rolled once and then left the
       ground added a unit vector to its euler every tick, about a radian, some thirty
       times the intended tumble and independent of the spin dial entirely. Downhill
       that is nearly every tick, because py does not move on the tick after a roll
       while the ground under the new px/pz has already dropped, so a rounded piece
       rolling off a slope spun itself into a blur and kept it up until the backstop
       caught it. */
    float tx, ty, tz;                /* the euler tumble RATE, radians per tick */
    float rx, ry, rz;                /* the rolling AXIS, unit length once it rolls */
    float cmx, cmy, cmz;             /* the piece's centroid in MESH units */
    float r, low, high, mass;
    bool  flat, resting, launched;
    int   restTick, bounces, groundTick;
    float rolled;
};
extern std::vector<ShatterLive> g_shatLive;
extern bool g_shatter;      /* --noshatter is the A/B */
extern int  g_shatLastTick;
extern int  g_shatDropped;
/* Heap ids are recycled, and a slot can die twice inside one linger window, which
   would put two piece sets in the pool under the same (id, k). The serial makes the
   diagnostic lines unambiguous and gives the pool a real key. */
extern int  g_shatSerial;

const ShatterMesh& shatter_mesh(int mi);

/* ---- 3x3 helpers, local and tiny ------------------------------------------------ */
static void shat_euler(float ax, float ay, float az, float* m)
{
    const float sx=sinf(ax),cx=cosf(ax),sy=sinf(ay),cy=cosf(ay),sz=sinf(az),cz=cosf(az);
    m[0]= cy*cz;              m[1]= -cy*sz;             m[2]=  sy;
    m[3]= sx*sy*cz + cx*sz;   m[4]= -sx*sy*sz + cx*cz;  m[5]= -sx*cy;
    m[6]=-cx*sy*cz + sx*sz;   m[7]=  cx*sy*sz + sx*cz;  m[8]=  cx*cy;
}
void shat_axis(float x, float y, float z, float a, float* m);
static void shat_mul(const float* a, const float* b, float* o)
{
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            o[r*3+c] = a[r*3]*b[c] + a[r*3+1]*b[3+c] + a[r*3+2]*b[6+c];
}

const ShatterMesh& shatter_mesh_unit(int mi);

void shatter_view_prune();
void shatter_vehicle_view_prune();

/* Does the shatter pool own this object's geometry? While it does, draw_object_mesh must
   not also draw the building: the pieces ARE the building. The empty-pool early-out keeps
   this free in every frame where nothing has died, which is nearly all of them.
   BUILDINGS ONLY, AND ONLY A BUILDING'S PIECES. The id used to be matched on its own, and
   a ground vehicle's pieces are registered under its plain unit id, which the building
   heap numbers independently: every vehicle that shattered hid the building sharing its
   id, and that building's shadow, for the three seconds or so its debris lived. A dead
   vehicle has already left the heap, so nothing standing is ever the pool's but a
   building. */
static bool shatter_owns(const SimObject& o)
{
    if (g_shatLive.empty() || o.id < 0 || o.kind != K_BUILDING) return false;
    for (size_t i = 0; i < g_shatLive.size(); i++)
        if (!g_shatLive[i].unit && g_shatLive[i].id == o.id) return true;
    return false;
}

void shatter_reset(void);

void shatter_draw(int pass, bool fadingPass);
void shatter_dump(void);
#endif
