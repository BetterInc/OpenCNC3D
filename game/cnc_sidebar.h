/* ==================================================================================== *
 *  OpenCNC3D -- THE SIDEBAR
 *
 *  Everything the player needs in order to BUILD: the buildable list with its cameo art,
 *  the credits/power readout, construction progress, and the placement cursor with the
 *  engine's own valid/invalid cell overlay.
 *
 *  WHAT THIS TALKS TO
 *    CNC_Get_Game_State(GAME_STATE_SIDEBAR)    -> CNCSidebarStruct  (see below)
 *    CNC_Get_Game_State(GAME_STATE_PLACEMENT)  -> CNCPlacementInfoStruct
 *    CNC_Handle_Sidebar_Request(...)           -> start/hold/cancel/place
 *  Nothing else. No engine internals, no art loading through the brain.
 *
 *  WHAT IT DELIBERATELY DOES NOT TALK TO
 *    SDL, or any window system. It is handed pixel coordinates and a button, and it
 *    draws with OpenGL 1.x immediate mode only: no shaders, no VBOs, no extensions, all
 *    transforms CPU-side. That is what the Win98 + 3dfx Voodoo2 target can run, where
 *    every glBegin(GL_QUADS) here becomes two grDrawTriangles.
 *
 *  ------------------------------------------------------------------------------------
 *  THE FACTS, AS READ OUT OF dllinterface.cpp AND THEN VERIFIED AGAINST A RUNNING GAME
 *  ------------------------------------------------------------------------------------
 *
 *  GAME_STATE_SIDEBAR fills a CNCSidebarStruct followed by a variable-length array of
 *  CNCSidebarEntryStruct. EntryCount[0] is the LEFT column (structures) and EntryCount[1]
 *  the RIGHT column (infantry/vehicles/aircraft/superweapons); the entries are stored
 *  back to back, left column first. Per entry the useful fields are:
 *
 *    AssetName        the INI name, e.g. "NUKE", "PROC", "E1", "MTNK". This is exactly
 *                     the name of the CAM_*.png cameo, so the art lookup is a strcmp.
 *    BuildableType    an RTTIType: 2 INFANTRYTYPE, 4 UNITTYPE, 6 AIRCRAFTTYPE,
 *                     8 BUILDINGTYPE, 25 SPECIAL. Pass it back UNCHANGED.
 *    BuildableID      the type index inside that RTTI. Pass it back UNCHANGED.
 *                     (BuildableType, BuildableID) is the only handle the DLL accepts.
 *    Cost             already multiplied by the house CostBias.
 *    BuildTime        ticks, from TechnoTypeClass::Time_To_Build.
 *    PowerProvided    Power - Drain for structures, so it is signed and it is what the
 *                     power meter should preview. 0 for everything else.
 *    Progress         0..1, factory->Completion()/FactoryClass::STEP_COUNT.
 *    Constructing     the factory is running.
 *    ConstructionOnHold  the factory exists, is not running and has not completed.
 *    Completed        the factory has finished; for a BUILDING this is the moment the
 *                     player may enter placement mode.
 *    Busy             THIS COLUMN's factory is occupied by some other item (or the heap
 *                     is full). It is a per-column interlock, not per-item: while a
 *                     structure is building, every structure in the column reports busy.
 *    PlacementList / PlacementListLength
 *                     only filled in once Completed && BUILDING_TYPE. These are CELL
 *                     OFFSETS to be added to the origin cell with plain integer
 *                     arithmetic (cell + offset), map stride 128 under MEGAMAPS. It is
 *                     BuildingTypeClass::Occupy_List(true), i.e. the foundation PLUS the
 *                     bib, which is why a 2x2 power plant reports 7 cells over 3 rows.
 *
 *  GAME_STATE_PLACEMENT returns false unless a building is pending placement, so it
 *  doubles as "am I in placement mode". When it succeeds it is a Count-prefixed grid of
 *  { PassesProximityCheck, GenerallyClear } over the SAME rectangle that
 *  GAME_STATE_STATIC_MAP reports: origin (MapCellX, MapCellY), size MapCellWidth x
 *  MapCellHeight. Both entry points apply the identical -1/+1 expansion to Map.MapCell*,
 *  so no second correction is needed here; the probe confirmed Count == MapCellWidth *
 *  MapCellHeight (700 == 28*25 on SCG01EA).
 *    PassesProximityCheck is evaluated for the ORIGIN cell and already accounts for the
 *      pending building's whole footprint (Passes_Proximity_Check walks its occupy list),
 *      so it answers "may this building start here", not "is this cell near a building".
 *    GenerallyClear is per cell (CellClass::Is_Generally_Clear).
 *  A cell is a legal origin when it passes proximity AND every cell of the occupy list
 *  is generally clear. That is the rule the cursor draws and the rule used here.
 *
 *  CNC_Handle_Sidebar_Request(request, player_id, buildable_type, buildable_id, cx, cy).
 *  The sequence, from DLLExportClass::Construction_Action / Start_Placement / Place:
 *
 *    SIDEBAR_REQUEST_START_CONSTRUCTION   0   no factory yet -> queues EventClass::PRODUCE
 *                                             and calls Queue_AI() immediately, so the
 *                                             sidebar reflects it on the very next poll.
 *                                             With a SUSPENDED factory -> resumes it.
 *                                             With a RUNNING factory -> refused
 *                                             ("cannot comply"), it is not a toggle.
 *    SIDEBAR_REQUEST_HOLD_CONSTRUCTION    1   EventClass::SUSPEND. Progress is kept.
 *    SIDEBAR_REQUEST_CANCEL_CONSTRUCTION  2   cancels placement first, then
 *                                             EventClass::ABANDON (refunds).
 *    SIDEBAR_REQUEST_START_PLACEMENT      3   only meaningful once Completed and the
 *                                             item is a building. Sets PlacementType,
 *                                             recalculates the proximity distances and
 *                                             calls HouseClass::Manual_Place. AFTER this
 *                                             GAME_STATE_PLACEMENT starts answering.
 *    SIDEBAR_REQUEST_PLACE                4   cell_x/cell_y are NOT engine cells. They
 *                                             are indices into the placement grid above:
 *                                             engine CELL = (MapCellY + cy) * 128 +
 *                                             (MapCellX + cx). Calls Place_Object
 *                                             directly, so success is observable on the
 *                                             next tick as the building leaving limbo.
 *    SIDEBAR_CANCEL_PLACE                 5   back to "completed, awaiting placement".
 *    SIDEBAR_CLICK_REPAIR                 6   (not used here)
 *
 *  Events queued by these calls are applied by the engine's own Queue_AI, so a single
 *  CNC_Advance_Instance after the request is enough to see the effect.
 * ==================================================================================== */
#ifndef CNC_SIDEBAR_H
#define CNC_SIDEBAR_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <string>
#include <vector>

/* THE SIDEBAR THE PLAYER ACTUALLY SEES is the 1995 MS-DOS one, rasterised on the CPU
   into an 8-bit 320x200 surface by dosbar.c and handed to the GPU as ONE texture drawn
   as ONE quad. Everything below this line that used to draw a panel out of GL rectangles
   is gone; what is left is the engine plumbing (poll, requests, placement, the script
   verbs), a DB_State filler, and hit testing done in DOS pixel coordinates. */
#include "dosbar.h"
/* WHICH SIDEBAR THE GAME DRAWS, asked for by the Visuals dialog or the Enhanced path.
   Safe to call before the pack is loaded: the wish is remembered and applied at load.

   NOTE WHAT DOES **NOT** CALL THIS: `--gfx`. The measuring instruments must keep the 1995
   DOS bar whatever fx_defaults says, and several gates depend on it -- G36f compares a
   --gfx run against a no-gfx one and asserts that ZERO sidebar columns differ between
   them, which a HUD swap would break by tens of thousands of pixels. So the dial is
   pushed into the sidebar only where a PLAYER changed it: the Enhanced path the shipping
   binary boots through, and the Visuals screen. This mirrors bilinear exactly. */
static void sb_set_hud_new(int on);
/* THE UI SCALE DIVISOR: 1 keeps the largest whole-number zoom that fits, 2
   halves it and rounds, never below 1. The same rule as sb_set_hud_new about who
   calls it: the Enhanced path, the Visuals dialog and the F5 panel -- never --gfx, never
   a preset a gate loads -- so every pixel gate keeps the picture it pins. */
static void sb_set_ui_scale(int div);
extern int g_sbUiDiv;

/* The 640x480 replacement HUD. Both paths are compiled; g_hudNew picks one at runtime so
 * the old DOS bar stays available for comparison until the new one is signed off. */
#include "hud640.h"
#include "hud_enhanced.h"
#include "hud_enhanced_catalog.h"
#include "ra_hud_pixels.h"
#include "sidebar_build_potential.h"
#include "hud_compose.h"

/* ---- the engine's cell stride, which is NOT a constant ------------------------------
 *
 * A sidebar entry's PlacementList is the building's Occupy_List copied verbatim out of
 * the engine, and an occupy list is a list of CELL DELTAS: "one row down" is +MAP_CELL_W,
 * whatever MAP_CELL_W happens to be in the brain that produced it. This file used to
 * spell that 128 four times as a literal, which was correct for exactly as long as there
 * was one brain. The XL brain's MAP_CELL_W is 1024, so on it every delta that crosses a
 * row decodes to a cell about eight rows away: a two-by-three foundation reads as six
 * cells scattered down a column, the placement cursor paints the wrong ground, and
 * sb_legal_origin tests cells the building was never going to occupy.
 *
 * Nothing catches this by looking at the picture on the classic brain, because on the
 * classic brain the literal is right.
 *
 * So the host tells this file what the loaded brain's stride actually is, taken from the
 * brain's own OpenCNC3D_ABI_Facts export rather than assumed. 128 remains the default for a
 * brain that does not export it, which is every classic build.
 */
extern int g_sbStride;
#define SB_STRIDE g_sbStride

static void sb_set_brain_stride(int stride)
{
    /* Refuse nonsense rather than propagate it: a zero would divide by zero four lines
       from here, and the smallest map this project has ever had is 64 wide. */
    if (stride >= 16 && stride <= (1 << 20)) {
        g_sbStride = stride;
    }
}

/* One line of the 1995 multiplayer player list (radar.cpp:1849 Draw_Names). `name` is
   MPlayerNames[] for that seat, which in this build already reads "PLAYER" or "COMPUTER",
   so the DOS branch that substitutes Text_String(TXT_COMPUTER) for a non-human house
   (radar.cpp:1919-1920) has nothing left to do here. `colour` is the seat's
   PlayerColorType, 0..7. `house` is its HousesType, and it is carried because Draw_Names
   walks HOUSES, not seats, and the engine hands the multiplayer houses out with
   Random_Pick (dllinterface.cpp:972). `defeated` greys the row, which is the only thing
   1995 varies per row beyond the colour (radar.cpp:1903-1908). */
struct SbRosterRow {
    char name[16];
    int  colour;
    int  house;
    int  kills;
    int  defeated;
};
#define SB_ROSTER_MAX 8

/* ---- what the host must provide ---------------------------------------------------- */

