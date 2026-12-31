/* ====================================================================================
 *  grass_field.h -- THE CRUSH FIELD: where the grass is pressed flat, and how dark it
 *  stands. One map-wide RGBA16F target, four channels, no ping-pong.
 *
 *  WHAT THIS FILE IS NOT. It is not the grass MASK and it is not the grass COLOUR.
 *  Those are read once at load from the terrain sheets (the cartridge atlas for the
 *  mask, the DRAWN atlas for the colour) and they never change while a mission runs.
 *  This file holds the half that DOES change: what the battle has done to the ground
 *  since the mission started, plus the shroud, so a blade knows both.
 *
 *      R  PRESS      how flat the grass lies here. Two thin bands a vehicle, laid
 *                    along the path it actually took, and the whole hull footprint of a
 *                    vehicle standing on it, which RAMPS towards 1.0 on the flatten
 *                    clock rather than landing there. Decays slowly, which is the blade
 *                    standing back up.
 *      G  COVER      the ground is CLAIMED right now: a building's footprint or a parked
 *                    hull, plus one blade height of skirt around each, and the cleared
 *                    ring round a building put down during the mission, which ramps up
 *                    on the fade clock. Pinned at 1.0 while the claim stands, decays when
 *                    it is released, which is how grass grows back over a razed
 *                    footprint.
 *      B  SHROUD     shroud_corner_vis at this point, written per CORNER from the same
 *                    coverage array the shroud blanket's own vertex fade uses.
 *      A  TRAMPLE    a CLOCK, not a strength: 1.0 while a hull stands on the ground, then
 *                    falling at one fixed rate, so (1 - A) times the clock's life is the
 *                    simulated time since the hull left. The blade reads the fade out
 *                    and the regrowth off it. 0 is ground no vehicle has touched, or
 *                    ground that has fully grown back, and the two look the same.
 *
 *  The blade leans by R, is removed by G, fades and regrows by A, and multiplies its
 *  colour by B.
 *
 *  WHY THE SHROUD IS IN HERE AT ALL, which is the least obvious part of the design.
 *  The shroud blanket rides 0.11 world units above the ground with depth writes OFF.
 *  A blade at the shipped height stands 0.13 to 0.20 cells tall, which is well above
 *  that, so the blade is IN FRONT of the blanket and depth-rejects it: lit grass
 *  standing on unexplored map, and no draw order fixes it because the blade wins the
 *  depth test honestly. So the shroud multiplies the blade in the blade's own shader,
 *  and it is read from HERE rather than from a second sampler because it has to be the
 *  same per-corner coverage the blanket uses (game/shroud_mod.h:567, and the account
 *  at game/cnc_eyes.cpp:6786-6800 of why the terrain takes the same byte). Two systems
 *  reading two different shroud numbers is how a feather band ends up with a bright
 *  fringe of grass along it.
 *
 *  WHY NO PING-PONG. The water field ping-pongs because the wave equation reads its
 *  NEIGHBOURS (the laplacian at game/water_mod.h:855-857). Every update here reads only
 *  its own texel, so the second target and the whole update shader go away. There is no
 *  GLSL program in this file at all: the decay is a blended quad, the stamps are
 *  blended triangle strips, and the shroud is a Gouraud strip per cell row. Fixed
 *  function, immediate mode, one framebuffer.
 *
 *  ENHANCED ONLY, and the two halves are gated on DIFFERENT things because they run at
 *  different moments. The draw half is gated on g_fxActive, which means the chain is
 *  running right now and is only ever true inside the world pass. The TICK half is not:
 *  it is called from the object refresh, between frames, with that flag down, so it is
 *  gated on g_fx.enabled, the tier switch, which is stable across a frame. Gating the
 *  tick half on g_fxActive silently records nothing, ever. Both also need the
 *  framebuffer entry points fx_gl.h resolves. CLASSIC and the Win98 build never reach
 *  either half and must stay byte identical. The one entry point this file needs that fx_gl.h does not resolve is
 *  glBlendEquation, and it is resolved HERE, in its own optional group with its own
 *  ready flag, precisely so that a driver without it loses the grass and keeps bloom,
 *  shadows, water and trees. It must never be added to fx_gl.h at FX_REQ.
 * ==================================================================================== */
#ifndef OPENCNC3D_GRASS_CRUSH_FIELD_H
#define OPENCNC3D_GRASS_CRUSH_FIELD_H

