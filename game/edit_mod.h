/* ====================================================================================
 *  edit_mod.h -- the map editor, inside the game.
 *
 *  WHY IT LIVES HERE
 *
 *  The editor was prototyped in a browser, which settled its design and -- far more
 *  valuably -- derived every placement rule against the cartridge and proved each one.
 *  What it could never be is the thing the requirement asked for: a native Windows and Mac
 *  application where pressing Play starts the mission in the SAME window. That is what
 *  this is. docs/design-map-editor.md carries the rules and the measurements; this file
 *  carries none of the reasoning, only the code.
 *
 *  WHAT IT REUSES, AND WHY THAT MATTERS
 *
 *  Almost everything the hard parts need was already in cnc_eyes:
 *
 *      screen_to_cell()        cnc_eyes.cpp -- mouse pixel to map cell. A free function
 *                              with no game state, correct in both camera modes, and
 *                              covered by the --picktest numerical harness. The browser
 *                              raycast a mesh; this inverts the camera and marches the
 *                              heightfield, which is what Glide will need too.
 *      sb_place_cell_tris()    cnc_sidebar.h -- one map cell as two ground-draped
 *                              triangles on the terrain's own SW-NE split, projected at
 *                              real corner heights. Getting either of those wrong slides
 *                              the overlay off the cells it claims to name; this has
 *                              them right.
 *      begin_overlay()         the screen-pixel 2D pass the sidebar draws in.
 *      pick_at()               object under the mouse, with the ground cell filled in
 *                              even when nothing was hit.
 *
 *  THE MODEL: EDIT A DOCUMENT, HAND IT TO THE SIM
 *
 *  Not edit the live sim. The brain exposes no create-with-house-and-cell, no delete and
 *  no move -- every creation path it has is a game action with game consequences. But
 *  draw_frame() makes zero calls into the brain: a frame is a pure function of the pack
 *  plus cnc_eyes's own cached vectors, and --posetest already proves the renderer will
 *  draw SimObjects that cnc_eyes invented. So the editor owns the document while the sim
 *  is frozen, writes it out, and Play boots the brain on what it wrote.
 * ==================================================================================== */

#ifndef EDIT_MOD_H
#define EDIT_MOD_H

#include <ctype.h>
#include "edit_tables.h"
#include "terrain_tiles.h"
#include <dirent.h>
#if defined(_WIN32)
#include <direct.h>          /* _mkdir; mingw does not put it in sys/stat.h */
#endif

/* Everything here is compiled into cnc_eyes.cpp after the renderer's own helpers, so it
   may use them directly. The include site is the contract; see the bottom of this file
   for what it expects to exist. */

bool tt_atlas_matches(const PackTex& at);

/* ------------------------------------------------------------------------------------
 *  State
 * ---------------------------------------------------------------------------------- */

extern bool g_editOn;   /* --edit was given                              */

/* ---- THE EDITOR'S HALF OF THE 128 SEAM --------------------------------------------
   Storage is static at the renderer's C3D_MAP_MAX ceiling; every index strides by the
   LIVE grid, exactly like the renderer seam these names come from (g_gridW/g_gridH,
   committed by load_pack and re-grown by edit_set_world_grid below). Two strides, and
   they are different facts:
     - the DOCUMENT grid: the pack's own cell dims, g_gridW x g_gridH.
     - the INI CELL stride: a mission file's flat cell numbers are y*64+x for a legacy
       map and y*128+x when [MAP] says Version=1 -- the engine's own rule for that format.
   They are named apart because they are different facts, and they stopped
   being the same NUMBER as well: the storage ceiling went to 256 and the file stride did
   not, because it cannot. A big map's cell numbers are y*128+x in every file that already
   exists and in the engine that reads them, so deriving the stride from the ceiling would
   have re-numbered every saved map the moment the renderer was given more room -- the same
   file meaning different ground. C3D_INI_STRIDE is that frozen 128; C3D_MAP_MAX is only
   how much room this build keeps. Declared up here because this file is ordered
   drawing-first and the panels read them. */
#define EDIT_GRID_MAX (C3D_MAP_MAX * C3D_MAP_MAX)
static inline bool edit_map_big(void)   { return g_gridW > 64 || g_gridH > 64; }
/* RA's cell file stride is always 128 even when its fitted render pack is 64.
   Deriving this from the pack moved/lost objects on an editor Trace round trip. */
static inline int  edit_ini_w(void)     { return (g_raModule || edit_map_big()) ? C3D_INI_STRIDE : 64; }
static inline int  edit_ini_cells(void) { return (g_raModule || edit_map_big()) ? C3D_INI_CELLS : 64 * 64; }
/* Which mode the editor is in: 0 objects, 1 terrain, 2 elevation, 3 starts, 4 script.
   Up here with g_editOn because the map overlays are drawn near the top of this file and
   several of them are object-mode furniture that must stand down in the others. */
extern int  g_editMode;
extern int  g_editCellX;      /* the cell under the pointer, -1 when off the map */
extern int  g_editCellY;
/* WHERE INSIDE THAT CELL the pointer is, 0..1 from the cell's north-west corner. Only
   infantry can use it: they are the one thing the engine lets stand somewhere other than
   the middle of a cell, and the pointer is the only input this editor has that is finer
   than a whole cell. Meaningless while g_editOverMap is false. */
extern float g_editCellFx;
extern float g_editCellFz;
extern bool g_editOverMap;
/* THE EDITOR'S CLOCK, in sixtieths of a second. The simulation is frozen while editing, so
   the engine's frame counter cannot drive the chrome, and counting DRAWN frames made every
   timer here the screen's: the logo spun four times too fast on a 240 Hz display and
   faster still with vsync off, and the toast, the REPLACE warning and the autosave ran
   short by the same factor. eui_draw advances it by the time that really passed (a long
   stall counts as a tenth of a second), and by exactly one sixtieth a draw in an automated
   run (g_ehqStep), as it always did there, so scripted pictures of the editor are unchanged. */
extern unsigned long g_editFrame;   /* sixtieths of a second of editing */
extern double        g_editClockMs;
extern Uint32        g_editClockAt;
void edit_clock_step(void);

/* Which palette entry is armed, and where the map came from. Declared here with the
   rest of the state because the sidebar draws both and is defined above the code that
   used to own them. */
extern int  g_editArmed;   /* index into EDIT_ITEMS, -1 = nothing armed */
/* The editor minimap's rebuild latch. DEFINED up here rather than beside the radar
   drawer because the .BIN loader (far above the drawer) marks it stale -- the
   drawing-first ordering rule of this file. */
extern int  g_euiRadarDirty;
extern char g_editDir[512];
extern char g_editScen[32];

/* THE MAP'S DISPLAY NAME -- what [Basic] Name= carries, and what both this editor's
   OPEN MAP browser and the GAME's own User Maps list already show beside the code.
 *
 * THE FILE IS ALWAYS A SLOT, AND THAT IS NOT NEGOTIABLE. app/opencnc3d.cpp finds user maps
 * by PROBING the names USER00..USER99 (usermaps_scan) rather than by reading the
 * directory: it has to compile for Windows 98 against a freestanding mingw, the same
 * reason specops_scan refuses to drag dirent.h in. A map filed under a free-text
 * FILENAME would therefore work perfectly in this editor and be INVISIBLE to the game.
 * So the slot stays USERnn forever and the name lives in the document, where every list
 * that shows a map already looks for it.
 *
 * Empty means "not named yet": everything that shows a name falls back to the slot, so
 * a new map reads as USER07 until SAVE AS gives it one. */
extern char g_editTitle[48];

void edit_title_trim(char* s);

/* The name to SHOW for the map that is open, and the name to WRITE into [Basic] Name=.
   Declared up here with the state rather than beside the save code because the title
   strip draws it and this file is ordered drawing-first. */
static const char* edit_map_title(void)
{
    return g_editTitle[0] ? g_editTitle : g_editScen;
}

/* ------------------------------------------------------------------------------------
 *  The cell cursor
 * ---------------------------------------------------------------------------------- */

/* Re-resolve the cell under the pointer. Called once per frame, never per cell:
   screen_to_world costs about 68 closed-form plane intersections, which is nothing once
   a frame and far too much inside a loop over a brush footprint. Invert once, then work
   in cell space. */
/* Is this point on the editor's own chrome rather than the map? Defined after the
   layout it needs; declared here because the hover test and the engine's cursor picker
   both come earlier in the file. */
bool edit_over_chrome(float mx, float my, int fbw, int fbh);
/* IS ONE OF THE EDITOR'S DIALOGS UP? Declared here and defined far below with the rest
   of the modal state, because edit_over_chrome is defined before that state exists and
   a static variable cannot be forward declared. A function rather than three copies of
   the same comparison: the mouse half of this cage and the keyboard half drifted apart
   once already, and the way they stay together is by reading one sentence. */
static bool edit_modal_up(void);
/* What is at this cell, topmost first. Defined with the tools, below; the status
   card needs it to say what ERASE would remove. */
int  edit_object_at(int cx, int cy);
/* THE DELETE STACK'S RUNGS. A cell is not one thing, and DELETE takes one of them per
   press from the top down, so both the press and the status card that describes it need
   the same list. The enum is up here rather than beside the code because this file is
   ordered drawing-first and the card is drawn a long way above the tools -- the same
   reason EditPrior was hoisted. */
enum EditLayer {
    EDL_EMPTY = 0,    /* nothing on it and the ground is already clear */
    EDL_OBJECT,       /* a unit, an infantryman, a building or a piece of scenery */
    EDL_WALL,
    EDL_SMUDGE,       /* an authored crater or scorch; the engine's bibs are not a rung */
    EDL_TIBERIUM,
    EDL_GROUND        /* the terrain template, which the last press puts back to clear */
};
/* What the next DELETE would take off this cell, and the noun to call it. Defined with
   the tools, below; the status card reads it so the card and the press cannot promise
   different things. */
int  edit_erase_peek(int cx, int cy, char* what, size_t n);
/* The editor camera's own state, defined with the camera below. */
static void edit_cam_release(void);
/* How many cells a rule's zone covers. Defined with the zone model below. */
static int  edit_zone_cells(int t);
/* How many objects carry a rule. Defined with the prior table, below. */
int  edit_tagged_count(int t);
/* An object's order and trigger are keyed by its cell, so a move has to carry them.
   Defined with the prior table, below the tools that call it. */
void edit_prior_rekey(const char* house, const char* type,
                             int fromCell, int toCell);
/* And erasing an object has to take its entry with it, or the next one of the same type
   dropped on the same cell inherits a dead object's orders. Defined beside the rekey. */
void edit_prior_drop(const char* house, const char* type, int cell);
static const char* edit_trigger_for(const SimObject& o);
/* The editor camera's readout, for the view bar. Defined with the camera below. */
void edit_cam_eye(float* ex, float* ey, float* ez);
/* The measured bridge-mouth rule, defined with the terrain tools below; the status
   card needs it to say WHY a bridge will not go down here. */
static bool edit_is_crossing(int tid);
bool edit_crossing_fits(int tid, int cx, int cy, char* why, int whyN,
                               int* badx, int* bady);
/* Which cells a template covers and the icon each takes. Defined with the terrain
   drawers, below; the status card needs it to say whether a tile fits. */
int  edit_template_cells(int tid, int cx, int cy, int* xs, int* ys,
                                int* ics, int max);

void edit_update_hover(float mouseC, float mouseR, int fbw, int fbh);

/* Draw what the pointer is on.
 *
 * The overlay pass has depth test off, so this is never occluded and never z-fights --
 * and equally can never be hidden by ground in front of it, which is the trade the
 * sidebar already accepted for its own placement cursor. */
/* The per-object order and trigger table, read out of the mission before the editor can
   overwrite it. Declared up here because the undo snapshot carries it. */
struct EditPrior {
    char key[64];
    char order[24];
    char trig[24];
};
extern std::vector<EditPrior> g_editPrior;

static bool eui_script_map_live(void);   /* defined with the wire state, far below */

/* TRUE while the running mission is a PLAYTEST started from the editor. Hoisted here
   because the chrome draws by it; the play/return machinery that sets it lives with
   the play requests, far below. */
extern bool g_playFromEditor;

/* SHIFT+DRAG DRAWS A RECTANGLE while zone painting is on -- the SC2 gesture for "this
   region", filled on release. A plain drag stays the brush it always was. Up here
   because the zone overlay draws its preview. */
extern bool g_marqOn;
extern int  g_marqX, g_marqY;
static void edit_marq_rect(int* x0, int* y0, int* x1, int* y1);
bool eui_rename_draws(int view, int idx, float x, float y, float scale);

void edit_draw_overlay(int fbw, int fbh);

/* ------------------------------------------------------------------------------------
 *  The freeze
 *
 *  Edit mode has to stop the SIMULATION, not just the loop that happens to be running.
 *  When the freeze was only game_loop's `paused` local, every other path that advanced
 *  the brain -- the script runner, a warmup, a harness -- kept ticking, and the editor
 *  dutifully saved whatever the world had drifted into. Caught by round-tripping a map
 *  through three play/edit cycles: a Nod turret's facing went from 160 to 124 because it
 *  had been tracking a target while the editor believed nothing was moving.
 *
 *  A document that changes when you look at it is not a document.
 * ---------------------------------------------------------------------------------- */
static inline bool edit_sim_frozen(void) { return g_editOn; }

/* ------------------------------------------------------------------------------------
 *  Legality
 *
 *  The pack carries drawn ground and nothing else -- PackCell is atlas UVs, a holes
 *  flag and a tint, with no template and no icon anywhere in it. So the renderer cannot
 *  tell rock from road by looking at what it draws, and the game has never needed to:
 *  every legality answer it gives today comes from the brain, and only for the one
 *  building the player happens to be placing.
 *
 *  The editor needs an answer for any cell at any time, so it reads the scenario's .BIN
 *  -- 4,096 cells of (template, icon), which is the engine's own collision truth and the
 *  very file the editor writes back. 8,192 bytes, no parser.
 * ---------------------------------------------------------------------------------- */

extern unsigned char g_editTmpl[EDIT_GRID_MAX];
extern unsigned char g_editIcon[EDIT_GRID_MAX];
extern bool          g_editHaveBin;
/* The .BIN document's own dims, set by edit_load_bin from the FILE rather than from
   g_gridW: the boot reads the .BIN before the pack has committed the world grid, and
   an index that asked the grid then would stride by the previous mission's size. After
   the pack loads (or edit_set_world_grid grows a borrowed one) the two agree. */
extern int g_editBinW, g_editBinH;

/* The XL-native .BIN, which is the brain's own format and is transcribed here rather
   than shared, because the editor must not include an engine header. It is the one map
   format that states the stride its cell numbers were written against, so it is the one
   the reader below can REFUSE rather than misread. Kept byte-identical to
   XLBinaryHeader / XLBinaryRecord in the XL brain's map.cpp; the size assertions are
   that brain's, repeated here so a drift is a build error on this side too. */
#define EDIT_MAP_VERSION_XL 2
#define EDIT_XL_BIN_MAGIC   "C3XB"
#define EDIT_XL_BIN_HDR     12   /* magic[4], u16 version, u16 stride, u32 count */
#define EDIT_XL_BIN_REC      8   /* u32 cell, u8 ttype, u8 ticon, u16 pad        */

int edit_ini_map_info(const char* dir, const char* scen, int* w, int* h);

bool edit_bin_parse_sparse(const unsigned char* raw, size_t n);

bool edit_bin_parse_xl(const unsigned char* raw, size_t n, int iniW, int iniH);

bool edit_load_bin(const char* dir, const char* scen);

static int edit_land_at(int cx, int cy)
{
    if (cx < 0 || cy < 0 || cx >= g_editBinW || cy >= g_editBinH) return EDIT_LAND_ROCK;
    if (!g_editHaveBin) return EDIT_LAND_CLEAR;
    const int i = cy * g_editBinW + cx;
    return edit_land_of(g_editTmpl[i], g_editIcon[i]);
}

static bool edit_can_build(int cx, int cy)
{
    return EDIT_LAND_BUILD[edit_land_at(cx, cy)] != 0;
}

bool edit_cell_occupied(int cx, int cy);

/* One cell of a pending footprint: legal ground, and nothing already on it. */
static bool edit_cell_ok(int cx, int cy)
{
    return edit_can_build(cx, cy) && !edit_cell_occupied(cx, cy);
}

/* ------------------------------------------------------------------------------------
 *  Tiberium, sized the way the engine sizes it
 *
 *  A tiberium cell's worth is not a property of the cell. CellClass::Tiberium_Adjust
 *  counts the cell's eight tiberium neighbours, sets OverlayData to
 *  {0,1,3,4,6,7,8,10,11}[count], and the cell is then worth (OverlayData + 1) * 25
 *  credits -- TIBERIUM_STEP, of which a harvester carries 28 (cell.cpp:1901-1934,
 *  type.h:897). So a cell standing alone is worth 25 and a cell buried inside a field is
 *  worth 300, and the same number is the SHP frame the ground is drawn with. Deriving it
 *  here rather than authoring it is what makes a field painted in this editor look and
 *  pay like the field the engine will build out of the same file.
 *
 *  The engine's neighbour walk is over flat cell numbers and only skips what falls off
 *  the array, so at column zero it counts the previous row's last cell as a neighbour.
 *  This walks x and y and stops at the border. The two differ only on the first and last
 *  columns, where nothing can be harvested anyway.
 * ---------------------------------------------------------------------------------- */
extern const int EDIT_TIB_ADJ[9];

static int edit_tib_index(int cx, int cy)
{
    for (size_t i = 0; i < g_tib.size(); i++)
        if (g_tib[i].x == cx && g_tib[i].y == cy) return (int)i;
    return -1;
}

void edit_tib_stage(int cx, int cy);

/* One painted or erased cell changes its OWN stage and its eight neighbours' -- the same
   shape as the wall mask further down, one ring wider because tiberium counts diagonals
   and a wall does not. */
static void edit_tib_restage(int cx, int cy)
{
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            edit_tib_stage(cx + dx, cy + dy);
}

/* ====================================================================================
 *  THE SIDEBAR
 *
 *  the project owner approved a specific layout and the editor did not look like it: a strip of eight
 *  cameos across the bottom is a placeholder, not a design. This is that layout, drawn
 *  natively.
 *
 *  It is built out of what the game already has rather than a new toolkit. Panels and
 *  bevels are GL quads in the overlay pass that cnc_sidebar.h already draws its own
 *  placement cursor in; text is ef_text(), C&C's own FONT.SHP baked to white ink with a
 *  black outline and tinted through GL_MODULATE; the palette tiles are the 53 cameo
 *  textures sb_load_cameos has been uploading since before anything called it. No CPU
 *  rasteriser, no second font, no new asset.
 *
 *  The tokens below are the mockup's, so the two can be compared side by side.
 * ==================================================================================== */

/* --- the mockup's palette --------------------------------------------------------- */
#define EUI_RGB(h)   (((h) >> 16) & 255) / 255.0f, (((h) >> 8) & 255) / 255.0f, ((h) & 255) / 255.0f
static const unsigned EUI_BG      = 0x0b0f14;
static const unsigned EUI_PANEL   = 0x151b24;
static const unsigned EUI_PANEL2  = 0x1c2430;
static const unsigned EUI_PANEL3  = 0x242e3c;
static const unsigned EUI_LINE    = 0x2a3543;
static const unsigned EUI_INK     = 0xd5dee9;
static const unsigned EUI_DIM     = 0x96a1ad;
static const unsigned EUI_FAINT   = 0x5f6c7b;
static const unsigned EUI_GOLD    = 0xe0b070;
static const unsigned EUI_CYAN    = 0x8fe4ff;
static const unsigned EUI_GREEN   = 0x7ee0a0;
static const unsigned EUI_DANGER  = 0xff6a5a;

/* ------------------------------------------------------------------------------------
 *  SCALE
 *
 *  The panel used to be a fixed 340 pixels wide at EVERY frame size -- measured, by
 *  --uitest: 340 at 1280 wide and still 340 at 3440. That is what made it look like a
 *  toy. 340 of 1280 is a sidebar; 340 of 3440 is a ribbon; and on a Retina display 340
 *  DRAWABLE pixels is 170 points, half the size the browser drew the same 340 at,
 *  because there they were CSS pixels.
 *
 *  So nothing below is a pixel any more. Every number is a DESIGN unit, matching the
 *  browser editor one for one, and eui_scale() turns design units into pixels for the
 *  frame being drawn. Two things feed it:
 *
 *    the backing scale   drawable pixels per window point -- 2 on a Retina display.
 *                        This alone makes the native panel the same physical size as
 *                        the web one, which is the actual complaint.
 *    the frame           a bigger window earns a bigger panel, but sub-linearly: the
 *                        sidebar must not eat a third of an ultrawide.
 *
 *  Clamped at both ends. A panel that grows without limit is as unusable as one that
 *  never grows.
 * ---------------------------------------------------------------------------------- */

#define EUI_SIDE_W  340.0f      /* DESIGN UNITS, not pixels -- see eui_scale()       */
#define EUI_RAIL_W   56.0f      /* the left tool rail, same 56 as the browser        */
/* The script panel's property rows. Rules need 9; a team needs 14, because a team
   really does have that many knobs and hiding half of them behind a second screen
   would be worse than a shorter row. */
#define EUI_RULE_ROWS   11
#define EUI_TEAM_ROWS   14
#define EUI_ENH_ROWS    14
#define EUI_SCRIPT_ROWS EUI_TEAM_ROWS
#define EUI_TOOL_SZ  42.0f      /* each tool button, same 42                         */
/* Design units kept clear at the right end of the view bar for the camera readout.
   Measured against the longest string it prints, not guessed: "EYE -000,000,-000
   YAW -000 SPEED 0.00" at 0.8 scale. */
#define EUI_BAR_READOUT 260.0f
#define EUI_TOP_H    44.0f
#define EUI_PAD       7.0f

/* Drawable pixels per window point, written once a frame by the live loop. 1.0 until
   something says otherwise, which is right for a non-Retina display and for every
   headless path. */
extern float g_uiBacking;

/* the project owner's own zoom, so the panel can be sized without resizing the window. */
extern float g_uiZoom;

float eui_scale(int fbw, int fbh);

/* THE ENGINE'S HOUSES, IN ITS OWN ORDER AND UNDER THEIR OWN NAMES.
 *
 * Two of these labels used to state a SIDE rather than a house, "Yours" and "Enemy",
 * which is only true while the map being authored is a GDI mission. A map is not written
 * from anybody's point of view, so a chip says which house it is.
 *
 * THE ROSTER IS THE ENGINE'S AND NOT A CHOICE. HousesType runs GoodGuy, BadGuy, Neutral,
 * Special and then Multi1 upward, and the last two multiplayer houses exist only when the
 * brain is compiled with its eight-player option (defines.h:658-678). That same option
 * sets MAX_PLAYERS (defines.h:2591-2595), which this file already mirrors as
 * EDIT_MAX_PLAYERS, so the house count is 4 + EDIT_MAX_PLAYERS and there is one number to
 * keep in step instead of two. The table is written out to the eight-seat maximum and the
 * count is derived from the mirror, so trimming the mirror stops the extra seats being
 * offered without anybody editing rows out.
 *
 * THE INDEX IS HousesType. That is load-bearing: it is what lets a placed object state
 * its own side instead of leaving the renderer to guess one from the owner's name.
 *
 * The multiplayer colours are the schemes the engine hands those houses by default
 * (hdata.cpp:97-192), read through the remap ramp the lobby already measured against the
 * game palette (menu/doslobby.c:50-59). A lobby seat can be moved off its default, so
 * this is the house's colour and not a promise about any particular match. */
