/* ================================================================================== *
 *  dosinf_mod.h -- the 1995 MS-DOS infantry sprites (dosinfantry.pack, "DOSINF01")
 *
 *  The design review compared the N64 infantry billboards against the DOS art and chose DOS.
 *  This module loads the pack baked by fb/infantry/bake_dosinfantry.py and gives the
 *  renderer everything it needs to draw a DOS infantryman instead of an N64 strip:
 *  textures, per-type anim slots, and the ENGINE's own facing math.
 *
 *  Frame selection is InfantryClass::Draw_It (tiberiandawn/infantry.cpp:574):
 *      shapenum = Frame + HumanShape[Facing32[dir]] * Jump + stage % Count
 *  The pack stores each (type, house, anim) as one strip, FACING-MAJOR, facenum
 *  0..7 counter-clockwise from north (N, NW, W, SW, S, SE, E, NE), all 8 facings
 *  present, so unlike the N64 path there is NO mirroring. Deaths are
 *  non-directional (facings == 1) and step on the engine's own dostage.
 *
 *  House colours were applied at bake time (house.cpp:2186: gold row for anyone
 *  who is not BadGuy, RemapLtBlue row for BadGuy; civilians one fixed row), so the
 *  pack holds exactly two colourways. It does NOT hold only two possible ones: the
 *  uniform is palette indices 176..191 and nothing else, and the pack keeps its
 *  frames as 8-bit indices, so a third, fourth or eighth colourway is an index
 *  substitution away. dosinf_livery_build (in the renderer, where the seat colours
 *  live) makes those extra sheets; this file keeps the 8-bit source alive for it.
 *
 *  Index 0 is transparent and index 4 is the DOS shadow-ghost colour
 *  (display.cpp:357 UShadowCols {LTGREEN=4, BLACK, 130}); both become alpha 0
 *  here -- the N64 billboards this replaces cast no shadow either. Textures are
 *  power-of-two and <= 256x256 (Voodoo 2 limit), frames on a simple grid.
 *
 *  OpenGL 1.1 only: glGenTextures/glTexImage2D/glBegin quads, no extensions.
 * ================================================================================== */

#ifndef DOSINF_MOD_H
#define DOSINF_MOD_H

struct DosStrip {
    char name[25];   /* 24 on disk since pack v3, + the NUL this never had to spare */
    /* The six team colours beyond the pack's own two, indexed by PlayerColorType minus
       2 (colours 0 and 1 ARE the pack's gold and Nod rows and need no texture). 0 means
       not built: a strip that is not a uniform never gets one, and neither does a colour
       no seat is wearing, so a campaign holds six zeroes here for every strip. Kept a
       plain array so DosStrip stays a POD and g_dosStrips.resize() still zeroes it. */
    GLuint gl_extra[7];
    int frames, facings, stages, fw, fh, cols, texw, texh;
    int src_stages;   /* the engine's DoInfoStruct Count; > stages when the strip
                         was evenly subsampled to fit the Voodoo 2 256x256 limit
                         (v2: only E4's 16-stage FIRE and FPRONE are baked as 8) */
    /* Texels per world unit for THIS strip, or 0 to use sprite_texels_per_unit(). The
       pack's own strips leave it zero and nothing changes for them. A strip built from
       art at a different resolution -- the Remastered sprites are about five times the
       DOS ones -- carries its own, so infantry_quad_size puts the same sized man on the
       ground out of a much bigger cell. */
    float tpu;
    /* WHERE THE CELL SITS AGAINST THE MAN'S OWN ANCHOR, in this strip's own texels.
       `drop` is how far the cell's BOTTOM ROW falls below his ground line, `ox` how far
       the cell's CENTRE lies right of his anchor column. The draw stands the ground line
       on the terrain rather than the cell's bottom edge, centres the card on the anchor
       rather than on the cell, and lays the `drop` rows below the line flat on the
       ground in front of him rather than sinking them into it, where the terrain's
       depth would hide them and, the card leaning back at the camera pitch, his boots
       and shins with them.

       BOTH ARE ZERO FOR THE PACK'S OWN STRIPS and nothing about them changes: the 1995
       baker already unifies every action of a type onto one feet line and one centre, so
       cell bottom IS ground line there. The Remastered art does not. Each of its frames
       is a tight crop of a logical canvas that is constant per type, and an attack pose's
       crop reaches far below the feet because the muzzle flash, the flame jet and the
       rocket exhaust are drawn INTO the frame. Standing that crop's bottom row on the
       terrain lifts the whole man by the overhang, and the overhang is large: measured on
       a real install, E1's prone-firing crop bottom is 39 logical rows below his standing
       one, E3's standing fire 28, E4's standing flame 47 and RMBO's prone fire 49. At
       these strips' scale that is between a third and a half of the man's own height --
       which is what "the attacking sprites are jumping up" was. */
    float ox, drop;
    GLuint gl;
};

