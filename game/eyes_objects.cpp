/* eyes_objects.cpp -- fires, damage and drawing buildings and vehicles.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---- ONE object, drawn the SAME WAY in every geometry pass ---------------------------
 *
 * WHY THESE EXIST. draw_frame walks the object list three times -- opaque, shadow, cutout
 * -- and each walk used to spell out its own draw_mesh call with fourteen arguments. They
 * were meant to be identical apart from the pass. They were not: the cutout call stopped
 * at build_frac, so it silently took the DEFAULTS for the last two, wobble = WOBBLE_NONE
 * and animT = -1. Every alpha-tested triangle of an object was therefore drawn in its
 * REST pose and dead level, while the opaque triangles of the SAME object animated and
 * leaned. One object, torn into two halves that disagree about what time it is.
 *
 * WHAT IT ACTUALLY AFFECTED, counted in the shipped packs rather than guessed: EYE, whose
 * 144-frame looping dish has 12 cutout triangles, and HARV, 8 against a 41-frame loop
 * (HARV is a vehicle, so those 8 were also the only part of it that never leaned).
 * Measured at a fixed tick, before against after: 40 changed pixels on SCB13EA and 24 on
 * SCB02EA, with the renderer proven deterministic at 0 across two runs of the same build.
 * NOT affected: the MCV deploy rig, which leaves through the mcvrig branch and always
 * passed its rigT, and the 3D cursors, which draw from cursor3d_mod.h.
 *
 * The fix is not a test for the divergence, it is the removal of the chance to diverge. A
 * gate asserting "the cutout region changes between ticks" was written, measured, and
 * THROWN AWAY: it passed on the broken binary too, because opaque triangles share those
 * pixels. There is no honest pixel gate for this one, so the invariant is enforced by
 * construction instead -- three call sites became one, and adding a fourth pass cannot
 * reintroduce the bug without deliberately writing a different call. */
/* The clip time for a finished object: a building takes its own decoded per-StructType
   arm if it has one, a vehicle is held at frame 0 because no simulation state drives its
   clip, and anything else runs the looping idle off the engine tick. A half-built
   structure animates not at all -- it is still assembling section by section. */
float object_anim_t(int mi, const SimObject& o)
{
    if (construction_frac(o) < 1.0f)
        return -1.0f;
    const PackMesh& m = g_pack.mesh[mi];
    /* THE CONSTRUCTION YARD HOLDS ITS SCENE-GRAPH CLIP AT REST, and its only motion is
       the texture book on the fans.

       the project owner, 19 Aug, with two Construction Yards side by side on the Test Map: the one he
       had just deployed from an MCV looked right, and the one placed at scenario start had
       its fan plate detached from the vault with grass showing through. Same model, same
       map, same frame -- which rules out the mesh, the textures, the extraction and the
       camera all at once, and leaves the only thing that differs between two instances of
       one building: their animation state. A placed yard sits in BSTATE_ACTIVE with
       dostage cycling 1,2,3 forever, so we were driving its clip; a freshly deployed one
       was not there yet.

       Disabling the clip for FACT puts the plate back on the vault exactly as the console
       has it, which is the measurement that settles this.

       And it is what the cartridge does. Differencing the project owner's own console capture frame by
       frame, the ONLY thing that moves on that building is the two fan discs -- the crane
       does not swing and the plate does not shift. FACT's clip is a one-shot crane cycle
       over t = 0..16000 with no driver behind it, and docs/animation-drivers.md measured
       the StageClass counter it would be keyed on as flat on hardware. So the console
       holds frame 0 and we were mapping a three-stage idle counter across a whole clip,
       which lands on arbitrary frames where the crane and everything parented to it are
       thrown out of position.

       This is deliberately NOT a blanket rule: the project owner confirmed the Barracks flag animates
       at the right speed, so other structures really do play theirs. FACT is named here
       because FACT is what the capture shows.

       NARROWED 20 Aug 2026, because the rule above was too wide and the project owner caught it: "the
       Construction Yard is not playing its Crane Moving animation when a building is being
       placed". It was not, and that was this line. FACT's clip has TWO segments -- the arm
       table gives it seg1 = 50, so frames 0..49 are the idle and 50..100 are the yard
       BUILDING something -- and returning -1 here killed both.

       The premise that justified the wide rule was also wrong, and it is worth writing down
       rather than quietly deleting. It said "a placed yard sits in BSTATE_ACTIVE with
       dostage cycling 1,2,3 forever". It does not. Measured on SCG01EC with objdump, a
       yard doing nothing reports doing=1 (BS_IDLE), and it goes to doing=2 (BS_ACTIVE) for
       exactly the span a placed building is under construction and returns to 1 when it
       finishes:

           idle                       doing=1 dostage=2
           NUKE placed, building      doing=2 dostage=5
           still building             doing=2 dostage=15
           NUKE finished              doing=1 dostage=3

       So BState separates the two cases cleanly, and the fan-plate detachment the project owner
       originally reported came from driving the IDLE segment, which is the one the console
       capture shows held at rest. The active segment is the crane swing he is asking for,
       and it only ever plays while something is actually going up. */
    if (o.kind == K_BUILDING && !strcmp(o.type, "FACT") && o.doing != BS_ACTIVE)
        return -1.0f;
    if (o.kind == K_BUILDING && m.animFrames > 1) {
        const float f = structure_anim_frame(o, m.animFrames);
        if (f >= 0.0f)
            return f;
    }
    /* A VEHICLE'S BAKED CLIP IS HELD AT FRAME 0, because nothing in the simulation drives
       it, and a clip with no driver is not an animation, it is a clock on screen.

       Two symptoms this removes: a parked APC whose top plate turned on the spot, and a
       harvester whose arms kept working while it stood still with nowhere to unload.
       Neither had anything to do with what the vehicle was doing. mesh_anim_t below takes
       no object at all; its clip time is engine_time() over the clip's ticks-per-frame,
       wrapped by the clip length, so any vehicle carrying a looping clip played it at a
       fixed rate from the moment the mission started, busy or idle.

       The cartridge's own vehicle arm is decoded (UnitClass::Draw3D, RAM 0x800140C0): it
       gates the clip behind four state tests, drives it from the unit's own stage counter,
       folds the result into a ping-pong, and writes frame 0 whenever the gate is closed.
       Holding frame 0 is the closed-gate half of that arm and it is what every vehicle
       below still gets.

       THE OPEN HALF IS NOW WRITTEN, AND IT BELONGS TO THE HARVESTER ALONE. The four gate
       tests are IsHarvesting, the facing not rotating, no NavCom and not driving --
       obj+0x78 & 0x80, obj[0x3D] == obj[0x3C], obj+0x6A == 0 and !(obj+0x78 & 0x200),
       which are one for one the four the 1995 engine tests before it picks a harvesting
       shape (unit.cpp:2126). The brain exports all four; see SimObject::harv.

       IsHarvesting is the condition that makes this a harvester feature rather than a
       vehicle one, and no name test is needed to say so: it is a DriveClass bit that only
       UnitClass::Mission_Harvest ever sets, and that mission returns immediately for a
       type whose IsToHarvest is false. THE OTHER THREE ARE NOT DECORATION. They are the
       whole reason the two reports the freeze fixed do not come back: a harvester that is
       rolling, turning or under orders fails one of them and is held at frame 0 like every
       other vehicle, and no APC can pass the first one at all.

       The counter is the unit's own StageClass, and the harvester is the reason it moves:
       UnitClass::Harvesting does Set_Stage(0); Set_Rate(2) on every lift of Tiberium
       (unit.cpp:2469-2470) and Set_Rate(0) the moment it stops (unit.cpp:2482-2483), while
       every other unit is left at rate 0 by Unlimbo. So the counter runs at one step per
       two engine ticks for exactly as long as the fangs are actually working, and restarts
       at zero on each lift.

       Frame 0 rather than "no clip at all", so the mesh keeps the clip's own rest pose and
       its per-frame node visibility instead of the unposed geometry.

       Nothing that IS driven is lost. Turret and rotor nodes are excluded from the baked
       clip by the baker, precisely because the renderer aims them from engine state, and
       they still move: the turret follows its own facing and the rotor its own spin, both
       passed to draw_mesh as separate arguments. The vehicle clips that survive baking at
       all are the APC/MHQ hull plate and the harvester's two arms. */
    if (o.kind == K_UNIT) {
        /* The cartridge's arm, arithmetic and all: f = (stage * 10) % 80, folded back down
           above 40 (RAM 0x800140C0). That ping-pong runs over 0..40, which is exactly the
           41-frame clip domain every vehicle slot carries, so the constants need no scaling
           of ours -- they land on real frames of the baked clip.
           DELIBERATELY NOT the 1995 arm, which is `_hstage[Fetch_Stage() % 6]` over
           {0,1,2,3,2,1} (unit.cpp:2126-2129): that indexes four SHP shapes, and mapping
           four keys onto a forty-one frame clip would need a scale factor nothing measured.
           The gate condition is shared between the two; only the frame arithmetic differs,
           and the console's is the one whose numbers are in this clip's own units.
           Clamped to the clip this pack actually holds rather than to a literal 40, so a
           re-bake with a shorter clip cannot index past its own last frame. */
        const int stage = o.dostage > 0 ? o.dostage : 0;
        if (o.harv && !o.rotating && !o.navset && !o.driving && m.animFrames > 1) {
            float f = fmodf((float)stage * 10.0f, 80.0f);
            if (f > 40.0f) f = 80.0f - f;
            if (f > (float)(m.animFrames - 1)) f = (float)(m.animFrames - 1);
            return f;
        }
        return 0.0f;
    }
    return mesh_anim_t(m);
}

