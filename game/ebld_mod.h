/* ================================================================================
 * ENHANCED BUILDINGS (ebld) -- a remastered building that wears down hit by hit, breaks
 * at half health and blows apart when it dies, drawn and simulated by the renderer alone.
 *
 * WHAT IT IS. Under Enhanced, a building type with a baked ebld/<TYPE>.ebld file is not
 * drawn from the cartridge's model at all. A FULL file (the Power Plant) carries three
 * cuts of one remastered model and everything needed to animate them:
 *
 *   INTACT     the finished building, painted light and white vertex colour, its water
 *              surface a 4x4 flipbook.
 *   CUT        the same building cut into pieces that line up exactly: from outside it
 *              is indistinguishable from INTACT, but chips can come off it one at a time
 *              and its loose parts can fall away at half health. It carries a second
 *              texture set (the damaged look), a per-zone damage overlay and an ember
 *              glow.
 *   DESTROYED  about two hundred shards of mixed size, each one knowing which CUT piece
 *              it broke from, so a shard of a fallen piece starts where that piece lies.
 *
 * THE STAGES of one building, and what moves it between them:
 *
 *   INTACT     drawn from draw_object_mesh like any other model.
 *   HELD       the first hit. The CUT model takes over in place, identical outside, and
 *              every 5% of strength lost knocks one chip off the struck side, thrown back
 *              toward where the hit came from, while the damaged texture creeps into that
 *              side in patches.
 *   DAMAGED    the cartridge's own half-health rule (cart_is_damaged). The loose pieces
 *              break off under physics, the water drains and a waterfall pours, the whole
 *              building wears the damaged texture and a flickering ember glow, and the
 *              camera jolts at half the strength of a building's death.
 *   WRECKED    strength reaches zero. Everything still standing is swapped for the
 *              DESTROYED shards, a blast throws them, and after a few seconds the wreck
 *              sinks into the ground as it fades, leaving a scorch mark that lasts longer.
 *
 * NO DESTROYED SET (format version 4, nset 2). Every other approved structure carries
 * INTACT and CUT and wears down, breaks and plays its effects exactly as above, with what
 * the lab's later stages added: pieces of a turning part that keep turning, standing parts
 * that loop (a sagging crane arm trying to lift, a jammed door trying to close) or bend (a
 * flag pole), shoves of their own for loose pieces, a rolling ball, several draining pools
 * and pouring spills, the Silo's fill draining from the level it stood at, glass, and
 * sparks, glows and ion sparks with bursts, gravity, ends, strain bursts, fill gates and
 * lights. Its pieces also land on the standing building (the REST flag). At its death
 * there is no blast and no shard set: what stands is held where it is, what lies keeps
 * lying, and all of it sinks and fades on the wreck's timeline over the scorch mark.
 *
 * INTACT ONLY. A model may carry the INTACT set alone (format
 * version 3, nset 1): it is drawn whole at every strength, the cartridge's own damage
 * smoke and fire still say how hurt it is, and when it dies the old shatter does not
 * spawn: the model stands in the engine's death explosions until the engine lets the
 * object go, and then it is gone, over the Power Plant's scorch mark sized to its
 * footprint. Going up and being sold, it plays its placement (ebld_place.h), as the full
 * one does.
 *
 * MOVING PARTS (version 3). A piece of the intact model can turn about its own axis at
 * its own rate (a fan, a radar dish; the lab's painter.spin), aim with the building's
 * facing (the Gun Turret's turret, the SAM Site's launcher head: the engine's own facing,
 * as the cartridge's turret part follows it), or be a fill drawn flattened to a level
 * (the Silo's Tiberium, from the owning house's store). A flipbook texture on any piece
 * plays (water, a pool, a chase of signal lights). All of it on the engine clock.
 *
 * WALLS (version 3, the WALL flag). The sandbag, chain-link and concrete walls carry
 * sixteen connection pieces, and a wall cell draws the one its connection nibble names,
 * so a run of cells joins as the lab joined it (ebld_wall_draw).
 *
 * THE CIVILIAN BUILDINGS AND THE FENCES (version 6). Every civilian building (V01 to V37)
 * is a full model like a structure, owned by Neutral, read the first time the game asks
 * for its type; one standing on part of its footprint blows up and scorches on the cells
 * it blocks. The barbed wire and the wooden fence are walls like the other three. Parts
 * that move frame by frame (CLIPS: the oil pump's linkage on the cartridge's own clip, a
 * terrain object's idle loop with bursts sync'd to it) and a theater's own look of a type
 * are in the format too.
 *
 * WHO OWNS WHAT. Everything here is gated on one rule: the Enhanced picture is on, this
 * switch is on (--noebld is the A/B), the object is a building and a model is loaded and
 * attached for its type. Classic never reaches any of it, so a Classic frame is the frame
 * it always was. Under the rule, for such a building: its cartridge model, the damage
 * overlay, the fixed cartridge model and the cartridge's per-building emitter rows stand
 * down, and the old shatter does not spawn for it when it dies. Going up and being sold,
 * it is drawn by its placement (ebld_place.h): the lab's part-by-part placement played on
 * the engine clock, and backwards for a sale; where a type has none, or its placement does
 * not match the model, the cartridge's own section-by-section reveal draws it.
 *
 * THE VIEWER. Every behaviour and number here was converted from the remaster viewer,
 * tools/art/remaster/viewer/index.html, which plays the same model's damage and
 * destruction in a browser; "the viewer" below means that page. Its seconds are 15
 * engine ticks here, its cells are map cells, and its y-up, v-up axes are turned into
 * the pack's (x east, y up, z south, v down) by the baker.
 *
 * THE CLOCK. Every state change and every physics step happens on the engine tick edge
 * (ebld_step, called from refresh_objects inside its once-per-frame guard), never per
 * drawn frame: under --script a plain `tick` advances the sim without drawing, and a
 * pool advanced per frame would make two runs of one script disagree. Draws only lerp
 * between the last two ticks with g_tickAlpha, which is 0 under --shot and --script.
 * Randomness is efx_hash keyed on the building's kind-qualified key, the tick and the
 * piece, never rand() and never a wallclock.
 *
 * THE PHYSICS is a small rigid-body solver of its own, deterministic and plain C++: each
 * moving piece is one body with a sphere inertia, contact is tested at up to sixteen hull
 * points against the terrain height (and against the top of the building's slab while
 * that is standing), and pieces never collide with each other or with what is still
 * standing. They are thrown clear instead.
 *
 * THE DRAW is fixed function throughout: every piece is a draw_mesh call with a 3x4
 * extra matrix and a triangle range, exactly the way the old shatter draws its pieces
 * (two ranges in fact, its surfaces and then its broken faces, see EbldGL), and the
 * damage overlay is the same triangles again, blended in by zone (ebld_overlay_begin).
 * The glow is an additive redraw. Nothing here needs more than GL 1.3.
 *
 * TIER 1. Enhanced does not exist on the Win98 build, so neither does this; see
 * docs/tier1-gap.md. The Classic path, including the old shatter, is what that build
 * keeps.
 * ================================================================================ */
#ifndef EBLD_MOD_H
#define EBLD_MOD_H

/* ---- the file's own vocabulary ---------------------------------------------------- */
enum { EBS_INTACT = 0, EBS_CUT = 1, EBS_DESTROYED = 2, EBS_N = 3 };
enum { EBF_FIXED = 1, EBF_CHIP = 2, EBF_WATER = 4, EBF_WATERFALL = 8, EBF_DOUBLE = 16,
       EBF_SLAB = 32 };
/* The PARAM table, read by index. A file may carry more; they are ignored. */
enum { EBP_WATER_LEVEL = 0, EBP_WATER_DROP, EBP_WATER_FLOOR, EBP_WATER_SECONDS,
       EBP_FALL_SPEED, EBP_SCORCH_SIZE, EBP_SCORCH_SECONDS, EBP_SCORCH_FADE,
       EBP_SCORCH_TEX, EBP_SINK_AFTER, EBP_SINK_TIME, EBP_SINK_DEPTH, EBP_SHAKE_PER_CELL,
       EBP_CHIP_STEP, EBP_ZONE_ADD, EBP_FOOT_W, EBP_FOOT_H, EBP_N,
       /* VERSION 6, read when the file has them (0 otherwise): the centre of the death, its
          blast and its scorch, pack units from the footprint centre. A civilian building
          stands on only some of its footprint's cells (bdata.cpp's occupy lists), and its
          death is centred on those. */
       EBP_BLAST_X = EBP_N, EBP_BLAST_Z, EBP_N6,
       /* THE SEA, a tail a building standing in the water carries (bake_ebld.py's format):
          the surface, how a piece moves in the water, and three splash bursts of
          EBP_SEA_BN values each where a piece goes in */
       EBP_SEA_Z = EBP_N6, EBP_SEA_DRAG, EBP_SEA_SPIN, EBP_SEA_SINK, EBP_SEA_DEPTH,
       EBP_SEA_BURST, EBP_SEA_BN = 18, EBP_SEA_N = EBP_SEA_BURST + 3 * EBP_SEA_BN };
/* The pack meshes one model becomes on every pack load. */
enum { EBM_INTACT = 0, EBM_CUT, EBM_CUTDMG, EBM_GLOWC, EBM_OVER0,
       EBM_WRECK = EBM_OVER0 + 8, EBM_GLOWX, EBM_SCORCH, EBM_N };
/* A building's stage. */
enum { EB_INTACT = 0, EB_HELD, EB_DAMAGED, EB_WRECKED };

struct EbldTex {
    int w, h, grid, frames, fps, role;
    float fpsf;                               /* frames a second: fps over the file's divisor */
    /* THE PIXELS STAY IN THE FILE. `off` is where they start: the RGBA rows top to
       bottom (the GDI look, as a pack texture), then for house paint (house bit0) the
       Nod decode of the same texels and (bit1) the player-colour mask, one byte a texel,
       255 = house paint. ebld_attach reads them on every pack load, uploads them and lets
       them go: held here for the whole process they were 137 MB for 25 models. */
    long off;
    /* VERSION 5: the pixels are one zlib stream of `csize` bytes at `off` (the GDI look,
       then the Nod decode and the mask); 0 for a raw file */
    long csize;
    int house;
    bool bled;                                /* version 5: its alpha bleed is baked in */
    /* version 6: a cut-out sheet whose mip chain holds the alpha-tested coverage at every
       level (the trees' spray cards; ebld_upload_cover) */
    bool cover;
};
/* A corner: position, the two UV pairs, colour, and (version 5) its smooth normal in the
   pack frame; older files carry none and get their face's. */
struct EbldVert { float x, y, z, u, v, ud, vd; unsigned char r, g, b, a; float nx, ny, nz; };
/* A triangle's own flags (version 4, the byte that was padding): drawn from both sides;
   version 5: SELF-LIT (the light pass leaves it unlit), and moved by a wave. */
enum { EBT_TWO = 1, EBT_EMIT = 2, EBT_WAVE = 4 };
struct EbldTri {
    int tex, texDmg, texGlow, texOver;        /* model texture indices, -1 for none */
    unsigned char mode, kind, wrap, tflags;
    EbldVert v[3];
};
struct EbldPiece {
    char  name[33];                           /* version 5: up to 31; 15 before */
    int   parent;                             /* DESTROYED: the CUT piece it broke from */
    int   zone;                               /* chip zone 0..7, 255 for a non-chip */
    int   flags;
    float c[3];                               /* rest centre, pack units */
    float push[3];                            /* unit launch direction for the pulse */
    float size;                               /* largest extent, pack units */
    int   tri0, ntri;
    int   nhull;
    float hull[16][3];                        /* contact points relative to c, pack units */
};
struct EbldSet {
    std::vector<EbldPiece> piece;
    std::vector<EbldTri>   tri;
    bool  hasSlab;
    float slabTop;                            /* pack units y of the slab's top */
};
/* A MOVING PART of the intact model (format version 3): one INTACT piece that turns about
   its own axis (a fan, a radar dish), aims with the building's facing (a turret), or is a
   fill drawn flattened to a level (the Silo's Tiberium). a[] as the baker documents it. */
enum { EBV_SPIN = 0, EBV_TURRET = 1, EBV_FILL = 2, EBV_CLIP = 3 };
struct EbldMove { int piece, kind; float a[9]; };
/* A CLIP (format version 6): per-frame part animation, a 3x4 matrix per frame and part in
   the pack frame. An INTACT clip moves the INTACT pieces whose move is CLIP (a[0] the clip,
   a[1] its part): on the cartridge's own frame for the object (the Oil Pump nods as the
   cartridge's pump does), or flagged IDLE, as a loop on the engine clock (the Blossom
   Trees). A CUT clip is the damaged stage's own loop: its pieces (map) ride its parts from
   the switch on, starting at the tick whose phase is nearest the intact frame shown then,
   and show their INTACT part while held. The lab's anim and CLIPS, as the baker documents
   them. */
struct EbldClip {
    int set, nparts, frames, turn;
    bool idle;
    float fps;
    std::vector<int> seq;                     /* the frame order, empty: 0..frames-1 */
    std::vector<float> mat;                   /* frames x nparts x 12 */
    std::vector<float> phase;                 /* CUT: per tick, the intact frame it matches */
};
/* The file's flags: a wall's sixteen connection pieces (version 3); the lab's physics for
   the stages made after the Power Plant's, pieces resting on the standing building and a
   chip leaving along its own facing (REST); a scorch sized per footprint cell (version 4). */
enum { EBX_WALL = 1, EBX_REST = 2, EBX_SCORCHCELL = 4 };
/* THE EMITTER'S GATES AND SPARK FIELDS (version 4, the viewer's burst, gravity, until,
   burst_on, fill and light). */
enum { EBE_BURST = 1, EBE_GRAVITY = 2, EBE_UNTIL = 4, EBE_BURSTON = 8, EBE_FILL = 16,
       EBE_LIGHT = 32, EBE_SYNC = 64 };
struct EbldEmit {
    int state, src, piece, npoint;
    std::vector<float> pt;                    /* npoint x (x, y, z, weight) */
    float wsum;
    float rate, life[2], size[2], vel[3], dir[3], speed, jitter, drag, rise;
    unsigned char rgba[4];
    float fade, delay, ramp, disc;
    int eflags;
    float burstEvery[2], burstCount[2], gravity, until, untilFade;
    int onPiece;
    float onAbove, onCount[2], fill, light[5];
    /* VERSION 6: a burst of syncCount particles at syncAt seconds into every syncPeriod of
       the IDLE clock, so it lands on the same moment of the model's own loop every time */
    float syncAt, syncPeriod, syncCount[2];
};
/* THE EXPLOSION (the file's BOOM trailer, any version): one slot of the recipe the
   remaster lab plays when the building is destroyed, slot for slot in the lab's order. The
   source record is the cartridge's own kind (EfxSourceRec); its name pointer is set from
   `name` where it is emitted, so the record can move with the vector. A slot marked REP is
   the cartridge's own FRAG3 source, which Enhanced replaces: kept for its index (which
   keys the particles' hashes, as the lab's slot index does) and never played. */
enum { EBB_FLAT = 1, EBB_REP = 2 };
struct EbldBoomSlot {
    char name[24], sheet[12];
    EfxSourceRec src;
    int stage, flags, hold, every;
    short dx, dy, dz;
};
/* ONE LOOPING MOTION of a standing piece (version 4): a hinge (degrees about an axis
   through a pivot) or a slide (pack units along an axis), settling at `rest` once damaged
   and then trying, again and again, along one of its shapes. The viewer's looping motions
   (loopValue), number for number. */
struct EbldMotion {
    int type;                                 /* 0 hinge, 1 slide */
    float pivot[3], axis[3], rest, settle, stroke[2], period[2], shudder[2];
    std::vector<std::vector<float> > tries;   /* per shape, keys of (seconds, fraction, weight) */
};
/* WHAT A CUT PIECE DOES BESIDES FALLING (version 4, the cut spec's PUSH and the spin groups). */
enum { EBQ_PUSH = 1, EBQ_BALL = 2, EBQ_SOLID = 4, EBQ_BEND = 8, EBQ_LOOP = 16,
       EBQ_LOOPHELD = 32, EBQ_FACING = 64 };
