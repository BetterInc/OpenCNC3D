/* eyes_decl_world.h -- types, shared variables and functions of the game view.
   Part of eyes_internal.h, which includes these headers in the order they need. */
#ifndef EYES_DECL_WORLD_H
#define EYES_DECL_WORLD_H

/* THE draw_mesh `house` PARAMETER IS A LIVERY SLOT AND SLOTS 0 AND 1 KEEP THE MEANING
   THEY HAVE ALWAYS HAD -- 0 the base texture, 1 the GDI variant. That is not tidiness: a
   stored house byte survives in the shatter pool and in the effects pool, several callers
   still pass obj_is_gdi, and renumbering the two would silently repaint every one of them.
   Only the two colours that already own a texture need the swap; 2..7 are the six built
   here and are numbered by PlayerColorType. */
static int livery_slot(int colour)
{
    if (colour == 0) return 1;         /* REMAP_GOLD   -> the GDI variant  */
    if (colour == 1) return 0;         /* REMAP_LTBLUE -> the base texture */
    return colour;
}

/* The campaign's two slots keep their old meanings. Light blue is a separate
   multiplayer sheet because the cartridge's Nod decode is red on buildings and
   grey on uniforms. Bit 4 carries faction independently of player colour. */
static int team_livery_slot(int colour)
{
    return !g_raModule && colour == 1 ? 8 : livery_slot(colour);
}
static int livery_colour_from_slot(int slot)
{
    return slot == 1 ? 0 : slot == 8 ? 1 : slot;
}
static int dos_livery_index(int colour)
{
    return colour == 1 ? 6 : colour >= 2 && colour < LIVERY_COUNT ? colour - 2 : -1;
}
/* THE SPECULAR TARGET'S DRAW (evhc_draw_spec, evhc_mod.h), caller-set for one pass: while
   it is on, every texture bind answers with the texture's specular map instead of its
   colour (0, which samples as black, for a texture without one). Off by default. */
extern int g_meshSpecPass;
#include "stone_materials.h"
static inline GLuint livery_texture(const PackTex& tx, int slot)
{
    if (g_meshSpecPass) return tx.gl_spec;
    if (g_meshNrmOut) stone_mesh_normal_bind(tx.gl_stone);
    const bool faction = (slot & 16) != 0;
    slot &= ~16;
    const int colour = livery_colour_from_slot(slot);
    if (faction && colour >= 0 && colour < LIVERY_COUNT && tx.gl_faction[colour])
        return tx.gl_faction[colour];
    if (slot >= 2 && slot <= 8 && tx.gl_extra[slot - 2])
        return tx.gl_extra[slot - 2];
    return (slot == 1 && tx.gl_gdi) ? tx.gl_gdi : tx.gl;
}

int livery_ramp_k(int r, int g, int b);

/* WHICH HOUSE WEARS WHICH COLOUR, READ BACK FROM THE ENGINE RATHER THAN ASSUMED.
   GlyphX_Assign_Houses picks each seat's house with Random_Pick (dllinterface.cpp:971) and
   takes its colour from the lobby's own seat order (:988), so the join between the two
   exists nowhere but inside the brain and cannot be recomputed here. Get_Player_Info_State
   answers it one seat at a time: House is PlayerPtr->Class->House (:5741) and ColorIndex
   the seat's PlayerColorType (:5743). HOUSE_MULTI1 is 4 (defines.h:659) and those houses
   are named Multi1..Multi8 (hdata.cpp:98,183), which is the string SimObject::house holds,
   so the answer joins straight onto the object dump.

   IT MOVES PlayerPtr. Set_Player_Context reassigns it per seat (:6217) and this whole
   renderer reads the world through that pointer, so the walk runs BACKWARDS and finishes
   on seat 0, leaving the context exactly where it found it. Once per mission: a house's
   RemapColor is written in Init_Data and never again. */
/* WHAT arm_skirmish ACTUALLY SEATED, and the id it gave each row.
 *
 * Everything in this renderer that asks the engine about a player has to ask by the id
 * the roster was BUILT with, and in a match those ids are not 0..n-1. The local human is
 * always 0, whichever seat it sits in, and every other seat is its seat number plus one
 * (see arm_skirmish). So a two player match hosted from seat 0 uses the ids {0, 2}, and
 * anything walking 0..n-1 asks about id 1, which belongs to nobody: Set_Player_Context
 * refuses it and the row is dropped.
 *
 * That is exactly what the MAP button's player list and the team colour walk were doing.
 * The host saw one row and the joiner saw two, from the same code, because the joiner's
 * own mapping happens to make {1, 0} contiguous. Both were also sized off the COMPUTER
 * count, which is zero in an all human room, so the list was two rows long in an eight
 * player match.
 *
 * Written once, where the roster is built, and read everywhere else. */
extern int g_matchRows;
extern unsigned long long g_matchId[8];
/* THE WIRE SEAT EACH ROSTER ROW PLAYS, and whether a person is in it. The engine names
   ROWS and the lockstep names SEATS, and rows[] already maps one to the other while the
   roster is being built -- but nothing kept the answer, so anything asking "has the
   player in row 3 surrendered" had no way to reach the seat the wire talks about. A
   BLOCKed seat is skipped entirely when the roster is built, which is exactly when the
   two numbering schemes part company. */
extern int g_matchSeat[8];
extern int g_matchHuman[8];
/* WHICH SEATS HAVE RESIGNED, by wire seat. The engine cannot answer this: with AI
   Takeover on, a surrendered house is not defeated, it belongs to the computer -- so
   IsDefeated stays false and the roster showed a live commander with a frozen kill
   count. Kept here because the surrender is already agreed on one turn everywhere. */
extern unsigned g_surrSeats;
/* AND WHICH FACTION EACH ROW PLAYS, 0 GDI and 1 Nod, kept for the same reason and at the
   same moment. The engine hands multiplayer houses out as MULTI1..8 and the player info
   it gives back names one of those, so the FACTION cannot be read back out afterwards:
   it is only knowable here, where the roster is built from what the room agreed. The
   debrief needs it for the medallion it turns and the music it plays. */
extern int g_matchFaction[8];
/* The house each row was GIVEN: Tiberian Dawn's side, Red Alert's country (HousesType 0..7),
   which the engine's own multiplayer house (Multi1..8) does not say. */
extern int g_matchHouse[8];
extern std::map<std::string, int> g_gunSeatOfHouse;

/* A LOCAL GUN GAME'S SEATS, which no room describes: the human's seat and every seat's
   name and colour, written by arm_skirmish. */
extern int g_gunLocalSeat;
extern char g_gunLocalName[8][16];

static bool gun_game_match()
{
    return !g_gunOnCourse && ((nm_active() && nm_setup()->gun_game) || g_gunLocal);
}

static int gun_seat_self()
{
    return nm_active() ? nm_seat() : g_gunLocalSeat;
}

static const char* gun_seat_name(int seat)
{
    if (nm_active() && *nm_seat_name(seat)) return nm_seat_name(seat);
    return seat >= 0 && seat < 8 ? g_gunLocalName[seat] : "";
}

void livery_resolve(int players);

/* THE 1995 PLAYER LIST'S DATA, and every field of it is the engine's own number.
 *
 * Draw_Names (radar.cpp:1849) reads four things per multiplayer house: the name out of
 * MPlayerNames[], the colour out of RemapColor, IsDefeated, and a kill total that is the
 * sum of UnitsKilled[] and BuildingsKilled[] over every house. Three come straight back
 * from GAME_STATE_PLAYER_INFO, read exactly as the DOS function reads them: Name is
 * MPlayerNames[CurrentLocalPlayerIndex] (dllinterface.cpp:5739), ColorIndex is
 * MPlayerID_To_ColorIndex(MPlayerID[..]) (:5743), IsDefeated is PlayerPtr->IsDefeated
 * (:5747). IsAI is NOT read: that call never assigns the field, and it does not need to,
 * because the lobby writes "COMPUTER" into a computer seat's own name and that is the
 * word 1995 substitutes there anyway (radar.cpp:1919-1920).
 *
 * THE KILLS ARE NOT INVENTED AND THEY ARE NOT ESTIMATED. GAME_STATE_SIDEBAR carries
 * UnitsKilled and BuildingsKilled for whichever player it is asked about, and the way it
 * fills them IS the DOS sum. It first tries the per-type Destroyed* tallies, and those
 * are incremented only under `GameToPlay == GAME_INTERNET` (techno.cpp:3183, 3201, 3218,
 * 3235), which a skirmish is not, so both come back zero and the fallback runs:
 * `for house_index in 0..HOUSE_COUNT: += PlayerPtr->BuildingsKilled[house_index]` and the
 * same for units (dllinterface.cpp:4110-4119). That is Draw_Names' own loop
 * (radar.cpp:1947-1951), term for term, so the column is a measured engine quantity in
 * this build and stays.
 *
 * ORDER IS BY HOUSE, NOT BY SEAT, because Draw_Names walks HOUSE_MULTI1 upwards
 * (radar.cpp:1892) and the engine hands the multiplayer houses out with Random_Pick
 * (dllinterface.cpp:972), so seat order and house order are unrelated. The human is
 * wherever their house falls, which is where 1995 put them.
 *
 * IT MOVES PlayerPtr, once per seat, and this renderer reads the whole world through that
 * pointer. Same discipline as the livery walk above: the fetch runs BACKWARDS and
 * finishes on seat 0, leaving the context exactly where it found it. And at most once per
 * ENGINE FRAME rather than once per drawn frame: the player-info fetch walks the visible
 * map calling What_Action for any seat that has a selection, which is affordable at the
 * tick rate and wasteful at the frame rate. Nothing in the list can change faster than a
 * tick anyway.
 */
extern SbRosterRow g_rosterRow[SB_ROSTER_MAX];
extern int g_rosterN;
extern int g_rosterFrame;
extern int g_rosterSeats;        /* the lobby's seat count; 0 outside a skirmish */

#include "ra_infantry_colour.h"      /* ra_library_colour, for the row's colour below */

int sb_roster_fetch(SbRosterRow* out, int max);

/* THE REMASTERED BUILDINGS' LIVERY RULE, for a texture that carries a player-colour mask
   (a remaster atlas, ebld_mod.h). Such a texture is painted continuously, not in the
   sixteen entries of a TLUT, so the texel-difference rule below has nothing to snap to.
   This is the remaster lab's own recolour (tools/art/remaster/house.py, `recolour`), and
   it must stay that function term for term, because the lab's viewer shows every colour
   with it and what was approved there is what the game draws:
       L  = 0.299 r + 0.587 g + 0.114 b; Lk[k] the same of KEY_BAND[k], k = 0..7
       L >= Lk[0]:  c = R[0] * (L / Lk[0]), each channel clamped to 255
       L <= Lk[7]:  c = R[7] * (L / max(Lk[7], 1))
       otherwise:   c = R[k] + (R[k+1] - R[k]) * t, t = (L - Lk[k]) / (Lk[k+1] - Lk[k]),
                    for the k with Lk[k] > L >= Lk[k+1]
       c = Lc + (c - Lc) * 0.72        (Lc the luminance of c: the house grade's chroma)
       out = floor(rgb * (1 - m) + c * m + 0.5), m = mask / 255, clamped 0..255
   with R = LIVERY_BAND[colour] rows 0..7. The position is read on the GOLD ramp, the colour
   the paint was made in, exactly as the cartridge rule takes the target entry of the gold
   entry a texel sits on; only here it is interpolated between entries.
   EVERY STEP IS ONE ROUNDED DOUBLE, as numpy computes it, so a texel lands on the same
   byte on both sides: one operation per statement so no compiler fuses a multiply into
   an add, and each result stored through livery_rd, which on a compiler that keeps
   intermediates wider than a double (an x87 build) drops the extra precision it would
   otherwise carry from one step into the next. The SSE and NEON builds lose nothing. */
static const double LIVERY_GRADE_SAT = 0.72;
static double livery_rd(double x)
{
    volatile double v = x;
    return v;
}
static double livery_lum(double r, double g, double b)
{
    const double a = livery_rd(0.299 * r);
    const double c = livery_rd(0.587 * g);
    const double d = livery_rd(0.114 * b);
    const double s = livery_rd(a + c);
    return livery_rd(s + d);
}
void livery_recolour(const unsigned char* gdi, int m8, int colour, unsigned char* out);

#include "faction_livery.h"

/* Whether livery_build has run for the pack now loaded. A remastered building's textures
   are uploaded the first time one is drawn (ebld_mod.h), which can be after the liveries
   were built, so that upload builds its own through livery_build_range when this is set.
   ebld_attach clears it on every pack load, ahead of livery_build. */
extern bool g_liveryLive;

static void livery_reset(void)
{
    g_liveryOf.clear();
    g_liveryFactionOf.clear();
    g_liveryLive = false;
}

/* THE FUNPARK PLAYER'S LIGHT BLUE. In a Funpark mission (SCJ01EA..SCJ05EA) the player is
   Multi4, and HouseClass::Remap_Table (house.cpp) hands Multi4 RemapLtBlue for units and
   buildings alike whenever Special.IsJurassic is set (a blue-grey; Multi4's own table,
   which the object export's RemapColor names, is the teal RemapBlue). Classic takes the
   table from the same flag in dos2d_scene. The 3D modes colour by livery_of_house, which
   misses outside a skirmish, so Multi4 fell through to its ActLike and wore GDI gold or
   Nod red. Seating Multi4 on the light blue livery is the same rule read the same way:
   keyed on the brain's own flag, never on the file name, and only for that one house.
   Returns whether it seated anything, so the boot knows to build the livery. */
static bool funpark_livery_seat(void)
{
    if (g_raModule || !g_teamColours || !g_funparkMode) return false;
    g_liveryOf["Multi4"] = 1;                       /* PlayerColorType REMAP_LTBLUE */
    fprintf(stderr, "TEAMCOLOUR|funpark|house=Multi4|colour=1|%s\n", LIVERY_NAME[1]);
    return true;
}

/* The colours the seated houses wear, beyond the pack's own two. Readiness is
   asked for each actor in several passes. The object snapshot does not change
   between those asks; the eight-entry house table remains live on every call. */
inline int livery_wanted_cache_mode() {
    static const int mode=[](){const char* p=getenv("OPENCNC3D_LIVERY_WANTED_CACHE");
        return !p?1:!strcmp(p,"0")?0:!strcmp(p,"verify")?2:1;}();return mode;
}
extern unsigned long long g_liveryWantedHits,g_liveryWantedVerified,g_liveryWantedBad;
static void livery_wanted_cache_dump() {
    printf("LIVERYWANTEDCACHE|hits=%llu|verified=%llu|bad=%llu\n",g_liveryWantedHits,
        g_liveryWantedVerified,g_liveryWantedBad);
}
static void livery_wanted_objects(bool* want) {
    for(int c=0;c<LIVERY_COUNT;c++)want[c]=false;
    for(const SimObject& o:g_objects) {
        int c=o.remap;
        if(c==5)c=6;else if(c==6)c=5;
        if(c>=0&&c<LIVERY_COUNT)want[c]=true;
    }
}
void livery_wanted(bool* want);

unsigned livery_colour_factions(int colour);

/* A MIPMAP CHAIN for the texture bound now, made by the driver as the texture is given
   (GL_GENERATE_MIPMAP, fixed-function GL 1.4; the mode wipe's title does the same). Its
   user is a remastered building's atlas (ebld_mod.h): the hand-painted method draws up to
   2048 texels across a building that stands a few hundred pixels tall in play, and
   sampled without a chain that is a field of sparkle where the lab, which mipmaps, shows
   paint. Built on the CPU instead (a box reduction per level, as the authored models'
   are) it cost about a third of a second the first time a 2048 type was hit. The caller
   sets the filters. */
#ifndef GL_GENERATE_MIPMAP
#define GL_GENERATE_MIPMAP 0x8191
#endif
static void gl_upload_mips(const unsigned char* px, int w, int h)
{
    glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
}

/* (ebld_mod.h: a let-go Red Alert building texture decoded again, and its decodes let go
   once nothing still needs them; `want` is livery_wanted's answer when the caller has it) */
bool ebld_redecode_painted(PackTex& tx);
void livery_copies_release(PackTex& pt, const bool* want = NULL);
/* (ebld_mod.h ebld_decodes_let_go: whether Red Alert's building textures let their
   decodes go in the mission now loaded; off unless memory is short or a switch says so) */
