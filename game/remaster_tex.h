/* ==================================================================================== *
 *  remaster_tex.h -- build a terrain atlas from the player's own Command & Conquer
 *  Remastered Collection.
 *
 *  WE SHIP NONE OF THIS ART AND WE NEVER WILL. It is Electronic Arts' work in a product
 *  they sell. Nothing here is baked, cached into the repository, or carried in a pack:
 *  the archives are opened in the player's installation, at runtime, on the frame they
 *  choose "Remastered Textures", and the atlas that comes out lives only in memory.
 *  game/remaster.h is what finds the installation; this is what reads it.
 *
 *  WHY THE BASE ATLAS COMES OUT AT 120, which is the one number here that looks
 *  arbitrary and is not. Every cell in a pack carries four NORMALISED texture
 *  coordinates, baked against the cartridge atlas's 24-texel tile on a 26 pitch. A
 *  second atlas addresses those same coordinates exactly -- not nearly, exactly -- when
 *  it is the first one scaled by a whole number in both axes: tile 24k, gutter k, pitch
 *  26k, same 32 columns. At k=5 that is a 120-texel cell, and
 *      (col*130 + 5) / (32*130)  ==  (col*26 + 1) / (32*26)
 *  for every column, algebraically. So the renderer binds a different texture and
 *  changes nothing else: no second coordinate table, no paging, no pack format change.
 *  The cost is a 128 -> 120 downscale, about 6%, against a cell that occupies roughly
 *  129 screen pixels at 1080p (measured in engine with probecell, two adjacent cells).
 *  The Experimental temperate set uses original 256px generated source cells.
 *  Its atlas uses k=11 and 264px slots on GPUs supporting 16384px textures,
 *  preserving the same normalized coordinates. Base Remastered stays at k=5.
 *
 *  THE ALPHA IS THE CARTRIDGE'S, NEVER THE REMASTER'S. A transparent texel is not a
 *  colour here, it is a mechanism: it is where draw_water and draw_seabed show through,
 *  and PackCell.holes -- baked from that same cartridge mask -- independently gates the
 *  sea, the radar's water colour and the shroud's ground height. Taking the DDS's own
 *  alpha would desynchronise the atlas from every one of those. So the cartridge's 24x24
 *  mask is upscaled bilinearly to the tile and the existing alpha test cuts it.
 *
 *  Formats, all verified against a real install rather than documentation
 *  (tools/remaster/ carries the Python these numbers were checked with):
 *    MEG V3, unencrypted   magic 0xFFFFFFFF, version 0x3F7D70A4, nothing compressed
 *    tiles                 128x128 DXT1, 8 mip levels in each file (we take level 0)
 *    the mapping           DATA\XML\TILESETS\TD_TERRAIN_<THEATER>.XML keys art by
 *                          <Name>/<Shape>, which IS the (template, icon) pair the
 *                          cartridge's own TL4/TL8 tables give for every bank slot
 * ==================================================================================== */
#ifndef OPENCNC3D_REMASTER_TEX_H
#define OPENCNC3D_REMASTER_TEX_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(_WIN32)
#include <strings.h>          /* strcasecmp */
#endif

#include "remaster.h"
#include "terrain_tiles.h"
#include "edit_tables.h"

#if defined(__GNUC__) || defined(__clang__)
#define RT_MAYBE_UNUSED __attribute__((unused))
#else
#define RT_MAYBE_UNUSED
#endif

#define RT_K_BASE   5                      /* 120px base Remastered cells */
#define RT_K_DETAIL 11                     /* 264px cells carry all 256px generated detail */
#define RT_SRC      128                    /* what the Remaster actually ships */
#define RT_OVERRIDE_SRC 256                /* the generated temperate PNGs */
#define RT_GRASS_ICONS 16
#define RT_GRASS_BYTES ((size_t)RT_GRASS_ICONS * RT_OVERRIDE_SRC * RT_OVERRIDE_SRC * 3)
#define RT_ROAD_COUNT 43
#define RT_ROAD_SHAPES 12
#define RT_ROAD_HEADER_BYTES (12 + RT_ROAD_COUNT * RT_ROAD_SHAPES * 4)
#define RT_CLIFF_COUNT 38
#define RT_CLIFF_SHAPES 6
#define RT_CLIFF_CELL_BYTES ((size_t)RT_OVERRIDE_SRC * RT_OVERRIDE_SRC * 3)
#define RT_CLIFF_HEADER_BYTES (12 + RT_CLIFF_COUNT * RT_CLIFF_SHAPES * 4)
#define RT_SHORE_HEADER_BYTES (12 + TT_TEMPERAT_SLOTS * 4)
/* Set by the Experimental F5 controls before the Remastered atlas is built. */
extern int rt_generated_temperate_on;
/* Chosen against GL_MAX_TEXTURE_SIZE before building. 11 needs a 16384-wide
   color atlas; older GPUs can use 9 or 5 without rejecting the experiment. */