struct EbldPX {
    int spin;                                 /* the moving part it turns with, -1 none */
    int parent;                               /* the piece whose loops carry this one's */
    int flags;
    float v[3], w[3], ghost, ball[3], bend[8], seed;
    std::vector<EbldMotion> mo;
};
/* A LIQUID of the CUT set (version 4; a version 2 or 3 file's water and waterfall are
   read into the same records from its PARAM table). */
enum { EBL_DRAIN = 0, EBL_FALL = 1, EBL_FILL = 2 };
enum { EBL_GATE = 1, EBL_SHIFT = 2 };    /* SHIFT (version 6): a drain with no floor moves
                                            down by the level's drop instead of shrinking */
struct EbldLiquid {
    int piece, kind, flags;
    float a, b, c, seconds, speed, gate, rest;
};
/* THE STANDING BUILDING AS SOMETHING TO LAND ON (the REST flag): the upward faces of the
   pieces that never move, in a grid over the footprint, so a falling piece can ask what
   surface lies under it. Pack units. */
struct EbldSupTri { float x[3], z[3], a, b, c, n[3]; };
struct EbldSupport {
    bool on;
    float x0, z0, cell;
    int nx, nz;
    std::vector<EbldSupTri> tri;
    std::vector<int> start, list;             /* per grid cell: [start[i], start[i+1]) in list */
};
/* A WAVE (version 5): a sheet moving in the wind, the Barracks' flag (the lab's WAVES,
   wave.json). a[] in the model frame (cells, Z up) as the baker documents it: origin 0-1,
   along 2-3, across 4-5, hoist 6, length 7, z 8-9, box s 10-11, box q 12, box z 13-14,
   rest amp, period, power 15-17, droop amp, low 18-19, gust depth 20, gust hz 21-22,
   pull 23, light dir 24-26, base 27, gain 28, wrap 29, contrast 30, has light 31, swell 32;
   then seven floats per mode: amp, wavelength, hz, power, lag, skew, phase. */
struct EbldWave { float a[33]; std::vector<float> mode; };
/* One waved triangle at rest: which wave, and per corner its position and normal (pack
   frame), its place along the sheet (s) and height (z) in model cells, its colour, and
   which face of the cloth it is (+1, -1, or 0 for a lip joining the two). */
struct EbldWaveV { float p[3], n[3], s, z; unsigned char c[3]; signed char side; };
struct EbldWaveT { int w; EbldWaveV v[3]; };
struct EbldWavePose {
    float time = 0.0f;
    float position[9], normal[9], light[3];
    bool valid = false;
};
struct EbldWaveCache {
    EbldWavePose pose[2];
    unsigned next = 0;
};
#include "building_service_types.h"
/* One texture's specular map in a .spec file: its own pixels at `off` (a zlib stream of red
   and green, `csize` bytes), or another texture's (`from`) taken at `scale` / 255 of its
   strength (the damaged stage's atlas takes the standing one's, dulled). */
/* (sheen: an own map's upright sheen, 0..255 from the record's flags bits 8..15, carried to
   the light pass in the map's blue: a broad, stronger sun highlight for a model whose shine
   is on upright round sides, which the tight lobe never reaches at the game camera) */
struct EbldSpecRec { int from = -1; int scale = 255; long off = 0; long csize = 0; int sheen = 0; };
struct EbldModel {
    BService service;
    std::string type;
    /* The prefix of this model's log lines: "ebld", or "evhc" for a remastered vehicle
       (evhc_mod.h keeps its models in this struct, to share the records it reads). */
    std::string tag;
    std::string path;                         /* the file, for the textures (EbldTex) */
    long fileSize;
    int version;
    /* 3: INTACT, CUT and DESTROYED, the building wears down, breaks and is wrecked. 2:
       INTACT and CUT, it wears down and breaks, and at its death what stands and what lies
       sinks where it is (see "NO DESTROYED SET" at the top). 1: the INTACT set alone, drawn
       whole at every strength and simply gone at its death (see "INTACT ONLY"). */
    int nset;
    int flags;                                /* EBX_* */
    std::vector<float> param;
    std::vector<EbldTex> tex;
    EbldSet set[EBS_N];
    std::vector<EbldEmit> emit;
    /* the explosion (the BOOM trailer); empty: the engine's own FRAG3 table plays it. dur
       is the anim's length in ticks (a continuous slot with no hold of its own emits while
       the stage is below it), until the stage after which, plus 16, nothing emits. */
    std::vector<EbldBoomSlot> boom;
    int boomDur = 0, boomUntil = 0;
    /* and the footprint cells the lab sizes the death's jolt by (its damaged stage's is
       half): 0 without the trailer, when the building's own footprint does */
    float boomShake = 0.0f;
    /* A TREE'S WIND (the SWAY trailer): per INTACT triangle corner two bytes, the sway
       weight and the needles' flutter weight; empty for everything else */
    std::vector<unsigned char> sway;
    long windDrawn = 0;                       /* lit draws with the wind on, for ebldump */
    std::vector<EbldMove> move;
    std::vector<int> moveOf;                  /* per INTACT piece, its move or -1 */
    std::vector<EbldPX> px;                   /* per CUT piece (version 4; defaults before) */
    std::vector<EbldLiquid> liquid;
    std::vector<int> liqOf;                   /* per CUT piece, its liquid or -1 */
    int nmotion;                              /* looping motions over all CUT pieces */
    std::vector<int> motion0;                 /* per CUT piece, its first motion's slot */
    bool hasTwo;                              /* a CUT triangle is drawn from both sides */
    EbldSupport sup;
    bool emitState[3] = { false, false, false };   /* it carries intact / damaged /
                                                      destroyed emitters */
    std::vector<EbldWave> wave;               /* version 5 */
    /* THE WAVED TRIANGLES (version 5, EBT_WAVE): per INTACT and CUT triangle its record
       or -1, the records (each corner at rest), and per pack mesh the triangles of it that
       are waved, (mesh triangle, record), with the time they were last posed at. */
    std::vector<int> waveOf[2];
    std::vector<struct EbldWaveT> waveT[2];
    std::vector<EbldWaveCache> waveCache[2];
    std::vector<std::pair<int, int> > waveMesh[EBM_N];
    std::vector<int> waveMeshSet;             /* per mesh slot: 0 INTACT, 1 CUT, -1 none */
    float wavePosed[EBM_N];
    /* A STAGED WALL (version 5): the sixteen connection masks' cut, wreck and emitters,
       [first, count) each in the CUT set, the DESTROYED set and the emitters. At load each
       mask becomes a model of its own (wallSub), which draws with this model's textures
       (its texOwner) and is what a damaged or destroyed wall cell is played by. */
    bool wallStaged = false;
    int  wallRange[16][6] = {};
    int  wallSub[16] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
    int  wallMask = -1;                       /* a mask's model: its mask, else -1 */
    int  texOwner = -1;                       /* the model whose textures it draws with */
    /* A TREE'S OTHER TWO STAGES (<TYPE>_<TH>_BURN.ebld and _SNAG.ebld, intact-only files of
       their own): on the type's model, the models of its burning stage [1] and its snag [2]
       (-1: none); on a stage's model, the model it is a stage of and which stage it is.
       A stage's model is read and attached with its tree, its type is the tree's with a
       suffix no pack type has (so nothing that looks a type up ever finds it), and the
       tree's entry switches to it while the tree burns and after it has burnt (etree_*). */
    /* THE REFINERY'S STATUS GAUGE (ebld_gauge_prepare): the INTACT piece whose plain run
       ends in the gauge's self-lit blocks, how many blocks it has, and where each one's
       triangles start in the intact mesh, bottom to top, with gaugeAt[gaugeN] the end of
       the last. gaugePiece -1: no gauge. */
    int  gaugePiece = -1, gaugeN = 0;
    int  gaugeAt[9] = {};
    int  stageModel[3] = { -1, -1, -1 };
    int  stageOf = -1, stageKind = 0;
    int nchip;
    /* VERSION 6: the clips, and per CUT piece the CUT clip's part it rides and the INTACT
       clip's part it shows while held (-1, -1: none) */
    std::vector<EbldClip> clip;
    std::vector<int> clipPart, clipIPart;
    int clipIntact = -1, clipCut = -1;        /* the clips' indices, -1 none */
    /* RED ALERT'S DRIVEN CLIP (ebld_ra_drive_*): the row of RA_DRIVE whose engine state
       plays the intact clip, -1 none; and where its motion lies in the clip: the last rest
       frame before it moves, the first frame fully out, the last frame fully out, and the
       first frame back at rest (-1: a one-way clip, closed by playing the opening back) */
    int raDrive = -1;
    bool sea = false;                         /* its PARAM table has THE SEA (EBP_SEA_N) */
    int drvSeg[4] = { 0, 0, 0, -1 };
    bool drvSprite = false;                   /* its clip is the 1996 pictures, frame for frame */
    /* A THEATER'S OWN LOOK (version 6, <TYPE>_<TH>.ebld): 0 temperate, 1 desert, 2 winter;
       -1 for a file that serves every theater */
    int theater = -1;
    /* THE ATTACHMENT TO THE CURRENT PACK, rebuilt by ebld_attach on every pack load
       because pack_free renumbers every mesh and texture index. rng[m] holds EBR ints
       per piece of the set that mesh is built from (see EBR_* below): the piece's
       surface run [tri0, tri1) in THAT mesh, the model texture its first triangle
       wears (-1 for an empty run), its run of broken faces, and where the flipbook
       triangles at the END of its surface run begin (EBR_FA; B when it has none). The
       glow and overlay meshes drop triangles, so their ranges are not the set's.
       EVERY MESH IS TWO BLOCKS: all the pieces' surfaces first, in piece order, then
       all their broken faces (the rims along the cuts and the linings behind them), in
       piece order. The broken faces are drawn pushed back in depth, so a surface they
       touch always wins, and keeping them in a block of their own is what lets the
       standing pieces still go as a few long runs in each. */
    bool attached;
    int  tex0;
    int  mesh[EBM_N];
    std::vector<int> rng[EBM_N];
    int  shadow0, shadow1;                    /* the borrowed shadow plate in `intact` */
    bool resident;                            /* its whole model's textures are on the card */
    bool residentAll;                         /* and the rest of them (ebld_resident) */
    bool cutBuilt;                            /* its cut's meshes exist (ebld_build_cut) */
    int cutNext = 0;                           /* prepared original mesh kinds, 0..13 */
    double cutPrepareMs = 0.0;
    std::vector<float> cutAngles;              /* only while an incremental cut is building */
    PackMesh cutTemp;
    int cutBlock = 0;
    size_t cutPiece = 0;
    std::vector<unsigned char> texIntact;     /* per texture: the whole model draws with it */
    uint64_t stageTextures[4] = {};
    /* THE OBSERVER: whole-model draws in the colour picture since the last ebldump, counted
       where they are submitted (ebld_draw_object, ebld_wall_draw), so what a gate asserts
       is what was drawn and not a decision recomputed beside it. */
    long drawn;
    /* THE SPECULAR MAPS beside the file (<file stem>.spec, ebld_spec_read): per texture,
       where its map lies in that file, or none. Only the index is kept; the pixels are read
       when the texture goes to the card (ebld_spec_pixels). */
    std::string specPath;
    std::vector<EbldSpecRec> spec;
    bool hasSpec = false;
};
#include "ebld_texture_mask.h"

enum { EBR_A = 0, EBR_B, EBR_TEX, EBR_RA, EBR_RB, EBR_FA, EBR };

extern std::vector<EbldModel> g_ebld;
extern bool g_ebldLoaded;
/* --noebld clears it: the A/B for every judgement about this system. */
extern bool g_ebldOn;
/* --noebldnormals clears it: the remasters' normals and self-lit class stay out of the
   light pass's normal target (ebld_draw_normals), the A/B for that alone. */
extern bool g_ebldNrmOn;
/* The wall models, resolved per pack load by ebld_wall_draw: which model draws each wall
   kind (-1 none), for which attach (ebld_attach bumps the serial). */
/* Bytes of texture uploaded for the pack now loaded (ebld_resident). 64 bits wide on every
   platform: on Windows a long is 32 bits even in a 64-bit process, and a mission with
   several armies' remastered bases can pass 2 GB here, which a long would print as a
   negative total. */
extern int64_t g_ebldResidentBytes;
static void ebld_share_reset(void);   /* the textures trees share on the card, per pack */
extern int g_ebldWallModel[6];
extern int g_ebldWallPack;
extern int g_ebldPackSerial;
/* Bumped wherever a model is attached or detached outside a pack-wide attach, which
   bumps g_ebldPackSerial instead; ebld_model_of's memo is keyed on both. */
extern unsigned g_ebldResolveGen;
/* Object draws answered before their walk because the pass has no triangle of the model. */
extern unsigned long g_ebldPassEarlyOuts;
extern unsigned g_ebldPrepareGeneration;
struct EbldPrepareMetrics {
    uint64_t demandCutUs = 0, demandTextureUs = 0;
    unsigned demandCuts = 0, demandTextures = 0, demandFailures = 0;
};
extern EbldPrepareMetrics g_ebldPrepareMetrics;

/* THE POSES DRAWN, the moving parts' observer: per building and moving piece, the angle
   (degrees) or fill level the colour picture last submitted it at. Written by the draw,
   printed and cleared by ebldump. */
struct EbldPoseSeen { char type[16]; int id, kind; float value; };
extern std::map<std::pair<long long, int>, EbldPoseSeen> g_ebldPoseSeen;

/* ---- one moving piece -------------------------------------------------------------- */
struct EbldBody {
    float p[3], pp[3];                        /* world cells, this tick and the last */
    float q[4], pq[4];                        /* rotation (w, x, y, z), likewise */
    float v[3], w[3];                         /* cells/s and rad/s, world axes */
    float y0;                                 /* its height when the wreck began to sink */
    int   still;                              /* consecutive ticks under the rest limits */
    int   ghost;                              /* ticks it still passes through the building */
    bool  live;                               /* false: at rest in place, no body */
    bool  asleep;
    bool  pinned;                             /* held where it is: the wreck's slab, and a
                                                 piece standing when a building with no
                                                 DESTROYED set dies */
    int   tore;                               /* the tick it came off (a flag on it keeps
                                                 the pose the wave had then) */
    int   wet;                                /* THE SEA: 0 dry, else the tick it went into
                                                 the water + 1; it then only drifts and sinks */
    bool  sunk;                               /* gone under: no longer drawn */
};
/* A looping motion's place in its tries, so the next frame need not count them again. */
struct EbldLoopCache { int k; double t; };
/* One emitter's own clock on one building: its next burst, how many it has fired, the
   tick its last burst flashed its light, and the try of each motion it last burst on. */
struct EbldEmitState { float next; int nburst, flash; long spawned; std::vector<int> tries;
                       double syncNext; };   /* (version 6: the next sync'd burst, idle clock) */
/* (nburst and spawned run on across stages: the burst hash's index, and the dump's totals) */