extern bool g_ebldLetGo;
/* (set while ebld_resident_load paints the liveries of the textures it has just uploaded,
   so a livery painted at any other time is counted as late: a colour first seen after its
   texture was first painted) */
extern bool g_liveryAtUpload;

/* LIVERIES ALREADY PAINTED, by the worker that prepared a remastered building's texture
   off the frame (ebld_mod.h, ebld_async_run): the very bytes the masked rule and the bleed
   below would make for that texture and colour, handed over while ebld_resident_load puts
   the texture on the card and dropped when it returns. */
struct LiveryPre { const PackTex* tx = NULL; int colour = -1; long n = 0; std::vector<unsigned char> px; };
extern std::vector<LiveryPre> g_liveryPre;

int livery_build_one(PackTex& tx, int c, std::vector<unsigned char>& out, long* npx,
                            bool faction = false);

void livery_build(void);

void livery_build_range(size_t a, size_t b);

void dosinf_livery_build(void);

void n64inf_livery_build(void);

void house_colour(const SimObject& o, float* r, float* g, float* b);

/* THE 3D SOLDIERS' PALETTE. The Tempest Rising soldiers take the two campaign sides'
   colours from here rather than from house_colour(), so they can be tuned without moving
   the radar, the selection or the vehicles: TEAM multiplies the team mask (plates, helmet
   shell), CLOTH replaces the fabric's paint by the amount CLOTH_AMT (0 keeps the paint,
   which is how the GDI uniform stays the tan it was painted). Values are linear, as the
   shader takes them. In a skirmish the TEAM colour is the seat's, as everywhere else, and
   the cloth is the seat's side's. The block between the markers is rewritten by
   tools/anim_lab/push_colours.py from the values saved in the animation lab. */
/* BEGIN SOLDIER PALETTE */
static const float SOLDIER_TEAM[2][3]   = { { 0.2738f, 0.2074f, 0.0773f },
                                            { 0.1626f, 0.0278f, 0.0166f } };
static const float SOLDIER_CLOTH[2][3]  = { { 0.0820f, 0.0820f, 0.0820f },
                                            { 0.0269f, 0.0312f, 0.0320f } };
static const float SOLDIER_CLOTH_AMT[2] = { 0.0000f, 1.0000f };
/* END SOLDIER PALETTE */

#include "ra_infantry_colour.h"
#include "model_cloth_reference.h"   /* M3_CLOTH_REF */
static bool ra_infantry_campaign_palette(void);

/* A SKIRMISH SEAT'S UNIFORM COLOUR for the 3D soldiers' cloth (soldier_colours). The
   1995 uniform is not one ramp entry but a spread of them, mostly the darker half: counted
   over every frame of the soldiers' sprites in the DOS infantry art (E1 to E6 and the
   Commando, palette entries 176..183), SOLDIER_RAMP_USE below. So a seat's uniform colour
   is the mean of its LIVERY_BAND row 0..7 in linear light, weighted by that count: what a
   1995 uniform averages to in that colour. The swatch entry alone (row 2) is a poor
   stand-in for some rows: Blue's is a grey teal (100,128,136) where the uniform's mean is
   34,88,96. The cloth is that mean at the exposure the gold paint was approved at: the
   shader draws cloth * (paint luminance / M3_CLOTH_REF), so each texel becomes the seat's
   mean scaled by its painted luminance over the gold mean's, the pattern and the shading
   kept and each seat as much lighter or darker than gold as its 1995 uniform is. */
static const float SOLDIER_RAMP_USE[8] = { 1548, 2146, 3513, 9024, 13778, 16250, 9657, 2066 };
void soldier_seat_cloth(int seat, float* cloth);

void soldier_colours(const SimObject& o, float* team, float* cloth, float* amt, float* key,
                            bool enhanced);

/* ================================================================================== *
 *  Camera
 *
 *  TWO CAMERAS LIVE HERE and g_camMode picks one. Both are fully functional: picking,
 *  scrolling, band select, the radar and the sidebar all work in either, because every
 *  screen<->world question in the renderer goes through project_point() and
 *  screen_to_world(), and those two are the only functions that know which mode is on.
 *
 *  CAM_N64 is the camera recovered from the Command & Conquer (N64, EU) ROM. Every
 *  number below is quoted from n64_camera.json, which cites the instruction that
 *  produced it. Nothing here is tuned by eye.
 * ================================================================================== */

enum CamMode { CAM_ORTHO = 0, CAM_N64 = 1 };

/* The N64 camera is the point of the exercise, so it is what boots. --oldcam starts in
   the other one, and the C key swaps them at any time without a restart. */
extern int g_camMode;

static const char* cam_mode_name(void) { return g_camMode == CAM_N64 ? "N64" : "OLD"; }

/* ---- the old orthographic guess ---------------------------------------------------- */
static const float PITCH_DEG = 26.565051f;
static const float YAW_DEG   = 45.0f;

/* ---- the console camera ------------------------------------------------------------
   World units in this renderer are CELLS; the ROM counts leptons, 256 to the cell
   (n64_camera.json world_units, "certain"). Distances below are therefore stored in
   leptons, exactly as the console stored them, and converted where the geometry needs
   cells. Nothing is rescaled by eye. */
static const float LEPTONS_PER_CELL = 256.0f;
static const float N64_DIST_MIN  = 2400.0f;   /* ResetZoomLimits, RAM 0x800D2038      */
static const float N64_DIST_MAX  = 3800.0f;   /* ResetZoomLimits, RAM 0x800D203C      */
static const float N64_DIST_DEF  = 3000.0f;   /* SetDefaultZoom,  RAM 0x8000328C      */
static const float N64_DIST_STEP = 100.0f;    /* per frame while the button is held   */
/* ---- OUR ONE ADDITION TO THE CARTRIDGE'S ZOOM RECORD -------------------------------
   The four numbers above are the console's and stay quoted as the console's: 3800 is
   what ResetZoomLimits writes and it is NOT retuned here. It is simply not far enough
   out for a mouse and a monitor. On the default 1280x720 window the far limit shows
   24.6 cells across at the look-at depth (the boot banner's own px/cell measure), which
   frames a corner of a mission rather than a mission.
   So the extra range is ADDED beside the record instead of being folded into it, and it
   is quoted in the console's OWN step so it reads as four more presses of the same
   control and nothing new. 4 * N64_DIST_STEP is +10.5% of distance, so +10.5% of ground
   per axis and +22% of ground area: 27.2 cells across that same window.
   THE PITCH DOES NOT FOLLOW IT OUT (see n64_pitch). 0.78 and 0.92 radians are the ROM's
   own two endpoints, and running the lerp past 0.92 would invent a tilt the console
   never produced -- two deviations where one will do. Past 3800 the camera holds the
   console's furthest-out tilt and only pulls back, so the frame at 4200 is the frame at
   3800 seen smaller.
   NOTHING INSIDE 2400..3800 MOVES BY A LEPTON, which is why every shot gate still
   measures what it measured. Registered as a deliberate deviation and a known gap.
   To get the cartridge back exactly, set DIST_MAX_EXTRA to zero. */
static const float DIST_MAX_EXTRA = 4.0f * N64_DIST_STEP;          /* OURS: 400        */

/* THE ISOMETRIC EXPERIMENT (v0.6.8). The cartridge's camera has yaw zero: north straight
   up the screen, as on DOS. The Advanced page's Perspective row turns the whole world
   by the iso_yaw dial (F5 group 0; 16 degrees, the director's choice, by default)
   under the tilt, field of view and distance the same group sets (iso_pitch, iso_fov,
   iso_dist), so the view reads like an isometric RTS. Everything that
   mattered to picking already carried g_camYaw (the map
   editor's free camera put it there); what did NOT was the sprite side, which assumed
   yaw zero in five places -- the billboard basis, the facing bias, the painter's key,
   the drag band and the push arrows -- and each of those now keeps its yaw-zero branch
   verbatim, so Classic is bit for bit the frame it was. The Windows 98 / Voodoo tier
   has no yaw at all (t1_cam.h), so there the row is read and ignored: a recorded gap.
   THE SIGN of the yaw: negative puts the eye to the player's RIGHT (south-east of the
   target, so north runs up-and-right on the screen), positive to the LEFT. The first
   picture was -45; the shipped 16 was chosen by eye. Nothing else cares which. */
static const float DIST_MAX_OURS  = N64_DIST_MAX + DIST_MAX_EXTRA; /* 4200 leptons     */
/* ---- OUR SECOND ADDITION: CLOSER, UNDER ENHANCED ONLY --------------------------------
   Enhanced Visuals draws authored models that hold up far closer than the cartridge's
   art, so its near limit is the console's divided by 1.25: everything can be drawn a
   quarter larger than the cartridge ever let it. Classic keeps 2400 to the lepton. Like
   the far extra this is a pure dolly: the pitch holds the console's nearest tilt
   (n64_pitch clamps its lerp at both ends), so no angle the ROM never produced appears.
   Scripts' `zoom max` stays pinned to the console's 2400 for the same reason `zoom min`
   stays at 3800: every shot gate framed with it keeps measuring what it measured. */
static const float ENH_ZOOM_IN   = 1.25f;
static const float DIST_MIN_ENH  = N64_DIST_MIN / ENH_ZOOM_IN;     /* 1920 leptons     */
static float dist_min_now(void) { return g_fx.enabled ? DIST_MIN_ENH : N64_DIST_MIN; }
/* pitch = 0.78 .. 0.92 radians (44.691 .. 52.712 deg), lerped from the distance by
   SetZoom. It is NOT a free parameter: zooming out also tilts the camera over. */
static const float N64_PITCH_AT_NEAR = 0.78f;
static const float N64_PITCH_AT_FAR  = 0.92f;
static const float N64_FOVY_DEG = 50.0f;      /* VERTICAL, guPerspectiveF             */
static const float N64_ASPECT   = 4.0f / 3.0f;
/* cotangent of the half FOV: 1 / tan(25 deg). The whole projection is this one number. */
static const float N64_F = 2.14450692f;
/* cam.at.y, the constant -1.0 lepton written at ROM 0x032B7C... when the ground is
   flat. With the PK9 heightfield the console's camera looks AT the terrain, so the
   target rides the ground height under the look-at point: the view over a plateau
   frames the plateau, the view over the sea frames the sea, and the world dropping
   with the tide never reveals ground past the old frame. */
static const float N64_AT_Y = -1.0f / 256.0f;
/* The editor's camera owns its own eye height. Without this the eye is pinned to
   N64_AT_Y above whatever ground the look-at point sits on, which is right for the game
   and makes a fly camera impossible: you could look up and down but never rise. A
   negative value means "use the console's rule", which is every non-editor path. */
extern float g_camAtYFree;

/* THE GROUND THE LOOK-AT POINT RIDES IS THE TERRAIN AVERAGED OVER A FEW CELLS AROUND IT,
   not the height of the single triangle under it. That surface is planar per triangle,
   so its slope changes abruptly at every triangle edge, twice a cell, and the eye rose
   and fell with it: a held scroll across Red Alert's relief lifted the picture by 3
   pixels in one frame and dropped it by 3.8 in the next as the look-at point crossed a
   ridge, which is a judder no frame clock can hide. A tent-weighted average over
   CAM_GROUND_R cells either side has the same value on level ground, still frames a
   plateau as a plateau and the sea as the sea, and changes smoothly as the camera moves.

   It is a pure function of the camera's position and the terrain, so the projection,
   its inverse and every gate's shot agree on it without any state. Kept for the last
   position asked, because the projection asks it once per point it projects. The key
   is the position, the height under it and the grid, deliberately not the drawn frame:
   keyed on the frame as well, Red Alert's Enhanced ground was read afresh mid-scroll
   and a held edge scroll bobbed by 1.6 pixels a frame against 0.72 without it. A
   height painted away from the centre cell is picked up when the camera next moves.
   The samples are clamped to the height grid, not to the playable rectangle. */
static const float CAM_GROUND_R    = 3.0f;    /* cells, the tent's half width     */
static const float CAM_GROUND_STEP = 0.5f;    /* cells between samples            */
float cam_ground_y(float wx, float wz);

static float cam_at_y(void)
{
    if (g_camAtYFree > -1.0e8f) return g_camAtYFree;
    return N64_AT_Y + cam_ground_y(g_camX, g_camZ);
}

extern float g_dist;    /* leptons */

/* g_camX/g_camZ are defined up by the dump parser (VIEW| sets them once). */
extern float g_zoom;          /* CAM_ORTHO only. 0 = auto-fit the tactical rect */
/* Capture framing is explicit. Ordinary mission starts reset the live zoom instead of
   inheriting the previous mission or a save's close camera; --dist/--zoom must still
   give a diagnostic exactly the framing it asked for on every boot. */
extern bool g_startDistCLI, g_startZoomCLI;
extern float g_startDist, g_startZoom;

/* THE EDITOR'S FREE CAMERA.
 *
 *  The recovered console camera has yaw exactly ZERO and a pitch derived from the zoom
 *  distance -- that is what it IS, and the game must keep it. An editor is a different
 *  job: you have to be able to look at a cliff face from the side to see whether it
 *  reads. So the editor gets yaw, and a pitch it owns.
 *
 *  Both default to the console's values, so with the editor off not one number moves and
 *  every existing gate measures exactly what it measured before.
 *
 *  These are load-bearing: the projection AND its hand-written inverse both have to
 *  agree about them, and --picktest is what proves they do. It sweeps yaw and pitch now
 *  for that reason.
 */
extern float g_camYaw;      /* radians, 0 = the console's own heading      */
extern float g_camPitchFree; /* radians, < 0 = derive it from the distance  */

/* THE PERSPECTIVE ROW IS ON: Isometric under an Enhanced chain. Every reader of the
   iso_* dials sits behind this one predicate, which is what keeps Classic bit for bit:
   with it false the accessors below hand back the cartridge's own constants, the very
   float objects, never a recomputation of them. */
static bool cam_option_active(void)
{
    return g_fx.enabled && (int)(g_fx.perspective + 0.5f) == FX_PERSP_ISO;
}
static float cam_fovy_deg(void)
{
    return cam_option_active() ? g_fx.iso_fov : N64_FOVY_DEG;
}
/* 1/tan(fovy/2), as the DOUBLE the projection and its inverse divide by. Hands back the
   float constant N64_F itself whenever the dial sits at the cartridge's 50: a recomputed
   1/tan(25 deg) differs from it in the eighth digit and would move every pixel gate. */
static double cam_f(void)
{
    if (!cam_option_active() || g_fx.iso_fov == N64_FOVY_DEG) return (double)N64_F;
    return 1.0 / tan((double)g_fx.iso_fov * 0.5 * M_PI / 180.0);
}

float n64_pitch(void)         /* radians, positive = looking down */;
static float n64_dist_cells(void)
{
    /* iso_dist scales the RIG's distance only. g_dist stays the console's leptons: the
       pitch key, the zoom clamps, the save slot and every CAM|/ZOOM| print read it
       unscaled, so the dial cannot reach them. At 1.0 the product is g_dist exactly. */
    const float d = cam_option_active() ? g_dist * g_fx.iso_dist : g_dist;
    return d / LEPTONS_PER_CELL;
}

/* The projection aspect.

   The ROM hard-codes 1.3333 and never rewrites it, but that number is the aspect of the
   DISPLAY, not of the framebuffer: the console's 640x240 mode has 2:1 tall pixels and
   still projects 4:3 (n64_camera.json resolution.display_aspect). Our window has square
   pixels, so the faithful value is the window's own width/height. On a 4:3 window this
   IS 4/3 and the frustum is literally right = top * 4/3 as specified. On a 16:9 window,
   hard-coding 4/3 would stretch the ground horizontally by 1.333 and show something the
   console never displayed, so the window's aspect wins and a map cell stays square. */
static float cam_aspect(int fbw, int fbh)
{
    if (fbw <= 0 || fbh <= 0) return N64_ASPECT;
    return (float)fbw / (float)fbh;
}
extern double g_run_seconds;
/* Test scaffolding: push a real ESCAPE keydown into SDL's own queue after this many
   seconds, so the ESC-quits-cleanly path can be exercised with nobody at the keyboard.
   It goes through the same event handler a human's ESC does; nothing is special-cased. */
