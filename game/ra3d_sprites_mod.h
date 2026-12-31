/* =====================================================================================
 *  ra3d_sprites_mod.h -- Red Alert in the 3D modes: its own sprites, on the 3D ground.
 *
 *  Tiberian Dawn's 3D modes draw the cartridge's models (and the remastered ones) by
 *  object type. Red Alert has neither, and Tiberian Dawn's look-alikes are the wrong art:
 *  its jeep is not the Ranger and its minigunner is not the Allied rifleman, and every
 *  Red Alert building without a Tiberian Dawn namesake fell back to a pale box. So under
 *  Red Alert, outside Classic, the model passes stand down and every object is drawn as
 *  the very sprite Classic draws -- the engine's own draw record (asset, frame, remap,
 *  sort order, from GAME_STATE_LAYERS and GAME_STATE_DYNAMIC_MAP, exactly what
 *  dos2d_scene reads), stood in the 3D world:
 *
 *    - an object is a card facing the camera (the infantry billboards' own basis,
 *      g_bbRight and g_bbUp), its centre at the object's point on the 3D ground. The 2D
 *      game centres every one of these sprites on the object's coordinate, and the art
 *      is drawn from about the camera's own three-quarter view, so the card reproduces
 *      the Classic picture at the object's place and height on the relief;
 *    - an overlay that lies on the ground (ore, gems, a smudge) is a decal draped over
 *      the terrain's four corner heights; a wall or a fence (the sellable overlays)
 *      stands up like an object;
 *    - the engine's animations (explosions, the move flash, muzzle fire) are cards too,
 *      a ground animation lying flat.
 *
 *  Cards retain the engine's painter order with depth testing against the ground and
 *  imported solid buildings. The shroud follows this pass.
 *
 *  This is a first pass: the sprites keep the 1995 game's pixel art and its eight or
 *  thirty-two facings. 3D models replace them type by type as they are made.
 * ===================================================================================== */
#pragma once

extern bool g_ra3dSprites;   /* this frame: Red Alert, drawn in a 3D mode */
extern int  g_ra3dCards, g_ra3dDecals, g_ra3dMissing;
extern int  g_ra3dModelRoots, g_ra3dModelSubs, g_ra3dFallbackBuildings;
/* The vehicle tuning mask replays the exact upright cards the colour frame drew,
   in their painter order. Non-vehicle cards erase any vehicle beneath their opaque
   texels. This separate mask leaves the cards' inherited ground lighting intact. */
struct Ra3dVehicleMaskCard { GLuint tex; float uv[4], v[4][3]; bool vehicle, tree; };
extern std::vector<Ra3dVehicleMaskCard> g_ra3dVehicleMaskCards;
extern bool g_ra3dVehicleMaskCapture, g_ra3dVehicleMaskNext;
extern bool g_ra3dTreeMaskNext;
void ra3d_draw_vehicle_mask(void);
static bool ra3d_vehicle_type(int type)
{
    return type == UNIT || type == AIRCRAFT || type == VESSEL;
}
/* this frame: the structures going up that have a placement (ebld_place.h, the Construction
   Yard deploying out of its MCV), stood down for it, and drawn as their 1996 card anyway */
extern int  g_ra3dPlacedModels, g_ra3dPlacedCards;
/* THE TESLA COIL'S BOLT. TechnoClass::Electric_Zap draws the LITNING pieces through the
   firer's own CC_Draw_Shape(this, ...), so the layer export files every piece as a
   subobject of the coil, and a coil drawn by its imported model used to take its bolt
   away with the rest of its sprite parts. g_ra3dZapCards counts the pieces the last
   frame drew; `ra3dzap 0` leaves them out again, the old drawing, for a gate's control. */
extern int  g_ra3dZapCards;
extern int  g_ra3dOreDecals, g_ra3dMineCards;   /* the last frame's 1996 ore decals, mine cards */
extern bool g_ra3dZapOff;
extern int  g_ra3dAnimCards;   /* the last frame's engine anims drawn as 1996 cards */
/* and their names, ground and air alike, for the effects' gate (efxmdump) */
extern std::string g_ra3dAnimCardNames;
extern int  g_ra3dBulletsLifted;   /* and its projectiles stood at their own height */
/* The terrain objects (trees, the ore mine) the last frame stood, for ra3dprobe: the
   engine's cell, its draw flags, the sprite's size and where the card's centre went. A
   tree drawn as its reused model (ebld_terr.h) is recorded too, with where its card would
   have gone, model set and the point the model stands on (mx, mz). */
struct Ra3dTerrainRec { char type[16]; int cellX, cellY, flags, w, h; float cx, cz; bool topLeft;
                        bool model; float mx, mz; };