struct EuiHouse { const char* key; const char* label; unsigned colour; };
extern const EuiHouse EUI_HOUSES[12];
/* How many rows the table carries, and how many of them this brain actually has. Both are
   expressions, so neither can drift from the other by hand. */
#define EUI_HOUSE_MAX ((int)(sizeof EUI_HOUSES / sizeof EUI_HOUSES[0]))
#define EUI_HOUSE_N   (4 + EDIT_MAX_PLAYERS)
/* The two playable sides by their place in the table, for the code that has to name one.
   The index is HousesType, so these are HOUSE_GOOD and HOUSE_BAD. */
enum { EUI_HOUSE_GDI = 0, EUI_HOUSE_NOD = 1 };
/* HOW MANY OF THEM THE MAP BEING AUTHORED IS OFFERED. Every house exists in every game
   type -- the engine news the whole roster whether the file mentions a house or not
   (house.cpp:1961-2010) -- but the Multi seats belong to the lobby, and a singleplayer
   mission has no lobby to fill them. Offering them there would be four useful chips and
   eight that do nothing.
   A MACRO and not a function: the map's kind is declared a long way below this point and
   the answer is wanted from everything in between. */
#define EUI_HOUSES_OFFERED (g_mapIsMulti ? EUI_HOUSE_N : 4)
/* WHICH HOUSE A NAME IS, as a place in the table, or -1 for one this build has never
   heard of. An object states its owner as the engine's IniName and several things have to
   turn that back into an index -- the radar, the eyedropper, the livery resolve -- so the
   walk is written once. The bound is the TABLE and not the offered count: a map may carry
   a house the kind it is filed under does not offer, and refusing to name it would draw
   it as if it had no owner. */
static int eui_house_index(const char* name)
{
    if (!name || !name[0]) return -1;
    for (int i = 0; i < EUI_HOUSE_MAX; i++)
        if (!strcmp(EUI_HOUSES[i].key, name)) return i;
    return -1;
}
/* What the pointer can be over. Declared up here rather than beside eui_hit
   because the DRAW needs it too, for the hover states, and the draw comes first. */
enum EuiHit { EUI_NONE = 0, EUI_MAP, EUI_ITEM, EUI_TABC, EUI_OWNER, EUI_MODE,
              EUI_SAVE, EUI_PLAY, EUI_RADAR, EUI_ACT, EUI_TOOL,
              EUI_ELEVRUNG, EUI_ELEVTOOL, EUI_ELEVBRUSH, EUI_ELEVGATE,
              EUI_ELEVIMPORT, EUI_ELEVNEXT, EUI_ELEVAUTO,
              EUI_SBRPAGE, EUI_SBRTOOL, EUI_SBRSLIDER,
              EUI_CLIFFITEM, EUI_VIEW,
              EUI_MENUBTN, EUI_MENUITEM, EUI_MODALBTN, EUI_MODALOPT, EUI_START,
              EUI_SCRIPTNODE, EUI_SCRIPTROW, EUI_SCRIPTVIEW,
              EUI_TEAMCARD, EUI_TEAMORDER, EUI_TEAMSLOT, EUI_TEAMFLAG,
              EUI_ENHCARD, EUI_ENHCLAUSE, EUI_ENHCHIP, EUI_TRACE, EUI_CHECK,
              EUI_WIRETEAM, EUI_RULEPIN, EUI_POPITEM, EUI_WATCHPIN, EUI_ZONEPIN,
              EUI_CARRIERBOX, EUI_CARRIERPIN, EUI_ENHZONEPIN, EUI_RENAME,
              EUI_DEAD };

/* The four tools and the one action on the left rail. Declared up here rather
   than beside the code that implements them, because the RAIL DRAWS them and the
   drawing comes first in this file. */
enum EditTool { TOOL_PLACE = 0, TOOL_MOVE, TOOL_PICK, TOOL_ERASE, TOOL_COUNT };

static const char* const TOOL_KEY[TOOL_COUNT]  = { "V", "M", "I", "X" };
extern const char* const TOOL_NAME[TOOL_COUNT];

extern int g_editTool;
extern int g_editDragObj;      /* index into g_objects while MOVE is dragging   */
extern int g_editDragCX, g_editDragCY;

/* THE SEVEN TERRAIN DRAWERS, grouped by the template's own INI name -- the same
   split the browser editor uses. Declared with the rest of the panel state because
   the draw needs them and comes first in this file. Cliffs (S*) are deliberately
   absent: they are derived from elevation, not painted. */
enum TerrGroup { TG_GROUND = 0, TG_WATER, TG_SHORE, TG_RIVER, TG_ROAD, TG_ROCK,
                 TG_BRIDGE, TG_COUNT };

extern const char* const TERR_GROUP_NAME[TG_COUNT];

/* The offered templates, per drawer, built once for the loaded theater. */
extern std::vector<int> g_terrList[TG_COUNT];
extern bool g_terrBuilt;
extern int  g_terrGroup;
extern int  g_terrArmed;        /* a template id, or -1 */
extern int  g_terrScroll;

/* The elevation tool's own controls: which rung the brush paints, which of the three
   tools is live, and how wide the brush is. */
extern int g_elevTierSel;      /* rung index; 1 is "ground"                    */
extern int g_elevTool;      /* 0 raise/lower, 1 graded pass, 2 ramp east    */
extern int g_elevBrush;      /* radius in blocks: 1, 2, 3 = 2x2, 4x4, 6x6    */
/* The last refusal, so the status card can show it rather than only the log. */
extern char g_elevWhy[220];

/* ---- THE SMOOTH BRUSH: the elevation panel's second page ---------------------------
 *
 * The rung tool paints TIERS over 2x2 blocks and dresses the step it makes with cliff
 * art. It cannot express a hill. This is the other half: a brush that writes
 * g_pack.corner directly, one byte a corner, and dresses nothing at all.
 *
 * TUNING IN ONE PLACE. Every number the brush's feel depends on is here, so a balance
 * pass edits this block and nothing else. The sliders' ranges are here for the same
 * reason: a range that lives at the use site is a range the readout can disagree with.
 *
 * SBR_TICK_HZ IS WHY THE BRUSH IS FRAMERATE INDEPENDENT, and it is not decoration. A
 * stroke is integrated at a FIXED timestep: the frame hands the brush its dt, the brush
 * banks it and consumes whole ticks. So the number of ticks a stroke applies, and the
 * order they are applied in, depend on how long the button was held and not on how many
 * frames were drawn in that time -- which makes the resulting bytes identical, bit for
 * bit, at any frame rate. An exponential whose per-step factor is linear in dt does NOT
 * have that property: N small steps do not compose into one big step.
 * ---------------------------------------------------------------------------------- */
#define SBR_TICK_HZ     120.0f   /* the fixed integration rate, ticks per second       */
#define SBR_SIZE_MIN      0.5f   /* CENTRE SIZE, in cells: the full-strength core      */
#define SBR_SIZE_MAX     10.0f
#define SBR_FALL_MIN      0.5f   /* FALLOFF, in cells: the ring that fades to nothing  */
#define SBR_FALL_MAX     14.0f
#define SBR_STR_MIN       0.05f  /* STRENGTH, a plain multiplier on the dose           */
#define SBR_STR_MAX       1.00f
#define SBR_RAISE_RATE   96.0f   /* raw height units per second, at weight 1, full str */
/* ERASE'S RATE, in FULL-WEIGHT SECONDS TO ARRIVE rather than e-folds per second. The
   first form was exp(-K * dose), which approaches the datum and never reaches it, so a
   second identical erase over ground the first had "finished" moved it again: measured on
   SCG01EA, a corner at the falloff edge went 117 to 103 to 96, still travelling. A tool
   called ERASE has to settle, or holding it twice is not the same as holding it once for
   longer. The ramp below is linear in dose and CLAMPED, so it lands on the datum exactly
   and stays there. 1/3 second keeps the old form's initial slope (both are 1 - K*dose for
   small dose), so the feel in the hand is unchanged and only the tail differs. */
#define SBR_ERASE_K       3.0f   /* reciprocal seconds at full weight; 1/K to arrive  */
#define SBR_MAX_DOSE     60.0f   /* a held button cannot integrate for ever            */
#define SBR_TRACK_GAP     4.0f   /* design units between a slider's text and its track */
#define SBR_TRACK_MIN    40.0f   /* the narrowest track a drag can still aim at        */
/* THE FLAT IS A PROPERTY OF THE MAP, NOT A CONSTANT, and getting that wrong is what
   turned ERASE into a digger.
 *
 * The director's line is that ERASE "paints the DEFAULT TERRAIN HEIGHT". The default is
 * whatever height this map calls the ground, and on a shipped pack that is NOT the byte
 * 64. load_pack re-zeroes the world on the MEDIAN corner byte over the playable rect and
 * keeps it in g_terrainBase, so byte == round(g_terrainBase * 64) is exactly the corner
 * whose drawn world y is 0.000. Measured on the packs that ship: SCG01EA 90, SCB01EA 108,
 * SCG09EA 128. None of them is 64.
 *
 * So erasing to 64 did not erase, it EXCAVATED. Measured on SCG09EA, at cell 32,7 --
 * flat, dry, and sitting exactly on that map's own ground -- a six second full-strength
 * ERASE took the height query from 0.0000 to -1.0000: a cell-deep pit dug in ground the
 * stroke was asked to leave alone.
 *
 * ERASE STILL DOES NOT GO THROUGH A TIER. It lands on the raw datum byte, because a
 * round trip through the five-rung ladder (0/64/128/191/255, ties down) loses up to 32
 * units a corner -- and on SCG01EA the datum, 90, is not on the ladder at all.
 *
 * ELEV_RUNG is declared with the elevation model further down and a new map really is
 * flattened to rung 1, so that stays the answer when there is no heightmap to ask. */
static unsigned char sbr_flat_byte(void);

/* The three sliders, as data, so the draw, the hit test, the handler, the headless verb
   and the readout all read one table instead of five copies of three ranges. */
enum { SBR_SLIDER_N = 3 };
struct SbrSlider {
    const char* name;
    float lo, hi;
    const char* unit;
};
extern const SbrSlider SBR_SLIDERS[SBR_SLIDER_N];

static const char* const SBR_PAGE_NAME[2] = { "TIERS", "SMOOTH" };
extern const char* const SBR_TOOL_NAME[3];

extern int   g_sbrPage;        /* 0 the rung tool, 1 the smooth brush             */
extern int   g_sbrTool;        /* 0 raise, 1 lower, 2 erase                       */
extern float g_sbrVal[SBR_SLIDER_N];
extern int   g_sbrDragSlider; /* the slider the held button is dragging          */
/* The last thing the brush refused, so the status card can say it rather than the log. */
extern char  g_sbrWhy[220];

/* THE UNLOCK, AND WHY IT IS ITS OWN FLAG rather than g_elevConverted.
 *
 * The director's rule is that the two tools share a map: the first smooth stroke makes
 * the rung tool usable on it, and the rung tool then paints normally and never asks to
 * CONVERT. That is exactly what elev_ready answers, so this is OR-ed into it.
 *
 * It is NOT g_elevConverted because CONVERT is a separate, deliberate, announced act
 * with its own "it cannot be undone" contract, and folding the two together would put
 * that act inside the undo stack by a side door. This flag IS in the undo snapshot --
 * see EditSnap -- because a stroke that unlocks the map has to be undoable as one
 * thing, heights and unlock together. */
extern bool  g_elevSmoothUnlock;
/* AND IT LIVES IN THE FILE, WHICH IT DID NOT.
 *
 * THE DEFECT. The flag was in memory and in EditSnap and nowhere else: a stroke unlocked
 * the rung tool, SAVE wrote the map, opening the map again locked it -- so the tool the
 * player had just earned was taken back by saving their work. And nothing cleared it
 * either, so the unlock from one map was still standing over the next one.
 *
 * WHY IT IS WRITTEN DOWN RATHER THAN DERIVED. Deriving it from the heights is the
 * tempting answer -- "corners off the ladder mean somebody smoothed this" -- and it is
 * wrong on the maps that matter: SCG01EA opens with 332 of its 728 counted corners off
 * the ladder, as shipped, untouched. Deriving would unlock every cartridge map on sight
 * and there would be nothing left for CONVERT to be.
 *
 * So it is an OpenCNC3D-owned key in [Basic], written the way OpenCNC3DKind and Enhanced are:
 * any previous copy dropped, a fresh one written only when it is true, and the 1995
 * engine ignoring a key it does not know. This holds what the map that is OPEN said, so
 * the map-change reset has something honest to reset to. */
extern bool  g_elevIniUnlock;

/* The elevation model lives further down, with the code that derives from it; the panel
   draws its state and comes first, as everything in this file does. */
static bool elev_ready(void);
extern int  g_elevOffLadder, g_elevTotal;

/* TUNING. Every number this feature turns on, in one place, because that is the rule
   and because a balance sweep over any of them has to find them together. */
#define AH_ARM_FRAMES    900UL  /* how long the REPLACE warning stays armed, frames */

/* THE AUTO HEIGHTMAP'S REPORT. Declared here for the same reason everything else on
   this panel is: the draw needs it and the draw comes first in this file. The fit that
   fills it in, and the overlay that draws it, live together far below.

   offBefore / offAfter ARE THE FEATURE'S OWN SAFETY PROPERTY, not decoration. The fit
   writes ground through the same ladder the rung tool derives from, so every corner it
   touches lands exactly on a rung and every corner it declines to touch is left at the
   byte it already had. offAfter can therefore never exceed offBefore, and a run where it
   does is the fit having gone off the ladder -- which is what locks the panel. Carried on
   the report so a gate reads one line instead of two readouts.

   stray IS THE SAME PROPERTY WITHOUT THE EXCUSE. offAfter can legitimately be non-zero on
   a map whose SHORELINE was already off the ladder, because the fit does not write the
   sea's corners at all. stray counts the corners still off the ladder that the sea does
   NOT touch, and there is no honest reason for one of those to exist: every corner the
   fit writes goes through ELEV_RUNG. A gate that reads stray is reading the invariant
   itself rather than a number with a caveat attached. */
struct AhReport {
    bool valid;
    int  places;        /* SLOPE placements recovered                     */
    int  orphans;       /* cliff cells no placement origin claimed        */
    int  wrote;         /* corners rewritten                              */
    int  moved;         /* corners whose byte actually changed            */
    int  held;          /* corners the sea uses, left exactly as they were */
    int  marked;        /* cells in the overlay, all reasons              */
    int  disagree, clamped;
    int  offBefore, offAfter;   /* playable corners off the ladder, either side */
    int  stray;         /* of offAfter, the ones the sea does NOT touch  */
    bool wetkept;       /* not one corner the sea uses moved             */
    int  gridW, gridH;  /* the grid the marks were taken on               */
};
extern AhReport      g_ah;
extern bool          g_ahArmed;
extern unsigned long g_ahArmedAt;
/* Called from the undo funnel and the restore, both of which are far above the fit. */
void ah_report_clear(void);

/* THE SEA'S OWN CORNERS AND THE SEA'S OWN CELLS. Both are defined far below, with the
   smooth brush and with the crossing rules; they are forward-declared here because the
   auto heightmap keeps off the water by exactly the same two rules, and a second copy of
   a rule is a second thing to get wrong. The brush already refuses a corner any of whose
   four cells is water, for the reason its own header gives: the water surface is built
   from the terrain's own corners, so raising one lifts the sea into a hill. */
bool sbr_corner_wet(int gx, int gy);
static bool edit_cell_is_water(int cx, int cy);
/* Recount the two numbers above from the corners as they stand. Declared here because
   the UNDO funnel calls it -- restoring a different set of heights changes the answer --
   and the undo funnel is a long way above the smooth brush that defines it. */
void sbr_recount_ladder(void);

/* Fly speed, declared here because the view bar prints it and the bar is drawn
   before the camera code that changes it. */
extern float g_camSpeed;

/* The waypoint numbers and the array itself, up with the rest of the panel state
   because the STARTS panel draws them and drawing comes first in this file. */
#define EDIT_WAYPT_COUNT 28
#define EDIT_WAYPT_HOME  26
#define EDIT_WAYPT_REINF 27
#define EDIT_MAX_PLAYERS 8          /* MAX_PLAYERS, defines.h:2565 (EIGHTPLAYERS) */
/* The house table above is written out to eight multiplayer seats. A brain with more of
   them would have houses offered that the table does not carry, which is a read past its
   end rather than a missing chip. */
static_assert(EUI_HOUSE_MAX >= EUI_HOUSE_N,
              "EUI_HOUSES is shorter than 4 + EDIT_MAX_PLAYERS");

extern int g_waypoint[EDIT_WAYPT_COUNT];
extern int g_waypointArmed;    /* which one the next map click places */

const char* edit_waypoint_label(int i);
/* How many player starts this map offers. Every valid waypoint in 0..25 is a start as
   far as Create_Units is concerned, capped at MAX_PLAYERS. */
static int edit_start_count(void)
{
    int n = 0;
    for (int i = 0; i < 26; i++) if (g_waypoint[i] >= 0) n++;
    return n > EDIT_MAX_PLAYERS ? EDIT_MAX_PLAYERS : n;
}

/* ------------------------------------------------------------------------------------
 *  TEXT SIZES, and why they are integers
 *
 *  sb_text renders C&C's own FONT.SHP, a BITMAP font: it snaps the scale to a whole
 *  number and the quad to whole pixels, because a fractionally scaled bitmap glyph
 *  samples its neighbour in the atlas and "BUILD" comes out "DLILD" (cnc_sidebar.h:310).
 *
 *  So asking for 0.85x does not give a smaller glyph -- it gives the SAME glyph, rounded
 *  back up. Every "small" label in this panel was therefore drawn full size while the
 *  layout had budgeted the smaller width for it, and the two ran into each other. That
 *  is the text the project owner could not read.
 *
 *  There are two sizes, one step apart, and no others. Anything that wants to be smaller
 *  gets EUI_TS; anything bigger gets EUI_TL. Layout measures with sb_text_w, which snaps
 *  identically, so what is measured is what is drawn.
 * ---------------------------------------------------------------------------------- */

#define EUI_T(base)  (base)                                    /* body            */
/* ONE SIZE IN THE PANEL, and hierarchy carried by COLOUR instead.
 *
 * This used to be "one step down", and the step is not typographic: the font is an 8x11
 * bitmap drawn at whole-number scales only, so a step down from body is a step to HALF.
 * On a Retina display the panel's body text lands at about 11 points, which makes the
 * small text about FIVE -- and 77 of the panel's 280 text draws used it. That is the
 * "uneven, and in many places unreadable" the project owner reported three times, and no amount of
 * tuning the small size fixes it, because between 5pt and 11pt there is nothing to pick.
 *
 * So the panel now draws one size. It already leans hard on colour -- gold for what is
 * selected, cyan for a value, dim for a label, faint for context, red for a refusal --
 * and that is a real hierarchy, legible at any size, rather than a fake one made of
 * pixels nobody can resolve. EUI_TL survives for the two or three genuine titles. */
#define EUI_TS(base) (base)
#define EUI_TL(base) ((base) + 1.0f)                           /* one step up     */

/* The panel's text goes through ef_* (edit_font.h): a real proportional face, baked at
   a ladder of sizes and drawn 1:1. The game keeps FONT.SHP; the tool does not. */

/* ------------------------------------------------------------------------------------
 *  MISSION SCRIPTING
 *
 *  A Tiberian Dawn trigger is one line: name = event, action, data, house, team,
 *  persistence (trigger.cpp:988). One event paired with one action -- no flow, no AND,
 *  no OR, no variables. That is the whole language the 1995 engine has.
 *
 *  TWO TIERS, which is the project owner's call and the right one.
 *
 *      NATIVE    only constructs the cartridge itself can run. Compiles to [Triggers]
 *                and [TeamTypes] exactly, so the mission plays on anything -- including
 *                the real DOS game.
 *      ENHANCED  adds what the 1995 format cannot express: conditions combined with AND
 *                and OR, counters, and rules that fire on state the engine never
 *                exposed. These need our own evaluator, so a mission that uses one is
 *                tagged and will only run in Enhanced mode.
 *
 *  The tier is not a mode the editor is in -- it is a property of the MISSION, derived
 *  from what it actually uses. A map stays universal until the moment it uses something
 *  that cannot be universal, and then it says so.
 * ---------------------------------------------------------------------------------- */

/* The cartridge's own tables, verbatim (trigger.cpp:68-103). Order is the wire format:
   the INI stores the NAME, and these are the only spellings it accepts. */
extern const char* const TRIG_EVENT[17];
#define TRIG_EVENT_N ((int)(sizeof(TRIG_EVENT) / sizeof(TRIG_EVENT[0])))

extern const char* const TRIG_ACTION[18];
#define TRIG_ACTION_N ((int)(sizeof(TRIG_ACTION) / sizeof(TRIG_ACTION[0])))

/* What a designer would call these, and what the parameter MEANS. The INI spellings
   above are abbreviations from a 1995 dialog box; nobody should have to read
   "# Bldgs Dstr." and work out that the number is a count. */
extern const char* const TRIG_EVENT_HUMAN[17];
extern const char* const TRIG_ACTION_HUMAN[18];

/* Which events read the Data field, and what it counts (trigger.cpp, Event_Need_Data).
   Time is in TENTHS OF A MINUTE -- one unit is six seconds -- which is the single
   easiest thing to get wrong in this format. */
static bool trig_event_has_data(int e)
{
    return e == 10 /* Credits */ || e == 11 /* Time */ ||
           e == 12 /* # Bldgs */ || e == 13 /* # Units */ ||
           e == 16 /* Built It */;
}

/* Which of the other fields this event actually reads. There are three Spring
   overloads in the engine and they do not share an action body, so which route an
   event takes decides what its trigger can even mean:
     - a ZONE is read only on the cell route, and Player Enters is the only event on it
     - a TAG is read only on the object route
     - the HOUSE field is inert on the purely object-routed events
   (trigger.cpp:158-232, Event_Need_Object / Event_Need_House.) The editor offers all
   of them regardless -- you may well set the event last -- but it says which ones this
   event will ignore, rather than leaving a dead zone to be discovered in play. */
static bool trig_event_reads_zone(int e)  { return e == 1; }
static bool trig_event_reads_tag(int e)   { return e >= 1 && e <= 5; }
static bool trig_event_reads_house(int e) { return e == 1 || (e >= 6 && e <= 16); }

const char* trig_struct_name(int data);
static bool trig_action_has_team(int a)
{
    return a == 4 /* Create Team */ || a == 5 /* Dstry Teams */ || a == 7 /* Reinforce. */;
}

struct EditTrigger {
    char name[8];        /* max 4 chars + NUL; the engine truncates past that */
    int  event, action;
    int  data;
    char house[16];
    char team[16];
    int  persist;        /* 0 volatile, 1 semi-persistent, 2 persistent */
};

extern std::vector<EditTrigger> g_triggers;
extern int  g_trigSel;
extern bool g_trigDirty;      /* the editor changed them; write ours, not theirs */