struct SbHooks {
    float (*EffectTime)(void);
    bool (*OwnedBuilding)(const char*);
    int (*BuildPotential)(uint64, OpenCNC3D_BuildPotentialEntry*, int);
    /* the brain, already dlsym'd by the host */
    bool (*GetState)(GameStateRequestEnum, uint64, unsigned char*, unsigned int);
    void (*SidebarReq)(SidebarRequestEnum, uint64, int, int, short, short);
    bool (*Advance)(uint64);
    int (*Dump)(void);
    /* the renderer's own projection, so the placement overlay lands on the right cells
       without this file knowing anything about the camera */
    void (*WorldToScreen)(float wx, float wy, float wz, int fbw, int fbh,
                          float* col, float* row);
    /* The renderer's heightfield, exact CORNER values, which are the same numbers the
       terrain pass emits as its vertices. The placement overlay needs them because it
       draws in world space through WorldToScreen above, and the ground is not the y = 0
       plane. May be left NULL: a host with no terrain then draws flat, which is what this
       file did before the hook existed. */
    float (*TerrainCornerY)(int cx, int cz);
    /* Called before the panel is laid out. The renderer parks its radar inside the
       panel and reports the height it took via sb_reserve_top(), and the layout has to
       agree with that whether it is about to DRAW a frame or merely hit-test a scripted
       click. Without this hook a script that clicks before the first frame is drawn
       tests a layout nobody ever saw. */
    void (*Layout)(int fbw, int fbh);
    /* The radar CONTENTS. dosbar.c draws the RADAR.<house> bezel and then fills the
       interior BLACK exactly as radar.cpp:433 does; what goes inside it is the host's
       map, so the host plots it straight into the same 8-bit surface. `active` is false
       when the player has switched the radar off, in which case the interior stays the
       black the bezel left. */
    void (*RadarPlot)(DB_Surface* s, const DB_Pack* p, int active);
    /* THE SAME RADAR, for the 640x480 art HUD, which wants RGBA in its own 136x120 box
       rather than indices in the DOS bar's 72x69 hole. It needs its own hook because
       sb_draw_panel branches to the new HUD and RETURNS above the RadarPlot call, so
       that one is simply never reached on this path -- which is why the new HUD showed
       the faction emblem for ever: not a broken radar, an unwired one. */
    void (*RadarPlotRGBA)(unsigned char* rgba, int w, int h, const DB_Pack* p, int active);
    int GunPlayers;
    /* THE RADAR'S SECOND FACE: WHO IS PLAYING, AND WHAT THEY HAVE KILLED.
       1995's Map button is a THREE-WAY cycle and only two of its states are a map.
       sidebar.cpp:2626-2650 Zoom_Mode_Control runs zoomed -> unzoomed -> player status
       -> zoomed, and the player-status rung is reached only when GameToPlay is not
       GAME_NORMAL (:2635 and :2646), so a campaign never sees it. radar.cpp:1849-1958
       Draw_Names is what that rung paints.
       THIS HOOK IS THE CAMPAIGN GUARANTEE, made structural rather than tested: the host
       assigns it only when the match being started is a skirmish, so in a campaign it is
       NULL, the Map button below is the two-state radar toggle it has always been, and
       no roster state is reachable at all. Fill `out` with up to `max` rows, in the
       engine's own house order, and return how many were written. */
    int (*Roster)(SbRosterRow* out, int max);
    /* Repair / Sell are DOS toggle buttons: pressing one puts the engine into that mode.
       CNC_Handle_Structure_Request(request, player_id, object_id). */
    void (*StructureReq)(StructureRequestEnum, uint64, int);
    /* The superweapons. CNC_Handle_SuperWeapon_Request(request, player_id,
       buildable_type, buildable_id, x, y) with x/y in ENGINE PIXELS, which
       DLLExportClass::Place_Super_Weapon turns into a cell and posts as
       EventClass::SPECIAL_PLACE. Present in the shipped brain since the beginning and
       referenced nowhere under game/ until v0.5.9. */
    void (*SuperWeaponReq)(SuperWeaponRequestEnum, uint64, int, int, int, int);
    /* THE TWO THINGS ARMING A SPECIAL DOES BESIDES ARMING IT. sidebar.cpp:2304-2307
       runs three statements in a row when a ready special is clicked: it sets
       IsTargettingMode, it calls Unselect_All(), and it says "select target". The
       selection clear is not cosmetic: the engine reads targeting only in the
       no-selection arm of its cursor logic (display.cpp:3279-3327), so without the
       clear the targeting cursor is unreachable. Both live out here rather than in this
       file because the selection is mirrored from the brain by the renderer and the
       speech queue belongs to the audio engine.
         Unselect: clears the engine's selection and re-syncs the mirror.
         Speak:    an index into the VOX table; 33 is SELECT1, VOX_SELECT_TARGET. */
    void (*Unselect)(void);
    void (*Speak)(int vox_index);
    /* THE PLAYER ASKED FOR A BUILD THE HOUSE CANNOT PAY FOR. Raised by a cameo click (and
       the repeat-last-build key) that starts or resumes production while the money is
       short; see sb_funds_short. The renderer owns the speech queue and the clock, so it
       decides whether and when "Insufficient funds" is said. May be left NULL. */
    void (*NoFunds)(const char* name, long long money, int owed);
    /* WHAT IS STANDING ON A CELL THE PLAYER CAN SEE NOTHING ON. The placement overlay
       paints a refused cell red straight out of the engine's own GenerallyClear flag,
       and on a temperate map the commonest reason a cell will not take a foundation is
       a TC01..TC05 tree clump. The cartridge registers all five with model index -1 in
       every theater, so the console draws no pixels there and neither does this
       renderer: the red sits on what looks like open grass and reads as a broken cursor
       rather than as a rule, with the reason living only in a log line.
       The host answers with the object's own 1995 name for a cell it draws NOTHING for,
       and NULL for everything else, because a rock or a barracks needs no caption when
       the player is already looking at it. The returned pointer must outlive the call.
       A NULL hook means no captions at all, which is what this file did before the hook
       existed. */
    const char* (*CellBlocker)(int cellx, int celly);
    /* IS A STRUCTURE STANDING ON THIS CELL. The modern placement grid paints the cells of
       nearby buildings amber, so the player can read where the base already is and why the
       grid stops there; the placement grid's own flags say only "not clear", which a tree
       and a barracks share. NULL means no amber, and nothing else changes. */
    int (*CellStructure)(int cellx, int celly);
    /* HOW MUCH OF THE GROUND AT A WORLD POINT THE PLAYER CAN SEE, 1 in the open and 0
       under full shroud. The modern grid fades with it, so it never draws a lattice over
       ground nobody has explored. NULL means everything is seen. */
    float (*GroundSeen)(float wx, float wz);
    /* THE PLAYER'S OWN WALL ON A CELL: its kind (0 SBAG, 1 CYCL, 2 BRIK, 3 BARB, 4 WOOD)
       when the local player owns a wall there, else -1. The wall line preview anchors on
       it. NULL means no preview, and placing a wall shows the one piece. */
    int (*OwnWallKind)(int cellx, int celly);
    /* GAME_STATE_STATIC_MAP geometry; also the placement grid origin and size */
    int mapX, mapY, mapW, mapH;
    /* THE PLAYABLE RECTANGLE, WHICH IS NOT THE ONE ABOVE. The brain widens the rectangle
       it reports by a cell on each side and keeps the scenario's own in OriginalMapCell*
       (dllinterface.cpp, GAME_STATE_STATIC_MAP), so the placement grid carries a ring of
       cells no building may cover. Zero width means unknown, and then the overlay
       refuses nothing extra. See sb_on_play_map. */
    int playX, playY, playW, playH;
    /* A placement this file refuses before sending it is said the way the engine says a
       refused placement: VOX_DEPLOY, "cannot deploy here" (house.cpp Place_Object). NULL
       says nothing. */
    void (*SayCannotPlace)(void);
    /* radar.cpp:348 picks the bezel by house: the Brotherhood gets RADARNOD. */
    int nod;
};

enum SbScriptResult { SB_SCRIPT_CONTINUE = 0, SB_SCRIPT_SHOT = 1, SB_SCRIPT_DONE = 2 };

/* ==================================================================================== *
 *  Cameo + font pack (see bake_cameos.py)
 * ==================================================================================== */

struct SbTex {
    char name[9];
    int w, h, uw, uh;
    GLuint gl;
};

extern std::vector<SbTex> g_sbCameo;
extern SbTex g_sbFont;
extern int g_sbFontCellW, g_sbFontCellH, g_sbFontCols, g_sbFontFirst;
extern bool g_sbHaveFont;

GLuint sb_upload(int w, int h, const unsigned char* rgba);

bool sb_load_cameos(const char* path);

static const SbTex* sb_cameo(const char* name)
{
    for (size_t i = 0; i < g_sbCameo.size(); i++)
        if (!strcasecmp(g_sbCameo[i].name, name))
            return &g_sbCameo[i];
    return NULL;
}

/* ==================================================================================== *
 *  Primitive 2D drawing. Pixel space, y down; the host has already set up the ortho.
 * ==================================================================================== */

static void sb_quad(float x0, float y0, float x1, float y1)
{
    glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
}

static void sb_rect(float x0, float y0, float x1, float y1,
                    float r, float g, float b, float a)
{
    glDisable(GL_TEXTURE_2D);
    glColor4f(r, g, b, a);
    glBegin(GL_QUADS); sb_quad(x0, y0, x1, y1); glEnd();
}

void sb_frame(float x0, float y0, float x1, float y1,
                     float r, float g, float b, float a);

float sb_text(float x, float y, const char* s, float scale,
                     float r, float g, float b);

static float sb_text_w(const char* s, float scale)
{
    if (scale < 1.0f) scale = 1.0f;
    scale = floorf(scale + 0.5f);
    return (float)strlen(s) * (float)g_sbFontCellW * scale;
}

/* ==================================================================================== *
 *  State mirrored from the brain
 * ==================================================================================== */

struct SbEntry {
    char name[16];
    int btype, bid;
    int type;              /* DllObjectTypeEnum */
    int cost, buildTime, power;
    float progress;
    bool completed, constructing, onHold, busy;
    int column;
    std::vector<short> occupy;
};

struct SbState {
    bool valid;
    int credits, creditsCounter, tiberium, maxTiberium;
    int powerProduced, powerDrained;
    /* CNCSidebarStruct::MissionTimer: Red Alert's Scen.MissionTimer in whole seconds,
       or -1 while it is not running. Tiberian Dawn has no mission timer and always
       reports -1. */
    int missionTimer;
    bool repairEnabled, sellEnabled, radarActive;
    std::vector<SbEntry> entry;
    std::vector<std::string> potential;
};

extern SbHooks g_sb;
extern SbState g_sbState;
extern bool g_sbOn;
extern bool g_sbReady;

/* placement mirror */
extern bool g_sbPlacing;
extern int g_sbPlaceIdx;                 /* which entry is pending */
/* THE PENDING BUILDING'S OWN IDENTITY, not its position in the strip.
   An index alone is not enough. If the Construction Yard dies or is sold while a
   finished building is waiting to be placed, GAME_STATE_PLACEMENT keeps answering, so
   g_sbPlacing stays true, while GAME_STATE_SIDEBAR drops to zero entries -- and the
   index then points past the end of a cleared vector. That cost the player the whole
   mission: sb_cancel_placement routed through sb_request, which bails on an
   out-of-range index, so the engine was never told to cancel, the next poll re-asserted
   placement mode, and because the SDL handler short-circuits the left button into
   sb_place_at while placing, the left mouse button stopped selecting anything at all
   for the rest of the mission with no way back. The two footprint dereferences were
   also reading a std::vector whose destructor had already run.
   Keeping (btype, bid) lets the cancel still reach the engine when the strip is empty,
   and lets the index be re-resolved every poll instead of trusted. */
extern int g_sbPlaceBType, g_sbPlaceBId;
extern std::vector<unsigned char> g_sbPlaceProx, g_sbPlaceClear;
extern int g_sbHoverX, g_sbHoverY;
/* THE LAST PLACEMENT SENT, the origin cell of the last SIDEBAR_REQUEST_PLACE this side
   made, or -1. The host reads it to know which new wall piece the player put down, so a
   wall line can rise outward from it; it clears it once used. */
extern int g_sbLastPlaceX, g_sbLastPlaceY;

/* ---- the DOS sidebar ---------------------------------------------------------------
   One 8-bit 320x200 screen, drawn by dosbar.c, converted once, uploaded once per frame
   into one power-of-two texture and drawn as two quads: the sidebar column and the
   credits plate that in DOS sits immediately to its left on the tab bar. Everything the
   Voodoo2 has to do is a texture upload and four vertices. */
/* ---- the 640x480 HUD ---------------------------------------------------------------
   Same idea as the block below it, one step further along: hud640.c composes straight
   into RGBA, so there is no palette conversion between rasterise and upload. */
extern H6_Pack*   g_h6Pack;
extern bool       g_hudNew;          /* see sb_set_hud_new */
extern bool       g_sbRa;            /* original Red Alert sidebar pack */

/* IS THERE A DATABASE PLATE. Defined in codex_mod.h, which is included thousands of
   lines below this because it draws through the renderer's own camera helpers. It is
   declared up HERE, above sb_chrome_hit, because the hit test is the first thing that
   asks -- and the hit test and the draw asking the same function is what stops a plate
   being clickable on a screen that is not drawing it. */
static bool codex_available(void);

/* IS THE DATABASE PAGE HOLDING THE SCREEN. Declared beside codex_available and for the
   same reason: update_cursor, thousands of lines below this and thousands above
   codex_mod.h, has to know, or the pointer is drawn into the world underneath the page. */
static bool codex_holds_the_world(void);
/* -1 = nobody has asked, so the OPENCNC3D_HUD environment variable still decides. 0/1 = the
   Visuals dialog or the Enhanced path has an opinion and it wins. */
extern int        g_hudNewWish;
/* Each module's validated HUD pack is independent. RA never needs TD chrome
   merely to enter the shared layout, radar and input controllers. */
static bool sb_hud_active(void)
{
    return g_hudNewWish == 1 &&
           (g_sbRa ? (g_raHudPack && g_fx.enabled) : g_h6Pack != NULL);
}
/* OPENCNC3D_HUD IS A STARTING VALUE, NOT A VETO, and this was got wrong once in the obvious
   direction. When G53 went red on the day the New HUD dial landed, the env var was made a
   HARD override so the gate could pin the HUD it wanted. That broke the feature outright
   for the person who asked for it: `tools/launchers/OpenCNC3D.app/.../opencnc3d-launch:39` and
   `PLAY-HUD-MENU.command` both set OPENCNC3D_HUD=new, so on any launcher started that way the new
   checkbox did nothing at all in either direction.

   THE PLAYER'S DIAL ALWAYS WINS. A launcher's environment says what to start with; a
   checkbox the player just clicked says what they want now. G53's real problem was
   different and is fixed where it belongs: that gate runs with the post chain OFF, so the
   pause dialog reads the state as CLASSIC -- correctly, and Classic correctly means the
   DOS bar -- and applying it switched the HUD out from under the gate mid-run. The gate
   now asks for the chain, so the dialog sees ENHANCED and the HUD it set up survives. */
static void sb_set_ui_scale(int div)
{
    if (div < 1) div = 1;
    if (div > 2) div = 2;
    g_sbUiDiv = div;
    hud_gen_bump();
}