/* THE CONSTRUCTION YARD'S FANS, third attempt and the first one drawn from the
   cartridge's own data. See tools/bakery/texbook.py for the decode and the two wrong
   answers before it. The book is three images over a period of 480 at a step of 160, so
   three frames; the mesh variants FACTT0..2 carry the 14 triangles of the node+0x10 list
   -- geometry our walker never read until today -- with the grille texture substituted.

   The variant is drawn AS WELL AS the building, exactly like the refinery's second
   command below, because on the console it IS a second draw of a second list.

   WHAT IS OURS: the clock. The cartridge steps this book off a counter whose wall-clock
   rate is not in the ROM, and the arm that feeds it reads a StageClass value which is
   flat on a finished building -- yet the project owner's own console capture shows the fans turning
   continuously, so a flat stage cannot be what drives them there. We run them off the
   brain's own 15 Hz frame, which turns them, keeps two --shot runs byte-identical, and is
   the same choice every other structure arm in this renderer already makes. The three
   POSES and their order are the cartridge's; the rate is ours and is registered as ours
   in known-gap notes. */
/* HOW MANY SLOTS this type's book b has, counted once by probing the pack. The baker emits
   one type code per TIME SLOT at a 160-unit tick, so the cartridge's own schedule is in the
   data: two of the six books are not uniformly spaced (the refinery's warning triangle is
   lit for 1600 units and dark for 14400) and a plain frame-modulo-count would be wrong for
   them. The renderer therefore needs one formula and no per-type table. */
int texbook_slots(const char* type, int book)
{
    static std::map<std::string, int> cache;
    char key[32];
    snprintf(key, sizeof key, "%s/%d", type, book);
    std::map<std::string, int>::iterator ci = cache.find(key);
    if (ci != cache.end())
        return ci->second;
    int n = 0;
    for (;; n++) {
        char code[24];
        snprintf(code, sizeof code, "%s%c%d", type, "TUVW"[book & 3], n);
        if (g_pack.type.find(code) == g_pack.type.end())
            break;
        if (n > 400) break;              /* a book this long is a corrupt pack, not a book */
    }
    cache[key] = n;
    return n;
}

bool g_texbookOn = true;
bool g_damageArt = true;

/* THE SILO'S BOOK IS NOT AN ANIMATION. It is a readout of how full the owning house's
   store is, and until v0.5.9 we played it as a 6.7-second idle loop, so a player could
   not tell a full silo from an empty one and the picture was wrong four fifths of the
   time by accident.

   The cartridge's own arm, RAM 0x8003E0D4: it reads the owning house's Tiberium at
   house+0xE0 and Capacity at house+0xEC and writes

       frame = clamp(tib * 5 / cap, 0, 4) * 10

   The pack carries one type code per 160-unit slot, so SILOT0..49 resolves to image
   slot/10 and the arm's own output IS the slot index: the five frames the arm can produce
   and the book's five image boundaries are the same five numbers.

   Returns -1 when there is no answer -- no house line yet, or a capacity of zero, which
   is a house with no silos at all. The caller then falls back to the clock, which is
   what every other book still uses. Guessing a level would be worse than the timer,
   because a guess looks authoritative. */
int texbook_state_slot(const SimObject& o, int book, int n)
{
    /* n IS A DIVISOR BELOW, and a pack can carry no book at all for this type. */
    if (n <= 0) return -1;

    if (book == 0 && strcmp(o.type, "SILO") == 0) {
        std::map<std::string, HouseStore>::const_iterator it = g_houseStore.find(o.house);
        if (it == g_houseStore.end()) return -1;
        const int tib = it->second.tiberium, cap = it->second.capacity;
        if (tib < 0 || cap <= 0) return -1;
        int level = (tib * 5) / cap;
        if (level < 0) level = 0;
        if (level > 4) level = 4;
        const int k = level * 10;
        return (k < n) ? k : -1;          /* a pack whose book is shorter than the arm */
    }

    /* THE OTHER THREE STAGE-DRIVEN ARMS, and they answer the silo's kind of question
       rather than the clock's: what the building is DOING, not what time it is. Without
       them a refinery's pips step with no harvester in sight, and the helipad and the
       repair bay do the same.

       All six books hang off the one 59-entry jump table at RAM 0x80003D18, indexed by
       StructType, and three more of its arms read straight off:

           HPAD, entry  9, RAM 0x8003E15C:  frame = stage * 10
           FIX,  entry 16, RAM 0x8003E180:  frame = stage * 10
           PROC, entry  7, RAM 0x8003DFD8:  five branches, transcribed below

       FROM THE ARM'S FRAME TO A SLOT, and the wrap is load-bearing rather than tidy. The
       applier at RAM 0x80080FAC truncates t to an integer and takes it MODULO the book's
       period before it walks the time table (divu then mfhi, RAM 0x8008103C..0x8008104C),
       and the baker emits one type code per 160-unit slot across that same period. With
       t = frame * 160 + 1 that reduces exactly to slot = frame % slots, and the +1 keeps
       every arm output strictly inside a slot, so the console's search and the baker's
       table cannot disagree at a boundary. Both wraps are reachable: the helipad's seventh
       active stage runs the frame to 60 against a 60-slot book, and the repair bay's sixth
       runs it to 50 against a 50-slot one.

       THE COUNTER IS THE ONE THESE ARMS WERE WRITTEN AGAINST, which is what makes this a
       readout and not a second clock. bdata.cpp gives the refinery IDLE {0,6}, FULL {6,6},
       ACTIVE {12,7}, AUX1 {19,5} and AUX2 {24,6} as {Start, Count}, and PROC's arm divides
       the stage at 6, 12, 19 and 24. Those are the same numbers. Its second branch,
       (stage % 2) * 10 over stages 6..11, is the FULL row the engine labels its flashing
       lights, and BuildingClass::Receive_Message enters that state on RADIO_DOCKING. The
       helipad and the repair bay carry rate 0 in BSTATE_IDLE (Start/Count/Rate of 0,0,0
       and 0,1,0), and StageClass::Graphic_Logic advances nothing at rate 0, so their stage
       sits at 0 and their books hold their first image whenever nothing is being serviced.
       That is the console's stillness reached through the console's own arithmetic instead
       of a special case written to imitate it.

       BOTH OF THE REFINERY'S BOOKS TAKE THE FIRST COMMAND'S FRAME, which is not what the
       older reading of this arm assumed. Book U hangs off a CHILD of slot 19's root node
       rather than off slot 20, and the node walker at RAM 0x8008F988 hands its own t down
       to every child unchanged: the recursive call at RAM 0x8008FBF0 passes the same
       0x3C($fp) it was given. One clock for the whole tree, so the refinery's SECOND model
       command never reaches either book. Book U's six images therefore step 1 to 5 across
       the five siphoning stages 19..23 and hold image 0 everywhere else, which is a strip
       that fills only while a harvester is actually offloading.

       WHAT IS OURS, and it is one thing: a stage that MOVES. The cartridge ships
       Anims[0..5] = {0, 1, 0} for all six states of all 64 structure types, so on hardware
       these arms only ever see stage 0 and each of these books holds one image for life.
       Driving them from a counter that does move is the same call this renderer already
       makes for the fans, and it is the only half of these arms the console never
       exercises.

       FACT is deliberately not here, so the clock note above now governs FACT alone plus
       any book whose arm declines to answer: the fan rate is already ours by an explicit
       decision, and the console capture shows those fans turning where the flat animation
       table says they should stand still. */
    const int stage = o.dostage;
    if (stage < 0) return -1;          /* not a building, or a brain without the export */

    if (book == 0 && (strcmp(o.type, "HPAD") == 0 || strcmp(o.type, "FIX") == 0))
        return ((stage % n) * 10) % n; /* folded first, so a wild stage cannot overflow */

    if (book < 2 && strcmp(o.type, "PROC") == 0) {
        int s = stage;
        /* The arm's own two outer tests. Above 60 the console emits no command at all,
           which a per-book answer cannot express and this engine cannot reach either: the
           refinery's five animation ranges stop at stage 29. Falling back to the clock
           there is the least wrong of the answers available. */
        if (s >= 60) return -1;
        if (s >= 30) s -= 30;
        int frame = 10;                                     /* idle, docking, undocking */
        if (s >= 6 && s < 12)        frame = (s % 2) * 10;  /* FULL: the lights flash */
        else if (s >= 19 && s < 24)  frame = (s - 17) * 10; /* AUX1: siphoning */
        return frame % n;
    }

    return -1;
}

int texbook_mesh_for(const SimObject& o, int book)
{
    if (!g_texbookOn) return -1;
    const int n = texbook_slots(o.type, book);
    if (n <= 0)
        return -1;
    char code[24];
    const int state = texbook_state_slot(o, book, n);
    const int k = (state >= 0) ? state : (g_engineFrame / 2) % n;
    snprintf(code, sizeof code, "%s%c%d", o.type, "TUVW"[book & 3], k);
    std::map<std::string, PackType>::iterator it = g_pack.type.find(code);
    if (it == g_pack.type.end())
        return -1;
    return it->second.mesh;
}

