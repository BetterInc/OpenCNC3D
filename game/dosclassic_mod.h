/* 320x200 MS-DOS Classic scene. The terrain and object art are both flat pixel
 * surfaces. Object poses and draw order come from the 1995 engine's layer export. */
#ifndef OPENCNC3D_DOSCLASSIC_MOD_H
#define OPENCNC3D_DOSCLASSIC_MOD_H

#include <unordered_map>

struct Dos2DShape {
    char name[16];
    int w, h, frames, cols, tw, th;
    bool gunRa = false;
    std::vector<unsigned char> zipped;
    std::vector<unsigned char> raw;  /* the palette indices, unpacked on first use by dos2d_shimmer */
    GLuint tex[160]; /* normal/ghost/flash/shadow/translucent variants with player remaps
                        and the Iron Curtain's red (DOS2D_REMAP_IRON) */
    Dos2DShape() : w(0), h(0), frames(0), cols(0), tw(0), th(0) { name[0] = 0; memset(tex,0,sizeof tex); }
};

extern std::vector<Dos2DShape> g_dos2dShapes;
extern int g_dos2dLoad;
extern int g_dos2dMissing;
extern unsigned char g_gunRaBase[16], g_gunRaColours[768];

/* Every aircraft layer the last Classic frame drew (body, shadow, rotor), as the
 * rectangle of its SHP in framebuffer pixels from the top left, with the engine's draw
 * flags and whether it was drawn as a shadow. Script verb dosairprobe prints it;
 * dosshadows 0 leaves out every layer the ENGINE flags SHAPE_FADING | SHAPE_PREDATOR,
 * whatever this renderer made of it, which is a gate's control leg. */
struct Dos2DAirRec { char asset[16]; int id, sub, flags, shadow, drawn; float x0, y0, x1, y1; };
extern std::vector<Dos2DAirRec> g_dos2dAirRecs;
extern int g_dos2dShadowsOff;
/* Every animation the last Classic frame drew, with the table it went through (ghost:
 * UnitShadow or MOVEFLSH's white table; trans: TranslucentTable). dosanimprobe prints it. */
struct Dos2DAnimRec { char name[16]; int frame, ghost, trans; float x0, y0, x1, y1; };
extern std::vector<Dos2DAnimRec> g_dos2dAnimRecs;

/* Every vehicle and vessel layer the last Classic frame met inside the view, with the
 * engine's cloak state and draw flags, the 1995 visual character worked out from them
 * (dos2d_visual) and what this renderer drew for it: the sprite, the darkening, the
 * shimmer, or nothing (hidden, invisible to this player, or left out by the control).
 * Script verb doscloakprobe prints it; dosomit TYPE leaves every layer of that type out
 * of the frame, so a gate finds what was drawn for it by difference. */
struct Dos2DCloakRec {
    char type[16];
    int id, sub, owner, ours, cloak, cstage, visual, flags;
    const char* as;
    float x0, y0, x1, y1;
};
extern std::vector<Dos2DCloakRec> g_dos2dCloakRecs;
/* Every control-group digit the last Classic frame drew (Red Alert only, see grp_atlas),
 * as the rectangle of its PIPS frame in framebuffer pixels from the top left. Script verb
 * groupdump prints it. */
struct Dos2DGroupRec { char type[16]; int id, group, digit; float x0, y0, x1, y1; };
extern std::vector<Dos2DGroupRec> g_dos2dGroupRecs;
extern char g_dos2dOmit[16];
extern GLuint g_dos2dShimmerTex;
extern unsigned char g_dos2dRemap[8][16];
extern unsigned char g_dos2dBase[16];
/* Red Alert: WINTER, TEMPERAT, INTERIOR. Tiberian Dawn: TEMPERAT, DESERT, and Temperate
   again for WINTER, whose palette is byte-identical to it. */
extern unsigned char g_dos2dPalette[3][768];
extern int g_dos2dTdPal;          /* Tiberian Dawn's pack carried its theater palettes */
extern const unsigned char* g_dos2dTexPal; /* the palette the cached textures used */
extern char g_dos2dTexShade[16];             /* and the shadow blend's row */