/* ---- one building ------------------------------------------------------------------ */
struct EbldBld {
    int   model, stage, id, kind;
    char  type[16];
    int   cx, cy;                             /* origin cell: a recycled slot changes it */
    float wx, wz, ground;                     /* the anchor, and the terrain under it */
    int   fw, fh, house;
    int   str, maxstr;
    int   applied;                            /* chip steps already applied */
    float want[8], cur[8], curPrev[8];        /* zone weights: asked for, shown, last tick */
    int   lastZone;
    int   chips;                              /* chips launched */
    std::vector<unsigned char> launched;      /* per CUT piece */
    std::vector<EbldBody> cut, wreck;         /* per CUT / DESTROYED piece */
    int   stageTick, drainTick, damagedTick, blastTick;
    int   heldTick;                           /* when it was first hit (a held loop's clock) */
    int   face;                               /* the building's facing, for a turret piece */
    int serviceDoing=BS_IDLE, serviceStage=0;
    bool servicePowerOff=false;
    float fillF;                              /* the owner's store, 0..1, or -1 unknown */
    float fillH0;                             /* the fill's level when it broke, pack y */
    float fillWreck;                          /* and when it died, pack y */
    bool  fresh, deathClaimed, sinking, dropped, seen, standDown, blush;
    bool effectsOnly = false;
    std::uint64_t physicsTicket = 0;
    bool  rose;                               /* first seen going up or being sold */
    bool  hurt;                               /* below half strength, the cartridge's rule */
    /* VERSION 6, the clips: the frame the cartridge's own model of the object shows this
       tick (-1 none), the tick of the damaged loop the switch started on, and the seconds
       this object's idle loop runs ahead of the engine clock */
    float animF;
    int   clipI0;
    float idlePhase;
    /* THE WEAPONS FACTORY'S DOOR: the frame its door clips show this tick, from the engine's
       door stage (weap_door_frame), and that stage; -1 for every other model */
    float doorF;
    int   doorStage;
    /* RED ALERT'S DRIVEN CLIP (ebld_ra_drive_step): how far out its motion is, 0 at rest to
       1 fully out, this tick and the last; whether it is on its way back; and a looping
       clip's frame this tick and the last */
    float drvCur, drvPrev;
    bool  drvClosing;
    float cycCur, cycPrev;
    /* A REMASTERED TREE'S STAGE (etree_*): 0 standing, 1 burning, 2 the charred snag; the
       tick it began; and whether the engine has deleted the tree, so that the entry, under
       a key of its own, is all that is left of it while the snag smokes out */
    int   treeStage, treeTick, fireTick;  /* (fireTick: the last tick its fire was seen) */
    bool  orphan;
    std::vector<float> acc;                   /* per emitter, fractional particles */
    std::vector<EbldEmitState> es;            /* per emitter */
    /* THE DEATH'S EXPLOSION, the lab's (ebld_boom_step): the tick it was born (-1 none, -2
       armed at the death and born on the next particle tick), the last stage fired, where
       it goes off (the death's centre, world cells, and the ground there), the chunks'
       house (1 GDI), and what it has emitted; and the tick the death was first seen, which
       the engine's own death anims are matched against (ebld_anims_filter). */
    int   boomBorn, boomLast, boomHouse, deathTick;
    float boomX, boomY, boomZ;
    long  boomParts, boomChunks;
    mutable std::vector<EbldLoopCache> lc;    /* per looping motion */
    int   awayTick = -1;                      /* the tick a kept state was kept (g_ebldAway) */
};
/* KEYED ON smooth_key(o) -- kind * 1000000 + id -- AND NEVER ON THE RAW ID. Heap ids
   are per kind, so a unit and a building can share one, and they are recycled. A wreck
   whose heap slot is taken by a new object before its pieces are gone moves to a
   negative key of its own (g_ebldOrphan), so it finishes rather than being cut short. */
extern std::map<long long, EbldBld> g_ebldBld;
extern long long g_ebldOrphan;
extern int g_ebldLastTick;
/* A BUILDING'S STATE WHILE ENHANCED IS OFF. Every entry is dropped while another mode is
   on screen (ebld_step: the cartridge draws the building then), and a damaged building
   that came back used to be first-seen again: its fallen pieces relaunched and run through
   the solver to rest all at once, 30 to 50 ms on the first Enhanced tick for every damaged
   building on the map, on every switch back. Its settled state is kept here instead, under
   the same key, and given back on its return while the building is unchanged (the same
   type, cell, model and strength); a building hit, repaired or sold while away goes the
   first-seen way as before. While a player's Enhanced is not on screen but can be
   switched to (enh_ahead_on), a damaged building with no state kept has it worked out
   here, one building a tick, off screen. Nothing in this map is drawn, stepped or heard. */
extern std::map<long long, EbldBld> g_ebldAway;
extern std::set<std::string> g_ebldAheadAsked;   /* types already read ahead, per mission */
/* (cnc_eyes.cpp) whether a mode other than Enhanced is on screen in a player's run that can
   switch to Enhanced, so what Enhanced will need is built ahead of the switch */
bool enh_ahead_on(void);
unsigned ra3d_wall_kinds_on_map(void);   /* (ra3d_sprites_mod.h) */
/* Last tick's bullets, for the vanished-bullet half of the hit direction. */
extern std::vector<EfxBullet> g_ebldBulletsPrev;

static const float EBLD_PI = 3.14159265f;

static bool ebld_finite(float f) { return f == f && f < 3.0e38f && f > -3.0e38f; }

/* ================================================================================
 * THE FILE. Read whole, checked completely, and refused whole on any inconsistency,
 * printing why: a half-read model would draw garbage or index outside its own arrays.
 * The layout is documented in tools/art/remaster/bake_ebld.py, which writes it.
 * ============================================================================== */
struct EbldIn {
    const std::vector<unsigned char>* b;
    size_t o;
    char why[200];
    bool bad;
    bool bounded = false;
    bool available(size_t count, size_t width)
    {
        if (!bounded) return true;
        if (bad) return false;
        if (o > b->size() || (width && count > (b->size() - o) / width)) {
            fail("bounded preparation count exceeds remaining source bytes");
            return false;
        }
        return true;
    }
    bool take(void* dst, size_t n)
    {
        if (bad) return false;
        if (o + n > b->size()) {
            snprintf(why, sizeof why, "it ends early at byte %lu", (unsigned long)o);
            bad = true;
            return false;
        }
        memcpy(dst, &(*b)[o], n);
        o += n;
        return true;
    }
    uint32_t u32() { uint32_t v = 0; take(&v, 4); return v; }
    int16_t  i16() { int16_t v = 0; take(&v, 2); return v; }
    uint16_t u16() { uint16_t v = 0; take(&v, 2); return v; }
    unsigned char u8() { unsigned char v = 0; take(&v, 1); return v; }
    float f32()
    {
        float v = 0.0f;
        take(&v, 4);
        if (!bad && !ebld_finite(v)) {
            snprintf(why, sizeof why, "a number at byte %lu is not finite",
                     (unsigned long)(o - 4));
            bad = true;
        }
        return v;
    }
    void fail(const char* what)
    {
        if (bad) return;
        snprintf(why, sizeof why, "%s", what);
        bad = true;
    }
};

void ebld_support_build(EbldModel& m);
bool ebld_support_at(const EbldSupport& G, float x, float z, float yMax, float* y,
                            float* n);

void ebld_read_body(EbldIn& in, const std::vector<unsigned char>& b, EbldModel& m,
                           uint32_t ver, uint32_t ntex, uint32_t nset, int maxRole,
                           const int* setOf, uint32_t recVer = 0);

void ebld_derive(EbldModel& m);

/* (Red Alert's driven clips, ebld_ra_drive_*, far below) */
void ebld_ra_drive_prepare(EbldModel& m);
bool ebld_read_one(const char* path, EbldModel& m, size_t maxSourceBytes = 0,
                          bool boundedStages = false);

void ebld_wall_split(const EbldModel& W, int owner, int k, EbldModel& S);

/* THE WALLS WITH A REMASTER, in the order of the wall overlay kinds the dump reports
   (WallCell::kind: 0 SBAG, 1 CYCL, 2 BRIK, 3 BARB, 4 WOOD: the barbed wire and the wooden
   fence are walls like the other three, never built, standing in a mission's map; 5 FENC,
   Red Alert's own barbed-wire fence, which only its files carry and only its map reports). */
enum { EBLD_NWALL = 6 };
extern const char* const EBLD_WALLS[EBLD_NWALL];
static int ebld_wall_kind(const char* type)
{
    for (int k = 0; k < EBLD_NWALL; k++)
        if (!strcmp(type, EBLD_WALLS[k])) return k;
    return -1;
}
/* A wall cell's entry key: far above every object's kind * 1000000 + id. */
static const long long EBLD_WALL_KEY0 = 9000000000LL;
static long long ebld_wall_key(int x, int y) { return EBLD_WALL_KEY0 + (long long)y * 512 + x; }
bool ebld_meshes_ok(const EbldModel& M);
/* Which model draws each wall kind in the pack loaded now (-1 none), resolved once per
   attach. */
bool ebld_ensure(const char* type, size_t maxSourceBytes = 0, bool boundedStages = false);
void ebld_wall_models(void);

extern const char* const EBLD_TYPES[142];
/* A TYPE DRAWN FROM ANOTHER TYPE'S FILE where it has none of its own, as the cartridge
   draws one mesh for both: the spruce T16 is T01's model in a play folder without T16's
   own file. */
static const char* const EBLD_ALIAS[][2] = { { "T16", "T01" } };
bool ebld_type_has_file(const char* t);
const char* ebld_alias(const char* t);
/* A theater's file suffix, in the order of EbldModel::theater (0 temperate, 1 desert,
   2 winter). */
extern const char* const EBLD_THEATERS[3];
/* The pack's theater as EbldModel::theater counts them, -1 for one it does not know. The
   cartridge's SNOW and SAND are the winter and the desert looks. */
bool ebld_ra_snow_temperate(void);
int ebld_pack_theater(void);

/* THE FILES THERE ARE, found once per process (ebld_load) and READ THE FIRST TIME A
   MISSION'S PACK CARRIES THEIR TYPE (ebld_load_needed, from ebld_attach). With the civilian
   buildings there are over sixty files and most missions show a handful of their types,
   and a model's triangles stay in memory once read (every pack load rebuilds its meshes
   from them): reading them all at the start cost a few hundred megabytes of memory for
   buildings no mission of that theater has. A model read is kept for the rest of the
   process, and a model's index never moves (staged walls' masks are appended after their
   wall as it is read). */
struct EbldFile { std::string path; int ti, th; bool tried, lazy; };
extern std::vector<EbldFile> g_ebldFiles;
/* THE TREE CLUMPS, TC01 TO TC05: no cartridge mesh and no type in a Tiberian Dawn pack
   (the proof at ClumpDef in cnc_eyes.cpp), so their files are read at first sight and
   attached without a pack type, and borrow no cartridge shadow plate. */
static bool ebld_packless_type(const char* t)
{
    return t && t[0] == 'T' && t[1] == 'C' && t[2] == '0' && t[3] >= '1' && t[3] <= '5'
        && !t[4];
}
bool ebld_type_lazy(const char* t);

std::string ebld_stage_path(const std::string& file, const char* stage);

/* One file into the models, with its wall masks after it. False: refused (stderr says
   why). */
void ebld_spec_read(const char* modelPath, EbldModel& M);   /* (below, by the textures) */
bool ebld_read_file(const EbldFile& F, size_t maxSourceBytes = 0,
                           bool boundedStages = false);

void ebld_load(const char* dir);

void ebld_load_needed(void);

/* ---- attaching a model to the pack just loaded ------------------------------------ */
static void ebld_mesh_begin(PackMesh& pm, const char* type, const char* what)
{
    memset(pm.name, 0, sizeof pm.name);
    snprintf(pm.name, sizeof pm.name, "ebld:%s:%s", type, what);
}
int ebld_mesh_end(PackMesh& pm);
#include "building_service.h"

/* One triangle of a set into a pack mesh: `which` picks the texture and UV pair. */
enum { EBT_TEX = 0, EBT_DMG, EBT_GLOW, EBT_OVER };
void ebld_push_tri(PackMesh& pm, const EbldModel& M, const EbldTri& t, int which,
                          const unsigned char* alpha);

unsigned char ebld_zone_alpha_angle(float ang, int zone);

static unsigned char ebld_zone_alpha(float x, float z, int zone)
{
    const float ang = atan2f(-z, x) * (180.0f / EBLD_PI);
    return ebld_zone_alpha_angle(ang, zone);
}
std::vector<float> ebld_overlay_angles(const EbldSet& S);

/* Whether a model texture is a flipbook (a grid of frames the draw steps through). */
static bool ebld_flipbook(const EbldModel& M, int texIdx)
{
    return texIdx >= 0 && texIdx < (int)M.tex.size() && M.tex[texIdx].grid > 1;
}

void ebld_fill_mesh_piece(PackMesh& pm, const EbldModel& M, const EbldSet& S,
                                 int which, int zone, std::vector<int>& rng,
                                 std::vector<std::pair<int, int> >* waved,
                                 const std::vector<float>* overlayAngles, int block, size_t k);

void ebld_fill_mesh(PackMesh& pm, const EbldModel& M, const EbldSet& S, int which,
                           int zone, std::vector<int>& rng,
                           std::vector<std::pair<int, int> >* waved = NULL,
                           const std::vector<float>* overlayAngles = NULL);

bool ebld_build_cut_step(EbldModel& M);
void ebld_build_cut(EbldModel& M);

/* ---- THE REFINERY'S STATUS GAUGE ---------------------------------------------------
   Tiberian Dawn's Refinery carries a column of lights on its west corner that fills from
   the bottom while a harvester is being emptied into it, one more light at each step of
   the siphoning animation, and stands unlit otherwise: the 1995 sprite's frames 19 to 23
   (bdata.cpp, BSTATE_AUX1 {19, 5}) and the cartridge's strip book (texbook_state_slot) say
   the same thing. The remastered model authors those lights as five self-lit blocks, one
   in each gap of the tower and one at its foot, and the bake gives them no animation of
   their own, so they shone at every moment.

   They are found in the model rather than listed: the self-lit triangles of a plain INTACT
   run (the furnaces and the approach lights are flipbooks, drawn in a run of their own),
   grouped by height into one block per gap. They are then moved to the end of that run,
   bottom block first, which changes no triangle and no picture, so the draw can hand each
   block to draw_mesh as a run of its own and dim the ones the engine has not lit
   (ebld_gauge_lit). A model with no such column, or one whose blocks cannot be told apart,
   keeps its triangles in place and draws as before. */
/* An unlit block's colour, a share of its lit one: a dark lamp rather than none, as the
   1995 column keeps its unlit bands in a dull tan. */
#define EBLD_GAUGE_OFF 0.22f
/* The last opaque draw of a gauge, for the `gaugedump` verb: which refinery, its stage,
   how many of how many blocks it lit (-1: the model's own look), and draws since. */
struct EbldGaugeSeen { int stage = -1, lit = -1, n = 0; long drawn = 0; };
extern std::map<int, EbldGaugeSeen> g_ebldGaugeSeen;    /* by object id */
void ebld_gauge_prepare(EbldModel& M, PackMesh& pm);

int ebld_gauge_lit(const SimObject& o, int n);

bool ebld_attach_one(size_t mI, int pth, const std::set<std::string>& ownLook);

inline bool ebld_decodes_let_go_switch(void);   /* (below, with livery_copies_release) */
static void ebld_async_drop(void);              /* (below, with ebld_resident_load) */
static bool ebld_decodes_may_let_go(void);
void ebld_attach(void);

/* ================================================================================
 * RESIDENCY. A model's textures go to the card the first time it is drawn in a pack, not
 * when the pack loads: all twenty-five models together are over 400 MB of texture, and a
 * mission shows a handful of them. And in two halves: the whole model's with its first
 * draw, the cut's, the damage's, the overlays' and the glows' (`all`) with the first draw
 * of one of its buildings that has been hit, which in most missions is few of them. Read back out of the file (EbldTex), which must still
 * be the file that was checked (the same size); uploaded with the bleed, filter note and
 * REPEAT wrap a fixed cartridge texture gets; given its skirmish liveries if the pack's
 * have already been built. Called from the draws, where the GL context is current. A
 * model whose file cannot be read back is detached, and the cartridge draws its type.
 * ============================================================================== */
/* A remastered texture with its mipmap chain (gl_upload_mips), the bleed and wrap a
   cartridge texture gets, trilinear. It stays out of the bilinear switch's register: the
   switch would take its chain away. */