/* TWO KINDS OF BOOK, and both are drawn ON TOP of geometry the base mesh already carries.

   For PROC's first book, HPAD and FIX the node's gfx pointer IS the book's list, so those
   triangles are at the head of the baked mesh in the book's own order. Drawing the
   variant on top of them would z-fight, so the second draw is DEPTH-BIASED, the same
   instrument the bib decals use: same geometry, same place, pulled a hair toward the
   camera so it wins the depth test cleanly instead of fighting for it. Detected from the
   data rather than from a hardcoded list: the leading triangles of the base and the
   variant share positions.

   For FACT, PROC's second book and SILO the payload node's own gfx pointer is NULL, and
   the baker reaches their geometry twice: once through the node's +0x04 word, which is
   the node's rest matrix but parses as a display list that lands on the book's payload
   list (so the base mesh carries a copy at the node's pose, appended after the rest of
   the building), and once as the book variant, posed with the same node transform. The
   two copies are bit-identical, so the variant drawn second wins under GL_LEQUAL with no
   bias at all; this function returns false for them because the copy sits at the END of
   the base list, and that is the intended path. The silo's fill dome and the refinery's
   storage strip once missed that copy because the variant was baked unposed: the dome
   stood 10.93 units inside the building's own dome and never showed, the strip stood
   0.28 cells beside the one on the building and showed twice. The baker now refuses a
   variant that does not land on its base copy.

   The console substitutes the G_SETTIMG in place and draws the geometry once; drawing it
   twice is ours, and cannot be avoided without a per-triangle texture override in the
   pack format. */
bool texbook_overdraws(int baseMesh, int varMesh)
{
    if (baseMesh < 0 || varMesh < 0) return false;
    const PackMesh& bm = g_pack.mesh[baseMesh];
    const PackMesh& vm = g_pack.mesh[varMesh];
    if (vm.tris.empty()) return false;
    /* Any texture the variant uses that the BASE also uses on a triangle at the same
       position means the base already draws this geometry. One sample is enough: the two
       lists are the same triangles in the same order when they are the same list. */
    if (bm.tris.size() < vm.tris.size()) return false;
    for (size_t i = 0; i < vm.tris.size(); i++) {
        const PackVert& a = vm.tris[i].v[0];
        const PackVert& b = bm.tris[i].v[0];
        if (a.x != b.x || a.y != b.y || a.z != b.z) return false;
    }
    return true;
}

int dmg_mesh_for(const SimObject& o)
{
    if (!g_damageArt) return -1;
    std::map<std::string, int>& cache = g_dmgCache;
    std::map<std::string, int>::iterator c = cache.find(o.type);
    if (c != cache.end()) return c->second;
    char code[24];
    snprintf(code, sizeof code, "%sDMG", o.type);
    std::map<std::string, PackType>::iterator it = g_pack.type.find(code);
    const int mi = (it == g_pack.type.end()) ? -1 : it->second.mesh;
    if (mi < 0) {
        /* SILENT WHEN THE CARTRIDGE SIMPLY HAS NO ART FOR THIS BUILDING, and that is most
           of them: every civilian V01..V37, every wall, and the OBELISK all fall on the
           default arm of the ROM's own 123-entry jump table, so there is nothing to bake
           and nothing is wrong. The first version of this warned for all of them and told
           the reader to re-bake, which is a false cause AND a false remedy -- and it
           buried the one message that matters underneath dozens that do not.
           The real failure is a pack with NO damage codes at all, i.e. one baked before
           this feature existed. That is worth exactly one line. */
        static int packHas = -1;
        if (packHas < 0) {
            packHas = 0;
            for (std::map<std::string, PackType>::iterator q = g_pack.type.begin();
                 q != g_pack.type.end(); ++q) {
                const std::string& k = q->first;
                if (k.size() >= 4 && k.compare(k.size() - 3, 3, "DMG") == 0) { packHas = 1; break; }
            }
        }
        static bool warned = false;
        if (!packHas && !warned) {
            warned = true;
            fprintf(stderr, "damageart: this pack carries no <TYPE>DMG entries at all, so no "
                            "building will ever show damage. Re-bake with "
                            "tools/bakery/bake5.py.\n");
        }
    }
    cache[o.type] = mi;
    return mi;
}

const DmgEmitter DMG_EMIT[] = {
  /* Weapons Factory: two roof vents, a slow pale plume with a 31-tick life.          */
  { "WEAP", 0x8009AA64u, 3u, 0.00f,   54, 387,   28,  2.0f,  0.7f, 20.0f, 2.0f, 31,  4,  40, 200, 200, 200 },
  { "WEAP", 0x8009AA18u, 3u, 0.00f,  155, 362,   45,  2.0f,  0.7f, 20.0f, 2.0f, 31,  4,  40, 200, 200, 200 },
  /* Refinery: two short pale-yellow fountains, thrown up at 30 and pulled back at -5. */
  { "PROC", 0x8009A9CCu, 3u, 0.05f,  160,  50,  -30, 30.0f, -5.0f, 15.0f, 0.0f, 10, 32, 150, 255, 255, 100 },
  { "PROC", 0x8009A980u, 3u, 0.05f,  115,  50,  140, 25.9f, -5.0f, 15.0f, 0.0f, 10, 32, 150, 255, 255, 100 },
  /* Power Plant: THE COOLANT BUBBLES. No velocity at all, so the jitter is the whole
     motion, and a bubble swells from 13 to 32.5 world units across its 15 ticks.      */
  { "NUKE", 0x8009AAB0u, 1u, 0.10f,  -85, 134, -107,  0.0f,  0.0f, 13.0f, 1.3f, 15,  4,  40, 200, 200, 200 },
  /* Advanced Power Plant: the same bubble on two towers, the first one every tick.    */
  { "NUK2", 0x8009AB48u, 0u, 0.04f,  -85, 200,  -50,  0.0f,  0.0f, 13.0f, 1.3f, 15,  4,  40, 180, 180, 180 },
  { "NUK2", 0x8009AAFCu, 1u, 0.04f,  120, 200,  170,  0.0f,  0.0f, 13.0f, 1.3f, 15,  4,  40, 180, 180, 180 },
};

/* ---- THE DAMAGED ARM: record +0x08's chains -----------------------------------------
   Twenty-four nodes, one arm per building, in the order the ROM's damage table assigns
   its slots and the order the walker at RAM 0x800567C0 links them. Same struct, same
   spawn, same particle system: the ONLY thing that makes these the damaged arm is which
   chain head the half-health test picked, exactly as on the cartridge.

   READING THE FIRE MASK. +0x04 is tested against the SHARED frame counter, so it does not
   gate a chain -- it staggers the NODES WITHIN one. The Power Plant's two rows carry masks
   3 and 1: the black plume fires every fourth frame, the pale puff every second, both on
   frame 0 and neither on frames 1 and 3. A mask of 0 fires every frame. Only three values
   occur across the whole damaged family: 1, 3 and 31.

   THESE ARE THE ONLY DAMAGE SIGNAL SOME STRUCTURES HAVE, which is why a missing table here
   is not a missing flourish. Twenty-one damage records point at a display list; the
   Obelisk's points at nothing at all, so with its row absent a half-dead Obelisk is
   pixel-identical to a whole one and the structure that one-shots infantry tells the
   player nothing.                                                                       */
  /* ident      ram    msk    jit     dx     dy      dz         vy   ay     size      grow  lf ar   a   r   g   b   vx vz  ax    az */