static void sb_set_hud_new(int on)
{
    g_hudNewWish = on ? 1 : 0;
    g_hudNew = sb_hud_active();
    hud_gen_bump();
}

/* WHICH SIDEBAR IS ACTUALLY ON SCREEN, as opposed to which one was asked for. The two can
   disagree when hud640.pack is missing, and the whole point of reporting both is that a
   gate asserting only the checkbox would have passed through the week the dial was inert. */
static int sb_hud_is_new(void) { return sb_hud_active() ? 1 : 0; }
/* Sized for the TALLEST bar, not the authored one: the number of build rows follows the
   screen height now (hud640.h, "MORE ROWS ON A TALLER SCREEN"). g_h6Rows is what it came
   out at this frame and every reader below asks it rather than assuming H6_ROWS. */
extern unsigned char g_h6Bar[H6_BAR_W * H6_MAX_BAR_H * 4];
extern int g_h6Rows;
/* One cameo per visible slot, converted from the pack's 8-bit art. Sized to the CAMEO
   box (64x48), NOT the well (61x45): the cameo deliberately overhangs the opening, see
   hud640_layout.h. Leaving this at the well size overruns each slot into the next by
   1308 bytes and the last one past the end of the array. */
extern unsigned char g_h6Cameo[H6_COLUMNS * H6_MAX_ROWS][H6_CAMEO_W * H6_CAMEO_H * 4];
extern unsigned char g_h6Radar[160 * 160 * 4];

/* THE TRUE-COLOUR CAMEOS. 64x48 RGBA, one per buildable, baked by
   tools/sidebar_redesign/cameos_tdr.py from the 128x96 source art in art/cameos-tdr.

   They exist because the 640 HUD's cameo buffer above is RGBA but the path that FILLS it
   was not: the cell is composed in 8-bit index space and only expanded through the DOS
   palette at the last step, which costs full-colour art a visible per-pixel RGB error.
   The reason that path is 8-bit is the build clock, which is a lookup through the
   pack's own translucency table rather than paint -- so going true-colour means doing
   in RGB what that table does in indices. See h6_clock_fade below; it is decoded, not guessed.

   ONE BACKDROP FOR EVERY THEATER, and none of this can say otherwise. The art stands almost
   every subject on sandy desert ground, so on a temperate map the build column reads as the
   wrong theater. The container has no theater field, the load below runs once on a fixed
   path, and it runs from sb_init before a scenario is booted, so the theater is not known
   yet at that point. Making the cameos follow the theater therefore takes a format change,
   a re-bake and a different load point; the art is the part that does not exist. */
typedef struct { char key[9]; unsigned char* rgba; } H6_TdrCam;
extern H6_TdrCam* g_tdrCam;
extern int        g_tdrCamN;   /* -1 = not tried yet, 0 = none */

void h6_tdr_load(const char* path);

/* THIS SET IS NOT THE CARTRIDGE'S, and that has to be said at the point of substitution.
   art/cameos-tdr is 54 generated 128x96 PNGs, 49 of them made from the
   1995 manual renders (tools/sidebar_redesign/cameos_tdr.py), and the measured drift is recorded
   from the source art. It is used for these four tiles because the alternative is a
   captioned rectangle, not because it is faithful. On the WALL page that puts two soft
   renders beside SBAG, CYCL and BRIK, which are flat 32x25 console pixel art of the same
   subject; that is the sharpest adjacency in the palette and it is a look call, not a
   correctness one.

   THE CACHED TEXTURES OUTLIVE sb_free ON PURPOSE, like the tdr pack itself. There is one
   GL context for the process (app/opencnc3d.cpp creates it once and the editor's
   shutdown/boot round trip reuses it), the ceiling is four 64x64 RGBA textures at 64 KB
   built once, and rebuilding them on every boot would cost more than it saves. Note that
   sb_free's opening line already overstates itself for g_tipTex, g_qdTex, g_ptTex and
   h6_upload; this is a fifth deliberate exception, recorded rather than hidden. */
static const unsigned char* h6_tdr_find(const char* key)
{
    int i;
    for (i = 0; i < g_tdrCamN; i++)
        if (!strcmp(g_tdrCam[i].key, key)) return g_tdrCam[i].rgba;
    return NULL;
}

const SbTex* sb_cameo_true(const char* name);

/* THE BUILD CLOCK, IN RGB. The DOS engine fades the cell under the clock wedge with
   `TLucentType ClockCols = {GREEN, LTGREY, 180, 0}` -- 180/256 of the way from the pixel
   toward LTGREY -- and bakes that into a 256-entry table because it has to answer in
   palette indices. Both numbers were recovered from the table's own bytes rather than
   taken on trust: fitting `dst*(1-a) + C*a` across all 256 entries returns a = 0.715
   against the engine's literal 180/256 = 0.703, and C = (172,171,167) against palette
   index 14, LTGREY, which is (168,168,168). 192 of the 256 entries are reproduced exactly
   by snapping that ideal blend back to the palette; the other 64 are the DOS table
   builder's own rounding in index space.

   In RGB there is nothing to snap, so this is not an approximation OF the table -- it is
   the operation the table itself approximates. */
static void h6_clock_fade(unsigned char* px)
{
    enum { LTGREY_R = 168, LTGREY_G = 168, LTGREY_B = 168, FADE = 180 };
    px[0] = (unsigned char)((px[0] * (256 - FADE) + LTGREY_R * FADE) >> 8);
    px[1] = (unsigned char)((px[1] * (256 - FADE) + LTGREY_G * FADE) >> 8);
    px[2] = (unsigned char)((px[2] * (256 - FADE) + LTGREY_B * FADE) >> 8);
}
/* The new HUD magnifies in HALF steps, not whole ones. 480 native rows into a 720-row
   window is exactly 1.5, which fills the height and puts the bar at 240 wide, the same
   footprint the DOS bar gets at 3x. A half step is still a regular 2-1-2-1 pixel
   pattern under NEAREST, not a resample. */
extern float g_h6Scale;
extern unsigned char g_h6Tab[H6_BAR_W * H6_TAB_H * 4];
extern GLuint     g_h6TexBar, g_h6TexCred, g_h6TexOpt, g_h6TexSide;
extern GLuint     g_h6TexDb;   /* the DATABASE plate */
extern GLuint     g_gunClockTex, g_gunRewardTex;
#define H6_POT_W 512 /* RA selection card is272px; UVs/uploads share this allocation. */
/* 1024, not 512: a twelve-row bar is 816 tall. The power-of-two upload is one texture
   for every bar height, so the atlas is sized once for the maximum and the quad's v
   range does the rest. */
#define H6_POT_H 1024

extern DB_Pack*   g_dbPack;
extern DB_Pack*   g_ra95Pack;
extern DB_Pack*   g_h6CamPack;      /* C&C95 cameos at 61x45, optional */
extern DB_State   g_dbState;
extern DB_Surface g_dbSurf;
extern unsigned char g_dbScreen[DB_SCREEN_W * DB_SCREEN_H];

/* The strip of the DOS screen we actually put on the GPU: x 160..319, which is the
   credits plate plus the whole sidebar column. */
#define SB_TEX_X   DB_CREDIT_TAB_X
#define SB_TEX_W   (DB_SCREEN_W - SB_TEX_X)     /* 160 */
#define SB_TEX_H   DB_SCREEN_H                  /* 200 */
#define SB_TEX_POT 256                          /* GL 1.1 and Glide both want POT */
extern unsigned char g_dbCrop[SB_TEX_W * SB_TEX_H];
extern unsigned char g_dbRGBA[SB_TEX_W * SB_TEX_H * 4];
extern GLuint g_dbTex;
/* The RA Win95 sidebar is split into 160x200 halves, plus its 160x14 credits
   tab and, while a mission timer runs, the 160x14 timer tab left of it. Each GL
   texture stays within the original 256x256 hardware limit. */
#define RA95_MAX_H (400 + 48 * DB_RA95_MAX_EXTRA_ROWS)
#define RA95_CHUNKS ((RA95_MAX_H + 199) / 200)
extern unsigned char g_ra95Screen[640 * RA95_MAX_H];
extern unsigned char g_ra95Crop[160 * 200];
extern unsigned char g_ra95RGBA[160 * 200 * 4];
extern GLuint g_ra95Tex[RA95_CHUNKS + 2];
extern int g_ra95ExtraRows;
extern int g_ra95Pad;
extern int g_ra95Height;
extern int g_ra95ViewW;
extern int g_ra95ViewH;
extern int g_ra95WorldScale;
extern float g_ra95UiScale;

/* Layout, recomputed every frame. The DOS sidebar is a fixed 80x200 pixel column, so the
   only free parameter is a WHOLE-number magnification; anything else would resample
   1995 pixel art. g_dbY0 is where DOS row 0 lands. */
extern int   g_dbScale;
/* CLASSIC'S MAP: screen pixels to a 1995 pixel, and how many of those the window shows.
   In the 1995 view that is the sidebar's own zoom over 240x200; in the larger one the zoom
   is N64's at the middle of the screen and the map fills the window (sb_layout). */
extern int   g_tdWorldScale, g_tdViewW, g_tdViewH;
extern float g_dbX0, g_dbY0, g_dbW, g_dbH;
enum SbHit {
    SBH_NONE = 0, SBH_ITEM, SBH_UP, SBH_DOWN,
    SBH_REPAIR, SBH_SELL, SBH_MAP, SBH_RADAR,
    /* THE THREE SCREEN-EDGE PLATES, added at the END so every existing index and every
       baked frame strip keeps its number. They are not part of the bar: OPTIONS is pinned
       to the LEFT edge of the window and the other two to the right, which is exactly why
       sb_over_panel could not see them and why the project owner's pointer went behind OPTIONS. */
    SBH_OPTIONS, SBH_SIDEBAR, SBH_CREDITS,
    /* The DATABASE plate, in the slot immediately right of OPTIONS. It exists only in
       Enhanced with the Enhanced HUD; codex_available() below is what decides, and the
       hit test asks it rather than assuming. */
    SBH_DATABASE, SBH_POWER, SBH_CATEGORY, SBH_LOCKED,
    /* the power meter: nothing to press, it has the numbers in its tooltip */
    SBH_METER
};

/* THE DRAWER. The bar slides out to the right and back, in BAR-LOCAL INTEGER pixels so
   the screen offset stays a whole number: a fractional one would resample 1995 pixel art
   under GL_NEAREST for the whole travel. Driven off the DRAWN FRAME, never a wall clock --
   this renderer already had to rip SDL_GetTicks out of the order markers for exactly that
   reason, and a wall-clock slide would make every --shot gate non-reproducible. */
#define H6_SLIDE_STEP 10          /* bar px per drawn frame; 160/10 = 16 frames */
extern int g_h6SlideX;        /* 0 = shown, H6_BAR_W = fully hidden */
extern int g_h6SlideTarget;

/* The framebuffer the layout above was computed for. The window-pinned plates are tested
   in SCREEN space and some callers reach that test without an fbw of their own. */
extern int g_dbFbw, g_dbFbh;

/* TopIndex per column, exactly StripClass::TopIndex. */
extern int g_sbTop[DB_COLUMNS];
/* The Repair and Sell toggles. TextButtonClass IsToggleType: the caption goes RED while
   the mode is on (textbtn.cpp:336 via the ButtonColorsClassic table). */
extern bool g_sbRepairOn, g_sbSellOn, g_sbPowerOn;
/* The MAP button. In DOS this is the radar Zoom toggle; here it turns the radar plot on
   and off, which is also what the M key does.
   The ENGINE decides whether there is a radar at all: RadarMapActive is
   PlayerPtr->Radar == RADAR_ON (dllinterface.cpp:4025), so in 1995 the hole stays black
   until a Comm Center is standing, and neither shipped mission 1 has one. That is
   faithful and it is also useless for a renderer whose whole job is looking at the map,
   so the OVERRIDE IS THE DEFAULT here and --dosradar restores the 1995 rule. This is the
   one place the sidebar deliberately shows more than the DOS build would. */
extern bool g_sbRadarShown;
/* FALSE by default since v0.6.0. It used to default to TRUE, which made
   sb_radar_shown() ignore RadarMapActive entirely, so the minimap was on from the first
   frame of every mission whether or not the player had built a Communications Center.
   Players reported exactly that. The faithful behaviour is now the default and forcing
   is opt-in through --forceradar, which is the way round it should always have been: a
   diagnostic override that ships enabled is not an override, it is the behaviour. */
extern bool g_sbRadarForce;
/* THE MAP BUTTON'S THIRD STATE. It exists only when SbHooks::Roster does, which is only
   in a skirmish; see that hook for the 1995 cycle this reproduces. */
extern bool g_sbRoster;
extern SbRosterRow g_sbRosterRow[SB_ROSTER_MAX];
extern int  g_sbRosterN;

/* THIS PLAYER IS OUT OF THE MATCH AND IS WATCHING. A commander who has surrendered or
   been defeated keeps the screen -- that is the point of staying to watch -- but owns
   nothing to build with, repair or sell, so every control that spends money or touches a
   building is not merely refused, it is ABSENT. A dead cameo you can still press is worse
   than no cameo: it looks like the match is still yours.

   One flag, read in two places: sb_poll drops the build list and the two building buttons
   on the way in, so nothing is drawn and nothing is hittable, and sb_click refuses the
   same three by name in case a rectangle outlives its contents. */