extern std::vector<Ra3dTerrainRec> g_ra3dTerrainRecs;
extern bool g_ra3dCentreAll;
extern int g_ra3dTreeModels;   /* the last frame's trees drawn as their models */
/* the last frame's units and aircraft whose cards stood down for their remastered models
   (evhc_mod.h), and the parts of their pictures (turrets, rotors, shadows) with them */
extern int g_ra3dVehicleModels, g_ra3dVehicleCards;
/* The building cards the last frame stood, for footdump: the building's id, the art,
   and the card's four corners in the world (top left, top right, bottom right, bottom
   left of the picture). Only a building's own body card, not its subobjects. */
struct Ra3dCardRec {
    int id; char art[16]; float v[4][3];
    int foot, h;           /* the sprite's foot row (ra3d_foot_row) and its height */
    float cx, cz;          /* the sprite's centre on the 2D ground, in cells */
};
extern std::vector<Ra3dCardRec> g_ra3dCardRecs;
extern Ra3dCardRec* g_ra3dCardOut;   /* where ra3d_card writes the next card's corners */

/* WHERE EVERY BODY CARD STOOD ON THE LAST FRAME, for the effects that ride an object drawn
   as its card (ra3d_effects_mod.h): a muzzle flash, a burning tree's flames. Keyed as the
   sprite pass keys its bodies (the record's type and id); cx, cz is the picture's centre on
   the 2D ground, c the card's centre in the world, and the frame's billboard basis is kept
   beside them, so a point of the 2D picture can be found on the card as the pass placed it. */
struct Ra3dBodyCard { float cx, cz, c[3]; };
extern std::map<long long, Ra3dBodyCard> g_ra3dBodyCards;
extern float g_ra3dBodyR[3], g_ra3dBodyU[3];

/* HOW MUCH OF EACH CARD THE PLAYER SEES, measured by the card itself: `ra3dcardvis`
   arms the next frame, and every body card (an object's own picture, not its parts) and
   every wall is drawn under two occlusion queries, once with the depth test off and
   nothing written (every fragment its opaque texels cover) and once as drawn. The ratio
   is the share of its own picture on screen. A card sunk into the ground shows about
   half; one standing on open ground shows all of it. Read with ra3dprobe. */
#ifndef GL_SAMPLES_PASSED
#define GL_SAMPLES_PASSED 0x8914
#endif
#ifndef GL_QUERY_RESULT
#define GL_QUERY_RESULT 0x8866
#endif
struct Ra3dCardVis {
    char art[16];
    int type;              /* the record's DllObjectTypeEnum; -1 a wall or a fence */
    unsigned q[2];         /* the two queries: every fragment, and the ones drawn */
    unsigned full, seen;
};
extern std::vector<Ra3dCardVis> g_ra3dVis;
extern bool g_ra3dVisArm, g_ra3dVisNow;
extern int  g_ra3dVisNext;            /* the type of the next card to measure; -2 none */
extern void (APIENTRY *ra3d_q_gen)(GLsizei, GLuint*);
extern void (APIENTRY *ra3d_q_del)(GLsizei, const GLuint*);
extern void (APIENTRY *ra3d_q_begin)(GLenum, GLuint);
extern void (APIENTRY *ra3d_q_end)(GLenum);
extern void (APIENTRY *ra3d_q_get)(GLuint, GLenum, GLuint*);
bool ra3d_vis_ready(void);

/* WHERE A BOLT LEAVES AN IMPORTED COIL. The engine starts the bolt at the coil's
   Fire_Coord, VerticalOffset (200 leptons for TSLA, bdata.cpp) up its picture from the
   centre, which on the 2D screen is the top of the 1996 sprite. A card stood on the ground
   at that screen point lands most of a cell behind the model, where the model's own body
   hides the first pieces, so the bolt seemed to begin in mid air beyond the coil. For a coil
   drawn by its model the bolt is laid again in 3D: every piece keeps how far along the
   straight line from the source to the target it is (t) and how far it has wandered off
   that line (the engine's random walk), and stands on the 3D line from the model's crown
   (t = 0) down to the target's ground (t = 1). The target is the piece furthest from the
   source, which the walk ends within eight pixels of. */
struct Ra3dBolt {
    float sx, sz;          /* the source, on the 2D game's ground, in cells          */
    float tx, tz;          /* the target, the same way                               */
    float cx, cy, cz;      /* the model's crown in the 3D world                      */
    float far2;            /* the furthest piece's squared distance from the source  */
    float near2;           /* and the nearest's, which the probe reports             */
};
extern std::vector<Ra3dBolt> g_ra3dBolts;   /* the last frame's, for ra3dprobe */
static const float RA3D_TESLA_VOFFSET = 200.0f / 256.0f;   /* ClassTesla's VerticalOffset */
static const float RA3D_BOLT_CLEAR = 0.25f;   /* a piece's least height over the ground, cells */

