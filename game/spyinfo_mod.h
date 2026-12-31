/* ---- WHAT A SPY SHOWS (Red Alert) ----------------------------------------------------
 *
 * A Red Alert Spy that walks into an enemy building changes the game in a few places the
 * engine handles by itself (a Radar Dome shares the owner's sight, a Sub Pen gives a sonar
 * pulse, an Airfield parabombs), but most of what it buys is INFORMATION, drawn over the
 * spied building whenever the player selects it. None of that was drawn, so a spy that
 * entered a refinery, a factory or a power plant seemed to do nothing at all. These are the
 * 1996 rules, each with the place in the engine that draws it:
 *
 *   - THE FACTORY'S PRODUCT. BuildingClass::Draw_It (redalert/building.cpp) draws the cameo
 *     of the object a spied factory is building, centred on the building, over everything
 *     else it draws. The brain names the object (spyprod=), found the way Draw_It finds it.
 *   - THE OWNER'S MONEY. TechnoClass::Draw_Pips (redalert/techno.cpp) prints the owner's
 *     Available_Money over a spied building with storage, a refinery or a silo, in PIPS.SHP
 *     digits six pixels apart, the last digit first. Spying one storage building spies them
 *     all (BuildingClass::Spied_By), which the brain's spied= already includes. A house with
 *     no money prints nothing, as 1996's loop prints nothing for zero.
 *   - THE OWNER'S POWER. Draw_Pips replaces a power plant's pip row with a column of five
 *     pips, green while the owner has enough power, gold when short, red when the drain is
 *     above twice the output, for any power plant the player does not own but is allowed
 *     the pips of: an ally's, or a spied enemy's (powpip=).
 *   - "DECOY". Draw_Pips writes PIP_DECOY over a fake structure that is spied or is the
 *     player's own.
 *
 * The pips, the digits and the word all come out of Draw_Pips, which TechnoClass::Draw_It
 * calls for a SELECTED object only, at the pip origin five pixels in from the selection
 * box's left edge and three up from its bottom. The cameo too is drawn for a selected
 * factory only. So nothing here is drawn for a building the player has not selected.
 *
 * THE ART IS THE 1996 SHAPES, out of the sidebar pack the Red Alert HUD loads: PIPS.SHP
 * frames for the pips, digits and word, and the sidebar cameo (rah_cameo_plain) for the
 * product. IN CLASSIC dos2d_selection draws them at the 1996 offsets inside the 1996 box.
 * IN THE 3D MODES the anchor is the selection bracket's bottom-left corner as it lands on
 * screen and the building's drawn centre, in screen space below the post-process seam, at
 * the zoom the control-group digit uses, for the reasons that digit gives.
 *
 * The radar's spy report (a spied Radar Dome lets the 1996 radar button cycle to a page of
 * the owner's building, unit and infantry counts) is not drawn here.
 * ------------------------------------------------------------------------------------- */
#define SPY_PIP_FULL      1      /* PipEnum, redalert/defines.h */
#define SPY_PIP_ENGINEER  5
#define SPY_PIP_COMMANDO  7
#define SPY_PIP_DIGIT0    8
#define SPY_PIP_DECOY     18
#define SPY_ATLAS_W       1024
#define SPY_ATLAS_H       32
extern unsigned char        g_spyPx[SPY_ATLAS_W * SPY_ATLAS_H];
extern unsigned char        g_spyRGBA[SPY_ATLAS_W * SPY_ATLAS_H * 4];
extern GLuint               g_spyTex;
extern const unsigned char* g_spyFrom;
extern int                  g_spyW, g_spyH, g_spyFrames;
/* `spyinfo 0` leaves all of it out, Classic and 3D alike: a gate's control leg. */
extern bool                 g_spyOn;

bool spy_atlas(void);

GLuint spy_cameo_tex(const char* name);

/* One thing drawn: a PIPS frame (frame >= 0) or the product's cameo (frame -1). */
struct SpyQuad {
    int   frame;
    float x0, y0, x1, y1;       /* screen pixels, y down */
};

/* One building's worth, for spydump: what was drawn and with which numbers. */
struct SpyRec {
    char  type[16];
    int   id, spied, fake;
    char  prod[16];             /* the cameo drawn, "" for none   */
    char  money[16];            /* the digits drawn, "" for none  */
    int   powpips, powframe;    /* pips drawn and their PIPS frame */
    int   decoy;
    float x0, y0, x1, y1;       /* the union of everything drawn  */
    bool  classic;
};
extern std::vector<SpyRec> g_spyRecs;   /* the last frame's, Classic or 3D */

bool spy_layout(const SimObject& o, float px, float py, float cx, float cy, float sc,
                       std::vector<SpyQuad>& qs, SpyRec& rec);

void spy_draw_quads(const std::vector<SpyQuad>& qs, const char* prod);

/* Could this building show anything at all? A cheap test before any layout. */
static bool spy_candidate(const SimObject& o)
{
    if (o.kind != K_BUILDING) return false;
    return o.powpip >= 0 || (o.fake && (o.spied || is_players(o)))
        || (o.spied && (o.spymoney > 0 || o.spyprod[0]));
}

/* The building record behind a Classic layer object, by heap slot. */
static const SimObject* spy_building(int id)
{
    for (size_t i = 0; i < g_objects.size(); i++)
        if (g_objects[i].kind == K_BUILDING && g_objects[i].id == id) return &g_objects[i];
    return NULL;
}

void spy_draw_classic(int id, int pipx, int pipy, int cx, int cy,
                             float ox, float oy, int scale);

/* THE 3D MODES: every selected building with something to show, laid out on the bracket's
   bottom-left corner and the building's drawn centre. Shared by the draw pass and
   spydump, so the dump can never claim what the frame did not draw. */
struct Spy3D {
    size_t               idx;   /* into g_objects */
    SpyRec               rec;
    std::vector<SpyQuad> qs;
};

std::vector<Spy3D> collect_spy_3d(int fbw, int fbh);

void draw_spy_info(int fbw, int fbh);
