#ifndef CNC_CURSOR3D_H
#define CNC_CURSOR3D_H
/* ---------------------------------------------------------------------------------- *
 *  THE CONSOLE CURSOR
 *
 *  The cartridge's pointer is not a sprite. It is a 3D MODEL drawn in the world, on the
 *  terrain, at the picked ground point -- so it has constant WORLD size, foreshortens
 *  with the camera, shrinks with distance, and gets its "shadow" from being an EXTRUDED
 *  SLAB: a white top face over dark-grey (100,100,100) side walls that show along the
 *  lower-right edge. Underneath it, at y=0, sits a small flat textured triangle, the
 *  ground / hot-spot marker that says which cell the floating pointer is over.
 *
 *  What the ROM says, and where:
 *    - the draw site is resident code ROM 0x4D790. It reads a 4-byte record from the
 *      cursor STATE table at RAM 0x80099920 (ROM 0x9A520) indexed by the cursor's state;
 *      byte +0 is a cursor model code 0x00..0x0D, which indexes a private 16-byte NODE
 *      table at RAM 0x80099750 (ROM 0x9A350), scene-graph node pointer at +0x0C. That
 *      node table is reachable from no model-table walk, which is why the art was never
 *      found before.
 *    - "Cursor Scale" is RAM 0x80097984 = 0.25, and it is a NODE scale, not a screen
 *      size: 1024 mesh units x 0.25 = 256 leptons = exactly one cell. Our MODEL_SCALE of
 *      1/1024 already reproduces that, so the cursor meshes need no extra scale factor.
 *    - the cursor's own debug printf (ROM 0x5478) is
 *      "CX=%d CY=%d TX=%d TY=%d H=%f Tile=%d" -- it carries a FLOAT TERRAIN HEIGHT, so
 *      the console cursor rides the heightfield. screen_to_world already hands us the
 *      same input.
 *    - model-table slot 107, "CURSOR_CIRCLES", is NOT the pointer: it is a flat triangle
 *      plus two 0.05-scaled octagonal rings, almost certainly the selection ring.
 *
 *  The 1995 MOUSE.SHP sprite survives only where the console has no counterpart at all:
 *  our DOS sidebar and the pause dialog. Left open deliberately. Under Enhanced the
 *  remastered pointer is drawn flat over the sidebar in the sprite's place (c3d_overlay);
 *  dialogs keep the sprite in every mode.
 * ---------------------------------------------------------------------------------- */

/* Cursor STATE table, RAM 0x80099920 / ROM 0x9A520, transcribed byte for byte.
   {model, model2, frameCount, drawNoEntryOverlay}. Byte +3 == 1 makes the draw site at
   ROM 0x4D854 put a SECOND model on top, hard-coded to state_table[3].model -- the red
   no-entry ring -- which is what pins states 14/15/19 to the DOS no-sell / no-repair
   triple and their bases to states 8/6/18. */
extern const unsigned char C3D_STATE[20][4];
#define C3D_NOENTRY_CODE 2      /* the overlay model, i.e. state_table[3].model */

int c3d_state_for_mouse(int mt);