extern int g_sbSpectator;

static void sb_set_spectator(int on)
{
    g_sbSpectator = on ? 1 : 0;
}

extern std::vector<unsigned char> g_sbBuf;

/* A FORCED POWER READING, for a gate script and nothing else (the `powerforce` verb).
   No shipped scenario starts with drain above twice production, so the one state where
   the watt rule and the bar-pixel rule choose different colours cannot be played to on
   cue. When set, these two numbers replace the brain's PowerProduced and PowerDrained at
   the one place the sidebar receives them, so everything downstream -- the Power_Height
   conversion, both colour decisions and both rasterisers -- runs exactly as it would on
   a real base in that state. */
extern bool g_sbPowerForce;
extern int  g_sbPowerForceP, g_sbPowerForceD;

/* THE POWER COLOUR EACH SIDEBAR PUT ON SCREEN, read back out of the pixels it rasterised
   on its last frame rather than recomputed from the numbers it was handed, so a sidebar
   that decides its colour on the wrong rule, or ignores the decision, reports what it
   drew. 0 green, 1 yellow, 2 red; -1 a frame was drawn with no known power colour in the
   sampled pixels; -2 that sidebar has not drawn since start-up or since the last
   `powerforce`. The `powerdrawn` verb prints them. */
extern int g_sbDrawnDosPower, g_sbDrawnDosIndex;
extern int g_sbDrawnHudPower;
extern int g_sbDrawnHudCount[3];

/* THE MISSION TIMER THE LAST FRAME PUT ON SCREEN, for the `timerdump` verb: the seconds
   and the text drawn, and whether the plate was the lit one; -1 when the last panel drawn
   showed no timer, -2 before any panel has been drawn. */
extern int  g_sbDrawnTimer, g_sbDrawnTimerLight;
extern char g_sbDrawnTimerText[24];
/* The engine time the countdown last passed a spoken reminder, and the reading before
   this one, so the crossing can be seen. Mission latches: sb_free resets both. */
extern float g_sbTimerFlashAt;
extern int   g_sbTimerLast;

bool sb_mission_timer(char* text, size_t n, bool* light);

void sb_super_settle(void);   /* the armed special, read against this poll */

void sb_poll(void);

static int sb_find(const char* name)
{
    for (size_t i = 0; i < g_sbState.entry.size(); i++)
        if (!strcasecmp(g_sbState.entry[i].name, name))
            return (int)i;
    return -1;
}

/* ---- requests ---------------------------------------------------------------------- */

const char* sb_art_name(const char* n);

/* ---- SUPERWEAPON TARGETING ---------------------------------------------------------
 *  A special is not built and placed, it is FIRED at a cell, so it needs a mode of its
 *  own rather than the building-placement one. Clicking a ready special arms it; the
 *  next click on the map fires it; right click, ESC or clicking it again disarms.
 *
 *  This mirrors what the Remaster front end does with
 *  CALLBACK_EVENT_SPECIAL_WEAPON_TARGETTING: the DLL deliberately does NOT hold the
 *  targeting state, because it is the front end's job, which is why all four targeting
 *  sites in dllinterface.cpp are commented out. We are supplying the half that was
 *  always meant to live out here. */
/*  THE ARMED SPECIAL IS LATCHED BY IDENTITY, NOT BY POSITION IN THE STRIP.
 *  The engine holds targeting as a SpecialWeaponType in Map.IsTargettingMode
 *  (sidebar.cpp:2305), and that shape matters out here as well: g_sbState.entry is
 *  cleared and rebuilt from the DLL on every sb_poll(), so an index into it designates
 *  a DIFFERENT entry the moment the buildable list changes between clicking the cameo
 *  and clicking the map, and designates nothing at all if one GetState call fails. Both
 *  cases read to the player as the reported symptom: no targeting cursor, and a click
 *  that launches nothing while the log still claims a launch. The buildable type and id
 *  below are the engine's own identifiers for the special and survive any rebuild. */
extern bool g_sbSuperOn;
/* The last special the player fired, and a count of them (a structure's model plays its own
   part of it: the Iron Curtain's sphere, ebld_mod.h RA_DRIVE) */
extern char g_sbSuperFiredName[16];
extern int  g_sbSuperFiredSerial;
extern char g_sbSuperName[16];
extern int  g_sbSuperBType, g_sbSuperBId;
/* Red Alert's Chronosphere and Iron Curtain can miss and stay armed after a click; see
   sb_super_engine_arm below for the whole of it. */
extern bool g_sbSuperPending;   /* a held shot went out; its verdict is not in yet */

static bool sb_super_can_miss(void)
{
    /* SPC_CHRONOSPHERE 2 and SPC_IRON_CURTAIN 6 (redalert/defines.h) */
    return g_sbRa && (g_sbSuperBId == 2 || g_sbSuperBId == 6);
}

static bool sb_super_armed(void) { return g_sbSuperOn; }

/* SPC_ION_CANNON 1, SPC_NUCLEAR_BOMB 2, SPC_AIR_STRIKE 3 (defines.h:311-314). Returned
   raw so the renderer can pick the cursor without this file knowing about cursors.h. */
static int sb_super_id(void) { return g_sbSuperOn ? g_sbSuperBId : 0; }

/* True when this strip entry is the one currently armed. */
static bool sb_super_is(const SbEntry& e)
{
    return g_sbSuperOn && !strcmp(g_sbSuperName, e.name);
}

static void sb_super_disarm(const char* why)
{
    if (!g_sbSuperOn) return;
    g_sbSuperOn = false;
    g_sbSuperPending = false;
    printf("SUPER|disarm|%s|%s\n", g_sbSuperName, why ? why : "");
    fflush(stdout);
}

void sb_super_arm(const SbEntry& e);

bool sb_super_fire(int px, int py);

void sb_super_engine_arm(const char* name, int btype, int bid);

void sb_request(SidebarRequestEnum r, int idx, short cx, short cy);

/* THE LAST THING THE SIDEBAR WAS ASKED TO BUILD, remembered here and nowhere else
   because this is the single funnel every start goes through: the cameo click, the
   script's build verb and the queue pump all end at sb_start. A hotkey that repeats the
   last build therefore cannot drift from what the player actually pressed.

   A NAME AND NOT AN INDEX, for the reason the build queue already gives: the strip is
   rebuilt from scratch on every poll and entries move and vanish, so a stored index would
   point at whatever slid into that slot. */
extern char g_sbLastBuilt[16];

static void sb_start(int idx)
{
    if (idx >= 0 && idx < (int)g_sbState.entry.size())
        snprintf(g_sbLastBuilt, sizeof(g_sbLastBuilt), "%s", g_sbState.entry[idx].name);
    sb_request(SIDEBAR_REQUEST_START_CONSTRUCTION, idx, 0, 0);
}

/* INSUFFICIENT FUNDS, SAID AT THE CLICK. Tiberian Dawn only, and a deliberate addition.
 *
 *  Tiberian Dawn never refuses a build for money. Production is paid in instalments
 *  (factory.cpp: each step costs Cost_Per_Tick, and a step the house cannot pay is simply
 *  taken back), so a click with an empty wallet starts a build that never moves, and the
 *  only thing the game says about money is a nag on a two minute timer (house.cpp, the
 *  SpeakMoneyDelay block). Low power has its own nag armed one tick into the mission, so
 *  a player who clicks with no money hears "Low power" first and "Insufficient funds"
 *  minutes later, which reads as EVA answering the wrong question. Red Alert's money nag
 *  is armed at mission start and already speaks first there, so this is not done in Red
 *  Alert and its speech is left exactly as it was.
 *
 *  SHORT MEANS SHORT BY THE ENGINE'S OWN MEASURE. The engine's nag speaks when
 *  Available_Money(), credits plus the Tiberium in the silos, is under 100. The click cue
 *  uses the same threshold, and also asks that the money be under what is still owed on
 *  the item, so a cheap item the house can pay for in full is never answered with
 *  "Insufficient funds". Starting with less than the full price but 100 or more is
 *  normal play under instalments and says nothing.
 *
 *  ONLY A CLICK THE ENGINE WILL ACT ON. A start or a resume of this item; not a special,
 *  not an item already finished, and not an item whose factory is busy with something
 *  else, since that click is refused for a reason that has nothing to do with money.
 *  Called BEFORE the request leaves, so it reads the state the player clicked on. Speech
 *  only: nothing here touches the engine, so a lockstep match cannot drift on it. */
#define SB_FUNDS_LOW 100     /* house.cpp: Available_Money() < 100 is the engine's own test */
bool sb_funds_short(const SbEntry& e, long long* money_out, int* owed_out);

void sb_start_by_player(int idx);

/* ================================================================================
 *  BUILD QUEUEING, Red Alert 2 style: click a cameo again and another one is queued.
 *
 *  OURS IN FULL. Tiberian Dawn has no queue and cannot be given one cheaply: a house
 *  holds AT MOST ONE FactoryClass per RTTI category (house.h:359-363, one int each), and
 *  HouseClass::Begin_Production refuses outright when that slot is occupied
 *  (house.cpp:2353-2359). sidebar.h:322-324 says it in prose -- the design "precludes
 *  simultaneous construction of the same object type". A brain queue would be new mutable
 *  state pumped inside the DLL tick, and to be worth having it would have to survive a
 *  save, which means touching saveload.cpp. That is the expensive part and it buys one
 *  engine tick.
 *
 *  EA RESERVED THE VERBS AND IMPLEMENTED NONE OF THEM. dllinterface.h:375-378 declares
 *  SIDEBAR_REQUEST_ENABLE_QUEUE, DISABLE_QUEUE, START_CONSTRUCTION_MULTI and
 *  CANCEL_CONSTRUCTION_MULTI; the handler drops three on `default:` and makes the fourth a
 *  bare fallthrough into plain START_CONSTRUCTION (dllinterface.cpp:3909-3912), and the
 *  export has no repeat-count parameter at all. The Remaster's queue lived in its closed
 *  C# UI, not in this brain. So do NOT send START_CONSTRUCTION_MULTI: it is
 *  indistinguishable from START_CONSTRUCTION and buys nothing.
 *
 *  KEYED ON (btype, bid), NEVER ON THE STRIP INDEX. The strip is rebuilt from scratch on
 *  every poll and entries move and vanish -- sidebar.cpp:1035-1055 memmoves an entry out
 *  the moment Who_Can_Build_Me fails, which is what happens when your last barracks dies.
 *  An index-keyed queue would then be pointing at whatever slid into that slot.
 *
 *  THE SECOND CLICK IS FREE TO REPURPOSE. Clicking a cameo that is already building did
 *  nothing in the 1995 game: no request, no charge, no diagnostic line.
 *
 *  A MIXED QUEUE, IN CLICK ORDER. The 1995 sidebar refused any click on another cameo of
 *  a category whose factory was busy (sidebar.cpp, Speak(VOX_NO_FACTORY) and nothing
 *  else), and the brain still refuses such a start (dllinterface.cpp, fnumber == -1 with
 *  the category's factory taken). That click is just as free to repurpose as the second
 *  one, so it is queued too: Medium Tank, Jeep, Medium Tank clicked in that order come
 *  out in that order. The queue is therefore ONE FIFO PER PRODUCTION CATEGORY (structures,
 *  infantry, vehicles, aircraft and, in Red Alert, ships: eh_category's numbering), each
 *  item one element, and a cameo's badge counts that cameo's elements in its FIFO. The
 *  cap is per unit type, SB_QUEUE_MAX, because that is what one digit on a cameo can say;
 *  there is no cap on a category as a whole beyond the per-type one.
 *
 *  ONLY ENGINE EVENTS LEAVE THIS FILE. Each queued item is started by an ordinary
 *  START_CONSTRUCTION when its turn comes, exactly as a click would, so a match sees
 *  nothing but starts and every peer agrees by construction. The queue itself is eyes
 *  state and is not saved with a game.
 * ============================================================================== */
#define SB_QCATS 5
/* One waiting item. `run` names the unbroken run of one unit type it belongs to (ten
   Minigunners clicked in a row are one run), so the Enhanced strip can give each run its
   own card and keep that card while the run counts down, whichever item of it is in the
   factory. */
struct SbQItem { std::pair<int,int> key; int run; };
extern std::deque<SbQItem> g_sbQ[SB_QCATS];
/* The run of the item in each category's factory, as far as the queue knows it. */
struct SbActiveRun { std::pair<int,int> key; int run; };
extern SbActiveRun g_sbActiveRun[SB_QCATS];
extern int g_sbRunSerial;
extern bool g_sbQueueOn;            /* --noqueue is the A/B */
#define SB_QUEUE_MAX 9                     /* per unit type: one digit is what fits the cameo */

static int eh_category(const SbEntry& e);   /* the category numbering, defined with the HUD */
static int sb_qcat(const SbEntry& e)
{
    const int c = eh_category(e);
    return c < 0 || c >= SB_QCATS ? 0 : c;
}

static int sb_qcount(int cat, std::pair<int,int> key)
{
    int n = 0;
    for (size_t i = 0; i < g_sbQ[cat].size(); i++) if (g_sbQ[cat][i].key == key) n++;
    return n;
}

static bool sb_queue_empty(void)
{
    for (int c = 0; c < SB_QCATS; c++) if (!g_sbQ[c].empty()) return false;
    return true;
}