static int trig_name_index(const char* nm, const char* const* tab, int n)
{
    for (int i = 0; i < n; i++) if (!strcasecmp(tab[i], nm)) return i;
    return 0;
}

void edit_read_triggers(const char* path);

/* --- TEAM TYPES ---------------------------------------------------------------------
 *
 *  A trigger's action is usually "create a team" -- 32% of every action across the
 *  campaign, the single commonest thing a rule does. The team it names is the actual
 *  content: which units, how many, and the order list they follow. Until now the editor
 *  carried [TeamTypes] through untouched, so a rule could point at a team but you could
 *  not make one.
 *
 *  The line format (teamtype.cpp:158-163, plus two trailing flags the comment forgets):
 *
 *      Name = House,Roundabout,Learning,Suicide,Autocreate,Mercenary,
 *             Priority,MaxAllowed,InitNum,Fear,
 *             ClassCount,Class:Num,...,  MissionCount,Mission:Arg,...,
 *             Reinforcable,Prebuilt
 *
 *  Field 5 is labelled "Spy" in the original comment and parsed into IsAutocreate. The
 *  comment is wrong and the code is right; this uses the code's name.
 *
 *  Limits that are real crashes rather than rejections, so they are enforced here:
 *  the whole value must stay under 255 characters (Fill_In strcpy's it into a 256-byte
 *  stack buffer), at most 5 member classes, at most 20 orders.
 * ---------------------------------------------------------------------------------- */

#define TEAM_CLASS_MAX    5
#define TEAM_MISSION_MAX 20
#define TEAM_LINE_MAX   255

/* teamtype.cpp:55-69. Names carry spaces and, for Attack Civil., a trailing period;
   Mission_From_Name matches them case-insensitively and exactly, so they are
   reproduced character for character. */
#define TEAM_MIS_N 12
extern const char* const TEAM_MIS[TEAM_MIS_N];
/* What the argument counts, which differs per order and is the easiest thing to get
   wrong: 0 = a duration in six-second units, 1 = a waypoint, 2 = a raw cell number,
   3 = an order index to jump to, 4 = a raw target value the editor cannot author. */
static const unsigned char TEAM_MIS_ARG[TEAM_MIS_N] = {
    0, 0, 0, 0, 0, 1, 2, 0, 0, 3, 4, 1
};

struct EditTeamClass   { char code[10]; int num; };
struct EditTeamMission { int mission; int arg; };

struct EditTeam {
    char name[10];              /* max 8 chars; type.h:268 truncates past that      */
    char house[16];
    int  roundabout, learning, suicide, autocreate, mercenary;
    int  priority, maxallowed, initnum, fear;
    int  nclass;   EditTeamClass   cls[TEAM_CLASS_MAX];
    int  nmission; EditTeamMission mis[TEAM_MISSION_MAX];
    int  reinforcable, prebuilt;
};

extern std::vector<EditTeam> g_teams;
extern int  g_teamSel;
extern int  g_teamOrder;       /* which order in the list is being edited      */
extern int  g_teamMember;       /* which member slot the type/count rows act on */
extern bool g_teamDirty;

/* SCRIPT mode shows one of two things: the rules, or the teams they call up. */
extern int g_scriptView;        /* 0 rules, 1 teams, 2 enhanced */

void edit_team_defaults(EditTeam* t);

static int edit_team_by_name(const char* nm)
{
    if (!nm || !*nm) return -1;
    for (size_t i = 0; i < g_teams.size(); i++)
        if (!strcasecmp(g_teams[i].name, nm)) return (int)i;
    return -1;
}

void edit_read_teams(const char* path);

int edit_team_line(const EditTeam& t, char* out, int cap);

/* The types a team may contain. Buildings cannot be members -- teamtype.cpp:316-338
   tries infantry, then units, then aircraft, and never buildings -- so the picker is
   built from those three groups only. Aircraft are not in EDIT_ITEMS (nothing places
   them on a map) but they are legal members, reachable only via reinforcement, so the
   four names are carried here. */
static const char* const TEAM_AIRCRAFT[4] = { "A10", "ORCA", "TRAN", "HELI" };

static int edit_team_type_n(void)
{
    return EDIT_KIND_N[EDIT_KIND_INFANTRY] + EDIT_KIND_N[EDIT_KIND_UNIT] + 4;
}

const char* edit_team_type_at(int i);

static int edit_team_type_index(const char* code)
{
    for (int i = 0; i < edit_team_type_n(); i++)
        if (!strcasecmp(edit_team_type_at(i), code)) return i;
    return 0;
}

/* Which rule owns each cell, as an index into g_triggers, or -1. Stored by index rather
   than by name so a rename cannot orphan a zone. */
extern short g_cellTrig[EDIT_GRID_MAX];
extern bool  g_zoneDirty;
/* While this is on the canvas stands aside and the map is live, so a zone is painted
   where it actually is rather than on a diagram of it. */
extern bool  g_zonePaint;
/* Same idea for objects: while this is on, clicking one attaches the selected
   rule to it rather than placing or selecting anything. */
extern bool  g_tagMode;
extern int   g_zoneBrush;        /* radius in cells: 1, 2, 3 */

static void edit_zones_clear(void)
{
    for (int i = 0; i < EDIT_GRID_MAX; i++) g_cellTrig[i] = -1;
    g_zoneDirty = false;
}

static int edit_trigger_by_name(const char* nm)
{
    if (!nm || !*nm) return -1;
    for (size_t i = 0; i < g_triggers.size(); i++)
        if (!strcasecmp(g_triggers[i].name, nm)) return (int)i;
    return -1;
}

/* TRACE. A rule you have written is a claim about the future, and the only honest way to
   check it is to let the future happen. Time triggers poll every 90 ticks, so a rule set
   for half an hour is 27,000 ticks away -- unwatchable live, about half a minute
   headless. This runs the mission with nothing drawn, records the tick each rule fires
   on, and comes back to the editor with the answer written on the cards.
   Declared up here with the rest of the panel's state, because the button draws it. */
extern int  g_editTraceReq;
extern int  g_editTraceMin;      /* how many mission-minutes to run */

/* What the last trace found for one rule: the tick it fired on, -1 for "ran and it never
   fired", or -2 for "no trace has been run". The distinction matters -- a rule with no
   badge is unknown, and a rule with a red one is DEAD, and conflating them would make
   the feature worse than useless. */
/* Any change to the script throws the last trace away. A verdict that describes a rule
   you have since edited is worse than no verdict: it looks like evidence. */
static void edit_check_dirty(void);   /* defined with the check, further down */

static void edit_trace_invalidate(void)
{
    edit_check_dirty();
    if (!g_traceRan) return;
    g_traceRan = 0;
    g_traceFired.clear();
    g_traceEnhFired.clear();
}

static int edit_trace_of(const char* name)
{
    if (!g_traceRan) return -2;
    std::map<std::string, int>::const_iterator it = g_traceFired.find(name);
    return it == g_traceFired.end() ? -1 : it->second;
}

/* THE NO-GO OVERLAY. Every cell nothing can be built on, marked on the ground.
 *
 *  The status card already names the cell that refuses a placement, which answers "why
 *  not here". It does not answer "then where", and a person hunting for somewhere a
 *  Weapons Factory will actually fit was clicking around one cell at a time to find out.
 *
 *  It comes on by itself whenever something is armed, because that is exactly when the
 *  question is live, and the pin keeps it on the rest of the time. */
extern bool g_nogoPin;

extern int g_editOwner;

/* WHERE THE POINTER IS, and what is under it. The game hides the OS cursor and draws
   its own pointer inside draw_frame(), which is UNDER this panel -- so over the sidebar
   there was no pointer at all, and an interface you cannot see yourself pointing at
   reads as an interface that does not respond. The panel draws its own arrow and its
   hover states from these. */
extern float g_euiMouseX, g_euiMouseY;
extern int   g_euiHotKind;   /* an EuiHit -- what the pointer is over            */
extern int   g_euiHotArg;

/* Whether UNDO / REDO / REVERT can do anything right now, so the buttons render dim
   when they cannot. Defined with the undo stack, far below; declared here because the
   panel draws them. */
static bool eui_action_live(int i);

/* The five palettes. Codes only -- the cameo art and the footprint come from tables that
   already exist, so this is the one list the editor has to carry. */

extern int g_editTab;
extern int g_editArmedTab;
extern int g_editScroll;

/* --- primitives ------------------------------------------------------------------- */

void eui_rect(float x, float y, float w, float h, unsigned c, float a);

void eui_frame(float x, float y, float w, float h, unsigned c, float a);

/* A panel: fill, a lighter top edge, a frame. The mockup's cards read as raised without
   any rounding, which GL immediate mode cannot do cheaply and Glide cannot do at all. */
static void eui_panel(float x, float y, float w, float h, unsigned fill)
{
    eui_rect(x, y, w, h, fill, 0.96f);
    eui_rect(x, y, w, 1, 0xffffff, 0.06f);
    eui_frame(x, y, w, h, EUI_LINE, 0.9f);
}

/* WHAT AN ITEM WITH NO CAMEO DRAWS INSTEAD OF A DARK BOX.
 *
 * Cameos are sidebar art: the cartridge pack is what the ROM's sidebar carried, which also
 * includes UI plates, not only things a player can build. It holds fifty-three records
 * (fifty-two at 32x25 plus RMBO at 32x24); the palette holds a hundred and forty-one placeable items, so
 * ninety-eight tiles have no cartridge art and used to fill one flat rectangle each --
 * thirty-two of thirty-two TERRAIN, forty-two of sixty-one BUILDING, thirteen of twenty
 * INFANTRY, eight of twenty-two UNIT, two of five WALL and the one TIBERIUM field. A page
 * of civilian buildings was a grid of identical dark squares with a serial number
 * underneath.
 *
 * Four of those ninety-eight get a picture rather than a fallback. The two fences and the
 * two boats were never buildable on the console, so the cartridge set never drew them, but
 * the true-colour set does and sb_cameo_true hands it over. Ninety-four are left.
 *
 * No art is invented to close those. The fallback draws two facts the item's own row
 * already carries and the palette never showed: its display NAME, which is what tells
 * V01 from V02, and its FOOTPRINT -- the cells it occupies and which of them is the
 * cell under the pointer. Those two separate seventy of the ninety-four on
 * sight. The other twenty-four cannot be separated and it is worth being plain about
 * why: they are all terrain, ten tree types share the name "Tree" and one cell at the
 * same offset, and the table holds nothing else about them. For those the code strip
 * under the tile stays the only distinguisher, and closing it needs a rendered preview
 * of the model rather than a fallback. That gap is registered.
 */
static const EditItem* eui_item_by_code(const char* code)
{
    if (!code || !code[0]) return NULL;
    for (int i = 0; i < EDIT_ITEM_N; i++)
        if (!strcasecmp(EDIT_ITEMS[i].code, code)) return &EDIT_ITEMS[i];
    return NULL;
}

unsigned eui_kind_tone(int kind);

void eui_footprint_plan(float x, float y, float w, float h,
                               const EditItem* it, float ts);

void eui_cameo(float x, float y, float w, float h, const char* code, float ts);

/* --- layout ----------------------------------------------------------------------- */

struct EuiLayout {
    float railW;                 /* the left tool rail                             */
    float barY, barH;            /* the view bar, across the bottom of the map     */
    float toolSz, toolY0;        /* button size, and where the stack starts        */
    float camY;                  /* the camera action, pinned to the bottom        */
    float s;                     /* pixels per design unit, from eui_scale()       */
    float topH;                  /* the title bar, scaled                          */
    float gap;                   /* the grid gutter, scaled                        */
    float sideX, sideW;          /* the sidebar                                    */
    float radarX, radarY, radarW, radarH;
    float modeY, modeH, modeW;   /* three tabs across                              */
    float ownerY, ownerH, ownerW;   /* ONE chip: the strip is ownerRows of these     */
    float ownerGap;                 /* between chips, across and down                */
    int   ownerRows;
    float catY, catH, catW;      /* the category tabs, seven in either mode        */
    float gridX, gridY, gridW, gridH;
    float tileW, tileH; int cols;
    float lintY, lintH;
    float actY, actH;            /* undo/redo/revert row                           */
    float saveY, saveH;
    float playY, playH;
};

/* HOW MANY CATEGORY TABS THE STRIP HAS, forward-declared because the layout needs the
   count and this file is ordered drawing-first, which puts the answer two hundred lines
   below. Note it BUILDS the terrain drawers on its first call in TERRAIN mode: that is
   idempotent, pure over the loaded pack and the static template table, and unreachable
   before the pack is loaded, so the layout is a safe caller. */
static int eui_cat_count(void);

/* THE OWNER CHIP STRIP IS FOUR COLUMNS AND AS MANY ROWS AS THE ROSTER NEEDS.
 *
 * Four and not twelve, measured rather than chosen by eye: at the eight window sizes and
 * two backing scales the layout harness runs, twelve chips across leave each one 15 to 38
 * device pixels wide, while the longest label the roster carries wants 51 to 79 in this
 * panel's own face. One row of the whole roster cannot be read at any size this editor is
 * tested at. A scrolling strip would fit but hides most of the houses, which is the one
 * thing a strip of owner chips exists not to do; a dropdown fits and hides all of them.
 * Four columns keeps every chip exactly the width it has always had, so a singleplayer
 * map -- which offers four houses and takes one row -- lays out to the same numbers it
 * did before this existed, and a skirmish map grows two rows downwards.
 *
 * Both counts are forward-declared for the same reason eui_cat_count is: the layout needs
 * them, and the map's kind that decides them is declared a long way below this point in a
 * file that is ordered drawing-first. */
#define EUI_OWNER_COLS 4
#define EUI_OWNER_GAP  4.0f     /* design units, the gap the chips already had */
static int eui_owner_n(void);
static int eui_owner_rows(void);

void eui_layout(int fbw, int fbh, EuiLayout* L);

void eui_owner_chip_rect(const EuiLayout* L, int i,
                                float* x, float* y, float* w, float* h);

/* --- tool icons, drawn rather than loaded -------------------------------------------
 *
 *  The browser uses inline SVG symbols. There is no SVG here and no icon sheet, but
 *  these are four simple shapes and drawing them as triangles and lines is less work
 *  than baking another asset -- and it scales with the panel for free, which a bitmap
 *  would not.
 * ---------------------------------------------------------------------------------- */

void eui_line(float x0, float y0, float x1, float y1, float w, unsigned c, float a);

static void eui_tri(float ax, float ay, float bx, float by, float cx, float cy,
                    unsigned c, float a)
{
    glColor4f(EUI_RGB(c), a);
    glBegin(GL_TRIANGLES);
    glVertex2f(ax, ay); glVertex2f(bx, by); glVertex2f(cx, cy);
    glEnd();
}

void eui_icon(int tool, float cx, float cy, float d, unsigned col);

void eui_draw_rail(const EuiLayout* L, int fbh, float t1);

/* --- the spinning coin ------------------------------------------------------------- *
 *
 *  The GDI eagle, turned about its vertical axis in the title bar. There is no mesh for
 *  it and it does not need one: a disc spun about its own axis projects to a rectangle
 *  of the same height and a cosine-narrowed width, so scaling x by cos(t) IS the
 *  rotation, exactly. The dark side of the turn is dimmed rather than flipped, which is
 *  what sells it as a solid coin rather than a flapping card.
 *
 *  Driven off the editor's clock (g_editFrame), which takes a fixed step in an automated
 *  run, so two --shot runs of the same scenario stay byte-identical.
 * ---------------------------------------------------------------------------------- */

extern GLuint g_euiEmblemTex;

void eui_coin(float cx, float cy, float r, unsigned long frame);

/* The category strip is mode-dependent: seven object kinds, or seven terrain families.
   One place answers, so the draw, the hit test and the test harness cannot disagree. */
void edit_terrain_build(void);

static int eui_cat_count(void)
{
    if (g_editMode == 1 && !g_terrBuilt) edit_terrain_build();
    return (g_editMode == 1) ? (int)TG_COUNT : (int)EDIT_KIND_COUNT;
}
static const char* eui_cat_name(int i)
{
    return (g_editMode == 1) ? TERR_GROUP_NAME[i] : EDIT_KIND_NAME[i];
}
static int eui_cat_n(int i)
{
    return (g_editMode == 1) ? (int)g_terrList[i].size() : EDIT_KIND_N[i];
}
static int eui_cat_sel(void)      { return (g_editMode == 1) ? g_terrGroup : g_editTab; }
static int eui_grid_scroll(void)  { return (g_editMode == 1) ? g_terrScroll : g_editScroll; }
static int eui_grid_n(void)       { return eui_cat_n(eui_cat_sel()); }

void eui_sea_vert(float u, float v, float px, float py);

void eui_thumb_sea_quads(float ox, float oy, float c, int tw, int th,
                                const unsigned char* sea, float us, float vs);

void eui_thumb_sea(float ox, float oy, float c, int tw, int th,
                          const unsigned char* sea);

void eui_template_thumb(float x, float y, float w, float h, int tid);

/* THE CLIFF DRAWER under ELEVATN: every slope template this theater has art for,
   stampable by hand -- the worst-case tool for any seam the automatic dressing gets
   wrong. Arming SHARES g_terrArmed with the terrain tab, so the stroke, the undo and
   the stamp path are all the ones that already exist; picking an elevation TOOL
   disarms it so the two never fight over a click. Geometry lives HERE, once, and the
   draw and the hit test both call it -- the two cannot drift. */
static bool eui_is_slope(int tid)
{
    if (tid < 0 || tid >= EDIT_TEMPLATE_COUNT) return false;
    const char* n = EDIT_TEMPLATES[tid].name;
    return n[0] == 'S' && n[1] >= '0' && n[1] <= '9';
}

int eui_cliff_list(int* out, int nmax);

/* ------------------------------------------------------------------------------------
   THE WAY IN TO THE HEIGHTMAP IMPORTER.

   The importer itself is far below and has been provable for a while; what it had no
   route from was a person. Three shapes were weighed.

     A NATIVE FILE DIALOG is a new dependency on two desktop platforms and a third API
     again on the retro box this has to build for, all for one button. Refused.
     THE FILE BESIDE THE MAP -- one image named after the scenario -- needs no picker at
     all, and the importer already carries that fallback. But it allows exactly ONE
     heightmap per map, so comparing two drafts of a plateau means renaming files in
     another program, which is the point at which an author gives up on the feature.
     THE FOLDER IS THE PICKER. Every PNG and PCX in user_maps is offered, which is the
     shape the Open dialog already uses on that same directory, and the image named
     after the map is preselected so the beside-the-map convention still works without
     being the only thing that works. Chosen.

   The scan is LAZY AND CACHED, the way the map list's is -- a directory read every frame
   for a control nobody is looking at is a hundred of them a second. That is also why the
   chip looks again before it steps: a picture saved into the folder while the editor is
   open is the normal case, not the odd one.

   Geometry lives here, once, and the draw and the hit test both call it, exactly as the
   cliff cells below do. The two cannot drift. */
static void edit_userdir(char* out, int n);                  /* with the map list      */
void edit_toast(unsigned colour, const char* what, const char* detail);
int  elev_import_image(const char* path, char* why, int whyN);
static inline int elev_bw(void);                             /* with the tier model    */
static inline int elev_bh(void);

#define ELEV_IMG_MAX  64
#define ELEV_IMG_NAME 64
#define ELEV_IMG_NONE "no PNG and no PCX in user_maps -- paint one, put it there, " \
                      "and click again"
extern char g_elevImg[ELEV_IMG_MAX][ELEV_IMG_NAME];
extern char g_elevImgFor[32];      /* the map the preselect below was made for */
extern int  g_elevImgN;
extern int  g_elevImgSel;
extern bool g_elevImgBuilt;

/* Built, and built for THIS map. Opening another map does not change the folder, but it
   does change which picture in it is the map's own, and an armed heightmap belonging to
   the map before this one is the kind of wrong default that gets clicked. */
static bool elev_imglist_current(void)
{
    return g_elevImgBuilt && !strcmp(g_elevImgFor, g_editScen);
}

void elev_scan_images(void);

/* Where the import row starts: catY, the ladder, the three tools, the brush, then air.
   One walk, called by everything below, so the row and the cliff drawer under it cannot
   disagree about where the panel has got to. */
#define ELEV_IMPORT_H 30.0f
static float eui_elev_import_top(const EuiLayout* L)
{
    const float S = L->s, pad = EUI_PAD * S;
    return L->catY + (32 * S + pad) + 3 * (34 * S + 4 * S) + pad + 30 * S + 8 * S;
}

bool eui_elev_import_rect(const EuiLayout* L, int which,
                                 float* x, float* y, float* w, float* h);

/* ------------------------------------------------------------------------------------
 *  THE AUTO HEIGHTMAP'S ROW, AND WHY IT IS BELOW THE IMPORT ROW RATHER THAN ABOVE IT
 *
 *  Above it costs the import button a window size, and that is measured rather than
 *  guessed: --uitest walks sixteen size/backing pairs, IMPORT HEIGHTMAP answers a click
 *  at twelve of them with this row absent, and at ELEVEN with a 36-unit row inserted
 *  above it, because the shortest frames have about one row of slack between the brush
 *  and the status card. Below it, eui_elev_import_top is not touched at all, so the
 *  import row is byte-identical at all sixteen and stays at twelve. What moves instead
 *  is the cliff drawer, which already drops the cells it cannot fit and already says
 *  "+N MORE BELOW" when it does.
 *
 *  IT HAS TWO PLACES, BECAUSE THE PANEL HAS TWO STATES. On a map that is on the ladder
 *  it is this row. On a map that is NOT, the panel draws the conversion gate INSTEAD of
 *  the whole page -- and that map is precisely the one this feature exists for, so the
 *  button lives on the gate card too, under CONVERT THIS MAP, as the reading alternative
 *  to the erasing one. ONE rect function for both, so the draw, the hit test and
 *  --uitest cannot disagree about which of the two is showing.
 * ---------------------------------------------------------------------------------- */
#define ELEV_AUTO_H   30.0f     /* the row's height on the tier page, design units   */
#define ELEV_AUTO_GAP  6.0f     /* air between the import row and it                 */
/* ITS TOP ON THE GATE CARD, AND THE CAPTION ABOVE IT. CONVERT THIS MAP is a 34-unit
   button at 140, so it ends at 174, and the line that says what else is behind the gate
   has to start below that or the button paints over it -- which is exactly what happened
   the first time this row was fitted in, at a caption y of 168. The caption is a t1 line
   and a t1 line on this card is 14 units tall (50, 64, 78, 92 above it), so 178 clears
   the button by 4 and the row clears the caption by 8. Both numbers are constants rather
   than literals in the draw because the harness reports the clearances and G192 reads
   them, and a report computed from a different number than the draw uses is a report
   that certifies nothing. */
#define ELEV_GATE_CAPY 178.0f   /* the caption's y, under CONVERT THIS MAP           */
#define ELEV_GATE_CAPH  14.0f   /* and the height a t1 line occupies on this card    */
#define ELEV_AUTO_GATEY 200.0f  /* the fit's own top, under that caption             */
#define ELEV_AUTO_GATEH  34.0f  /* and its height there, matching CONVERT's          */