/* ------------------------------------------------------------------------------------
 *  WHERE THIS FILE SITS IN cnc_eyes.cpp, and the three lines that call it.
 *
 *  Include it directly after water_mod.h (game/cnc_eyes.cpp:6979). Everything it reads
 *  is above that point: SimObject and g_objects (2317, 2510), smooth_key (2888),
 *  SMOOTH_JUMP_CELLS (2794), g_bldCellNow (3249), shroud_corner_vis (shroud_mod.h,
 *  included at 438), cell_in_view and the view rectangle (6422, 6468), g_pack.mesh and
 *  MODE_SHADOW (915, 963), water_is_boat (water_mod.h:829). mesh_for is forward
 *  declared at 3283, which is all a call needs.
 *
 *  THE TICK HALF AND THE DRAW HALF ARE SEPARATE ON PURPOSE, and this is the one place
 *  where this file departs from the water precedent deliberately. The running-track
 *  phase already had to learn it (game/cnc_eyes.cpp:2806-2810): "a draw does not happen
 *  on every tick under a script, and a phase that advanced per drawn frame would make
 *  two --shot runs of the same script disagree." A tread mark is exactly that kind of
 *  phase, and it is permanent, so it is worse. So:
 *
 *    1. Forward declare beside the other per-tick observers, around line 3283:
 *           static void grass_crush_note_tick(void);
 *    2. Call it in the once-per-tick block in refresh_objects, next to
 *       bld_footprints_age() (game/cnc_eyes.cpp:4043). It touches NO GL. It records
 *       what the tick did.
 *    3. Call grass_crush_sim() in draw_frame, immediately before the grass draw, which
 *       goes after draw_smudges() and before draw_tiberium_solid()
 *       (game/cnc_eyes.cpp:20390-20394). It replays the recorded ticks into the field
 *       and touches nothing else.
 *
 *  grass_crush_sim() returns 1 when a field exists to be sampled. If it returns 0 THE
 *  GRASS MUST NOT DRAW AT ALL. That is not a preference. Without the field there is no
 *  cover channel, so blades stand through buildings and vehicles, and the keystone of
 *  the whole feature (the blade writes no depth, so the ground's own normal triangle
 *  lights it) inverts wherever a blade overlaps an object: the scene depth belongs to
 *  the object, the ground lambert is skipped, the occlusion weight doubles, and every
 *  building and unit wears a dark halo one blade tall. Grass with no crush field is not
 *  degraded grass, it is broken grass.
 * ---------------------------------------------------------------------------------- */

/* ---- Tokens ---------------------------------------------------------------------
   Spelled out the way fx_gl.h spells its own: a token is a number, and the two
   platforms disagree about which header already carries which. */
#ifndef GL_RGBA16F_ARB
#define GL_RGBA16F_ARB              0x881A
#endif
#ifndef GL_FUNC_ADD
#define GL_FUNC_ADD                 0x8006
#endif
#ifndef GL_MIN
#define GL_MIN                      0x8007
#endif
#ifndef GL_MAX
#define GL_MAX                      0x8008
#endif
#ifndef GL_FUNC_SUBTRACT
#define GL_FUNC_SUBTRACT            0x800A
#endif
#ifndef GL_FUNC_REVERSE_SUBTRACT
#define GL_FUNC_REVERSE_SUBTRACT    0x800B
#endif
#ifndef GL_BLEND_EQUATION_RGB
#define GL_BLEND_EQUATION_RGB       0x8009
#endif
#ifndef GL_BLEND_EQUATION_ALPHA
#define GL_BLEND_EQUATION_ALPHA     0x883D
#endif
#ifndef GL_BLEND_DST_RGB
#define GL_BLEND_DST_RGB            0x80C8
#endif
#ifndef GL_BLEND_SRC_RGB
#define GL_BLEND_SRC_RGB            0x80C9
#endif
#ifndef GL_BLEND_DST_ALPHA
#define GL_BLEND_DST_ALPHA          0x80CA
#endif
#ifndef GL_BLEND_SRC_ALPHA
#define GL_BLEND_SRC_ALPHA          0x80CB
#endif
#ifndef GL_FRAMEBUFFER_BINDING
#define GL_FRAMEBUFFER_BINDING      0x8CA6
#endif
#ifndef GL_CURRENT_PROGRAM
#define GL_CURRENT_PROGRAM          0x8B8D
#endif

/* ---- The one optional entry point, in its own group -------------------------------
   glBlendEquation is GL_VERSION_1_4. macOS declares it; the mingw GL/gl.h this file is
   also compiled against is frozen at GL_VERSION_1_1 and declares neither it nor
   glBlendFuncSeparate, so NEITHER may be named directly anywhere below or the Windows
   cross build stops compiling. glBlendFuncSeparate is not needed at all: nothing in
   this tree ever sets a separate RGB and alpha blend function (grep gives zero hits
   across game/), so plain glBlendFunc restores faithfully, and the restore checks that
   assumption and says so out loud if it is ever false.

   ITS OWN READY FLAG, NEVER fx_gl.h's FX_REQ. fx_gl.h:181-186 makes fx_gl_ready
   all-or-nothing: one missing required pointer switches off bloom, shadows, water and
   trees together. A driver with no EXT_blend_minmax should lose exactly one feature. */
typedef void (APIENTRY *GRASSPFNBLENDEQUATION)(GLenum);
extern GRASSPFNBLENDEQUATION grass_glBlendEquation;
/* The blend equation goes through the state cache (gl_state_cache.h), which shadows it
   only from here: no other call in this tree sets it. */