static int sb_queue_total(void)
{
    int n = 0;
    for (int c = 0; c < SB_QCATS; c++) n += (int)g_sbQ[c].size();
    return n;
}

static int sb_find_key(std::pair<int,int> key)
{
    for (size_t i = 0; i < g_sbState.entry.size(); i++)
        if (g_sbState.entry[i].btype == key.first && g_sbState.entry[i].bid == key.second)
            return (int)i;
    return -1;
}

/* THE PUMP. Push the next queued item the moment the factory frees itself.
 *
 *  WHEN. Measured on an E1 (107 ticks to build): the unit auto-exits and frees the slot by
 *  itself -- sidebar.cpp:1691-1721 issues a PLACE event for infantry, vehicles and
 *  aircraft, which reaches Place_Object -> Exit_Object -> Completed -> Abandon_Production
 *  and puts the slot back to -1. Exactly ONE tick reads ready=1 busy=1, then busy drops to
 *  0. Firing at ready=1 is impossible: the slot is still occupied and Begin_Production
 *  returns PROD_CANT. So the pump fires on the busy edge and costs one engine tick per
 *  queued item -- 0.9% of an E1's build, invisible in play, and written down rather than
 *  hidden.
 *
 *  WHY `busy` IS THE RIGHT SIGNAL AND NOT JUST A CONVENIENT ONE. It is per-CATEGORY and
 *  shared by every entry of that category (dllinterface.cpp:4144-4172), and it is already
 *  `(factory != -1) | (Avail() <= 0)`. So heap exhaustion is handled for free: when the
 *  unit heap fills, busy stays 1 and the pump simply does not fire. The brain is already
 *  telling us exactly when it will accept the next one.
 *
 *  ONE START PER ENGINE FRAME, MAXIMUM, across every category, and it gives up loudly
 *  rather than retrying: Begin_Production contains no affordability test at all
 *  (house.cpp:2311-2400) and every start calls On_Speech(VOX_BUILDING)
 *  (dllinterface.cpp:4858-4870), so a naive `while (count && !busy) start` would announce
 *  "Building" fifteen times a second.
 */
/* A START THE FACTORY HAS NOT YET TAKEN. In a single-player mission a start is an act:
 *  the factory reads busy on the very next frame. In a lockstep match it is an ORDER,
 *  stamped for a turn several frames ahead (the lookahead the host chose from the worst
 *  round trip, up to 800 ms), and for every one of those frames the factory still reads
 *  idle. The pump used to read that idle as "free" and fire again, once per frame, until
 *  the queue was empty: ten riflemen queued became ten orders posted in ten frames, of
 *  which the engine could take ONE, because Begin_Production refuses while the slot is
 *  occupied, and the other nine were gone with nothing said. Measured over loopback:
 *  five queued, five pumps in five consecutive frames, two delivered.
 *
 *  So a start is held open, one per category, until the factory is SEEN to take it, and
 *  only then is the item popped. TAKEN MEANS THAT ENTRY'S OWN STATE, constructing, on
 *  hold or completed, and never `busy`: busy is category-wide and would read another
 *  item's factory as this one's, which would pop the wrong item and lose one with nothing
 *  said. A category with a start open is occupied, so the pump does not fire into it and
 *  a click on any of its cameos is queued rather than sent alongside. The player's own
 *  direct starts are held open the same way, for the same reason: a second click inside
 *  the lookahead must queue, not race the first. A queued start nobody takes within
 *  SB_QUEUE_WAIT frames is called lost, said so by name, and fired again: it was never
 *  popped, so nothing the player queued is dropped on the floor. The wait is generous
 *  next to the longest lookahead and short next to the shortest build (a rifleman is 107
 *  ticks), so a taken start is always seen before it times out. */
struct SbOpenStart {
    bool on;
    bool queued;                  /* fired by the pump for the FIFO's front, not a click */
    std::pair<int,int> key;
    int tick;                     /* the pump tick it was sent on */
};
extern SbOpenStart g_sbOpen[SB_QCATS];
extern int g_sbPumpTick;                              /* one per pump call, one per engine frame */
#define SB_QUEUE_WAIT 60

static void sb_queue_clear(void)
{
    for (int c = 0; c < SB_QCATS; c++) {
        g_sbQ[c].clear(); g_sbOpen[c].on = false;
        g_sbActiveRun[c].key = std::make_pair(-1, -1); g_sbActiveRun[c].run = 0;
    }
}

/* Is this category's factory spoken for, as far as a click is concerned? */
static bool sb_cat_occupied(const SbEntry& e)
{
    const int c = sb_qcat(e);
    return e.busy || !g_sbQ[c].empty() || g_sbOpen[c].on;
}

void sb_queue_pump(void);

bool sb_queueable(const SbEntry& e);

static int sb_queued(const SbEntry& e)
{
    return sb_qcount(sb_qcat(e), std::make_pair(e.btype, e.bid));
}

int sb_active_index(int cat);

/* The run of the item in a category's factory. One started some other way (the script's
   build verb, a loaded game) gets a run of its own the first time it is asked about. */
static int sb_active_run(int cat, std::pair<int,int> key)
{
    if (g_sbActiveRun[cat].key != key || !g_sbActiveRun[cat].run) {
        g_sbActiveRun[cat].key = key;
        g_sbActiveRun[cat].run = ++g_sbRunSerial;
    }
    return g_sbActiveRun[cat].run;
}

int sb_queue_add(const SbEntry& e);

int sb_queue_sub(const SbEntry& e);

/* WHAT A LEFT CLICK ON A BUILDABLE DOES, decided once for the cameo click and the
   rebuild-last hotkey so the two cannot disagree:
     held or finished          -> START, as in 1995: the brain resumes a held factory
     building, or its category
     already spoken for        -> QUEUE (units only; see sb_cat_occupied)
     anything else idle        -> START
     a building under way      -> nothing, as in 1995
   The order matters. A held unit must resume rather than queue another, and a click on a
   different cameo of a busy category must queue rather than be refused. */
enum SbClickBuild { SBCB_NONE, SBCB_START, SBCB_QUEUED };
SbClickBuild sb_click_build(int idx);
static void sb_hold(int idx)  { sb_request(SIDEBAR_REQUEST_HOLD_CONSTRUCTION, idx, 0, 0); }
static void sb_cancel(int idx){ sb_request(SIDEBAR_REQUEST_CANCEL_CONSTRUCTION, idx, 0, 0); }

/* True exactly when GAME_STATE_PLACEMENT is answering, which is the engine's own
   definition of "a building is pending placement". */
static bool sb_placing(void) { return g_sbPlacing; }

void sb_start_placement(int idx);

void sb_cancel_placement(void);

/* Absolute engine cell -> placement grid index, or -1 if off the grid. */
static int sb_grid_index(int cellx, int celly)
{
    int gx = cellx - g_sb.mapX, gy = celly - g_sb.mapY;
    if (gx < 0 || gy < 0 || gx >= g_sb.mapW || gy >= g_sb.mapH) return -1;
    return gy * g_sb.mapW + gx;
}

/* May a foundation cover this absolute cell? The engine's rule is MapClass::In_Radar,
   which BuildingTypeClass::Legal_Placement (bdata.cpp) applies to every cell of
   Occupy_List(true), the bib included, when the placement order runs.

   THE PLACEMENT GRID'S OWN FLAGS DO NOT CARRY THIS RULE. The grid is the playable
   rectangle plus a one cell ring, and a ring cell reports its terrain in GenerallyClear
   like any other. PassesProximityCheck tests In_Radar only on the footprint cells it
   visits before it finds one beside the base (DLLExportClass::Passes_Proximity_Check,
   dllinterface.cpp), and a bibbed building's list starts with the bib under its bottom
   row. So an origin on the grid's top row, or a building whose bib hangs below the
   map's last row, passes both flags and is refused when the order runs, and the building
   stays in its factory. Measured on SCM01EA with the base at 17,11: a Power Plant at
   15,10, grid row 0, read legal and never left limbo, in a skirmish and in a lockstep
   match alike. */
static bool sb_on_play_map(int cellx, int celly)
{
    if (g_sb.playW <= 0 || g_sb.playH <= 0) return true;
    return cellx >= g_sb.playX && cellx < g_sb.playX + g_sb.playW
        && celly >= g_sb.playY && celly < g_sb.playY + g_sb.playH;
}

bool sb_footprint_on_map(int cellx, int celly);

bool sb_legal_origin(int cellx, int celly);

const char* sb_place_blocker(int cellx, int celly);

bool sb_place_at(int cellx, int celly);

bool sb_first_legal(int* cx, int* cy);

/* ==================================================================================== *
 *  Layout and drawing
 * ==================================================================================== */

/* Kept as a no-op so the host's radar code compiles unchanged: the DOS sidebar owns its
   own radar hole and nothing needs to reserve space at the top any more. */
static void sb_reserve_top(float) { }

static bool sb_enabled(void) { return g_sbOn; }
static float sb_panel_w(void) { return g_dbW; }
static float sb_panel_x(int fbw) { return (float)fbw - g_dbW; }

/* THE SCALE.
   The sidebar column is 80x200 DOS pixels. It is magnified by a whole number only, so
   every 1995 pixel stays a hard square of S by S screen pixels under GL_NEAREST; a
   fractional scale would put seams and doubled rows through the cameos and the 6-point
   font. S is the largest whole number whose 200*S still fits the window height, and it
   is never allowed to eat more than a third of the window width.
   At 1280x720 that is S = 3: a 240x600 panel with 120 rows left over, which is
   LETTERBOXED (60 above, 60 below) in the DOS screen's own opaque black. The DOS layout
   is anchored at BOTH ends -- the tab plate at row 0, the scroll arrows at rows 188..199
   -- so stretching it or splitting it would put engine-authored pixels where the engine
   never put them. Bands top and bottom keep the whole 200-row column intact. */
static bool eh_enabled(void);
static int eh_travel(void);
struct GunHudLayout {
    int scale, score_w, score_h;
    int radar_x, radar_w, radar_h, map_x, map_y, map_w, map_h;
    bool compact;
};

GunHudLayout sb_gun_layout(int fbw, int fbh);

static int sb_td_classic_view_w()
{
    return g_sb.GunPlayers ? 320 : 240;
}

void sb_layout(int fbw, int fbh);

static int sb_scale(void) { return g_dbScale; }

extern bool g_dos2dRa;
static int classic_scale(void)  { return g_dos2dRa ? g_ra95WorldScale : g_tdWorldScale; }
static int classic_view_w(void) { return g_dos2dRa ? g_ra95ViewW : g_tdViewW; }
static int classic_view_h(void) { return g_dos2dRa ? g_ra95ViewH : g_tdViewH; }
/* The player's choice of the larger view. The shooting range is laid out for 320x200. */
static bool classic_large(void) { return g_fx.dos_classic && g_fx.classic_large && !g_sb.GunPlayers; }
int classic_fit_scale(int fbh);

/* WHERE THE TOP CHROME ENDS, in framebuffer rows. The OPTIONS plate is pinned to g_dbY0
   and is one tab tall, so this is the first row underneath it and the place anything
   claiming "top left, under OPTIONS" has to start. Reads the same two values
   sb_chrome_hit tests against, so the pane and the button's hit box cannot drift; and it
   recomputes rather than caching, because the UI scale is a live video setting. */
static float sb_chrome_bottom(void)
{
    if (g_sb.GunPlayers) {
        const GunHudLayout layout = sb_gun_layout(g_dbFbw, g_dbFbh);
        return (28 + layout.score_h) * layout.scale;
    }
    return (sb_hud_active()) ? g_dbY0 + (float)H6_TAB_H * g_h6Scale : 0.0f;
}

/* HOW BIG ONE DOS PIXEL IS ON SCREEN.

   Two overlays are rasterised in DOS pixels and then blown up as their OWN quad instead
   of being composed into the sidebar surface: the hover tooltip and the queue count.
   Neither of them inherits the panel's magnification for free, and both used to take the
   window height over the 200-row DOS screen, which is not either HUD's zoom.

   On the DOS bar that quotient is FRACTIONAL -- 3.6 at 720 rows against a bar drawn at 3
   -- so the 6-point font came out with the doubled rows and seams sb_layout refuses for
   the panel itself, and it also ignores sb_layout's width clamp, so a narrow window put
   the plate at several times the bar's own zoom.

   On the 640x480 HUD it is simply unrelated to what is beside it: at 1280x720 the HUD
   draws at 1x and the quotient is 3.6, so a 44x22 name-and-price plate landed at 158x79
   screen pixels next to a bar 160 wide and a cameo cell 61x45.

   THE DOS BAR is the easy half: the bar's own whole-number zoom, which is g_dbScale.

   THE 640x480 HUD IS A DOUBLED DOS SPACE, and that is measured rather than assumed. Its
   cameo well is 64x48 for a 32x24 DOS cameo and the fallback path below doubles the DOS
   art to fill it; its chrome is lettered with the game's own GRAD6FNT enlarged 1.75x to
   match the delivered nameplate (tools/sidebar_redesign/tabs.py). So one DOS pixel is two
   HUD pixels there, and a DOS-pixel plate belongs at twice the HUD's zoom. That also
   holds the plate at the share of the bar 1995 gave it: the 44-pixel "Med. Tank" plate is
   55% of the 80-wide DOS sidebar, and 88 of the 160-wide HUD bar is the same 55%. Scaling
   it by the HUD zoom alone would halve that and read as a second, smaller UI standing
   next to this one. */