void ra3d_bolt_place(const Ra3dBolt& b, float px, float pz, float* x, float* z, float* lift);

void ra3d_frame_begin(void);

void ra3d_enforce_scene(void);

bool ra3d_ore_off(void);

Dos2DShape* ra3d_shape(const char* name, int frame, int remap, bool ghost, bool flash,
                              bool shadow, float uv[4]);

void ra3d_blend(bool on);

void ra3d_card_at(const char* name, int frame, float cx, float gy, float cz,
                         int remap = -1, bool ghost = false, bool flash = false,
                         bool shadow = false);

/* An upright card centred on the ground at (cx, cz), raised by lift. */
static void ra3d_card(const char* name, int frame, float cx, float cz, int remap = -1,
                      bool ghost = false, bool flash = false, bool shadow = false,
                      float lift = 0.0f)
{
    ra3d_card_at(name, frame, cx, terrain_y(cx, cz) + lift, cz, remap, ghost, flash, shadow);
}

int ra3d_foot_row(const Dos2DShape* s, int frame);

/* WHERE A CARD STANDS. The 2D game draws a sprite flat on its 24-pixel grid, so every
   row of the picture lies over a row of the ground: the sprite's centre over the point
   the engine drew it at, its lowest drawn row (its foot: a building's base, a tank's
   tracks, a wall's footing) that many rows further south. A card stood upright in the 3D
   world keeps the picture at 24 texels a cell and must put that foot on the ground where
   the 2D game puts it; everything above the foot then rises from there, as the 1996 art
   rises from its base.

   Two ways of getting this wrong were measured. Centred on the ground point, a card's
   lower half lies under the terrain, which hides it: half of every tank, ship and wall
   was missing. Lifted until its foot touched the ground at the CENTRE point (what
   buildings did), the base stood at the middle of the footprint, half a building north of
   its own cells, and the picture reached a further half building over its northern
   neighbour.

   (cx, cz) is the sprite's centre on the 2D ground, in cells; the card's centre in the
   world is written to c[3]. A hair of lift keeps the foot off the ground's depth. */
extern bool g_ra3dStandOff;   /* `ra3dstand 0`: the old placement, for a control */
void ra3d_stand(const Dos2DShape* s, int frame, float cx, float cz, float c[3]);

/* THE OLD BUILDING LIFT, kept for `ra3dstand 0`: the foot raised to the ground at the
   sprite's centre, and that lift given to every subobject. */
static float ra3d_building_lift(const Dos2DShape* s, int frame)
{
    if (!s) return 0.0f;
    return fmaxf(0.0f, g_bbUp[1] * ((ra3d_foot_row(s, frame) + 1.0f) - s->h * 0.5f) / 24.0f) + 0.02f;
}

void ra3d_decal(const char* name, int frame, float x0, float z0, bool ghost = false);

/* A CRATER OR A SCORCH MARK, as the SmudgeType both games number alike: CR1..CR6 are 0..5,
   SC1..SC6 are 6..11. -1 for anything else, the building aprons BIB1..BIB3 among them. */
static int ra3d_mark_type(const CNCDynamicMapEntryStruct& d)
{
    if (!d.IsSmudge) return -1;
    const char* n = d.AssetName;
    const bool cr = n[0] == 'C' && n[1] == 'R', sc = n[0] == 'S' && n[1] == 'C';
    if ((!cr && !sc) || n[2] < '1' || n[2] > '6' || n[3]) return -1;
    return (sc ? 6 : 0) + (n[2] - '1');
}

/* OpenCNC3D's remastered craters and scorch marks (decalenh_mod.h) for Red Alert's: the
   temperate set on both of Red Alert's outdoor theaters, as the aprons do (the decal pack
   has no winter set). On snow the burn is its grey char without the temperate tint, which
   turned the snow round a crater peach (decalenh_snow_soot); a crater's body is the same
   soil, blasted through the snow. Interior keeps the 1996 art. NULL: the 1996 decals. */
static const DecalEnhTheater* ra3d_marks_set(void)
{
    return (g_deOn && g_deHave && g_fx.enabled && g_fx.decal_enh && ra2d_theater_letter() != 'I')
         ? decalenh_set_for(2) : NULL;
}

int ra3d_decal_sheets_wanted(unsigned theaterId);
extern int g_ra3dMarks;   /* the last frame's cells drawn in the remastered art */