struct RaClassicTile {
    char theater;
    char name[16];
    unsigned short icon;
    unsigned char pixels[576];
    GLuint texture;
    RaClassicTile() : theater(0), icon(0), texture(0) { name[0] = 0; }
};
extern std::vector<RaClassicTile> g_raTiles;
extern std::unordered_map<std::string, size_t> g_raTileIndex;
extern unsigned char g_raTilePal[3][768];
extern CNCMapDataStruct g_raStaticMap;
extern std::string g_raStaticScene;
/* Moves each time a refresh of the map above finds a cell whose template changed (a bridge
   blown, a load); everything built from the templates is keyed on it (ra3d_ground_ensure). */
extern unsigned g_raMapRev;
extern int g_raTerrainLoad;
extern int g_raStaticReady;
extern int g_raLayersReported;

/* The shared engine ABI has no Interior enum, so the Red Alert brain exports
   that third original theater as NONE. It is unambiguous for RA missions. */
static int ra2d_pal_index_of(int theater)
{
    return theater == CNC_THEATER_WINTER ? 0
         : theater == CNC_THEATER_NONE ? 2 : 1;
}
static int ra2d_pal_index(void) { return ra2d_pal_index_of((int)g_raStaticMap.Theater); }

/* The letter of an engine theater number, the same answer ra2d_theater_letter gives for
   the map once it is fetched; game_boot asks it of g_theater, read from the same map
   before any frame. */
static char ra2d_theater_letter_of(int theater)
{
    return ra2d_pal_index_of(theater) == 0 ? 'S' : ra2d_pal_index_of(theater) == 2 ? 'I' : 'T';
}
static char ra2d_theater_letter(void) { return ra2d_theater_letter_of((int)g_raStaticMap.Theater); }

/* The palette every Classic sprite is decoded through. In 1995 it is GamePalette, which
 * DisplayClass::Init_Theater loads from the theater's own <THEATER>.PAL, and 97 entries
 * differ between Tiberian Dawn's Temperate and Desert (48..111, 171, 172, 224..254):
 * Temperate's 224..239 are blues and lavenders, Desert's are browns, so a Desert building
 * decoded through Temperate's palette comes out speckled blue. The sidebar's palette is
 * the fallback for a pack older than the theater palettes. */
static const unsigned char* dos2d_palette(void)
{
    if (g_dos2dRa) return g_dos2dPalette[ra2d_pal_index()];
    if (g_dos2dTdPal) return g_dos2dPalette[!strcmp(g_pack.theater, "DESERT") ? 1 : 0];
    return g_dbPack ? g_dbPack->pal8 : g_dosPal8;
}

static void dos2d_quad(float x0, float y0, float x1, float y1,
                       float u0, float v0, float u1, float v1);

static std::string ra2d_key(char theater, const char* name, int icon)
{
    return std::string(1, theater) + "/" + name + "/" + std::to_string(icon);
}

void ra2d_refresh_map(void);

bool ra2d_fetch_map(void);

RaClassicTile* ra2d_find_tile(char theater, const char* exported, int icon);

bool ra2d_upload_tile(RaClassicTile* tile);

void ra2d_draw_terrain(int viewX, int viewY, float ox, float oy,
                             int scale, int viewW, int viewH);

static int dos2d_pow2(int n)
{
    int v = 1;
    while (v < n) v <<= 1;
    return v;
}

#include "dos_shape_index.h"
extern DosShapeIndex g_dosShapeIndex;
extern unsigned long long g_dosShapeLookups,g_dosShapeChecks,g_dosShapeBad,g_dosShapeBuilds,g_dosShapeFallbacks;
static void dos_shape_index_report(){fprintf(stderr,"DOSSHAPEINDEX|lookups=%llu|verified=%llu|bad=%llu|builds=%llu|fallbacks=%llu\n",g_dosShapeLookups,g_dosShapeChecks,g_dosShapeBad,g_dosShapeBuilds,g_dosShapeFallbacks);}
inline int dos_shape_index_mode(){static const int mode=[](){const char* p=getenv("OPENCNC3D_SHAPE_INDEX");int m=p&&!strcmp(p,"verify")?2:!p||strcmp(p,"0")?1:0;if(m)atexit(dos_shape_index_report);return m;}();return mode;}