#define SB_HUD640_DOS_ZOOM 2.0f
float sb_dos_px(void);

float sb_dos_px_half(void);

/* WHERE THE MAP STOPS. The window's right-hand column belongs to the sidebar, so the
   tactical view ends at the bar's left edge rather than at the window edge. Returns the
   window width when no bar is drawn, and follows the 640x480 bar's drawer out to the
   window edge when that bar is fully retracted, because g_dbX0 already carries the slide
   offset.

   It exists because the RIGHT-hand edge-scroll strip has to be measured against it. A
   strip measured against the window width lands entirely underneath the bar, where the
   panel hit test refuses the scroll, so right edge scrolling was unreachable at every
   window size and in both HUDs. Nothing else in the layout needs the distinction: the
   bar is only ever on the right, so the map's left, top and bottom edges are the
   window's own. */
static float sb_tactical_right(int fbw, int fbh)
{
    if (!g_sbOn) return (float)fbw;
    sb_layout(fbw, fbh);
    const float edge=g_dbX0-(!rah_enabled()&&eh_enabled()?12*g_h6Scale:0);
    return edge < (float)fbw ? edge : (float)fbw;
}

/* Screen pixel -> DOS pixel, and back. These two are the ONLY place the magnification
   is applied, so what is drawn and what is clicked cannot drift apart. */
static void sb_screen_to_dos(float col, float row, int* dx, int* dy)
{
    const float scale = sb_dos_px();
    *dx = DB_SIDE_X + (int)floorf((col - g_dbX0) / scale);
    *dy = (int)floorf((row - g_dbY0) / scale);
}

static void sb_dos_to_screen(int dx, int dy, float* col, float* row)
{
    const float scale = sb_dos_px();
    *col = g_dbX0 + (float)(dx - DB_SIDE_X) * scale;
    *row = g_dbY0 + (float)dy * scale;
}

/* Screen pixel -> the 640x480 HUD's own pixels. The counterpart of sb_screen_to_dos and,
   like it, the ONLY place the magnification is undone, so what is drawn and what is
   clicked cannot drift apart. Coordinates are SIDEBAR-LOCAL, which is the space
   hud640_layout.h is written in. */
static void sb_screen_to_h6(float col, float row, int* hx, int* hy)
{
    *hx = (int)floorf((col - g_dbX0) / g_h6Scale);
    *hy = (int)floorf((row - g_dbY0) / g_h6Scale);
}

SbHit sb_chrome_hit(float col, float row, int fbw, int fbh);

static bool gun_game_reward_over(float col, float row, int fbw, int fbh);

bool sb_over_panel(float col, float row, int fbw, int fbh);

static int sb_col_base(int column);
/* Enhanced tabs map display slots to unchanged engine identities. */
extern int g_ehCategory, g_ehTop[5];
struct EH_Display { int engine; const EH_Catalog *catalog; const char *name; };
extern std::vector<EH_Display> g_ehItems;
static bool rah_enabled(void) { return g_sbRa && sb_hud_active(); }
static bool eh_enabled(void) { return rah_enabled() || (!g_sbRa && sb_hud_active() && hud_enhanced_ok(g_h6Pack)); }
static int eh_travel(void) { return rah_enabled()?279:eh_enabled()?EH_TRAVEL:H6_BAR_W; }
static int eh_category(const SbEntry& e) {
    return g_sbRa&&e.type==VESSEL_TYPE?4:e.type==INFANTRY_TYPE?1:e.type==UNIT_TYPE?2:e.type==AIRCRAFT_TYPE?3:0;
}
static bool eh_potential(const char* name) {
    for (size_t i=0;i<g_sbState.potential.size();++i)
        if (!strcasecmp(name,g_sbState.potential[i].c_str())) return true;
    return false;
}
void eh_refresh(void);

static const EH_Display* eh_display(int c,int row) {
    eh_refresh();int i=2*(g_ehTop[g_ehCategory]+row)+c;
    return c>=0 && row>=0 && i>=0 && i<(int)g_ehItems.size()?&g_ehItems[i]:0;
}
static int sb_display_index(int c,int row) {
    if(eh_enabled()){const EH_Display *d=eh_display(c,row);return d?d->engine:-1;}
    return sb_col_base(c)+g_sbTop[c]+row;
}
/* ---- where things are, in DOS pixels ----------------------------------------------- *
 * sidebar.cpp:1260 Init_IO:  SelectButton[id][i].X = strip X, .Y = COLUMN_Y + 24*i,
 * 32 wide by 24 tall. The DRAWN cameo is one pixel right and one pixel up of that
 * (sidebar.cpp:1798 y--, :1794 x + LeftEdgeOffset); the button is what the engine
 * hit-tests, so the button is what we hit-test.
 * ------------------------------------------------------------------------------------ */

static int sb_strip_x(int column) { return column ? DB_COLUMN_TWO_X : DB_COLUMN_ONE_X; }

/* How many entries this column has, and where its first entry sits in g_sbState.entry.
   GAME_STATE_SIDEBAR stores the columns back to back, left column first. */
static int sb_col_base(int column)
{
    if (column == 0) return 0;
    int n = 0;
    for (size_t i = 0; i < g_sbState.entry.size(); i++)
        if (g_sbState.entry[i].column == 0) n++;
    return n;
}

static int sb_col_count(int column)
{
    int n = 0;
    for (size_t i = 0; i < g_sbState.entry.size(); i++)
        if (g_sbState.entry[i].column == column) n++;
    return n;
}

/* The DOS strip shows four rows, the 640x480 one shows five. Scroll clamping and the
   on-screen test both have to ask, or the last row of the new HUD scrolls off by one. */
static int sb_visible_rows(void)
{
    return (sb_hud_active()) ? g_h6Rows
         : (g_sbRa && g_fx.dos_classic && g_ra95Pack)
         ? DB_MAX_VISIBLE + g_ra95ExtraRows : DB_MAX_VISIBLE;
}

/* Partial RA Win95 rows are visible and clickable, while scroll clamping uses
   full rows so the last cameo can always be brought completely into view. */
static int sb_partial_row_pixels(void)
{
    return g_sbRa && g_fx.dos_classic && g_ra95Pack ? g_ra95Pad / 2 : 0;
}

void sb_clamp_top(void);

void sb_map_button_centre(float* col, float* row);

bool sb_item_rect(int idx, float* x0, float* y0, float* x1, float* y1);

/* ==================================================================================== *
 *  THE PLAYER LIST -- the Map button's third state
 *
 *  radar.cpp:1849-1958 RadarClass::Draw_Names, transcribed. Every number below was read
 *  off that function rather than chosen:
 *
 *    ground  CC_Draw_Shape(RadarAnim, RADAR_ACTIVATED_FRAME, ...) and then a Fill_Rect of
 *            the interior in BLACK, and BOTH ARE UNCONDITIONAL (:1871-1873). The list
 *            does not care whether this player has a radar: it takes the LIT bezel and a
 *            black hole either way and never prints over the house-logo plate. Out here
 *            that is one flag rather than two calls, because both HUDs already draw the
 *            bezel off DB_State::radar_active -- sb_fill_dos_state raises it whenever the
 *            list is up, db_draw_sidebar draws the ACTIVATED frame and fills black on it
 *            (dosbar.c:641-648), and hud640_draw_bar shows the radar box rather than the
 *            faction emblem on it (hud640.c:345-353)
 *    header  "Name:" (TXT_NAME_COLON, conquer.h:344) at the interior origin and "Kills:"
 *            (TXT_KILLS_COLON, conquer.h:658) RIGHT-ALIGNED two pixels in from the right
 *            edge, both LTGREY, both TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_NOSHADOW, which
 *            selects the GRAD6FNT face (:1877-1884)
 *    rule    one LTGREY line across the full interior width, 6*factor+1 below the header,
 *            and factor is 1 on the 320-wide screen this bar rasterises into (:1886-1888)
 *    rows    2*factor below the rule (:1890), 6*factor+1 apart (:1955)
 *    name    a seat with no name draws NOTHING, not even a kill count (:1940); a long one
 *            is cut to nine characters and a full stop (:1941-1944)
 *    colour  MPlayerTColors[RemapColor], or GREY when the house is defeated (:1901-1908)
 *    kills   "%2d", right-aligned on the same two-pixel inset (:1952-1953)
 *
 *  At the DOS hole's 72x69 that is a header, a rule and eight rows, the last starting at
 *  y=66 with the interior running to y=76, so the whole eight-house roster this build
 *  allows fits the 1995 box at 1995 spacing.
 *
 *  ONE DEPARTURE, and it is the text layer's, not this list's: TPF_USE_GRAD_PAL keeps the
 *  gradient font's ramp, and the DOS text this project rasterises only implements the
 *  flattened branch (db_font_palette_grad). Every other caption on this bar is flat for
 *  the same reason, so the roster matches the bar it sits in rather than standing out.
 * ==================================================================================== */

/* MPlayerTColors (globals.cpp:482-493) AS 1995 PRINTED THEM. They are GUI ramp names
   (wwstd.h:198-216 ColorType): CC_GDI_COLOR is YELLOW, CC_BLUE_GREY LTBLUE, CC_NOD_COLOR
   RED, CC_GREEN GREEN, CC_ORANGE PURPLE, CC_BLUE_GREEN CYAN (defines.h:2945-2951). But
   Draw_Names prints with TPF_USE_GRAD_PAL, and with that flag Fancy_Text_Print does not
   ink in the colour it is handed: it loads _textfontpal[colour] (dialog.cpp:354-376, 424),
   a gradient whose body entry, [1] and again [13], is a step of one house's own ramp. So an
   orange player's name came out in palette entry 26, orange, and never in the GUI ramp's
   purple, and a light blue player's in 203, the blue-grey that house is painted. The flat
   text this bar rasterises keeps that body entry as its one ink: YELLOW 157, LTBLUE 203,
   RED 123, GREEN 159, PURPLE 26, CYAN 135.
   The two seats past 1995's six never had a roster line. Through the same table GREY
   would ink in the light blue seat's 203 and BROWN in a gold step, 179, so each takes the
   step of its own ramp the lobby's square shows instead: 194 and 209. That also parts
   the grey seat from the defeated marking, which used to be the same DKGREY.
   RED ALERT inks a name the same way through its own tables: Draw_Names hands
   Fancy_Text_Print &ColorRemaps[RemapColor] with TPF_USE_GRAD_PAL (redalert/radar.cpp),
   which loads that remap's FontRemap and then sets entry 1, the class most of the
   gradient font's glyph pixels carry, to its Color, column 4 of the house's PALETTE.CPS
   row (redalert/dialog.cpp, init.cpp). The table is those eight entries in the 1996 row
   order (gold, light blue, red, green, orange, grey, blue, brown), the same index in all
   three theater palettes. A defeated house prints in GreyScheme, whose Color is column 7
   of the grey row, and the Name:/Kills: header in the grey row's own Color. The
   sixteen-colour ramp this replaced printed orange as purple and the blue seat in the
   defeated grey. */
static const unsigned char SB_ROSTER_TCOLOR[8] = { 157, 203, 123, 159, 26, 135, 194, 209 };
static const unsigned char SB_ROSTER_TCOLOR_RA[8] = { 84, 164, 233, 146, 212, 115, 226, 203 };
static const unsigned char SB_ROSTER_DEFEATED_RA = 118;
static const unsigned char SB_ROSTER_HEADER_RA = 115;
static unsigned char sb_roster_ink(int colour)
{
    const int ci = (colour >= 0 && colour < 8) ? colour : 0;
    return g_sbRa ? SB_ROSTER_TCOLOR_RA[ci] : SB_ROSTER_TCOLOR[ci];
}
static unsigned char sb_roster_defeated_ink(void)
{
    return g_sbRa ? SB_ROSTER_DEFEATED_RA : (unsigned char)DB_DKGREY;
}

static bool sb_roster_shown(void)
{
    return g_sbRoster && g_sb.Roster != 0;
}

static void sb_roster_refresh(void)
{
    if (!g_sb.Roster) { g_sbRosterN = 0; return; }
    g_sbRosterN = g_sb.Roster(g_sbRosterRow, SB_ROSTER_MAX);
    if (g_sbRosterN < 0) g_sbRosterN = 0;
    if (g_sbRosterN > SB_ROSTER_MAX) g_sbRosterN = SB_ROSTER_MAX;
}

void sb_roster_draw(DB_Surface* s, const DB_Pack* p, int ox, int oy, int iw, int ih);

/* The same list for the art HUD, which wants RGBA. Rasterised through the 8-bit surface
   and resolved once at the end, for the reason the radar states in its own note: one
   description of the picture rather than two that drift. DB_BLACK is the OPAQUE black,
   so the box under the names is the same black the DOS hole gets. */
extern unsigned char g_sbRosterPx[160 * 160];
void sb_roster_rgba(unsigned char* rgba, int w, int h, const DB_Pack* p);

void sb_fill_dos_state(void);

/* ---- pointer state, for the art HUD's hover and pressed frames --------------------
 *
 * The virtual mouse. It lives here rather than in cnc_eyes.cpp because the art HUD has
 * to know where the pointer is in order to pick a frame, and it draws from this header.
 * Every writer of it - the SDL motion handler, push_motion, the script's mouse verbs -
 * sits below the include, so a scripted run drives hover exactly as a hand does.
 */