/* THE SAME PICTURE GOES ON THE CARD ONCE. A tree clump's file carries its member trees'
   own atlases (compose_clump.py copies each look's sheets in), byte for byte the trees'
   files' ones, and drawn from a copy each those were a second copy of every member's
   sheets on the card (on GDI 1, 52.8 MB of remastered textures became 126.4 MB). So a
   tree's or a clump's texture whose compressed pixels and upload are identical to one
   already on the card for the pack now loaded takes that card texture instead of making
   its own. Only a plain texture of a tree or a clump is shared (no house paint and no
   building-service frames: those are rebuilt per model, liveries and all). The key is
   the stream's FNV-1a hash with its size, its dimensions and its kind of upload; a hit is
   checked against the owner's size too. The table lives as long as the pack (ebld_attach
   empties it), and g_ebldShareRefs counts the slots holding each shared name, so a
   rolled-back preparation (ebld_prepare_restore_texture) deletes a name only when its
   last holder goes. --noebldshare is the A/B: every file its own copies. */
struct EbldShared { GLuint gl; int w, h; bool mips; };
extern std::unordered_map<uint64_t, EbldShared> g_ebldShare;
extern std::map<GLuint, int> g_ebldShareRefs;
extern bool g_ebldShareOn;
extern long g_ebldShareHits;
extern int64_t g_ebldShareSaved;   /* bytes, so 64 bits wide, as g_ebldResidentBytes */
static bool ebld_share_type(const char* t)
{
    return t && t[0] == 'T' && ((t[1] >= '0' && t[1] <= '9') || ebld_packless_type(t));
}
uint64_t ebld_share_key(const std::vector<unsigned char>& c, const EbldTex& T, bool mips);
static void ebld_share_reset(void)
{
    g_ebldShare.clear();
    g_ebldShareRefs.clear();
    g_ebldShareHits = g_ebldShareSaved = 0;
}

GLuint ebld_upload_cover(std::vector<unsigned char> px, int w, int h, bool bled);

/* Texture t's specular map as RGBA for the card (red, green, the map's upright sheen, the
   texture's own alpha from `rgba`), or false when it has none. */
/* (the same from the records alone, for the worker below, which never reads a model) */
bool ebld_spec_pixels_rec(const EbldSpecRec& R, const EbldSpecRec& S,
                                 const std::string& specPath, int w, int h,
                                 const std::vector<unsigned char>& rgba,
                                 std::vector<unsigned char>& out);
static bool ebld_spec_pixels(const EbldModel& M, size_t t, const std::vector<unsigned char>& rgba,
                             std::vector<unsigned char>& out)
{
    if (!M.hasSpec || t >= M.spec.size() || M.spec[t].from < 0) return false;
    return ebld_spec_pixels_rec(M.spec[t], M.spec[M.spec[t].from], M.specPath, M.tex[t].w,
                                M.tex[t].h, rgba, out);
}

bool ebld_inflate_texture(FILE* file, const EbldTex& T,
                                 std::vector<unsigned char>& rgba,
                                 std::vector<unsigned char>& nod,
                                 std::vector<unsigned char>& mask,
                                 bool keepNod = true);
/* TWO RED ALERT STRUCTURES PAINTED DARKER THAN THE REST. The lab's paint pulls every flat
   face toward its building's own reference light, and the Dog Kennel's (0.554: dark planks
   and posts) and the Allied Barracks' olive canvas sit well under the others' (0.65 to
   0.68). In the game the kennel read as a dark lump beside every other building, and the
   tents' shaded walls and roof hollows went nearly black (22 of 255 on the south wall).
   Their paint is lifted as it is loaded, by a gamma under one, so the dark canvas and
   planks come up most and the lit faces only a little; the light, the shadows and the
   normals stay the game's as for every other building. 1 for every other type. */
static float ebld_ra_paint_lift(const std::string& type)
{
    if (!g_raModule) return 1.0f;
    if (type == "KENN") return 0.74f;
    if (type == "TENT") return 0.66f;
    return 1.0f;
}
void ebld_lift_paint(std::vector<unsigned char>& px, float gamma);

/* THE COPIES A HOUSE TEXTURE KEEPS FOR ITS LIVERIES, let go once nothing can read them.
   A painted texture keeps its GDI decode, its player-colour mask and its faction texels in
   system memory only so that its seats' liveries can be painted from them (livery_build_one
   is their one reader), and livery_build_range has just painted every colour in the match.
   Tiberian Dawn's colours are settled when the match starts, so nothing paints this
   texture again; a mission without liveries (a campaign, --noteamcolours) never reads them
   at all. A 2048 atlas keeps 20 MB this way: 238 MB for the standing stage of all 25
   Tiberian Dawn structures and 738 MB for every stage, all of it held in memory with
   nothing left to read it. The editor paints a house when it is added, so it keeps them,
   and so does a texture uploaded before the match's liveries were first built.

   RED ALERT paints a colour the first time it is seen (ebld_ra_ready, evhc_ra_ready), and a
   colour can arrive in the middle of a mission: a player whose army comes in by transport
   after the first tick, a reinforcement team of a country that had nothing on the map. So
   its textures KEEP their decodes, and that colour is painted from them at once. Letting
   them go would hold about 400 MB less on the first Allied mission, but a colour first
   seen afterwards then has each texture decoded again before it is painted: measured on
   a Soviet mission whose player arrives by transport, the frame that paints the player's
   colour on the standing base took about 1.25 s instead of about 0.55 s. So the buildings
   let their decodes go only when the game is short of memory and calls
   ebld_decodes_let_go (below), where a longer pause beats running out. Then a texture
   lets go once every colour on the map has its livery, and a colour first seen later has
   the texture decoded again from its file (ebld_redecode_painted) by the same function
   that decoded it for its upload, so it is painted from the same texels; the decode is
   let go again once that colour is painted. A vehicle's texture keeps its decodes either
   way.

   The pictures are the same either way: OPENCNC3D_LIVERY_COPIES_RELEASE=0 keeps them in
   both games, for an A/B; OPENCNC3D_EBLD_DECODES_LET_GO=1 lets Red Alert's go from the
   start of every mission, as when memory is short; OPENCNC3D_EBLD_REDECODE_CHECK=1 keeps
   them and decodes each Red Alert building texture again beside them, printing
   REDECODE|textures=N|mismatch=M; and OPENCNC3D_EBLD_REDECODE_ALL=1 lets them go before
   any livery is painted, so every Red Alert building livery is painted from a decode made
   again. */
static bool ebld_redecode_switch(const char* name)
{
    const char* v = getenv(name);
    return v && v[0] && strcmp(v, "0");
}
inline bool ebld_redecode_check_on(void)
{
    static const bool on = ebld_redecode_switch("OPENCNC3D_EBLD_REDECODE_CHECK");
    return on;
}
inline bool ebld_redecode_all_on(void)
{
    static const bool on = ebld_redecode_switch("OPENCNC3D_EBLD_REDECODE_ALL");
    return on && !ebld_redecode_check_on();
}
/* Whether a mission starts with its buildings letting their decodes go (g_ebldLetGo):
   OPENCNC3D_EBLD_DECODES_LET_GO=1, or the every-livery-from-a-decode-made-again test */
inline bool ebld_decodes_let_go_switch(void)
{
    static const bool on = ebld_redecode_switch("OPENCNC3D_EBLD_DECODES_LET_GO")
                           || ebld_redecode_all_on();
    return on;
}
/* Whether this run may let Red Alert's building decodes go at all: never in the editor,
   which paints a house when one is added; never with OPENCNC3D_LIVERY_COPIES_RELEASE=0;
   never while OPENCNC3D_EBLD_REDECODE_CHECK=1 compares them */
static bool ebld_decodes_may_let_go(void)
{
    return g_raModule && !g_editOn && mesh_perf_switch("OPENCNC3D_LIVERY_COPIES_RELEASE")
           && !ebld_redecode_check_on();
}
void livery_copies_let_go(PackTex& pt);

void ebld_decodes_let_go(const char* why);

/* ONE TEXTURE'S DECODES OUT OF ITS FILE, for its upload (ebld_resident_load) and again for
   a texture whose decodes were let go (ebld_redecode_painted): the colour look into rgba,
   which the caller sizes, the faction look into nod when the texture has one, and its
   paint mask into mask, read at the texture's offset in `file` (inflated, or raw in an old
   file) and lifted by its type's paint gamma (ebld_ra_paint_lift). Both decodes come out
   of this one function, which is what makes the second one the first one's bytes. The
   second has no use for the faction look and passes keepNod false: nod stays empty and the
   other two are the same bytes. */
bool ebld_decode_texture_of(const EbldTex& T, const std::string& type, FILE* file,
                                   std::vector<unsigned char>& rgba,
                                   std::vector<unsigned char>& nod,
                                   std::vector<unsigned char>& mask,
                                   bool keepNod = true);
static bool ebld_decode_texture(const EbldModel& M, size_t t, FILE* file,
                                std::vector<unsigned char>& rgba,
                                std::vector<unsigned char>& nod,
                                std::vector<unsigned char>& mask,
                                bool keepNod = true)
{
    return ebld_decode_texture_of(M.tex[t], M.type, file, rgba, nod, mask, keepNod);
}
/* g_ebld's index of a model held in it, -1 for any other */
static int ebld_model_index(const EbldModel& M)
{
    if (g_ebld.empty()) return -1;
    const uintptr_t at = (uintptr_t)&M, first = (uintptr_t)g_ebld.data();
    if (at < first) return -1;
    const size_t k = (size_t)(at - first) / sizeof(EbldModel);
    return k < g_ebld.size() && &g_ebld[k] == &M ? (int)k : -1;
}
bool ebld_redecode_into(const PackTex& tx, std::vector<unsigned char>& gdi,
                               std::vector<unsigned char>& mask);
/* (OPENCNC3D_EBLD_REDECODE_CHECK=1) a Red Alert building texture's kept decodes against a
   second decode of its file, byte for byte; the running totals since the process started
   are printed on every REDECODE line and kept in the memory ledger */
extern unsigned g_ebldRedecodeChecked, g_ebldRedecodeMismatch;
void ebld_redecode_check(const PackTex& pt);

bool ebld_resident(EbldModel& M, bool all = false, size_t maxTextures = (size_t)-1,
                          size_t onlyTexture = (size_t)-1, uint64_t wantedTextures = ~uint64_t(0));
/* A partially resident model may already have the single texture requested by a
   scorch-only draw. Readiness belongs to that slot, not the whole damage atlas. */
inline int ebld_texture_ready_mode() {
    static const int mode=[](){const char* p=getenv("OPENCNC3D_RESIDENT_TEXTURE_READY");
        return !p?1:!strcmp(p,"0")?0:!strcmp(p,"verify")?2:1;}();return mode;
}
extern unsigned long long g_ebldTextureReadyHits,g_ebldTextureReadyVerified,g_ebldTextureReadyBad;
static void ebld_texture_ready_dump() {
    printf("EBLDTEXTUREREADY|hits=%llu|verified=%llu|bad=%llu\n",g_ebldTextureReadyHits,
        g_ebldTextureReadyVerified,g_ebldTextureReadyBad);
}
/* The upload itself: ebld_resident, below it, is the one entry and catches a refusal. */
/* ---- A TEXTURE'S CPU WORK, OFF THE FRAME ----------------------------------------------
   Putting a remastered building's texture on the card is almost all CPU work: inflating it
   from its file (a 2048 atlas, about 35 ms), Red Alert's faction look painted from its
   mask (about 10 ms), its specular map, and each house colour's livery painted and bled
   (about 14 ms a colour, six colours in an eight-player skirmish). The GL calls that follow
   take about half a millisecond each. Done in one frame, a refinery's two atlases were a
   freeze of a fifth of a second, and a mission played in another mode met every type that
   had appeared since it started in the one frame that switched to Enhanced (0.7 s measured
   on a Red Alert skirmish after two and a half minutes in Classic).

   So the preparation (ebld_prepare.h) hands that work to a worker thread, one texture at a
   time, while the game plays: the worker runs the very functions the frame would run
   (ebld_decode_texture_of, livery_recolour, ebld_spec_pixels_rec, fx_bleed_rgba) on copies
   of the records they read, and the frame that then puts the texture on the card takes its
   results in place of computing them (ebld_async_take below, and livery_build_one through
   g_liveryPre). The same bytes reach the same GL calls; only the frame they are paid in
   moves. The worker reads no model and no global the frame writes: everything it needs is
   copied into its job, and a job whose model or file changed meanwhile is thrown away.
   OPENCNC3D_EBLD_ASYNC=0 turns it off, for an A/B. */
struct EbldAsyncJob {
    bool ahead = false;                         /* one of ebld_ahead.h's, joined and not polled */
    /* what the worker reads, copied on the main thread */
    unsigned generation = 0;
    int model = -1;
    size_t texture = 0;
    std::string path, type, specPath;
    long fileSize = 0;
    EbldTex T = {};
    bool spec = false;
    EbldSpecRec specR, specS;
    bool faction = false;                       /* Red Alert: the faction look from the mask */
    bool colours[LIVERY_COUNT] = {};            /* the liveries to paint, masked rule */
    /* what it makes */
    bool ok = false, nodDone = false, specDone = false;
    std::vector<unsigned char> rgba, nod, mask, nodPainted, specPx;
    std::vector<unsigned char> livery[LIVERY_COUNT];
    long liveryPx[LIVERY_COUNT] = {};
    double ms = 0.0;
};
extern SDL_Thread* g_ebldAsyncThread;
extern SDL_atomic_t g_ebldAsyncDone;
extern EbldAsyncJob* g_ebldAsyncJob;    /* owned here; the worker's while it runs */
static bool ebld_async_on(void)
{
    return mesh_perf_switch("OPENCNC3D_EBLD_ASYNC");
}
int SDLCALL ebld_async_run(void* data);
EbldAsyncJob* ebld_async_finished(void);
static void ebld_async_drop(void)
{
    if (g_ebldAsyncThread) { SDL_WaitThread(g_ebldAsyncThread, NULL); g_ebldAsyncThread = NULL; }
    delete g_ebldAsyncJob;
    g_ebldAsyncJob = NULL;
}
/* Whether the finished job is this model's texture t, as the model and its file are now. */
static bool ebld_async_matches(const EbldAsyncJob* J, const EbldModel& M, size_t t)
{
    return J && J->ok && J->generation == g_ebldPrepareGeneration
        && J->model >= 0 && (size_t)J->model < g_ebld.size() && &g_ebld[(size_t)J->model] == &M
        && J->texture == t && t < M.tex.size() && J->path == M.path
        && J->fileSize == M.fileSize && J->T.off == M.tex[t].off && J->T.csize == M.tex[t].csize
        && J->T.w == M.tex[t].w && J->T.h == M.tex[t].h;
}
/* ebld_resident_load's hand on the worker's results for texture t of M: the finished job
   if it is that texture's, taken out of the slot (the caller deletes it), NULL otherwise. */
static EbldAsyncJob* ebld_ahead_take(const EbldModel& M, size_t t);   /* ebld_ahead.h */
static EbldAsyncJob* ebld_async_take(const EbldModel& M, size_t t)
{
    if (EbldAsyncJob* ready = ebld_ahead_take(M, t)) return ready;
    EbldAsyncJob* J = ebld_async_finished();
    if (!ebld_async_matches(J, M, t)) return NULL;
    g_ebldAsyncJob = NULL;
    return J;
}

bool ebld_resident_load(EbldModel& M, bool all, size_t maxTextures,
                               size_t onlyTexture, uint64_t wantedTextures);

static bool ebld_resident_stage(EbldModel& model, int stage)
{
    if (!ebld_stage_residency_enabled(model)) return ebld_resident(model, true);
    return ebld_resident(model, true, (size_t)-1, (size_t)-1,
                         ebld_texture_mask_for_stage(model, stage));
}

/* ---- the rule ---------------------------------------------------------------------- */
static bool ebld_rule_now(void) { return g_ebldOn && g_fx.enabled; }

bool ebld_cut_ok(const EbldModel& M);