extern double g_autoesc;
/* --autoabort N: after --autoesc's dialog opens, DWELL in it N seconds before
   clicking Abort. Zero clicks on the next frame, which leaves the dialog no time to
   prove the world actually pauses; the pause gate needs the dwell. */
extern double g_autoabort;
extern bool   g_autoplay;
/* --autorestate: on the dialog --autoesc opens, click Restate, then click the box's
   left button (Video when a movie is offered, OK when not), and only then let the
   departure carry on to Abort. It is the one way the movie callback can be exercised
   with nobody at the keyboard, because the script verbs run in the standalone
   renderer, which has no player. Steps: 0 pending, 1 Restate clicked, 2 the box's
   button clicked, 3 done. */
extern bool g_autorestate;
extern int  g_autorestateStep;
/* --autorestateshot PATH: the first frame drawn after the movie, as a PNG. The one
   picture that shows whether the movie left the game's GL state alone. */
extern const char* g_autorestateShot;
extern bool g_grabNextFrame;
/* --autoload: on the dialog --autoesc opens, click Load Mission and answer the slot
   dialog with RETURN, which loads its first row, the newest save. A slot of THIS
   mission loads in place; another mission's leaves through GAME_EXIT_LOADSLOT for the
   shell to boot. Steps as --autorestate's: 0 pending, 1 clicked, 2 answered, 3 done. */
extern bool g_autoload;
extern int  g_autoloadStep;
/* --autosave: the same through Save Mission, answered with RETURN, which saves into the
   empty slot under the field's default description. */
extern bool g_autosave;
extern int  g_autosaveStep;
/* --camflip SECONDS: flip the camera on a timer, hands free, so the difference between
   the two can be watched as an A/B without anyone holding the key down. */
extern double g_camflip;
/* --presskey NAME: one real keydown of the named key (SDL's own key names: F5, C, M),
   pushed a second into the live loop through SDL's queue, so it reaches the same handler
   a hand's key does. Three frames later the run prints what is open that was not open
   before. It rides on --run, which is what makes the run automated; on its own it is a
   modifier and not an entry point. What it is for: F5 opens the tuning panel in a
   developer's build and in a cooked build does nothing at all, and only a key that goes
   through the whole handler can show the second half. */
extern const char* g_pressKey;

/* --playticks N: leave the mission after exactly N ENGINE TICKS, as if ESC had been
   pressed. --run counts wall-clock seconds, which makes "how much did the world
   actually simulate" depend on the machine; a menu -> game -> menu test has to be
   able to say "200 ticks happened" and mean it. 0 = play until the player leaves. */
extern int g_playTicks;
extern int g_resizeW, g_resizeH;   /* --resize, see the flag */
/* THE POINTER CAGE: on a desktop with more than one display, keep the pointer inside the
   window while it is genuinely fullscreen, so a flick of the wrist at the 12-px edge strip
   cannot land on the neighbouring screen before the map has scrolled, and a click there
   cannot take the game's focus away. ON for a player (--noconfine turns it off; --confine
   is still accepted): with it off, fullscreen play on two displays could not scroll toward
   the second screen and lost the window to a stray click on it. The block above game_loop
   carries the locks that keep it off in every automated run, in a window, on one display
   and in the editor whatever this says. */
extern int g_confinePointer;
/* --confinetest: walk that decision table and exit, the way --uitest walks the editor
   panel's layout. No window, no display and no pointer are needed to answer it. */
extern int g_confineTest;
/* --audiodevicetest: the one automated run that ASKS for a sound device. Every automated
   run is silent (see the audio_boot call in main), which is right for a test run and also
   means no test can reach the path where a device is requested and refused. This lifts the
   silence for that one run so the refusal can be tested, and main refuses it outright
   unless SDL_AUDIODRIVER names a driver, so a test run cannot end up playing through a
   real sound card. */
extern int g_audioDeviceTest;

/* --autoplay is a TEST, not a demo: each act is followed by an assertion about the
   simulation, and a failed assertion makes the process exit non-zero. It is the only
   thing that exercises the SDL press/drag/release state machine, because the --script
   verbs call the ui_* functions underneath it. */