/* Anim slots, in pack order (v2). The death slots map 1:1 onto the engine's DoType
   (defines.h:1523): 22 GUN, 23 EXPL, 24 EXPL2, 25 GREN, 26 FIRE. v2 appended the
   live ground-combat family after them (v1's order is a strict prefix): FIRE is
   the standing DO_FIRE_WEAPON pose, then the prone war the engine actually fights
   (a man under fire lies down, fires prone, crawls, gets up; doing/dostage are
   exported per tick, so every step is the engine's own). E6 the engineer has no
   fire art (-1 in the pack). */
enum DosAnim {
    DA_STAND = 0, DA_WALK, DA_D_GUN, DA_D_EXPL, DA_D_EXPL2, DA_D_GREN, DA_D_FIRE,
    DA_FIRE, DA_PRONE, DA_FIRE_PRONE, DA_LIE_DOWN, DA_CRAWL, DA_GET_UP,
    /* The two the baker never took until recently. DoTypes 9 and 10. */
    DA_IDLE1, DA_IDLE2,
    DA_COUNT
};

int dosinf_live_slot(int doing);

struct DosInfType { int strip[2][DA_COUNT]; };   /* rows: 0 gold, 1 ltblue */

extern std::vector<DosStrip> g_dosStrips;
extern std::map<std::string, DosInfType> g_dosInfTypes;
extern bool g_dosinfOn;

/* THE PACK'S 8-BIT SOURCE, KEPT PAST THE UPLOAD, so a second set of sheets can be made
   in a player's own colour. It has to survive the loop that reads it because the answer
   to "is this strip a uniform?" is in the TYPE table, and the type table is stored after
   every strip: a type wears a uniform exactly when its two house rows point at different
   strips, and until those rows have been read there is no way to tell E1's walk cycle
   from a civilian's. About 4.7 MB, released by dosinf_livery_build the moment it is
   spent, or by dosinf_free if nothing wants it. IT IS ONLY BUILT WHEN SOMETHING WILL
   READ IT: dosinf_load takes keep_index, and a campaign boot passes false and reads every
   strip through one reused scratch buffer instead. Building and freeing it regardless
   cost a measured 10.6 MB of RSS per boot/shutdown cycle, because the allocator keeps
   the pages, and that is what G6 measures. */
extern unsigned char g_dosPal8[768];
extern std::vector< std::vector<unsigned char> > g_dosIdx;

extern const unsigned char DOSINF_Facing32[256];

/* infantry.cpp:84 HumanShape[32] -- 32-facing wheel to the 8 stored sprite facings,
   counter-clockwise: 0 N, 1 NW, 2 W, 3 SW, 4 S, 5 SE, 6 E, 7 NE. */
extern const int DOSINF_HumanShape[32];

static int dosinf_facenum(int dir)
{
    return DOSINF_HumanShape[DOSINF_Facing32[dir & 255]];
}

int dosinf_death_slot(int doing);

static bool dosinf_read(FILE* f, void* p, size_t n, const char* path)
{
    if (fread(p, 1, n, f) == n) return true;
    fprintf(stderr, "dosinf: %s ends early at byte %ld -- truncated?\n", path, ftell(f));
    fclose(f);
    return false;
}

bool dosinf_load(const char* path, bool keep_index);

void dosinf_free(void);

#endif /* DOSINF_MOD_H */