/* ---------------------------------------------------------------------------------- *
 *  THE ANIMATION
 *
 *  Ten of the twenty states above carry a frame count of 100 in byte +2, and until now
 *  every one of them drew STATIC. It is THREE mechanisms, not one, and the whole decode
 *  (with its ROM offsets and its own verification table) lives in
 *  tools/bakery/cursoranim.py -- run that file for the numbers.
 *
 *  THE CLOCK, resident code RAM 0x8004CB10 / ROM 0x04D710 and RAM 0x8004A690:
 *      frame = (frameCounter * 4) mod state[st].frameCount
 *      t     = frame * 160.0 + 1.0
 *  so a cycle is 100 anim frames and `frame` only ever takes the 25 values 0,4,8..96.
 *  Our frameCounter is g_engineFrame, the brain's own tick, for the same reason
 *  mesh_anim_t uses it: it is the only counter that makes two --shot runs identical.
 *  The cartridge's frameCounter is a RENDERED-frame counter whose wall-clock rate was
 *  not recovered from the ROM, so the CYCLE LENGTH IN SECONDS is ours, not the
 *  cartridge's (25 engine ticks = 1.67 s at our 15 Hz). Recorded as a known gap.
 *
 *  1. TRANSLATION / ROTATION (codes 0x03, 0x04, 0x06, 0x08, 0x09). The cursor models are
 *     ordinary scene-graph trees and their child nodes carry the cartridge's own keyframe
 *     tracks (FEEB0005 cubic-Bezier vec3, FEEB0002 quaternion). They ride the PKB node
 *     animation section unchanged, because one baked PackPart is exactly one scene-graph
 *     node. Code 0x06 is THAT CURSOR: the DEPLOY diamond's four arms travel exactly 200
 *     mesh units radially outward while pitching 70 degrees, then snap back when the
 *     clock wraps (the tracks CLAMP at 14400 where the cycle runs to 15361 -- that snap
 *     is the console's own).
 *
 *  2. TEXTURE FLIPBOOK (codes 0x0A, 0x0B). The node's +0x10 payload rewrites the
 *     G_SETTIMG image address every frame. Baked as per-frame MESH VARIANTS carried as
 *     ordinary type codes CUR0AF0..3 / CUR0BF0..2 (see bake_cursor_flipbooks), so no pack
 *     format changed. The time tables below are the cartridge's own, transcribed with
 *     their addresses; the index rule is RAM 0x80080FAC's: tt = (u32)t mod period, then
 *     the first slot whose upper bound is not less than tt.
 *
 *  3. THE FRAME COUNT ITSELF, SPENT AS A YAW. Code 0x05, the repair wrench, is the one
 *     model that carries frameCount 100 and NEITHER a node track NOR a flipbook, so
 *     mechanisms 1 and 2 both have nothing to drive. It used to draw dead still.
 *
 *     MEASURED, all twenty rows of the state table, one cursor3ddump each:
 *       state=4  code=0x03 frames=100 animframes=100  flipvariants=0
 *       state=5  code=0x04 frames=100 animframes=100  flipvariants=0
 *       state=6  code=0x05 frames=100 animframes=0    flipvariants=0   <-- only this one
 *       state=7  code=0x06 frames=100 animframes=100  flipvariants=0
 *       state=9  code=0x08 frames=100 animframes=100  flipvariants=0
 *       state=10 code=0x09 frames=100 animframes=100  flipvariants=0
 *       state=11 code=0x0A frames=100 animframes=0    flipvariants=4
 *       state=12 code=0x0B frames=100 animframes=0    flipvariants=3
 *       state=16 code=0x04 frames=100 animframes=100  flipvariants=0
 *       state=17 code=0x06 frames=100 animframes=100  flipvariants=0
 *     and every one of the remaining twelve rows carries frameCount 1, i.e. does not
 *     animate at all. Rows 16 and 17 repeat rows 5 and 7's models byte for byte, so the
 *     ten animating rows name eight distinct models and exactly one of them is idle.
 *
 *     SO THE FRAME COUNT IS THE SPIN. A row that says 100 and hands the evaluators
 *     nothing to evaluate is still saying a hundred of something, and the one channel
 *     left on a single-part model with no track is its own yaw. c3d_spin_face below
 *     turns the clock's frame into a facing, ONE law at ONE site, spent through the
 *     draw's ordinary facing argument.
 *
 *     WHAT DOES NOT FOLLOW FROM THIS. "The only frames=100 model with no track and no
 *     flipbook" is a property of the BAKED DATA measured above, not a rule anything
 *     enforces: a future bake that dropped a track would silently enlist another cursor
 *     into this. So the law is written as an explicit test on code 0x05 and on nothing
 *     else, and a second spinning cursor can only ever arrive by somebody editing this
 *     line. Row 15 also carries code 0x05 (the no-repair wrench under its red ring) and
 *     its frameCount is 1: it must stay still, which is why the test is on the CLOCK's
 *     answer for this draw, not on the code alone.
 * ---------------------------------------------------------------------------------- */
#define C3D_FRAME_STEP  4       /* sll v0,v0,2 at RAM 0x8004CB28 */
/* THE POINTER'S OWN HEIGHT ABOVE THE GROUND, in cells, and the same nudge the shadow
   triangles get: the ground-marker triangle is modelled at exactly y=0 and z-fights the
   terrain without it. Named here rather than repeated as a literal at the four draws the
   pointer's body and its flattened shadow make, because c3d_draw_one now takes a lift and
   a caller that wants the pointer's own must be able to ask for it by name instead of by
   remembering the number. (The screen-edge arrow and the push pointer keep their own
   spellings of the same value; they are separate draws with separate reasons.) */
#define C3D_CURSOR_LIFT 0.012f

/* TexAnim time tables, node+0x10 -> TexAnim+0x00. Code 0x0A: RAM 0x801BBE80 / ROM
   0x15F8F0. Code 0x0B: RAM 0x801BBC40 / ROM 0x15F6B0. Last entry is the PERIOD. */
static const int C3D_FLIP_TIMES_0A[5] = {0, 4000, 8000, 12000, 16000};
static const int C3D_FLIP_TIMES_0B[4] = {0, 1600, 3200, 4800};

/* Resolved once, on first use: 14 pack type codes CUR00..CUR0D. */
extern int  g_c3dMesh[14];
/* Per-frame flipbook variants, CUR0AF0.. / CUR0BF0..; count 0 = not a flipbook cursor. */
extern int  g_c3dFlip[14][8];
extern int  g_c3dFlipN[14];
/* CURSOR CODE 0x0E, THE SCREEN-EDGE SCROLL ARROW, and it is deliberately NOT one of the
   fourteen above. Those fourteen are the models the twenty-entry STATE TABLE can name; the
   cartridge never names 0x0E through that table at all. Its own handler (type 2, RAM
   0x8004C890) tests the cursor's lepton position against the map bounds and binds the node
   directly, so it is resolved on its own -- a pack that predates it still reports 14 of 14
   and the pointer keeps working. */