extern int rt_detail_scale;

/* The environment variables remain useful for art iteration. In a repo run,
   locate the approved packs automatically; in a packaged game they can live
   beside the other .pack files in the working directory. */
static int rt_override_exists(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

const char* rt_override_path(const char* env_name,
                                    const char* packaged,
                                    const char* repo_root,
                                    const char* repo_run);

unsigned char* rt_grass_override_read(void);

/* Generated temperate cliff cells are indexed by template S01..S38 and shape
   0..5. An absent offset means that shape has no replacement. The single pack
   keeps 157 small files out of the runtime path. */
typedef struct RtCliffOverride {
    unsigned char* data;
    size_t len;
} RtCliffOverride;

static unsigned int rt_le32(const unsigned char* p)
{
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8)
         | ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
}

RtCliffOverride rt_cliff_override_read(void);

const unsigned char* rt_cliff_override_cell(const RtCliffOverride* pack,
                                                   const char* name, int shape);

RtCliffOverride rt_road_override_read(void);

const unsigned char* rt_road_override_cell(const RtCliffOverride* pack,
                                                  const char* name, int icon);

RtCliffOverride rt_shore_override_read(void);

static const unsigned char* rt_shore_override_cell(const RtCliffOverride* pack, int slot)
{
    if (!pack->data || slot < 0 || slot >= TT_TEMPERAT_SLOTS) return NULL;
    unsigned int off = rt_le32(pack->data+12+slot*4);
    return off ? pack->data+off : NULL;
}

RtCliffOverride rt_bridge_override_read(void);

RtCliffOverride rt_river_override_read(void);

/* ---- MEG V3 ----------------------------------------------------------------------- */

typedef struct RtRec { unsigned int size, start; unsigned short nameidx; } RtRec;

typedef struct RtMeg {
    FILE*  f;
    char*  namepool;        /* every name, NUL separated, uppercased */
    unsigned int* nameoff;  /* namepool offset per name index */
    RtRec* rec;
    int    n, nnames;
} RtMeg;

static void rt_meg_close(RtMeg* m)
{
    if (!m) return;
    if (m->f) fclose(m->f);
    free(m->namepool); free(m->nameoff); free(m->rec);
    memset(m, 0, sizeof *m);
}

int rt_meg_open(RtMeg* m, const char* path);

const RtRec* rt_meg_find(const RtMeg* m, const char* name);

unsigned char* rt_meg_read(RtMeg* m, const RtRec* r, unsigned int* len);

/* ---- DXT1 ------------------------------------------------------------------------- */

static void rt_565(unsigned short c, unsigned char* o)
{
    const int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
    o[0] = (unsigned char)((r << 3) | (r >> 2));
    o[1] = (unsigned char)((g << 2) | (g >> 4));
    o[2] = (unsigned char)((b << 3) | (b >> 2));
}

int rt_dxt(const unsigned char* dds, unsigned int len, int* wOut, int* hOut,
                  unsigned char* out, int outcap);

/* ---- the tileset XML ---------------------------------------------------------------
 *
 * A targeted scanner rather than a parser, and the file's shape is why that is safe: it
 * is machine generated, every Tile is
 *     <Tile><Key><Name>X</Name><Shape>N</Shape></Key>
 *           <Value><Frames><Frame>rel\path.tga</Frame>...</Frames>...</Value></Tile>
 * and we want exactly three fields out of it. cnc_eyes carries no XML parser and is not
 * getting one for this. Anything the scanner cannot make sense of is SKIPPED and counted,
 * never guessed at, and the count is reported.
 *
 * NEVER CONSTRUCT A TERRAIN FILENAME. The frame text is the authority. The obvious rule
 * (template + extension + a four-digit index) is wrong for a large minority of tiles --
 * SH1 and friends carry a second suffix -- and a constructed name silently misses them.
 */

int rt_tag(const char** p, const char* end, const char* tag,
                  char* out, int cap);