extern float g_mouseScrC, g_mouseScrR;

/* What the pointer is over, and what a held button started on. A control only draws
   pressed while the press that began on it is still over it, which is the behaviour
   every real button has: drag off and it pops back up. */

/* OPTIONS cannot call the pause dialog directly: dosopt_gl.h is included hundreds of
   lines after this header. So the click raises a request and the two places that call
   sb_click drain it. */
extern bool g_sbOptionsReq;

/* DATABASE is the same arrangement for the same reason: codex_mod.h is included after
   the camera helpers it needs, which is thousands of lines below this. */
extern bool g_sbDatabaseReq;
static bool sb_take_database_request(void)
{
    const bool v = g_sbDatabaseReq;
    g_sbDatabaseReq = false;
    return v;
}
/* Set while the codex holds the screen: the drawer is folded away and its handle is
   drawn dimmed, because a handle that looks live but is not is worse than a dim one. */
extern bool g_sbCodexUp;
static bool sb_take_options_request(void)
{
    const bool v = g_sbOptionsReq;
    g_sbOptionsReq = false;
    return v;
}

extern SbHit g_sbHover;
extern int   g_sbHoverCol;
/* The SLOT under the pointer, which sb_pointer_refresh has always computed and thrown
   away. The tooltip is the first thing that needs it. -1 when the pointer is off the
   panel or over no control. */
extern int   g_sbHoverSlot;
extern SbHit g_sbPress;
extern int   g_sbPressCol;

/* Defined after the hit tests, called at the top of the panel draw. */
void sb_pointer_refresh(int fbw, int fbh);
int  sb_frame_for(SbHit which, int column, int engaged);

/* Frame indices in the baked strips. states.py owns the art for these; the order is a
   contract between that script and this file. */
#define H6_FR_NORMAL  0
#define H6_FR_HOVER   1
#define H6_FR_PRESSED 2
#define H6_FR_ACTIVE  3

/* The whole panel: rasterise on the CPU, one conversion, one upload, two quads.
   The host has already called begin_overlay(), so we are in y-down pixel space with the
   depth test off. */
void sb_draw_panel_640(int fbw, int fbh);
void sb_draw_panel_ra95(int fbw, int fbh);

void sb_draw_gun_hud(int fbw, int fbh);

void sb_draw_panel(int fbw, int fbh);

/* ---- the 640x480 HUD draw path -----------------------------------------------------
   Three quads instead of two: the sidebar column, the credits tab immediately left of
   it, and the OPTIONS tab at the far left of the strip, which is where the DOS tab bar
   puts it. Each is its own small texture, so nothing has to be packed into one atlas and
   the Voodoo still only sees NEAREST-filtered POT textures.

   SCALE: the HUD is authored at 640x480, so at the default 1280x720 window an integer
   step of 1 makes the bar 160 wide, NARROWER on screen than the 240 the DOS bar gets at
   3x. That is a consequence of the art being native at the Tier 1 size, not a bug, but
   it is a real look change and is flagged in engineering notes. */
bool mesh_perf_switch(const char* name);
struct H6UploadMirror { GLuint name=0; int w=0,h=0; std::vector<unsigned char> pixels; };
extern std::map<GLuint*,H6UploadMirror> g_h6UploadMirror;
extern unsigned long g_h6Uploads, g_h6UploadSkips, g_h6UploadBytes;
static bool h6_mirror_usable(size_t bytes)
{
    return bytes<=4u*1024u*1024u && g_h6UploadMirror.size()<64
        && mesh_perf_switch("OPENCNC3D_HUD_DIRTY");
}
void h6_upload(GLuint* tex, const unsigned char* rgba, int w, int h);

void h6_upload_rows(GLuint* tex, const unsigned char* rgba, int w, int h, int y0, int y1);

void h6_tex_quad(GLuint tex, int tw, int th, float x0, float y0, float x1, float y1);

void h6_fill_state(H6_State* st);

void sb_slide_step(void);

/* ================================================================================
 *  THE TOOLTIP.  Hover a control, read what it is and what it costs.
 *
 *  NOT A DEVIATION. 1995 shipped exactly this and the code is still in the tree:
 *  sidebar.cpp:2343 calls Map.Help_Text(choice->Full_Name(), X, Y, CC_GREEN, true,
 *  choice->Cost_Of()*CostBias), and help.cpp:259-285 draws it as two lines -- the name,
 *  then "$%d" -- on black, with a one-pixel coloured rect around each line, right-aligned
 *  flush to the LEFT of the cameo (help.cpp:315-318, DrawX = X - Width). It is dead here
 *  only because this renderer draws the sidebar instead of the brain.
 *
 *  WHERE THE TWO STRINGS COME FROM.
 *    the PRICE is the brain's, already exported (CNCSidebarEntryStruct::Cost) and already
 *      mirrored into SbEntry::cost. Nothing new.
 *    the NAME cannot be. The export carries the INI ident -- "E1", "NUKE" -- and the
 *      readable name is behind ObjectTypeClass::Full_Name(), which returns a TEXT ID that
 *      only Text_String() can resolve, against a table the DLL front end never
 *      initialises (init.cpp:289-291; this project already recorded it at
 *      house.cpp:4018-4025). An additive export would return NULL for all 113 of them. So
 *      the join is baked: game/bake_dosnames.py reads the game's own CONQUER.ENG out of
 *      LOCAL.MIX and pairs it to the idents through the TXT_ ids on the type
 *      constructors. Every string is the game's, not typed from memory.
 *
 *  OURS, and said out loud: the four CHROME tooltips (Repair / Sell / Map /
 *  Options). 1995 has the strings and even the calls, but they sit behind #ifdef NEVER at
 *  sidebar.cpp:902-923, so showing them is our decision.
 *
 *  NO DWELL TIMER, which is also 1995's behaviour: its Help_Text call passes quick=true
 *  (help.cpp:229-233, CountDownTimer.Set(1)). If one is ever wanted it must count DRAWN
 *  FRAMES and never milliseconds, the rule ORDER_MARK_TICKS already follows, because a
 *  wallclock in the draw would break two --shot runs being byte-identical.
 * ============================================================================== */
#include "dosnames.h"

extern bool g_sbTips;              /* --notooltips is the A/B */
#define SBTIP_W 240                        /* DOS px: wider than "Construction Yard" */
#define SBTIP_H 128
#define SBTIP_HELP_W 150                   /* where an explanation wraps */
extern unsigned char g_tipPx[SBTIP_W * SBTIP_H];
extern unsigned char g_tipRGBA[SBTIP_W * SBTIP_H * 4];
extern GLuint g_tipTex;
/* What the last draw resolved, so a script can assert it without reading pixels. */
extern char g_tipName[64];
extern char g_tipRequires[160];
extern char g_tipHelp[256];         /* what it does, its power, or the meter's numbers */
extern int  g_tipCost;
/* AND WHAT SIZE IT CAME OUT AT: the DOS-pixel box that was rasterised and the whole step
   it was magnified by, both zero when the last frame drew no plate. Same argument as the
   two above. The zoom is kept as well as the box because a plate at the wrong size and a
   plate at a fractional zoom look alike in a photograph and are different faults. */
extern int   g_tipDrawW, g_tipDrawH;
extern float g_tipDrawZoom;

const char* sb_title_for(const char* asset);

const char* sb_hover_subject(int* cost);

/* ---- WHAT A GREY ITEM'S "Requires:" LINE NAMES ----------------------------------------
 * The catalog's `required` field is display data written in one side's building names,
 * and a grey item of the OTHER side's row (the GDI Rocket Launcher on a Nod sidebar in a
 * match, Tanya on a Soviet one) used to print that side's names: "Weapons Factory,
 * Advanced Com. Center" to a player who can build neither. The engine itself never asks
 * for those exact buildings. Before it compares prerequisites it widens what the player
 * owns, and the tooltip now applies the same widening.
 *
 * Tiberian Dawn, house.cpp Can_Build_With_Prerequisites, in EVERY mode (it runs before
 * the multiplayer branch, so a captured Airstrip counts in the campaign too): Advanced
 * Power counts as a Power Plant, the Hand of Nod as Barracks, the Obelisk as the Advanced
 * Guard Tower, the Temple as the Advanced Com. Center, the Airstrip as the Weapons
 * Factory and the SAM Site as the Helipad. ONE WAY ONLY: a Hand meets a Barracks
 * requirement, a Barracks never meets a Hand one.
 *
 * Red Alert, house.cpp Can_Build: Advanced Power counts as a Power Plant always; either
 * Tech Center counts as the other only outside the campaign (Session.Type !=
 * GAME_NORMAL). g_sb.Roster is set exactly for skirmish and matches, so it is the test.
 * --------------------------------------------------------------------------------------- */
struct SbPrereqAlias { const char *owned, *meets; };
static const SbPrereqAlias SB_TD_PREREQ_ALIAS[] = {
    {"NUK2","NUKE"}, {"HAND","PYLE"}, {"OBLI","ATWR"},
    {"TMPL","EYE"},  {"AFLD","WEAP"}, {"SAM","HPAD"},
};
static bool sb_owns(const char* type) { return g_sb.OwnedBuilding && g_sb.OwnedBuilding(type); }
bool sb_prereq_met(const char* req);
const char* sb_prereq_shown(const char* req);
void sb_factory_need(int category, const char* required, std::string& need);

bool sb_tip_resolve(void);

void sb_draw_tooltip(int fbw, int fbh);

/* THE QUEUE COUNT, drawn on the cameo it belongs to.
 *
 *  Without it the feature is invisible: the player clicks three times and has no way to
 *  tell whether anything was registered until units start appearing a minute later.
 *
 *  Drawn as its own small quad off sb_item_rect rather than rasterised into the DOS
 *  sidebar surface, because sb_item_rect already answers for BOTH huds -- the DOS bar and
 *  the 640 plate have different columns, rows, scroll state and scale -- and a second
 *  geometry path is a second thing to keep in step with the first.
 */
#define SBQD_W 16
#define SBQD_H 12
extern unsigned char g_qdPx[SBQD_W * SBQD_H];
extern unsigned char g_qdRGBA[SBQD_W * SBQD_H * 4];
extern GLuint g_qdTex;
/* The DOS-pixel box the last draw rasterised and the whole step it was magnified by, kept
   for the same reason the tooltip keeps its own pair: a script can then read the size off
   the renderer instead of counting pixels in a picture. Every queued cameo in a frame
   draws the same one-digit box, so the last one written is the size of all of them. */
extern int   g_qdDrawW, g_qdDrawH;
extern float g_qdDrawZoom;

void sb_draw_queue_digits(int fbw, int fbh);

#include "cnc_sidebar_enhanced.h"
#include "cnc_sidebar_ra_enhanced.h"

void sb_place_cell_tris(int cx, int cz, int fbw, int fbh);

/* THE CAPTION ON A REFUSED CELL.
 *
 * SAME PLATE AS THE CAMEO TOOLTIP above, deliberately: a 6POINT string on opaque black
 * inside a one-pixel coloured rect, rasterised in DOS pixels and magnified by whatever a
 * DOS pixel is worth in the HUD on screen. That is help.cpp:259-285's own plate and it is
 * already in the build, so telling the player what is in the way invents no new idiom.
 *
 * IT IS RED where the cameo tooltip is green, and the colour is the whole of the link:
 * the overlay has already painted the cell red, and a red plate belongs to a red cell
 * without anybody having to be taught a legend.
 *
 * ONE WORD, AND IT IS THE GAME'S OWN. CONQUER.ENG holds no refusal sentence to borrow,
 * so composing one would be inventing 1995 text. The noun is enough once the cell under
 * it is already red.
 *
 * NO POINTER, NO PLATE. A scripted run with no cursor would otherwise park it in the
 * corner of the screen, which is a caption pointing at nothing.
 */
#define SBPT_W 96                          /* DOS px: wider than any name this can print */
#define SBPT_H 12                          /* one 6POINT line inside its box */
extern unsigned char g_ptPx[SBPT_W * SBPT_H];
extern unsigned char g_ptRGBA[SBPT_W * SBPT_H * 4];
extern GLuint g_ptTex;

void sb_draw_place_tip(int fbw, int fbh);