extern int  g_c3dEdgeMesh;
extern bool g_c3dEdgeArrow;      /* --noedgearrow for the A/B */
/* THE FOUR-ARROW PUSH POINTER, set around the c3d_draw calls in draw_frame exactly as
   g_c3dEdgeArrow is masked there for the editor. This header is included long before the
   right button's own block is compiled, so the fact travels in a flag rather than in a
   read of the latch. */
extern bool g_c3dPush;
/* THE POINTER'S HOLE IN THE FOG, set only while draw_frame redraws the pointer into the
   Enhanced fog mask (fx_fog_mask_hole_begin). The body, the no-entry ring and the arrows
   draw as ever; the ground shadow and the additive glow do not, because both lie on the
   ground round the pointer, and that ground keeps the fog it has. */
extern bool g_c3dFogHole;

/* THE GREEN POINTER. A new model for cursor code 0x00, the plain pointer, from the
   approved art in art/cursor (tools/art/cursor_green.py compiles it into
   cursor_green_mesh.h). It keeps the cartridge pointer's footprint and tip exactly, so
   it is a straight swap of one mesh for another: same anchor, same lift, same shadow,
   same depth rules. It carries no ground-marker triangle, so the cutout pass that draws
   the old pointer's marker draws nothing for it.
   It is APPENDED to g_pack as one more mesh rather than drawn by a path of its own, which
   is why it needs nothing a fixed-function card cannot do: untextured triangles with
   their shading in the vertex colour, the form the cartridge's own cursors take.
   Appended at c3d_init, which runs once per loaded pack; -1 until then. */
extern int g_c3dGreenMesh;
#define C3D_GREEN_NAME "CUR00GRN"

void c3d_green_add(void);

/* Drawn only under experimental art, and only when its own row is on. */
static bool c3d_green_on(void)
{
    return g_c3dGreenMesh >= 0 && g_fx.enabled && g_fx.experimental_textures
           && g_fx.curgreen_on;
}

/* ---- THE REMASTERED CURSORS (Enhanced) -----------------------------------------------
   Every cartridge cursor remastered in the lab (tools/art/remaster/cursors, its README the
   recipe): the same shapes in the set's glossy finish, each in its function's colour, with
   a soft glow round it. Drawn under Enhanced with experimental art off, the footing every
   remastered set has (the soldiers, the buildings); under experimental art the green
   pointer and the cartridge's shapes stay.

   ONE FILE, ecur/ecur.bin under the models folder, baked from the approved lab models by
   tools/art/remaster/cursors/bake_ecur.py and committed. Each remastered model is APPENDED
   to the pack as one more mesh, as the green pointer is, and c3d_mesh_for swaps it in, so
   every path that draws a cursor (the body, its shadow, the no-entry overlay, the repair
   wrench over a building) takes it with no second draw path.

   THE ANIMATION IS THE CARTRIDGE'S, BORROWED AT ATTACH. A remastered model keeps the
   cartridge model's part numbers and rest pose, so it is given that mesh's own part table
   and baked node animation (animMat, animVis, the clips), and draw_mesh moves it with the
   same deltas on the same clock. The flipbook cursors carry one remastered mesh per frame,
   swapped by the cartridge's own time table exactly as its variants are, and the spanner
   turns through c3d_spin_face, which asks the code and not the mesh.

   THE GLOW is the model's MODE_XLU triangles: untextured, bright at the outline and black
   at their outer edge, drawn in a pass of their own with additive blending (GL_ONE,
   GL_ONE), depth tested and not written. Black adds nothing, so no alpha is needed.
   Nothing here is beyond a fixed-function card: 256-texel RGBA textures, vertex colour
   and one additive blend. */
struct EcurTex  { int w, h; std::vector<unsigned char> px; };
struct EcurTri  { int tex; unsigned char mode, part; PackVert v[3]; };
struct EcurMesh {
    std::string name; std::vector<EcurTri> tris;
    /* version 2 only (Red Alert's file, below): the model's own part count, whether it
       turns, its flipbook's frame count and sequence over one clock cycle, and its tracks */
    int nparts = 0, flags = 0, nflip = 0, animFrames = 0;
    std::vector<unsigned char> seq;
    std::vector<float> animMat;
};
extern std::vector<EcurTex>  g_ecurTex;
extern std::vector<EcurMesh> g_ecurFile;
extern bool g_ecurLoaded;
extern bool g_ecurDraw;              /* --noecur is the A/B */
/* The appended meshes for the pack now loaded: per state-table code, per flipbook frame,
   the edge arrow and the move marker. -1 where there is none. */
extern int  g_ecurMesh[14];
extern int  g_ecurFlip[14][8];
extern int  g_ecurEdge;
extern int  g_ecurCirc;
extern int  g_ecurAttached;
/* Move markers drawn from the remastered rings (draw_order_marks), for the gate. */
extern int  g_ecurMarkDraws;