const DmgEmitter DMG_SMOKE[] = {
  /* Temple of Nod: a black plume off the roof, and a pale puff down at the door. */
  { "TMPL", 0x8009AC78u, 3u,     0,    -35,   125,    220,      8.1f,0.5f,      31,     3.1f, 30, 8, 255,   0,   0,   0,   0,0,   0,-0.1f },
  { "TMPL", 0x8009AC2Cu, 1u,     0,    148,    12,     80,      6.8f,0.4f,      30,     0.1f, 25, 8, 190, 255, 255, 255,   0,0,   0,    0 },
  /* Advanced Comm Center: one plume. Its dish is frozen by the forced frame above. */
  { "EYE",  0x8009ACC4u, 3u,     0,    -80,   130,     20,      8.1f,0.5f,      31,     3.1f, 30, 8, 255,   0,   0,   0,   0,0,   0,-0.1f },
  /* Weapons Factory: the plume clears the roof at 280, well over the two coolant
     vents at 387 and 362 that the healthy chain uses. */
  { "WEAP", 0x8009AD5Cu, 3u,     0,    -80,   280,     20,      8.1f,0.5f,      31,     3.1f, 20, 8, 255,   0,   0,   0,   0,0,   0,-0.1f },
  { "WEAP", 0x8009AD10u, 1u,     0,    148,    12,     80,      6.8f,0.4f,      30,     0.1f, 25, 8, 190, 255, 255, 255,   0,0,   0,    0 },
  /* Guard Tower: the smallest plume in the table, 20 across where the rest are 31. */
  { "GTWR", 0x8009ADA8u, 3u,     0,    -35,   125,      0,      8.1f,0.3f,      20,     3.1f, 20, 8, 255,   0,   0,   0,   0,0,   0,-0.1f },
  /* Advanced Guard Tower: the same plume, thrown from the top of the taller mast. */
  { "ATWR", 0x8009ADF4u, 3u,     0,   4.8f,234.6f,  35.5f,      8.1f,0.5f,      31,     3.5f, 24, 8, 255,   0,   0,   0,   0,0,   0,-0.1f },
  /* Obelisk of Light: THE ONLY DAMAGE SIGNAL IT HAS. Its damage record carries an
     emitter and a display-list pointer of zero, so the pack holds no OBLIDMG mesh for a
     code to point at. Without this row a half-dead Obelisk looks exactly like a whole one. */
  { "OBLI", 0x8009AE40u, 3u,     0,    -60,   130,     20,      8.1f,0.5f,      31,     3.1f, 30, 8, 255,   0,   0,   0,   0,0,   0,-0.1f },
  /* Turret: low and close in at 44.9, because there is very little turret to clear. */
  { "GUN",  0x8009AE8Cu, 3u,     0,    -10, 44.9f,     36,         7,0.5f,      31,     3.1f, 20, 8, 255,   0,   0,   0,   0,0,   0,-0.1f },
  /* Construction Yard: the fastest-growing plume of the lot, 4.4 a tick. */
  { "FACT", 0x8009AED8u, 3u,     0,    165,   130,     20,      8.1f,0.5f,      25,     4.4f, 27, 8, 255,   0,   0,   0,   0,0,   0,-0.1f },
  /* Refinery: one plume thrown 2.1 SIDEWAYS -- the first node in either table whose
     velocity is not straight up -- and one node the cartridge itself neutered, at size 0
     and life 0. That second row allocates a particle which dies on the tick it is born
     and is dropped by the draw's zero-extent cull. Transcribed rather than quietly
     omitted, because the ROM says the node is on the chain. */
  { "PROC", 0x8009AF70u, 3u,     0,   -245,   120,    -15,         7,0.5f,      35,        4, 28, 8, 255,   0,   0,   0,2.1f,0,   0,    0 },
  { "PROC", 0x8009AF24u, 3u,     0,    -80,   130,     20,      8.1f,0.5f,       0,     3.1f,  0, 8, 255,   0,   0,   0,   0,0,   0,-0.1f },
  /* Tiberium Silo: NOT SMOKE. Bright green at full alpha, no vertical motion at all,
     pushed sideways at 1.3 and still accelerating along the ground at 0.8. A silo under
     half health is spilling its contents, and this is the only row in either table with
     a non-zero x acceleration. */
  { "SILO", 0x8009AFBCu, 1u,     0,    115,    30,     -5,         0,   0,      20,        0, 17, 8, 255,   0, 255,   0,1.3f,0,0.8f,0.18f },
  /* Helipad. */
  { "HPAD", 0x8009B008u, 3u,     0,    -80,   130,     20,      8.1f,0.5f,      31,     3.1f, 30, 8, 255,   0,   0,   0,   0,0,   0,-0.1f },
  /* Communications Center: the Advanced Comm Center's plume, off its own record. */
  { "HQ",   0x8009B054u, 3u,     0,    -80,   130,     20,      8.1f,0.5f,      31,     3.1f, 25, 8, 255,   0,   0,   0,   0,0,   0,-0.1f },
  /* SAM Site: the launcher is short, so the plume starts only 24.9 up. */
  { "SAM",  0x8009B0A0u, 3u,0.001f,  7.68f,24.93f, 24.55f,      8.1f,0.5f,      31,     3.1f, 30, 8, 255,   0,   0,   0,   0,0,   0,-0.1f },
  /* Airstrip: the biggest, thrown from one corner of the strip and climbing at 0.8. */
  { "AFLD", 0x8009B0ECu, 3u,0.001f,-185.6f,155.6f,-117.5f,      8.1f,0.8f,      35,        5, 25, 8, 255,   0,   0,   0,   0,0,   0,-0.1f },
  /* Power Plant: the plume that REPLACES the coolant bubbles the moment the plant drops
     under half health, plus a pale puff at ground level beside it. */
  { "NUKE", 0x8009B184u, 3u,     0,    -80,   130,     20,      8.1f,0.5f,      31,     3.1f, 27, 8, 255,   0,   0,   0,   0,0,   0,-0.1f },
  { "NUKE", 0x8009B138u, 1u,     0,    148,    12,     80,      6.8f,0.4f,      30,     0.1f, 25, 8, 190, 255, 255, 255,   0,0,   0,    0 },
  /* Advanced Power Plant: the same pair, the puff moved to the far tower. */
  { "NUK2", 0x8009B21Cu, 3u,     0,    -80,   130,     20,      8.1f,0.5f,      31,     3.1f, 27, 8, 255,   0,   0,   0,   0,0,   0,-0.1f },
  { "NUK2", 0x8009B1D0u, 1u,     0,      3,     7,    190,      6.8f,0.4f,      30,     0.1f, 25, 8, 190, 255, 255, 255,   0,0,   0,    0 },
  /* Barracks: twice everyone else's plume. 79 across, thrown at 15.8, growing 7.4. */
  { "PYLE", 0x8009B268u, 3u,     0,    -35,   130,    -65,15.774003f,0.5f,79.1462f,7.439495f, 23, 8, 255,   0,   0,   0,   0,0,   0,-0.1f },
  /* Hand of Nod. */
  { "HAND", 0x8009B2B4u, 3u,     0,  52.3f,   130,212.55f,      8.1f,0.5f,      31,     3.1f, 32, 8, 255,   0,   0,   0,   0,0,   0,-0.1f },
  /* Repair Facility: the one node thrown from BELOW the ground plane, 30 down, so it
     rises out of the pit instead of off a roof. */
  { "FIX",  0x8009B300u, 1u,0.001f,    -15,   -30,     25,      2.2f,0.8f,      30,        4, 30, 8, 170,   0,   0,   0,   0,0,   0,    0 },
};

bool g_dmgEmit = true;
long g_dmgEmitSpawned = 0;
int  g_dmgEmitFrame = -1;
bool g_dmgSmoke = true;
long g_dmgSmokeSpawned = 0;

/* Why this building's HEALTHY chain is silent, or NULL when it is firing. The three
   suppressions after `damaged` are the DMGART line's own, so the overlay and the chain
   cannot come to disagree about what a dying or half-built structure does; `damaged`
   itself is the cartridge's switch and means the DAMAGED chain has taken over. */
const char* dmg_emit_off(const SimObject& o)
{
    if (o.str <= 0)               return "dead";
    if (cart_is_damaged(o))       return "damaged";
    if (building_constructing(o)) return "construct";
    /* still going up part by part after the engine's build-up ended (ebld_place.h) */
    if (eplc_holds(o))            return "construct";
    /* a remastered building under Enhanced has emitters of its own (ebld_mod.h), placed
       for its own model; the cartridge's rows were placed for the cartridge's. One with
       none of its own for this arm keeps the cartridge's. */
    if (ebld_arm_stands_down(o, 0)) return "ebld";
    if (shatter_owns(o))          return "shatter";
    return 0;
}

/* Why this building's DAMAGED chain is silent, or NULL when it is firing. The exact mirror
   of the answer above: the same three suppressions in the same order, with the middle test
   inverted, because the branch at RAM 0x8004C7E4 takes record +0x00 or record +0x08 and
   never both. Written out as its own question rather than folded into one function with a
   flag, so each arm's `why` string says something true about that arm on its own -- an arm
   reporting the OTHER arm's reason for being quiet is exactly the confusion the dump
   exists to prevent. */
const char* dmg_smoke_off(const SimObject& o)
{
    if (o.str <= 0)               return "dead";
    if (!cart_is_damaged(o))      return "healthy";
    if (building_constructing(o)) return "construct";
    if (ebld_arm_stands_down(o, 1)) return "ebld";
    if (shatter_owns(o))          return "shatter";
    return 0;
}

/* ONE NODE OF ONE CHAIN, FIRED, for one building on one frame. BOTH ARMS LAND HERE, so the
   Power Plant's coolant bubble and the plume that replaces it are the same particle built
   by the same code and the two can never drift apart: what differs between them is which
   table the row came from and nothing else. `key` separates the arms inside the stateless
   hash, so a healthy node and a damaged node sharing a table index can never be handed the
   same jitter draw. Nothing is written back anywhere -- which particle exists stays a pure
   function of the building, the row and the engine tick. */
void dmg_emit_fire(const SimObject& o, const DmgEmitter& s,
                          unsigned key, int node, int frame)
{
    const unsigned h = efx_hash(key, (unsigned)o.id, (unsigned)node, (unsigned)frame);
    const float j0 = ((float)(int)( h        & 0xFFu) - 127.0f) * s.jitter;
    const float j1 = ((float)(int)((h >>  8) & 0xFFu) - 127.0f) * s.jitter;
    const float j2 = ((float)(int)((h >> 16) & 0xFFu) - 127.0f) * s.jitter;
    EfxPart p;
    /* The building's own drawn position, which is the three numbers the damage overlay's
       draw_mesh is given below. A building mesh is never rotated (draw_facing returns -1
       for anything that is not a unit or an aircraft), so the offsets add straight onto
       the world axes with no basis change. */
    p.x = o.wx + s.dx * EFX_U;
    p.y = efx_ground(o.wx, o.wz) + s.dy * EFX_U;
    p.z = o.wz + s.dz * EFX_U;
    p.sx = p.x; p.sy = p.y; p.sz = p.z;
    /* THE TEMPLATE'S OWN VELOCITY UNDER THE JITTER, on all three components. The seven
       healthy rows have nothing but vy, which is why this used to read as three different
       expressions; the Refinery's damage plume is thrown 2.1 sideways and the Tiberium
       Silo's leak has no vertical component at all. */
    p.vx = (s.vx + j0) * EFX_U;
    p.vy = (s.vy + j1) * EFX_U;
    p.vz = (s.vz + j2) * EFX_U;
    p.ax = s.ax * EFX_U;
    p.ay = s.ay * EFX_U;
    p.az = s.az * EFX_U;
    /* size is the HALF-EXTENT, the same reading efx_emit takes of a recipe source's +0x28,
       and +0x2C grows it every tick in the same units. */
    p.hw   = s.size * EFX_U;
    p.grow = s.grow * EFX_U;
    p.life = (short)s.life;
    p.age  = 0;
    p.sys  = 0;                      /* Intensity / GLOW, RAM 0x8004C830 */
    p.arate = s.arate;
    p.a = s.a; p.r = s.r; p.g = s.g; p.b = s.b;
    p.seed = h;
    /* The chunk-only fields, zeroed for the reason efx_emit zeroes them: a sprite never
       reads them, and uninitialised bytes here reach efx_chunk_model. */
    p.mesh = p.family = p.house = 0;
    p.scale = 0.0f;
    p.sheet = 0;                     /* its system's sheet, the remastered one under Enhanced */
    p.flat = 0;
    efx_push(p);
}