#define AP_STEPS 16
extern int g_autoplayFails;
static void autoplay_check(const char* what, bool ok)
{
    fprintf(stderr, "AUTOPLAY|%s|%s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) g_autoplayFails++;
}

/* --edgeplay is the same idea aimed at ONE gesture: the pointer thrown at the right hand
   edge of the window. It is a separate driver from --autoplay rather than another handful
   of its steps because it has to move the window, take focus and park the camera between
   probes, none of which the click and drag script wants doing underneath it. */
extern bool g_edgePlay;
extern int  g_edgePlayFails;
/* --hidpi: create the game's own window with the display's real backing, the way the
   editor already does. A measuring switch, not a setting. --nohidpi is the opposite
   switch, over the hidpi dial as well. */
extern int  g_hiDpi;
extern int  g_hiDpiOff;

/* ---- FULL RESOLUTION: the hidpi dial at window creation ----
   The window's backing is fixed when it is created, so the dial is read before there is
   a window: from the preset already loaded (--gfx), and then from the script the run is
   about to play, in its own order, because a script's `gfxload FILE` and `gfx hidpi N`
   lines are the way a scripted run chooses its settings and the window has to exist
   before the first of them runs. Only those two forms are read; nothing else in the
   script is acted on here.

   ONE READING OF A SETTINGS FILE'S hidpi ROW, shared by the window at start, Red Alert's
   live row and the rewrite that keeps Tiberian Dawn's file in step (vis_shared_hidpi_follow),
   so the three cannot disagree about a line. It reads the row as fx_load does, including
   fx_load's rule for an old default: a "hidpi 1" without fx_save's "# moved" mark was
   written while the compiled default was on, so it reads as today's default. */

int hidpi_line_value(const char* text, size_t n, int* old);

bool hidpi_read_all(const char* path, std::string* out);

/* The line that starts at at: where its text ends (before "\n" and a "\r" ahead of it) and
   where the next line starts. */
static void hidpi_line_bounds(const std::string& s, size_t at, size_t* body, size_t* next)
{
    const size_t nl = s.find('\n', at);
    *next = (nl == std::string::npos) ? s.size() : nl + 1;
    size_t b = (nl == std::string::npos) ? s.size() : nl;
    if (b > at && s[b - 1] == '\r') b--;
    *body = b;
}

int hidpi_text_value(const std::string& s, int v, int* found);

static int hidpi_cfg_key(const char* path, int v, int* found = NULL)
{
    std::string s;
    if (!hidpi_read_all(path, &s)) { if (found) *found = 0; return v; }
    return hidpi_text_value(s, v, found);
}

/* WHAT A SETTINGS FILE SAYS ABOUT FULL RESOLUTION: its hidpi row, or the compiled default
   when it has none or does not exist. */
static int hidpi_file_value(const char* path, int* found = NULL)
{
    return hidpi_cfg_key(path, FX_HIDPI_DEFAULT, found);
}

/* How the answer was reached, for the DISPLAY|hidpi and RA3D|hidpi lines. */
static const char* hidpi_found_note(int found)
{
    return found == 2 ? " (an unmarked hidpi 1, the old default: the default)"
         : found ? "" : " (no hidpi line: the default)";
}

int hidpi_wanted_at_start(const char* script, bool automated);

/* Whole drawable pixels per window point, for the layouts that keep their physical
   size by it (g_fxHidpi, fx_post.h). Asked every frame beside the pointer's own scale. */
static void hidpi_note_backing(SDL_Window* win)
{
    int dw = 0, dh = 0, ww = 0, wh = 0;
    SDL_GL_GetDrawableSize(win, &dw, &dh);
    SDL_GetWindowSize(win, &ww, &wh);
    const int b = ww > 0 ? (int)((float)dw / (float)ww + 0.5f) : 1;
    g_fxHidpi = b < 1 ? 1 : b;
}
static void edgeplay_check(const char* what, bool ok)
{
    fprintf(stderr, "EDGEPLAY|%s|%s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) g_edgePlayFails++;
}

/* SDL reports mouse positions in WINDOW points; every screen coordinate in the camera
   and picking code is in DRAWABLE pixels. These two push events in the same units a
   hand's mouse would produce, so the handler's own scaling is exercised too. */
/* Synthetic events carry this in their "which" (mouse instance) field. Real mice on this
   platform report 0, so during --autoplay the handler can ignore anything that is not
   ours. That is not cosmetic: the window takes focus when it opens, and a stray click
   from whoever is using the desktop lands in the middle of the scripted drag, clears the
   band, and fails an assertion that has nothing wrong with it. Verified, not imagined:
   the trace showed left-downs at pixels autoplay never sent. */
#define AP_WHICH 0x4E433344u   /* 'NC3D' */

void push_motion(float col, float row, float sx, float sy);

void push_button(Uint32 type, Uint8 button, float col, float row, float sx, float sy);
extern bool g_clip_to_map;
extern bool g_grid;

/* CAM_ORTHO's zoom, left exactly as it was so the two modes can be compared on equal
   terms. 20..40 px per cell brackets the auto-fit value that the two shipped missions
   produce (26.3 for SCB01EA's 39x26 rectangle), so the default view sits in the middle of
   the range and both ends stay a recognisable tactical view.
   The start-up value is a separate thing: with no --zoom the renderer auto-fits the whole
   tactical rectangle so a screenshot shows the mission at a glance, and on a big map or a
   small window that lands below 20. That overview value is allowed to sit outside the
   range, but the first player zoom action snaps into it and it can never be left again.
   The limits are therefore constants, not something the window size can move.
   CAM_N64 does NOT use any of this: its zoom is a distance, clamped to the console's own
   2400..3800 leptons, and its pitch moves with it. */
static const float ZOOM_MIN = 20.0f, ZOOM_MAX = 40.0f;
/* The old camera's near limit, a quarter closer under Enhanced (see ENH_ZOOM_IN). */
static float zoom_max_now(void) { return g_fx.enabled ? ZOOM_MAX * ENH_ZOOM_IN : ZOOM_MAX; }
static const float ZOOM_STEP = 1.10f;

/* --posetest and the other diagnostics lay objects out wherever they like, so the map
   bound clamp has to be switchable off. Gameplay always has it on. */
extern bool g_clamp_camera;

/* Billboard basis: the camera's own right and up vectors, so an upright quad faces the
   viewer. Both are UNIT vectors perpendicular to the view axis, which is what lets a
   sprite be sized in world units and still land on screen at a predictable size.

   CAM_ORTHO: the inverse of Ry(45)*Rx(26.565) applied to screen X / Y.
   CAM_N64:   yaw is zero in Classic, so right is exactly world +X and up is
              (0, cos p, -sin p) -- the lookAt yaxis, cross(zaxis, xaxis), with
              zaxis = (0, sin p, cos p). Under a yaw (the Perspective row, or the
              editor's free camera) both are turned about world Y by it.
   It depends on the pitch, and in CAM_N64 the pitch moves with the zoom, so anything
   that changes the distance or the mode calls this again. */
extern float g_bbRight[3], g_bbUp[3];
static bool explosion_bloom_want(void)
{
    if (!g_efxEnhOn) return false;
    for (int i=0;i<g_efxNPart;i++)
        if ((g_efxPart[i].explosionBloom || g_efxPart[i].muzzleFlash) && g_efxPart[i].sys != 6 && g_efxPart[i].hw>0) return true;
    return false;
}
static void explosion_bloom_draw(void)
{
    const int drawn=g_efxDrawn;
    glEnable(GL_BLEND); glDepthMask(GL_FALSE);
    efx_draw_particles(g_bbRight,g_bbUp,true);
    glDisable(GL_BLEND); glDepthMask(GL_TRUE);
    g_efxDrawn=drawn;
}

extern float g_bbBuiltYaw, g_bbBuiltPitch;   /* the pair it was built from */

void compute_billboard_basis(void);

/* THE PERSPECTIVE ROW'S YAW, in radians: the iso_yaw dial under Isometric, zero under
   Classic. Enhanced only, the way the terrain art and the new HUD are: CLASSIC visuals
   are the picture this project has always shipped, north straight up, and the dial's
   tick is left standing so choosing ENHANCED again gives the angle back. */
static float cam_option_yaw(void)
{
    return cam_option_active() ? g_fx.iso_yaw * (float)M_PI / 180.0f : 0.0f;
}

/* The GL matrix pair. Fixed function only: glFrustum, glRotatef, glTranslatef. No GLU
   (no gluPerspective, no gluLookAt), because the Win98 target has Glide and no GLU at
   all, and every one of these has a two-line hand-built equivalent there.

   The CAM_N64 modelview is guLookAt written out. With yaw zero the lookAt basis is
   xaxis = (1,0,0), yaxis = (0, cos p, -sin p), zaxis = (0, sin p, cos p), and the eye
   offset collapses to a single translate down the view axis:

       view = T(0, 0, -D) * Rx(pitch) * T(-at)

   which is exactly what the three calls below build, in GL's right-to-left order. */
/* ================================================================================== *
 *  CAMERA SHAKE. OURS, in full: neither original has one. 1995 is a 2D top-down view
 *  that never moves except when the player scrolls it, and the cartridge's own camera is
 *  a fixed rig with no impulse channel in any of its records.
 *
 *  DETERMINISM. The whole thing is a pure function of (g_engineFrame - the tick the
 *  building died) plus g_tickAlpha for sub-tick smoothness. No wallclock and no rand, so
 *  two --shot runs of the same script are byte-identical, and under --shot and --script
 *  g_tickAlpha is 0 so the gate path sees the integer state exactly.
 *
 *  IT IS AN OFFSET ON THE CAMERA TARGET, not a rotation. Rotating the view would have to
 *  fight the N64 rig's own pitch, which is derived from the cartridge's distance record,
 *  and there is exactly one place a translation has to be applied because both camera
 *  modes end in the same glTranslatef.
 *
 *  ONE SHAKE AT A TIME, strongest wins. A base wiped by an Ion Cannon kills eight
 *  buildings inside a second; summing eight shakes would throw the camera off the map.
 * ================================================================================== */
#define SHAKE_TICKS 9                  /* about 0.6 s at 15 Hz */
extern int   g_shakeFrame;
extern float g_shakeAmp;

/* THE SMALL JOLT, AND THE RULE THAT STOPS IT PILING UP.
 *
 *  A vehicle death is worth a tap rather than a blast, and unlike a building it happens
 *  several times a second in a real firefight. Sending those through shake_note would
 *  keep re-arming the shake at the SAME amplitude every tick, because that function
 *  restarts on amp >= the live one: the quadratic decay would never get to run and the
 *  camera would sit near peak for the whole battle. STRICTLY GREATER is the entire
 *  difference between the two functions.
 *
 *  So the rule is LARGEST WINS -- not a sum, and not a cap on a sum. A tap cannot
 *  interrupt a live shake of its own size or larger, only replace one that has expired.
 *  Twenty tanks going up on one tick therefore peak at exactly ONE tank's throw and no
 *  number of them adds a lepton to it, while a building still overrides a tap the
 *  instant it dies because its amplitude is three to eight times larger.
 */
static void shake_tap(float amp)
{
    if (amp <= 0.0f) return;
    if (amp > g_shakeAmp || g_engineFrame - g_shakeFrame >= SHAKE_TICKS) {
        g_shakeAmp   = amp;
        g_shakeFrame = g_engineFrame;
    }
}

void shake_offset(float* sx, float* sz);

/* The ROM's far plane (2*dist + 2096 leptons) fits its fixed rig exactly -- and cuts
   the world off a few dozen cells out when the EDITOR's free camera pulls back or flies
   high, which showed as the map ending at a black diagonal. While editing, the far
   plane is pushed out to cover the whole 64x64 board from anywhere the camera can get;
   zero outside the editor, so the game and playtest keep the cartridge's own numbers.
   Set per frame by game_loop (edit_mod.h is included far below this). */
extern float g_camFarBoost;

/* The main view's size, as set_camera last saw it: what a 3D soldier's level of detail
   measures his height on screen against (m3inf_lod). */
extern int g_viewW, g_viewH;

void set_camera(int fbw, int fbh);

/* ================================================================================== *
 *  Projection and its inverse
 *
 *  Both directions are written out by hand for both cameras. Calling gluProject /
 *  gluUnProject would be shorter and is not an option: Glide has no matrix stack and no
 *  GLU, so this is the transform the Win98 port carries, and it has to agree with what
 *  set_camera just handed the driver, to the pixel. --picktest proves that it does, in
 *  BOTH modes.
 *
 *  CAM_ORTHO.  set_camera builds P * Rx(pitch) * Ry(yaw) * T(-cam) with an orthographic
 *  P, so the whole thing collapses to two dot products:
 *
 *    dx = x - camX,  dz = z - camZ
 *    xe =  dx*cos(yaw) + dz*sin(yaw)              = (dx + dz)*COS45
 *    ye =  y*cos(pitch) - sin(pitch)*(-dx*sin(yaw) + dz*cos(yaw))
 *       =  y*cos(pitch) + (dx - dz)*COS45*sin(pitch)
 *    col = fbw/2 + zoom*xe
 *    row = fbh/2 - zoom*ye          (row counts DOWN from the top, GL's y counts up)
 *
 *  Two screen-aligned map coordinates fall out, and every camera operation in that mode
 *  is easier in them than in x/z, because they ARE screen axes scaled by zoom:
 *
 *    U(x,z) = (x + z)*COS45                       -> screen horizontal
 *    V(x,z) = (x - z)*COS45*SIN_PITCH             -> screen vertical, up-positive
 *
 *  and the inverse on the ground plane y = 0 is exact and closed-form:
 *
 *    u = (col - fbw/2)/zoom + U(cam),  v = (fbh/2 - row)/zoom + V(cam)
 *    x + z = u/COS45,  x - z = v/(COS45*SIN_PITCH)
 *
 *  CAM_N64.  Yaw is zero, which collapses the perspective camera to something SIMPLER
 *  than the diamond above, not harder. For a point at offset (ax, az) from the look-at
 *  target and height wy above it:
 *
 *    xe    = ax
 *    ye    = wy*cos(p) - az*sin(p)
 *    depth = D - wy*sin(p) - az*cos(p)            (this is -ze)
 *    col   = fbw/2 * (1 + xe*f/(aspect*depth))
 *    row   = fbh/2 * (1 - ye*f/depth)             with f = 1/tan(fovy/2)
 *
 *  Two multiplies and one divide. The inverse is a ray against the ground plane, NOT an
 *  inverted 4x4:
 *
 *    dvx = (2*col/w - 1)*aspect/f,  dvy = (1 - 2*row/h)/f
 *    dir = (dvx, dvy*cos(p) - sin(p), -dvy*sin(p) - cos(p))
 *    t   = -eye.y / dir.y,  ground = eye + t*dir
 *
 *  dir.y cannot reach zero anywhere inside the legal pitch range (the horizon is off the
 *  top of the screen at every zoom level), so t is always positive and finite and the
 *  round trip is exact to float rounding. The intermediates are double because a
 *  perspective divide cancels leading digits and picking has to be exact; the count is
 *  a handful of operations per QUERY, not per vertex drawn.
 * ================================================================================== */

static const float COS45     = 0.70710678118654752f;
static const float SIN_PITCH = 0.44721359549995793f;   /* sin(atan(0.5)) = 1/sqrt(5) */
static const float COS_PITCH = 0.89442719099991586f;   /* cos(atan(0.5)) = 2/sqrt(5) */

static float cam_u(void) { return (g_camX + g_camZ) * COS45; }
static float cam_v(void) { return (g_camX - g_camZ) * COS45 * SIN_PITCH; }

void n64_eye(double wx, double wy, double wz,
                    double* xe, double* ye, double* depth);

void classic_view_origin(int viewW, int viewH, int scale, int* vx, int* vy,
                                float* subX, float* subY);

bool project_point_original(float wx, float wy, float wz, int fbw, int fbh,
                          float* col, float* row);

#include "pick_projection.h"

static void world_to_screen(float wx, float wy, float wz, int fbw, int fbh,
                            float* col, float* row)
{
    project_point(wx, wy, wz, fbw, fbh, col, row);
}

/* Screen pixel -> the point on the horizontal plane y = h that projects there. Exact
   inverse of world_to_screen at that height, in both modes. */
/* Returns false when the ray never descends to y = h -- which happens exactly when the
   HORIZON IS ON SCREEN and the pixel is above it. The console's camera pitches between
   44 and 53 degrees against a 50 degree vertical field, so its ray always descended and
   this function used to say so in a comment. The editor's free camera can look level,
   and then a pixel of sky has no ground behind it. Saying so is the honest answer; the
   old code divided by a near-zero and produced a point thousands of cells away. */
struct ScreenPlaneRay {
    double eyeY, vertical, offsetX, offsetZ, directionX, directionZ;
    float cameraX, cameraZ;
    bool hit;
};

ScreenPlaneRay screen_plane_ray(float col, float row, int fbw, int fbh);

static bool screen_ray_plane(const ScreenPlaneRay& ray, float height, float* worldX, float* worldZ)
{
    const double distance = ((double)height - ray.eyeY) / ray.vertical;
    *worldX = (float)((double)ray.cameraX + ray.offsetX + distance * ray.directionX);
    *worldZ = (float)((double)ray.cameraZ + ray.offsetZ + distance * ray.directionZ);
    return ray.hit;
}

bool screen_to_plane(float col, float row, float h, int fbw, int fbh,
                            float* wx, float* wz);

bool screen_to_world(float col, float row, int fbw, int fbh, float* wx, float* wz);

/* Screen pixels per world cell at a given ground point. Constant under CAM_ORTHO (it is
   the zoom), depth-dependent under CAM_N64, which is the whole difference perspective
   makes. Anything that wants to size a screen-space thing in world units asks here
   instead of reaching for g_zoom. */
static float px_per_cell_at(float wx, float wz, int fbw, int fbh)
{
    if (g_camMode != CAM_N64) return g_zoom;
    double xe, ye, depth;
    n64_eye(wx, 0.0, wz, &xe, &ye, &depth);
    if (depth < 1.0e-3) depth = 1.0e-3;
    return (float)((double)fbh * 0.5 * cam_f() / depth);
}

float cursor_zoom_factor(float wx, float wz);

bool screen_to_cell(float col, float row, int fbw, int fbh, int* cx, int* cy);

/* THE MODERN PLACEMENT CURSOR is Enhanced's, in the 3D view (see the block in
   cnc_sidebar.h). Classic and the flat DOS view keep the 1995 cells. */
static bool place_modern(void)
{
    return g_fx.enabled != 0 && !g_fx.dos_classic;
}

bool place_origin_at(float col, float row, int fbw, int fbh, int* ox, int* oy);

void view_ground_bounds(int fbw, int fbh,
                               float* x0, float* x1, float* z0, float* z1);

/* ---------------------------------------------------------------------------------- *
 *  AUDIO, part 2: where the listener is standing.
 *
 *  The brain measures sound positions in WORLD PIXELS. dllinterface.cpp:2159 calls
 *  Lepton_To_Pixel on the sound's coordinate, and Lepton_To_Pixel is
 *  lepton * ICON_PIXEL_W / CELL_LEPTON_W = lepton * 24 / 256, so one cell is 24 of
 *  those pixels. Our camera counts cells, so that constant is the whole of the
 *  conversion and it lives here, once.
 *
 *  The view size matters as much as the centre: mixer_effect_place holds a sound at
 *  full volume while it is inside the view and starts attenuating and panning outside
 *  it. Our view is not the 1995 one (it is a perspective trapezoid at whatever zoom
 *  the player chose), so we hand over the ground box the camera can actually see,
 *  recomputed every frame. Zoom out and more of the battle is "on screen" and loud,
 *  which is the behaviour the original rule describes even though its own view never
 *  changed size.
 * ---------------------------------------------------------------------------------- */
static const int TD_PIXELS_PER_CELL = 24;

void audio_follow_camera(int fbw, int fbh);

/* Once a frame, on the game thread. This is where the music is decoded and where
   finished voices are retired, so it does file I/O and must never be called from the
   audio interrupt. Under --audiowav there is no interrupt at all: the tap renders the
   mix here instead, which is what makes a headless run produce a real WAV. */
/* The F5 NEW AUDIO switch, handed to the bank before every mix: from here in play, and
   from the scripted tick in a headless run, so a recording obeys it too. It flips live,
   and the bank keeps the setting after the mission ends, so the campaign screens follow
   it as well. */
static void audio_apply_switches(void)
{
    if (g_au)
        bank_set_new_audio(cnc_audio_bank(g_au), g_fx.new_audio);
}

void ambience_update(int fbw, int fbh);
void vehicle_audio_update(int fbw, int fbh, bool running);
void infantry_audio_update(int fbw, int fbh, bool running);
void cinematic_audio_update(int fbw, int fbh, bool running);

void audio_pump(int fbw, int fbh, int ms, bool vehiclesRunning);

void pan_screen_px(float dcol, float drow, int fbw, int fbh);

/* Grab-and-drag: put the ground point that was under (c1, r1) exactly under (c2, r2).

   This is NOT pan_screen_px with a delta, and under perspective the difference is large.
   pan_screen_px has to answer "how far is this many pixels?" with one number and picks
   the screen centre, so a drag that starts near the top of the screen and ends near the
   bottom moves the camera by an amount that is right for neither end: measured here, one
   300 px drag overshot by 2.9 cells and was not reversible.

   The exact answer is free, because with yaw 0 and a fixed distance the whole ground
   plane translates rigidly with the target. If W1 and W2 are the ground points currently
   under the two pixels, then after moving the camera by d the pixel (c2, r2) shows
   W2 + d, and we want that to be W1, so d = W1 - W2. Two unprojections, no iteration,
   and it is exact in both camera modes and reversible to float rounding. */
static void pan_drag(float c1, float r1, float c2, float r2, int fbw, int fbh)
{
    float ax, az, bx, bz;
    screen_to_world(c1, r1, fbw, fbh, &ax, &az);
    screen_to_world(c2, r2, fbw, fbh, &bx, &bz);
    g_camX += ax - bx;
    g_camZ += az - bz;
}

/* Keep the tactical rectangle covering the window. When the map is smaller than the view
   on an axis, centre it there instead of clamping. */
static void set_zoom(float z);
static void set_dist(float d);

void clamp_camera(int fbw, int fbh);

static void set_zoom(float z)
{
    g_zoom = fminf(zoom_max_now(), fmaxf(ZOOM_MIN, z));
}

/* CAM_N64's zoom. The distance is the state; the pitch follows it, so the billboard
   basis has to be rebuilt every time it moves. */
static void set_dist(float d)
{
    /* The far end is OURS (DIST_MAX_OURS); the near end is the cartridge's own, or a
       quarter closer under Enhanced (dist_min_now). */
    g_dist = fminf(DIST_MAX_OURS, fmaxf(dist_min_now(), d));
    compute_billboard_basis();
}

void camera_startup_zoom(int fbw, int fbh, bool editing);

/* ONE place owns the sense of the zoom control, because the two modes disagree about it:
   ours counts pixels per cell (bigger = closer), the console counts distance in leptons
   (bigger = FURTHER). dir > 0 always means "closer", whatever is driving it. */
int classic_fit_scale(int fbh);
bool classic_large_now(void);
extern int g_fbH;
static void zoom_step(int dir)
{
    if (classic_large_now() && g_camMode == CAM_N64) {
        /* Classic's zoom goes in whole pixels: on to the next one, or as far as it goes. */
        const int was = classic_fit_scale(g_fbH);
        for (int k = 0; k < 64 && classic_fit_scale(g_fbH) == was; k++)
            set_dist(g_dist - (float)dir * N64_DIST_STEP);
        return;
    }
    if (g_camMode == CAM_N64) set_dist(g_dist - (float)dir * N64_DIST_STEP);
    else                      set_zoom(g_zoom * (dir > 0 ? ZOOM_STEP : 1.0f / ZOOM_STEP));
}

void set_cam_mode(int mode);

/* ================================================================================== *
 *  Drawing
 * ================================================================================== */

extern int g_nFallback, g_nMesh, g_nSprite;
extern std::map<std::string, int> g_fallbackTypes;

void draw_box(float cx, float cz, float half, float h, float r, float g, float b);

/* Mission INIs populate the whole map grid but only a window of it is the tactical area,
   and the original game never showed the rest. The N64 tile art does spill a few rows past
   the declared rectangle (the SCB01EA rock frame is 30 rows tall against Height=24), so the
   margin is generous rather than exact. --noclip draws every pack cell (and also disables
   the per-frame view cull below, so it stays the one draw-everything switch). */
extern int g_terrainMargin;

/* The ground the camera can actually see this frame, in world cells, refreshed by
   draw_frame before anything is drawn. Under CAM_N64 the view reaches much further at
   the top of the screen than the fixed margin above allows, so a cell inside this box is
   drawn even when it is outside the tactical rectangle plus margin: otherwise the ground
   simply stops in a black band as soon as a map edge comes on screen, and that band
   grows and shrinks as you scroll, which is exactly the popping perspective is accused
   of. It is a bounding box of the trapezoid, i.e. a superset, so it cannot pop.
   CAM_ORTHO keeps the plain margin it always had, so the two can be compared without a
   second variable moving. */
extern float g_viewX0, g_viewX1, g_viewZ0, g_viewZ1;
extern bool  g_viewValid;

/* THE PER-FRAME TERRAIN CULL BOX. The ground passes used to emit a quad for every
   pack cell inside rect + margin, every frame -- affordable at 64x64 (measured 3.8k
   cells) and ruinous at the 128x128 ceiling (16k cells; the Voodoo 2 target was
   measured at 1.0 fps long before that, and the Glide traps note forbids unbounded
   quad streams). This box is what the camera can see THIS frame, and it is a PROVEN
   superset of every visible surface point rather than an eyeballed one: every drawn
   vertex has height within [g_terrainHBot, g_terrainHTop] (raw corners bracket the
   heightfield at load; the building pad only levels corners to other corners inside
   the same bracket; water and seabed re-emit terrain corners), and for any plane h
   the visible piece of that plane is the convex quad of the four screen-corner ray
   hits, covered by the corners' bounding box. So the union over the two BRACKET
   planes covers every plane between them, and each cell is tested against that box
   plus a 2-cell margin for float slop. A screen-corner ray that never descends
   (editor free camera pitched at the sky) invalidates the box and every cell draws,
   exactly as before -- the cull can only ever remove cells the box PROVES off
   screen. --noclip keeps its meaning as the one draw-everything switch. */
extern float g_cullX0, g_cullX1, g_cullZ0, g_cullZ1;
extern bool  g_cullValid;
extern bool  g_cullOn;    /* the sun's shadow pass sees ground the player cannot */

bool view_plane_box(int fbw, int fbh, float hlo, float hhi,
                           float* x0, float* x1, float* z0, float* z1);

void terrain_cull_bounds(int fbw, int fbh);

/* Cell (x,y) spans [x,x+1) x [y,y+1) on the ground. */
static inline bool cell_in_box(int x, int y, float m,
                               float bx0, float bx1, float bz0, float bz1)
{
    return !((float)(x + 1) < bx0 - m || (float)x > bx1 + m ||
             (float)(y + 1) < bz0 - m || (float)y > bz1 + m);
}

/* Margin 2 world cells. */
static const float CELL_VIEW_MARGIN = 2.0f;
static inline bool cell_in_view(int x, int y)
{
    if (!g_cullOn || !g_cullValid || !g_clip_to_map)
        return true;
    return cell_in_box(x, y, CELL_VIEW_MARGIN, g_cullX0, g_cullX1, g_cullZ0, g_cullZ1);
}

/* THE TREES' OWN VIEW BOX, and why the terrain's will not do.
 *
 * A rebuilt tree is submitted FOUR times a frame -- the ground-normal pass, the lit
 * cutout pass, the sun map and, whenever water is in the frame, the reflection -- and
 * until now only the first of those tested whether the tree was on screen at all. The
 * other three reach trees through visible(), which asks about the editor's toggles,
 * cloak, limbo, shroud and the map rectangle and contains no frustum term, so a wood in
 * the far corner of the map went down the pipe in full no matter where the camera was
 * pointed. On the heaviest shipped map that is 444,201 vertices and 148,067 triangles
 * per pass, from client memory, every frame.
 *
 * A TREE IS NOT A GROUND CELL, so it cannot simply borrow g_cullX0..g_cullZ1. That box
 * is a proven superset of the visible GROUND, computed from the screen-corner rays at
 * the two planes that bracket the heightfield; a tree stands metres above the top of
 * that bracket, and a canopy whose trunk is outside the box can still be on screen. The
 * answer is the same arithmetic asked at the right height: the box is recomputed with
 * its upper plane raised by the tallest a tree can be drawn, and then widened by how far
 * a crown reaches from its own trunk. Both terms come from the pack's own per-model
 * height and radius and from the live dials, so moving a slider moves the box with it.
 *
 * The margin is deliberately generous. Growing the box costs a handful of trees that
 * would have been culled; shrinking it below the truth pops a wood in and out at the
 * frame edge, which is the one failure this must not be able to produce.
 */
extern float g_treeCullX0, g_treeCullX1;
extern float g_treeCullZ0, g_treeCullZ1;
extern bool  g_treeCullValid;
extern float g_treeCullPad;

/* WHAT THE FOUR TREE PASSES SUBMITTED LAST FRAME, and what their boxes turned away.
   A cull that is silent is a cull nobody can tell from a cull that never fires: two
   frames drawn identically prove the box changes no pixel and prove nothing at all
   about whether it ever said no. These are the numbers that separate the two, and
   report_coverage prints them beside the mesh counts. The caster pair accumulates
   because that pass runs once for the sun map and again, when water is in the frame,
   for the reflection. */
extern int g_nTreeLit, g_nTreeLitCut;
extern int g_nTreeNrm, g_nTreeNrmCut;
extern int g_nTreeSun, g_nTreeSunCut;
extern int g_nTreeRefl, g_nTreeReflCut;
/* The last box each caster pass measured, reported beside the counts. Without it a pass
   that submits everything cannot be told apart from a cull that is not running. */
extern float g_castBoxSun[4];
extern float g_castBoxRefl[4];
extern int   g_castBoxSunOn, g_castBoxReflOn;

/* How far a drawn tree reaches from the cell its trunk stands in: sideways in *outXZ,
   upwards in *outY, both in cells. Model positions are in tree heights standing on the
   model's own origin, so height and radius are multiplied by the same scale the draw
   applies, at the TOP of the variation rather than the mean. */
static void tree3d_reach(float* outXZ, float* outY)
{
    /* Shared foliage has its own fitted tests; keep the broad caster slab conservative.
       The retired imported tree pack must never supply geometry or bounds. */
    *outXZ = 6.0f;
    *outY = 6.0f;
}

void tree3d_cull_bounds(int fbw, int fbh);

/* Can a tree whose trunk is in cell (x,y) put anything on the screen this frame?
   Answers yes whenever it cannot prove no, which is what makes this free of picture
   changes: --noclip, a camera pitched at the sky and a pack with no trees in it all
   fall through to the same yes the four passes had before this existed. */
static inline bool tree3d_cell_in_view(int x, int y)
{
    if (!g_cullOn || !g_treeCullValid || !g_clip_to_map)
        return true;
    return cell_in_box(x, y, g_treeCullPad,
                       g_treeCullX0, g_treeCullX1, g_treeCullZ0, g_treeCullZ1);
}

static bool cell_shown(int x, int y)
{
    if (!g_clip_to_map)
        return true;
    const int m = g_terrainMargin;
    if (!(x < g_mapX - m || x >= g_mapX + g_mapW + m ||
          y < g_mapY - m || y >= g_mapY + g_mapH + m))
        return true;
    /* Beyond rect + margin: nothing. The old N64-mode extension that filled the
       frame edges with far-out-of-rect border cells predates the heightfield;
       with real heights those cells carry whatever level the artist parked
       there and read as phantom terrain. The console's own frame edge past the
       border is black, and so is ours. */
    return false;
}

void terrain_remaster_radar(const RtAtlas& a);

void terrain_remaster_scale(int mode);

/* ---- THE ENHANCED GROUND, BUILT AHEAD OF TIME ---------------------------------------
 *
 * The Remastered atlas the experimental art draws on takes about three and a half
 * seconds to build, and it used to be built on the frame it was first needed. That was
 * accepted while the only way in was a dialog. It is not now: SPACE switches graphics
 * mode live, and the first press into the generated terrain froze the game for those seconds.
 *
 * So once a mission has been running for a couple of seconds, and only when a
 * Remastered install is there to build from, the sheet is built on a worker thread
 * (rt_build_atlas is plain CPU work over files and the pack's cartridge atlas, and reads
 * no state but the two scale globals, which are set before it starts and not touched
 * until it is joined), then handed to the GPU a band of rows per frame into a texture of
 * its own, and swapped in whole when the last band lands. Nothing draws from the new
 * texture until then, so the mode in use never sees half a sheet.
 *
 * A synchronous build that wants the sheet first (terrain_remaster_ensure) joins the
 * thread and takes its result rather than starting a second build; tearing down the pack
 * joins it and throws the result away.
 */
extern SDL_Thread*  g_rtpThread;
extern SDL_atomic_t g_rtpDone;
extern RtAtlas      g_rtpAtlas;
extern int          g_rtpOk;
extern int          g_rtpMode;
extern char         g_rtpDir[RM_PATH_MAX];
extern char         g_rtpTheater[16];
extern char         g_rtpScen[20];
extern int          g_rtpTried;         /* per pack: one attempt                     */
extern char         g_rtpTriedScen[20];
extern GLuint       g_rtpTex;           /* the texture being filled                  */
extern int          g_rtpRow;          /* next row to upload, -1 when not uploading */
extern int          g_rtpFrames;        /* frames since the pack was first drawn     */
/* NOT IN AN AUTOMATED RUN unless a script asks (`gfxprebuild`): a gate measures pictures,
   and a half-gigabyte job beside it would only slow the suite down. */
extern int          g_rtpAllow;        /* -1: decide from the run on first use       */
static bool opt_run_is_automated(void);

/* AHEAD OF THE FIRST SWITCH TO ENHANCED. A player whose mission is on screen in Classic or
   N64 can press SPACE into Enhanced at any moment, and the first Enhanced tick used to read
   and upload everything its remastered buildings needed (Red Alert: 36 files and about two
   seconds of textures and cut meshes, a freeze of three seconds; Tiberian Dawn: eleven
   files and the damaged buildings' fallen pieces). While this holds, that work is done
   where an Enhanced start does it, at loading and on the first tick, under the same
   budgets (ebld_prepare.h), and the rest of Enhanced's inputs (its ground, water, grass,
   light pass and ambience) are built at loading too (gmw_prewarm_loading). Only in a
   player's run, as the rest of the prewarm: an
   automated run keeps the old order unless its script asks (`gfxprebuild`). Never for a
   Red Alert mission with no 3D scene, which stays in Classic. */
extern int g_bootAutomated;   /* game_boot's answer: a shot, a script, a self-test */
extern bool g_rtpAsked;    /* a script's `gfxprebuild` asked for the prewarm */
bool enh_ahead_on(void);

static int SDLCALL terrain_remaster_prebuild_run(void* unused)
{
    (void)unused;
    g_rtpOk = rt_build_atlas(g_rtpDir, g_rtpTheater, &g_pack.terrainCart[0],
                             g_pack.terrainCartW, g_pack.terrainCartH, &g_rtpAtlas);
    SDL_AtomicSet(&g_rtpDone, 1);
    return 0;
}

static void terrain_remaster_prebuild_join(void)
{
    if (!g_rtpThread) return;
    SDL_WaitThread(g_rtpThread, NULL);
    g_rtpThread = NULL;
}

void terrain_remaster_touch(GLuint tex, const char* why);

void terrain_remaster_take(GLuint tex, const RtAtlas& a, int mode);

GLuint terrain_remaster_newtex(int w, int h);

void terrain_remaster_prebuild_tick(void);

void terrain_remaster_ensure(void);

/* BUILD THE ENHANCED TEXTURES' SHEET, once per pack, the first time the ground asks for
 * it. Synchronous: it reads one pack of about two megabytes and interpolates each cell
 * up to the 120-texel sheet, well under a second, on the frame a mission starts drawing
 * under Enhanced (or the first Enhanced frame after a switch). A theater with no pack,
 * or a pack that will not read, is tried once and leaves the DOS art drawing, which
 * terrain_texset_drawn falls back to. See game/remaster_tex.h, rt_build_atlas_enh. */
void water_static_atlas_prepare(RtAtlas& a);
void terrain_enh_ensure(void);

bool enh_variants_off(void);

/* The rule itself, for a cell at (x, y) drawing icon `icon` of a w x h template whose
   variants are the bits of `has`. Red Alert's ground (ra3d_terrain.h) asks it too. */
static int enh_variant_pick(int x, int y, int icon, int w, int h, unsigned has)
{
    const int ox = x - icon % w, oy = y - icon / w;
    const int fx = ox >= 0 ? ox / w : -((-ox + w - 1) / w);
    const int fy = oy >= 0 ? oy / h : -((-oy + h - 1) / h);
    const int v = ((fx + 2 * fy) % 3 + 3) % 3;
    return (v && (has & (1u << v))) ? v : 0;
}

static int enh_cell_variant(const PackCell& c, int slot)
{
    if (enh_variants_off() || slot < 0 || slot >= (int)g_pack.enhVar.size()) return 0;
    const EnhVar& ev = g_pack.enhVar[slot];
    if (!ev.has || !ev.w || !ev.h) return 0;
    return enh_variant_pick(c.x, c.y, ev.icon, ev.w, ev.h, ev.has);
}

/* Which SET is actually on the ground right now, which is not always the one the player
   asked for: a set with no atlas falls back, and the radar has to follow the fallback
   and not the request. */
static int terrain_texset_drawn(void)
{
    const int want = fx_texset_get();
    if (want == FX_TEX_REMASTER && g_pack.terrainTexRemaster >= 0) return FX_TEX_REMASTER;
    if (want == FX_TEX_ENH && g_pack.terrainTexEnh >= 0) return FX_TEX_ENH;
    if (want != FX_TEX_N64 && g_pack.terrainTexDos >= 0) return FX_TEX_DOS;
    return FX_TEX_N64;
}

int terrain_atlas_index(void);

/* ENHANCED (water_mod.h, included further down): the coast tiles drawn from a copy of
   the atlas whose alpha is a ramp about the cut, and blended, so the sand fades into
   the sea. Both hand back the ordinary answer whenever that is not in play. */
static GLuint water_terrain_gl(GLuint def);
static bool water_terrain_soft(void);

/* Grayscale displacement and RGB normal maps for the generated temperate cliffs.
   Each map texel is packed into an 8192² atlas at the same slot as its color cell.
   The vertex shader samples the grayscale map while drawing a 24x24 tile mesh:
   the resulting change is real terrain geometry and participates in depth tests. */
extern GLuint g_cliffHeightTex, g_cliffNormalTex, g_roadRoughnessTex,
              g_cliffReliefProg;
extern bool g_cliffReliefTried;
extern bool g_cliffReliefSlot[TT_TEMPERAT_SLOTS];
extern bool g_roadReliefSlot[TT_TEMPERAT_SLOTS];
extern bool g_shoreReliefSlot[TT_TEMPERAT_SLOTS];
extern bool g_bridgeReliefSlot[TT_TEMPERAT_SLOTS];
extern bool g_riverReliefSlot[TT_TEMPERAT_SLOTS];
extern float g_cliffHeightScale;

bool cliff_relief_pack(const char* path, const char* magic, size_t header,
                              std::vector<unsigned char>& out);

extern const char* CLIFF_RELIEF_VS;
extern const char* CLIFF_RELIEF_FS;

extern const char* CLIFF_POM_VS;
extern const char* CLIFF_POM_FS;
extern GLuint g_cliffPomProg;
extern bool   g_cliffPomTried;
/* set around the relief draw inside the sun's caster pass: the parallax path has no
   shape to cast, and the flat cells under it already cast as ground */
extern bool   g_reliefCasterPass;
extern std::vector<int> g_reliefCellAt;
/* Stepped once at the top of every draw_frame. The relief draw runs two to four times a
   frame and its cell tables cannot change between those calls, so it builds them on the
   first call of a frame and reuses them for the rest; never across frames. */

static unsigned lowmem_frame_serial(void) { return g_drawFrameSerial; }   /* (lowmem.h) */

GLuint cliff_pom_prog(void);

bool cliff_relief_ensure(void);

/* THE GLOBAL HALF OF THE TEST, hoisted so it is asked once rather than once per map cell.
   It is eight global reads and a strcmp, and the draw below asked it for every cell of the
   map twice over, three to five times a frame: on a 64x64 map that is thousands of string
   compares a frame to answer a question whose answer cannot change while the loop runs.
   Nothing about WHICH cells qualify moves; only how often the constant part is evaluated. */
static bool cliff_relief_on(void)
{
    return g_fxActive && g_fx.experimental_textures && g_fx.experimental_relief
           && g_cliffReliefProg && g_cliffReliefTried && !strcmp(g_pack.theater, "TEMPERAT")
           && fx_texset_get() == FX_TEX_REMASTER && g_pack.terrainTexRemaster >= 0;
}

/* The per-cell half: which tile variant this cell is, or -1 when that variant carries no
   generated relief. Meaningful only once cliff_relief_on() has answered true. */
static int cliff_relief_slot_for(const PackCell& c)
{
    float left = std::min(c.u0, c.u1), top = std::min(c.v0, c.v1);
    int col = (int)(left * 32.0f), row = (int)(top * 24.0f);
    int slot = row * 32 + col;
    return (slot >= 0 && slot < TT_TEMPERAT_SLOTS && g_cliffReliefSlot[slot]) ? slot : -1;
}

/* The two together, for a caller asking about one cell out of the blue. */
static int cliff_relief_slot(const PackCell& c)
{
    if (!cliff_relief_on()) return -1;
    return cliff_relief_slot_for(c);
}

struct CliffReliefLight {
    float shade[4], tint[4][3], normal[4][3];
};

/* ------------------------------------------------------------------------------ *
 *  ONE LATTICE, SHARED BY EVERY CELL, EVERY PASS AND EVERY FRAME.
 *
 *  The displaced cell is a 24x24 grid, and it used to be submitted as 3456 loose
 *  vertices inside one glBegin/glEnd: six per quad, sharing nothing, five or six
 *  immediate-mode calls each. That is about 17,000 calls to draw one cell in the colour
 *  pass and 21,000 in a normal pass, against 18 for the same cell when it is flat, and
 *  the draw runs three to five times a frame. Measured on one map it took 150 frames a
 *  second down to 4: the cost was never the triangles, it was the number of calls.
 *
 *  The grid has only 25x25 = 625 DISTINCT points, and every value at a point is a
 *  function of the point and of per-cell state, so the six-per-quad expansion was
 *  submitting the same numbers 5.53 times over. These tables hold the lattice and an
 *  index list; the four arrays below hold one cell's worth of values, refilled in place
 *  and drawn with a single glDrawElements.
 *
 *  THE INDEX ORDER IS THE OLD EMISSION ORDER, LITERALLY, and that is not tidiness for
 *  its own sake. The colour pass can run with blending live, and which fragment wins on
 *  an edge shared by two triangles depends on the order they arrive in and on which
 *  vertex is the provoking one. A neater ordering would be a different picture.
 *
 *  GL 1.1, client-side pointers, no buffer objects and no entry points to resolve, so
 *  this asks nothing of the driver that the rest of the terrain does not already ask.
 * ------------------------------------------------------------------------------ */

#define CR_STEPS 24
#define CR_SIDE  (CR_STEPS + 1)
#define CR_VERTS (CR_SIDE * CR_SIDE)
#define CR_IDXS  (CR_STEPS * CR_STEPS * 6)

extern float          g_reliefQ[CR_VERTS * 2];     /* the lattice, (fx,fz)      */
extern unsigned short g_reliefIdx[CR_IDXS];        /* the old emission order    */
extern float          g_reliefPos[CR_VERTS * 3];
extern float          g_reliefUV[CR_VERTS * 2];
extern float          g_reliefCol[CR_VERTS * 4];
extern float          g_reliefNrm[CR_VERTS * 3];
extern bool           g_reliefTables;

/* THE GROUND UNDER A CELL IS THE EXPENSIVE PART AND IT BARELY EVER MOVES.
 *
 *  Filling a cell means 625 calls to terrain_y, and the draw runs three to five times a
 *  frame over the same cells, so the same heights were being worked out three to five
 *  times for one picture and then again for the next one. Measured at 1280x720 the fill
 *  was about 22 ms of a 39 ms frame, against 10 ms for the draw it feeds: the cost had
 *  moved off the driver and onto this loop.
 *
 *  Heights depend on the cell and on the building pads, and nothing else. The pad epoch
 *  moves only when a pad does, so a cached row stays good across every pass of a frame
 *  and across frames until somebody builds. The cached numbers are the ones terrain_y
 *  returned, stored and read back, not a second formula that agrees with it: reproducing
 *  the bilinear here would round differently at a cell's far edge, where terrain_y steps
 *  into the next cell and starts from a corner rather than interpolating to one. */
extern std::vector<float>    g_reliefPosCache;
extern std::vector<int>      g_reliefPosSlot;   /* grid cell -> row, or -1 */
extern std::vector<unsigned> g_reliefPosStamp;  /* the epoch each row was built at */
extern unsigned              g_reliefPosEpoch;

void cliff_relief_tables(void);

void cliff_relief_fill_cell(const PackCell& c, bool normalPass, bool tinted,
                                   float us, float vs, const CliffReliefLight& light,
                                   int cacheRow);

void cliff_relief_draw_pom(GLuint prog, bool normalPass, bool tinted, float us, float vs,
                                  const std::vector<int>& slots, const std::vector<int>& flips,
                                  const std::vector<int>& cells, const std::vector<int>& cellSlot);

void draw_cliff_relief(bool normalPass, bool tinted, float us, float vs);

#include "terrain_seam.h"   /* the join blend over the high-resolution terrain */

void terrain_cell_light(const PackCell& c, bool tinted, float s[4], unsigned char t[4][3]);

static bool terrain_surface_has_cell(int x,int z);
static bool terrain_surface_bed_bias(void);
static unsigned desert_detail_state(void);
static bool desert_detail_replaces(unsigned tid);

#include "clear_blend.h" /* opt-in original-CLEAR1 three-material preview */

void draw_clear_blend_td(bool tinted);

extern std::vector<int> g_tsGrid;          /* cell index by y * g_gridW + x, or -1 */
extern size_t g_tsGridCells;
extern std::vector<int> g_tsSlotTmpl;      /* bank slot -> template number         */

void draw_terrain_seams(bool tinted, bool softCoast, GLuint atGL);

void terrain_surface_prepare_td(void);
void terrain_surface_draw(int pass,GLuint atlas);
void terrain_surface_prepare_scene(void);
extern GLuint g_terrainSurfaceAtlas;

static bool water_fx_wanted(void);
void water_opaque_land_draw(void);
void draw_td_road_joins(bool tinted);
#include "foundation_draw.h"
void draw_terrain_layer(bool depthOnly);

void draw_terrain(bool colour = true);

/* ---------------------------------------------------------------------------------- *
 *  THE SEA: floor, then surface. Both are the cartridge's, recovered from gterrain.c.
 *
 *  The N64 terrain palettes carry no water colour at all: the tile art punches an ALPHA
 *  HOLE and the console draws the sea separately underneath. There are TWO passes, not
 *  one, and the order matters:
 *
 *    draw_seabed()  BOTTOM.IMG, opaque, depth write ON, one 32x32 tile per world cell
 *    draw_water()   WATER1 x WATER2, alpha 170/255 over it, depth write OFF
 *    draw_terrain() the ground, opaque alpha-cut, LAST
 *
 *  The terrain going LAST is what gives the shoreline its hard art-texel edge and keeps
 *  the rocks in the sea their own grey-brown instead of washing them blue. It is also
 *  why the rocks are visible at all: they are terrain TILE ART, not objects, and the old
 *  code drew an opaque water plane over them with depth writes on, which depth-rejected
 *  every rock texel that lay below the plane. Nothing was ever clipping them.
 *
 *  GEOMETRY. There is no water PLANE in the cartridge. Its water pass re-emits the
 *  TERRAIN's own four corner vertices (copying x, y, z verbatim: ROM 0x19BFA0/0x19BFAC/
 *  0x19BFB8) with the same G_VTX(4) + G_TRI2 (0,1,2)/(2,1,3) split, so the sea is
 *  watertight against the ground by construction. Our old water_level() put each cell's
 *  quad flat at that cell's LOWEST corner + 0.03, which made the sea a STAIRCASE of
 *  cell-sized plates: 3 distinct heights on SCG01EA, 17 on SCG10EA. Every step between
 *  two plates was a vertical gap that showed the clear colour -- those are the black
 *  rectangles and the hairline black seam in the project owner's WaterTrim.png -- and every plate
 *  that sat above the ground it was meant to lie under painted blue over the sand.
 *
 *  UV. The console does NOT tile the water linearly. gterrain.c's water vertex builder
 *  (CodeOverlay ROM 0x19BF84..0x19C37C, RAM 0x801FA194) rewrites only s and t:
 *      S = 0.72 * vtx.x + 30.0 * sinf(phase + (vtx.x + vtx.z))
 *      T = 0.72 * vtx.z + 30.0 * cosf(phase + (vtx.x + vtx.z))
 *  with 0.72 at RAM 0x80097AE4, 30.0 at 0x80097AE8, phase = frame * 0.0625 (0x801C8C30).
 *  Converting through the tile descriptors (G_SETTILE 0x0001705C tile 0 / 0x0101705C
 *  tile 1: maskS = maskT = 5, shiftS = shiftT = 12, i.e. x16) against the ground's own
 *  1536 ST units per cell gives 0.72 * 256 * 16 / 1536 = 1.92 REPEATS PER CELL exactly,
 *  and a warp amplitude of 30 * 16 / 1536 = 0.3125 repeats. Our old 24/32 = 0.75 was
 *  2.56x too coarse AND perfectly linear, so it aligned every 4 cells (0.75 * 4 = 3 whole
 *  repeats) -- the project owner's giant diamond lattice. The warp is what destroys the tiling and
 *  makes the organic web; do not "improve" it into something smoother.
 *
 *  SCROLL. The console scrolls the TILE ORIGIN, not the vertex ST, via G_SETTILESIZE
 *  uls/ult in quarter-texels mod 128. Both layers advance the SAME way at different
 *  rates -- tile 1's block negates its own remainder (ROM 0x19BE6C, 0x19BEB8) -- and it
 *  is their RELATIVE slide that animates the interference. (bake5.py's PK8 docstring
 *  used to say "opposite senses"; that was wrong and is corrected there.)
 *
 *  COLOUR. G_SETCOMBINE 0xFC1147FF / 0xFFFFFE38 (built at ROM 0x19B99C / 0x19BA00) is
 *      RGB   = TEXEL0 * TEXEL1        no shade, no primitive colour
 *      ALPHA = SHADE * PRIMITIVE
 *  and G_SETPRIMCOLOR (ROM 0x19B9D4) is 0xFFFFFF00 | 0xAA, i.e. white with ALPHA 170.
 *  So 170 is an ALPHA, and the surface is alpha-blended over the seabed. We used to feed
 *  170/255 in as an RGB multiplier and then apply GL_DST_COLOR/GL_SRC_COLOR, which is a
 *  modulate-2X: net 2 * (170/255) * T0 * T1 = 1.333x the console's product. That is why
 *  the blue channel clipped on 60% of our sea pixels and the caustics washed out.
 *  Render mode 0x005049D8 has Z_CMP set and Z_UPD CLEAR: depth test on, depth write off.
 *
 *  A pre-PK8 pack (no water indices) still falls back to the old deterministic colour
 *  ripple below, which stays as the honest degradation.
 * ---------------------------------------------------------------------------------- */

/* Repeats of a 32-texel water tile per world cell, and the warp amplitude in the same
   units. Both derived above; neither is tunable by eye. */
static const float WATER_REPEATS_PER_CELL = 1.92f;
static const float WATER_WARP_REPEATS     = 0.3125f;

/* The native seabed retains the terrain; Enhanced clamps it below the shared
   water-body plane, so autoheight cannot cut a hole through the surface. */
static float water_plane_floor_y(const PackCell& c,int cx,int cz);
static bool water_plane_covers(const PackCell& c);
void water_corner(const PackCell& c,int cx, int cz, float du, float dv, float phase,
                         bool warp, float uvScale);

void water_cell_tris(const PackCell& c, float du, float dv, float phase,
                            bool warp, float uvScale);

/* The cells the sea lies under: the pack's, or Red Alert's map when its ground is the one
   drawn (water_mod.h, just below). */
static const std::vector<PackCell>& water_cells(void);

bool water_cell_wet(const PackCell& c);

void draw_water_quads(float du, float dv, float phase, bool warp, float uvScale);

/* THE ENHANCED SEA: shore field, flow and foam, in its own file. Included here, after
   the console's UV constants and the corner helpers it re-uses, so draw_water can hand
   the frame to it. */
#include "water_mod.h"
#include "rain_mod.h"    /* the rain: after the sea, whose field and clock it shares */
#include "atmosphere_mod.h" /* lit drifting fog and desert dust, before bloom */
#include "distfog_mod.h" /* the distance fog: the light pass, beside the rain's haze */
#include "tibglow_mod.h" /* the tiberium's colour, its light and its fog            */
#include "ground_material_mod.h" /* snow, wet shore, sand and grass in the light pass */
#include "rain_audio.h"  /* and the only sound in this game that is not off a disc   */

/* ENHANCED: real grass. Three files, and the order is enforced by #error guards in the
   third: the bake owns the vertex format and the static buffer, the field owns the
   crush/cover/shroud target the blade reads, and the draw owns the program. Included
   here for the same reason water_mod.h is: by this point the pack, the play rectangle,
   the terrain helpers, the cull box and the shroud are all in scope, and nothing below
   needs a forward declaration. Every one of the three is gated on g_fxActive and draws
   nothing under CLASSIC. */
#include "grass_bake.h"
#include "snow_mod.h"      /* the snow: after the rain, whose program linker it shares,
                                and the grass bake, whose buffer loaders it uses     */

#include "grass_field.h"
#include "grass_draw.h"

/* THE TRACKS A VEHICLE LEAVES ON THE GROUND, Enhanced only. After the crush field
   because it reads that file's hull measurement, so the marks on the ground and the
   pressed grass agree about which vehicle is wide; and here rather than lower down
   because everything else it needs -- the terrain helpers, the shroud, the cull box,
   the object dump and the smoothing key -- is already in scope at this point. */
#include "treadmark_mod.h"

/* The sea floor. Opaque, depth write ON, exactly one BOTTOM tile per world cell (the
   console's ground ST of 1536 units per cell at tile shift 0 with the shared G_TEXTURE
   scale of 2/3 works out to precisely 1.0 repeat). Seabed pass: ROM 0x19B488..0x19B88C. */
bool water_painted_floor(void);
void draw_seabed(void);

void draw_water(void);

/* Tiberium, from the engine's own cell table (g_tib). The DEFAULT is the real art:
   the cartridge's ANY_TI01..12 filmstrips via dostib.pack (dostib_mod.h; there never
   was a second IMG codec -- see the retraction in known-gap notes). The procedural
   crystal clusters below survive only as the loud fallback for a missing pack:
   deterministic spikes in the green sampled from the cartridge's own pixels, count
   and height following the engine's OverlayData growth stage, so the GAMEPLAY reads
   truthfully even art-less. */
static unsigned tib_hash(unsigned x, unsigned y, unsigned k)
{
    unsigned h = x * 73856093u ^ y * 19349663u ^ k * 83492791u;
    h ^= h >> 13; h *= 2654435761u; h ^= h >> 16;
    return h;
}

void draw_tiberium(void);

/* ---- SOLID TIBERIUM ----------------------------------------------------------------
   Crystal clumps standing on the cells the decal above just painted. Enhanced only,
   and every number in it is ours: the console has no tiberium model, so there is no
   original picture this can be measured against. tib3d_mod.h carries where the art
   came from and what the fill table means.

   ONE INSTANCE LIST, REBUILT ONLY WHEN THE FIELD CHANGES. Placement is a hash of the
   cell, so it is stable under the camera and identical on two --shot runs; but a
   harvester lowers a cell's stage and growth raises it, so the list is keyed on a
   signature over the whole field and the two dials that shape it. Everything that
   changes per FRAME -- the shroud, the ground shade, what the camera can see -- is
   applied at draw time and never baked into the list. */
struct Tib3dInst {
    short cx, cy;          /* the cell, for the shroud and the ground shade */
    float x, z;            /* where the clump stands                        */
    float sn, cs;          /* its yaw, resolved once                        */
    float scale;           /* pack units to world, this clump's own         */
    float lift;            /* how far above the ground it sits: see the pod */
    unsigned char clump;
    /* WHAT MAKES ONE INSTANCE THE SAME INSTANCE ACROSS A REBUILD, so a field can grow
       and be harvested rather than popping. The list is rebuilt whenever the engine's
       cell table changes, and without an identity every clump in a field would be a
       new one every time any cell anywhere was touched. */
    unsigned char k;       /* which of the cell's clumps this is            */
    unsigned char pod;     /* 1 = the rock half of a pair                   */
    unsigned char dying;   /* 1 = shrinking out, then dropped               */
    float t0;              /* simulated seconds when it started; < 0 = always been here */
};

/* The key those five fields make. Cells are at most 128 on a side, k at most 8 and a
   clump index under 64 (a version 3 pack carries shape variants), so everything fits with
   room to spare. */
static unsigned long long tib3d_key(int cx, int cy, int k, int clump, int pod)
{
    return ((unsigned long long)(unsigned short)cx << 32)
         | ((unsigned long long)(unsigned short)cy << 16)
         | ((unsigned long long)(k & 255) << 8)
         | ((unsigned long long)(clump & 63) << 1)
         | (unsigned long long)(pod & 1);
}
static unsigned long long tib3d_key(const Tib3dInst& in)
{ return tib3d_key(in.cx, in.cy, in.k, in.clump, in.pod); }

float tib3d_growth(const Tib3dInst& in);
extern std::vector<Tib3dInst> g_tib3dInst;
extern unsigned g_tib3dSig;
extern bool     g_tib3dSigOk;

unsigned tib3d_signature(void);

extern std::vector<Tib3dInst> g_tib3dWant;   /* scratch, kept to avoid reallocating */

void tib3d_merge(void);

void tib3d_rebuild_rings(void);

void tib3d_rebuild(void);

/* The batch. Client vertex arrays rather than immediate mode because a field on
   screen is tens of thousands of triangles and glVertex3f per corner is three
   calls a vertex; glDrawElements is GL 1.1 and needs nothing a Voodoo 2 lacks.
   Indices are 16-bit and the batch flushes before it could overrun them, so no
   GL_UNSIGNED_INT element type is asked for anywhere. */
extern std::vector<float>          g_tib3dPos, g_tib3dUV;
extern std::vector<unsigned char>  g_tib3dCol;    /* pass 2: sun and ground shade   */
extern std::vector<unsigned char>  g_tib3dGlow;   /* pass 3: how hard it burns       */
extern std::vector<unsigned short> g_tib3dIdx;

void tib3d_flush(bool glowPass);

float tib3d_pulse(unsigned seed);

void tib3d_ensure(void);

void draw_tiberium_contact(void);

void draw_tiberium_ground(void);

extern const char* TREE_VS;

extern const char* TREE_FS;

std::string tree_nrm_fs(void);

extern GLuint g_treeNrmProg;
extern int    g_treeNrmTried;

extern GLuint g_treeProg;
extern int    g_treeProgTried;

/* EVERY SHADER PARAMETER THE TWO TREE PROGRAMS ARE GIVEN, by number rather than by
   name. The trees and the scattered foliage set thousands of these a frame between
   them, and each one used to be found through an ordered map keyed on the program and
   the name, which a sampled profile put at about 0.4 ms of a frame on its own. Each
   program now resolves the whole list once, right after it links, into a flat array
   indexed by these numbers. One list builds both the numbers and the names, so the two
   cannot drift apart. */
#define TFX_NAMES(X) \
    X(uOrigin) X(uScale) X(uYawC) X(uYawS) X(uWind) X(uLean) X(uFlutter) X(uTime) \
    X(uPhase) X(uBone) X(uAnim) X(uRigWind) X(uFol) X(uRock) X(uRot) X(uCrush) \
    X(uCrushSize) X(uAtlas) X(uAtlasN) X(uBark) X(uBarkN) X(uSun) X(uSecondSun) X(uSecondSunOn) X(uSecondSunCol) X(uCam) X(uSunCol) \
    X(uSkyCol) X(uGndCol) X(uCut) X(uBurn) X(uAOAmt) X(uTrans) X(uSheen) X(uAmb) \
    X(uLightSplit) X(uShroud) X(uWrap) X(uAoFloor) X(uAoGamma) X(uAoDirect) X(uObjectShadowFill) X(uGain) X(uNormAlpha) X(uStone) \
    X(uBounceMap) X(uBounceOn) X(uBounceXf) X(uBounceK)
enum TfxName {
#define TFX_ENUM(n) TFX_##n,
    TFX_NAMES(TFX_ENUM)
#undef TFX_ENUM
    TFX_COUNT
};
extern const char* const g_tfxName[TFX_COUNT];
extern GLint g_treeLoc[TFX_COUNT], g_treeNrmLoc[TFX_COUNT];

static void tfx_resolve(GLuint p, GLint* loc)
{
    for (int i = 0; i < TFX_COUNT; i++)
        loc[i] = p ? fx_glGetUniformLocation(p, g_tfxName[i]) : -1;
}

GLuint tree3d_link(const char* fs_src, const char* label);

GLuint tree3d_prog(void);

GLuint tree3d_nrm_prog(void);

/* A shader parameter's location, from the program's own table. Both tree programs are
   linked once and never deleted, so a table filled at link time cannot go stale. Any
   other program is asked by name every time: correct, only slower, and nothing passes
   one today. */
static inline GLint tfx_loc(GLuint p, TfxName n)
{
    if (p && p == g_treeProg)    return g_treeLoc[n];
    if (p && p == g_treeNrmProg) return g_treeNrmLoc[n];
    return fx_glGetUniformLocation(p, g_tfxName[n]);
}
static inline void tfx_set1i(GLuint p, TfxName n, int v)
{ const GLint l = tfx_loc(p, n); if (l >= 0) fx_glUniform1i(l, v); }
static inline void tfx_set1f(GLuint p, TfxName n, float v)
{ const GLint l = tfx_loc(p, n); if (l >= 0) fx_glUniform1f(l, v); }
static inline void tfx_set2f(GLuint p, TfxName n, float a, float b)
{ const GLint l = tfx_loc(p, n); if (l >= 0) fx_glUniform2f(l, a, b); }
static inline void tfx_set3f(GLuint p, TfxName n, float a, float b, float c)
{ const GLint l = tfx_loc(p, n); if (l >= 0) fx_glUniform3f(l, a, b, c); }
static inline void tfx_set4fv(GLuint p, TfxName n, int count, const float* v)
{ const GLint l = tfx_loc(p, n); if (l >= 0) fx_glUniform4fv(l, count, v); }

/* Current Enhanced trees are drawn through the remastered terrain models. */
static bool eterr_tree_claims(const SimObject& o);
static bool eterr_tree_draw(const SimObject& o, int pass);
/* A tree clump with a model of its own is drawn whole (ebld_terr.h). */
static bool eterr_clump_whole(const SimObject& o);
static int eterr_clump_mesh(const SimObject& o);
bool clump_draw_whole(const SimObject& o, int pass);
extern bool g_clumpWholeDrawn;   /* the lit pass drew that clump's model */
/* Shared foliage programs invalidate pass constants between render passes. */
extern bool g_tree3dPassSet;
static void tree3d_pass_reset(void) { g_tree3dPassSet = false; }

/* The client arrays both passes read, and the teardown that puts them back. */
/* ---- THE TREES IN GPU MEMORY ---------------------------------------------------------
   Measured on SCG22EA zoomed out: 12 ms of a 36 ms frame went to the trees, and three
   quarters of that was inside the driver's client-array draw (glDrawElements_IMM_Exec in
   a sampled profile): every tree was drawn from arrays in ordinary memory, so each draw,
   in each of the four passes that draw trees (the lit cutout, the ground normals, the
   sun map and the water's reflection), copied the whole model to the GPU again. The cost
   did not change with the resolution, which is what said it was the copy and not the
   pixels. Each model now goes into one vertex buffer and one index buffer the first time
   it is drawn and is drawn from there; the rest of the tree's time was the shader
   parameters looked up by name on every draw, which tfx_loc now remembers. */
struct TreeGpuVert { float p[3], n[3], uv[2]; unsigned char c[4]; short sk[4]; };

bool tree3d_gpu_ensure(const Tree3dModel& m);

void tree3d_gpu_release(std::vector<Tree3dModel>& models);

/* The draw call itself: from the buffers when the model has them, and from the model's
   own index array when it does not, which is what tree3d_arrays_on pointed the client
   arrays at in that case. The fallback used to call this function again instead, which
   never returns on a driver without buffer objects. */
static void tree3d_draw_elements(const Tree3dModel& m)
{
    if (m.ibo) glDrawElements(GL_TRIANGLES, (GLsizei)m.idx.size(), GL_UNSIGNED_INT, (const void*)0);
    else       glDrawElements(GL_TRIANGLES, (GLsizei)m.idx.size(), GL_UNSIGNED_INT, &m.idx[0]);
}

void tree3d_arrays_on(const Tree3dModel& m);

void tree3d_arrays_off(void);

/* EVERY TREE'S NORMAL, INTO THE BUFFER THE LIGHT PASS PREFERS. Called from the ground
   normal pass, which has the scene depth attached, depth writes off and a polygon offset
   already set, so this only has to draw the same geometry and write the foliage state. */
struct ClumpDef;
static const ClumpDef* clump_def(const char* type);
static int clump_def_count(const ClumpDef* cd);
static SimObject clump_part_n(const SimObject& o, const ClumpDef* cd, int c);
/* ON BY DEFAULT since the first online playtest: an invisible obstacle the cursor
   refuses with nothing drawn on it was reported by three players in one evening, and
   the console-faithful nothing had stood since the proof at the CLUMPS table. The
   composition is a deliberate departure from the cartridge, registered as such.
   --noclumptrees is the console's own picture, kept for comparison. Defined here, above
   the tree passes, because the ground-normals pass reads it. */
extern bool g_clumpTrees;

void fprof_mark(const char* name);   /* the frame profiler, with draw_frame */

void tib3d_upload_ranges(std::vector<std::pair<size_t, size_t> >& ranges,
                                size_t stride, const unsigned char* base);

/* THE FLOW PASS's state, a version 3 pack only. The flow tile is drawn through the sheet's
   own texture coordinates, which run along each shard (its facets are unrolled with v from
   root to tip), scaled by the texture matrix so the tile repeats many times across the
   sheet and scrolled along v on the engine clock, so the streaks rise through every shard;
   each clump's whole-number v offset (its phase) shifts its streaks, and the tile's own
   pulses (a bright head, a long tail) are the gentle pulse. Added (GL_ONE, GL_ONE). Fixed
   function only: a texture matrix scroll, Tier 1 safe. */
/* True on the temperate theater, where the mounds take TIB3D_TEMPERATE_*. */
static bool tib3d_temperate(void)
{
    return !strcmp(g_pack.theater, "TEMPERAT");
}

void tib3d_ground_rgb(int cx, int cy, float vis, unsigned char out[3]);

void tib3d_skirt_begin(void);
static void tib3d_skirt_end(void)
{
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
}

void tib3d_flow_begin(void);
void tib3d_flow_end(void);

extern void (*g_tibGpuReset)(void);
void draw_tiberium_solid(void);

struct MarkCull;   /* eyes_tiberium.cpp */
void bibenh_cells(const std::vector<SmudgeCell>& cells, const MarkCull* cull, int b, bool shaded, float du, float dv, int wc, int hc);

bool bibenh_rect(const std::vector<SmudgeCell>& cells, const GLint vp[4], int r[4]);

/* `bibdump arm`: read the aprons' rectangle back as float RGB, before the draw and
   after it, and measure the pixels it changed. */
static void bibenh_probe(const int r[4], std::vector<float>& px)
{
    px.resize((size_t)r[2] * r[3] * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(r[0], r[1], r[2], r[3], GL_RGB, GL_FLOAT, &px[0]);
}

void draw_bibenh(const BibEnhTheater* be, const std::vector<SmudgeCell>& cells = g_smudges,
                        bool painted = false);

bool smudge_cell_covered(const SmudgeCell& sc);

void decalenh_cell(int cx, int cy, float u0, float v0, float u1, float v1,
                          float s00, float s10, float s11, float s01);

void draw_decalenh(const DecalEnhTheater* de, const std::vector<SmudgeCell>& cells = g_smudges,
                          bool snow = false, bool cover = true);

void draw_smudges(void);

/* Facing -> the sine/cosine pair that spins a model about the vertical axis.
   The engine's DirType is 0 = north, 64 = east, 128 = south, 192 = west, clockwise, and
   world space is x = east, z = south, so north is -z. A model authored pointing north must
   turn by -facing to point at `face`. face < 0 means "the sim has no facing for this", which
   is every non-techno, and leaves the model unrotated.

   NOTE: the authored-forward correction is NOT in here any more. draw_facing() folds the
   per-type model_face_bias() into the facing it hands out, so every caller (draw, boxes,
   centroid, picking) sees one consistent number. */
static void facing_rot(float face, float* s, float* c)
{
    if (face < 0) { *s = 0.0f; *c = 1.0f; return; }
    const float a = -((float)face) * (2.0f * (float)M_PI / 256.0f);
    *s = sinf(a);
    *c = cosf(a);
}

/* One mesh instance. `pass` selects which triangle class to emit so the whole scene can be
   drawn in the right order without re-sorting per object.

   The yaw is applied per-vertex on the CPU rather than through glRotatef, because the Glide
   port has no matrix stack to push: there, every glBegin block becomes grDrawTriangle with a
   hand-built transform, and this is that transform.

   turyaw: extra yaw, DirType units, applied to TURRET parts only, rotating them about
   their own mount pivot BEFORE the hull yaw. For a unit this is (tface - face): the hull
   keeps the movement heading while the turret tracks the target. 0 = turret centred,
   nothing moves. rotor: same idea for ROTOR parts, an angle in radians (a deterministic
   function of the engine frame, never wall clock, so --shot stays reproducible). */
/* house: a LIVERY SLOT, not a side. 0 = the base textures and 1 = the sand-table
   variants where the pack carries them, which is the renderer's copy of the cartridge's
   own TLUT selector (resident RAM 0x80055d08): HOUSE_GOOD loads the table at 0x98F30,
   everyone else the one at 0x99130. Slots 2..7 are the six extra player colours built at
   mission boot out of the difference between those two decodes; see the team-colour
   block by mesh_house for how, and for why slots 0 and 1 keep their old numbers.

   build_frac: how much of the mesh exists. 1.0 draws everything; anything less
   draws only the first ceil(frac * ntris) triangles, in pack order -- which is the
   display list's own order, part by part -- so a constructing building assembles
   SECTION BY SECTION exactly as the console shows it (proven against the project owner's video
   of the real cart: pieces pop in one by one over the ~5 s buildup, and a sold
   building sheds them in reverse). */
/* whiten_packed: draw any vertex whose colour slot actually holds a PACKED UNIT NORMAL
   as white instead. A display list that never issues G_GEOMETRYMODE G_SHADE inherits the
   scene's G_LIGHTING, and under lighting that byte triple is a normal, not a colour --
   the bakery already flattens whole meshes like that to white (bake5.py
   flatten_lit_meshes; the DRAGON body and the four BARBWIRE lists), but its rule is
   per-MESH and misses a mesh that is only PARTLY packed normals. Ten of the fourteen
   cursor models are exactly that: their y=0 ground marker (and the hexagon wedges of
   CUR04/CUR08) carry (0,+-127,0) and would otherwise draw GREEN. The test is the
   bakery's own, verbatim: exactly one channel at unit length, the other two at zero. */
static inline bool packed_normal_colour(unsigned char r, unsigned char g, unsigned char b)
{
    const int unit = (r >= 126 && r <= 130) + (g >= 126 && g <= 130) + (b >= 126 && b <= 130);
    const int zero = (r <= 2) + (g <= 2) + (b <= 2);
    return unit == 1 && zero == 2;
}

/* ---- the console's vehicle "weight" ------------------------------------------------
   the project owner: "vehicles on the N64 have real weight and physics; you can see them slowly
   bouncing up and down as they move over terrain and turn."

   It is not suspension, not a spring, and not terrain-derived. Draw-command flag bit
   0x100 (consumer at ROM 0x4D044 / 0x4D0C0; vehicles reach it because RAM 0x80013C68
   issues flags 0x180) makes the console add, before the matrix is built:

       pitchX += A * sinf(worldZ * B / 256)
       rollZ  += C * sinf(worldX * D / 256)

   with A = C = 0.1 rad (RAM 0x80097A38 / 0x80097A34) and B = D = 6.0 (RAM 0x80097A30 /
   0x80097A2C). worldX/worldZ are the object's own position in the cartridge's
   256-units-per-cell space, so the argument is simply 6.0 * (position in cells): a FIXED
   WASHBOARD FIELD standing in the world, amplitude 5.73 degrees, period 2*pi/6 = 1.047
   cells. Drive one cell and the hull rolls through a full cycle; park, and it sits at
   whatever angle that spot dictates. That is why it reads as weight and not as a jiggle.

   Model id 0x27, the gunboat, takes its own arm at ROM 0x4D04C: no pitch at all
   (amplitude 0.0, RAM 0x80097A48) and roll 0.07 rad at 1.6 (RAM 0x80097A44 /
   0x80097A3C), which is a 3.9-cell, 4-degree ocean swell.

   Being a pure function of position it costs the determinism gates nothing.
   Console order, read off the guMtxCatF chain at ROM 0x7C434: scale, yaw about Y, then
   world X by ax, then world Z by az, then translate. */

/* THE SWELL UNDER A REMASTERED SHIP. Where the remastered vehicles are drawn, a ship sits
   down in the water and the sea moves it the whole time, parked or sailing: a heave, a
   roll and a pitch, each a pair of slow waves on the animation clock (ticks, fractional
   between them, so two --shot runs agree). The phase of each wave is taken from where the
   ship is on the map, so ships side by side do not bob in step, and one under way sails
   through the swell. The cartridge's own ship arm (the position-only roll below) stays
   where the cartridge's models are drawn.

   The waves are slow against a ship's length on purpose: a deck rider stands a third of a
   cell from its carrier's anchor and takes its own position's swell, which must not
   differ from the hull's by anything visible. Periods are seconds of game time at the
   engine's 15 ticks a second. */
static bool evhc_rule_now(void);
static bool ship_swell_on(void) { return evhc_rule_now(); }
/* how far a ship's waterline sits under the anchor the engine gives it, in cells: the
   lowest part of the hull is under the surface and the boot-top line at it */
static const float SHIP_DRAFT = 0.03f;
static float ship_swell_t(void) { return engine_time() * (6.2831853f / 15.0f); }
static void ship_swell_lean(float cx, float cz, float* ax, float* az)
{
    const float t = ship_swell_t();
    const float p = 0.55f * cx + 0.35f * cz, q = 0.30f * cx - 0.50f * cz;
    *az = 0.045f * sinf(t / 5.3f + p) + 0.012f * sinf(t / 2.1f + 1.7f + q);
    *ax = 0.022f * sinf(t / 6.7f + q + 0.8f) + 0.008f * sinf(t / 2.6f + p);
}
static float ship_swell_heave(float cx, float cz)
{
    const float t = ship_swell_t();
    const float p = 0.55f * cx + 0.35f * cz, q = 0.30f * cx - 0.50f * cz;
    return 0.011f * sinf(t / 3.7f + p + q) + 0.004f * sinf(t / 1.9f + 2.3f - p);
}

void mesh_wobble(int mode, float cx, float cz, float* ax, float* az);

/* ONE height sample per mesh is wrong for anything that reaches past its own cell, and
   walls are the case that proves it. A wall piece overhangs its cell by about an eighth on
   each connecting side, so on a slope its overhanging end is drawn at ITS OWN cell's
   height rather than at the height of the ground it is actually over. That end then floats
   -- and because the camera is pitched about 48 degrees, higher is NEARER in view space,
   so the floating end wins the depth test against the piece that is genuinely in front.

   That is exactly what the project owner photographed on 18 Aug: the wall at cell 48,54 drawing over the
   one at 48,55, which is nearer the camera. Measured with the `height` script command added
   the same day: 48,54 sits at -0.086 and 48,55 at -0.297, a fifth of a cell apart, and the
   northern piece's south arm reaches 0.59 of a cell into the southern cell while carrying
   its own cell's height. The depth buffer was behaving perfectly the whole time.

   Sampling the heightfield per VERTEX puts every end on the ground it is over. It costs a
   bilinear lookup per vertex, which is why it is opt-in rather than the default; the
   objects that fit inside their own cell do not need it. Same fix the selection brackets
   took when the project owner reported them floating "up in the sky" on hilly ground -- and it also
   closes remainder (c) of the wall entry in known-gap notes, which described the floating
   ends without connecting them to the occlusion. */
extern bool g_meshGroundPerVertex;

/* THE ANCHOR WITNESS. draw_mesh writes the three numbers it was ACTUALLY handed for
   the model it is about to emit: the cell-space x and z of the anchor, and the world
   y that anchor resolves to once the terrain height and the caller's lift are both in.
   Nothing in play reads them; the crate dump does, and that is the point. A gate that
   RECOMPUTES a placement beside the draw can be green while the draw is wrong, which
   is exactly what happened once already: a crate gate passed with draw_mesh handed a
   half-cell lift, because the picture leg's window was generous enough to swallow it
   and no leg anywhere asked where the model had been put. Reading the number out of
   draw_mesh itself is what makes the position assertable at all. Three stores per
   call, overwritten by the next one. */
extern float g_meshAnchorX, g_meshAnchorZ, g_meshAnchorY;
/* THE YAW WITNESS, and it exists for the same reason the anchor witness above it does,
   applied to the one quantity an ANIMATION gate has to read. A gate that recomputes the
   facing it expects, beside the draw, is green whether or not the draw turned anything:
   a build with the spin deleted and a build with the spin reversed both pass such a gate,
   and both of those mutants have been built and measured. So the number asserted has to
   come out of draw_mesh itself.
   `face` is the DirType it was handed; s and c are what facing_rot MADE of it, taken
   after the call, so a change that stops spending the facing moves them even if it leaves
   the argument alone. Three stores per call, overwritten by the next one, exactly as the
   anchor is. */
extern int   g_meshFace;
extern float g_meshYawS, g_meshYawC;
/* THE LEAN WITNESS, for the same reason again: the two lean angles (radians, about world X
   and world Z) mesh_wobble gave the last draw that reached the lean, so a gate can read
   whether a ship's roll changes as it sails out of the draw rather than out of a copy of
   the formula. Written after the empty-pass return below, so only a draw that emitted
   triangles leaves it. Nothing in play reads it. */
extern float g_meshWobX, g_meshWobZ;

/* THE CONSTRUCTION YARD'S COOLING FANS. the project owner sent console capture on 18 Aug showing the
   two vent grilles spinning; an earlier RE pass had concluded they do not move and called
   that ground burnt. The earlier pass was wrong, and the video is the correction. What is
   true from that pass: the fans are NOT scene-graph animation -- the FACT mesh's two
   grille triangles carry no rotation track and there are no BEEFED02 nodes. So the console
   spins the TEXTURE, not the geometry, which is why rotating the grille's UV about its
   centre under a fixed triangle reproduces it and rotating the triangle itself does not
   (that reads as a flapping blade -- tested). g_fanTex is the pack-local grille texture,
   resolved once from the FACT mesh's own geometry (the up-facing triangles); g_fanAngle
   advances with the engine frame. NOT a decode of the console's exact clock -- a
   reproduction of the observed behaviour -- so the rate is ours and labelled as ours. */
extern int   g_fanTex;      /* the active fan grille texture, -1 = no spin */
extern float g_fanAngle;

size_t build_tri_limit(const PackMesh& mesh, size_t ntris, float frac);

float mesh_xz_reach(const PackMesh& m);

bool mesh_shroud_clear(const PackMesh& m, float cx, float cz);

bool mesh_shroud_sig(const PackMesh& m, float cx, float cz, uint64_t* sig);

static bool perf_trace_enabled();  /* optional telemetry, defined after world types */
static bool perf_trace_frame_active();
#include "mesh_batch.h"
#include "mesh_prepared_draw.h"
#include "mesh_depth_direct.h"

bool mesh_wind_direct_positions(const PackMesh& mesh,size_t first,size_t last,int pass,
        size_t count,float cx,float cz,float rc,float rs,float ground,float ylift,
        float swayLean,float swayA1,float swayB1,float swayA2,float swayB2,
        const float* extraMat,float* low,float* high);

/* Exact immutable wind-input preparation. */
struct MeshWindUniqueInput {
    float position[3], phase[4];
    unsigned char weights[2], weighted, phased;
};
static_assert(sizeof(MeshWindUniqueInput)==32,"wind input key must have no padding");
struct MeshWindUniquePrepared {
    std::vector<MeshWindUniqueInput> unique;
    std::vector<uint32_t> corners;
};
extern std::vector<float> g_meshWindUniqueUpload;

size_t mesh_wind_unique_hash(const MeshWindUniqueInput& input);

bool mesh_wind_unique_prepare(const PackMesh& mesh,size_t first,size_t last,int pass,
                                     size_t count,MeshWindUniquePrepared& output);

bool mesh_wind_unique_positions(const MeshWindUniquePrepared& prepared,size_t count,
        float cx,float cz,float rc,float rs,float ground,float ylift,
        float swayLean,float swayA1,float swayB1,float swayA2,float swayB2,
        const float* extraMat,float* low,float* high);

/* Source preparation is shared across instances; transformed positions remain
   draw-local. Four-way sets bound lookup work and the fixed table allocates no
   map nodes. Retained capacity is capped globally, not just per source. */
struct MeshWindUniqueKey { uint64_t value[14]; };
struct MeshWindUniqueEntry {
    MeshWindUniqueKey key={};
    MeshWindUniquePrepared prepared;
    size_t bytes=0;
    uint64_t used=0;
    bool valid=false;
};
extern MeshWindUniqueEntry g_meshWindUniqueCache[128];
extern size_t g_meshWindUniqueBytes,g_meshWindUniqueEntries;
extern unsigned g_meshWindUniqueGeneration;
extern uint64_t g_meshWindUniqueClock;
extern int g_meshWindUniqueActive;
extern unsigned long long g_meshWindUniqueCalls,g_meshWindUniqueOff,
    g_meshWindUniqueLinearCalls,g_meshWindUniqueFastCalls,
    g_meshWindUniqueDraws,g_meshWindUniqueCorners,g_meshWindUniqueInputs,
    g_meshWindUniqueHits,g_meshWindUniqueMisses,g_meshWindUniqueBuilds,g_meshWindUniqueFallbacks,
    g_meshWindUniqueVerified,g_meshWindUniqueMismatches,g_meshWindUniqueEvictions,
    g_meshWindUniqueClears;

static bool mesh_wind_unique_enabled()
{
    if(g_meshWindUniqueActive<0)
        g_meshWindUniqueActive=mesh_perf_switch("OPENCNC3D_MESH_WIND_UNIQUE")?1:0;
    return g_meshWindUniqueActive!=0;
}

inline bool mesh_wind_unique_verify_enabled()
{
    static const bool enabled=[]() {
        const char* value=getenv("OPENCNC3D_MESH_WIND_UNIQUE_VERIFY");
        return value&&!strcmp(value,"1");
    }();
    return enabled;
}

static void mesh_wind_gpu_release();   /* the card's copies of these sources (mesh_wind_gpu.h) */

static void mesh_wind_unique_evict(MeshWindUniqueEntry& entry)
{
    if(!entry.valid)return;
    g_meshWindUniqueBytes-=entry.bytes;--g_meshWindUniqueEntries;
    entry=MeshWindUniqueEntry();++g_meshWindUniqueEvictions;
}

const MeshWindUniquePrepared* mesh_wind_unique_source(const PackMesh& mesh,
        size_t first,size_t last,int pass,size_t count);

bool mesh_wind_positions_prepared(const PackMesh& mesh,size_t first,size_t last,int pass,
        size_t count,float cx,float cz,float rc,float rs,float ground,float ylift,
        float swayLean,float swayA1,float swayB1,float swayA2,float swayB2,
        const float* extraMat,float* low,float* high);

void mesh_wind_unique_dump();

/* The same poses made by the card instead (OPENCNC3D_MESH_WIND_GPU). */
#include "mesh_wind_gpu.h"

bool mesh_wind_direct_verify(const MeshBatch& output,const MeshBatchEntry& attributes,
                                    const float* low,const float* high);

bool mesh_bake_share_verify(const MeshBatch& output,const MeshBatchEntry& attributes,
                                   const MeshGeometryPose& geometry);

bool mesh_wind_depth_verify(const MeshBatch& output,const float* low,const float* high);

bool mesh_sway_draw(const PackMesh& mesh, size_t triFirst, int pass);

bool mesh_source_outside(const PackMesh& mesh,float cx,float cz,
        float ground,float ylift,float rc,float rs,const float* extra,
        bool wob,float wsx,float wcx,float wsz,float wcz,float* lo,float* hi,
        const float* sourceLo=NULL,const float* sourceHi=NULL);
#include "mesh_direct_glow.h"

/* THE SCREEN DOOR WHERE NOTHING BUT FIXED FUNCTION DRAWS. A cloaking vehicle under the
   light pass is drawn on its share of the screen's pixels (CloakScreen, the pattern in
   CLOAK_DOOR_GLSL). The passes that draw it under a program of their own take the
   pattern in that program; the colour passes, the sun's casters and a Rally's ghost draw
   it with no program at all, so for the length of its draw this one stands in for fixed
   function there: texture unit 0 times the vertex colour (GL_MODULATE), twice that on
   the runs draw_mesh draws doubled (GL_COMBINE with GL_RGB_SCALE 2), the vertex colour
   alone where the texture is off, and the pattern. The alpha test and the blend are left
   to the pass, as they are, since both act on what a program writes as well. Bound,
   draw_mesh takes its immediate path (the batched one replays state this program would
   not hear about) and tells it each run's texture and doubling. */
extern GLuint g_cloakDoorProg;
extern bool   g_cloakDoorTried;
extern bool   g_cloakDoorMesh;     /* the stand-in is bound for a draw */
static void cloak_door_textured(bool on)
{
    if (g_cloakDoorMesh) fx_set1i(g_cloakDoorProg, "uTextured", on ? 1 : 0);
}
static void cloak_door_scale(float scale)
{
    if (g_cloakDoorMesh) fx_set1f(g_cloakDoorProg, "uTextureScale", scale);
}
GLuint cloak_door_prog(void);

extern unsigned long long g_meshNormalUnshadedLoops, g_meshNormalUnshadedPrepared;
/* WHICH MODELS ARE BUILT ON THE CPU INSTEAD OF COMING FROM A CACHE, opt in
   (OPENCNC3D_MESH_MISSLOG=1). A draw that finds no kept, per-frame or glow entry walks its
   triangles on the CPU and sends them to the card again; on a large base that happens a
   few hundred times a frame even while nothing moves, and the totals in MESHPERF cannot
   say which model is doing it. Each such draw is counted under its model's name, its pass
   and which caching route it was eligible for; meshperfdump prints the largest counts as
   MESHMISS lines and starts over. Off, it costs one cached flag test per draw. */
extern int g_meshMissLog;
struct MeshMissRow { unsigned long long n = 0; std::set<size_t> keys; std::set<std::pair<float,float> > uv;
                     std::set<int> alpha; std::set<float> fill; std::set<size_t> mat; };
extern std::map<std::string, MeshMissRow>* g_meshMissCounts;
void mesh_miss_note(const char* name, int pass, bool stable, bool placedStill,
                           bool frameCache, bool glowKeep, bool batch, const MeshKey& key,
                           const float* extraMat);
void mesh_miss_dump(void);

void draw_mesh(int mi, float cx, float cz, float face, int pass,
                      float turyaw = 0.0f, float rotor = 0.0f, int house = 0,
                      float build_frac = 1.0f, float ylift = 0.0f,
                      bool whiten_packed = false, int wobble = WOBBLE_NONE,
                      float animT = -1.0f, const float* extraMat = NULL,
                      size_t triFirst = 0, size_t triLast = 0, bool propScaleApplied = false);

/* The shatter pool draws PIECES of a mesh through draw_mesh above, so it lands here,
   immediately after it. Being a header it needs no entry in tools/win/sources.sh -- but
   that does NOT mean it cannot break the Windows half, which is what this comment used to
   claim. build-win.sh compiles cnc_eyes.cpp and therefore compiles this header with it.
   Measured: it cross-compiles clean under x86_64-w64-mingw32-g++ with build-win.sh's
   own flags. That is a measurement, not a property of being a header.
   AND IT IS A WEAKER FACT THAN IT LOOKS. tools/win/build-win.sh is the WINDOWS 11 build:
   it links -lSDL2 and -lopengl32 (:128) and never passes -DWIN9X=ON, the only WIN9X in
   the tree being brain/vanilla/CMakeLists.txt:29, default OFF. So a green cross-compile
   is evidence about desktop Windows through SDL2 and opengl32 and says NOTHING about
   Glide, fixed function, no matrix stack or 640x480x16. The Tier 1 answer for this
   feature is the docs/tier1-gap.md row, not this compile. */
bool local_viewport_box(const float lo[3],const float hi[3]);
static void destruction_view_refresh();
#include "building_destruction_budget.h"
#include "vehicle_destruction_budget.h"
#include "shatter_mod.h"
/* The sky the authored art set is lit by, before the art set itself: it holds no
   geometry and draws nothing, and the model shader needs its uniforms. */
#include "sky3d_mod.h"
/* The buildings' and vehicles' material model reads that same sky in the light pass. */
#include "pbr_mod.h"
/* The authored art set, immediately after the pack path it stands in for: it reads
   the same MODEL_SCALE, the same facing rotation and the same wobble, and putting it
   anywhere else would mean restating one of them. */
#include "model3d_mod.h"
/* The Unity explosion, replayed. Experimental art only; see its header. */
static void vehicle_mg_fx_queue(const EfxFire& f);
#include "unityvfx_mod.h"
/* Shared world-detail placement asks RA's native map, defined after its terrain loader. */
int ra3d_detail_cell(int x,int y,int* slot);
static float ra3d_detail_texels(void);
static bool ra3d_detail_plants(void);
static const char* ra3d_detail_rock_theater(void);
#include "mottle_mod.h"
#include "foliage3d_mod.h"

/* ---------------------------------------------------------------------------------- *
 *  Walls (SBAG / CYCL / BRIK / BARB / WOOD)
 *
 *  The engine keeps walls as terrain OVERLAY cells, so they never reach g_objects; they
 *  arrive as WALL| lines and draw per cell, like tiberium. Unlike tiberium they have
 *  HEIGHT (a brick wall is 0.43 of a cell tall), so they are shroud-culled the way
 *  OBJECTS are, not the way flat decals are: a decal can hide under the shroud blanket,
 *  a wall would poke straight through it. They stand on the PK9 heightfield through
 *  draw_mesh's own terrain_y lift, sampled once at the cell centre.
 *
 *  The wall meshes themselves carry NO mode-2 (shadow) triangles at all -- measured
 *  across every slot. The cartridge ships SEPARATE shadow model sets instead, which is
 *  why the shadow half is an explicit second draw rather than a pass filter.
 * ---------------------------------------------------------------------------------- */
enum { WALLPASS_SHADOW = 0, WALLPASS_OPAQUE = 1, WALLPASS_CUTOUT = 2 };

struct WallArt {
    int body[4];     /* straight, L, T, cross                                  */
    int dmgd[4];     /* damaged set (BRIK only on the cartridge), else -1       */
    int sha4[4];     /* rotatable shadow four-set (SBAG, BRIK), else -1         */
    int sha11[11];   /* unrotated eleven-piece shadow set (CYCL, WOOD), else -1 */
};
extern WallArt g_wallArt[5];
extern bool g_wallArtReady;
extern bool g_wallArtUsable;
extern const char* const WALL_NAME[5];

static int wall_mesh_named(const char* key)
{
    std::map<std::string, PackType>::iterator it = g_pack.type.find(key);
    if (it == g_pack.type.end() || it->second.conf < 1)
        return -1;
    return it->second.mesh;
}

void wall_art_init(void);

#endif /* EYES_DECL_WORLD_H */