/* TEMPERAT/DESERT/WINTER -> the tileset file. SNOW and SAND have no remaster at all. */
static const char* rt_xml_for(const char* theater)
{
    if (!strcmp(theater, "TEMPERAT")) return "TD_TERRAIN_TEMPERATE.XML";
    if (!strcmp(theater, "DESERT"))   return "TD_TERRAIN_DESERT.XML";
    if (!strcmp(theater, "WINTER"))   return "TD_TERRAIN_WINTER.XML";
    return NULL;
}

static int rt_template_id(const char* name)
{
    int i;
    for (i = 0; i < EDIT_TEMPLATE_COUNT; i++)
        if (EDIT_TEMPLATES[i].name && !strcasecmp(EDIT_TEMPLATES[i].name, name))
            return i;
    return -1;
}

/* ---- resampling -------------------------------------------------------------------- */

void rt_box_rgb(const unsigned char* src, int sw, int sh,
                       unsigned char* dst, int dw, int dh);

void rt_alpha_up(const unsigned char* cart, int caw, int sx, int sy,
                        unsigned char* dst, int n);

/* ---- the atlas --------------------------------------------------------------------- */

typedef struct RtAtlas {
    unsigned char* rgba;    /* w*h*4, padded to powers of two for upload */
    int w, h;               /* padded */
    int uw, uh;             /* used, which is what the uv scale divides by */
    int placed, missing;
    /* The Enhanced sheet's VARIANTS (rt_build_atlas_enh): RT_VAR_INTS ints each, the bank
       slot, the variant (1 or 2), the template's width and height in cells, and the slot
       index the variant was placed at, in rows below the used height (uh). */
    int nvar;
    int* var;
} RtAtlas;
#define RT_VAR_INTS 5

RT_MAYBE_UNUSED static void rt_atlas_free(RtAtlas* a)
{
    if (!a) return;
    free(a->rgba);
    free(a->var);
    memset(a, 0, sizeof *a);
}

static int rt_pot(int v) { int p = 1; while (p < v) p *= 2; return p; }

RT_MAYBE_UNUSED int rt_build_atlas(const char* install, const char* theater,
                                          const unsigned char* cart, int caw, int cah,
                                          RtAtlas* out);

/* ---- THE ENHANCED TEXTURES ----------------------------------------------------------
 *
 * The 1995 tiles remastered at 30 texels a cell (tools/art/remaster/textures), shipped as
 * one pack per theater (tools/bakery/pack_remaster_terrain.py) and built into the same
 * sheet the Remastered art uses: tile 24k on a 26k pitch at k = 5, so every cell's UVs
 * address it unchanged. 30 is a quarter of 120, and the cell goes in by bilinear
 * interpolation, which is how the 30-texel texture would look sampled bilinearly itself.
 *
 * A bank slot the pack has no cell for (a template with no art in that theater's 1995
 * MIX, or one left blank) takes the 1995 cell from the DOS atlas, interpolated the same
 * way, so the sheet has no holes. Alpha is the cartridge's, as for the Remastered art:
 * the renderer cuts open water out of the ground and draws its own sea. */

#define RT_ENH_MAGIC "C3DT30\0\0"
/* The pack says its own cell size. A whole multiple of the 24-texel cell (144 = 24 x 6)
   goes into a sheet of that k one for one; any other size (the shipped 30) is
   interpolated into the k = 5 sheet. RT_ENH_KMAX caps the sheet: k = 10 is 240 a cell. */
#define RT_ENH_KMAX  10

void rt_bilinear_rgb(const unsigned char* src, int sw, int sh, int sstride,
                            unsigned char* dst, int dw, int dh);

void rt_place(RtAtlas* out, int slot, int ts, int gutter, int pitch,
                     const unsigned char* rgb, const unsigned char* alpha);

const char* rt_enh_path(const char* theater, char* buf, size_t n);

unsigned char* rt_enh_read(const char* theater, size_t* len, int* cell);

/* Whether a pack exists for the theater: the Visuals dialog greys the entry otherwise. */
RT_MAYBE_UNUSED static int rt_enh_available(const char* theater)
{
    char where[192];
    if (!theater || !theater[0]) return 0;
    return rt_enh_path(theater, where, sizeof where) != NULL;
}

RT_MAYBE_UNUSED int rt_build_atlas_enh(const char* theater,
                                              const unsigned char* cart, int caw, int cah,
                                              const unsigned char* dos, int daw, int dah,
                                              RtAtlas* out);

#endif /* OPENCNC3D_REMASTER_TEX_H */