void dmg_emit_step(int frame)
{
    if (frame < g_dmgEmitFrame)              /* the clock went back: a new mission */
        g_dmgEmitSpawned = g_dmgSmokeSpawned = 0;
    if (frame == g_dmgEmitFrame)
        return;
    g_dmgEmitFrame = frame;
    /* No pool clock means nothing would ever integrate these, and efx_draw is still on
       the legacy one-billboard-per-anim path that knows nothing about them. */
    if (!g_dmgEmit || !g_efxPoolLive)
        return;
    /* RED ALERT'S STRUCTURES ARE NOT THESE. The rows are keyed by Tiberian Dawn's idents
       and placed for its models, and the names Red Alert shares (FACT, WEAP, PROC, SILO,
       SAM...) are other buildings there: a damaged one takes the cartridge's plume from
       its own model's roof instead (ra3d_effects_mod.h). */
    if (g_raModule) {
        ra3d_damage_smoke(frame);
        return;
    }
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_BUILDING || o.limbo)
            continue;
        /* THE TWO ARMS, and at most one of them can be live for a given building on a
           given tick: dmg_emit_off answers "damaged" in precisely the states where
           dmg_smoke_off answers nothing, and the other way round. That is the cartridge's
           own exclusive branch, which is why the coolant STOPS the moment a Power Plant
           falls under half health instead of running on beneath the smoke.
           The mask is tested inside each loop and not around it, because it belongs to
           the NODE: two rows on one chain carrying masks 3 and 1 fire on different
           frames, and hoisting the test would make a chain fire all-or-nothing. */
        if (!dmg_emit_off(o))
            for (int e = 0; e < DMG_EMIT_N; e++) {
                if (strcmp(DMG_EMIT[e].ident, o.type))
                    continue;
                if ((unsigned)frame & DMG_EMIT[e].mask)
                    continue;                /* RAM 0x800567F4: the mask has to clear */
                dmg_emit_fire(o, DMG_EMIT[e], 0x444D4745u, e, frame);
                g_dmgEmitSpawned++;
            }
        if (g_dmgSmoke && !dmg_smoke_off(o))
            for (int e = 0; e < DMG_SMOKE_N; e++) {
                if (strcmp(DMG_SMOKE[e].ident, o.type))
                    continue;
                if ((unsigned)frame & DMG_SMOKE[e].mask)
                    continue;
                dmg_emit_fire(o, DMG_SMOKE[e], 0x444D4744u, e, frame);
                g_dmgSmokeSpawned++;
            }
    }
}

bool evhc_screen_poly(const SimObject& o,int fbw,int fbh,bool coarse,ScreenPoly* out) {
    const int mode=evhc_pick_frame_mode();
    if(!mode)return evhc_screen_poly_path<false>(o,fbw,fbh,coarse,out);
    if(mode==1)return evhc_screen_poly_path<true>(o,fbw,fbh,coarse,out);
    ScreenPoly original={},fast={};
    const bool old=evhc_screen_poly_path<false>(o,fbw,fbh,coarse,&original);
    const bool now=evhc_screen_poly_path<true>(o,fbw,fbh,coarse,&fast);
    ++g_evhcPickFrameChecks;
    if(old!=now||(old&&!evhc_pick_poly_equal(original,fast))) {
        ++g_evhcPickFrameBad;
        if(g_evhcPickFrameBad<8)fprintf(stderr,"EVHCPICKFRAME|mismatch|type=%s|id=%d|coarse=%d\n",o.type,o.id,coarse?1:0);
    }
    if(old)*out=original;return old;
}

bool ra_airfield_deck(const SimObject& pad, float x, float z, float* deck)
{
    if (!ebld_rule_now() || pad.str <= 0 || construction_frac(pad) < 1.0f) return false;
    const int m = ebld_model_of(pad.type);
    if (m < 0 || m >= (int)g_ebld.size()) return false;
    const EbldBld* E = ebld_find(pad);
    if (E && E->stage == EB_WRECKED) return false;
    const EbldSet& S = g_ebld[m].set[EBS_INTACT];
    /* the point in the model's own frame: draw_mesh's yaw undone */
    float rs, rc;
    facing_rot(draw_facing(pad), &rs, &rc);
    const float dx = (x - pad.wx) / MODEL_SCALE, dz = (z - pad.wz) / MODEL_SCALE;
    const float lx = dx * rc - dz * rs, lz = dx * rs + dz * rc;
    const float cap = RA_AFLD_DECK_MAX / MODEL_SCALE;
    bool hit = false;
    float best = 0.0f;
    for (size_t t = 0; t < S.tri.size(); t++) {
        const EbldTri& T = S.tri[t];
        if (T.mode == MODE_SHADOW || T.mode == MODE_XLU) continue;
        const float e1[3] = { T.v[1].x - T.v[0].x, T.v[1].y - T.v[0].y, T.v[1].z - T.v[0].z };
        const float e2[3] = { T.v[2].x - T.v[0].x, T.v[2].y - T.v[0].y, T.v[2].z - T.v[0].z };
        const float n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
                             e1[0] * e2[1] - e1[1] * e2[0] };
        const float L = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (L < 1e-6f || fabsf(n[1]) < 0.9f * L) continue;      /* not a level face */
        float sg[3];
        for (int q = 0; q < 3; q++) {
            const int r = (q + 1) % 3;
            sg[q] = (T.v[r].x - T.v[q].x) * (lz - T.v[q].z) - (T.v[r].z - T.v[q].z) * (lx - T.v[q].x);
        }
        const bool in = (sg[0] >= 0 && sg[1] >= 0 && sg[2] >= 0) || (sg[0] <= 0 && sg[1] <= 0 && sg[2] <= 0);
        if (!in) continue;
        const float y = T.v[0].y - (n[0] * (lx - T.v[0].x) + n[2] * (lz - T.v[0].z)) / n[1];
        if (y > cap || (hit && y <= best)) continue;
        best = y;
        hit = true;
    }
    if (!hit || best <= 0.0f) return false;
    *deck = best * MODEL_SCALE;
    return true;
}

/* Database previews resolve actual installed Enhanced assets, never cartridge proxies.
   Residency uses the battlefield importers; walls use a single isolated cell. */
int codex_enhanced_mesh(const char* code){
    if(!g_fx.enabled)return -1;
    int wk=ebld_wall_kind(code),b=-1;
    if(wk>=0){ebld_ensure(code);ebld_wall_models();int owner=g_ebldWallModel[wk];
        if(owner>=0)b=g_ebld[owner].wallStaged?g_ebld[owner].wallSub[0]:owner;
    }else b=ebld_model_of(code);
    if(b>=0&&ebld_resident(g_ebld[b],false))return g_ebld[b].mesh[EBM_INTACT];
    int v=evhc_model_of(code);
    if(v>=0&&evhc_resident(g_evhc[v],false))return g_evhc[v].m.mesh[EBM_INTACT];
    return -1;
}

void codex_enhanced_draw_m3(int mi,float x,float y,float z,int house){
    M3Model &m=g_m3[mi];M3Draw d={};d.cx=x;d.cz=z;d.ground=y;
    d.offworld=1;   /* no battlefield under the database's model: no ground bounce */
    d.tintR=d.tintG=d.tintB=d.alpha=1;d.side=house==0?1:0;
    SimObject o={};snprintf(o.type,sizeof o.type,"%s",m.type.c_str());
    snprintf(o.house,sizeof o.house,"%s",house==0?"BadGuy":"GoodGuy");
    o.kind=m.bone.empty()?K_UNIT:K_INFANTRY;
    o.remap=g_raModule?(house==0?2:1):-1;
    if(!m.bone.empty()){
        int clip=m3_clip(m,"idle");if(clip>=0)m3_pose(m,clip,float(SDL_GetTicks())*.001f*m.clip[clip].fps);
        float team[3],cloth[3];soldier_colours(o,team,cloth,&d.camt,&d.ckey,m.enh);
        d.normalizeCloth=g_raModule&&ra_infantry_source_cloth(o.remap,o.type,m.enh,ra_infantry_campaign_palette());
        d.pr=team[0];d.pg=team[1];d.pb=team[2];d.cr=cloth[0];d.cg=cloth[1];d.cb=cloth[2];d.soldier=1;
    }else house_colour(o,&d.pr,&d.pg,&d.pb);
    m.drawLod=-1;m3_draw(mi,d);
}