static inline void gls_grass_blend_equation(GLenum e)
{
    (grass_glBlendEquation)(e);
    GlsKnown& k = g_glsShadow.blendEq;
    k.known = e == GL_FUNC_ADD || e == GL_FUNC_SUBTRACT || e == GL_FUNC_REVERSE_SUBTRACT || e == GL_MIN || e == GL_MAX;
    k.i[0] = k.i[1] = (GLint)e;
}
#define grass_glBlendEquation(e) gls_grass_blend_equation(e)
extern int  g_crushGlTried;
extern int  g_crushGlReady;

int grass_crush_gl_load(void);

/* THE FALLBACK THAT WAS CONSIDERED AND REJECTED, so nobody adds it later thinking it
   was overlooked. Multiplicative decay needs no new entry point at all: GL_FUNC_ADD
   with glBlendFunc(GL_ZERO, GL_SRC_COLOR) gives dst *= src in plain GL 1.1, and
   additive stamps with the reader clamping would replace GL_MAX. It is rejected because
   GL 2.1 does not specify the blend rounding mode. On a driver that truncates, dst *= d
   loses one ulp a step whatever d is; on a driver that rounds to nearest, 1.0 * d rounds
   back to 1.0 for every d above 0.999756 and the texel NEVER CHANGES AGAIN. That is
   tread marks that never fade and, because the same quad carries the cover channel,
   grass that never grows back on any razed footprint, for the rest of the session, with
   no GL error and nothing in the log. The subtractive decay below decreases under every
   rounding mode. One feature switched off loudly beats one feature frozen silently. */

/* ---- Size, and the cap it announces rather than hides -----------------------------
   16 texels a cell is chosen against the measured track width, not copied from the wave
   field's 12. A Medium Tank's single band is 0.113 cells of authored width; at 12 texels
   a cell that is 1.36 texels, at 16 it is 1.81. The gauge between the two tracks
   (0.78 of the beam, 0.40 cells on an MTNK) is 6.4 texels at 16, so the two tracks stay
   separate rather than merging into one swathe.

   THE CAP IS IN BYTES, not in width, because bytes are what actually runs out, and it
   is announced every time it bites. 32 MiB with the table it produces:

       map        res   texels        RGBA16F
       62 x 62     16    992 x 992     7.51 MiB     every shipped mission map
       64 x 64     16   1024 x 1024    8.00 MiB
      128 x 128    16   2048 x 2048   32.00 MiB     exactly at the cap
      256 x 256     8   2048 x 2048   32.00 MiB     HALVED, and it says so

   For scale, the wave field already spends two RGBA16F targets at 768 x 768, 9.00 MiB,
   on a 64-cell map, and there is only one target here because there is no ping-pong.

   WHAT THE HALVE COSTS ON A 256-CELL MAP, stated here rather than discovered: one texel
   becomes 0.125 cells, the one-texel floor below widens every band to 0.25 cells of core
   plus 0.25 of shoulder, and a Mammoth's two tracks (centres 0.547 cells apart) merge
   into a single swathe about a cell wide. Every lighter vehicle merges harder. That is a
   visible quality step between a 64-cell mission and an XL one, and it belongs in the
   dial's help text. Do not assume 64: one shipped pack is 256 x 256, and the renderer's
   ceiling (C3D_MAP_MAX, game/c3d_ceiling.h:45) is 256. */
#ifndef GRASS_CRUSH_RES
#define GRASS_CRUSH_RES        16
#endif
#ifndef GRASS_CRUSH_MAXBYTES
#define GRASS_CRUSH_MAXBYTES   (32 * 1024 * 1024)
#endif
#define GRASS_CRUSH_BPT        8            /* bytes a texel, RGBA16F */

/* THE DECAY GRID. One fp16 ulp in [0.5, 1) is 2^-11. Every per-tick step below is
   quantised to an integer multiple of it, and that one line is what makes the decay
   EXACT: any fp16 value in [0, 1] lies on a grid at least as fine as 2^-11, so
   v - k*2^-11 is exactly representable and no rounding of any mode ever occurs. The
   field is then bit identical on every driver rather than "bit identical on one machine
   and close on another", which is the strongest determinism claim anything in this
   chain makes. The price is a coarse ladder at the slow end (see the table below) and
   it is worth paying. */
#define GRASS_CRUSH_ULP        (1.0f / 2048.0f)
#define GRASS_CRUSH_TICKS_HZ   15.0f        /* the brain's own rate */

/* Ticks of backlog past which the field is CLEARED instead of replayed. The replay is
   one decay quad plus that tick's stamps, per tick, and it must not be capped by
   dropping steps: dropping them is what makes the fade rate follow the frame rate,
   which is the defect this whole file is arranged to avoid. 120 ticks is eight seconds
   of game time with no drawn frame, which means something else has already gone very
   wrong, and a clear is honest where an under-decay is a lie. */
#define GRASS_CRUSH_MAXSTEPS   120