/* ---- RED ALERT'S OWN REMASTERED CURSORS (Enhanced, Red Alert only) ------------------
   Red Alert has twenty-eight mouse states to Tiberian Dawn's twenty. Twenty-two of them
   are drawn with models already in ecur.bin (ten reuse an approved cursor as it is, six
   are a reused cursor held still under the no-entry sign, the cartridge's overlay rule);
   six are models of Red Alert's own, in ecur/ecur_ra.bin under the module's folder, baked
   by tools/art/remaster/ra/bake_ecur_ra.py from the Red Alert lab and committed:

     GREPAIR        the repair spanner in gold, turning as the steel one does
     DAMAGE         the enter arrows in red, chasing as they do (a three-frame flipbook)
     CHRONO_SELECT  the select brackets in green, held still and pulsing (a flipbook)
     HEAL           a silver disc and a red cross, pulsing against each other (a flipbook)
     CHRONO_DEST    the move cursor with two green rings closing on it (its own tracks)
     RADAR_CURSOR   the view frame drawn over the radar map, in the sidebar

   None of them was rebuilt from a cartridge model that moves the way it should, so none
   borrows a cartridge mesh's animation as ecur.bin's models do: each carries its own part
   count, its turn, its flipbook's sequence over the clock's 100 frames and its tracks,
   and is attached with a part table of its own. They take model codes past the
   cartridge's (C3D_RA_FIRST on), so every path that draws a cursor by its code (the body,
   its shadow, the overlay, the spin) draws them with no second draw path. Tiberian Dawn
   never loads the file and never reaches a code past 0x0E. */
#define C3D_RA_FIRST          0x10
#define C3D_RA_GREPAIR        0x10
#define C3D_RA_DAMAGE         0x11
#define C3D_RA_CHRONO_SELECT  0x12
#define C3D_RA_HEAL           0x13
#define C3D_RA_CHRONO_DEST    0x14
#define C3D_RA_RADAR          0x15
#define C3D_RA_N              6
#define C3D_RA_MAXFLIP        8
static const char* const C3D_RA_NAME[C3D_RA_N] = {
    "GREPAIR", "DAMAGE", "CHRONO_SELECT", "HEAL", "CHRONO_DEST", "RADAR_CURSOR" };
/* What each draws where the file is absent or Enhanced is off: the cartridge model its
   shape came from (the heal cursor has none, and takes the plain pointer; the radar frame
   is never drawn in the world). */
static const int C3D_RA_CART[C3D_RA_N] = { 0x05, 0x0B, 0x03, 0x00, 0x01, -1 };
extern std::vector<EcurTex>  g_ecurRaTex;
extern std::vector<EcurMesh> g_ecurRaFile;
extern bool g_ecurRaLoaded;
/* per model: its appended pack mesh for each flipbook frame (frame 0 is the model's own),
   its frame count and sequence, whether it turns; the run of pack meshes they occupy */
extern int  g_ecurRaMesh[C3D_RA_N][C3D_RA_MAXFLIP];
extern int  g_ecurRaFlipN[C3D_RA_N];
extern const EcurMesh* g_ecurRaDoc[C3D_RA_N];
extern int  g_ecurRaFirst, g_ecurRaEnd;
extern int  g_ecurRaAttached;

static bool ecur_ra_is(int mi)
{
    return g_ecurRaFirst >= 0 && mi >= g_ecurRaFirst && mi < g_ecurRaEnd;
}

int ecur_read(const char* path, unsigned int want, std::vector<EcurTex>& texs,
                     std::vector<EcurMesh>& meshes);

void ecur_load(const char* dir);

GLuint ecur_upload(const EcurTex& t);

int ecur_cart_mesh(const std::string& n);

void ecur_attach(void);

void ecur_ra_load(const char* dir);

void ecur_ra_attach(void);

/* Drawn under Enhanced with experimental art off, when its own row is on. */
static bool ecur_on(void)
{
    return g_ecurDraw && g_ecurAttached > 0 && g_fx.enabled && !g_fx.experimental_textures
           && g_fx.ecur_on;
}

/* Whether a pack mesh is one of the remastered cursors appended above. */
static bool ecur_is(int mi)
{
    return mi >= 0 && mi < (int)g_pack.mesh.size()
           && ((g_pack.mesh[mi].name[0] == 'E' && !strncmp(g_pack.mesh[mi].name + 1, "CUR", 3))
               || ecur_ra_is(mi));
}

/* The size of a remastered model against the cartridge model it stands in for (its own
   dial, 0.75 by request); 1 for every other mesh. */
static float ecur_rescale(int mi)
{
    return ecur_is(mi) ? g_fx.ecur_scale : 1.0f;
}

void ecur_glow(int mi, float wx, float wz, int face, float ylift, float animT);