static float eui_elev_auto_top(const EuiLayout* L)
{
    const float S = L->s;
    return eui_elev_import_top(L) + (ELEV_IMPORT_H + ELEV_AUTO_GAP) * S;
}

bool eui_elev_auto_rect(const EuiLayout* L, float* x, float* y, float* w, float* h);

void elev_import_cycle(void);

void elev_import_selected(void);

static float eui_cliff_top(const EuiLayout* L)
{
    const float S = L->s, pad = EUI_PAD * S;
    /* catY, the ladder, the three tools, the brush, the import row and the auto
       heightmap row under it -- the same walk eui_draw_elev and the hit test make. */
    return eui_elev_auto_top(L) + ELEV_AUTO_H * S + pad + 12 * S;
}

bool eui_cliff_cell_rect(const EuiLayout* L, int k,
                                float* x, float* y, float* w, float* h);

/* ------------------------------------------------------------------------------------
 *  THE ELEVATION PANEL HAS TWO PAGES, AND THE FIRST ONE MAY NOT MOVE BY ONE PIXEL
 *
 *  The tier tool's page is the one this editor has always had, and it is not being
 *  redesigned: it starts at L->catY, its RUNG caption sits 12*S above that, and every
 *  row below is measured from there. So the page selector CANNOT be a tab strip laid
 *  across the top of the page -- that pushes every row down by its own height, which
 *  collides the caption with the tabs at every window size, walks the brush row into
 *  the action row at the short ones, and is exactly the regression this arrangement
 *  exists to avoid.
 *
 *  THE TABS GO IN THE OWNER-CHIP BAND INSTEAD, which ELEVATN does not use. The chip
 *  strip is drawn for OBJECTS only (a tile has no house); TERRAIN puts a caption there
 *  and SCRIPT puts its RULES / TEAMS / ENHANCED switch there -- so this is the panel's
 *  own established place for a per-mode switch, and the precedent to copy is that one.
 *  Vertically it costs the page NOTHING: eui_elev_top is L->catY, unchanged, so both
 *  pages begin where the tier page has always begun.
 *
 *  It stops 14*S above catY rather than filling the band, because the page below draws
 *  its own small caption at catY - 12*S and text is drawn from its TOP. Two design
 *  units of air, measured against the caption rather than guessed at.
 * ---------------------------------------------------------------------------------- */

/* Where either page starts. One function, so the claim "the tier page did not move" is
   a thing a gate can read rather than a thing a reader has to believe. */
static float eui_elev_top(const EuiLayout* L) { return L->catY; }

bool eui_sbr_tab_rect(const EuiLayout* L, int i,
                             float* x, float* y, float* w, float* h);

/* ---- the smooth page's own walk ----------------------------------------------------
 *
 *  ONE running total, called by the draw, the hit test, the handler and the layout
 *  harness, so none of them can work it out again and get a different answer. Every row
 *  reports whether it FITS above the status card, because at four of the sixteen sizes
 *  the harness walks there is only about 102 design units between eui_elev_top and
 *  L->lintY, and a control drawn past that lands on the readout.
 *
 *  MEASURED, at the tightest of those four (1280x480 backing 2.0): lintY - catY is
 *  82.49 px at S=0.7782, which is 106.0 design units, so the bound is 102 after the
 *  4*S margin. The tool row and all three sliders come to 98 and fit; the help block
 *  starts at 105 and is the row that gets cut. That is why the help text is LAST and
 *  why its top is a different expression from any slider's -- the two resolving to the
 *  same number is how help text ends up drawn over a slider. */
#define SBR_TOOLH   28.0f      /* the RAISE / LOWER / ERASE row                       */
#define SBR_SLIDH   18.0f      /* one slider track                                    */
#define SBR_SLIDG    3.0f      /* between sliders                                     */
#define SBR_HELPLN  11.0f      /* one line of help                                    */
#define SBR_HELP_N  4

static float eui_sbr_tools_top(const EuiLayout* L) { return eui_elev_top(L); }

static float eui_sbr_sliders_top(const EuiLayout* L)
{
    const float S = L->s;
    return eui_sbr_tools_top(L) + SBR_TOOLH * S + EUI_PAD * S;
}

static float eui_sbr_help_top(const EuiLayout* L)
{
    const float S = L->s;
    return eui_sbr_sliders_top(L)
         + (float)SBR_SLIDER_N * (SBR_SLIDH + SBR_SLIDG) * S + EUI_PAD * S;
}

/* Does a row of height h with its top at y clear the status card? The one bound, so a
   row that the draw skips is a row the hit test skips. */
static bool eui_sbr_fits(const EuiLayout* L, float y, float h)
{
    return y + h <= L->lintY - 4 * L->s;
}

bool eui_sbr_tool_rect(const EuiLayout* L, int i,
                              float* x, float* y, float* w, float* h);

bool eui_sbr_slider_rect(const EuiLayout* L, int i,
                                float* x, float* y, float* w, float* h);

void eui_sbr_track(const EuiLayout* L, int i, float x, float w,
                          float* tx, float* tw);

/* The value a pointer at px means for slider i, and the value it is showing now. Both
   sides of the same mapping, in one place, so the knob cannot be drawn somewhere the
   click does not mean. */
static float eui_sbr_slider_t(int i)
{
    const SbrSlider* d = &SBR_SLIDERS[i];
    float t = (g_sbrVal[i] - d->lo) / (d->hi - d->lo);
    return t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
}

void eui_sbr_slider_drag(const EuiLayout* L, int i, float px);

void eui_draw_elev_tabs(const EuiLayout* L, float t1);

void eui_draw_sbr(const EuiLayout* L, float t1);

void eui_draw_elev(const EuiLayout* L, float t1);

/* ------------------------------------------------------------------------------------
 *  THE MAP MENU, AND MODALS
 *
 *  the project owner's note: the map browser must not stand between double-clicking the app and
 *  seeing a map. So the launcher opens the last map straight away, and choosing a
 *  different one -- or making one -- is a menu inside the editor, where it belongs.
 *
 *  A modal here is a real modal: while one is up it takes every click, and the panel
 *  and the map behind it take none. That is the whole reason the 1995 pause dialog was
 *  such a trap when it opened over the editor, and it is worth not repeating.
 * ---------------------------------------------------------------------------------- */

enum EuiModal { MODAL_NONE = 0, MODAL_NEW, MODAL_OPEN, MODAL_CHECK, MODAL_SAVEAS };

/* --- MISSION CHECK ------------------------------------------------------------------
 *
 *  What is wrong with this map, said in sentences.
 *
 *  Sixteen triggers in the shipped campaign never fire, and every one of them is a rule
 *  that LOOKS fine: the event is real, the action is real, the house is right. What is
 *  missing is a connection -- a rule that waits for an object to be destroyed and is
 *  attached to no object, a rule that names a team the mission does not have, a team
 *  whose Move order points at a waypoint nobody placed. None of that is visible in the
 *  file and none of it is an error to the engine. It is simply a rule that never fires.
 *
 *  This is the check for exactly that class of thing. It is not a linter for style; every
 *  row here is a claim that something in the mission cannot work, or a warning that it
 *  probably does not do what it looks like it does.
 * ---------------------------------------------------------------------------------- */

enum CheckLevel { CHK_OK = 0, CHK_WARN, CHK_ERROR };

struct CheckRow {
    unsigned char level;
    char what[96];      /* the claim, short                                       */
    char why[160];      /* the consequence, in plain words                        */
};

extern std::vector<CheckRow> g_check;
extern int g_checkErrors, g_checkWarns;
extern bool g_checkRan;

/* Re-run the check whenever the document changes, so the badge in the panel is never
   describing a map you have since fixed. It is cheap -- a few hundred objects and a few
   dozen rules -- and it only runs when something has actually been edited. */
static void edit_check_dirty(void) { g_checkRan = false; }

void chk_add(int level, const char* what, const char* why);

extern int  g_euiModal;
extern int  g_checkScroll;
extern bool g_euiMenuOpen;

/* A MODAL OWNS THE WHOLE EDITOR, NOT JUST THE PIXELS IT COVERS. eui_hit has caged the
   MOUSE behind an open dialog since it grew its "a modal takes everything" arm, but
   nothing caged the keyboard or the pointer's world pick: with OPEN MAP on screen the
   fly camera still flew, the arrow keys still panned, 1 to 5 still changed mode, Tab
   still cycled the owning house, Delete still erased the cell under a pointer the dialog
   was covering, and the console's 3D cursor still stood on ground nobody could reach.
   Everything that has to stand down while a dialog is up asks this.
   The dropdown MENU is deliberately NOT in here. It is not a mouse cage either -- a
   click beside it lands on the map -- so making it a keyboard cage would leave the two
   halves disagreeing again, in the other direction. */
static bool edit_modal_up(void) { return g_editOn && g_euiModal != MODAL_NONE; }

/* THE SLOT THE SAVE AS COPY WILL TAKE, resolved once when that dialog opens and shown
   inside it. Someone about to name a map should be able to see which USERnn file the
   name is going into, because the slot is what the GAME finds the map by. Declared up
   here with the rest of the modal state because the dialog draws it -- the
   drawing-first ordering rule of this file. */
extern char g_saveasSlot[32];

/* NEW MAP's choices. Every preset names the same thing, which is what the header over
   the list says: the PLAYABLE RECTANGLE. The four legacy ones are rectangles inside the
   classic 64x64 grid -- the grid is fixed and what varies is the rect. The fifth is a
   rectangle inside the MEGAMAPS grid: a full 128x128 world saved as [MAP] Version=1 with
   the brain's own sparse .BIN, played 120x120 with the centring leaving 4 blank cells on
   every side. The sixth is neither: it is whatever was typed into it, anywhere in the
   range the engine allows.

   THE FIFTH ROW NAMES ITS RECT, NOT ITS GRID, and that is the point of this note. It
   read "128 x 128" for a while, which is the one number on that row nobody could act on:
   it named the grid on a list whose every other row names the rect, and it promised a
   size no map of this format can carry. The widest rectangle a Version=1 map allows is
   EUI_SIZE_MAX_BIG, which is 126, because the played rect sits one blank cell inside the
   cell array on every side; a rect of 128 would leave a unit leaving the map with nowhere
   to walk. The geometry did not change with the name: this row still builds rect 4,4
   120x120 on a 128 world. Anyone who wants the format's true maximum types 126 into
   CUSTOM. Widen this row and the name has to move with it. */
struct EuiSize { const char* name; int w, h; int grid; };
#define EUI_SIZE_N 6
#define EUI_SIZE_CUSTOM 5
extern const EuiSize EUI_SIZES[EUI_SIZE_N];

/* WHAT THE ENGINE ACTUALLY ALLOWS, read rather than assumed.
 *
 * The 1995 editor's own size dialog holds the played rectangle one blank cell inside
 * the cell array on every side, so a unit leaving the map has an undrawn cell to walk
 * onto. Its corner drags clamp the left edge to column 1 and the right edge to
 * MAP_CELL_W - 2, and refuse a side under 3 (mapeddlg.cpp, Size_Map). So the widest
 * legal rect is MAP_CELL_W - 2 and the centring in the blank map lands it at column 1
 * exactly.
 *
 * MAP_CELL_W is 64 for a legacy map, whose cell numbers are y*64+x so that nothing past
 * column 63 can be addressed at all, and 128 for a Version=1 one, which is the FILE's
 * stride and not this build's storage ceiling. Measured against the cartridge: across
 * the 98 shipped missions the largest rect is 62x62 and the largest X+Width is 63,
 * which is this bound and not a coincidence.
 *
 * The FLOOR is the editor's own. The engine would take 3; the smallest rectangle the
 * cartridge ever shipped is 26x23, and 16 sits under that while still leaving room for
 * a construction yard, its apron and somewhere to drive. */
#define EUI_SIZE_MIN     16
#define EUI_SIZE_MAX_64  (64 - 2)
#define EUI_SIZE_MAX_BIG (C3D_INI_STRIDE - 2)

/* The typed rectangle, and the grid it needs. A side over 62 cannot be numbered on the
   legacy 64 stride, so it takes the big grid and the map is saved as Version=1. */
extern int g_newW, g_newH;
static inline int eui_new_grid(void)
{
    return (g_newW <= EUI_SIZE_MAX_64 && g_newH <= EUI_SIZE_MAX_64)
         ? 64 : C3D_INI_STRIDE;
}
/* Theaters in the New Map dialog's order. Index 2 is the PC winter bank rebuilt from
   TD's own WINTER.MIX art (tools/win_to_n64bank.py) -- the cartridge never shipped it.
   Index 3 is Red Alert's snow LOOK on the same TD template set: the pack and the
   editor call it SNOW, while the INI's Theater= line says WINTER for the TD brain
   (which has no snow theater) and an OpenCNC3DTheater=SNOW line carries the truth for
   everything of ours. eui_theater_index answers for BOTH spellings. */
extern const char* const EUI_THEATERS[5];
#define EUI_THEATER_N 5
int eui_theater_index(const char* t);
extern int  g_newSize;
extern int  g_newTheater;      /* index into EUI_THEATERS                        */
/* NEW MAP'S KIND, WHICH IS THREE ANSWERS AND NOT TWO.
 *
 * A singleplayer mission has to say WHOSE it is as well as that it is one: [Basic]
 * Player= is the house the engine hands to the human (scenarioini.cpp:369) and it is the
 * only place that question is ever asked. Writing GoodGuy there whatever was wanted is
 * what made a Nod mission unauthorable without leaving the editor.
 *
 * THE TWO VALUES THAT ALREADY EXISTED KEEP THEIR NUMBERS, 0 singleplayer and 1
 * multiplayer, because the script verb that drives this dialog passes the number straight
 * through and an old script must not quietly come to mean something else. The Nod answer
 * is a third value on the end, and the ROW ORDER on screen is stated separately so that
 * the two singleplayer answers still sit next to each other. */
enum { NEWKIND_GDI = 0, NEWKIND_MULTI = 1, NEWKIND_NOD = 2, NEWKIND_N = 3 };
static const int NEWKIND_ROW[NEWKIND_N] = { NEWKIND_GDI, NEWKIND_NOD, NEWKIND_MULTI };
extern const char* const NEWKIND_LABEL[NEWKIND_N];
extern int  g_newMulti;

/* THE HOUSE THIS MAP HANDS THE PLAYER, as a place in EUI_HOUSES. Read by the seed writer,
   which is the only writer that invents a [Basic] at all: a map opened from a file keeps
   whatever Player= that file carried, because every later save copies the section
   through, and Save As copies the source before saving. */
extern int  g_mapPlayer;

/* The map's own kind, which outlives the New Map dialog: it decides where the map is
   filed and which list the game offers it in. Changeable afterwards from the menu. */
extern int  g_mapIsMulti;

/* HOW MANY OWNER CHIPS THE STRIP SHOWS, and over how many rows. Declared above the layout
   and defined here, because the answer needs the map's kind.
   The strip is shared: OBJECTS paints the house chips in it, TERRAIN a line of text,
   SCRIPT the rules/teams switch, and the two remaining modes hand the whole block to
   their own panels. Only the house chips ever want more than one row, so only they get
   one -- reserving three rows in every mode would leave two rows of empty panel above the
   drawer tabs for the whole of a skirmish map's terrain work. */
static int eui_owner_n(void)
{
    return (g_editMode == 0) ? EUI_HOUSES_OFFERED : 4;
}
static int eui_owner_rows(void)
{
    const int n = eui_owner_n();
    return (n + EUI_OWNER_COLS - 1) / EUI_OWNER_COLS;
}

/* THE MAP MENU, AND WHY EVERY ROW CARRIES AN ID.
 *
 * This table used to be a bare list of strings and the click handler was a switch on the
 * ROW NUMBER -- case 0, 1, 3, 4, 5, 7, 9. Adding one entry anywhere above the bottom
 * therefore silently reassigned every action below it: SAVE would revert, PLAY would
 * check the mission, and nothing would fail to compile or fail a test. It had already
 * bitten once in the drawing code, where the SINGLEPLAYER / MULTIPLAYER row printed its
 * current value only when the row index was 6 -- and the row moved to 7, so the value
 * stopped being drawn and the failure was missed.
 *
 * So the row's identity is stated in the row, and the dispatch switches on THAT. The
 * table can be reordered, split with separators, or grown forever without touching a
 * single call site. */
enum EuiMenuId {
    EMENU_SEP = 0, EMENU_NEW, EMENU_OPEN, EMENU_SAVE, EMENU_SAVEAS, EMENU_PLAY,
    EMENU_CHECK, EMENU_KIND, EMENU_REVERT
};
struct EuiMenuRow { const char* label; int id; };
extern const EuiMenuRow EUI_MENU[11];
static const int EUI_MENU_N = (int)(sizeof(EUI_MENU) / sizeof(EUI_MENU[0]));

/* What a row MEANS, from the row number the hit test answered with. */
static int eui_menu_id(int i)
{
    return (i >= 0 && i < EUI_MENU_N) ? EUI_MENU[i].id : EMENU_SEP;
}

/* And the other way, for the script verb that drives the menu by name: WHICH ROW is
   this action on. -1 when the menu does not carry it. */
static int eui_menu_row(int id)
{
    for (int i = 0; i < EUI_MENU_N; i++) if (EUI_MENU[i].id == id) return i;
    return -1;
}

void eui_menu_rect(const EuiLayout* L, float* x, float* y, float* w, float* h);

void eui_menu_item_rect(const EuiLayout* L, int i, float* x, float* y,
                               float* w, float* h);

void eui_draw_menu(const EuiLayout* L, float t1);

/* --- the map list -------------------------------------------------------------------
 *
 *  Two sources, and the split is the point: USER MAPS are the ones made here, filed in
 *  user_maps/ beside the missions; OFFICIAL are the cartridge's own. They are listed
 *  separately and tabbed, so a map you made is never lost in a wall of SCG/SCB names.
 *
 *  dirent is used rather than anything platform-specific: mingw ships it, which is the
 *  only other toolchain this file is built with.
 * ---------------------------------------------------------------------------------- */

struct MapEntry {
    char scen[16];
    char kind;              /* 'U' user, 'O' official                                */
    char name[48];          /* [Basic] Name=, when the map has one                    */
    unsigned char enhanced; /* [Basic] Enhanced=1 -- this one needs OpenCNC3D             */
    /* THE FOLDER IT WAS FOUND IN, and its absence is why opening a user map could not
       work. The two tabs scan two DIFFERENT directories: user_maps/ and the missions
       root. The reopen then booted the chosen scenario out of the SESSION'S launch
       --dir, which playable/Editor.app always sets to missions/, so every row the USER
       MAPS tab offered was booted from a folder it is not in and the boot failed after
       game_shutdown had already torn the old world down.
       It looked like it worked because exactly two user maps, USER01 and USER91, also
       exist under missions/ by the same name. Every other one, including any map a
       player imports, could not be opened at all. A row that does not know its own
       folder cannot be reopened from it. */
    char dir[1024];
};
extern std::vector<MapEntry> g_mapList;
extern int  g_mapListTab;        /* 0 user, 1 official                       */
extern int  g_mapListSel;
extern int  g_mapListScroll;
extern bool g_mapListBuilt;

void edit_maps_root(char* out, int n);

static void edit_userdir(char* out, int n)
{
    char root[1024];
    edit_maps_root(root, sizeof root);
    snprintf(out, n, "%suser_maps", root);
}

void edit_scan_dir(const char* dir, char kind);

void edit_build_maplist(void);

static int edit_maplist_count(char kind)
{
    int n = 0;
    for (size_t i = 0; i < g_mapList.size(); i++) if (g_mapList[i].kind == kind) n++;
    return n;
}

/* The nth entry of the shown tab, or -1. */
static int edit_maplist_at(int n)
{
    const char want = g_mapListTab ? 'O' : 'U';
    int k = 0;
    for (size_t i = 0; i < g_mapList.size(); i++)
        if (g_mapList[i].kind == want && k++ == n) return (int)i;
    return -1;
}

static void eui_openlist_row_rect(float lx, float ly, float lw, float S, int i,
                                  float* x, float* y, float* w, float* h)
{
    *x = lx; *w = lw; *h = 22 * S;
    *y = ly + 34 * S + i * (*h + 2 * S);
}

void eui_draw_openlist(const EuiLayout* L, float lx, float ly, float lw, float lh,
                              float t1);

/* TYPED TEXT AND TYPED NUMBERS. Click a numeric value and type it; click-to-step
   survives nowhere. The buffer is drawn over the row it edits, Enter commits, Escape
   throws it away.
 *
 * DECLARED HERE, above the modals, because the SAVE AS dialog draws this buffer -- the
 * drawing-first ordering rule of this file. It was declared eight hundred lines further
 * down, beside the rules panel that was its only user.
 *
 * NAME_MAP is the odd one and deliberately so. A trigger name is a 4-character engine
 * field and a team name an 8-character one (type.h:268), so those stay short and
 * alphanumeric. A MAP's name is prose -- it is shown to a person and nothing parses it
 * -- so it is long and takes the punctuation names are made of. */
enum EuiNumKind { NUM_NONE = 0, NUM_RULE_DATA, NUM_TEAM_COUNT, NUM_TEAM_PRI,
                  NUM_TEAM_MAX, NUM_ORDER_ARG, NUM_ENH_NUM, NUM_NEWSIZE,
                  NAME_RULE, NAME_TEAM, NAME_ENHRULE, NAME_MAP };
extern int  g_numKind;
extern int  g_numRow;
/* Sized for the longest field, which is the map name at 40. Every other cap is far
   smaller and unchanged by the growth. */
extern char g_numBuf[48];
extern char g_renOld[16];              /* the name being replaced, for propagation */
/* TRUE while a pre-filled field still holds exactly what it was opened with. The
   first character typed then REPLACES it, the way a field whose text is selected
   behaves everywhere else. Without this, SAVE AS opens holding the map's current
   name at the 40-character cap and typing does nothing at all -- the cap is already
   reached, so every keystroke is silently dropped and the field looks broken. */
extern bool g_numPristine;

static bool eui_num_is_name(void)
{
    return g_numKind == NAME_RULE || g_numKind == NAME_TEAM ||
           g_numKind == NAME_ENHRULE || g_numKind == NAME_MAP;
}

static int eui_name_cap(void)
{
    /* the engine's own limits: 4 for a trigger, 8 for a team (type.h:268). A map name
       answers to nothing but the title strip and the two map lists, so it gets room to
       be a name; 40 leaves the 48-byte buffer its terminator and then some. */
    if (g_numKind == NAME_MAP) return 40;
    return g_numKind == NAME_RULE ? 4 : g_numKind == NAME_TEAM ? 8 : 12;
}

bool eui_num_accepts(char c);

static void eui_num_close(void);      /* defined just below; the guard needs it */

void eui_num_type(const char* s);

static void eui_num_close(void) { g_numKind = NUM_NONE; g_numRow = -1;
                                 g_numPristine = false; }

/* --- modals ------------------------------------------------------------------------ */

/* The dialog's geometry, in one place so the draw and the hit test agree. Rows of
   choices, each a group of buttons across. */
static float eui_modal_new_height(const EuiLayout* L);   /* the flow, defined below */

void eui_modal_rect(const EuiLayout* L, int fbw, int fbh,
                           float* x, float* y, float* w, float* h);