/* Above this many cells the shroud channel is refreshed only over the view rectangle
   plus a margin, rather than over the whole map. THE FULL-MAP REFRESH IS NOT FREE, and
   an earlier note here said it was: at 128 x 128 it is 128 triangle strips of 258
   vertices, so 33,024 vertices in immediate mode, each with a colour call and a
   position call of its own, which makes it the most expensive single thing this file
   draws. It is affordable because crush_shroud_dirty pays it only when the shroud has
   actually changed, rather than once an engine tick. 256 x 256 would be four times the
   vertices and is refused. See crush_shroud_pass. */
#define GRASS_CRUSH_SHROUD_FULL_CELLS  (128 * 128)
#define GRASS_CRUSH_SHROUD_MARGIN      6.0f     /* cells beyond the view rectangle */

/* THE FLAT END OF THE CAMERA, in radians, and it is the SMALL pitch. n64_pitch is an
   elevation, positive looking down (game/cnc_eyes.cpp:5525), so of the cartridge's two
   the near zoom's 0.78 is the flattest tilt the rig reaches and the far zoom's 0.92 is
   the most top-down (game/cnc_eyes.cpp:5457-5458). The clearance a blade needs is
   h*cot(pitch), which GROWS as the camera flattens, so the pitch that binds is the
   SMALLEST one reachable and never the largest.

   The skirt is sized from a FIXED pitch rather than from the live one so that it is a
   constant: a skirt that grew and shrank with the zoom would leave a ring of regrowing
   grass around every building each time the player zoomed in, on the cover channel's
   own timescale.

   This constant is only the cartridge half of the bound. Grass is Enhanced only, and
   there the isometric row replaces the zoom-linked lerp with a tilt dial floored just
   above half the field of view (game/cnc_eyes.cpp:5531-5536), which is 26 degrees at
   the shipped 48 degree fov and flatter than anything the cartridge reaches. That floor
   moves only when a dial moves, never with the zoom, so crush_skirt_cells folds it in
   and the skirt still stands still while a mission runs. The editor's free camera is
   left out on purpose: it is unbounded below, and reading it would put the skirt back
   on the frame. */
#ifndef GRASS_CRUSH_PITCH_FLAT
#define GRASS_CRUSH_PITCH_FLAT  0.78f
#endif

/* ---- The dials -------------------------------------------------------------------
   Kept in a struct with defaults so this file compiles and runs before fx_state.h grows
   a row, and so the balance of the feature is in data rather than in literals scattered
   through the passes. THE ROWS TO ADD, in fx_state.h's own shape, beside the water_wake
   group at fx_state.h:735-745:

     { FXP_FLOAT, "crush_tread_life", "tread mark life (s)", FXO(crush_tread_life),
       0.07f, 136.0f, 0, "how long a vehicle's tracks take to fade to nothing" },
     { FXP_FLOAT, "crush_cover_life", "regrowth (s)", FXO(crush_cover_life),
       0.07f, 136.0f, 0, "how long grass takes to grow back over ground a building or a
       vehicle has left" },
     { FXP_FLOAT, "crush_gauge", "track spacing", FXO(crush_gauge), 0.0f, 1.2f, 0,
       "how far apart a vehicle's two tracks are, as a fraction of its beam" },
     { FXP_FLOAT, "crush_band", "track width", FXO(crush_band), 0.0f, 0.6f, 0,
       "how wide one track is, as a fraction of the beam; never thinner than one texel
       of the field" },
     { FXP_FLOAT, "crush_press", "track depth", FXO(crush_press), 0.0f, 1.0f, 0,
       "how flat a track presses the grass; 1 flattens it completely" },
     { FXP_FLOAT, "crush_skirt", "clearance", FXO(crush_skirt), 0.0f, 2.0f, 0,
       "how far past a building or a hull the grass is cleared, in blade heights" },

   and one bridge line at the top of grass_crush_sim, which is the only place the two
   ever meet:  g_crushDials.tread_life = g_fx.crush_tread_life;  and so on, plus
   g_crushDials.blade_height = g_fx.grass_height.

   THE LIFE DIALS ARE IN SECONDS, not in a per-tick factor, and that is deliberate. A
   slider whose whole useful range is 0.97 to 0.9999 is three hundredths of travel and
   nobody can tune on it. Seconds also state the ceiling honestly: one ulp a tick is the
   slowest step that is guaranteed to move at all, which is 2048 ticks, which is 136.5
   seconds. Anything longer is clamped and announced.

   THE LADDER, because the quantisation is coarse at the slow end and the panel should
   not pretend otherwise. steps of k ulps -> achieved life:
       k=1  136.5 s     k=2  68.3 s     k=3  45.5 s     k=4  34.1 s
       k=6   22.8 s     k=8  17.1 s     k=16  8.5 s     k=32  4.3 s
   The defaults below land on k=2 (68.3 s of tread) and k=8 (17.1 s of regrowth), and
   grass_crush_sim prints the achieved value rather than the asked-for one whenever the
   debug flag is set. */