extern bool g_c3dReady;
extern bool g_c3dUsable;
/* The gate's own control, the same instrument g_wallsDraw and g_ridersDraw are. */
extern bool g_c3dDraw;
extern bool g_c3dAnim;    /* the animation's own control leg */
/* -1 = follow the engine's MouseType. >= 0 forces one state, for the gate: several
   animated states (deploy, the superweapons) need game situations no shipped mission can
   reach on demand, and a cursor that cannot be put on screen cannot be asserted. */
extern int  g_c3dForceState;
/* Red Alert's counterpart, by MouseType rather than by cartridge state (Red Alert has no
   cartridge states): -1 follows the engine, >= 0 draws that mouse state. The heal, damage
   and chronosphere cursors need situations no shipped mission reaches on demand either. */
extern int  g_c3dForceMouse;
/* What the last world draw did at the map's edge, for the dump: the arrow's facing (-1 no
   arrow) and whether the view could not scroll that way (Red Alert's NO_SCROLL). */
extern int  g_c3dEdgeFace;
extern bool g_c3dEdgeBlocked;
/* Red Alert's radar frame drawn over the radar map in the sidebar, counted for the gate. */
extern int  g_c3dOverlayDraws;
/* Whether the view can scroll any further toward (dx, dz), a world direction in cells:
   the camera's own clamp, asked by moving its target and putting it back. Defined in
   cnc_eyes.cpp beside the clamp it asks. */
bool c3d_cam_blocked(float dx, float dz);

void c3d_init(void);

static bool c3d_have(void)
{
    if (!g_c3dReady) c3d_init();
    return g_c3dUsable && g_c3dDraw;
}

/* The console's own clock. `frames` is the state table's byte +2 (1 or 100).
   Returns the anim frame, or -1 when this state does not animate. */
static int c3d_anim_frame(int frames)
{
    if (!g_c3dAnim || frames <= 1)
        return -1;
    const int fc = (g_engineFrame < 0) ? 0 : g_engineFrame;
    return (fc * C3D_FRAME_STEP) % frames;
}

/* ---- THE WRENCH'S SPIN -------------------------------------------------------------
   Mechanism 3 in the header, and the ONLY animation law code 0x05 has. It is the state
   table's own frameCount turned into the draw's ordinary facing argument: a cycle of
   `frames` clock frames is one revolution, so the model's yaw is frame/frames of a turn.

   THE UNITS ARE DirType, 256 to the circle, INCREASING CLOCKWISE (0 north, 64 east, 128
   south, 192 west) -- the same units c3d_edge_face returns and the only thing draw_mesh
   accepts. `frame` climbs by C3D_FRAME_STEP every engine tick, so the yaw climbs too and
   the wrench turns CLOCKWISE seen from above. That is a direction, and it is asserted as
   one: reversing it is a different picture, not a rounding difference.

   HOW LONG A TURN TAKES, in the only unit that was measured: the clock advances the frame
   by 4 per ENGINE TICK and the period is 100, so one revolution is 25 ENGINE TICKS and it
   passes through 25 distinct facings, 0, 10, 20, 30, 40, 51, 61, 71, 81, 92, 102 and so on
   (256*frame/100, truncated). No wall-clock figure is quoted here: what a tick costs in
   seconds is the renderer's business and has not been measured, and the last version of
   this feature shipped a confident "1.6 s" that nothing in its own submission supported.

   frame < 0 is the clock's way of saying "this draw does not animate" -- either the state
   row's frameCount is 1 (row 15, the no-repair wrench under its ring) or the animation
   has been switched off for a gate -- and it returns -1, which is draw_mesh's "no yaw".
   Every code but 0x05 gets -1 as well; see the header for why that is a written test and
   not an inference from the pack. */
#define C3D_WRENCH_CODE  0x05
#define C3D_WRENCH_STATE 6      /* the state row whose byte +2 is this model's period */
/* THE CURSOR KEEPS ITS SCREEN HEADING UNDER THE PERSPECTIVE ROW'S YAW. A cursor is a
   screen thing drawn as a world mesh, and with the world turned it turned with it (the
   first isometric build did exactly that; the director asked for the Classic heading).
   The turn that puts screen-up back at screen-up is the yaw in DirType units, the same
   number the push arrows add; -1 (draw_mesh's "no yaw") becomes that turn, and the
   spinning wrench adds it to its spin. At yaw 0 every value is what it was. The map-edge
   arrow is NOT turned: it points at the map's edge, which is a world thing. */
static int c3d_screen_face(int face)
{
    const float yaw = (g_camMode == CAM_N64) ? g_camYaw : 0.0f;
    if (yaw == 0.0f) return face;
    const int turn = (int)lroundf(yaw * 256.0f / (2.0f * (float)M_PI));
    return ((face < 0 ? 0 : face) + turn) & 255;
}

int c3d_spin_face(int code, int frame);