void draw_object_model3d(int m3, const SimObject& o)
{
    M3Draw d;
    memset(&d, 0, sizeof d);
    d.cx = o.wx;
    d.cz = o.wz;
    d.ground = terrain_y(o.wx, o.wz);
    d.ylift  = alt_lift(o);
    /* A RACER'S LIFT RIDES ITS LEAN. The pack path lifts along the leaned up axis and this
       matrix lifts straight up, which only agree while the lean is small; a racer can be
       upside down, so its lift comes as the world vector the pack path produces. */
    {
        float lx, ly, lz;
        if (g_rlyDraw && rly_lift_world(o, &lx, &ly, &lz)) { d.cx += lx; d.ylift = ly; d.cz += lz; }
    }
    d.vehicle = o.kind == K_UNIT || o.kind == K_AIRCRAFT || o.kind == K_VESSEL;
    d.structure = o.kind == K_BUILDING;
    float rs, rc;
    facing_rot(draw_heading(o), &rs, &rc);
    d.yaw = atan2f(rs, rc) * 180.0f / (float)M_PI;
    mesh_wobble(wobble_of(o), o.wx, o.wz, &d.wobX, &d.wobZ);
    d.turyaw = draw_turret_heading(o);
    d.treadV = tread_phase_of(o.id);
    /* ONE SHROUD SAMPLE FOR THE WHOLE HULL, at its anchor, where the pack path takes
       one per vertex. The per-vertex reading exists so a TREE whose canopy straddles
       the shroud edge reads half dark; a vehicle is one cell across and cannot
       straddle anything, so the gradient would cost a lookup per vertex to produce a
       value that does not vary. */
    d.shroud = (g_objShroud && !g_meshNoShroud) ? shroud_env_at(o.wx, o.wz) : 0.0f;
    house_colour(o, &d.pr, &d.pg, &d.pb);
    d.tintR = (float)g_meshTintR / 255.0f;
    d.tintG = (float)g_meshTintG / 255.0f;
    d.tintB = (float)g_meshTintB / 255.0f;
    d.alpha = (float)g_meshAlphaScale / 255.0f;
    d.flash = (g_flashOn && o.blush != 0) ? 1 : 0;
    m3_draw(m3, d);
    uvfx_sock_vehicle(o, g_m3[m3], d);             /* where its barrels are now */
}

/* Feed Enhanced units without a cartridge counterpart to the usual world passes. */
int world_mesh_for(const SimObject& o)
{
    const int cartridge = mesh_for(o);
    if (cartridge >= 0 || g_raModule
        || (strcmp(o.type, "MLRS") && !(g_sb.GunPlayers && gun_ra_name(o.type)))) return cartridge;
    int enhanced = evhc_for(o);
    /* THE SSM LAUNCHER HAS NO CARTRIDGE MODEL, so outside Enhanced it was a house-coloured
       box. Its remastered model stands in under N64 too, whole and still, through the
       cartridge draw: a launcher that looks like one beats a crate. DOS Classic keeps
       its sprite. */
    if (enhanced < 0 && !g_fx.dos_classic && evhc_kind(o.kind) && object_model3d(o) < 0)
        enhanced = evhc_model_of(o.type);
    if (enhanced < 0 || !evhc_resident(g_evhc[enhanced], false)) return -1;
    return g_evhc[enhanced].m.mesh[EBM_INTACT];
}