int ebld_model_of_scan(const char* type);
/* AND ASKED ONCE PER TYPE PER FRAME. Every pass asks again for every building, tree and
   rock it draws, two to four times an object through the readiness checks, and each ask
   walks the whole model list comparing names. The answer is kept for the frame under the
   type's name, and the whole memo is dropped when anything it reads could have moved: a
   new frame, a model read or attached (the list's size, the pack serial, the resolve
   generation, which the detaching paths bump), a pack's meshes, types or files, the rule
   or the module. The first ask of a frame always walks, so a type read at first sight is
   read exactly when it was. OPENCNC3D_RESOLVE_MEMO=0 walks every time;
   OPENCNC3D_RESOLVE_VERIFY=1 walks anyway and stops the program if the two disagree. */
extern unsigned long g_ebldResolveHits, g_ebldResolveScans;
int ebld_model_of(const char* type);

int ebld_model_ahead(const char* type);

/* RED ALERT'S CIVILIAN BUILDINGS ARE TIBERIAN DAWN'S. The houses, farms and the oil pump
   (V01 to V19), the hospital, the bio lab and the technology center are the same 1995
   pictures in both games, and the Red Alert lab reuses OpenCNC3D's approved remasters of
   them (tools/ra3d/stage-reuse.py copies the files into ra3d/ebld). Those files carry all
   three stages, and under Red Alert they play them exactly as Tiberian Dawn does: worn
   chip by chip, broken at half strength, blown apart and sunk over their scorch when they
   die (ebld_step, ebld_draw). Red Alert's own structures do the same where their files
   carry their stages (ebld_ra_staged); an intact-only one keeps its 1996 states. */
static bool ebld_ra_civil(const char* t)
{
    if (!t) return false;
    if (t[0] == 'V' && t[1] >= '0' && t[1] <= '9' && t[2] >= '0' && t[2] <= '9' && !t[3])
        return true;
    return !strcmp(t, "BIO") || !strcmp(t, "HOSP") || !strcmp(t, "MISS");
}
static int etree_stage_model(const SimObject& o, int k);
const EbldBld* ebld_find(const SimObject& o);
/* RED ALERT'S OWN STRUCTURES WITH THEIR STAGES. A Red Alert structure's file is either the
   approved standing model alone (intact only: it stands whole at every strength, and its
   1996 states play the rest) or the model with its stages, baked from the Red Alert lab as
   Tiberian Dawn's structures are (tools/ra3d/bake-structures.py). A staged file plays them
   exactly as a reused civilian building does: worn chip by chip from the side it is hit
   on, broken at half strength, blown apart and sunk over its scorch when it dies, its own
   emitters burning and smoking in their stage. */
static bool ebld_ra_staged(const SimObject& o)
{
    if (!g_raModule || o.kind != K_BUILDING || ebld_ra_civil(o.type)) return false;
    const int m = ebld_model_of(o.type);
    return m >= 0 && g_ebld[m].nset >= 2;
}
/* Keep the approved standing model through damage until a reviewed damage model is
   available. Construction, sale and an open factory door use the engine animation, unless
   the model's placement or its own door plays them. A civilian building's model and a
   staged structure's (ebld_ra_staged) are the building's at every strength; a reused tree
   (ebld_terr.h) is drawn whole, burning or as its charred snag, while its type has the
   stage. */
static bool eplc_owns(const SimObject& o);
static bool eplc_has_type(const char* type);
static bool ra3d_prop_claims(const SimObject& o);   /* (ra3d_props_mod.h) */
static bool ra3d_ore_mine_claims(const SimObject& o);   /* (ra3d_ore_mod.h) */
static bool ra3d_props_on(void);
static float ra3d_prop_phase(const SimObject& o, const EbldClip& C);
static bool ra3d_mine_hidden(const SimObject& o);
bool ebld_ra_ready(const SimObject& o);

/* ---- Red Alert's driven clips ------------------------------------------------------------
   THE MOTION THE 1996 GAME DRAWS FROM A BUILDING'S STATE, played on the model's own clip.
   Red Alert's engine runs each structure's moving picture from its BState (bdata.cpp's
   _anims rows: the Missile Silo's cover opening, held and closing, the Tesla Coil's charge,
   the Construction Yard's crane while it builds) or from its door (the War Factory's, its
   Door_Stage), and the dump reports both (doing=, dostage=, door=). A model whose type has a
   row here has its intact clip (remaster.json `anim`) played by that state instead of on
   its own clock, and its cut's clip (the damaged model's, frame for frame the intact one's)
   with it. A model without a clip keeps its 1996 state where the row says so (the War
   Factory's open door is its card) and is otherwise still.

   Four kinds:
     DOOR   out as far as the engine's door stage says (0 shut to stages-1 open)
     RAMP   out while the engine's state is one of `on`, back otherwise
     STAGE  out as far as its anim's stage says while the state is `on[0]`, back otherwise
     CYCLE  loops while the state is `on[0]`, and finishes its loop to rest when it ends
     CHARGE the Tesla Coil's charge, which BState does not carry: Charging_AI counts the
            stage 0 to 9 at rate 3 while it charges and stops it on 9 once charged, when
            Shape_Number draws the held frame 3 instead; 0 when it lets go
     FIRED  plays once from the tick the player fires the special it serves (`mission` names
            it), at the 1996 anim's rate (`out` ticks a frame): the 1996 game never starts
            the Iron Curtain's ACTIVE anim, so its sphere is played when the curtain is used,
            a choice of ours
     ANIM   follows an anim of the engine's own laid on the building (the Allied Tech
            Center's launch doors are SPUTDOOR's frames): its stage, scaled to the clip, and
            the anim's 1996 card stands down while the model plays it (ra3d_anim_card)
   The first three move at the 1996 anim's own speed (ticks out, ticks back), eased between
   ticks; where the clip lies is read from the clip itself (ebld_ra_drive_prepare): the
   frames before anything moves, the frames it is fully out, and, if it comes back by
   itself (an open-held-shut clip), the frames of its return.
   A CLIP OF THE 1996 PICTURES instead (the Red Alert lab's clip_rm.py: one frame per frame of
   the building's own 1996 animation, as many as its _anims rows draw, `sprites`) shows the
   very frame the 1996 game draws: the building's stage, which the engine keeps as the frame
   number itself (BuildingClass::Shape_Number; the War Factory's door: the door stage), frame 0
   at rest. Which of the two a file is,
   is told by its frame count. */
enum { ERD_DOOR = 1, ERD_RAMP, ERD_STAGE, ERD_CYCLE, ERD_ANIM, ERD_CHARGE, ERD_FIRED };
struct EbldRaDrive {
    const char* type;
    int kind;
    int on[2];            /* the BStates it is out in (-1 none); RAMP: also by mission */
    const char* mission;  /* RAMP: out while the building is on this mission */
    int out, back;        /* ticks from rest to fully out, and back */
    /* THE 1996 PICTURES: how many frames the building's own animation has (its _anims rows,
       0 none) */
    int sprites;
    const char* anim;     /* ANIM: the engine's anim it follows */
    /* A FLASH, not a motion: a glow or a light that the 1996 game switches frame by frame,
       which a clip of the 1996 pictures shows frame for frame. A motion (a door, a cover,
       an arm, a crane) is always played by time, one clip frame after another and blended
       between them as the picture is drawn, over the 1996 motion's own duration. */
    bool flash;
};
extern const EbldRaDrive RA_DRIVE[10];
/* Whether a model's driven clip is a motion played by time (not a flash). */
static bool ebld_ra_motion(const EbldModel& M)
{
    return g_raModule && M.raDrive >= 0 && M.clipIntact >= 0 && !RA_DRIVE[M.raDrive].flash;
}
static int ebld_ra_drive_row(const char* type)
{
    for (size_t i = 0; i < sizeof RA_DRIVE / sizeof RA_DRIVE[0]; i++)
        if (!strcmp(RA_DRIVE[i].type, type)) return (int)i;
    return -1;
}
float ebld_ra_drive_dist(const EbldClip& C, int f);
void ebld_ra_drive_step(EbldBld& E, const EbldModel& M, const SimObject& o);
float ebld_ra_drive_frame(const EbldBld& E, const EbldModel& M, float alpha);

bool ebld_ra_anim_played(const EfxAnim& an);

float ebld_ra_clip_at(const EbldModel& M, const SimObject& o);

/* THE OBJECTS WHOSE STAGES THIS FILE PLAYS UNDER RED ALERT, at their death
   (ebld_claims_death) and with their fires (ebld_anims_filter): a civilian building with a
   reused model, a structure with its stages (ebld_ra_staged), and a reused tree. */
static bool ebld_ra_stages(const SimObject& o)
{
    if (!g_raModule) return false;
    if (o.kind == K_BUILDING)
        return ebld_ra_civil(o.type) ? ebld_model_of(o.type) >= 0 : ebld_ra_staged(o);
    if (o.kind == K_TERRAIN) return eterr_tree_claims(o);
    return false;
}
/* AND THE ONES IT KEEPS AN ENTRY FOR ON THE TICK (ebld_step): those, and a structure whose
   standing model carries emitters of its own (its idle smoke) or a clip its state drives
   (RA_DRIVE). An intact-only structure without either has none, and stays as it was. */
static bool ebld_ra_entry(const SimObject& o)
{
    if (ebld_ra_stages(o)) return true;
    if (!g_raModule || o.kind != K_BUILDING || ebld_ra_civil(o.type)) return false;
    const int m = ebld_model_of(o.type);
    return m >= 0 && (!g_ebld[m].emit.empty() || (g_ebld[m].raDrive >= 0 && g_ebld[m].clipIntact >= 0));
}

/* WHETHER RED ALERT'S 1996 PICTURE OF THIS OBJECT STANDS DOWN (ra3d_sprites_mod.h): while
   its model draws it, and for a civilian building or a staged structure also while it is
   in pieces, wrecked or sinking, which ebld_draw draws from its entry. */
static bool ebld_ra_owns(const SimObject& o)
{
    if (ebld_ra_ready(o)) return true;
    if (!g_raModule || o.kind != K_BUILDING || !(ebld_ra_civil(o.type) || ebld_ra_staged(o)))
        return false;
    const EbldBld* E = ebld_find(o);
    return E && (E->stage != EB_INTACT || E->deathClaimed);
}

/* Selection and action cursors follow the displayed intact geometry. */
static int ebld_ra_pick_mesh(const SimObject& o)
{
    if (!ebld_ra_ready(o)) return -1;
    const int m = ebld_model_of(o.type);
    return m >= 0 ? g_ebld[m].mesh[EBM_INTACT] : -1;
}

/* Whether the cartridge's per-building emitter rows stand down for this model: the
   healthy arm (0) or the damaged arm (1). A full model replaces both with its own. An
   intact-only model replaces an arm only where it carries emitters of that state of its
   own (the Advanced Power Plant's steam stands in for the cartridge's coolant bubbles);
   otherwise the cartridge's smoke and fire are still how its damage reads. */
static bool ebld_replaces_arm(const EbldModel& M, int arm)
{
    return M.nset >= 2 || M.emitState[arm & 1];
}

const EbldBld* ebld_find(const SimObject& o);
void ebld_emit_reset(EbldBld& E, const EbldModel& M);
/* The authored art set's choice for an object (model3d_mod.h, included after this file). */
static int object_model3d(const SimObject& o);
/* Whether this system is what the building is drawn and animated by right now: the
   cartridge's per-building emitter rows ask, and stand down when it is.
   A HURT BUILDING WITH NO ENTRY YET IS STILL THE CARTRIDGE'S. Entries are made on the
   tick edge only, so between Enhanced being switched on and the next tick (for as long
   as the game stays paused, when it is switched from the options) a building already
   below full strength has none, and this system cannot say what it looks like. The draw
   (ebld_draw_object) hands it to the cartridge's damaged model for those frames, and
   this answer agrees with it, so the cartridge's overlay and smoke go with it. */
static bool ebld_active(const SimObject& o)
{
    if (g_raModule) return false;
    if (o.kind != K_BUILDING || g_ebld.empty() || !ebld_rule_now()
        || ebld_model_of(o.type) < 0 || object_model3d(o) >= 0)
        return false;
    return o.str >= o.maxstr || ebld_find(o) != NULL;
}

/* The cartridge's emitter rows ask this, per arm (0 healthy, 1 damaged): whether this
   system has the building AND its model replaces that arm (ebld_replaces_arm). */
static bool ebld_arm_stands_down(const SimObject& o, int arm)
{
    if (!ebld_active(o)) return false;
    const int m = ebld_model_of(o.type);
    return m >= 0 && ebld_replaces_arm(g_ebld[m], arm);
}

/* THIS BUILDING'S ENTRY, handling a recycled heap slot. An entry belongs to the object
   that made it only while the type and the origin cell agree, and a wreck belongs to a
   dead building only: the same slot showing a live building of the same type on the
   same cell is a new building put down where the old one died. A wreck in a slot that
   has moved on keeps going under a key of its own; anything else is simply dropped. */
void ebld_entry_init(EbldBld& E, int m, const char* type, int cx, int cy, float wx,
                            float wz, int fw, int fh);
EbldBld* ebld_entry(const SimObject& o, bool create);

/* THE DEATH IS OBSERVED IN THE PER-TICK PARSE, where the death shed and the old shatter
   observe it, and the decision is LATCHED there: once this answers yes, the building's
   collapse belongs to this system whatever the Enhanced switch does next, so toggling
   it mid-collapse cannot leave the building drawn by both or by neither. The collapse
   itself happens on the tick edge (ebld_step), where the frame number is current. A
   building going up or being sold when it dies keeps the old shatter: what is standing
   then is the cartridge's half-built shell, not this model. */
/* THE DEATH'S JOLT, in footprint cells: the lab's own number for a remastered building
   whose file carries it (the lab sizes it by the cartridge model's larger extent, which is
   not always the engine's footprint), else `own`, the footprint's. Asked where the death is
   observed, for a death this system has claimed. */
static float ebld_death_cells(const SimObject& o, float own)
{
    const int m = ebld_model_of(o.type);
    return (m >= 0 && g_ebld[m].boomShake > 0.0f) ? g_ebld[m].boomShake : own;
}

/* ---- small rotation helpers, quaternions (w, x, y, z) ------------------------------ */
static void eb_qmat(const float* q, float* R)
{
    const float w = q[0], x = q[1], y = q[2], z = q[3];
    R[0] = 1.0f - 2.0f * (y * y + z * z); R[1] = 2.0f * (x * y - w * z); R[2] = 2.0f * (x * z + w * y);
    R[3] = 2.0f * (x * y + w * z); R[4] = 1.0f - 2.0f * (x * x + z * z); R[5] = 2.0f * (y * z - w * x);
    R[6] = 2.0f * (x * z - w * y); R[7] = 2.0f * (y * z + w * x); R[8] = 1.0f - 2.0f * (x * x + y * y);
}
static void eb_qnorm(float* q)
{
    const float L = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (L < 1e-8f) { q[0] = 1.0f; q[1] = q[2] = q[3] = 0.0f; return; }
    for (int i = 0; i < 4; i++) q[i] /= L;
}
void eb_qspin(float* q, const float* w, float h);
static void eb_mulv(const float* R, const float* v, float* o)
{
    o[0] = R[0] * v[0] + R[1] * v[1] + R[2] * v[2];
    o[1] = R[3] * v[0] + R[4] * v[1] + R[5] * v[2];
    o[2] = R[6] * v[0] + R[7] * v[1] + R[8] * v[2];
}
static void eb_cross(const float* a, const float* b, float* o)
{
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}
/* A random fraction 0..1 from one byte of a hash, as the contract's r. */
static float eb_r(unsigned h, int byte) { return (float)((h >> (8 * byte)) & 0xFFu) / 255.0f; }

/* A piece's rest pose: exactly where draw_mesh puts it when the whole building is drawn
   at its anchor, so a piece that starts moving does not jump. */
static void ebld_rest_pos(const EbldBld& E, const EbldPiece& P, float* p)
{
    p[0] = E.wx + P.c[0] * MODEL_SCALE;
    p[1] = E.ground + P.c[1] * MODEL_SCALE;
    p[2] = E.wz + P.c[2] * MODEL_SCALE;
}
void ebld_body_at(EbldBody& B, const float* p, const float* q);