struct GrassCrushDials {
    float tread_life;      /* seconds for a tread mark to reach nothing            */
    float cover_life;      /* seconds for grass to grow back over released ground  */
    float gauge;           /* track centres apart, as a fraction of the beam       */
    float band;            /* one track's width, as a fraction of the beam         */
    float press;           /* how hard a track presses, 0..1                       */
    float skirt;           /* clearance past a silhouette, in blade heights        */
    float blade_height;    /* cells: g_fx.grass_height. The skirt is measured in it */
    float flatten;         /* seconds for grass under a hull to bend down flat      */
    float fade;            /* seconds for trampled grass to fade once it is left    */
    float ring;            /* cells of grass cleared round a newly placed building   */
};
extern GrassCrushDials g_crushDials;

/* THE SOFT EDGE OF A BUILDING'S RING, in cells. The ring is full strength out to the
   dial's radius less half of this and nothing at the radius plus half of it, so the dial
   names the middle of the edge and the field ends in a blend rather than a ruled line. */
#define GRASS_CRUSH_RING_SOFT  1.0f

/* HOW LONG A VEHICLE MAY STAND STILL AND STILL BE DRIVING. The brain moves a unit in a
   stutter: measured on a Medium Tank crossing open ground, one tick in five has no
   displacement at all, and a vehicle picking its way round infantry pauses for two.
   Read tick by tick, every one of those pauses is a parked vehicle, and a parked vehicle
   claims the ground under it in the COVER channel at full strength. That is what made
   grass vanish at once under anything that drove over it: the claim landed every fifth
   tick along the whole route, hull wide plus the skirt, and the tread bands the moving
   case was written to lay were buried inside it. Eight ticks is a little over half a
   second, four times the longest pause measured while driving. */
#define GRASS_CRUSH_STILL_TICKS  8

/* What a vehicle is doing to the ground this tick. */
enum {
    CRUSH_NEVER   = 0,   /* has not moved since it was first seen: it was already there */
    CRUSH_DRIVING = 1,   /* moved within the last GRASS_CRUSH_STILL_TICKS ticks         */
    CRUSH_PARKED  = 2    /* drove here and has stood still since                        */
};

/* ---- The target ------------------------------------------------------------------ */
extern FxRT   g_crushRT;
extern int    g_crushRes;               /* texels a cell, after the cap           */
extern int    g_crushW, g_crushH;   /* texels                                 */
extern int    g_crushGridW, g_crushGridH;
extern char   g_crushScen[20];
extern int    g_crushFrame;            /* the last engine tick stamped into it    */
extern int    g_crushHalveSaid;
extern int    g_crushMaxTex;

/* Raised when the driver refuses the half-float target, so that the allocation is
   attempted once and not once a drawn frame for the rest of the session. A driver that
   refuses it refuses it for the same reason every later frame, and the refusal path
   frees the target and leaves g_crushW at zero, which is exactly what the size test in
   the sim reads as a field not built yet: without this the whole create, check and free
   of a texture up to the byte cap would run sixty times a second on the weakest card in
   the range. It lives with the other target state rather than with the entry-point flag
   because it is a fact about the target. Cleared when the field is dropped, so a new
   mission asks the driver once more rather than inheriting the last one's verdict. */
extern int    g_crushRTRefused;

/* The shroud half tracks its own reasons to redraw: the tick it was written on, the
   integer view rectangle it covered, and A COPY OF THE SHROUD IT DREW.

   The copy is the load-bearing part. Blue survives every other pass in this file
   untouched, because the decay, the stamps and the floor all run with the colour mask
   on R and G, so rewriting blue with the values it already holds is work with no
   result. A tick counter cannot tell that case from a real one: the corner coverage
   field is dirtied on every shroud fetch, which is once an engine tick whether or not
   a single cell byte moved, so anything keyed to the tick redraws the whole channel
   fifteen times a second to put back exactly what was there.

   What is kept is the per-cell SOURCE the coverage field is averaged out of, not the
   corner floats: a quarter of the bytes, valid without a rebuild, and independent of
   whether the ground pass has already run this frame. It costs one byte a cell of the
   renderer's ceiling. */
extern int    g_crushShroudFrame;
extern int    g_crushShroudX0, g_crushShroudZ0, g_crushShroudX1, g_crushShroudZ1;
extern unsigned char g_crushShroudCells[sizeof g_shroudCell];
extern int    g_crushShroudGate;
extern int    g_crushShroudGX, g_crushShroudGY;
extern int    g_crushShroudGW, g_crushShroudGH;
extern int    g_crushShroudCornW, g_crushShroudCornH;

/* ---- What one tick did ------------------------------------------------------------
   Flat arrays with per-tick ranges rather than a vector of vectors: the queue is drained
   whole on every sim call, so three vectors and two indices are the entire structure.

   A tick's worth of a full skirmish is 150 vehicles and 142 building runs, about 5 KB.
   The backlog is capped at GRASS_CRUSH_MAXSTEPS ticks, so the queue cannot exceed about
   600 KB even in the worst case, and in practice it holds one tick. */