/* ==================================================================================== *
 *  THE MODERN PLACEMENT CURSOR (Enhanced only)
 *
 *  Classic keeps the 1995 picture above: the cells the pending building would cover,
 *  green or red, and nothing else. Enhanced replaces it with the placement cursor of a
 *  modern RTS, in four layers, drawn in this order:
 *
 *    1. THE FIELD. A ground grid of small "+" marks at cell corners, out to a radius of
 *       about seven cells around the footprint and fading to nothing at its rim. A mark
 *       is drawn only where a cell this building could really cover meets it, so the
 *       grid itself is the answer to "where may this go": it stops at trees, water,
 *       cliffs, the map's edge and the edge of the base's build range, and where it stops
 *       the marks thin to L and T shapes that outline the boundary.
 *    2. THE BASE. Cells a structure stands on are washed amber with an amber rim, so the
 *       player can see the base the grid is growing out of and why it stops there.
 *    3. THE FOOTPRINT. Every cell the building would occupy, apron included, filled green
 *       with a bright inner rim, or red where that cell refuses a foundation. Out of build
 *       range, every cell is red.
 *    4. THE GHOST, drawn by the host (it needs the model path), a see-through copy of the
 *       building itself, green or red with the verdict, standing where it would stand.
 *
 *  And above everything, a red prohibition sign on each refused cell (in the pixel pass,
 *  so it is never hidden by the ghost), plus the blocker's name plate as before.
 *
 *  Layers 1 to 3 are world geometry draped on the terrain's exact corner heights, drawn in
 *  the 3D pass BEFORE the ghost, so the ghost stands on its own footprint rather than
 *  under a decal. The field and the base are depth tested, as ground marks that what
 *  stands on them hides; the footprint is not, which is how the 1995 cells have always
 *  behaved: a cell the building needs must never be hidden by a tree in front of it. The
 *  field also fades out under the shroud.
 *
 *  THE BUILDING IS CENTRED ON THE POINTER, which is how the modern cursor behaves and is
 *  a deliberate departure from 1995 in Enhanced only. 1995 meant to centre it too
 *  (DisplayClass::Set_Cursor_Shape offsets ZoneCell by half the occupy list's size), but
 *  Get_Occupy_Dimensions tests `if (!list)` before walking the list, so with a real list
 *  the size comes back 0 x 0 and the top-left cell sits under the pointer. Classic keeps
 *  that. The host picks the origin; see place_origin_at.
 *
 *  TIER 1: everything here is immediate-mode, untextured, alpha blended geometry, which
 *  the Voodoo 2 draws as it stands. The ghost uses a colour-masked depth pre-pass, which
 *  Glide also has (grColorMask, grDepthMask).
 * ==================================================================================== */

/* Enhanced and the 3D view: the host decides, because the switches live in its state. */
static bool place_modern(void);

bool sb_bsize(const char* name, int* w, int* h);

/* THE WALL LINE (Tiberian Sun and Red Alert 2). A wall piece put down in line with one of
   the player's own walls of the same kind, at most place_wall_reach() cells away along a
   cell axis, fills the gap with wall; the brain does it when the piece is placed
   (OpenCNC3D_Wall_Fill in building.cpp). This is the same walk, so the cursor can show
   the pieces that will appear before the click: from the origin along N, E, S and W, the
   first wall of the player's own of this kind is the anchor, and every cell before it must
   be on the map and generally clear, or that direction lays nothing. Returns how many cells
   it wrote to `out` (absolute cell numbers). Only from a legal origin, because the brain
   lays nothing for a piece it refuses.
   EVERY FILLED PIECE IS PAID FOR, at the price the sidebar shows for one (the brain's
   Cost_Of times CostBias), and a direction's gap is laid only if the money still in hand
   pays for all of it, directions taken in the brain's order. The money is the bank plus
   the silos (the brain's Available_Money), not the animated readout, which lags. In a
   match the bank can still move between this frame and the placement event's turn; the
   brain's own check is the one that counts. */
static int place_wall_reach(void);     /* the host: 0 when the rule is off */
int sb_place_wall_kind(void);
int sb_wall_fill_cells(int* out, int maxn);

bool sb_place_dims(int* w, int* h);

float sb_ground_y(float x, float z);

/* The window the field is worked out over, re-done every frame (a few thousand byte
   tests). Cells are relative to (x0, y0). */
#define SBM_R       6.5f      /* cells past the footprint's edge where the field is gone */
#define SBM_HALF    10        /* window half-size: half the widest footprint plus SBM_R  */
#define SBM_N       (2 * SBM_HALF + 1)
#define SBM_FOOT    12        /* the widest footprint's reach, cells            */
struct SbmField {
    int x0, y0;                         /* absolute cell of window (0,0)            */
    float ctrX, ctrZ;                   /* the footprint's centre, world             */
    float fx0, fz0, fx1, fz1;           /* the footprint's bounding box, world       */
    unsigned char ok[SBM_N * SBM_N];    /* a cell this building could cover          */
    unsigned char bld[SBM_N * SBM_N];   /* a structure stands on it                  */
};
extern SbmField g_sbm;

static bool sbm_ok(int ax, int ay)
{
    const int i = ax - g_sbm.x0, j = ay - g_sbm.y0;
    if (i < 0 || j < 0 || i >= SBM_N || j >= SBM_N) return false;
    return g_sbm.ok[j * SBM_N + i] != 0;
}

float sbm_fade(float x, float z);

void sbm_build(void);

/* ---- the two materials ---------------------------------------------------------------
 *
 * Both are made here, once, from a few lines of arithmetic: no file, no pack, nothing to
 * bake. They are LUMINANCE masks, white in RGB with the shape in alpha (and a little
 * shading in RGB), and take their colour from the vertex colour under GL_MODULATE, so one
 * cell material serves the green, the red and the amber.
 *
 * THE MARK, one arm of a "+": a hard, bright core, narrowing slightly and rounding off
 * at its tip, inside a soft cool halo that fades with it. Laid along the arm (u from just
 * behind the grid corner out to the tip, v across), so the four arms of a corner overlap
 * at the root and the corner itself reads as a brighter node.
 *
 * THE CELL, one per footprint cell: a glass panel. A thin bright rim set just inside the
 * cell's edge, thickening into brackets at the four corners; a glow running in from the
 * edge; a faint body; and fine scan lines across it. Neighbouring cells meet rim to rim,
 * so the footprint reads as a grid of panels, the way the field reads as a grid of marks.
 *
 * Mipmapped by hand (box filter, no GLU), so neither shimmers in the distance.
 * GL_CLAMP, not GL_CLAMP_TO_EDGE: both masks are transparent at their borders, so the
 * border colour GL 1.1 blends in at the edge is the value the edge already has. */
#define SBM_MARK_W 64
#define SBM_MARK_H 32
#define SBM_CELL_N 128
extern GLuint g_sbmMarkTex, g_sbmCellTex;

static float sbm_clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

GLuint sbm_upload_mipped(int w, int h, std::vector<unsigned char>& px);

void sbm_make_materials(void);

/* One cell in the cell material. */
static void sbm_cell(int cx, int cz)
{
    const float x = (float)cx, z = (float)cz;
    glTexCoord2f(0.0f, 0.0f); glVertex3f(x,        sb_ground_y(x, z),                     z);
    glTexCoord2f(1.0f, 0.0f); glVertex3f(x + 1.0f, sb_ground_y(x + 0.999f, z),            z);
    glTexCoord2f(1.0f, 1.0f); glVertex3f(x + 1.0f, sb_ground_y(x + 0.999f, z + 0.999f), z + 1.0f);
    glTexCoord2f(0.0f, 1.0f); glVertex3f(x,        sb_ground_y(x, z + 0.999f),            z + 1.0f);
}

/* One arm of a mark, from the corner (vx, vz) along (dx, dz), in the mark material. */
#define SBM_ARM   0.21f       /* the arm's reach from the corner, cells */
#define SBM_BACK  0.03f       /* how far it starts behind the corner    */
#define SBM_HALO  0.06f       /* half the arm's width, halo included    */
void sbm_arm(float vx, float vz, float dx, float dz);

int sbm_footprint(int origin, int* out, int maxn);

/* Is footprint cell (ax, ay) refused, and is the whole origin out of range? */
static bool sbm_cell_refused(int ax, int ay, bool prox)
{
    const int gi = sb_grid_index(ax, ay);
    return !prox || gi < 0 || !g_sbPlaceClear[gi] || !sb_on_play_map(ax, ay);
}

void sb_draw_place_world(void);

void sbm_no_sign(float cx, float cy, float r);

void sb_draw_place_signs(int fbw, int fbh);

void sb_draw_placement(int fbw, int fbh);

/* ==================================================================================== *
 *  Input (pixel coordinates and a button; no window system in here)
 * ==================================================================================== */

/* ---- hit testing, in DOS pixels ---------------------------------------------------- */

/* (enum SbHit is declared further up, next to the pointer state that uses it.) */

SbHit sb_hit_dos(int dx, int dy, int* column, int* slot);

SbHit sb_hit_h6(int hx, int hy, int* column, int* slot);

SbHit sb_hit_at(float col, float row, int* c, int* slot);

/* The button came up. Whatever it was holding down is no longer held; the control it is
   still over goes back to hover on the next frame. */
static void sb_pointer_up(void)
{
    g_sbPress = SBH_NONE;
    g_sbPressCol = -1;
}

void sb_toggle_repair(void);

void sb_toggle_sell(void);

bool sb_click(float col, float row, int fbw, int fbh, bool right);

void sb_scroll_at(float col, float row, int fbw, int fbh, int dir);

static void sb_set_hover(int cellx, int celly) { g_sbHoverX = cellx; g_sbHoverY = celly; }

/* The radar toggle: one flag, shared by the MAP button, the M key, --nominimap and the
   minimapon/minimapoff script verbs.
   sb_radar_shown answers "is the PLOT on screen", and it is FALSE while the player list
   covers the hole. That is not a nicety: minimap_hit refuses a camera jump on this
   answer, and radar.cpp:1390-1393 makes the 1995 radar gadget swallow the click and do
   nothing for exactly as long as the names are up. */
static bool sb_radar_shown(void)
{
    return g_sb.GunPlayers || (g_sbRadarShown && !sb_roster_shown()
           && (g_sbState.radarActive || g_sbRadarForce));
}
/* The M key, --nominimap and the minimapon/minimapoff verbs are ours, not 1995's, and
   they mean "the map, on or off". Dropping the list first keeps that promise: M always
   lands on a radar or on an empty hole, never on a roster nobody asked to keep. */
static void sb_toggle_radar(void) { g_sbRoster = false; g_sbRadarShown = !g_sbRadarShown; }
static void sb_set_radar(bool on) { g_sbRoster = false; g_sbRadarShown = on; }
static void sb_force_radar(bool f) { g_sbRadarForce = f; }

/* ==================================================================================== *
 *  Machine-readable state dump, so a headless run can be diffed rather than eyeballed
 * ==================================================================================== */

void sb_report(const char* tag);

/* ==================================================================================== *
 *  SCRIPTED INPUT
 *
 *  Mandatory, not a convenience: it is how "the player can build" gets proved with no
 *  human at the keyboard. These verbs slot into the renderer's existing --script
 *  interpreter (script_line), so there is ONE script language, not two.
 *
 *    sidebar [TAG]        print the decoded sidebar state (SIDEBAR|/SBITEM| lines)
 *    timerdump            the mission timer, exported and as last drawn (SBTIMER|)
 *    build NAME           SIDEBAR_REQUEST_START_CONSTRUCTION
 *    hold NAME            SIDEBAR_REQUEST_HOLD_CONSTRUCTION
 *    cancelbuild NAME     SIDEBAR_REQUEST_CANCEL_CONSTRUCTION
 *    ready NAME [MAX]     tick until that entry reports Completed (default max 6000)
 *    startplace NAME      SIDEBAR_REQUEST_START_PLACEMENT (placement mode on)
 *    place X Y            SIDEBAR_REQUEST_PLACE at absolute engine cell X,Y
 *    place auto           ... at the first cell the decoded overlay calls legal
 *    cancelplace          SIDEBAR_CANCEL_PLACE
 *    hover X Y            move the placement cursor, so a screenshot shows it; with a
 *                         wall in hand also print the wall line it would lay
 *                         (WALLFILLPREVIEW|)
 *    sbclick C R          left-click the PANEL at drawable pixel C,R (the real UI path)
 *    sbrclick C R         right-click the panel
 *    sbclickitem NAME     left-click that button at its own drawn centre
 *    sbrclickitem NAME    right-click it
 *    sbitem NAME          print the on-screen rectangle of that button, for sbclick
 *    sbmap                click the Map button at its own drawn centre
 *    sbroster             print the player list the Map button's third state draws
 *    sbplates             print the tooltip's and the queue count's last drawn size:
 *                         the DOS box, the whole magnification step, and the product
 *    sbhold C R           press and HOLD there (also parks the pointer on it)
 *    sbrelease            let the held button back up
 *    sbstates             print the frame each control would draw: normal/hover/
 *                         pressed/active. Pair with `cursor C R` to test hover.
 *    placemap             ASCII dump of the decoded GAME_STATE_PLACEMENT grid
 *
 *  Everything that mutates the game goes through the same functions the mouse handler
 *  uses, so a green script is evidence about the real UI and not about a side door.
 * ==================================================================================== */

/* the host advances the sim and refreshes its own object list; the sidebar only asks */
typedef void (*SbTickFn)(int nticks);

void sb_placemap(void);

/* Every refusal below bumps this, and the host folds it into its own script failure
   count after each verb. Without it a sidebar verb could print FAIL and the script would
   still exit 0, which is exactly the sort of quiet lie this project forbids: that really
   happened once, when a raw-pixel sbclick aimed at a 1280x720 panel missed the 640x480
   one, the build never started, "ready" timed out, "place" printed FAIL, and the run
   still reported "0 failures". */
extern int g_sbFails;

bool sb_script_verb(const char* v, const char* a1, const char* a2, const char* a3,
                           SbTickFn tick, int fbw, int fbh);

/* ==================================================================================== */

bool sb_init(const SbHooks& h, const char* cameopack, const char* dospack);

void sb_free(void);

#endif /* CNC_SIDEBAR_H */