/* THE ONE MODEL THE REPAIR WRENCH IS, for the draw over a repairing building. Resolved
   through the same lazy c3d_init the pointer uses, so there is one resolve and one latch.

   NOT gated on g_c3dUsable, and that is deliberate rather than sloppy. The POINTER demands
   all fourteen models because half a cursor set makes the pointer vanish over some terrain
   and not others, which is worse than the flat sprite. A wrench over a building needs
   exactly one model; a pack that carries CUR05 can draw it whatever else it is missing,
   and a pack that does not falls back to the 1995 sprite on its own. Returns -1 for
   "this pack has no CUR05". */
static int c3d_wrench_mesh(void)
{
    if (!g_c3dReady) c3d_init();
    return g_c3dMesh[C3D_WRENCH_CODE];
}

int c3d_flip_index(int code, int frame);

/* The mesh a cursor code draws this frame: the flipbook variant for the two flipbook
   cursors, the green pointer for code 0x00 when it is on, else the pack's own. One
   function so the body and its shadow cannot pick different models. */
int c3d_mesh_for(int code, int frame);

int c3d_ra_mesh_for(int code, int frame);

/* THE GREEN POINTER'S OWN SIZE. c3d_draw has already multiplied MODEL_SCALE by the 3D
   cursor size dial for the whole cursor; this is the factor that turns that into the
   green pointer's own dial instead, 1 for every other model. The green pointer only
   draws with the post chain on, which is exactly when that multiply happened. */
static float c3d_green_rescale(int code)
{
    if (code != 0x00 || !c3d_green_on()) return 1.0f;
    const float base = (g_fx.cursor_scale > 0.01f) ? g_fx.cursor_scale : 1.0f;
    return g_fx.curgreen_scale / base;
}

/* wx/wz in cells, from screen_to_world (the terrain hit). draw_mesh already lifts the
   model by terrain_y under the anchor, so the cursor rides the heightfield exactly as
   the console's own H term does. face = -1: the console's cursor node takes no facing.
   ylift is the same +0.012 cell the shadow triangles get -- the ground-marker triangle
   is modelled at exactly y=0 and would z-fight the ground without it.
   whiten_packed is on because ten of the fourteen models carry packed unit normals in
   the vertex-colour slot of their ground marker (and of CUR04/CUR08's hexagon wedges);
   see draw_mesh. */
/* The 3D cursor draws OVER the scene rather than inside it. Both were tested,
   and this one confirmed: depth-tested, the cursor was cut through by any
   building it stood on, because its body sits only 0.10..0.24 cell above the ground
   while a structure is far taller. --cursordepth restores the decoded behaviour (an
   ordinary depth-tested node, which is what the console's scene graph makes it) for
   an A/B. A deliberate deviation: the depth testing itself IS
   decoded, and what the console does about the building case is not. */
extern bool g_c3dOnTop;

/* ---- THE CURSOR'S GROUND SHADOW -- AUTHORED BY US ---------------------------------
   NOT FOUND IN THE ROM, and the search is written up rather than left implied. What was
   checked: all fourteen cursor meshes carry ZERO shadow triangles in the baked pack, so
   it is not baked into the model; the cursor draw-command handler (type 2, "Cursor" in
   the cartridge's DLSafe registry, RAM 0x8004C890) calls no shadow routine; the one
   cursor-specific routine it calls four times, RAM 0x8004A690, turns out to draw the
   cursor node through the house TLUT selector and the animation evaluator and nothing
   else. The one promising lead -- that 0x8004A690 shares a call with the VEHICLE SHADOW
   routine -- was killed by reading it: RAM 0x8007C81C is a four-instruction setter
   (`sw a1,36(a0); jr ra`) with six callers ROM-wide, a shared accessor and no more.

   So this is AUTHORED, on the report that the console shows one shadow. That is a
   deliberate choice about which evidence to trust: an earlier survey concluded from
   the same kind of absence that the cartridge draws no VEHICLE shadow either, wrote it
   up as settled, and was wrong -- it was disproved with a single screenshot. Failing
   to find a thing is not finding that it is absent.

   It reuses the cartridge's OWN shadow art: the same intensity texture and the same
   black-PRIM-over-TEXEL0_A blend the vehicle shadows use, from the pack's PKD block.
   Only the quad is ours. --nocursorshadow removes it. */
extern bool g_c3dShadow;
/* The pointer's zoom factor while c3d_draw is drawing it, 1 at every other moment; see
   c3d_draw. */
extern float g_c3dZoomK;
/* How dark the cursor's projected shadow is, and how far it is thrown from the cursor.
   BOTH ARE ART, not decode: the ROM search for a cursor shadow found nothing (see the
   note above), so there is no cartridge number to be faithful to here. The first
   version used the infantry shadow's own 80/255 at the global shadow nudge, and against
   dark grass that read as a faint smudge rather than a shadow -- which is what was seen.
   --curshadowalpha 0..255 and --curshadowoff LEPTONS tune them without a rebuild. */
/* 64/255 is NOT a taste value: it is the peak alpha of the cartridge's own vehicle
   shadow textures, read out of the ROM (they are 64, 64, 65 and 72 across the five).
   the cursor's shadow is deliberately the same strength as the vehicles', so it
   takes their number rather than a number that merely looks similar. The infantry's is
   80/255, slightly heavier, which is why matching the vehicles is the tighter answer. */