/* ====================================================================================
 *  THE PICKER -- a dropdown list, because click-to-cycle was the panel's worst idea.
 *
 *  EVENT cycled through 17 options, ACTION through 18, a member's TYPE through 46 and
 *  Built It's building through 61 -- with shift-click as the only way back. Nobody can
 *  use a control like that; you cannot even SEE what the choices are. The audit found
 *  nine controls over four options, and every one of them now opens this instead.
 *
 *  One widget: anchored under the control that opened it, human text on the left,
 *  the file's own name on the right, the current value marked, wheel scrolls, click
 *  picks, click anywhere else closes. While it is open it owns every click, like a
 *  menu should.
 * ==================================================================================== */

enum EuiPopKind {
    POP_NONE = 0,
    POP_EVENT, POP_ACTION, POP_RULEHOUSE, POP_TEAM, POP_PERSIST, POP_STRUCT,
    POP_TEAMHOUSE, POP_MEMBERTYPE, POP_ORDERTYPE, POP_ORDERARG,
    POP_ENH_CLAUSE, POP_ENH_HOUSE, POP_ENH_NAME, POP_CARRIER,
    POP_WIREDROP
};

struct EuiPopItem { char label[56]; char detail[64]; int value; };

extern std::vector<EuiPopItem> g_popItems;
extern int   g_popKind;
extern int   g_popCtx;       /* which rule / team / clause the pick applies to */
extern int   g_popCur;       /* the value currently set, drawn with a mark     */
extern int   g_popScroll;
extern float g_popAX, g_popAY, g_popAW;    /* the anchor: the control that opened it */

static void eui_pop_close(void)
{
    g_popKind = POP_NONE;
    g_popItems.clear();
    g_popScroll = 0;
}

static void eui_pop_add(const char* label, const char* detail, int value)
{
    EuiPopItem it;
    snprintf(it.label, sizeof it.label, "%s", label ? label : "");
    snprintf(it.detail, sizeof it.detail, "%s", detail ? detail : "");
    it.value = value;
    g_popItems.push_back(it);
}

void eui_pop_rect(const EuiLayout* L, int fbh, float* x, float* y,
                         float* w, float* h, int* rows);

static void eui_pop_clamp(void)
{
    const int n = (int)g_popItems.size();
    if (g_popScroll > n - 1) g_popScroll = n - 1;
    if (g_popScroll < 0) g_popScroll = 0;
}

void eui_draw_popup(const EuiLayout* L, int fbw, int fbh, float t1);

void eui_modal_flow_y(const EuiLayout* L, int group, float* labelY, float* optY);

static float eui_modal_new_height(const EuiLayout* L)
{
    const float S = L->s;
    float labelY, optY;
    eui_modal_flow_y(L, 2, &labelY, &optY);
    return optY + 34 * S + 16 * S + 34 * S + 18 * S;   /* kind row, gap, buttons, pad */
}

void eui_modal_opt_rect(const EuiLayout* L, int fbw, int fbh, int group, int i,
                               float* x, float* y, float* w, float* h);

void eui_modal_btn_rect(const EuiLayout* L, int fbw, int fbh, int i,
                               float* x, float* y, float* w, float* h);

void eui_check_badge_rect(const EuiLayout* L, float* x, float* y,
                                 float* w, float* h);

void eui_draw_modal(const EuiLayout* L, int fbw, int fbh, float t1);

/* The STARTS panel. What it offers depends on what kind of map this is, because the two
   kinds use waypoints for entirely different things:

     multiplayer   0..7 are the player starts, one per seat, and the brain's own
                   StartLocationIndex is that same index
     singleplayer  26 HOME is where the view opens and 27 REINFORCE is where
                   reinforcements arrive; 0..25 are cells for triggers and teams to
                   refer to. ALL TWENTY-SIX ARE OFFERED. Eight were, and the other
                   eighteen were unreachable from the panel -- a hard ceiling on
                   mission scripting rather than a cosmetic one, because a trigger and
                   a TeamType order both name a waypoint by INDEX, so an index the
                   panel will not place is an index no mission can use. The array, the
                   INI reader and the INI writer already carried all twenty-eight; only
                   the panel was short.

   Twenty-eight rows fit no window, so the panel is a WINDOW onto them and the wheel
   moves it. The scroll is applied in the slot function rather than in the rect, so the
   draw, the hit test and the layout self-check all read one mapping from one place and
   cannot drift apart -- and the row index each of them passes around stays what it
   already was, the row on screen.

   Right-click a placed start to clear it. */
extern int g_startScroll;      /* first waypoint row shown; singleplayer only */

static int eui_start_slot(int row)
{
    if (g_mapIsMulti) return (row < EDIT_MAX_PLAYERS) ? row : -1;
    const int r = row + g_startScroll;
    if (r == 0) return EDIT_WAYPT_HOME;
    if (r == 1) return EDIT_WAYPT_REINF;
    return (r - 2 < EDIT_WAYPT_COUNT - 2) ? (r - 2) : -1;
}

static int eui_start_rows(void)
{
    return g_mapIsMulti ? EDIT_MAX_PLAYERS : EDIT_WAYPT_COUNT;
}

void eui_start_rect(const EuiLayout* L, int row, float* x, float* y,
                           float* w, float* h);

int eui_start_fit(const EuiLayout* L);

static void eui_start_scroll_clamp(const EuiLayout* L)
{
    int last = eui_start_rows() - eui_start_fit(L);
    if (last < 0) last = 0;                     /* multiplayer: eight rows always fit */
    if (g_startScroll > last) g_startScroll = last;
    if (g_startScroll < 0)    g_startScroll = 0;
}

void eui_draw_starts(const EuiLayout* L, float t1);

void eui_draw_waypoints(int fbw, int fbh);

/* ------------------------------------------------------------------------------------
 *  TOASTS
 *
 *  the project owner: "If I click on the save button, no popup, no notification, nothing." He is
 *  right, and it is the worst kind of nothing -- the map HAD been written, to a folder
 *  he could not see, under a name he had not chosen. An action that touches the disk
 *  and says nothing is indistinguishable from one that failed.
 *
 *  So every action that changes something outside the viewport says so, on screen, for
 *  a few seconds. Driven off the draw counter rather than wallclock, so --shot stays
 *  reproducible.
 * ---------------------------------------------------------------------------------- */

#define EUI_TOAST_FRAMES 260        /* about four seconds at 60fps */

extern char          g_toast[256];
extern char          g_toastSub[256];
extern unsigned long g_toastAt;
extern unsigned      g_toastCol;

void eui_draw_toast(const EuiLayout* L, int fbw, float t1);

void eui_draw_nogo(int fbw, int fbh);

void eui_draw_zones(int fbw, int fbh);

void eui_draw_tags(int fbw, int fbh);

/* --- the script canvas --------------------------------------------------------------
 *
 *  One node per trigger, because one trigger IS one rule: event, action, and the
 *  parameters between them. Nodes are laid out in a column and read as sentences --
 *  "WHEN the timer reaches 5.5 min / THEN create a team" -- rather than as the
 *  "Time,Create Team,55,BadGuy,atk3,0" the file actually holds.
 *
 *  There are no execution wires, and that is deliberate rather than unfinished: the
 *  1995 engine has no flow to draw. Wires here mean REFERENCE -- this rule cancels that
 *  one, this rule creates that team -- which is the only linkage the format has.
 * ---------------------------------------------------------------------------------- */

extern float g_scriptScroll;

void eui_script_node_rect(const EuiLayout* L, int i, float* x, float* y,
                                 float* w, float* h);

/* --- the team canvas ----------------------------------------------------------------
 *
 *  A team's order list is a straight-line program with one back-edge, so it draws as
 *  a chain. That is not a metaphor bolted onto the data: Loop:N literally sets the
 *  next order index to N (team.cpp:578-581), and a list without a Loop at the end runs
 *  out and disbands the team (team.cpp:491-494). Drawing the chain, and drawing the
 *  back-edge as an actual line, shows both of those facts without a word of text.
 *
 *  Two columns: the teams on the left, and the selected team's chain on the right.
 * ---------------------------------------------------------------------------------- */

void eui_script_dim(const EuiLayout* L);

void eui_team_card_rect(const EuiLayout* L, int i, float* x, float* y,
                               float* w, float* h);

void eui_team_order_rect(const EuiLayout* L, int i, float* x, float* y,
                                float* w, float* h);

void eui_team_roster(const EditTeam& t, char* out, int cap);

/* The wire primitives live with the rules canvas below; the teams canvas borrows them
   for its waypoint routes. */
void eui_wire(float x0, float y0, float x1, float y1, unsigned col, float a,
                     float S);
static void eui_pin_dot(float px, float py, unsigned col, float S, bool filled);
static int  enh_carrier_list(int* out, int max);
void eui_carrier_rect(const EuiLayout* L, int i, float* x, float* y,
                             float* w, float* h);

/* Inputs on the LEFT edge of a rule card: the things in the WORLD the rule refers to.
   The team pin stays on the right, because the team column is to the right; these point
   the other way, at the map, which is where their targets live. A pin only exists when
   the event can use it -- the shape of the node says what is possible. */
static void eui_watch_pin(const EuiLayout* L, int i, float* px, float* py)
{
    float x, y, w, h;
    eui_script_node_rect(L, i, &x, &y, &w, &h);
    *px = x + w;
    *py = y + h * 0.78f;
    (void)L;
}

static void eui_zone_pin(const EuiLayout* L, int i, float* px, float* py)
{
    float x, y, w, h;
    eui_script_node_rect(L, i, &x, &y, &w, &h);
    *px = x + w;
    *py = y + h * 0.55f;
}

/* DRAGGING AN ORDER up or down its chain. Press arms it, eight pixels of travel makes
   it a drag, and the list reorders LIVE as the pointer crosses chip midpoints -- each
   crossing is one adjacent swap, and every Loop in the team is retargeted at the moment
   of that swap, so the back-edge follows the order it points at wherever it goes. A
   press that never travels is still a click and selects on release. */
extern int   g_ordPress;
extern float g_ordPressY;
extern bool  g_ordDrag;

void edit_order_swap_adjacent(EditTeam* T, int i);

/* A wire being dragged right now: the rule it left, or -1, and WHAT KIND of thing it
   wants to land on. 0 = a team box, 1 = an object on the map, 2 = ground for a zone. */
enum { WIRE_TEAM = 0, WIRE_WATCH = 1, WIRE_ZONE = 2, WIRE_CARRIER = 3,
       WIRE_ENHZONE = 4 };
extern int   g_wireFrom;
extern int   g_wireKind;
extern float g_wireX, g_wireY;   /* where the pointer is */

void edit_scroll_to_rule(int i, int fbw, int fbh);

/* True while a wire wants a WORLD target: the map must behave as the map. */
static bool eui_world_drag(void)
{
    return g_wireFrom >= 0 && (g_wireKind == WIRE_WATCH || g_wireKind == WIRE_ZONE ||
                               g_wireKind == WIRE_ENHZONE);
}

/* The carrier-eligible triggers: event None, which nothing in the engine ever springs.
   Rebuilt on demand -- there are a handful, not thousands. */
static int enh_carrier_list(int* out, int max)
{
    int n = 0;
    for (size_t i = 0; i < g_triggers.size() && n < max; i++)
        if (g_triggers[i].event == 0) out[n++] = (int)i;
    return n;
}

static bool eui_script_map_live(void)
{
    return g_zonePaint || g_tagMode || g_enhPaint || eui_world_drag();
}

void eui_draw_teams(const EuiLayout* L, int fbw, int fbh, float t1);

/* --- the Enhanced canvas ------------------------------------------------------------
 *
 *  An Enhanced rule is a set of conditions joined by ALL or ANY, and an effect. It draws
 *  as what it is: the clauses stacked with a spine down their left, the combinator named
 *  on that spine, and the carrier as the terminal node the whole thing feeds.
 *
 *  The carrier is drawn as a node rather than hidden, because it is a real trigger in the
 *  file with a real action, and the one thing a person must be able to see is that the
 *  effect is the ENGINE'S -- the same Create Team, the same Reinforce -- and not something
 *  this tier invented.
 * ---------------------------------------------------------------------------------- */

static void eui_enh_card_rect(const EuiLayout* L, int i, float* x, float* y,
                              float* w, float* h)
{
    const float S = L->s;
    *w = 232 * S; *h = 42 * S;
    *x = L->railW + 24 * S;
    *y = L->topH + 20 * S + i * (*h + 6 * S) - g_scriptScroll;
}

static void eui_enh_clause_rect(const EuiLayout* L, int i, float* x, float* y,
                                float* w, float* h)
{
    const float S = L->s;
    *w = 300 * S; *h = 28 * S;
    *x = L->railW + 24 * S + 232 * S + 46 * S;
    *y = L->topH + 40 * S + i * (*h + 6 * S);
}

void enh_clause_human(const EnhClause& c, char* out, int cap);

void eui_draw_enh(const EuiLayout* L, int fbw, int fbh, float t1);

/* ====================================================================================
 *  WIRES -- the graph half of the script editor.
 *
 *  "Script editor needs a visual aspect, like unreal blueprints where it makes sense to
 *  drag lines between boxes." -- the project owner, 25 Aug 2026.
 *
 *  A wire has to MEAN something in the file or it is decoration. In Tiberian Dawn there
 *  are exactly two links a rule can carry, and both are a name written into a field:
 *
 *      rule -> team      the Team field, for Create Team, Dstry Teams and Reinforce.
 *                        (trigger.cpp:250-259, Action_Need_Team). This is the commonest
 *                        thing a rule does: 32% of every action in the campaign.
 *      Enhanced -> rule  the carrier a condition fires (docs/scripting/enhanced.md).
 *
 *  So dragging a wire from a rule to a team is not a metaphor: it writes that team's
 *  name into that rule's fifth comma-separated field, and nothing else happens.
 *
 *  An action that cannot carry a team has no output pin at all, rather than a pin that
 *  refuses -- the shape of the node tells you what is possible before you try it.
 * ================================================================================== */

void eui_wire_team_rect(const EuiLayout* L, int i, float* x, float* y,
                               float* w, float* h);

/* Where a wire leaves a rule, and where it arrives at a team. */
static void eui_rule_pin(const EuiLayout* L, int i, float* px, float* py)
{
    float x, y, w, h;
    eui_script_node_rect(L, i, &x, &y, &w, &h);
    *px = x + w;
    *py = y + h * 0.5f;
}

static void eui_team_pin(const EuiLayout* L, int i, float* px, float* py)
{
    float x, y, w, h;
    eui_wire_team_rect(L, i, &x, &y, &w, &h);
    *px = x;
    *py = y + h * 0.5f;
}

#define EUI_PIN_R 7.0f          /* pin radius in design units */

static void eui_pin_dot(float px, float py, unsigned col, float S, bool filled)
{
    const float r = EUI_PIN_R * S;
    eui_rect(px - r, py - r, r * 2, r * 2, col, filled ? 1.0f : 0.35f);
    if (!filled) eui_frame(px - r, py - r, r * 2, r * 2, col, 1.0f);
}

void eui_draw_script(const EuiLayout* L, int fbw, int fbh, float t1);

/* The right-hand panel in SCRIPT mode: what the selected rule is, and the controls that
   change it. */
/* How many of the script rows actually fit above the readout. The panel grew an eighth
   row and it landed on top of UNDO/REDO/REVERT -- which the hit test then answered for,
   because it is tested first. The count is derived once and used by the draw, the hit
   test and the harness alike. */
/* How many rows this view wants. */
static int eui_script_rows_want(void)
{
    return g_scriptView == 2 ? EUI_ENH_ROWS
         : g_scriptView == 1 ? EUI_TEAM_ROWS : EUI_RULE_ROWS;
}

/* Row height, chosen so the whole list fits.
 *
 * This used to be a fixed 26 units with the overflow simply dropped, which meant the
 * last rows were unreachable in a short window -- a control you cannot see is a control
 * that does not exist, and it silently got worse every time a row was added. Now the
 * rows shrink to fit, down to a floor where the text still has room. Below that floor
 * they stop shrinking and the tail is genuinely gone; --uitest asserts that never
 * happens at any window size the editor will open at. */
/* The strip the rows may use. The count line sits at the bottom of the panel and the
   rows ran straight under it once there were fourteen of them, so it is reserved. */
static float eui_script_rows_bottom(const EuiLayout* L)
{
    return L->lintY - 18 * L->s;
}

float eui_script_row_h(const EuiLayout* L, int rows);

int eui_script_rows_fit(const EuiLayout* L);

/* Which row is at the top. In a tall window every row fits and this stays 0; in a
   short one the list scrolls, because the alternative -- what this used to do -- is a
   control that is simply absent with nothing to say it exists. */
extern int g_scriptRowOff;

static int eui_script_row_max_off(const EuiLayout* L)
{
    const int off = eui_script_rows_want() - eui_script_rows_fit(L);
    return off > 0 ? off : 0;
}

static void eui_script_row_clamp(const EuiLayout* L)
{
    const int m = eui_script_row_max_off(L);
    if (g_scriptRowOff > m) g_scriptRowOff = m;
    if (g_scriptRowOff < 0) g_scriptRowOff = 0;
}

void eui_script_row_rect(const EuiLayout* L, int row, float* x, float* y,
                                float* w, float* h);

/* The five booleans a team carries that actually do something. Learning, Mercenary,
   InitNum and Fear are parsed by the engine and never read by it (see teamtypes.md
   section 1), so they are round-tripped and not offered -- a control that changes
   nothing is worse than no control. */
struct EuiTeamFlag { const char* label; int EditTeam::*field; const char* help; };
extern const EuiTeamFlag EUI_TEAM_FLAGS[5];

void eui_team_flag_rect(const EuiLayout* L, float rx, float ry, float rw,
                               float rh, int i, float* x, float* y, float* w, float* h);

void eui_enh_chip_rect(const EuiLayout* L, float rx, float ry, float rw,
                              float rh, int i, float* x, float* y, float* w, float* h);

void eui_team_slot_rect(const EuiLayout* L, float rx, float ry, float rw,
                               float rh, int i, float* x, float* y, float* w, float* h);

void eui_draw_script_panel(const EuiLayout* L, float t1);

/* What a click on a team-view row does. Left-click steps forward, shift-click steps
   back, which is the idiom the rule rows already use.
 *
 * Kept here rather than in the event loop because it reaches into the team model and
 * has to know its limits; the caller only knows a row was clicked. */
void edit_new_team_name(char* out, int n);   /* defined with the writer */

void edit_team_row(int row, bool back);

/* The marquee's rectangle, normalised. */
static void edit_marq_rect(int* x0, int* y0, int* x1, int* y1)
{
    *x0 = g_marqX < g_editCellX ? g_marqX : g_editCellX;
    *x1 = g_marqX > g_editCellX ? g_marqX : g_editCellX;
    *y0 = g_marqY < g_editCellY ? g_marqY : g_editCellY;
    *y1 = g_marqY > g_editCellY ? g_marqY : g_editCellY;
}

void edit_marq_fill(void);

void enh_paint_zone(int cx, int cy, bool erase);

void enh_new_carrier(char* out, int n);

void edit_enh_row(int row, bool back);

void edit_check_run(void);

/* What each panel row opens, and what a pick does. Kept as a pair so the list a person
   sees and the field the pick writes can never disagree. */

void eui_pop_anchor_row(int fbw, int fbh, int row);

bool eui_open_row_popup(int row, int fbw, int fbh);

void eui_pop_apply(int idx);

bool eui_open_num_edit(int row);

bool eui_open_rename(void);

/* Committing the MAP's name is a save, not a rename, and lives with the save path.
   Declared here because Enter routes every named field through eui_rename_commit. */
void edit_saveas_commit(void);

void eui_rename_commit(void);

void eui_num_commit(void);

/* --- the view bar -------------------------------------------------------------------
 *
 *  Across the bottom of the map, as in the browser. Every switch on it drives state the
 *  renderer already has -- there is no view mode invented here that the engine cannot
 *  actually do, because a toggle that does nothing is worse than a missing one.
 *
 *  The four object-class switches are what an editor really needs: the ability to look
 *  UNDER things. At the ground a building stands on, at a shoreline a row of trees is
 *  hiding.
 * ---------------------------------------------------------------------------------- */

struct EuiToggle { const char* label; const char* key; bool* flag; bool invert; };

EuiToggle* eui_toggles(int* n);

static bool eui_toggle_get(const EuiToggle* t)
{
    if (t->flag) return t->invert ? !*t->flag : *t->flag;
    return !g_shroudEditorOff;          /* the one that lives in shroud_mod.h */
}

static void eui_toggle_set(const EuiToggle* t, bool on)
{
    if (t->flag) { *t->flag = t->invert ? !on : on; return; }
    g_shroudEditorOff = on ? 0 : 1;
}

void eui_toggle_rect(const EuiLayout* L, int i, float* x, float* y,
                            float* w, float* h);

void eui_draw_bar(const EuiLayout* L, int fbw, float t1);

/* --- viewport overlays --------------------------------------------------------------
 *
 *  Three things the browser editor floats over the map, and the native one had none of:
 *  a mode badge top-left, the terrain probe top-right, and the status card along the
 *  bottom. The card is the one that matters -- it is where "why can I not place this
 *  here" gets answered, and without it a refusal is a line in a log nobody is reading.
 * ---------------------------------------------------------------------------------- */

void eui_kbd(float* x, float y, const char* key, const char* what, float t, float S);

/* The rung a raw height byte snaps to. Defined with the elevation tool, below. */
int elev_tier_of(int b);

void eui_draw_viewport(const EuiLayout* L, int fbw, int fbh, float t1);

/* --- the radar -------------------------------------------------------------------- */

extern GLuint g_euiRadarTex;

void eui_radar_build(void);

/* --- the whole sidebar ------------------------------------------------------------ */

void eui_draw(int fbw, int fbh);

/* ------------------------------------------------------------------------------------
 *  TERRAIN: painting a cell
 *
 *  The renderer resolves (template, icon) to atlas UVs at BAKE time and keeps only the
 *  UVs -- g_pack.cell carries a rectangle, not a tile id. So painting is two writes:
 *  the .BIN bytes the map is saved from, and the rectangle the renderer draws from.
 *
 *  This is cheap because draw_terrain walks g_pack.cell in immediate mode every frame.
 *  There is no cached geometry to invalidate and no buffer to re-upload: change the
 *  rectangle and the next frame draws the new tile. (That would not survive a move to
 *  VBOs, which the Voodoo2 target makes unlikely; if it ever happens, this is the place
 *  that has to learn to mark a dirty range.)
 * ---------------------------------------------------------------------------------- */

PackCell* edit_pack_cell(int cx, int cy);

bool edit_repaint_cell(int cx, int cy);

bool edit_paint_cell(int cx, int cy, int tmpl, int icon);

/* After an undo restores the .BIN wholesale, the drawn art has to catch up. */
static void edit_repaint_all(void)
{
    if (!g_editHaveBin) return;
    for (int cy = 0; cy < g_editBinH; cy++)
        for (int cx = 0; cx < g_editBinW; cx++)
            edit_repaint_cell(cx, cy);
    g_euiRadarDirty = 1;
}