void draw_object_mesh(int mi, const SimObject& o, int pass)
{
    /* ONCE THE SHATTER OWNS A DYING BUILDING, IT OWNS EVERY TRIANGLE OF IT. The pool draws
       the pieces that have launched AND the ones still standing, so there is exactly one
       owner of the geometry and the shed can no longer disagree with it -- see the long
       note in shatter_mod.h's draw for the ghost-and-hole bug this replaced.
       MODE_SHADOW is deliberately still the object's: the ground shadow is a plate under
       the footprint rather than a piece of the building, the pool excludes it from the
       piece list, and letting it keep drawing under the shed's own shrinking prefix means
       it fades with the collapse instead of popping off on the death tick. */
    g_n64fixLast = false;
    if (pass != MODE_SHADOW && shatter_owns(o))
        return;
    /* a cloaking vehicle under the light pass, on its share of the pixels (CloakScreen) */
    const CloakScreen cloakScreen(o, pass);
    const GunAbilityLook abilityLook(o);
    /* THE DOCKED HARVESTER, REMASTERED (evhc_mod.h), for a refinery whose dock rig is
       playing: drawn here, ahead of the refinery's own model and whichever system draws
       that, because the remastered refinery answers the whole object and the rig below
       would never be reached. The rig's own harvester then stands down. */
    const bool evhcDocked = evhc_dock_draw(o, pass);
    /* THE REMASTERED BUILDING (ebld_mod.h), Enhanced only, and ahead of the authored and
       fixed cartridge models. It answers every pass of the object: whole while it is
       intact, and nothing here once it is in pieces, which ebld_draw draws from the same
       sites as the shatter because they outlive the object. Going up, being sold, and
       Classic all fall through to the cartridge path unchanged, and so do the damage
       overlay and the fixed model, which it never reaches for this building. */
    /* GOING UP PART BY PART, OR BEING SOLD (ebld_place.h), ahead of the remastered
       building's own draw, which hands a building going up to the cartridge's reveal. */
    if (eplc_draw_object(mi, o, pass))
        return;
    /* a remastered terrain object off the picture is not submitted (ebld_terr.h) */
    if (eterr_object_off(o))
        return;
    if (ebld_draw_object(mi, o, pass))
        return;
    /* THE AUTHORED MODEL, WHERE ONE IS INSTALLED, and it answers the whole object
       rather than one pass of it: every triangle in a .c3m is opaque, so it is drawn
       once on the solid pass and the cutout and translucent passes have nothing left
       to do. MODE_SHADOW is not one of them either -- a vehicle's ground shadow is the
       cartridge's own quad and is drawn elsewhere, which is why a pack vehicle mesh
       carries no shadow triangles at all. */
    {
        const int m3 = object_model3d(o);
        if (m3 >= 0) {
            if (pass == MODE_OPAQUE)
                draw_object_model3d(m3, o);
            return;
        }
    }
    /* THE REMASTERED VEHICLE OR AIRCRAFT (evhc_mod.h), Enhanced only, after the authored
       model and ahead of the cartridge's. It answers every pass of the object, its moving
       parts and its door included, so the cartridge's transport door below stands down
       with the hull. */
    if (evhc_draw_object(o, pass))
        return;
    /* Bracketed the way g_fanTex is: set for this object's draw, cleared after, never
       left on for whatever the next call happens to be.

       THE BRACKET IS THE WHOLE FUNCTION, NOT THE FIRST DRAW (moved 20 Aug 2026). The
       clear used to sit immediately after the base mesh below, which killed the blush
       outright on every building whose texture book OVERDRAWS its own base geometry: as
       the texbook_overdraws() note above explains, that book's second draw is the SAME
       triangles pulled toward the camera with glPolygonOffset(-1,-1), so it wins the
       depth test and repaints every whitened face with its texture back on, one line
       after the flash was drawn. Three books overdraw -- PROC's book T (109 of 111 base
       triangles), HPAD (28 of 28) and FIX (74 of 74) -- so the Refinery, the Helipad and
       the Repair Bay could not blush at all. Measured on the Helipad (SCG41EA id=23 at
       cell 54,58, force-fired; the engine arms its blush on ticks 3/5/7): with the book
       on, ZERO pixels of its silhouette differed from a --noflash run of the same script;
       with --notexbook, 6802/6808/6816. One object, one draw, one remap table is what the
       cartridge does too -- its Remap_Table selector at RAM 0x80055D08 is chosen per
       object, and the texture book is a second command from the same draw arm. */
    g_meshFlash = g_flashOn && o.blush != 0;
    /* Bracketed the way g_fanTex is: set for this object's draw and cleared with it at
       the end, never left on for whatever happens to be drawn next. */
    g_treadNow = tread_phase_of(o.id);
    /* Spin the Construction Yard's cooling fans (see g_fanTex). Finished FACTs only; a
       half-built one is still assembling and has no fans yet -- and "half-built" is the
       BState, not construction_frac >= 1, which goes true halfway through (see
       building_constructing). */
    if (o.kind == K_BUILDING && !strcmp(o.type, "FACT") && !building_constructing(o)) {
        g_fanTex = fan_tex_for(mi);
        g_fanAngle = (float)g_engineFrame * 0.5f;   /* rate is ours; see g_fanTex note */
    }
    /* THE OBJECT'S HEIGHT, RESOLVED ONCE FOR EVERY COMMAND IT EMITS. Zero for every
       ground unit and every landed aircraft, so this is only ever visible on something
       actually in the air -- and that is exactly why it went unnoticed on the door
       below for as long as it did. Read the note on the transport door for what a
       second call to alt_lift, or a literal 0, costs. */
    const float lift = alt_lift(o);
    /* THE BASE MODEL ONLY may be the fixed cartridge building (n64fix_mod.h), and only
       in Enhanced; every other command below keeps `mi`. The clip time is still asked
       of the cartridge mesh, whose clips the fixed one carries unchanged. */
    const int baseMi = n64fix_mesh_for(mi, o);
    g_n64fixLast = (baseMi != mi);
    /* the S.S.M. Launcher standing in under N64 without the rounds it has fired */
    size_t still[4][2];
    int stills = 0;
    if (o.kind == K_UNIT && !strcmp(o.type, "MLRS") && evhc_ssml_stands_in()) {
        const int m = evhc_model_of(o.type);
        if (m >= 0 && evhc_meshes_ok(g_evhc[m]) && g_evhc[m].m.mesh[EBM_INTACT] == baseMi)
            stills = evhc_ssml_still_parts(g_evhc[m], o.ammo, still, 4);
    }
    for (int part = 0; part < (stills ? stills : 1); part++)
        draw_mesh(baseMi, o.wx, o.wz, draw_heading(o), pass,
                  draw_turret_heading(o), rotor_spin(o), mesh_house(o),
                  construction_frac(o), lift, false, wobble_of(o),
                  object_anim_t(mi, o), NULL, stills ? still[part][0] : 0,
                  stills ? still[part][1] : 0);
    g_fanTex = -1;
    g_treadNow = 0.0f;
    /* The texture-book list, on top of the building it belongs to. A building still going
       up gets none: the books are emitted from the same per-StructType jump table the
       BState branch skips (RAM 0x8003DBF4), and the predicate that used to stand here,
       construction_frac >= 1, let them start halfway through a buildup. NOT independently
       confirmed against the console's reveal path (RAM 0x80080FAC) -- registered in
       known-gap notes as an open ROM question rather than claimed as faithful. */
    if (o.kind == K_BUILDING && !building_constructing(o)) {
        for (int book = 0; book < 2; book++) {
            int tb = texbook_mesh_for(o, book);
            if (tb < 0) continue;
            bool over = texbook_overdraws(mi, tb);
            /* OVER A FIXED BASE the slot is the fixed model's own triangles retextured
               (n64fix_mod.h), posed with the base's clip time so an animated part and its
               book cannot part company, and the same triangles need no depth bias. */
            float bookT = -1.0f, bookRotor = 0.0f;
            int bookTurret = 0;
            if (baseMi != mi) {
                tb = n64fix_book_for(tb);
                if (tb < 0) continue;
                over = false;
                bookT = object_anim_t(mi, o);
                bookTurret = turret_delta(o);
                bookRotor = rotor_spin(o);
            }
            if (over) { glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-1.0f, -1.0f); }
            draw_mesh(tb, o.wx, o.wz, draw_heading(o), pass,
                      bookTurret, bookRotor, mesh_house(o), 1.0f, 0.0f, false,
                      wobble_of(o), bookT);
            if (over) glDisable(GL_POLYGON_OFFSET_FILL);
        }
    }
    /* The transports' second command, the same shape as the refinery's below: the APC's
       arm and the Chinook's each emit a DOOR model as well as the hull, at the hull's own
       position, yaw AND HEIGHT.

       THE HEIGHT WAS MISSING, and it is the whole reason `lift` is a variable now
      . This call passed a literal 0 for ylift while the hull above took
       alt_lift(o), and transport_door_for admits a Chinook, which is an AIRCRAFT: a TRAN
       in flight drew its loading ramp welded to the terrain underneath it while the hull
       flew a full 0.9375 of a cell higher. Measured on SCB61EA's reinforcement Chinook
       (id 0, cell 49,60, alt 24) at tick 20: the ramp sat on the water, 367 pixels of
       khaki that the --nodoors A/B removed and the hull did not move by. An APC never
       showed it because alt_lift is zero for every ground vehicle.

       The other three secondary commands in this function -- the texture books, the
       refinery rig and the damage overlay -- keep their literal 0.0f, and correctly:
       every one of them is gated on o.kind == K_BUILDING, where alt_lift is zero by
       construction. The hull and the door are the two that a K_AIRCRAFT reaches.

       NOT the vehicle shadow, which is a different pass entirely (see "VEHICLE AND
       AIRCRAFT SHADOWS") and must go on taking the bare terrain height: a flying
       Chinook's shadow belongs on the ground it is flying over. */
    {
        const int door = transport_door_for(o);
        if (door >= 0 && g_doorsDraw)
            draw_mesh(door, o.wx, o.wz, draw_heading(o), pass,
                      0, 0.0f, mesh_house(o), 1.0f, lift, false, wobble_of(o));
    }
    /* The refinery's second command rides here rather than at the three call sites, for
       the same reason those three became one: a fourth pass cannot forget it. It is drawn
       AS WELL AS the building, not instead of it, which is what makes it different from
       the MCV rig -- the cartridge issues both commands from the same arm. A half-built
       refinery is still assembling and gets neither; procrig_for makes the same test
       itself, so this guard and the `anims` dump cannot disagree about what is drawn. */
    if (!building_constructing(o)) {
        float rigT = -1.0f;
        const int rig = procrig_for(o, &rigT);
        if (rig >= 0 && !evhcDocked)
            draw_mesh(rig, o.wx, o.wz, draw_heading(o), pass,
                      0, 0.0f, mesh_house(o), 1.0f, 0.0f, false, WOBBLE_NONE, rigT);
    }
    /* THE DAMAGE OVERLAY, and it is ADDITIVE rather than a replacement: the cartridge
       writes a raw 0xDE000000 display-list push of record+0x04 AFTER the model render
       call at RAM 0x8004C7C8, and no control path skips that render. So a damaged
       building is the intact building PLUS this, which is why it can be one extra
       draw_mesh here rather than a second model set in the pack.
       ONE INSERTION COVERS ALL FIVE PASSES plus the Tier 2 sun-shadow pass, which is the
       same reason the refinery rig was moved inside this bracket: a per-pass call site is
       a pass waiting to be forgotten. The overlay's triangles are 242 cutout and 103
       opaque with no shadow and no translucent, so the other passes cost one early-out.
       The construction guard mirrors the texture books': overlay geometry belongs to the
       finished shell and would float over a half-built one. */
    if (o.kind == K_BUILDING && o.str > 0 && !building_constructing(o) && cart_is_damaged(o)) {
        /* str > 0 BECAUSE A DESTROYED BUILDING IS NOT A DAMAGED ONE. Without it the
           overlay keeps drawing at full size over a shell the death shed has already
           stripped, leaving a flat slab of damage art hanging in the air where the
           building was -- measured at 2803 changed pixels on a str=0 building under
           --noshatter, which is the path where the shed runs alone. hb_ratio256 returns 0
           for str <= 0, so cart_is_damaged says "damaged" for a corpse and cannot make
           this distinction on its own. */
        const int dmi = dmg_mesh_for(o);
        if (dmi >= 0)
            draw_mesh(dmi, o.wx, o.wz, draw_heading(o), pass,
                      0, 0.0f, mesh_house(o), 1.0f, 0.0f, false, WOBBLE_NONE);
    }
    /* The other end of the bracket. Every command this object emits -- base mesh, texture
       books, transport door, refinery rig, damage overlay -- has now been drawn under the
       same remap selector, so the flash covers the whole object rather than whatever
       happened to be drawn first. Nothing may be added after this line that belongs to
       the object. */
    g_meshFlash = false;
}

/* The deploy rig is its own model on its own clip: no turret, no rotor, no wobble, and
   the clip time comes from the caller (mcvrig_for) rather than from the engine tick. */
void draw_object_rig(int rig, const SimObject& o, int pass, float rigT)
{
    g_meshFlash = g_flashOn && o.blush != 0;   /* a deploying MCV blushes like anything else */
    /* THE REMASTERED MCV UNFOLDS IN THE RIG (evhc_mod.h), Enhanced only: its five groups
       ride the rig's parts 1 to 5, and the rest of the rig (the Construction Yard rising
       round it) is still drawn from the cartridge. */
    if (evhc_deploy_draw(o, pass, rig, rigT) && rig >= 0 && rig < (int)g_pack.mesh.size()) {
        const PackMesh& rm = g_pack.mesh[rig];
        size_t run0 = 0;
        for (size_t p = 0; p < rm.parts.size(); p++) {
            const PackPart& pp = rm.parts[p];
            const bool mcv = (p >= 1 && p <= 5);
            if (!mcv) continue;
            if ((size_t)pp.tri0 > run0)
                draw_mesh(rig, o.wx, o.wz, draw_heading(o), pass, 0, 0.0f, mesh_house(o), 1.0f,
                          0.0f, false, WOBBLE_NONE, rigT, NULL, run0, (size_t)pp.tri0);
            run0 = (size_t)(pp.tri0 + pp.ntris);
        }
        if (run0 < rm.tris.size())
            draw_mesh(rig, o.wx, o.wz, draw_heading(o), pass, 0, 0.0f, mesh_house(o), 1.0f,
                      0.0f, false, WOBBLE_NONE, rigT, NULL, run0, rm.tris.size());
        g_meshFlash = false;
        return;
    }
    draw_mesh(rig, o.wx, o.wz, draw_heading(o), pass,
              0, 0.0f, mesh_house(o), 1.0f, 0.0f, false, WOBBLE_NONE, rigT);
    g_meshFlash = false;
}

/* The sun's view of the world: opaque bodies and alpha-cut foliage, no shadow faces,
   no effects, no billboards, no water. Depth only -- the caller has colour writes off
   and a polygon offset set -- so every texture bind here is wasted work except the one
   that matters, which is the CUTOUT pass's: a tree drawn as a solid card would cast a
   rectangle instead of a canopy. */
/* THE GROUND'S NORMAL TARGET. The same cells draw_terrain draws, the same corner
   heights, the same two triangles and the same view cull, with the corner's normal as
   the colour and nothing else: fx_world_end depth-tests it against the scene it just
   finished (writes off), so only the ground that is actually visible lands in the
   target and everything standing on it keeps the light pass's own normal. */