bool dos2d_read_shape(FILE* f, Dos2DShape& s);

bool dos2d_load_gun_ra();

bool dos2d_load(void);

static Dos2DShape* dos2d_shape_linear(const char* name)
{
    for (size_t i = 0; i < g_dos2dShapes.size(); i++)
        if (!strcmp(g_dos2dShapes[i].name, name)) return &g_dos2dShapes[i];
    return NULL;
}

Dos2DShape* dos2d_shape(const char* name);

/* The aircraft shadow. AircraftClass::Draw_It draws the aircraft's own frame again at
 * its ground position with SHAPE_PREDATOR | SHAPE_FADING, and a flying helicopter's rotor
 * takes the same pair. CC_Draw_Shape (conquer.cpp) turns that pair into a ghost draw
 * through Map.SpecialGhost: every pixel under the silhouette becomes the ground behind
 * it, faded 100/256 toward BLACK and matched to the nearest of the palette's last 16
 * entries (Conquer_Build_Fading_Table), which is an olive shade ramp in Temperate and a
 * brown one in Desert. One blend cannot repeat a 16-colour remap, so each row is the
 * blend  ground*(1-a) + colour*a  fitted to that table over the theater's clear ground
 * by tools/dos_aircraft_shadow.py, which also prints the residuals:
 *   TEMPERAT  3.5 levels rms from the table (a plain black fade: 10.3), ground x0.68
 *   DESERT    4.3 levels rms (black: 7.7), ground x0.64
 * Winter's palette and clear ground are byte-identical to Temperate's. Any other
 * theater gets the table's fade before the ramp match, black at 100/256. Red Alert
 * keeps the black 130/255 its Classic was tuned with. */
struct Dos2DShadowBlend { const char* theater; unsigned char r, g, b, a; };

Dos2DShadowBlend dos2d_shadow_blend(void);

/* DisplayClass::TranslucentTable, built in Init_Theater from MagicCols and the same in
 * both games: palette 32..39 lay their own colour over the ground at 110/256, while
 * BLACK, WHITE, LTGREY and DKGREY are not colours at all but shades of the ground below,
 * toward black by 200, 40, 80 and 140. Returns the alpha (255 for a pixel the table
 * leaves alone) and sets *shade for the four that draw as black. */
static int dos2d_magic_alpha(unsigned char ix, bool* shade)
{
    *shade = ix == 12 || ix == 15 || ix == 14 || ix == 13;
    if (ix >= 32 && ix <= 39) return 110;
    return ix == 12 ? 200 : ix == 15 ? 40 : ix == 14 ? 80 : ix == 13 ? 140 : 255;
}

/* THE IRON CURTAIN'S RED, a remap of its own after the eight house colours, numbered
 * clear of every colour the layer export can carry (anything else past 7 means no remap).
 * Techno_Draw_Object (redalert/techno.cpp) replaces an object's whole remap table with
 * DisplayClass::FadingRed while its IronCurtainCountDown runs, so the object loses its house
 * colour and every pixel of it is drawn faded toward red; the layer export says which
 * objects with IsIronCurtain. */
enum { DOS2D_REMAP_IRON = 64 };

void dos2d_remap_dump(const char* path, const CNCObjectStruct& o, int drawn);

static int dos2d_tex_slot(int remap, bool ghost, bool flash, bool shadow, bool trans)
{
    return (remap >= 0 && remap < 8 ? remap+1 : remap == DOS2D_REMAP_IRON ? 9 : 0)
         + (ghost ? 10 : 0) + (flash ? 20 : 0) + (shadow ? 40 : 0) + (trans ? 80 : 0);
}

const unsigned char* dos2d_fading_red(const unsigned char* pal);

void dos2d_flush_textures(void);