extern float g_c3dShadowAlpha;     /* of 255 -- the vehicles' own peak */
extern float g_c3dShadowOff;     /* leptons, thrown along the shadow diagonal */

void c3d_draw_shadow(int code, float wx, float wz, int frame);

/* ONE MODEL, ONE DRAW, TWO PLACES IT IS ASKED FOR.
   The pointer asks for it under the mouse; draw_repair_wrenches asks for CUR05 over a
   repairing building. The three arguments after `frame` are the whole difference between
   those two calls, and they are arguments rather than a second copy of this function so
   that the wrench over the building cannot drift from the wrench under the mouse -- the
   spin, the shading flags, the animation time and the two passes are shared by
   construction.

     ylift  height above the terrain under the anchor, in CELLS. C3D_CURSOR_LIFT for the
            pointer (the same nudge the shadow triangles get, because the ground-marker
            triangle is modelled at exactly y=0 and would z-fight); the building's own
            roof plus a clearance for the wrench, so it floats over the roof.
     depth  how the model meets the depth buffer, one of the three C3D_DEPTH_* below.
            The pointer follows g_c3dOnTop, which is a decoded-vs-reported A/B, and so
            passes TESTED or OVER_NO_DEPTH. The wrench passes OVER_WRITE_DEPTH
            unconditionally: it is drawn over a structure that is taller than it by
            design, so depth-testing it would mean drawing nothing at all on most
            buildings, and it leaves its depth behind for the reason given at the enum.
     marker draw the model's ground-marker triangle -- the cutout pass. */
enum C3dDepth {
    /* An ordinary node: tested and writing, occluded by anything nearer. */
    C3D_DEPTH_TESTED = 0,
    /* Drawn over everything and leaving NO trace in the depth buffer. The pointer's
       on-top path, as it was first written. */
    C3D_DEPTH_OVER_NO_DEPTH = 1,
    /* Drawn over everything AND writing its own depth. The test is left enabled with
       GL_ALWAYS as the function, because a depth write only happens while the test is
       on: a mask of GL_TRUE with the test disabled writes nothing. THE ENHANCED PICTURE
       IS WHY THIS EXISTS. Its light pass reconstructs the surface under every pixel
       from the depth buffer, so a wrench that left no depth was lit as the ROOF behind
       it: the building's shading, its shadow and its occlusion painted onto the slab,
       with the roof's own outline running across the wrench wherever a jaw crossed a
       tower. With its depth written the pass lights the slab as the slab. Classic is
       unchanged by construction: this is the last world pass of the frame and nothing
       that follows it tests depth. Fixed function, nothing a Voodoo 2 cannot do. */
    C3D_DEPTH_OVER_WRITE_DEPTH = 2
};
void c3d_draw_one(int code, float wx, float wz, int frame,
                         float ylift, C3dDepth depth, bool marker);

/* The state this draw would use: the engine's MouseType, unless a script has pinned one
   for the gate. One place, so the dump and the draw can never disagree. */
static int c3d_state_now(int mousetype)
{
    return (g_c3dForceState >= 0 && g_c3dForceState < 20) ? g_c3dForceState
                                                          : c3d_state_for_mouse(mousetype);
}

void c3d_ra_row(int mt, int* code, int* frames, int* noentry);

static int c3d_ra_mouse_now(int mousetype)
{
    return (g_c3dForceMouse >= 0 && g_c3dForceMouse < MOUSE_TYPE_COUNT) ? g_c3dForceMouse
                                                                        : mousetype;
}

void c3d_row_now(int mousetype, int* code, int* frames, int* noentry);

/* THE SCREEN-EDGE SCROLL ARROW, transcribed from ROM 0x4D504..0x4D620.
   The handler tests the cursor's LEPTON position against the map bounds held at RAM
   0x80091EF0 +0x38/+0x3C/+0x40/+0x44 with a 16-lepton margin, and the compare is SIGNED,
   so a cursor already past the boundary trips it too. The order matters and is the
   cartridge's: west first, then east, then north, then south -- which is why a corner
   reads as NW rather than N.

   ONE ARROW MODEL, NOT EIGHT. The eight headings are eight pure Y rotations applied at the
   draw site from the constants at RAM 0x80004964+: 0 N, 0.785398 NW, 1.5708 W, 2.35619 SW,
   3.14159 S, 3.92699 SE, 4.71239 E, 5.49779 NE. The model points -Z, which is north in this
   renderer's convention, unrotated.

   Returns the heading in DEGREES, COUNTER-CLOCKWISE, which is the cartridge's own
   handedness and NOT the engine's. This is not a DirType facing and must never be handed
   to a draw as one; c3d_edge_face below is the only sanctioned way to spend it. Or -1 for
   "not at an edge". */