/* THE AUTHORED MODELS' OWN NORMALS, into the same buffer as the ground's and the
   canopies', with the hull class in their alpha. They are the first objects in this
   scene that have a normal to give: a cartridge model stores none, which is why the
   post chain has always had to reconstruct a flat plane from the depth buffer for every
   vehicle and every wall. Drawn with the geometry already on the card and the same
   normal map the lit pass samples, so the occlusion and the wet-surface response see
   the panel gaps and the weld seams rather than a smooth slab. */
void m3_draw_object_normals(bool lightSplit)
{
    if (!m3_available() && !m3inf_available())
        return;
    g_m3NormalPass = 1;
    g_m3LightSplit = lightSplit?1:0;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (!visible(o))
            continue;
        /* A soldier is posed and placed by his own draw, which also knows which of his
           poses go back to the sprite; the vehicle placement would stand him in his
           bind pose facing the wrong way. */
        if (o.kind == K_INFANTRY) {
            m3inf_draw(o);
            continue;
        }
        const int m3 = object_model3d(o);
        if (m3 >= 0)
            draw_object_model3d(m3, o);
    }
    m3inf_draw_corpses();
    g_m3NormalPass = 0;
    g_m3LightSplit = 0;
}

const char* STR_CLASS_VS =
    "#version 120\n"
    "varying vec2 vUV;\n"
    "void main() {\n"
    "    vUV = gl_MultiTexCoord0.xy;\n"
    "    gl_Position = ftransform();\n"
    "}\n";

const char* STR_CLASS_FS =
    "#version 120\n"
    "varying vec2 vUV;\n"
    "uniform sampler2D uTex;\n"
    "uniform int uCut;\n"
    "uniform float uClass;\n"
    CLOAK_DOOR_GLSL
    "void main() {\n"
    "    if (cloakDoorShut()) discard;\n"
    "    if (uCut == 1 && texture2D(uTex, vUV).a <= 0.5) discard;\n"
    "    gl_FragColor = vec4(0.5, 1.0, 0.5, uClass);\n"
    "}\n";

GLuint g_strClassProg = 0;
bool   g_strClassTried = false;
long   g_strClassDraws = 0, g_strClassSkips = 0;
long   g_vhClassDraws = 0;

GLuint str_class_prog(void)
{
    if (g_strClassProg || g_strClassTried) return g_strClassProg;
    g_strClassTried = true;
    if (!fx_gl_ready) return 0;
    GLuint vs = fx_compile(GL_VERTEX_SHADER, STR_CLASS_VS, "structure-class");
    if (!vs) return 0;
    GLuint fs = fx_compile(GL_FRAGMENT_SHADER, STR_CLASS_FS, "structure-class");
    if (!fs) { fx_glDeleteShader(vs); return 0; }
    GLuint p = fx_glCreateProgram();
    fx_glAttachShader(p, vs);
    fx_glAttachShader(p, fs);
    fx_glLinkProgram(p);
    GLint ok = 0;
    fx_glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        fprintf(stderr, "structures: the normal target's class program FAILED TO LINK\n");
        fx_glDeleteProgram(p);
        p = 0;
    }
    fx_glDeleteShader(vs);
    fx_glDeleteShader(fs);
    g_strClassProg = p;
    return p;
}

void str_draw_class(void)
{
    g_strClassDraws = g_strClassSkips = 0;
    g_vhClassDraws = 0;
    const bool structures = fx_struct_active(&g_fx) != 0;
    const bool vehicles = fx_vehicle_active(&g_fx) != 0;
    const bool trees = fx_unified_lighting();
    if (!structures && !vehicles && !trees) return;
    const GLuint prog = str_class_prog();
    if (!prog || !grass_crush_gl_load()) return;
    GLint was = 0, bsrc = GL_ONE, bdst = GL_ZERO, beq = GL_FUNC_ADD;
    GLboolean cmask[4];
    glGetIntegerv(GL_CURRENT_PROGRAM, &was);
    glGetIntegerv(GL_BLEND_SRC, &bsrc);
    glGetIntegerv(GL_BLEND_DST, &bdst);
    glGetIntegerv(0x8009 /* GL_BLEND_EQUATION */, &beq);
    glGetBooleanv(GL_COLOR_WRITEMASK, cmask);
    const GLboolean blendWas = glIsEnabled(GL_BLEND);
    const GLboolean alphaWas = glIsEnabled(GL_ALPHA_TEST);
    fx_glUseProgram(prog);
    fx_set1i(prog, "uTex", 0);
    fx_set1f(prog, "uClass", STR_CART_CLASS);
    const int was3 = g_m3NormalPass;
    g_meshClassSkip = mesh_perf_switch("OPENCNC3D_STRUCTURE_CLASS_SKIP")
        && ebld_rule_now() && g_ebldNrmOn && ebld_nrm_prog();
    g_m3NormalPass = 1;                       /* an auxiliary pass for every check it meets */
    /* THE CLASS ONLY GOES WHERE NOTHING CLAIMED THE PIXEL: alpha alone is written, as the
       larger of this class and what is there. The target was cleared to 0, so a pixel
       nothing drew takes 0.05, and one that already holds a class keeps it whole. That
       matters at a building's foot, where the polygon offset this pass shares lets its
       buried faces win the depth test over the ground just in front of them: the ground
       there keeps its normal and its class, as it does with the group at neutral. */
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    grass_glBlendEquation(GL_MAX);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
    /* The two per-object uniforms' locations, looked up once for the walk rather than by
       name for every object (OPENCNC3D_PROGRAM_SHADOW=0 looks them up by name again). */
    const bool knownLocations = gls_program_shadow();
    const GLint locCut = knownLocations ? fx_glGetUniformLocation(prog, "uCut") : -1;
    const GLint locClass = knownLocations ? fx_glGetUniformLocation(prog, "uClass") : -1;
    for (int pi = 0; pi < 2; pi++) {
        const int pass = pi ? MODE_CUTOUT : MODE_OPAQUE;
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            const bool building = o.kind == K_BUILDING;
            const bool vehicle = o.kind == K_UNIT || o.kind == K_AIRCRAFT || o.kind == K_VESSEL;
            const bool tree = trees && !g_raModule && o.kind == K_TERRAIN && o.type[0]=='T';
            if (!visible(o) || !(tree || (building ? structures : (vehicle && vehicles)))) continue;
            const int mi = world_mesh_for(o);
            if (mi < 0) continue;
            /* bound again for every building: a draw it reaches may bind a program of
               its own and leave another one bound (the state cache skips the bind when
               nothing did) */
            fx_glUseProgram(prog);
            if (knownLocations) {
                if (locCut >= 0) fx_glUniform1i(locCut, pi);
                if (locClass >= 0) fx_glUniform1f(locClass, tree ? 0.247f : building ? STR_CART_CLASS : VH_CART_CLASS);
            } else {
                fx_set1i(prog, "uCut", pi);
                fx_set1f(prog, "uClass", tree ? 0.247f : building ? STR_CART_CLASS : VH_CART_CLASS);
            }
            const unsigned long skipped = g_meshClassSkipped;
            draw_object_mesh(mi, o, pass);
            if (!pi) {
                if (vehicle) g_vhClassDraws++;
                else if (skipped == g_meshClassSkipped) g_strClassDraws++;
                else g_strClassSkips++;
            }
        }
        fx_glUseProgram(prog);
        fx_set1i(prog, "uCut", pi);
        if (structures) {
            fx_set1f(prog, "uClass", STR_CART_CLASS);
            ebld_draw(pass, false);          /* pieces which outlive the building */
            draw_walls(pi ? WALLPASS_CUTOUT : WALLPASS_OPAQUE);
        }
    }
    g_meshClassSkip = false;
    g_m3NormalPass = was3;
    grass_glBlendEquation((GLenum)beq);
    glBlendFunc((GLenum)bsrc, (GLenum)bdst);
    if (!blendWas) glDisable(GL_BLEND);
    if (alphaWas) glEnable(GL_ALPHA_TEST);
    glColorMask(cmask[0], cmask[1], cmask[2], cmask[3]);
    fx_glUseProgram((GLuint)was);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

GLuint g_lightBakeProgram=0;

GLuint light_bake_program(void)
{
    if(g_lightBakeProgram)return g_lightBakeProgram;
    const char* vs="#version 120\n varying vec4 shade;varying vec2 uv;void main(){shade=gl_Color;uv=gl_MultiTexCoord0.xy;gl_ClipVertex=gl_ModelViewMatrix*gl_Vertex;gl_Position=ftransform();}";
    const char* fs="#version 120\n uniform sampler2D uTex;uniform int uCut;varying vec4 shade;varying vec2 uv;\n" CLOAK_DOOR_GLSL "void main(){if(cloakDoorShut())discard;if(uCut==1&&texture2D(uTex,uv).a<=0.5)discard;gl_FragColor=vec4(shade.rgb,1.0);}";
    const GLuint v=fx_compile(GL_VERTEX_SHADER,vs,"lighting-bake-vs"),f=fx_compile(GL_FRAGMENT_SHADER,fs,"lighting-bake-fs");if(!v||!f)return 0;
    const GLuint p=fx_glCreateProgram();fx_glAttachShader(p,v);fx_glAttachShader(p,f);fx_glLinkProgram(p);GLint ok=0;fx_glGetProgramiv(p,GL_LINK_STATUS,&ok);fx_glDeleteShader(v);fx_glDeleteShader(f);if(!ok){fx_glDeleteProgram(p);return 0;}g_lightBakeProgram=p;return p;
}