struct CrushVeh {
    float x, z;            /* engine truth at this tick, in cells                  */
    float px, pz;          /* engine truth at the previous tick; equal if none      */
    float beam, len;       /* the hull, in cells, from its own mesh                 */
    float dirx, dirz;      /* unit heading along the path taken                     */
    unsigned char moved;   /* did it travel this tick                               */
    unsigned char haveDir; /* has it ever travelled                                 */
    unsigned char state;   /* CRUSH_NEVER, CRUSH_DRIVING or CRUSH_PARKED             */
};
struct CrushRect { float x0, z0, x1, z1; };   /* claimed ground, cells, no skirt yet  */
/* One building's cleared ring on one tick: its footprint in cells, and how far through
   the flatten and the fade it has got, both 0..1. The radius is applied at draw time. */
struct CrushRing { float x0, z0, x1, z1; float press, cover; };
struct CrushTick { int frame, vehFirst, vehCount, rectFirst, rectCount, ringFirst, ringCount; };

extern std::vector<CrushVeh>  g_crushVeh;
extern std::vector<CrushRect> g_crushRect;
extern std::vector<CrushTick> g_crushTick;
extern std::vector<CrushRect> g_crushRectExtra;   /* see grass_crush_note_rect */
/* Red Alert's apron cells this parse, the control switch, and the last count logged:
   see crush_apron_rects. */
extern std::vector<SmudgeCell> g_crushApronRa;
extern bool g_crushApronOn;
extern int  g_crushApronSaid;
extern std::vector<CrushRing> g_crushRing;

/* EVERY BUILDING FOOTPRINT THE FIELD HAS SEEN, keyed on the footprint map's own key (the
   origin cell), and whether it earns a ring. A building earns one when the field first
   sees it IN BSTATE_CONSTRUCTION, which is the same test the placement jolt makes: a
   mission's own structures arrive complete and get none, and selling shares the build
   state but is never a first sighting. `born` is the engine frame of that first sighting,
   and the ring's whole timeline is counted from it in ticks. A footprint that changes
   shape under one key is a different building. */
struct CrushBld { int x0, z0, x1, z1; int born; unsigned char ring; };
extern std::map<int, CrushBld> g_crushBld;

/* Where each vehicle stood last tick. KEYED ON smooth_key, NEVER ON o.id.
   game/cnc_eyes.cpp:3308-3312 records why: units and aircraft are separate heaps that
   share one integer id space, and a heap slot is RECYCLED into a new object on the tick
   after the old one died. Keyed on the bare id, the first tick of a replacement tank
   finds its predecessor's last position and sweeps a tread mark from the war factory
   door to wherever that one died. The SMOOTH_JUMP_CELLS guard below is the second
   defence against the same thing and against reinforcement drops, and it is the same
   threshold the movement filter and the running track already use. */
struct CrushPrev { float x, z; float dirx, dirz; int lastFrame; int lastMoved; unsigned char haveDir; };
extern std::map<int, CrushPrev> g_crushPrev;
extern int g_crushNoteFrame;
extern int g_crushOverflow;   /* the backlog passed the replay cap: clear, do not trim */

/* ---- The hull, measured off the mesh ---------------------------------------------
   NOT cart_dimw_for_mesh, and the two reasons are both measured.
   It returns max(halfX, halfZ), which is the hull's LENGTH, and a tread gauge needs the
   BEAM, which is the other one. And it then puts that through the console's health-bar
   arithmetic, *48/1000 with a floor of 8, and that floor exists to keep a health bar
   visible: through it BIKE, ARTY, JEEP and BGGY all collapse to the same number and a
   Recon Bike lays tracks as wide as a Mammoth.

   Measured off SCM01EA.pack by walking the same non-MODE_SHADOW triangles
   cart_dimw_for_mesh walks (game/cnc_eyes.cpp:11565-11576), beam = 2*min(halfX,halfZ)
   in cells, and reproduced independently by the review:

     BIKE 0.289  ARTY 0.355  JEEP 0.373  BGGY 0.414  LTNK 0.418  APC 0.441  FTNK 0.445
     STNK 0.453  MSAM 0.496  MTNK 0.514  HARV 0.543  MCV 0.680   HTNK 0.701

   min() rather than "the X extent" because BOAT is authored across rather than along
   (halfX 846, halfZ 227); boats are excluded from this pass entirely, but a rule that
   only works because of an exclusion is a rule waiting to break.

   AND IT BOUNDS-CHECKS THE MESH INDEX, which is the guard the design dropped and
   cart_dimw_for_mesh keeps at game/cnc_eyes.cpp:11561: mesh_for returns -1 both when the
   type is not in the pack and when it is but at conf < 1, and g_pack.mesh[-1] on a
   std::vector is undefined behaviour on exactly the stale-pack path this project keeps
   hitting. A missing mesh falls back to the median hull instead, so the silhouette is
   still cleared and the marks are still plausible. */
struct CrushHull { float beam, len; };
extern std::map<int, CrushHull> g_crushHullCache;