#define C3D_EDGE_LEPTONS 16
/* THE PUSH POINTER'S THREE NUMBERS, in the config layer beside the constant above rather
   than as literals at the draw site.
   SPREAD is how far each of the four arrows stands out from the centre, in world cells.
   CUR0E is a SOLID FILLED WEDGE, wider than it is long, so four of them with their fat
   tails converging fill the middle in: 0.2579 photographed as one white diamond blob and
   0.3647 as a diamond outline. 0.5500 is the first value at which the four arms read as
   four separate arrows, and G146 asserts that in PIXELS.
   HALF is the size, and it is spent through MODEL_SCALE because draw_mesh HAS NO SCALE
   PARAMETER: the 0.012f in the edge-arrow call below is ylift, its tenth positional
   argument. glScalef is not an option either, because the yaw is applied per vertex on
   the CPU so the Glide port needs no matrix stack. */
/* The screen-edge scroll arrow's size against the flat pointer's (draw_cursor_top). */
#define C3D_EDGE_ARROW_SIZE 1.5f

bool c3d_mesh_footprint(int mi, float* x0, float* x1, float* z0, float* z1);
#define C3D_PUSH_SPREAD 0.5500f
#define C3D_PUSH_HALF   0.5f
#define C3D_PUSH_LIFT   0.012f
float c3d_edge_heading(float wx, float wz);

/* The same edge, in the units the renderer actually turns a model by. TWO CONVENTIONS MEET
   HERE AND THEY RUN OPPOSITE WAYS, which is the whole reason this is a named function and
   not a multiply at the draw site:

     - c3d_edge_heading hands back the CARTRIDGE's number, a counter-clockwise rotation about
       Y in degrees. Its table reads 90 for west and 270 for east.
     - facing_rot() takes the engine's DirType, which is CLOCKWISE: 0 north, 64 east,
       128 south, 192 west.

   So the conversion is a NEGATION and not a plain scale: face = (360 - degrees) * 256 / 360.
   A plain scale mirrors the arrow east for west, and it does it invisibly, because 0 and 180
   are their own negatives around the circle: north and south come out right and the other six
   headings come out backwards. Anyone reworking this should check a diagonal, not a cardinal.

   Returns -1 for "not at an edge", matching c3d_edge_heading. */
static int c3d_edge_face(float wx, float wz)
{
    const float head = c3d_edge_heading(wx, wz);
    if (head < 0.0f) return -1;
    return (int)((360.0f - head) * 256.0f / 360.0f + 0.5f) & 255;
}

/* THE PUSH POINTER: the cartridge's own scroll arrow, four of them, at half size, pointing
   out of the picked ground point. It is the edge arrow's model because it is the same
   idea -- the view is travelling -- and because it is the one arrow mesh the pack carries.
   THE HALVING IS DONE ON MODEL_SCALE and restored immediately, with no other call between
   the two, because draw_mesh takes no scale and this renderer has no matrix stack to push.
   The four facings are DirType, 0 north 64 east 128 south 192 west; the four offsets are
   the matching directions in cell space, where +x is east and +z is south. */
/* The edge arrow's model: the remastered one under Enhanced. */
static int c3d_edge_mesh(void)
{
    return (ecur_on() && g_ecurEdge >= 0) ? g_ecurEdge : g_c3dEdgeMesh;
}

void c3d_draw_push(float wx, float wz);

void c3d_draw_body(int mousetype, float wx, float wz);

void c3d_draw(int mousetype, float wx, float wz);

/* A REMASTERED POINTER DRAWN FLAT ON THE SCREEN, where there is no ground for the world
   pointer to stand on. The console has no cursor over a sidebar, so the 1995 (or 1996)
   sprite stands in there; under Enhanced the remastered model of the same state is drawn
   in its place instead: over the bar and its plates the plain pointer, and over Red
   Alert's radar map its radar cursor, the white frame the 1996 game shows there. The same
   model, seen from the game camera's own tilt (55 degrees down, from the south) in a
   pixel-space orthographic view, pxPerCell pixels to the cell (the caller's size: the
   radar frame as large as the 1996 sprite it replaces, the pointer as large as the world
   pointer was where it left the map), its hot spot on the pointer. Depth is off and the
   body and glow land in the order the bake sorted them, as the world pointer's do on top.
   Fixed function: two matrices, the ordinary mesh draw and the additive glow. False when
   the state has no remastered model to draw, and the caller then draws the sprite. */
bool c3d_overlay_mesh(int mi, int face, float col, float row, float pxPerCell,
                             int fbw, int fbh);
bool c3d_overlay(int code, float col, float row, float pxPerCell, int fbw, int fbh,
                        bool cartridge = false);

/* What the cursor animation is ACTUALLY doing this frame, straight out of the pack and
   the clock. This exists because a screenshot alone cannot tell "the cursor moved" from
   "the camera moved", and an exit code cannot tell either: the per-node delta printed
   here is the same array draw_mesh multiplies the vertices by, so a stationary cursor
   prints zeros no matter how green anything else is. */
void c3d_ra_dump(int mousetype);

void c3d_dump(int mousetype);

#endif /* CNC_CURSOR3D_H */