/* THE CELL DECORATIONS REUSED FROM OPENCNC3D'S ART: the steel crate (SCRATE) and the
   haystacks and fields placed as overlays (V12 to V18), the same 1995 pictures in both
   games, and the wooden crate (WCRATE), whose 1996 drawing is a recolour of the 1995 one
   and whose lab row reuses OpenCNC3D's approved model all the same. Tiberian Dawn's dump lists them as CRATE| and FIELD| lines; Red Alert's does not,
   so on every parse its engine's map fills the same two lists (g_crates, g_fields), and
   the passes that already read them draw their remastered models: the sun's casters and
   the light pass's normals (eterr_draw_aux, draw_fields, eterr_draw_normals), and the
   colour pass below (ra3d_draw_cells). A type with no reused model is not drawn from the
   lists at all under Red Alert; its 1996 picture stays (ra3d_draw_sprites). */
static int ra3d_field_kind(const char* n)
{
    if (n[0] != 'V' || n[1] != '1' || n[2] < '2' || n[2] > '8' || n[3]) return -1;
    return n[2] - '2';
}
/* THE WALLS, the same way: Tiberian Dawn's dump has a WALL| line per wall cell, Red
   Alert's engine map has the overlay, whose OverlayData is the same pair (cell.cpp:
   Wall_Update writes the connection nibble into its low four bits, N E S W; Reduce_Wall adds
   16 a damage level). The five walls both games share keep Tiberian Dawn's numbers (SBAG 0,
   CYCL 1, BRIK 2, BARB 3, WOOD 4: both engines' OverlayType order), with the same damage
   levels in both odata.cpp (1, 2, 3, 1, 1). Red Alert's own barbed-wire fence (FENC) has no
   counterpart: it is kind 5, which no wall model answers, so it keeps its 1996 picture, but
   it is a wall the player owns for the sell cursor and the wall line (cnc_sidebar.h).
   CellClass::Owner is a house number; the list carries its IniName, as the dump's does. */
extern const char* const RA3D_WALL_NAMES[6];
static const char* const RA3D_HOUSE_NAMES[20] = {
    "Spain", "Greece", "USSR", "England", "Ukraine", "Germany", "France", "Turkey",
    "GoodGuy", "BadGuy", "Neutral", "Special", "Multi1", "Multi2", "Multi3", "Multi4",
    "Multi5", "Multi6", "Multi7", "Multi8" };
static int ra3d_wall_kind(const char* n)
{
    for (int k = 0; k < 6; k++)
        if (!strcmp(n, RA3D_WALL_NAMES[k])) return k;
    return -1;
}
extern int g_ra3dCellsCrates, g_ra3dCellsFields, g_ra3dCellsWalls;   /* the last parse's */
/* THE CRATERS AND SCORCH MARKS, read on the same parse, so the stand-down of a reused
   building's death craters (ebld_marks_filter_ra) runs on the tick edge as Tiberian
   Dawn's does on g_smudges, whether or not a frame is drawn in between; the sprite pass
   draws what it leaves (ra3d_draw_sprites). */
extern std::vector<SmudgeCell> g_ra3dMarkCells;
/* (the ore and gem cells, drawn as their models: ra3d_ore_mod.h) */
static int ra3d_ore_kind(const char* n);
static void ra3d_ore_cells_clear(void);
static void ra3d_ore_cell_add(int x, int y, int kind, int frame);
static bool ra3d_ore_claims_overlay(const char* name);
void ra3d_ore_grass_claims(void);
/* On every parse, after the deaths are observed and their anims filtered (the dump's own
   order, cnc_eyes.cpp): the marks a reused building's death left stand down. */
static void ra3d_marks_filter_tick(int frame)
{
    if (g_raModule) ebld_marks_filter_ra(g_ra3dMarkCells, frame);
}

bool ra3d_cell_model(const CNCDynamicMapEntryStruct& d);
void ra3d_draw_cells(int pass);

/* Whether an engine anim is drawn here as its 1996 card (ra3d_effects_mod.h): not when
   Enhanced draws it as one of OpenCNC3D's effects, nor a remaster's invisible companion. */
bool ra3d_anim_card(const EfxAnim& a);

static bool ra3d_standing_overlay(const CNCDynamicMapEntryStruct& d)
{
    static const char* const walls[] = { "SBAG", "CYCL", "BRIK", "BARB", "WOOD", "FENC", NULL };
    if (d.IsSellable) return true;
    for (int i = 0; walls[i]; i++)
        if (!strcmp(d.AssetName, walls[i])) return true;
    return false;
}

void ra3d_draw_sprites(void);