void eb_matq(const float* R, float* q);

/* ---- a rigid placement in pack units: x -> R x + t ----------------------------------- */
struct EbXf { float R[9], t[3]; };
static void ebxf_id(EbXf& X)
{
    for (int i = 0; i < 9; i++) X.R[i] = (i % 4 == 0) ? 1.0f : 0.0f;
    X.t[0] = X.t[1] = X.t[2] = 0.0f;
}
EbXf ebxf_mul(const EbXf& A, const EbXf& B);
void ebxf_turn(EbXf& X, const float* c, const float* k, float ang);
/* As draw_mesh's 3x4 extra matrix. */
static void ebxf_mat(const EbXf& X, float* Mx)
{
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) Mx[i * 4 + j] = X.R[i * 3 + j];
        Mx[i * 4 + 3] = X.t[i];
    }
}

/* A ROTATION R ABOUT A PIVOT c as draw_mesh's 3x4 extra matrix (mesh units): v' = R(v - c)
   + c. The rotation is the right-handed one about the unit axis k by `ang` radians, in the
   pack frame, which has the viewer's axes (x east, y up, z south). */
static void ebld_pivot_matrix(const float* c, const float* k, float ang, float* Mx)
{
    EbXf X;
    ebxf_turn(X, c, k, ang);
    ebxf_mat(X, Mx);
}

float ebld_store_level(const char* house);
static float ebld_fill_level(const SimObject& o, const EbldMove& mv)
{
    const float f = ebld_store_level(o.house);
    return f < 0.0f ? mv.a[2] : f;
}

float ebld_move_angle(const EbldMove& mv, int face, float now);

bool ebld_move_pose(const EbldMove& mv, const SimObject& o, float* Mx, float* fillY,
                           float* seen);

int ebld_clip_frame(const EbldClip& C, float cartF, double idleT);
void ebld_clip_xf(const EbldClip& C, int f, int part, EbXf* X);
void ebld_clip_xf_at(const EbldClip& C, float at, int part, EbXf* X);
/* The idle clock of an object, seconds: the engine's, plus the object's own head start
   (EbldBld::idlePhase), so the sync'd bursts and the loop they ride stay together. */
static double ebld_idle_t(float now, float phase)
{
    return (double)now / 15.0 + (double)phase;
}
int ebld_clip_start(const EbldClip& C, float f0);
/* The tick of the damaged loop shown at `now`. */
static int ebld_clip_tick(const EbldClip& C, int i0, int damagedTick, float now)
{
    const double t = ((double)now - (double)damagedTick) / 15.0;
    long long i = (long long)i0 + (long long)floor(t * (double)C.fps);
    i %= (long long)C.frames;
    if (i < 0) i += C.frames;
    return (int)i;
}

/* ================================================================================
 * LOOPING MOTIONS (version 4). A standing piece that keeps moving once damaged, as a
 * broken mechanism does: the Construction Yard's boom sagging at its broken elbow and
 * trying to lift, the Weapons Factory's jammed door trying to close. The viewer's
 * loopValue, loopDelta and loopsApply, ported number for number (its hash included, in
 * double precision as it computes), and driven by the ticks since the damaged switch, so
 * the struggle is irregular yet the same on every run.
 * ============================================================================== */
static double eb_loophash(double s, double i)
{
    const double x = sin(s * 127.1 + i * 311.7) * 43758.5453;
    return x - floor(x);
}
float ebld_loop_value(const EbldMotion& m, double T, double seed, EbldLoopCache* c,
                             float* f, float* w, int* tryk);

/* The seconds a piece has been looping: from the damaged switch, or for a piece that
   loops in the held stage too, from the first hit. */
static double ebld_loop_T(const EbldBld& E, const EbldModel& M, int k, float now)
{
    const int t0 = (M.px[k].flags & EBQ_LOOPHELD) ? E.heldTick : E.damagedTick;
    return ((double)now - (double)t0) / 15.0;
}
/* Whether a piece's loops are playing in this stage. */
static bool ebld_loops_now(const EbldBld& E, const EbldModel& M, int k)
{
    const int fl = M.px[k].flags;
    if (!(fl & EBQ_LOOP)) return false;
    return E.stage == EB_DAMAGED || (E.stage == EB_HELD && (fl & EBQ_LOOPHELD));
}
EbXf ebld_loop_own(const EbldBld& E, const EbldModel& M, int k, float now);
/* The piece's loops and, after them, those of the pieces carrying it. */
static EbXf ebld_loop_chain(const EbldBld& E, const EbldModel& M, int k, float now, int depth)
{
    EbXf X = ebld_loop_own(E, M, k, now);
    const int p = M.px[k].parent;
    if (p >= 0 && depth < 8 && ebld_loops_now(E, M, p))
        X = ebxf_mul(ebld_loop_chain(E, M, p, now, depth + 1), X);
    return X;
}
/* The turn of the turning part a piece rides: its own, else that of the piece whose loops
   carry it. -1: none. */
static int ebld_turn_of(const EbldModel& M, int k)
{
    for (int d = 0; k >= 0 && d < 8; d++) {
        if (M.px[k].spin >= 0) return M.px[k].spin;
        k = (M.px[k].flags & EBQ_LOOP) ? M.px[k].parent : -1;
    }
    return -1;
}

/* Whether a building's clips are a Hand of Nod's gate, which the engine has no state for:
   it opens for each soldier trained (hand_door_at), whatever stage the building is in. */
static bool ebld_hand_door(const EbldBld& E, const EbldModel& M)
{
    return M.clipIntact >= 0 && !M.clip[M.clipIntact].idle && E.kind == (int)K_BUILDING
        && !strcmp(E.type, "HAND");
}

bool ebld_gate_of(const EbldModel& M, float wx, float wz, float* x, float* z);
static bool ebld_hand_gate(const SimObject& b, float* x, float* z)
{
    if (g_raModule || !ebld_rule_now() || g_fx.dos_classic || object_model3d(b) >= 0)
        return false;
    const int m = ebld_model_of(b.type);
    return m >= 0 && ebld_gate_of(g_ebld[m], b.wx, b.wz, x, z);
}

/* ================================================================================
 * THE WEAPONS FACTORY'S DOOR. Its clips (version 6) are its door, and they follow the
 * engine's door rather than any clock: the frame the cartridge gives the door stage
 * (weap_door_frame, 0 shut to 59 open, back down as it closes), for the intact model's clip
 * and, once damaged, for the cut's (door_WEAP.py writes both on the cartridge's numbering).
 * At every strength: the cartridge's own frame freezes its door once the building is below
 * half, and the damaged remaster opens its door for every vehicle instead. A door piece with
 * loops of its own (the jammed lower panel trying to close) takes its part of the clip
 * AFTER its loops, so the door's travel carries it on down from wherever its struggle has
 * it and brings it back there, with no jump either way. Matrices on the CPU, as every clip.
 * ============================================================================== */
/* The door frame an object's clips show, -1: its clips are not a door. */
static float ebld_door_at(const SimObject& o)
{
    if (g_raModule || o.kind != K_BUILDING || strcmp(o.type, "WEAP")) return -1.0f;
    return weap_door_frame(o);
}
/* Whether a cut piece rides the damaged door now. */
static bool ebld_door_piece(const EbldBld& E, const EbldModel& M, int k)
{
    return E.doorF >= 0.0f && E.stage == EB_DAMAGED && M.clipCut >= 0
        && k >= 0 && k < (int)M.clipPart.size() && M.clipPart[k] >= 0;
}
/* Whether a damaged door piece is also moved by loops of its own (the dump calls it one). */
static bool ebld_door_loops(const EbldBld& E, const EbldModel& M, int k)
{
    return ebld_door_piece(E, M, k) && ebld_loops_now(E, M, k);
}

bool ebld_stand_xf(const EbldBld& E, const EbldModel& M, int k, float now, EbXf* out);
bool ebld_stand_moves(const EbldBld& E, const EbldModel& M, int k);
void ebld_stand_world(const EbldBld& E, const EbldModel& M, int k, float now,
                             float* p, float* R);
/* A body taking over a standing piece: where it stands and as it is turned. */
static void ebld_body_from_stand(EbldBld& E, const EbldModel& M, int k, float now,
                                 EbldBody& B, float* R)
{
    float p[3], q[4];
    ebld_stand_world(E, M, k, now, p, R);
    eb_matq(R, q);
    ebld_body_at(B, p, q);
}
/* ================================================================================
 * THE SOLVER. One engine tick of one body, in four substeps, in cells and seconds.
 *
 * The numbers are the viewer's physics: gravity -6 cells/s^2, restitution 0.2,
 * friction 0.6, linear damping 0.05/s, angular 0.3/s, speed capped at 6 cells/s, and a
 * sphere inertia I = size^2 / 6 for a unit mass. Contact is tested at every hull point
 * against the ground under it; the deepest penetration lifts the body out, and each
 * penetrating point takes a normal impulse and a Coulomb friction impulse.
 *
 * THREE ADDITIONS OF OURS, all there so that a piece can come to rest at all, which is
 * what lets it sleep and costs nothing afterwards:
 *   - an approach slower than 0.3 cells/s does not bounce. With 0.2 restitution on every
 *     contact, gravity's own 0.1 cells/s per substep comes back as a 0.02 cells/s hop
 *     forever, which is exactly the sleep threshold and so never passes it;
 *   - the impulses are ACCUMULATED over several passes of the contact set, the total at
 *     each point held at or above zero and its friction inside mu times that total.
 *     Applied once per point instead, a small chip's large inverse inertia turned each
 *     corner's correction into a spin the next corner had to undo, and MEASURED on the
 *     Power Plant's chips that left most of them rocking at 0.05 to 0.4 rad/s half a
 *     minute after they landed, never asleep;
 *   - a body in contact loses 2% of its spin per substep, the rolling resistance the
 *     viewer's own fallback solver uses, so a shard on its face stops rocking.
 *
 * WHAT THE GROUND IS. The terrain always; the top of the building's slab over its
 * footprint while the slab stands (the Power Plant's); and, for a model with the REST
 * flag, the standing building itself (ebld_support_at), except for a piece still in its
 * ghost moment, which passes through the building as it leaves its hole. A point that
 * went through a standing face during the substep is caught by it: the face may lie as
 * far above the point as the point fell.
 *
 * A BALL (the Hand of Nod's globe) touches the ground at one point, straight under its
 * centre at its radius, with a solid sphere's inertia, its own restitution and angular
 * damping, and the lab's ball friction, 0.7: so it rolls.
 * ============================================================================== */
struct EbldGround {
    bool  slab;                               /* the slab's top counts as ground */
    float x0, x1, z0, z1, top;                /* over this rectangle, at this height */
    const EbldSupport* sup;                   /* the standing building, or NULL */
    float ax, az, ay;                         /* its anchor and the terrain under it */
};
float ebld_ground_at(const EbldGround& G, float x, float z, float yq, bool support,
                            float* n, int* kind);
void ebld_ground_of(const EbldBld& E, const EbldModel& M, EbldGround& G);

void ebld_body_tick(EbldBody& B, const EbldPiece& P, const EbldPX* X,
                           const EbldGround& G);

/* ================================================================================
 * THE SEA (Red Alert: a building standing in the water, its file's EBP_SEA tail). A piece
 * that comes down on a water cell (evhc_cell_wet, the rule a ship's wreck follows) and not
 * on the building's own deck or slab goes in: a splash where it went in, and from then it
 * no longer bounces: it drifts on, slowing (sea_drag) and stopping turning (sea_spin), and
 * sinks at sea_sink until it is sea_depth under the surface, where it is gone (no longer
 * drawn). The surface is the water as the game draws it there: the sea is laid on the
 * terrain's corners, so it is the ground's height at the piece.
 * ================================================================================ */
bool evhc_cell_wet(float wx, float wz);
void ebld_sea_splash(const EbldModel& M, float x, float y, float z, unsigned key);
/* True while a building's kept state is run on for the ticks it was away (ebld_away_restore). */
extern bool g_ebldAwayRun;
void ebld_body_sea_in(const EbldBld& E, const EbldModel& M, EbldBody& B, const EbldPiece& P,
                             const EbldGround& G, int frame, long long key, int idx);
void ebld_body_sea_tick(const EbldBld& E, const EbldModel& M, EbldBody& B, const EbldPiece& P,
                               int frame, long long key, int idx);

/* ================================================================================
 * THE HIT DIRECTION. Nothing the engine exports says who hit a building, so the side
 * is inferred, deterministically and from this tick's dump only, in this order:
 *   a. a bullet that was in last tick's dump, is gone from this one, and was last seen
 *      near the building: the side it was on, or, if it was already inside the
 *      footprint, the reverse of its heading;
 *   b. something whose target cell is this building's target cell: its side, nearest
 *      first;
 *   c. an explosion born this tick near the building but not on its centre (splash);
 *   d. the side the last hit came from, and failing that the south, the camera's side.
 * ============================================================================== */
static int ebld_zone_of(float dx, float dz)
{
    const float a = atan2f(-dz, dx) / (EBLD_PI / 4.0f);
    int z = (int)floorf(a + 0.5f);
    z %= 8;
    if (z < 0) z += 8;
    return z;
}

struct EbldVanished { float x, z, d; int face, id; };

int ebld_hit_zone(const EbldBld& E, const SimObject& o, int k,
                         const std::vector<EfxBullet>& gone, const char** how);

int ebld_launch_chip(EbldBld& E, const EbldModel& M, int zone, int frame, int k,
                            unsigned key);

/* The longest a first-seen building's fallen pieces are run, silently, to come to rest:
   forty seconds of engine ticks. Measured, they are all asleep well inside it. */
enum { EBLD_SETTLE_TICKS = 600 };

float ebld_fill_y(const EbldBld& E, const EbldModel& M, float now, float* frac);

int ebld_enter_damaged(EbldBld& E, const EbldModel& M, int frame, long long lkey,
                              int mode);

bool ebld_in_local_view(const EbldBld& entry,const EbldModel& model,bool wreck);
void ebld_view_prune();
void ebld_enter_wrecked(EbldBld& E, const EbldModel& M, int frame, long long key);

/* The set the wreck's bodies belong to: the shards, or with no DESTROYED set the CUT
   pieces themselves. */
static int ebld_wreck_set(const EbldModel& M) { return M.nset == EBS_N ? EBS_DESTROYED : EBS_CUT; }

void ebld_settle(EbldBld& E, const EbldModel& M);

void ebld_reset_intact(EbldBld& E, const EbldModel& M, int frame);

void ebld_emit_frame(const EbldBld& E, const EbldModel& M, const EbldEmit& em,
                            float now, float* R, float* base);

void ebld_emit_one(const EbldBld& E, const EbldModel& M, const EbldEmit& em,
                          int ei, int n, int frame, unsigned key);

float ebld_emit_live(const EbldBld& E, const EbldModel& M, const EbldEmit& em, float t,
                            int frame);

/* THE LIGHTS the building emitters carry, gathered on the tick and lit per frame by the
   renderer's light pass (fx_gather_lights), which ranks them with the explosions'. */
struct EbldLight {
    float x, y, z, r, g, b, k, range, delay, ramp, live;
    int t0, flash;
    bool burst;
    int state;      /* the emitter's stage: 0 standing, 1 damaged, 2 destroyed */
};
extern std::vector<EbldLight> g_ebldLights;
float ebld_light_power(const EbldLight& L, float now);

void ebld_emit(EbldBld& E, const EbldModel& M, int frame, unsigned key);

bool eterr_preparation_cull_enabled(void);
bool eterr_object_off(const SimObject& o);
bool eterr_preparation_supported(const SimObject& o, int model, int pass);
bool eterr_preparation_bounds(const SimObject& o, int model, int pass,
                                      float lo[3], float hi[3]);
extern unsigned long long g_eterrPrepTests, g_eterrPrepCulled,
                          g_eterrPrepUnsupported;