bool dos2d_upload(Dos2DShape* s, int remap, bool ghost, bool flash, bool shadow,
                         bool trans);

static void dos2d_quad(float x0, float y0, float x1, float y1,
                       float u0, float v0, float u1, float v1)
{
    glTexCoord2f(u0,v0); glVertex2f(x0,y0);
    glTexCoord2f(u1,v0); glVertex2f(x1,y0);
    glTexCoord2f(u1,v1); glVertex2f(x1,y1);
    glTexCoord2f(u0,v1); glVertex2f(x0,y1);
}

void dos2d_draw_shape(const char* name, int frame, int px, int py,
                             bool centered, float ox, float oy, int scale, int remap = -1,
                             bool ghost = false, bool flash = false, bool shadow = false,
                             bool trans = false);

/* CLOAKING. TechnoClass::Visual_Character (techno.cpp; the same ladder in both games)
 * says how the 1995 engine draws a cloaking unit, and Techno_Draw_Object turns that into
 * these draws, in this order:
 *
 *   NORMAL      the unit                                FADING|GHOST
 *   INDISTINCT  the unit, then the shimmer              FADING|GHOST, PREDATOR
 *   DARKEN      the unit, darkened, then the shimmer    FADING|GHOST, FADING|PREDATOR, PREDATOR
 *   SHADOWY     a dark silhouette, then the shimmer     FADING|PREDATOR, PREDATOR
 *   RIPPLE      the shimmer alone                       PREDATOR
 *   HIDDEN      nothing
 *
 * FADING|PREDATOR is Map.SpecialGhost, the darkening an aircraft's shadow is drawn with
 * (dos2d_shadow_blend); PREDATOR alone is the shimmer (dos2d_shimmer), which draws none
 * of the unit's own colours. Somebody else's fully cloaked unit is HIDDEN; the player's
 * own is SHADOWY, as is anybody's between 19 and 28 of the 38 stages either way.
 *
 * THE LAYER EXPORT DRAWS HIDDEN AS SHADOWY. Techno_Draw_Object gives the export's virtual
 * window a hidden unit's layers exactly as if it were shadowy, so nothing in the layers
 * says it is hidden. Classic works the ladder out again from the unit's Cloak, its owner
 * and its cloaking device's stage (the object dump's cstage) and draws no layer of a
 * hidden unit. Without the stage the one frame an uncloaking unit spends hidden draws as
 * shadowy; nothing else depends on it. */
enum { D2V_NORMAL, D2V_INDISTINCT, D2V_DARKEN, D2V_SHADOWY, D2V_RIPPLE, D2V_HIDDEN };
static const char* const D2V_NAME[] = {
    "normal", "indistinct", "darken", "shadowy", "ripple", "hidden"
};

int dos2d_visual(int cloak, int stage, bool ours);

int dos2d_cloak_stage(const CNCObjectStruct& o);

void dos2d_shimmer(const char* name, int frame, int px, int py, float ox, float oy,
                          int scale, int viewW, int viewH, int fbh);

void dos2d_solid(float x, float y, float w, float h, unsigned char colour);

unsigned int dos2d_player_mask(void);

void dos2d_selection(const CNCObjectStruct& o, int px, int py,
                            float ox, float oy, int scale);

void dos2d_line(int x0, int y0, int x1, int y1, unsigned char colour,
                       float ox, float oy, int scale, int* rgb);

int dos2d_draw_lasers(const CNCObjectStruct& o, int viewX, int viewY,
                             float ox, float oy, int scale);

int dos2d_draw_anims(bool ground, int viewX, int viewY,
                            float ox, float oy, int scale, int viewW, int viewH);

void dos2d_place_cursor(int viewX, int viewY,
                               float ox, float oy, int scale, int viewW, int viewH);

void dos2d_gap_rings(int viewX, int viewY, float ox, float oy, int scale);

void dos2d_range_rings(int viewX, int viewY, float ox, float oy, int scale);

void dos2d_scene(int fbw, int fbh);

void dos2d_free(void);

#endif