CrushHull crush_hull_for_mesh(int mi);

/* ---- Small helpers ---------------------------------------------------------------- */

static float crush_texel_cells(void)
{
    return g_crushRes > 0 ? 1.0f / (float)g_crushRes : 1.0f / (float)GRASS_CRUSH_RES;
}

float crush_skirt_cells(void);

float crush_step_for_life(float seconds);

/* THE TRAMPLE CLOCK'S ONE STEP, and the life it actually achieves. One clock runs the
   fade out and the regrowth after it, so its life is the fade dial plus the regrowth
   dial, and the quantisation above lands the whole of its error on the regrowth: the
   blade reads the fade as the dial says it and the regrowth as whatever is left. At the
   defaults, 4 s plus 18 s asks for 6.2 ulps a tick and gets 6, a life of 22.8 s, so the
   regrowth runs 18.8 s. One tick of the clock is exactly one fifteenth of a second of
   age at any setting, because the step is a whole number of ulps. */
static float crush_trample_step(void)
{
    return crush_step_for_life(g_crushDials.fade + g_crushDials.cover_life);
}
static float grass_crush_trample_life(void)
{
    return 1.0f / (crush_trample_step() * GRASS_CRUSH_TICKS_HZ);
}
static float grass_crush_trample_fade(void)
{
    const float life = grass_crush_trample_life();
    float f = g_crushDials.fade;
    if (f < 0.0f) f = 0.0f;
    if (f > life) f = life;
    return f;
}

static GLuint grass_crush_tex(void)   { return g_crushRT.tex; }
static int    grass_crush_res(void)   { return g_crushRes; }
static int    grass_crush_ready(void) { return g_crushRT.tex != 0 && g_crushW > 0; }

/* The blade samples the field at uv = (root.x / gridW, root.z / gridH), which is the
   same convention the water field already uses (game/water_mod.h:1530). */
static void grass_crush_uv_scale(float* sx, float* sy)
{
    *sx = g_gridW > 0 ? 1.0f / (float)g_gridW : 0.0f;
    *sy = g_gridH > 0 ? 1.0f / (float)g_gridH : 0.0f;
}

/* WHAT THE BLADE SHADER MUST DO WITH THE FOUR CHANNELS. Given here as text so that the
   two sides cannot drift apart, and because not every line of it is obvious.

   The clamps are cheap insurance rather than a repair. The decay is a subtraction with
   no clamp of its own (a float target does not clamp a blend result the way a
   fixed-point one does); the field is pushed back up to zero after every tick's decay
   and held at or under 1.0 after every ramp, so in the field as written no channel
   leaves [0, 1]; the reader clamps anyway, so a later pass that breaks that cannot
   reach the blade.

   The FETCH SPELLING DIFFERS BY STAGE in GLSL 1.20: the vertex stage has no implicit
   derivative, so it uses texture2DLod(f, uv, 0.0), and texture2DLod is vertex-only in
   1.20; the fragment stage uses plain texture2D. There is exactly one mip level, so the
   two read the same texels. Vertex texture fetch with GL_LINEAR is measured working on
   this driver (GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS 16), and the shroud must be read there
   rather than in the fragment stage so a card fades as one thing. */
extern const char* GRASS_CRUSH_GLSL_DECODE;

int crush_rt_init(FxRT* rt, int w, int h);

void grass_crush_free(void);

/* The whole per-mission state, dropped on a scenario change. The field is renderer
   memory of a battle and a new mission has not had one yet. The hull cache goes with
   it: a hull is measured from a MESH INDEX, and the indices belong to the pack, so
   grass_crush_free drops that too. */
static void grass_crush_reset(void)
{
    grass_crush_free();
}

/* ====================================================================================
 *  THE TICK HALF. No GL. Called once per engine tick from refresh_objects.
 * ==================================================================================== */

/* An extra source of claimed ground, in cells, before the skirt. Craters, scorch marks,
   concrete aprons, walls and tiberium all suppress grass in exactly the same way a
   building does and all of them already arrive per cell in the dump; none of them is in
   this file's scope, so the hook is here and the caller is elsewhere. Call it from the
   per-tick parse BEFORE grass_crush_note_tick, which drains it. */
static void grass_crush_note_rect(float x0, float z0, float x1, float z1)
{
    CrushRect r; r.x0 = x0; r.z0 = z0; r.x1 = x1; r.z1 = z1;
    g_crushRectExtra.push_back(r);
}

int crush_apron_rects(const std::vector<SmudgeCell>& cells);

/* ====================================================================================
 *  THE DRAW HALF. All the GL, and all of the state discipline.
 * ==================================================================================== */

/* Everything the world pass is entitled to get back exactly as it handed it over.
   STRICTLY LARGER THAN THE WAVE SIM'S LIST, and that is the point of writing it down:
   water_wave_sim saves five bits (game/water_mod.h:1046-1051) and relies on
   fx_fullscreen_quad to leave blend off, and it never touches the blend function, the
   blend equation, the colour mask, the scissor or the bound program. This pass sets all
   of them. The bug that shape of mistake already cost this project was three frames
   correct and one drawn flat, over and over, reported as flashing shadows. */