bool ebld_draw_object(int mi, const SimObject& o, int pass);
extern std::set<int> g_etreeFire;            /* terrain heap ids the engine's fire is on */
extern bool g_etreeOn;                /* --notreefire */
static const float ETREE_SNAG_SECONDS = 30.0f;   /* the snag's smoke is out (fx.json until) */
static const float ETREE_SINK_SECONDS = 3.0f;    /* and it settles into the ground */
extern float g_etreeSink;                 /* the draw's: cells the snag has settled */
static const int ETREE_FIRE_HOLD = 20;           /* ticks a burning look outlasts its fire */
extern long g_etreeStood;                /* engine fire anims stood down, all told */
/* (the snags drawn on their own entries in the last colour frame, for the dump) */
extern long g_etreeOrphanDrawn;

/* The kind a dump's anim rides when it rides a terrain object: RTTI_TERRAIN, which the two
   engines number differently (Tiberian Dawn 9, Red Alert 24; Red Alert's Catch_Fire attaches
   the same two fires at the same offsets). */
static int etree_rtti_terrain(void) { return g_raModule ? 24 : 9; }
bool etree_fire_on(const EfxAnim& a, const SimObject& o);
/* The tree a fire anim rides, or -1. */
static int etree_fire_owner(const EfxAnim& a)
{
    if (a.attkind != etree_rtti_terrain()) return -1;
    for (size_t j = 0; j < g_objects.size(); j++)
        if (etree_fire_on(a, g_objects[j])) return (int)j;
    return -1;
}
/* On every parse, before anything is taken out of the anims: which trees burn. */
static void etree_fires_seen(void)
{
    g_etreeFire.clear();
    for (size_t i = 0; i < g_efxAnims.size(); i++) {
        const int oi = etree_fire_owner(g_efxAnims[i]);
        if (oi >= 0) g_etreeFire.insert(g_objects[(size_t)oi].id);
    }
}
/* The stage model k (1 burning, 2 snag) of the remastered tree o, ready to draw, or -1. */
static int etree_stage_model(const SimObject& o, int k)
{
    if (!g_etreeOn || o.kind != K_TERRAIN || !eterr_tree_claims(o)) return -1;
    const int m = ebld_model_of(o.type);
    if (m < 0) return -1;
    const int s = g_ebld[(size_t)m].stageModel[k];
    return (s >= 0 && s < (int)g_ebld.size() && ebld_meshes_ok(g_ebld[(size_t)s])) ? s : -1;
}
void etree_step(EbldBld& E, const SimObject& o, int m, int frame);
int etree_draw_model(const SimObject& o, const EbldBld* E, int m);
float etree_sink(const EbldBld& E, float now);

void ebld_wall_step(int frame, const std::vector<EfxBullet>& gone);
void ebld_step_entry(const SimObject& o, EbldBld* E, int m, int frame, long long key,
                            const std::vector<EfxBullet>& gone);

/* WHILE ENHANCED IS OFF (g_ebldAway): a damaged building's settled entry is kept on the tick
   its live entry is dropped, a kept one is marked as still standing, and, ahead of a switch,
   one damaged building a tick without a kept state has its first-seen state worked out off
   screen. The live entry itself is dropped by ebld_step as it always was. */
static bool ebld_away_same(const EbldBld& A, const SimObject& o)
{
    return !strcmp(A.type, o.type) && A.cx == o.cx && A.cy == o.cy && A.kind == (int)o.kind;
}
void ebld_away_note(const SimObject& o, long long key, bool ahead, int* budget, int frame,
                           const std::vector<EfxBullet>& gone);

/* AND BACK ON: the kept state, when the building is still the one it was kept for. Its
   pieces lie where they were. A piece still travelling when it was kept is run on through
   the solver for the ticks it was away, at most the first-seen limit, stopping once nothing
   travels: the pose it would have had had Enhanced stayed on, at the cost of the ticks that
   move something. Travelling is the body's own speed, not its spin: a chip lying on the
   ground can rock in place at 0.1 to 1 rad/s indefinitely without ever passing the solver's
   sleep test (measured on GDI 1's damaged buildings), and run to sleep it made every return
   cost all 600 ticks, 20 to 50 ms, for a pose no one could tell apart. */
static const float EBLD_AWAY_TRAVEL = 0.1f;   /* cells/s */
EbldBld* ebld_away_restore(const SimObject& o, int m, long long key, int frame,
                                  const std::vector<EfxBullet>& gone);

/* ================================================================================
 * THE WALLS' STAGES (version 5, a staged wall). A wall is not an object: it is an overlay
 * on a cell, and all the engine says of it is its kind, its connection mask and its
 * damage level (WALL lines). So a wall cell's stages are read from that:
 *   - the damage level as the part of its strength lost: level d of the type's levels
 *     (the engine's own: sandbags 1, chain-link 2, concrete 3) is d / levels gone. Each
 *     5% of it is a chip, as a building's hits are; from half it is DAMAGED. Sandbags go
 *     from whole to gone in one level, so their damaged stage never shows in play; the
 *     chain-link is damaged at its first level; the concrete wall is held at its first
 *     and damaged at its second;
 *   - a cell that held a remastered wall last tick and holds none now is DESTROYED: its
 *     mask's shards are blasted from the cell's centre, its collapse dust plays, and the
 *     camera jolts as the lab jolts it for one cell (shake_cells 1).
 * A cell is played by its mask's own model (wallSub), latched when it is first damaged,
 * so a neighbour going later does not swap the pieces under a broken cell. Enhanced only,
 * like everything in this file.
 * ============================================================================== */
struct EbldWallSeen { int kind, icon; };
extern std::map<long long, EbldWallSeen> g_ebldWallPrev;
/* (odata.cpp: sandbags 1, chain-link 2, concrete 3, barbed wire 1, the wooden fence 1: the
   last two go from whole to gone in one level, as the sandbags do) */
/* (Red Alert's fence, kind 5, has two, as its odata.cpp gives the chain link) */
static int ebld_wall_levels(int kind) { return kind == 1 || kind == 5 ? 2 : kind == 2 ? 3 : 1; }
EbldBld* ebld_wall_entry(int x, int y, int kind, int icon, bool create);
int ebld_wall_zone(const EbldBld& E, const std::vector<EfxBullet>& gone, int k,
                          const char** how);

/* ================================================================================
 * THE DEATH'S EXPLOSION AND THE ENGINE'S OWN EFFECTS STANDING DOWN (Enhanced only).
 *
 * A remastered building dies as the remaster lab's Destroy plays it: one explosion, the
 * lab's recipe out of the file (its BOOM trailer: FRAG3's Enhanced flash, fireball, shock
 * ring, chunks with their ember streaks, sparks, dust, smoke column, fire, lingering smoke,
 * embers on the scorch and their wisps), at the death's centre, at the lab's timings, in
 * the approved effect sheets, through the game's own particle pool. The blast that throws
 * the wreck, the scorch mark and the jolt were this system's already.
 *
 * And nothing of the engine's own: BuildingClass::Take_Damage's death arm puts a fireball
 * (FBALL1) on every cell the building blocks, small and medium fires (FIRE3, FIRE2) on
 * half of them, and Drop_Debris a smoke column (SMOKE_M) when the wreck is cleared; its
 * damage arms attach fires to the building (FIRE3; BURN-S/M/L from fire; FLMSPT on the oil
 * pump). Those anims are taken out of the live anim list on the parse that reports them
 * (ebld_anims_filter), so neither the particle recipes, the dynamic lights nor anything
 * else sees them. The damaged stage's own fires, embers and smoke are the file's damaged
 * emitters. The brain is untouched: the anims still exist in the engine and in Classic.
 * ============================================================================== */
/* --eboomlab: every explosion's particles hashed exactly as the lab hashes its one (its
   anim key and tick 0), so a shot can be laid beside the lab's particle for particle. Off
   in play: each building's own key and death tick, so two deaths side by side differ. */
extern bool g_ebldBoomLab;
extern long g_ebldBoomFired, g_ebldBoomParts, g_ebldBoomChunks;

const std::vector<EbldBoomSlot>& ebld_boom_engine(void);

void ebld_boom_stage(EbldBld& E, const std::vector<EbldBoomSlot>& R, int dur, int st,
                            unsigned key, int born);

void ebld_boom_step(int frame);

/* THE ENGINE'S ANIMS THAT STAND DOWN, by name: the death's (Take_Damage's fireballs and
   fires, Drop_Debris's smoke column) and the damage's (the fires its damage arms attach to
   the building, the oil pump's flame spout). */
static bool ebld_anim_death_name(const char* n)
{
    return !strcmp(n, "FBALL1") || !strcmp(n, "FIRE1") || !strcmp(n, "FIRE2")
        || !strcmp(n, "FIRE3") || !strcmp(n, "FIRE4") || !strcmp(n, "SMOKE_M");
}
static bool ebld_anim_burn_name(const char* n)
{
    return !strcmp(n, "FIRE1") || !strcmp(n, "FIRE2") || !strcmp(n, "FIRE3")
        || !strcmp(n, "FIRE4") || !strcmp(n, "BURN-S") || !strcmp(n, "BURN-M")
        || !strcmp(n, "BURN-L") || !strcmp(n, "FLMSPT") || !strcmp(n, "SMOKE_M");
}
/* how long after a death its anims are matched: the eight ticks the dead building stays,
   the tick Drop_Debris runs on, and its smoke column's delay of up to five */
#define EBLD_DEATH_WINDOW 24
/* how far outside the footprint a death anim may sit: the fires are scattered half a cell
   from the centre of the cell they belong to */
#define EBLD_DEATH_MARGIN 0.6f
struct EbldAnimOff { int stage, frame; const char* why; };
bool ebld_anim_on_active(const EfxAnim& a, long long* owner);
extern std::map<int, EbldAnimOff> g_ebldAnimOff;            /* (type << 16 | id) -> held */
extern std::map<int, std::pair<int, int> > g_ebldAnimFirst; /* -> (first seen, last stage) */
extern int g_ebldAnimFrame;
extern std::map<std::string, long> g_ebldAnimOffN[2];       /* death, damage: name -> count */

/* AND THE MARKS THE ENGINE'S DEATH LEAVES ON THE GROUND: a crater on every cell the
   building blocks as it dies (Take_Damage), a scorch or a crater on each again when the
   wreck is cleared (Drop_Debris). They are the engine's death, as its fireballs are, and they
   lie under the lab's own scorch mark and outlast it for good, so they stand down too: a
   crater or scorch (SmudgeType 0..11; never a building's apron) that appears on a cell of a
   remastered building's footprint, or a cell beside it (Drop_Debris scatters its crater up to
   half a cell), within its death window. One that was there before the death (a shell's
   crater) stays. Taken out of g_smudges on every parse while it lies unchanged; a new mark
   on the cell later (a shell landing on the bare ground) is drawn. */
/* (the filter's memory, one per list it runs on: Tiberian Dawn's g_smudges, and the craters
   Red Alert's 3D pass reads from its engine's map, ebld_marks_filter_ra) */
struct EbldSmudgeHold {
    std::map<int, int> prev;   /* cell -> type << 8 | data, last dump, all */
    std::map<int, int> off;    /* cell -> the mark held back */
    int frame;
    EbldSmudgeHold() : frame(-1) {}
};
extern EbldSmudgeHold g_ebldSmudgeHold, g_ebldSmudgeHoldRa;
extern long g_ebldSmudgeOffN;
void ebld_smudges_filter_on(std::vector<SmudgeCell>& cells, EbldSmudgeHold& H, int frame);
static void ebld_smudges_filter(int frame)
{
    ebld_smudges_filter_on(g_smudges, g_ebldSmudgeHold, frame);
}
/* RED ALERT'S CRATERS, the same rule. Red Alert's dump has no SMUDGE| lines: its craters
   and scorch marks are read from the engine's map on the same parse (ra3d_cells_from_map)
   and handed here after the deaths are observed, so a civilian building remastered from
   OpenCNC3D's art does not lie over its own engine's death craters either. Only the stages this file plays
   under Red Alert claim a death (ebld_ra_stages): an intact-only structure's is not held. */
static void ebld_marks_filter_ra(std::vector<SmudgeCell>& cells, int frame)
{
    ebld_smudges_filter_on(cells, g_ebldSmudgeHoldRa, frame);
}

void ebld_reset(void);

/* ================================================================================
 * THE DRAW. Every piece through draw_mesh, with the same 3x4 and triangle range the old
 * shatter uses, so there is one vertex pipeline and the shadow, reflection and relight
 * passes see exactly the geometry the colour pass does.
 * ============================================================================== */

void ebld_uv_set(const EbldModel& M, int texIdx, float fallSec, float speed = 0.0f,
                        bool still = false);
static void ebld_uv_clear(void)
{
    g_meshUVScaleU = g_meshUVScaleV = 1.0f;
    g_meshUVOffU = g_meshUVOffV = 0.0f;
}
/* ================================================================================
 * THE WAVE (version 5): a sheet moving in the wind, the Barracks' flag, as the lab's
 * WAVES plays it (index.html: waveAt, waveRest, waveLight, waveApply), number for
 * number. Every waved triangle's corners are moved across the cloth by the moving wave
 * less the still one the model was built with, pulled in toward the hoist so the cloth
 * keeps its length, their normals turned with the cloth, and their colour given the
 * light of the folds. A pure function of the time, so the same moment is the same pose
 * however it was reached; a piece torn off keeps the pose it had when it tore. The pack
 * mesh's own vertices are rewritten in place before the runs that hold them are drawn
 * (the meshes are shared by every building of the type, and the pose depends only on the
 * time). Plain C++ on the CPU, so the Win98 build could do the same.
 * THE FOLD LIGHT GOES ABOVE WHITE (up to about 1.4 of the painted colour), which a vertex
 * colour cannot carry: a waved triangle of a colour mesh is flagged (PackMesh::tfl bit
 * 2) and stores half its colour, and draw_mesh draws those triangles with the texture
 * environment's colour scale at 2. The lab multiplies a linear colour; here the factor
 * goes through the display's 2.2 so the folds read the same.
 * ============================================================================== */
#ifdef _WIN32
void wave_static_report();
#endif
static float ebld_wave_gust(const float* a, float t)
{
    return 1.0f - a[20] * (0.5f + 0.5f * sinf(2.0f * EBLD_PI * a[21] * t)
                                      * sinf(2.0f * EBLD_PI * a[22] * t + 1.0f));
}
void ebld_wave_at(const EbldWave& W, float s, float z, float t, float gust,
                         float* q, float* qs, float* qz);
void ebld_wave_rest(const EbldWave& W, float s, float* r, float* rs);
float ebld_wave_light(const float* a, const float* n);
static void eb_unit(float* v)
{
    const float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 1e-12f) for (int c = 0; c < 3; c++) v[c] /= l;
}
void ebld_wave(EbldModel& M, int mk, float t, int r0 = 0, int r1 = 0x7fffffff);
/* The draws hold their model const; posing writes only the shared pack mesh and its
   cache, which belong to the draw. */
static void ebld_wave_c(const EbldModel& M, int mk, float t, int r0 = 0, int r1 = 0x7fffffff)
{
    if (M.wave.empty()) return;
    ebld_wave(const_cast<EbldModel&>(M), mk, t, r0, r1);
}
/* A fallen piece's flag keeps the pose it had when it tore: both of its runs. */
static void ebld_wave_body(const EbldModel& M, int mk, const int* r, const EbldBody& B)
{
    if (M.wave.empty()) return;
    const float t = (float)B.tore / 15.0f;
    ebld_wave_c(M, mk, t, r[EBR_A], r[EBR_B]);
    ebld_wave_c(M, mk, t, r[EBR_RA], r[EBR_RB]);
}