/* ------------------------------------------------------------------------------------
 *  ELEVATION
 *
 *  Not a height brush. The tool authors a 32x32 field of TIERS over 2x2-cell blocks, and
 *  both the corner heights AND the cliff art are derived from it. That is why the Cliffs
 *  drawer is absent from the terrain palette: you raise ground and the cliff appears
 *  around it.
 *
 *  Every number here was measured over the 55 cartridge maps that ship their own
 *  heightmap, restricted to each map's playable rectangle, and independently re-derived
 *  before it was written down. This is a port of that work, not a fresh guess -- the
 *  measurements live in docs/design-map-editor.md section 0c and the browser editor runs
 *  the identical arithmetic.
 * ---------------------------------------------------------------------------------- */

/* The block grid is the CELL grid halved: 32x32 blocks of 2x2 cells on a legacy map,
   64x64 on a 128 one. Storage sits at the ceiling; every loop and stride asks the live
   helpers, the same split the rest of this file makes. The coarse corner grid K is one
   wider each way (elev_kw). */
#define ELEV_BLOCKS_MAX (C3D_MAP_MAX / 2)
#define ELEV_K_MAX      (ELEV_BLOCKS_MAX + 1)
static inline int elev_bw(void) { return g_gridW / 2; }
static inline int elev_bh(void) { return g_gridH / 2; }
static inline int elev_kw(void) { return g_gridW / 2 + 1; }

/* THE LADDER. Of 151,325 playable corners, 58.56% sit exactly on one of these five
   values and 99.05% within 31 of one. Ground is rung 1 (64), not rung 0 -- rung 0 holds
   1.32% of corners -- so the brush calls rung 1 "ground". */
static const unsigned char ELEV_RUNG[5] = { 0, 64, 128, 191, 255 };

/* THE COMPASS. Four bits, one per corner of a 2x2 block -- NW, NE, SW, SE -- set when
   that corner is above the block's own lowest. The template each mask maps to is the
   cartridge's own modal answer for that mask, and where three siblings are
   interchangeable they are listed together so a wall of cliff is not visibly tiled.

   Masks 6 and 9 are diagonal saddles. There are five of each in the whole cartridge, so
   the tool refuses them rather than guess. S01/S07/S08/S14/S15/S28 are never
   auto-emitted: they are ramp end-caps, not plain runs. */
#define ELEV_S(n) (12 + (n))            /* TEMPLATE_SLOPE1 is 13 (defines.h) */

struct ElevCliff { unsigned char mask; unsigned char n; unsigned short t[3]; };
extern const ElevCliff ELEV_CLIFF[12];
static const int ELEV_CLIFF_N = (int)(sizeof(ELEV_CLIFF) / sizeof(ELEV_CLIFF[0]));

/* The only self-contained ramp block in the game, and it faces EAST. S14's icons 1 and 2
   are walkable (Land ROCK, AltLand CLEAR); it is the one SLOPE template that is
   8-connected crossable in both axes, and S14.2 -> S14.1 is the commonest slope-to-slope
   tier-gaining step across all 55 maps. */
#define ELEV_RAMP_EAST ELEV_S(14)

/* Ramp-adjacency helpers for the dress pass. elev_rampish_b: the block was asked to
   be a ramp or a graded pass. elev_art_gone: a corner piece -- an outer TIP (one
   raised corner) or an INNER corner (three raised) -- whose cliff flows straight
   into a rampish block goes UNDRESSED: corner art assumes both of its arms continue,
   and beside a ramp channel it ended in a razor cut. Runs then treat such a corner
   as rampish too and taper with cap art one block early. One step of lookahead, no
   cascade: cap art ends the chain by construction. */
int elev_mask_at(const unsigned char* K, int bx, int by);

static bool elev_is_saddle(int mask) { return mask == 6 || mask == 9; }
static bool elev_rampable(int mask)  { return mask == 10; }

/* The editor's live elevation state. */
extern unsigned char g_elevTier[ELEV_BLOCKS_MAX * ELEV_BLOCKS_MAX];
extern unsigned char g_elevPass[ELEV_BLOCKS_MAX * ELEV_BLOCKS_MAX];   /* leave undressed  */
extern unsigned char g_elevRamp[ELEV_BLOCKS_MAX * ELEV_BLOCKS_MAX];   /* dress with S14   */
extern bool g_elevSeeded;
/* g_elevOffLadder and g_elevTotal are declared with the panel state above. */
extern bool g_elevConverted;
/* Has the elevation tool written anything? Decides whether a .HGT is saved. */
extern bool g_elevTouched;

static bool elev_rampish_b(int x, int y)
{
    if (x < 0 || y < 0 || x >= elev_bw() || y >= elev_bh()) return false;
    const int b = y * elev_bw() + x;
    return g_elevRamp[b] || g_elevPass[b];
}
bool elev_art_gone(const unsigned char* K, int x, int y);

void elev_seed(void);

void elev_coarse(const unsigned char* tier, unsigned char* K /* elev_kw()^2 */);

void elev_heights(const unsigned char* K, unsigned char* h /* (W+1)^2 */);

int elev_pick_cliff(int mask, int bx, int by);

const char* elev_refusal(const unsigned char* K, const unsigned char* tier,
                                int bx, int by);

/* ------------------------------------------------------------------------------------
 *  WAYPOINTS -- player starts, the home cell, and the reinforcement edge
 *
 *  28 of them (WAYPT_COUNT, defines.h:2559), keyed by index in [Waypoints], each a cell
 *  (y*64 + x) or -1 for unset. Two of the 28 are named:
 *
 *      26  WAYPT_HOME    where the view opens, and the house's flag home
 *      27  WAYPT_REINF   where reinforcements arrive
 *
 *  0..25 are general purpose. In a MULTIPLAYER map they are the player starts:
 *  Create_Units copies every valid one into a list, sorts it by distance and seats
 *  HOUSE_MULTI1 upward from it (scenarioini.cpp:1526-1545). In a SINGLEPLAYER mission
 *  they are the cells triggers and teams refer to, and the two named ones do the work.
 * ---------------------------------------------------------------------------------- */

static void edit_waypoints_clear(void)
{
    for (int i = 0; i < EDIT_WAYPT_COUNT; i++) g_waypoint[i] = -1;
}

void edit_read_waypoints(const char* path);

/* ------------------------------------------------------------------------------------
 *  UNDO
 *
 *  Whole-document snapshots, not command objects. The document is four small vectors
 *  and a 8KB tile array; a snapshot of a busy map is a few tens of kilobytes, and 200 of
 *  them is a rounding error against the meshes already resident. Command objects would
 *  be smaller and would also be a second, subtly different, model of every mutation --
 *  and the failure mode of getting one of those inverses slightly wrong is a map that
 *  quietly corrupts itself several undos later. A snapshot cannot be subtly wrong.
 *
 *  A snapshot is taken BEFORE a mutation and pushed only if the mutation SUCCEEDED:
 *  placement refuses illegal ground all the time, and an undo stack full of no-ops is
 *  an undo button that appears not to work.
 * ---------------------------------------------------------------------------------- */

#define EDIT_UNDO_MAX 200

/* AUTOSAVE'S INTERVAL, in DRAWN editor frames: 7200 is two minutes at sixty a second.
   Frames rather than wallclock for the same reason the toast uses them -- a --shot run
   has to stay reproducible. */
#define EDIT_AUTOSAVE_FRAMES 7200

/* Autosave writes through the same function the SAVE button does, and that lives with
   the rest of the file writers, far below the undo funnel that triggers it. */
void edit_save(void);
extern bool          g_editAutosave;
extern unsigned long g_editSavedAt;

/* EditPrior moved up beside the hit enum; the undo snapshot still carries it. */

struct EditSnap {
    std::vector<SimObject>   objects;
    std::vector<WallCell>    walls;
    std::vector<TibCell>     tib;
    std::vector<SmudgeCell>  smudges;
    std::vector<unsigned char> tmpl, icon;   /* the .BIN                              */
    std::vector<unsigned char> corner;       /* the .HGT, 65x65                       */
    std::vector<unsigned char> tier, pass, ramp;  /* the elevation tool's own field   */
    int waypoint[28];                        /* player starts, home, reinforce        */
    /* THE SCRIPT ATTACHMENTS, which every mutating edit already pushes a snapshot for
       and none of them could restore.
         - g_editPrior is where an object's ORDER and TRIGGER live, keyed by
           house|type|cell. Moving an object re-keys it; undoing the move put the object
           back and left the key on the old destination, so the object's order and
           trigger were gone from the next save.
         - g_cellTrig is the zone table. Painting a zone pushed an undo entry that could
           not undo it, and tagging an object pushed one that could not untag it. */
    std::vector<EditPrior>   prior;
    std::vector<short>       cellTrig;
    /* THE SMOOTH BRUSH'S UNLOCK, which is state the map carries and not a preference.
       The first smooth stroke on an off-the-ladder map makes the rung tool usable on
       it; undoing that stroke has to put the heights AND that fact back, or the panel
       keeps offering a tool for ground that no longer exists. It is one bool rather
       than a vector because it describes the document, exactly like the corners do. */
    bool smoothUnlock;
    char label[40];
};

extern std::vector<EditSnap> g_undo, g_redo;
extern EditSnap g_editLoaded;          /* what REVERT goes back to */
extern bool     g_editLoadedOk;

/* UNSAVED WORK, tracked at the undo funnel rather than at the fifteen call sites that
   feed it. Every mutation that can be undone passes through edit_commit, so setting the
   flag there covers all of them and cannot be forgotten by the next one added; edit_save
   is the only thing that clears it, because it is the only thing that makes the disk
   match the screen. A fresh document -- New Map, or a different map opened -- starts
   clean.

   g_editQuitAskedAt is the frame the quit warning went up. ESC's last rung asks once and
   then leaves, and the second press counts only while that warning is still on screen:
   tying the window to the toast puts the question and the answer in front of the eye
   together, and an ESC an hour later asks again instead of quitting on a stale arm. */
extern bool          g_editDirty;
extern bool          g_editQuitAsked;
extern unsigned long g_editQuitAskedAt;

EditSnap edit_snapshot(const char* label);

void edit_restore(const EditSnap& s);

void edit_commit(EditSnap& before);

static bool edit_can_undo(void) { return !g_undo.empty(); }
static bool edit_can_redo(void) { return !g_redo.empty(); }
static bool edit_can_revert(void) { return g_editLoadedOk && !g_undo.empty(); }

void edit_undo(void);

void edit_redo(void);

static bool eui_action_live(int i)
{
    return i == 0 ? edit_can_undo() : i == 1 ? edit_can_redo() : edit_can_revert();
}

void edit_revert(void);

/* ------------------------------------------------------------------------------------
 *  Walls
 *
 *  A wall is overlay, and its ICON is a 4-bit neighbour mask -- bit 0 north, 1 east,
 *  2 south, 3 west (the convention WALL_VARIANT is indexed by, cnc_eyes.cpp:2049). The
 *  icon is stored, not derived at draw time, so placing one piece has to re-mask the
 *  four cells around it as well or the neighbours keep their old stumps. That is what
 *  "walls auto-connect" means mechanically.
 * ---------------------------------------------------------------------------------- */

static WallCell* edit_wall_at(int x, int y)
{
    for (size_t i = 0; i < g_walls.size(); i++)
        if (g_walls[i].x == x && g_walls[i].y == y) return &g_walls[i];
    return NULL;
}

void edit_wall_mask(int x, int y);

void edit_wall_put(int x, int y, int kind);

void edit_tib_put(int x, int y);

/* ------------------------------------------------------------------------------------
 *  Hit testing
 *
 *  One layout function feeds both the draw and the hit test, so a control cannot drift
 *  away from the pixels the user is aiming at -- which is the classic way a hand-rolled
 *  UI goes subtly wrong.
 * ---------------------------------------------------------------------------------- */

int eui_hit(float mx, float my, int fbw, int fbh, int* arg);

/* Called on every mouse move: remembers where the pointer is and what is under it, which
   is what the panel draws its own arrow and its hover states from. */
static void eui_hover(float mx, float my, int fbw, int fbh)
{
    g_euiMouseX = mx; g_euiMouseY = my;
    int arg = -1;
    g_euiHotKind = eui_hit(mx, my, fbw, fbh, &arg);
    g_euiHotArg  = arg;
}

bool eui_wheel(float mx, float my, int fbw, int fbh, int dir);

/* THE CONVERSION GATE.
 *
 *  A shipped map's heights are smooth: 41% of its playable corners sit off the five-rung
 *  ladder, and its ground routinely climbs more than one tier between adjacent blocks.
 *  The tier tool cannot express that, so almost any edit on an unconverted map is
 *  refused by the step rule -- correctly, and uselessly.
 *
 *  So the map is converted ONCE, deliberately, with the cost stated first: every
 *  playable corner snaps to the ladder and every cliff is redrawn from the compass. It
 *  is not undoable and it says so, because pretending otherwise would mean keeping a
 *  copy of a heightmap in every undo step for the rest of the session.
 *
 *  Nothing is converted behind the player's back. Until they ask, the elevation tool
 *  shows the gate and refuses to paint.
 */
int elev_write(const unsigned char* dirty);

int elev_convert(void);

/* Is this map ready to have its elevation edited?
 *
 * THREE WAYS IN, and the third is the director's rule that the two tools share a map.
 * A map already on the ladder needs nothing; CONVERT is the announced, one-way snap of
 * a whole map; and a SMOOTH STROKE unlocks it too, because a map carrying hand-made
 * smooth ground is a legitimate map and the rung tool paints on it perfectly well --
 * inside the blocks it paints it simply wins, which is what elev_write already does.
 * The rung tool is not asked to convert such a map and must not be. */
static bool elev_ready(void)
{
    if (!g_elevSeeded) elev_seed();
    return g_elevConverted || g_elevSmoothUnlock || g_elevOffLadder == 0;
}

int elev_paint(int bx, int by, int radius, int tier, int tool, char* why, int whyN);

/* ------------------------------------------------------------------------------------
 *  IMPORTING A HEIGHTMAP FROM A PAINTED IMAGE
 *
 *  Asked for on the feature board: let a PNG or a PCX stand in for the elevation brush,
 *  so a plateau can be laid out in a paint program with a radar picture on the layer
 *  below. It is cheap precisely because the elevation model is ALREADY AN IMAGE -- a
 *  field of tiers over 2x2-cell blocks, on the five-rung ladder the cartridge's own
 *  heightmaps were painted on. So an import is a decode, a box filter down to the block
 *  grid, a quantise into that ladder, and ONE ordinary undo step.
 *
 *  TWO FORMATS, AND NEITHER ADDS A DEPENDENCY.
 *    PCX is a 128-byte header and a run-length body: no library at all, and it is what
 *    the paint tools of the era this project restores still write.
 *    PNG needs an inflate and this binary already links one. zlib is on the link line of
 *    both builds and the renderer's own screenshot writer already deflates through it,
 *    so the reader is the signature, the chunk walk, one uncompress and the five row
 *    filters.
 *  Sixteen-bit samples, sub-byte palettes and interlaced PNG are REFUSED with the fix
 *  named, never half-read. A heightmap has five usable levels so nobody needs sixteen
 *  bits, and reading an Adam7 file as if it were progressive would produce a
 *  plausible-looking wrong map, which is the worst outcome an importer has.
 * ---------------------------------------------------------------------------------- */

struct ElevImage { int w, h; std::vector<unsigned char> g; };

/* Rec.601 luma. The three weights sum to exactly 256, so a grey pixel comes back as
   itself and a colour reference painted over is folded the way an eye would fold it. */
static inline unsigned char elev_luma(int r, int g, int b)
{
    return (unsigned char)((77 * r + 150 * g + 29 * b) >> 8);
}

bool elev_slurp(const char* path, std::vector<unsigned char>* out);

bool elev_read_pcx(const unsigned char* f, size_t n, ElevImage* out,
                          char* why, int whyN);

static unsigned elev_be32(const unsigned char* p)
{
    return ((unsigned)p[0] << 24) | ((unsigned)p[1] << 16) |
           ((unsigned)p[2] << 8)  |  (unsigned)p[3];
}

int elev_paeth(int a, int b, int c);

bool elev_read_png(const unsigned char* f, size_t n, ElevImage* out,
                          char* why, int whyN);

int elev_import_bytes(const unsigned char* file, size_t n, const char* what,
                             char* why, int whyN);

int elev_import_beside_map(char* why, int whyN);

/* ------------------------------------------------------------------------------------
 *  THE AUTO HEIGHTMAP -- a heightmap for a map that has none, from its tiles alone
 *
 *  The tier brush works the other way round: you paint ground and it derives the cliff
 *  art. This is for the map that already HAS its art -- one converted from a DOS editor,
 *  or one whose slopes were stamped by hand out of the cliff drawer -- and no relief
 *  under it. The 1995 map format has no elevation field at all; the only things in it
 *  that say "high ground" or "low ground" are which templates the designer painted, and
 *  the N64 porters read exactly that, by hand, for the 55 heightmapped scenarios.
 *
 *  THE METHOD IS THE GENERATOR'S, NOT THIS FILE'S. autoheight_mod.h is a port of
 *  tools/autoheight/generate.py, which learned how those 55 were drawn and made the
 *  heightmaps of every map the cartridge left flat; the same ground from the same tiles,
 *  checked corner for corner by tools/autoheight/port_check.py. What it does that the
 *  first version of this button did not: it CLOSES a plateau across the gaps in its
 *  cliff line instead of leaving a thin ridge, it OUT-VOTES contradictory art instead of
 *  leaving the map maker a page of red cells, it settles WATER on the lowest terrace
 *  beside it and carves it, it spreads RAMPS where terraces meet without art, levels the
 *  ground under BUILDINGS and round multiplayer STARTS, and rolls the big open patches.
 *
 *  IT GOES OFF THE LADDER, ON PURPOSE, AND THE PANEL STAYS USABLE. Ramps, carved water
 *  and swells are not on the five rungs. The first build of this feature locked the
 *  elevation panel that way; the answer then was to write only rungs, and the answer now
 *  is the smooth brush's own: the press sets g_elevSmoothUnlock, inside its undo entry,
 *  so the rung tool keeps working on the generated ground and one undo takes the ground
 *  and the unlock back together.
 *
 *  THE REPORT IS WHERE THE FIT OVERRULED THE ART, not where it gave up: DISAGREE marks a
 *  cliff piece the solve out-voted, CLAMPED a cell the five rungs could not hold, ORPHAN
 *  a cliff stamp too broken to carry a step.
 *
 *  THE WHOLE GRID IS WRITTEN, the border included: a rectangle-only fit leaves a step
 *  along all four edges of the map. The generator carries the terrain out past the
 *  playable rectangle from its nearest playable cell.
 *
 *  AND g_mapX..g_mapH IS ONE CELL WIDER on every side than the [Map] X/Y/Width/Height in
 *  the file: CNCMapDataStruct keeps the file's own rectangle in OriginalMapCell* and
 *  widens MapCell* by a cell in each direction (dllinterface.cpp, GAME_STATE_STATIC_MAP).
 *  The generator's playable rectangle is the file's, so the fit narrows it back.
 * ---------------------------------------------------------------------------------- */

/* WHY A CELL IS MARKED. The report is a picture of where the fit overruled the art: a
   cliff piece it out-voted, a cell the five rungs could not hold, a cliff stamp too
   broken to carry a step. Three different things, so three colours. */
enum { AH_OK = 0, AH_DISAGREE = 1, AH_CLAMPED = 2, AH_ORPHAN = 3 };

/* THE REPORT IS ONE COPY, and g_ah itself is declared with the rest of the panel state
   because the panel draws it. The overlay draws these cells and the headless verb prints
   these counts; neither recomputes anything, because a report that is counted twice is a
   report that can disagree with itself -- and it did, on the second map, the first time
   this was built with a count at each end. */
extern unsigned char g_ahMark[EDIT_GRID_MAX];

int ah_mark_count(void);

int ah_relief_corners(void);

unsigned ah_wet_hash(void);

int ah_fit(char* why, int whyN);

void ah_button(void);

void eui_draw_ahmark(int fbw, int fbh);

/* ------------------------------------------------------------------------------------
 *  The ELEVATION STROKE: hold the button and drag, exactly like the terrain stroke.
 *  Elevation was click-per-block -- "this makes it hard to paint connected terrain" --
 *  while the terrain brush already dragged. Same contract as edit_stroke_*: ONE
 *  snapshot when the stroke begins, ONE undo step when it ends, an anti-smear guard on
 *  the last block painted so motion inside a block does not re-toggle it (which for
 *  the PASS and RAMP tools would flicker the block on and off under the pointer).
 * ---------------------------------------------------------------------------------- */
extern bool     g_elevStrokeOn;
extern EditSnap g_elevStrokeBefore;
extern int      g_elevStrokeBX, g_elevStrokeBY;
extern int      g_elevStrokeWrote;

void elev_stroke_apply(int bx, int by);

static void elev_stroke_begin(int bx, int by)
{
    g_elevStrokeBefore = edit_snapshot("elevation");
    g_elevStrokeOn = true;
    g_elevStrokeBX = bx; g_elevStrokeBY = by;
    g_elevStrokeWrote = 0;
    elev_stroke_apply(bx, by);
}

static void elev_stroke_move(int bx, int by)
{
    if (!g_elevStrokeOn) return;
    if (bx == g_elevStrokeBX && by == g_elevStrokeBY) return;
    g_elevStrokeBX = bx; g_elevStrokeBY = by;
    elev_stroke_apply(bx, by);
}

void elev_stroke_end(void);

/* ------------------------------------------------------------------------------------
 *  THE SMOOTH BRUSH
 *
 *  The second elevation tool. It writes g_pack.corner directly, one raw byte a corner,
 *  and it dresses nothing: no tier, no mask, no cliff art. The rung tool is untouched --
 *  elev_paint, elev_write, elev_heights and elev_refusal are not called from here and
 *  not modified by it.
 *
 *  THE DOSE, which is what makes a stroke a pure function of how long it was held.
 *  Every corner under the brush accumulates a DOSE -- weight x time x strength -- and
 *  its byte is then a function of the byte it had when the stroke began and that dose.
 *  Nothing is read back and re-written, so the arithmetic cannot drift with the number
 *  of steps, and ERASE composes exactly:
 *
 *      raise   v = base + SBR_RAISE_RATE * dose
 *      lower   v = base - SBR_RAISE_RATE * dose
 *      erase   v = D + (base - D) * max(0, 1 - SBR_ERASE_K * dose)
 *
 *  D IS THE MAP'S OWN GROUND DATUM AND NOT A CONSTANT -- see sbr_flat_byte. It is the
 *  byte load_pack re-zeroed the world on, so a corner at D draws at world y 0.000. On a
 *  corner already at D the formula is exactly D at every dose, which is what makes ERASE
 *  a no-op on ground nobody has touched. It does not go through a tier: the ladder is
 *  0/64/128/191/255 with ties down, a round trip through it loses up to 32 units a
 *  corner, and on SCG01EA the datum (90) is not on the ladder at all.
 *
 *  AND THE INTEGRATION IS AT A FIXED TIMESTEP. The frame hands over its dt; this banks
 *  it and consumes whole 1/SBR_TICK_HZ ticks. The tick count over a held stroke depends
 *  on the time held, not on the frame rate, so the same stroke fed 25 ms frames and 5 ms
 *  frames produces the same bytes -- which G151 measures rather than asserts.
 *
 *  WATER IS REFUSED, NOT DRAWN THROUGH. The water surface is built from the terrain's
 *  own corners, so raising a corner the sea touches lifts the sea into a hill. A corner
 *  any of whose four cells is water is skipped, and the refusal is SAID once a stroke
 *  rather than being a stroke that quietly does nothing.
 * ---------------------------------------------------------------------------------- */