struct CrushGLSave {
    GLboolean depth, blend, alpha, cull, scissor, tex2d;
    GLboolean depthMask;
    GLboolean colMask[4];
    GLint     srcRGB, dstRGB, srcA, dstA;
    GLint     eqRGB, eqA;
    GLint     fbo;
    GLint     bind2d;
    GLint     prog;
    GLint     vp[4];
    GLfloat   col[4];
};

void crush_gl_save(CrushGLSave* s);

void crush_gl_restore(const CrushGLSave* s);

void crush_quad(float x0, float z0, float x1, float z1);

/* A BUILDING'S RING: its footprint grown by the dial's radius with ROUNDED corners, so
   the distance is measured from the footprint in every direction rather than in a square,
   and a soft edge GRASS_CRUSH_RING_SOFT wide. Stamped with GL_MAX in R and G at the
   ring's own press and cover, so it holds each channel at exactly the timeline's value
   through the decay step before it, never sums with a neighbouring ring, and never
   lowers a building's own cover or a vehicle's mark. A convex polygon, so the fan from
   the footprint's centre covers each texel once. */
#define GRASS_CRUSH_RING_ARC 8
void crush_ring_outline(const CrushRing& r, float d, float* xs, float* zs);
void crush_ring(const CrushRing& r, float radius);

void crush_band(float ax, float az, float bx, float bz,
                       float nx, float nz, float core, float soft, float press);

void crush_hull_cover(const CrushVeh& v, float skirt);

void crush_shroud_rect(int* ox0, int* oz0, int* ox1, int* oz1);

/* THE SWITCHES shroud_corner_vis tests before it consults the coverage field, as one
   word: the editor override, the terrain-light switch, the hard shroud path, the rim,
   the master switch, whether a snapshot is valid, and the end-of-match reveal. Any of
   them moving changes what this pass would draw without changing one cell byte. */
static int crush_shroud_gate(void)
{
    return (g_shroudEditorOff ?  1 : 0) | (g_shroudTerrainLight ?  2 : 0)
         | (g_shroudSoft      ?  4 : 0) | (g_shroudRimOn        ?  8 : 0)
         | (g_shroudOn        ? 16 : 0) | (g_shroudValid        ? 32 : 0)
         | (g_shroudRevealed  ? 64 : 0);
}

/* How many cell bytes of the snapshot this pass depends on, clamped to the mirror. */
static int crush_shroud_cells(void)
{
    const int n = (g_shroudGW > 0 && g_shroudGH > 0) ? g_shroudGW * g_shroudGH : 0;
    return n > (int)sizeof g_crushShroudCells ? (int)sizeof g_crushShroudCells : n;
}

int crush_shroud_changed(void);

void crush_shroud_remember(void);

int crush_shroud_dirty(void);

float crush_shroud_cell_vis(int x, int z);

void crush_shroud_write(int x0, int z0, int x1, int z1);

static void crush_shroud_pass(void)
{
    int x0, z0, x1, z1;
    crush_shroud_rect(&x0, &z0, &x1, &z1);
    if (x1 <= x0 || z1 <= z0) return;
    if (!crush_shroud_dirty()) return;
    crush_shroud_write(x0, z0, x1, z1);
}

int grass_crush_sim(void);

/* ====================================================================================
 *  THE GATE THIS WANTS, and it should be written in the same commit as the first pixel.
 *  The trees shipped with none and paid for it with four visual rounds.
 *
 *  Every failure this file is arranged against is SILENT: a decay routed through
 *  fx_fullscreen_quad flattens the field with no error, a multiplicative decay freezes
 *  it with no error, a dropped state leaves the next pass composited with GL_MAX and
 *  looks like a lighting bug elsewhere, and an axis-aligned band that falls between
 *  texels simply is not there. So the gate must read the field, not the screen:
 *
 *    1. drive one vehicle due EAST for twenty ticks, then read the field back with
 *       glGetTexImage. Assert the tread channel's maximum along the path is above 0.9.
 *       That one line catches the tent, the missing one-texel floor and the flattened
 *       field at once. Repeat at 45 degrees and require the two means within 20 per
 *       cent of each other: the whole point is that a track does not dim as a unit
 *       turns a corner.
 *    2. step thirty ticks with nothing moving and assert the same maximum has fallen,
 *       and fallen by the amount the dial promises within one ulp. That catches the
 *       freeze and any batching.
 *    3. assert the field is neither all zero nor constant.
 *    4. stand a building on grass and assert the cover channel is 1.0 a skirt's width
 *       OUTSIDE its footprint, which is contract B measured directly rather than
 *       inferred from a screenshot of a halo.
 *    5. take five --shot runs of the same script and require identical digests, which
 *       is G36c's own rule applied to a channel that now remembers things.
 * ==================================================================================== */

#endif /* OPENCNC3D_GRASS_CRUSH_FIELD_H */