/* THE DRAW STATE the viewer gives these pieces, which the rest of this renderer does not
   use, and without which the cut model does not look like the whole one:
   - ONE-SIDED. The viewer draws front faces only, except on the pieces the file marks
     DOUBLE (the water, and any loose open shell). Drawn two-sided, the downward faces
     of a cut show through the surfaces above them: a vent's grille came out covered by
     the underside of its own cut, and a chip lying face up showed its lining.
   - THE BROKEN FACES PUSHED BACK. A rim runs along a cut at right angles to the surface
     and a lining lies a hair under it, so both meet a surface along whole edges. A small
     depth offset on them (factor 1, units 2, the viewer's) makes the surface win
     wherever they meet, instead of dark seams fighting through along every cut line.
   The normal target uses the same culling and broken-face offset as the colour
   picture, so an internal lining cannot supply a false normal along a roof's cut seam.
   Sun casters use the same front faces but retain the sun pass's own slope bias.
   Reflection and relight keep their auxiliary state. Saved and restored per draw. */
struct EbldGL {
    bool on;
    GLboolean cull, offset;
    GLint cullMode, front;
    GLfloat factor, units;
};
EbldGL ebld_gl_begin(bool aux);
void ebld_gl_end(const EbldGL& s);
/* inside a begin/end pair: a two-sided piece, and the block of broken faces */
static void ebld_gl_sides(const EbldGL& s, bool two)
{
    if (!s.on) return;
    if(!mesh_fragment_polygon_set(GL_CULL_FACE,!two)) {
        if (two) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
    }
}
static void ebld_gl_broken(const EbldGL& s, bool broken)
{
    if (!s.on || g_m3CasterDepth) return; /* retain the sun pass's slope bias */
    if(!mesh_fragment_polygon_set(GL_POLYGON_OFFSET_FILL,broken)) {
        if (broken) glEnable(GL_POLYGON_OFFSET_FILL); else glDisable(GL_POLYGON_OFFSET_FILL);
    }
}

/* A WHOLE WALL CELL IS ONE-SIDED TOO, as the viewer draws it. draw_walls runs with culling
   off (the cartridge's own draw state), and a remastered wall drawn that way showed the
   faces turned away from the camera wherever nothing solid stood in front of them. On the
   chain-link fence, the barbed wire and the wooden fence that is every cut-out panel: each
   is two faces back to back, one per side, lit and painted for its own side. Drawn
   two-sided, the two lie at the same depth and the depth test picks one by the order they
   come in the piece: the far side's face, seen from behind, in the arms that run one way,
   the near side's in the arms that run the other. So a run shaded half a cell dark, half a
   cell light, alternately (measured on a chain-link run: the wire at 34 against 70 grey),
   in the colour picture and in the normal target alike, whose shader turns a back face's
   normal round. Culled, the camera sees each panel's near face only, everywhere, as the
   viewer shows it; the solid walls draw the same but for a few silhouette pixels.
   The colour picture and the normal target only: the sun's depth wants both faces (a
   panel casts its shadow either way), the water's reflection mirrors the winding, and the
   relight's bake is not a view. The state is handed back as found. */
struct EbldWallCull { bool on, cull; GLint mode, front; };
/* HELD ACROSS A RUN OF WALL CELLS. Every remastered cell enters the one-sided state and
   leaves it again, so a line of wall toggled the cull state twice a cell. While draw_walls
   holds it (ebld_wall_cull_hold), the state is entered at the first cell that asks and
   left only before a draw that is not bracketed (the cartridge's own wall, a shadow set)
   and at the end of the walk, which restores what the first cell found: every draw sees
   the state it saw before, without the pair of toggles per cell. */
extern bool g_ebldWallCullLazy, g_ebldWallCullHeld;
extern unsigned long g_ebldWallCullEntered, g_ebldWallCullCells;
extern EbldWallCull g_ebldWallCullSaved;
static void ebld_wall_cull_end(const EbldWallCull& s);
EbldWallCull ebld_wall_cull_begin(void);
static void ebld_wall_cull_end(const EbldWallCull& s)
{
    if (!s.on) return;
    if (s.cull) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
    glCullFace((GLenum)s.mode);
    glFrontFace((GLenum)s.front);
}
/* Leave a held wall state now (before an unbracketed draw); the hold stays. */
static void ebld_wall_cull_release(void)
{
    if (!g_ebldWallCullHeld) return;
    g_ebldWallCullHeld = false;
    ebld_wall_cull_end(g_ebldWallCullSaved);
}
/* draw_walls' hold: on for its walk, off (and released) at its end. */
static void ebld_wall_cull_hold(bool on)
{
    if (!on) ebld_wall_cull_release();
    g_ebldWallCullLazy = on;
}

/* THE SUN'S DEPTH PASS LEAVES THE BROKEN FACES OUT for a model with the REST flag: the
   linings lie inside their pieces and the rims are a hundredth of a cell thick, so they
   add nothing to a shadow, and they are close to half a cut model's triangles. Set by
   ebld_draw for that pass only. */
extern bool g_ebldNoBroken;

void ebld_draw_rest(const EbldBld& E, int mi, int r0, int r1, int pass, const float* Mx);
/* THE PIECES STILL STANDING GO AS FEW DRAWS AS POSSIBLE. Every mesh keeps its pieces'
   runs contiguous and in piece order within each of its two blocks, so consecutive
   standing pieces are one range; a piece that has come off leaves a gap, and the gap is
   what ends a run. */
struct EbldRuns {
    const EbldBld* E;
    int mi, pass, r0, r1;
    void add(int a, int b)
    {
        if (b <= a) return;
        if (r0 >= 0 && a != r1) flush();
        if (r0 < 0) r0 = a;
        r1 = b;
    }
    void flush()
    {
        if (r0 >= 0) ebld_draw_rest(*E, mi, r0, r1, pass, NULL);
        r0 = r1 = -1;
    }
};
static EbldRuns ebld_runs(const EbldBld& E, int mi, int pass)
{
    EbldRuns R;
    R.E = &E; R.mi = mi; R.pass = pass; R.r0 = R.r1 = -1;
    return R;
}
/* The end of a piece's plain surfaces: where its flipbook triangles begin, or its end. */
static int ebld_fa(const int* r) { return r[EBR_FA] >= 0 ? r[EBR_FA] : r[EBR_B]; }
/* EVERY STANDING PIECE the filter lets through, surfaces (less their flipbook triangles,
   drawn apart with their frame) then broken faces, each block as few runs as possible. */
template <class Keep>
void ebld_draw_standing(const EbldBld& E, const EbldSet& S, int mi,
                               const std::vector<int>& rg, int pass, const EbldGL& st,
                               Keep keep)
{
    for (int blk = 0; blk < (g_ebldNoBroken ? 1 : 2); blk++) {
        ebld_gl_broken(st, blk == 1);
        EbldRuns run = ebld_runs(E, mi, pass);
        for (size_t k = 0; k < S.piece.size(); k++) {
            if (E.cut[k].live || !keep(k)) continue;
            const int* r = &rg[k * EBR];
            run.add(blk ? r[EBR_RA] : r[EBR_A], blk ? r[EBR_RB] : ebld_fa(r));
        }
        run.flush();
    }
    ebld_gl_broken(st, false);
}
void ebld_draw_tail(const EbldBld& E, const EbldModel& M, int mi, const int* r, int pass,
                           const float* Mx, bool still, float px, float pz, float lift);
/* Conservative bounds of the exact plain/broken source ranges, around their
   rigid body's pivot. A normalized rotation cannot exceed this sphere. Cloth,
   wind, debug replacements and fill clipping retain the original path. Test in
   the CURRENT pass matrices, including the sun, before packing/uploading pieces. */
extern unsigned long long g_ebldBodyBoundsTests,g_ebldBodyBoundsCulled;
bool ebld_body_outside(int mi,const int* ranges,const EbldPiece& piece,
                              const float* position,float fillY);

void ebld_draw_body(const EbldBld& E, const EbldModel& M, int mi, const int* r, int pass,
                           const EbldPiece& P, const EbldBody& B, bool sinking, float sink,
                           const EbldGL& st, float fillY = 3.0e38f);
void ebld_draw_moving(const EbldBld& E, const EbldModel& M, int mi, const int* r, int pass,
                             const EbldPiece& P, const float* Mx, const EbldGL& st, bool tail);

/* Which passes are not the player's colour picture: the sun's depth, the water's
   reflection, the relight's bake and the normal target. The overlay, the glow and the
   scorch belong to the colour picture only. */
static bool ebld_aux_pass(void)
{
    return g_m3CasterDepth || g_m3Mirrored || g_meshBakePass || g_m3NormalPass
        || g_placeGhostPass;
}
/* What the player can see of the building, by the rule visible() applies to it. */
static bool ebld_anchor_shown(const EbldBld& E)
{
    if (!g_vShowBuildings) return false;
    if (g_objShroud) return shroud_vis_at(E.wx, E.wz) > 0.0f;
    return !shroud_cell_hidden((int)E.wx, (int)E.wz);
}

bool ebld_shroud_clear(const EbldBld& E);

/* OFF THE PLAYER'S SCREEN, NOT DRAWN in the colour picture: a building and all it can have
   thrown lie outside the box the camera can see this frame (the terrain's own cull box,
   with room for the tallest piece). The sun and the reflection see more than the player
   and keep drawing it. */
static bool ebld_off_screen(const EbldBld& E, bool aux)
{
    if (aux || !g_cullValid || !g_cullOn) return false;
    const float r = 0.5f * (float)(E.fw > E.fh ? E.fw : E.fh) + 3.5f + 3.0f;
    return E.wx + r < g_cullX0 || E.wx - r > g_cullX1 || E.wz + r < g_cullZ0 || E.wz - r > g_cullZ1;
}

void ebld_drain(const EbldBld& E, const EbldLiquid& L, float* scale, float* alpha,
                       float* fall, float* shift = NULL);

void ebld_sink(const EbldBld& E, const EbldModel& M, float now, float* e, float* sink);

/* Whether the scorch was made for one footprint cell and is stretched to the building. */
static bool ebld_scorch_cell(const EbldModel& M)
{
    return M.nset == 1 || (M.flags & EBX_SCORCHCELL) != 0;
}
/* A wreck piece's fill level (pack y): the level the fill stood at when the building died,
   -1e30 when it was empty, and no level (3e38) for any other piece. */
static float ebld_wreck_fill(const EbldBld& E, const EbldModel& M, int k)
{
    if (M.nset != 2 || k >= (int)M.liqOf.size() || M.liqOf[k] < 0
        || M.liquid[M.liqOf[k]].kind != EBL_FILL)
        return 3.0e38f;
    return E.fillWreck;
}

/* THE OVERLAY'S DRAW STATE, for one building's zones. The overlay used to be cut in with
   an alpha test whose threshold fell as the zone's progress rose. A zone's weight is a
   corner value, 1 on the zone's own bearing and 0 a whole zone away, and a yard's slab is
   a few large triangles, so the test's pass line was the straight iso-line of a linearly
   interpolated weight across the slab's flat face; near full progress it lay where the
   weight reached zero, the sector's own edge: a perfectly straight seam between sooted
   and clean concrete, with the whole step of the soot across it (a damaged atlas is about
   a quarter darker than its standing one over most of its area). BLENDED INSTEAD, by the
   same weight times the progress, the soot thins to nothing along the same line and the
   noise breaks it into patches, so there is no edge anywhere. The alpha test stays on,
   parked at zero, only so a fragment the blend could not change is dropped rather than
   written.
   THE TEXTURE ENVIRONMENT (GL_COMBINE, GL 1.3, the stage the doubled flags already use)
   scales the alpha. The noise alpha was equalised so a threshold t passed a fraction t of
   the texels, and averages a half, so blended as it is a fully struck zone would show at
   most half of its soot and the damaged stage would then arrive as a jump. Scaled by
   EBLD_OVERLAY_GAIN the darker patches saturate first: a fully struck zone shows most of
   its soot, as the test showed it, and a single hit, a quarter of progress, reads as a
   light mottled haze whose darkest patches are already full. Everything is handed back as
   found: the cutout pass runs with the blend off and its test at a half, and nothing else
   in it reads the stage. */
static const float EBLD_OVERLAY_GAIN = 4.0f;   /* 1 to 4: the stage scales by 4 at most */
struct EbldOverlayGL { GLint env, src, dst; GLboolean blend; GLfloat scale; };
void ebld_overlay_begin(EbldOverlayGL& s);
/* The draw's alpha scale for a zone at progress c: the corner weight times this, times
   the stage's four, is the gain times the progress. */
static unsigned char ebld_overlay_alpha(float c)
{
    float k = c * (EBLD_OVERLAY_GAIN / 4.0f);
    if (k > 1.0f) k = 1.0f;
    return (unsigned char)(255.0f * k + 0.5f);
}
void ebld_overlay_end(const EbldOverlayGL& s);

void ebld_draw_entry(const EbldBld& E, const EbldModel& M, int pass, bool fading,
                            bool aux, const EbldGL& st);

void etree_draw_orphan(const EbldBld& E, int pass, bool aux);

void ebld_draw(int pass, bool fading);

void ebld_draw_glow(void);

/* THE STANDING BUILDING, asked by draw_object_mesh right after the old shatter's gate
   and before the authored and fixed cartridge models. True: this system has answered
   for the object in this pass (drawn it whole, or it is in pieces and ebld_draw draws
   them). False: the cartridge path draws it as before. */
bool eplc_draw_object(int mi, const SimObject& o, int pass);

/* ================================================================================
 * THE WALLS. A remastered wall is sixteen pieces, one per connection mask, each authored
 * on its cell with its arms already where that mask puts them, so a cell draws piece
 * `icon` (the engine's own connection nibble, 1 north, 2 east, 4 south, 8 west) at the
 * cell centre, unturned, and neighbouring cells meet as the lab joined them. Asked by
 * draw_walls for the body passes only: the cartridge's wall shadows (the separate
 * shadow sets) still draw where the cartridge's shadows are drawn, and the damaged brick
 * set is not remastered, so a damaged brick wall shows its remaster whole.
 * ============================================================================== */

/* ================================================================================
 * THE NORMAL TARGET. The post chain's light pass (FX_FS_LIGHT_BODY, fx_post.h) reads one
 * normal per pixel and a class in its alpha from a target the terrain, the trees and the
 * authored models draw into; a pixel nothing drew is given the plane of its own facet,
 * rebuilt from the depth buffer. Here the remastered buildings, their pieces and the
 * walls draw their exported smooth normals into it, so a round part's shading and its
 * sun-shadow terminator follow the surface rather than stepping facet by facet, as the
 * lab lights them. Two classes of their own:
 *   0.38  a remastered surface: the light pass uses this normal for the shadow map's
 *         offset and slope bias, the back-face term, the contact march, the relight and
 *         the occlusion's hemisphere, and weights the occlusion as an authored hull's
 *         (inside its object band, above the soldiers' 0.30, below foliage's 0.40);
 *   0.15  SELF-LIT (the export's `emissive`: a molten pool, a lit lens, a status light):
 *         under every band the light pass reads as a normal, and the light pass leaves
 *         such a pixel without sun, shadow, cloud, relight or occlusion, as the lab's own
 *         self-lit mask does. The grade, the rolloff and the bloom still reach it.
 * Drawn against the scene's own depth (the target's setup in fx_world_end), opaque and
 * cut-out only: glass, water and smoke write no normal, as they write no depth. Tier 2
 * only; Enhanced does not exist on the Win98 build.
 * ============================================================================== */
#define EBLD_NORMAL_CLASS 0.38f
#define EBLD_SELFLIT_CLASS 0.15f
/* uPose: the turn of a part a placement is moving on the card (ebld_place.h,
   eplc_draw_run), applied to the normal the batch built for the part at rest; identity
   for everything else this program draws, set after every link (a uniform starts at zero,
   and a zero turn would black every normal). */
extern const char* EBLD_NRM_VS;
extern const float EBLD_POSE_IDENTITY[16];
void ebld_pose_identity(GLuint p);
std::string ebld_nrm_fs(void);
extern GLuint g_ebldNrmProg;
extern bool g_ebldNrmTried;
GLuint ebld_nrm_prog(void);
/* Buildings drawn whole into the target in the last frame, for the dump. */
extern long g_ebldNrmDraws;
void ebld_draw_normals(void);

void ebld_dump(void);

void ebld_dump_bodies(void);
#include "ebld_prepare.h"

#endif

void bservice_dump(void);