extern bool          g_sbrOn;
extern EditSnap      g_sbrBefore;
extern double        g_sbrHeld;        /* how long the button has been down     */
extern int           g_sbrCX, g_sbrCY;   /* the cell the pointer is over      */
extern bool          g_sbrMoved;     /* did any byte actually change?         */
extern bool          g_sbrSaidWet;   /* the water refusal is said once        */
extern int           g_sbrWet, g_sbrFoot;
extern int           g_sbrTicks;
/* THE FRAME LOOP'S CLOCK, banked between pumps -- see sbr_frame, which is the only
   thing that reads or writes either of them. */
extern unsigned      g_sbrLastMs;
extern bool          g_sbrHaveMs;
extern int           g_sbrLoX, g_sbrLoY, g_sbrHiX, g_sbrHiY;   /* corners touched     */
extern unsigned char g_sbrBase[C3D_CORN_MAX * C3D_CORN_MAX];
extern float         g_sbrDose[C3D_CORN_MAX * C3D_CORN_MAX];

/* THE MAP'S OWN GROUND DATUM, as a raw corner byte. See the note beside the declaration
   up with the rest of the tuning: load_pack re-zeroes the world on the median corner of
   the PLAYABLE RECT and keeps that level in g_terrainBase (world units, 1 unit = 64
   bytes), so this is the byte whose drawn height is exactly 0.000 on this map. A map the
   editor made carries 1.0 there, which is the byte 64, so a user map keeps the answer it
   always had.

   NO HEIGHTMAP, NO QUESTION: a pre-PK9 pack has no corners for the brush to write and
   g_terrainBase is left at 0, which is a level and not an answer -- so the rung the
   ladder calls ground is returned instead of a spurious byte 0. */
static unsigned char sbr_flat_byte(void)
{
    if (g_pack.corner.empty()) return ELEV_RUNG[1];
    long r = lrintf(g_terrainBase * 64.0f);
    if (r < 0)   r = 0;
    if (r > 255) r = 255;
    return (unsigned char)r;
}

float sbr_weight(int gx, int gy, float ccx, float ccy);

unsigned char sbr_value(unsigned char base, float dose);

void sbr_reseed_tiers(void);

void sbr_tick(void);

void sbr_stroke_begin(int cx, int cy);

static void sbr_stroke_hover(int cx, int cy)
{
    if (!g_sbrOn) return;
    g_sbrCX = cx; g_sbrCY = cy;
}

void sbr_stroke_frame(float dt);

void sbr_stroke_end(void);

/* IS THE STROKE THE BRUSH IS RUNNING STILL BEING HELD?
 *
 * THE DEFECT THIS ANSWERS. sbr_stroke_end had exactly one non-headless caller, the
 * LEFT-button-up arm of the event loop, while the pump below runs every frame with no
 * condition on it at all. A release is not guaranteed to arrive there: the window can
 * lose focus with the button down and the release lands in whatever took the focus; a
 * dialog can open over the map; the panel's mode or its page can change under the
 * pointer; the editor can be switched off, or PLAY can reboot the world. Every one of
 * those left a stroke integrating for ever -- dose climbing to SBR_MAX_DOSE, ground
 * still moving, no undo entry filed and the unlock never decided.
 *
 * SO THE PUMP CLOSES IT. The pump is the one thing that runs in every one of those
 * states, and this is everything that has to still be true for the stroke to go on:
 *
 *   the editor is up                 g_editOn
 *   its ELEVATION panel is showing   g_editMode == 2
 *   on the SMOOTH page               g_sbrPage == 1
 *   with no dialog over the map      edit_modal_up()
 *   this window has the keyboard     SDL_GetKeyboardFocus(), which is NULL the
 *                                    moment the window is not the focused one
 *   and the left button is down      SDL_GetMouseState
 *
 * The last two are what focus loss and a swallowed release look like from inside the
 * loop, and they need no window handle, which is why they can be asked here. */
static bool sbr_stroke_still_held(void)
{
    if (!g_sbrOn) return true;              /* nothing to abandon */
    if (!g_editOn || g_editMode != 2 || g_sbrPage != 1) return false;
    if (edit_modal_up()) return false;
    if (SDL_GetKeyboardFocus() == NULL) return false;
    return (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;
}

/* THE FRAME LOOP'S ONLY DOOR INTO THE BRUSH, AND IT TAKES A CLOCK READING.
 *
 * THE DEFECT THIS CLOSES, and it is the one that made the framerate gate blind. The loop
 * computes one dt, clamps it -- "a stall must not teleport the camera" -- and used to
 * hand that same clamped dt to the brush. A frame longer than the camera's ceiling then
 * contributed the ceiling and not the time it took, so a held stroke was a function of
 * the frame rate again, which is the single property the fixed-tick integration exists
 * to guarantee. The gate could not see it because the headless verb called the pump
 * directly, below the clamp: it measured a path no player takes.
 *
 * So the loop hands over the CLOCK and not a delta. There is no dt at the call site for
 * a clamp to touch, the delta is worked out here, and the headless verb drives THIS
 * function with simulated stamps -- the same journey, one function, one gate.
 *
 * THE FIRST CALL OF A STROKE CONTRIBUTES NOTHING. sbr_stroke_begin drops the latch, so
 * the first pump after the press only reads the clock; without that the stroke would be
 * charged for the whole gap since the last time the pump ran, which on a press that
 * follows a long pause is not time the button was down. The press itself is already a
 * tick -- see sbr_stroke_frame. */
static void sbr_frame(unsigned nowMs, bool stillHeld)
{
    if (g_sbrOn && !stillHeld) { sbr_stroke_end(); return; }
    if (!g_sbrHaveMs) { g_sbrLastMs = nowMs; g_sbrHaveMs = true; }
    const unsigned d = (nowMs > g_sbrLastMs) ? (nowMs - g_sbrLastMs) : 0u;
    g_sbrLastMs = nowMs;
    sbr_stroke_frame((float)d / 1000.0f);
}

unsigned sbr_corner_hash(void);

void edit_place_waypoint(int i, int cx, int cy);

void edit_clear_waypoint(int i);

/* ------------------------------------------------------------------------------------
 *  THE HORIZON
 *
 *  The renderer draws terrain and nothing else -- no sky, no backdrop -- because the
 *  console camera's pitch is always 44 to 53 degrees against a 50 degree field, so the
 *  horizon is off the top of the screen and there is never anything to see above it.
 *
 *  The editor's free camera can look level. Then most of the window is the clear colour,
 *  and the project owner's report of it was exactly right: "the map turns black". Measured before
 *  this: 81% of the view at pitch 20.
 *
 *  So the editor draws a ground-to-sky gradient behind the world. It is deliberately
 *  drab -- this is a work surface, not a vista -- and it exists to say "you are looking
 *  past the edge of the map" instead of saying nothing at all.
 * ---------------------------------------------------------------------------------- */

/* ------------------------------------------------------------------------------------
 *  OWNERSHIP COLOURS, THROUGH THE GAME'S OWN LIVERIES
 *
 *  The renderer recolours a model by house: a seat's PlayerColorType picks a livery slot,
 *  the slot picks a texture sheet, and the sheets past the cartridge's own two are built
 *  out of the two decodes every pack already carries. That join is made by asking the
 *  brain which seat took which house, which is a question only a running skirmish can
 *  answer -- so in the editor the join was empty, and every owner that was not GDI fell
 *  through to the one base texture. Twelve houses, one grey army, and no way to see whose
 *  anything was. The selection box and the radar blip went the same way, because they read
 *  the same lookup.
 *
 *  A map being AUTHORED has no lobby and no seats, but a house still has a colour of its
 *  own: the RemapColor its HouseTypeClass declares. That is what goes in, into the SAME
 *  table the skirmish path fills, so nothing downstream is touched or duplicated.
 *
 *  ONLY THE MULTIPLAYER SEATS. GoodGuy, Neutral and Special all declare gold and BadGuy
 *  light blue, but the cartridge does not paint them that way: it carries two house
 *  texture sets and gives the sand one to GDI alone, so a civilian building is blue-grey
 *  on the console. Resolving those four here would turn every neutral building gold and
 *  disagree with the game the map is being made for. They keep the two-livery answer they
 *  already fall through to.
 * ---------------------------------------------------------------------------------- */

/* PlayerColorType per multiplayer house, in HousesType order from Multi1: light blue,
   orange, green, blue, gold, red, grey, brown. Read off the house table the brain
   compiles, not chosen here. Written to eight because the house table is; the count is
   still EDIT_MAX_PLAYERS and the static assert beside it keeps the two in step. */
static const signed char EUI_HOUSE_LIVERY[8] = { 1, 4, 3, 5, 0, 2, 6, 7 };

/* Is this colour's sheet already in the pack that is loaded NOW? Asked of the pack rather
   than remembered in a flag: New Map onto another theater reboots onto a different pack
   and frees every extra sheet with it, so a remembered "already built" would be a promise
   about textures that no longer exist. The two colours that map to a slot below 2 are the
   sheets the pack ships, and there is nothing to build for them. */
static bool edit_livery_built(int colour)
{
    const int slot = team_livery_slot(colour);
    if (slot < 2) return true;
    for (size_t i = 0; i < g_pack.tex.size(); i++)
        if (g_pack.tex[i].gl_extra[slot - 2]) return true;
    return false;
}

void edit_livery_sync(void);

void edit_draw_horizon(int fbw, int fbh);

void edit_emit_triggers(FILE* out);

void edit_emit_teams(FILE* out);

void edit_new_trigger_name(char* out, int n);

/* ------------------------------------------------------------------------------------
 *  ZONES -- [CellTriggers]
 *
 *  A cell carries at most ONE trigger (display.cpp:1359-1391, and the read skips a cell
 *  whose IsTrigger is already set, so the first entry wins). So a zone is not a shared
 *  object that rules subscribe to: the cell belongs to exactly one rule, and painting it
 *  for another takes it away from the first.
 *
 *  This is 80% of all trigger attachment in the shipped campaign -- 4,462 cell entries,
 *  collapsing into about 305 painted regions averaging 19 cells each. A per-cell list
 *  would be unusable; the gesture is a brush.
 *
 *  Cell 0 cannot carry one (`cell > 0` in the read), which is worth honouring rather
 *  than writing a line the engine silently drops.
 * ---------------------------------------------------------------------------------- */

void edit_read_zones(const char* path);

void edit_emit_zones(FILE* out);

static int edit_zone_cells(int t)
{
    int n = 0;
    for (int c = 1; c < edit_ini_cells(); c++) if (g_cellTrig[c] == t) n++;
    return n;
}

void edit_paint_zone(int cx, int cy, bool erase);

/* ------------------------------------------------------------------------------------
 *  TERRAIN: the drawers
 *
 *  Seven families, grouped by the template's own INI name, the same split the browser
 *  editor uses. CLIFFS ARE DELIBERATELY ABSENT: they are derived from elevation, not
 *  painted, which is a design decision the project owner made and not an omission.
 *
 *  Only templates this theater's bank can actually draw are offered. The two banks
 *  differ, and offering a tile that resolves to no art would be a palette entry that
 *  does nothing.
 * ---------------------------------------------------------------------------------- */

int terr_group_of(const char* nm);

int edit_stamp_template(int tid, int cx, int cy, bool undoable);

/* ------------------------------------------------------------------------------------
 *  BRIDGES AND FORDS
 *
 *  A bridge is not a tile you scatter: it is a CROSSING, and it only makes sense where
 *  the river continues past both of its ends. The browser editor measured that rule off
 *  221 shipped placements and found it unanimous, so it is a rule and not a heuristic.
 *
 *  FORDs get no rule -- the same measurement found none -- and that absence is recorded
 *  rather than guessed at.
 * ---------------------------------------------------------------------------------- */

/* THE MEASURED MOUTHS. Each entry is (icon, direction): the cell of the block where the
   bridge meets the bank, and the way the river has to carry on from it. Measured off 221
   shipped placements and unanimous over all of them -- 24/24, 27/27, 15/15 and 26/26 --
   which is what makes it a rule rather than a preference.
   FORD1 and FORD2 are crossings too and get NO rule: the same measurement found none,
   and that absence is recorded rather than guessed at. */
struct BridgeMouth { unsigned short tmpl; unsigned char icon; char dir; };
extern const BridgeMouth BRIDGE_MOUTHS[10];
static const int BRIDGE_MOUTH_N = (int)(sizeof(BRIDGE_MOUTHS) / sizeof(BRIDGE_MOUTHS[0]));

static bool edit_is_crossing(int tid)
{
    if (tid < 0 || tid >= EDIT_TEMPLATE_COUNT) return false;
    const char* n = EDIT_TEMPLATES[tid].name;
    return !strncmp(n, "BRIDGE", 6) || !strncmp(n, "FORD", 4);
}

/* Is this cell water, as the .BIN sees it? */
static bool edit_cell_is_water(int cx, int cy)
{
    if (cx < 0 || cy < 0 || cx >= g_gridW || cy >= g_gridH) return false;
    const int land = edit_land_at(cx, cy);
    return land == EDIT_LAND_WATER;
}

/* ------------------------------------------------------------------------------------
 *  TERRAIN: strokes
 *
 *  A drag paints one block per cell CROSSED, never repeatedly while the pointer holds
 *  still -- the browser calls that anti-smear and it is what stops a slow hand writing
 *  the same block forty times.
 *
 *  ONE STROKE IS ONE UNDO. The snapshot is taken when the stroke begins, not per stamp,
 *  so dragging back and forth over the same ground still undoes to where you started
 *  rather than unwinding a hundred steps.
 * ---------------------------------------------------------------------------------- */

extern bool     g_strokeOn;
extern EditSnap g_strokeBefore;
extern int      g_strokeCX, g_strokeCY;   /* last cell stamped */
extern int      g_strokeCells;

static void edit_stroke_paint(int cx, int cy);

void edit_stroke_begin(int cx, int cy);

static void edit_stroke_paint(int cx, int cy)
{
    if (!g_strokeOn || g_terrArmed < 0) return;
    if (cx == g_strokeCX && cy == g_strokeCY) return;      /* same cell: anti-smear */
    g_strokeCX = cx; g_strokeCY = cy;
    g_strokeCells += edit_stamp_template(g_terrArmed, cx, cy, false);
}

void edit_stroke_end(void);

/* ------------------------------------------------------------------------------------
 *  TOOLS
 *
 *  The browser editor has a 56-unit rail down the left with four tools and one action,
 *  and the native editor had none of it -- which is both a layout gap and, more to the
 *  point, a capability gap: MOVE, PICK and ERASE have no keyboard or menu equivalent
 *  here, so a mistake could be made but not taken back.
 *
 *  Same four tools, same keys as the web (V M I X), same camera action on 0.
 * ---------------------------------------------------------------------------------- */

/* The catalog entry a placed object came from, so PICK can arm the same thing again. */
static int edit_item_of(const SimObject& o)
{
    for (int i = 0; i < EDIT_ITEM_N; i++)
        if (!strcmp(EDIT_ITEMS[i].code, o.type)) return i;
    return -1;
}

/* ------------------------------------------------------------------------------------
 *  THE DELETE STACK
 *
 *  A cell is not one thing. Top down it can carry an OBJECT (a unit, an infantryman, a
 *  building or a piece of scenery), a WALL, an authored SMUDGE, a TIBERIUM overlay, and
 *  under all of them the TERRAIN TEMPLATE. DELETE takes exactly one of those per press,
 *  from the top, and the press after the last of them puts the ground back to plain
 *  clear -- which is what "default" means for a cell in this editor.
 *
 *  ONE PER PRESS, and one undo step per press. A key that emptied the cell in one go
 *  would cost a whole cell to a mistake; a key that only ever took the top thing would
 *  leave the rungs below it unreachable, which is what tiberium and smudges were before
 *  this: erase looked at walls and objects and at nothing else, so a cell carrying a
 *  tiberium field answered "nothing to erase" for ever.
 *
 *  OBJECTS BEFORE WALLS, which is the other way round from how this used to read. The
 *  old order argued that a wall is overlay, so a click on a walled cell means the wall.
 *  That is true of a cell with nothing but a wall on it, and those are the only cells it
 *  was ever tested on -- but edit_cell_ok refuses a footprint only over BUILDING and
 *  TERRAIN, so an infantryman may legally stand on a sandbag, and pulling the sandbag
 *  out from under him is not what "delete what I am pointing at" means.
 *
 *  BIBS ARE NOT A RUNG. The apron under a building is laid by the engine and the writer
 *  deliberately never emits one, so taking one off would change the preview and nothing
 *  that ever reaches the disk.
 *
 *  NEITHER ARE WAYPOINTS OR TRIGGER ZONES. Those do not sit on the cell: they are
 *  map-wide tables that point AT one, each already has its own gesture in the mode that
 *  owns it, and a player start lost to a stray DELETE is a worse outcome than one that
 *  asks for the right mode first.
 * ---------------------------------------------------------------------------------- */

/* The topmost AUTHORED smudge on this cell, or -1. Types 12..14 are the engine's own
   bibs, which the writer skips, so they are skipped here for the same reason. */
static int edit_smudge_at(int cx, int cy)
{
    for (int i = (int)g_smudges.size() - 1; i >= 0; i--)
        if (g_smudges[i].x == cx && g_smudges[i].y == cy && (int)g_smudges[i].type < 12)
            return i;
    return -1;
}

static int edit_tib_at(int cx, int cy)
{
    for (int i = (int)g_tib.size() - 1; i >= 0; i--)
        if (g_tib[i].x == cx && g_tib[i].y == cy) return i;
    return -1;
}

/* IS A BUILDING'S OWN APRON ON THIS CELL? edit_smudge_at above deliberately cannot see
   one: the writer never emits a bib and DELETE must not take one. A brush has to see it,
   because SmudgeClass::Mark writes only into a cell whose Smudge is SMUDGE_NONE
   (smudge.cpp:222) and a bib is a smudge. */
static bool edit_bib_at(int cx, int cy)
{
    for (size_t i = 0; i < g_smudges.size(); i++)
        if (g_smudges[i].x == cx && g_smudges[i].y == cy && (int)g_smudges[i].type >= 12)
            return true;
    return false;
}

/* The palette's smudge rows and the SmudgeType each one means. SMUDGE_CRATER1 is 0 and
   SMUDGE_SCORCH1..6 are 6..11 (defines.h:1401-1412). */
struct SMUDGE_ROW_t { const char* code; unsigned char type; };
extern const SMUDGE_ROW_t SMUDGE_ROW[7];
static const int SMUDGE_ROW_N = (int)(sizeof SMUDGE_ROW / sizeof SMUDGE_ROW[0]);

void edit_smudge_put(int x, int y, int type);

/* IS THIS CELL'S GROUND ALREADY THE DEFAULT?
 *
 * TEMPLATE_NONE is the cartridge's clear cell and template 0 (TEMPLATE_CLEAR1) is not:
 * over the 100 shipped dense .BIN files template 0 appears in none of 245,760 cells,
 * while 295,114 cells carry 255. The ICON byte beside it is not part of the answer --
 * edit_repaint_cell derives a clear cell's icon from the cell's own coordinates the way
 * CellClass::Clear_Icon does and never reads the stored one, and only 14,733 of those
 * 295,114 clear cells carry a non-zero icon at all. So 255 alone is "already clear". */
static bool edit_ground_is_default(int cx, int cy)
{
    if (!g_editHaveBin) return true;         /* no .BIN: there is no ground to put back */
    if (cx < 0 || cy < 0 || cx >= g_editBinW || cy >= g_editBinH) return true;
    return g_editTmpl[cy * g_editBinW + cx] == 255;
}

bool edit_erase_at(int cx, int cy);

bool edit_pick_at(int cx, int cy);

bool edit_move_to(int idx, int cx, int cy);

void edit_look_at_rule(int rule);

void edit_frame_map(void);

void edit_set_mode(int m);     /* defined with the tabs, below */

bool edit_key(int sym);

/* ------------------------------------------------------------------------------------
 *  --painttest: does painting change BOTH the saved bytes and the drawn art?
 *
 *  The two can disagree in either direction and each failure looks different: write the
 *  .BIN and not the UVs and the map saves correctly while showing the old tile; write
 *  the UVs and not the .BIN and it looks right until you reload it. So the test checks
 *  both, and then undoes and checks both went back.
 * ---------------------------------------------------------------------------------- */

int edit_painttest(void);

/* ------------------------------------------------------------------------------------
 *  THE EDITOR CAMERA -- Unreal's, as the requirement asked for
 *
 *      right mouse held + move    look around
 *      W A S D                    fly, relative to where you are looking
 *      Q E                        down, up
 *      wheel                      fly speed (while looking), zoom otherwise
 *
 *  WHY IT IS BUILT ON THE CONSOLE CAMERA RATHER THAN BESIDE IT
 *
 *  The renderer has one camera and a hand-written inverse of it, and picking, the
 *  minimap, culling and every screen-space bound go through that inverse. A second
 *  camera would mean a second inverse and two chances to be subtly wrong. So the console
 *  camera grew the three things it was missing -- a yaw, a pitch of its own and an eye
 *  height of its own -- and every one of them is swept by --picktest.
 *
 *  With the editor off all three sit at their console defaults and not one number moves.
 *
 *  LOOKING ROTATES ABOUT THE EYE, not about the look-at point. That is the difference
 *  between Unreal's free-look and an orbit, and it is the whole feel of the thing: the
 *  camera model is stored as a look-at point plus a distance, so every rotation
 *  recomputes the look-at point to leave the eye exactly where it was.
 * ---------------------------------------------------------------------------------- */

extern bool  g_camLook;      /* the right button is down and we are looking */

void edit_cam_set_eye(float ex, float ey, float ez);

/* The editor takes the camera the moment it opens: until it does, the eye height is the
   console's rule and the first rotation would jump. */
static void edit_cam_begin(void)
{
    if (g_camAtYFree > -1.0e8f) return;          /* already ours */
    g_camPitchFree = n64_pitch();                /* freeze the derived pitch          */
    g_camAtYFree   = cam_at_y();                 /* the game's own eye height, so nothing moves */
}

static void edit_cam_release(void)
{
    g_camAtYFree   = -1.0e9f;
    g_camPitchFree = -1.0f;
    g_camYaw       = 0.0f;
}

void edit_cam_look(float dx, float dy);

void edit_cam_fly(float fwd, float right, float up);

/* ------------------------------------------------------------------------------------
 *  --elevtest
 *
 *  The claim the whole tool rests on is that a 32x32 tier field can stand in for a
 *  65x65 heightmap without the map visibly changing. That is testable directly: seed the
 *  tiers off a shipped map, derive heights back out, and compare against what the
 *  cartridge actually shipped.
 *
 *  It will NOT be exact and is not supposed to be -- 41% of playable corners sit off the
 *  five-rung ladder. What matters is that the error is small and centred, which is what
 *  the browser measured (median +0.000 over 12,964 samples) and what this re-measures
 *  natively rather than taking on trust.
 * ---------------------------------------------------------------------------------- */

int edit_elevtest(void);

/* ------------------------------------------------------------------------------------
 *  --uitest: does every control the panel DRAWS actually answer a click?
 *
 *  A hand-rolled UI has one characteristic failure: the draw and the hit test drift
 *  apart, and the symptom is not a crash or a wrong colour, it is a button that does
 *  nothing. There is no way to notice that by looking at a screenshot, which is exactly
 *  how the panel shipped with dead controls.
 *
 *  So this walks the layout, and for every control it takes the CENTRE OF THE RECTANGLE
 *  THE DRAW USES and asks eui_hit what is there. Agreement is the test. It runs headless
 *  in milliseconds and needs no window, so it can be run on every build.
 * ---------------------------------------------------------------------------------- */

int eui_expect(float x, float y, int fbw, int fbh, int want, int wantArg,
                      const char* what, int* fails);

void eui_expect_not(float x, float y, int fbw, int fbh, int notKind, int notArg,
                           const char* what, int* fails);

int edit_uitest(int fbw, int fbh);

/* ------------------------------------------------------------------------------------
 *  Placing
 * ---------------------------------------------------------------------------------- */

/* Push one object into the document. This is the same path --posetest uses to prove the
   renderer will draw objects cnc_eyes invented: fill a SimObject, push it, and the real
   cartridge mesh appears with its shadow, its health bar and its radar blip. The brain
   is not consulted and must not be -- it has no create-with-house-and-cell, and every
   creation path it does have is a game action with game consequences. */

/* WHERE A TERRAIN OBJECT REALLY STANDS, which is not the middle of the cell its INI
 * line names.
 *
 * TerrainClass::Center_Coord is Coord_Add(Coord, Class->CenterBase) (terrain.cpp:705).
 * Coord is NOT the middle of that cell. ObjectClass::Unlimbo stores
 * Class_Of().Coord_Fixup(coord) (object.cpp:1258), TerrainTypeClass::Coord_Fixup is
 * Coord_Whole (tdata.cpp:965), and Coord_Whole zeroes both sub-lepton fields
 * (function.h:786-791), so Coord is the cell's CORNER. A recorded dump agrees: a T01 on
 * cell 39,51 reports lx=9984, which is 39*256 with no half cell in it. CenterBase is the
 * XYP_COORD
 * pair every type declares in tdata.cpp: a PIXEL offset turned into leptons by
 * (p * 256) / 24, integer division included (function.h:727, display.h:41-46).
 *
 * Measured on T01: XYP_COORD(11, 41) is 117 and 437 leptons, so the tree stands at
 * cell + (128 + 117)/256 east and (128 + 437)/256 south, i.e. +0.957 and +2.207. That is
 * 1.707 cells SOUTH of the cx + 0.5, cy + 0.5 this function used to stamp. Every LOADED
 * map already draws it in the right place, because the brain exports Center_Coord as
 * clx/cly and the parser divides that by 256: the editor was the only thing putting a
 * tree anywhere else, so placing one, saving and reopening made it jump.
 *
 * THE FOOTPRINT BRANCH IS NOT THE ANSWER. Most tree types occupy {(0,1)} rather than the
 * cell that was clicked, so the span centre a building uses gives cy + 1.5: closer, and
 * still 0.707 of a cell north of where T01 really is. Nor is the offset derivable from
 * the occupy list at all, and TC05 is the proof -- six cells whose span centre is
 * (1.5, 1.5), standing at (2.039, 2.414). The numbers have to be read.
 *
 * The PIXEL pair is stored rather than the lepton so a row can be checked against the
 * line it came from without arithmetic. Transcribed here rather than added to the
 * generated table header, because a script writes that file out of the brain and does
 * not emit this column yet, so a copy there would vanish the next time it ran. A type
 * with no row keeps the cell centre and says so, which is the old behaviour rather than
 * a confidently wrong new one. */
struct TerrainCenter { const char* code; short px, py; };
extern const TerrainCenter TERRAIN_CENTER[32];
static const int TERRAIN_CENTER_N =
    (int)(sizeof TERRAIN_CENTER / sizeof TERRAIN_CENTER[0]);

bool edit_terrain_center(const char* code, float* ox, float* oz);

/* ------------------------------------------------------------------------------------
 *  The five places a man can stand in a cell
 *
 *  Only infantry are allowed to stop anywhere but the middle of a cell, and only on
 *  these five points: StoppingCoordAbs (const.cpp:56) as a fraction of a cell, measured
 *  from the cell's north-west corner. The centre first, then the four quincunx spots in
 *  the order the fifth field of an [INFANTRY] line numbers them -- upper left, upper
 *  right, lower left, lower right. One table, read by the placement below and by the
 *  recovery further down: two copies of it that disagreed would put a man in one place
 *  and write another into the file.
 * ---------------------------------------------------------------------------------- */
extern const float EDIT_SUBCELL_X[5];
extern const float EDIT_SUBCELL_Z[5];

int edit_subcell_of(float wx, float wz, int cx, int cy);   /* defined below */

int edit_spot_index(float fx, float fz);

int edit_free_subcell(int cx, int cy, int want);

bool edit_place_q(int cx, int cy, bool quiet);

/* A click says why it was refused. A search that is probing dozens of cells does not --
   74 lines of "that one is water either" is noise that buries the one line that matters. */
static bool edit_place(int cx, int cy) { return edit_place_q(cx, cy, false); }

void edit_draw_footprint(int fbw, int fbh);

/* ------------------------------------------------------------------------------------
 *  Saving
 *
 *  THE WRITER OWNS FIVE SECTIONS AND PRESERVES EVERYTHING ELSE.
 *
 *  A scenario INI holds far more than the editor understands: triggers, teamtypes, the
 *  AI's base list, the mission briefing, per-house credits and alliances. A writer that emitted
 *  only what it knows would silently gut a campaign mission the first time it saved --
 *  the map would still load, and every trigger that made it a mission would be gone.
 *
 *  So this reads the scenario's own INI and copies it out line for line, replacing only
 *  the sections it owns and appending them if they were absent. Everything it does not
 *  understand travels through untouched, which is also the honest position: the editor
 *  has no opinion about triggers and should not express one.
 *
 *  Cell numbering is y*64 + x, the engine's own INI space, which is the same number the
 *  .BIN is indexed by.
 * ---------------------------------------------------------------------------------- */

/* The five the editor is responsible for. Anything else in the file is passed through. */
extern const char* const EDIT_OWNED[7];
static const int EDIT_OWNED_N = (int)(sizeof(EDIT_OWNED) / sizeof(EDIT_OWNED[0]));

bool edit_section_is_owned(const char* name);

/* ------------------------------------------------------------------------------------
 *  What the editor cannot see, and therefore must not invent
 *
 *  An INI object line carries an ORDER (Guard, Hunt, Area Guard, Sticky...) and a
 *  TRIGGER name. The brain does not export either, so SimObject does not carry them, so
 *  the editor genuinely does not know them. Writing a constant "Guard,None" for every
 *  object looked harmless and was not: on SCG01EA it rewrote a Hunt infantryman and four
 *  Area Guards into Guards, which changes what the mission does.
 *
 *  So they are remembered from the file that was read. An object that was already there
 *  keeps its own order and trigger; one the editor placed gets Guard and None, which is
 *  the right default for a thing with no history. Keyed on house+type+cell, which is
 *  what identifies an object in an INI -- the leading index is just a line number.
 * ---------------------------------------------------------------------------------- */

static void edit_prior_key(char* out, size_t n, const char* house, const char* type, int cell)
{
    snprintf(out, n, "%s|%s|%d", house, type, cell);
}

static const EditPrior* edit_prior_find(const char* house, const char* type, int cell)
{
    char key[64];
    edit_prior_key(key, sizeof key, house, type, cell);
    for (size_t i = 0; i < g_editPrior.size(); i++)
        if (!strcmp(g_editPrior[i].key, key)) return &g_editPrior[i];
    return NULL;
}

/* THE ORDER AN OBJECT THE EDITOR PLACED GOES OUT WITH.
 *
 * Guard for everything was right until there was tiberium to place. A harvester on Guard
 * sits where it was put for the whole mission, so a map with a refinery, a harvester and
 * a field authored here still earned nothing -- measured: mission=Guard at tick 5 and at
 * tick 900, and the house's stored tiberium never left zero. The economy needs both
 * halves, and this is the second one.
 *
 * Harvest is the shipped answer rather than a preference: 80 of the 81 harvesters in the
 * campaign's [UNITS] carry it and one carries Guard, and that one is a deliberate
 * exception which survives here because a harvester read out of a file keeps its own
 * order -- this default is only ever consulted for an object with no history. Every
 * other type stays on Guard, which is what the campaign gives them too. */
static const char* edit_default_order(const char* type)
{
    return (type && !strcmp(type, "HARV")) ? "Harvest" : "Guard";
}

void edit_set_object_trigger(int idx, const char* trig);

/* Read the orders and triggers out of a scenario INI before it is overwritten. The three
   object sections have the order and trigger at different positions, which is why this
   is three cases and not one loop. */
/* Read the map's kind back out of [BASIC], so opening a map remembers what it is. */
/* OVERLAY CELLS THE EDITOR DOES NOT MODEL, carried through instead of deleted.
 *
 * [OVERLAY] holds five things: walls, tiberium, concrete, crates and the civilian field
 * decorations. The brain reports only the first two on their own channels (WALL| and
 * TIB|), so those are all the editor has ever known about -- and because it OWNS the
 * section, everything else was written out of existence the first time a map was saved.
 *
 * Measured across the 95 shipped missions: 27 wooden crates in 24 of them, 14 steel
 * crates in 13, and 96 cells of V12..V18 field decoration in 17. Open any of those in
 * the editor, save, and the crates are gone.
 *
 * The editor cannot place or erase these, so carrying them verbatim is exactly right:
 * it is the same passthrough the writer already does for every section it does not own,
 * applied to the rows of a section it owns only partly. A cell that the editor DOES
 * model wins, because the editor may have put a wall where a crate used to be.
 *
 * AND IT CANNOT PLACE TIBERIUM EITHER, which is the one of the five that decides whether
 * a map has an economy at all. The writer above emits every cell of g_tib and the
 * renderer draws them, so a map that HAS tiberium keeps it through any number of round
 * trips. There is simply no tool that adds a cell and none that takes one away, so a map
 * made from nothing has no tiberium, no refinery income, and no way to get either.
 *
 * WHAT SUCH A TOOL MUST KNOW, measured rather than assumed:
 *   - The TI number is thrown away. MapClass::Overpass runs over the playable rectangle
 *     as the scenario is read (scenarioini.cpp:489, map.cpp:905) and Tiberium_Adjust
 *     re-picks the overlay at random across TIBERIUM1..12 (cell.cpp:1913). One brush is
 *     honest; twelve would be twelve ways to write a number nobody reads back.
 *   - The growth stage is derived, not authored. The same pass sets OverlayData from the
 *     count of the cell's eight tiberium neighbours, {0,1,3,4,6,7,8,10,11}, and the cell
 *     is worth (OverlayData + 1) * 25 credits (cell.cpp:1906-1934, type.h:897). A brush
 *     that re-derives the stage over the cell it paints AND its eight neighbours, the
 *     same shape as the wall mask above, draws the field the engine will draw.
 *   - The first row never loads. OverlayClass::Read_INI keeps a cell only while it is at
 *     least one row in from the top and the bottom of the engine grid (overlay.cpp:367),
 *     so an overlay painted on row zero is gone before the mission starts. */
/* `cell` is a FLAT INI cell number (y * edit_ini_w() + x), so it has to be as wide as
   one. It was `short`, which holds a flat number for a 128 wide map and stops holding one
   at 181 cells square: on a 256 map the numbers reach 65,535 against a signed short's
   32,767, and :10530 admits anything below EDIT_GRID_MAX, so the top half of the map would
   truncate to negative and :10704 would divide a negative by the stride. Widened for the
   same reason as g_bldCellNow in cnc_eyes.cpp, and before there is a map that shows it. */
struct OverlayExtra { int cell; char name[10]; };
extern std::vector<OverlayExtra> g_ovExtra;

void edit_read_overlay_extra(const char* path);

const char* edit_ini_value(const char* p, const char* key);
/* The [Basic] lines a save drops before it writes its own copy of the two keys. */
static bool edit_is_kind_line(const char* p)
{
    return edit_ini_value(p, "OpenCNC3DKind") || edit_ini_value(p, "OpenCNC3DSmooth")
        || edit_ini_value(p, "CNC3DKind")     || edit_ini_value(p, "CNC3DSmooth");
}
void edit_read_kind(const char* path);

void edit_read_title(const char* path);

void edit_read_prior(const char* path);

static const char* edit_order_for(const SimObject& o)
{
    const EditPrior* e = edit_prior_find(o.house, o.type, o.cy * edit_ini_w() + o.cx);
    return e ? e->order : edit_default_order(o.type);
}

static const char* edit_trigger_for(const SimObject& o)
{
    const EditPrior* e = edit_prior_find(o.house, o.type, o.cy * edit_ini_w() + o.cx);
    return e ? e->trig : "None";
}

/* [Waypoints], all 28, written in DESCENDING key order the way the cartridge's own
   files do -- and the unset ones written as -1 explicitly rather than omitted, because
   display.cpp:1334 defaults a missing key to -1 and a file that says so is a file you
   can read. */
static void edit_emit_waypoints(FILE* out)
{
    fputs("\r\n[Waypoints]\r\n", out);
    for (int i = EDIT_WAYPT_COUNT - 1; i >= 0; i--)
        fprintf(out, "%d=%d\r\n", i, g_waypoint[i]);
}

/* The INI health field, 0..256 where 256 is untouched. Hardcoding 256 healed every
   damaged building on the map the first time it round-tripped -- SCG01EA ships two
   GUN turrets at 48 and 128. */
static int edit_health_of(const SimObject& o)
{
    if (o.maxstr <= 0) return 256;
    int v = (int)((double)o.str * 256.0 / (double)o.maxstr + 0.5);
    if (v < 1) v = 1;
    if (v > 256) v = 256;
    return v;
}

void edit_emit_owned(FILE* out);

int edit_write_ini(const char* src, const char* dst);

bool edit_write_bin(const char* dst);

bool edit_write_hgt(const char* dst);

/* ------------------------------------------------------------------------------------
 *  The headless proof
 *
 *  --shot runs its own loop and never enters game_loop, so nothing the editor draws in
 *  the main loop appears in a screenshot, and there is no pointer to hover with anyway.
 *  This is the same hook --posetest uses to prove the renderer draws fabricated objects:
 *  park the cursor on a known cell and draw the overlay, so a screenshot is evidence
 *  rather than a picture of the map with the feature switched off.
 * ---------------------------------------------------------------------------------- */

void edit_shot_prepare(int fbw, int fbh);

/* Save. The destination is the mission directory the game was pointed at, so a save
   lands where the engine will look for it. */

bool edit_write_seed_ini(const char* dst);

/* Make user_maps/ if it is not there. POSIX mkdir does NOT compile on mingw, which is
   why this is spelled twice -- the same wrinkle tools/win/ already carries a note about. */
static void edit_make_userdir(const char* path)
{
#if defined(_WIN32)
    _mkdir(path);
#else
    mkdir(path, 0755);
#endif
}

/* --- what the menu actually does ---------------------------------------------------- */

/* A blank map, in place. The pack stays: its atlas is the whole THEATER'S bank, not this
   map's tiles, so every cell can be repainted to anything that theater can draw. What
   changes is the .BIN, the heights, the objects and the playable rectangle.
 *
 * A theater change is the one thing this cannot do in place -- that IS a different pack
 * -- so it reboots onto a donor scenario of the wanted theater first and blanks that.
 */
static const char* edit_donor_for(int theater)
{
    if (theater == 1) return "SCB01EA";
    if (theater == 2) return "SCW01EA";
    if (theater == 3) return "SCS01EA";
    if (theater == 4) return "SCA01EA";
    return "SCG01EA";
}

const char* edit_pack_for(const char* dir, const char* scen);

void edit_set_world_grid(int nw, int nh);

void edit_next_user_name(char* out, int n);

/* ------------------------------------------------------------------------------------
 *  SAVE AS -- name the map, keep the slot
 *
 *  the project owner asked to NAME his maps instead of living with USER07. The name cannot be the
 *  FILENAME: the game finds user maps by probing USER00..USER99 (app/opencnc3d.cpp
 *  usermaps_scan), so a map saved as "Tiberium Valley.INI" would work perfectly in this
 *  editor and never appear in the game at all. So the file keeps a slot and the name
 *  goes where every list already reads it from -- [Basic] Name=.
 *
 *  And it is a true SAVE AS, not a rename: the copy takes the NEXT FREE slot, the file
 *  it came from is left exactly as it was, and the editor goes on editing the copy.
 *  That is what Save As means in every application anybody has used.
 * ---------------------------------------------------------------------------------- */

bool edit_copy_file(const char* src, const char* dst);

void edit_source_ini(char* out, int n);

void edit_saveas_open(void);

void edit_blank_map(int sizeIdx, int multi);

/* Opening and creating both go through the same reboot the Play button uses, because
   both need the pack and the mission reloaded. The request is a flag serviced at a safe
   point in the loop, for the same reason Play's is. */
extern int  g_editOpenReq;          /* 1 = open g_editOpenScen, 2 = new map */
extern char g_editOpenScen[32];
extern char g_editOpenDir[1024];   /* the folder that row was LISTED from */
extern int  g_editNewPending;

void edit_request_open(const char* scen, const char* dir);

void edit_request_new(void);

/* ------------------------------------------------------------------------------------
 *  RE-SKINNING A BORROWED PACK
 *
 *  A map made in the editor has an .INI, a .BIN and maybe a .HGT, and no baked terrain.
 *  It does not need one: a pack's atlas is the whole THEATER's tile bank, so it borrows
 *  any pack of the right theater and every cell is pointed at the tile its own .BIN
 *  names. This is the same path the editor's New Map takes, which is why it is here and
 *  not duplicated in the app.
 * ---------------------------------------------------------------------------------- */

bool edit_reskin_from_bin(const char* dir, const char* scen);

/* ------------------------------------------------------------------------------------
 *  Play, in this window
 *
 *  The whole reason the editor moved out of the browser. There is no second process, no
 *  bake step and no window to alt-tab to: the map is saved, the mission is restarted on
 *  it, and the sim runs. Press it again and you are back in the editor.
 *
 *  None of the hard part is new. cnc_eyes already restarts a mission in place --
 *  game_shutdown() then game_boot() on a live window and GL context -- which is what the
 *  application shell runs between missions and what the `remission` script verb exposes
 *  (cnc_eyes.cpp:13538). It is exercised on every mission transition with an RSS-growth
 *  assertion, so the leak question is already answered by somebody else's test.
 *
 *  The request is a FLAG, not a call. Tearing the world down from inside an SDL event
 *  handler would free the objects the rest of the frame is still walking; the loop
 *  services it at a point where nothing is half-drawn.
 * ---------------------------------------------------------------------------------- */

extern int  g_editPlayReq;    /* 1 = start playing, 2 = come back to the editor */

/* TRUE while the running mission is a PLAYTEST -- it was started from the editor and
   the editor is where every exit leads back to. Abort, Restart and the win/lose verdict
   all used to fall out of the main loop, and the main loop runs once: the process died,
   taking the editor with it. "If I Abort Mission to get back to the editor, the entire
   application just closes completely." This flag is what routes those exits home. */

/* The playtest chrome is the editor's own eui_draw now; the old top bar is gone. */

static void edit_request_trace(void)  { if (g_editOn) g_editTraceReq = 1; }

static void edit_request_play(void)   { g_editPlayReq = g_editOn ? 1 : 0; }
static void edit_request_edit(void)   { g_editPlayReq = g_editOn ? 0 : 2; }

bool edit_service_play(SDL_Window* win, const GameOpts* o);

void edit_shot_overlay_at_screen_centre(int fbw, int fbh);

/* ------------------------------------------------------------------------------------
 *  PORTABILITY, which is settled and worth not re-deriving
 *
 *  This header has exactly TWO compile targets, and both are C++14:
 *      Apple clang++            game/build.sh, app/build.sh
 *      x86_64-w64-mingw32-g++   tools/win/build-win.sh, which compiles cnc_eyes.cpp
 *                               itself (twice), so this file crosses with it for free
 *  The Win98/Glide build is a different program -- tools/win98/build.sh compiles
 *  the tier1 C sources as C89 and never sees cnc_eyes.cpp -- so do NOT contort this into C89 for
 *  a target that will never compile it.
 *
 *  KEEP IT A HEADER. tools/win/check-sources.sh fails the Windows build before anything
 *  compiles if a translation unit exists on Mac and not in tools/win/sources.sh. A
 *  header has no such obligation.
 *
 *  Verified on the mingw toolchain rather than assumed: strncasecmp and %zu are both
 *  correct here, because mingw enables its own ANSI stdio in C++ mode. They would NOT be
 *  in a .c file compiled -std=c89, which is what the Win98 modules use.
 *
 *  If a save target ever needs a directory CREATED, do not reach for mkdir(p, 0755) --
 *  it does not compile on mingw, where mkdir takes one argument. SDL_GetPrefPath is the
 *  project's answer and makes the directory itself.
 *
 *  What the include site must already have declared
 *
 *      bool  screen_to_cell(float, float, int, int, int*, int*)
 *      bool  screen_to_world(float, float, int, int, float*, float*)
 *      void  world_to_screen(float, float, float, int, int, float*, float*)
 *      float terrain_corner_y(int, int)
 *      void  begin_overlay(int, int) / end_overlay(void)
 *      void  sb_place_cell_tris(int, int, int, int)   [cnc_sidebar.h]
 * ---------------------------------------------------------------------------------- */

/* ------------------------------------------------------------------------------------
 *  --undotest: does undo really put the document back?
 *
 *  Not "does the object count return to what it was" -- that would pass for an undo that
 *  restored the right NUMBER of objects with the wrong facings, houses or orders. The
 *  test writes the map, makes N edits, undoes them, writes it again, and compares the
 *  two files BYTE FOR BYTE. The writer is the only thing that sees the whole document,
 *  so making it the judge is what makes the test worth running.
 * ---------------------------------------------------------------------------------- */

int edit_undotest(const char* dir, const char* scen);

/* ------------------------------------------------------------------------------------
 *  --scripttest: the mission's own scripting survives a round trip
 *
 *  Two separate claims, and they fail differently:
 *    UNTOUCHED  a mission that is opened and saved without editing its script keeps
 *               [Triggers] and [CellTriggers] byte for byte. This is the losslessness
 *               property, and it is what lets the editor be opened on a shipped mission
 *               without risk.
 *    EDITED     once a rule changes, what is written back parses to the same rules that
 *               were in memory -- so a save followed by a reload is a no-op.
 * ---------------------------------------------------------------------------------- */

/* A made-up world for the Enhanced logic check below: one switch for "is the Hand of
   Nod standing" and one counter for "how many times did a carrier get sprung". */
extern int g_enhTestHand;
extern int g_enhTestSprang;
static int enh_test_typecount(const char* house, const char* code)
{
    return (!strcasecmp(house, "BadGuy") && !strcasecmp(code, "HAND")) ? g_enhTestHand : 0;
}
static bool enh_test_spring(const char* name) { (void)name; g_enhTestSprang++; return true; }

int edit_scripttest(const char* dir, const char* scen);

#endif /* EDIT_MOD_H */
