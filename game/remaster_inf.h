/* ==================================================================================== *
 *  remaster_inf.h -- infantry sprites from the player's own Command & Conquer
 *  Remastered Collection.
 *
 *  WE SHIP NONE OF THIS ART. It is Electronic Arts' work in a product they sell. The
 *  archives are opened in the player's installation, at runtime, on the frame they choose
 *  "Remastered" infantry; the strips that come out live in memory and nowhere else.
 *  remaster.h finds the install; remaster_tex.h's RtMeg reads the container.
 *
 *  THIS IS A SECOND BAKER FOR dosinf_mod.h's OWN FORMAT, not a new sprite system, and
 *  that is the decision the whole file rests on. It emits DosStrip records with identical
 *  semantics -- a uniform grid cell, the cell symmetric about Draw_It's anchor, the
 *  bottom row on the ground -- and installs them in the same table the DOS art uses. So
 *  dosinf_draw_sprite, infantry_quad_size, the shadow emitter, picking, health bars and
 *  the codex page all keep working untouched, and the only thing that changes is which
 *  pixels are in the strip.
 *
 *  WHAT THE ART ACTUALLY IS, measured off a real install and not from documentation:
 *
 *    DATA\ART\TEXTURES\SRGB\TIBERIAN_DAWN\UNITS\<NAME>.ZIP   one per type, stored
 *      uncompressed inside the MEG, holding <name>-NNNN.tga and <name>-NNNN.meta.
 *    the .meta   JSON: {"size":[267,208],"crop":[101,44,166,114]} -- the logical frame
 *      and the crop box of the non-empty region. The TGA is exactly the crop.
 *    the .tga    uncompressed 32-bit BGRA, bottom-left origin (descriptor 0x00), soft
 *      alpha. One signature across every infantry frame.
 *    the index   DATA\XML\TILESETS\TD_UNITS.XML maps (Name, Shape) -> one frame, and
 *      Shape IS the SHP frame index. Counts match our own art exactly: E1 532, E2/E4/E5
 *      660, E3 548, E6 248, RMBO 468, C1..C10 and DELPHI 375, MOEBIUS and CHAN 258.
 *
 *  THREE THINGS THAT LOOK EASY AND ARE NOT:
 *
 *  1. OUR FRAME NUMBER IS STRIP-LOCAL. dosinf_draw_sprite computes
 *     facenum * stages + stage against a strip, while the Remaster is indexed by the
 *     SHP frame. The (Frame, Count, Jump) triples that bridge them live only in the
 *     baker, so they are GENERATED into dosinf_dotable.h from the brain's own idata.cpp
 *     rather than transcribed. shp = Frame + facenum*Jump + stage.
 *
 *  2. THE CROP BOTTOM IS NOT THE GROUND LINE, and every action's crop bottom is a
 *     DIFFERENT row. Each frame is a tight crop of a logical canvas that is constant per
 *     type, so a crop box says nothing on its own about where the man's feet are; and an
 *     attack pose's crop reaches well below them, because the muzzle flash, the flame jet
 *     and the rocket exhaust are drawn into the frame. Standing each strip's own bottom
 *     row on the terrain therefore lifts the man by that overhang the moment he fires --
 *     39 logical rows for E1's prone fire, 47 for E4's standing flame, measured. So the
 *     type gets ONE anchor, read off its STAND action (ri_type_anchor), and every strip
 *     carries its offset from that anchor (RiSheet::ox / ::drop) for the draw to apply.
 *
 *  3. ZIP MEMBERS ARE RAW DEFLATE. The tree's existing zlib calls (edit_mod.h's
 *     uncompress, cnc_eyes.cpp's compress2) are the RFC1950 wrapped form and fail on
 *     every one of these. inflateInit2 with a negative window bit count is the one that
 *     works; copying the existing call sites will not.
 *
 *  HOUSE COLOUR IS OURS, NOT EA'S, and this is deliberate. The Remaster ships one green
 *  sprite per type and recolours it from CNCTDTEAMCOLORS.XML, which knows GOOD, BAD_UNIT,
 *  BAD_STRUCTURE, NEUTRAL and MULTI1..6. That table cannot express what this engine
 *  already does: eight PlayerColorType seats, of which GOLD/LTBLUE are baked rows and the
 *  other six are built at runtime by dosinf_livery_build recognising KEY_BAND and
 *  rewriting it to LIVERY_BAND. EA's set collapses several of those onto one shift and
 *  has nothing for GREY or BROWN, which are default skirmish seats; and its GDI gold sits
 *  closer to our ORANGE than to our GOLD, which would put a rifleman a different colour
 *  from his own radar blip and his own tank. So the green uniform is recognised here and
 *  rewritten to the SAME LIVERY_BAND the DOS art uses, and all three art sets agree.
 * ==================================================================================== */
#ifndef OPENCNC3D_REMASTER_INF_H
#define OPENCNC3D_REMASTER_INF_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "remaster.h"
#include "remaster_tex.h"       /* RtMeg: the MEG container reader */

/* How big a remastered man draws against the DOS one whose footprint he inherits. 1.0 is
   the exact arithmetic match; 0.8 is what looks right beside the 1995 sprites. */
#define RI_SIZE 0.8f

#if defined(__GNUC__) || defined(__clang__)
#define RI_MAYBE_UNUSED __attribute__((unused))
#else
#define RI_MAYBE_UNUSED
#endif

/* ---- ZIP ---------------------------------------------------------------------------
 *
 * Enough of the format to walk one archive held wholly in memory: find the end-of-central
 * -directory record, walk the central directory, and inflate a member by name. No ZIP64
 * (none of these archives needs it) and no encryption. Anything unexpected is refused
 * rather than guessed at.
 */

typedef struct RiZipEnt {
    char         name[64];
    unsigned int comp, uncomp, lho, method, crc;
} RiZipEnt;

typedef struct RiZip {
    const unsigned char* b;
    unsigned int         n;
    RiZipEnt*            e;
    int                  ne;
} RiZip;

static unsigned int ri_u32(const unsigned char* p) {
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8)
         | ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
}
static unsigned int ri_u16(const unsigned char* p) {
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8);
}

static void ri_zip_close(RiZip* z) { if (z) { free(z->e); memset(z, 0, sizeof *z); } }

int ri_zip_open(RiZip* z, const unsigned char* buf, unsigned int len);

int ri_zip_read(const RiZip* z, const RiZipEnt* e, unsigned char* out);

static const RiZipEnt* ri_zip_find(const RiZip* z, const char* name)
{
    int i;
    for (i = 0; i < z->ne; i++)
        if (!strcasecmp(z->e[i].name, name)) return &z->e[i];
    return NULL;
}

/* ---- the sprite's own two files ---------------------------------------------------- */

typedef struct RiFrame {
    int  sw, sh;            /* the LOGICAL frame, constant per type */
    int  cx0, cy0, cx1, cy1;/* the crop box inside it */
    int  w, h;              /* == cx1-cx0, cy1-cy0 */
    unsigned char* rgba;    /* w*h*4, top-left origin, straight RGBA */
} RiFrame;

static void ri_frame_free(RiFrame* f) { if (f) { free(f->rgba); memset(f, 0, sizeof *f); } }

int ri_meta(const char* s, RiFrame* f);

int ri_tga(const unsigned char* t, unsigned int len, RiFrame* f);

/* ---- the uniform, recoloured to OUR livery -----------------------------------------
 *
 * The Remaster ships one sprite per type wearing a GREEN uniform and derives every house
 * from it. We do the same thing, but to OUR eight PlayerColorType seats rather than EA's
 * ten team colours, for the reason in the header: EA's set cannot express eight, and its
 * GDI gold is nearer our ORANGE than our GOLD, which would leave a rifleman a different
 * colour from his own radar blip and his own tank.
 *
 * FINDING THE UNIFORM. The green is a single hue band. CNCTDTEAMCOLORS.XML brackets it
 * with two colours whose hues are 104.4 and 133.2 degrees, and that band is what every
 * house shift in that file operates on, so it is EA's own answer to "which texels are the
 * uniform" and is used here as such -- read once from the install rather than written
 * down, so a patch that moves the uniform moves this with it.
 *
 * That band is also the civilian test. Measured across a real install it selects 15..52%
 * of the body texels of E1..E6 and RMBO and EXACTLY NONE of C1..C10, DELPHI, MOEBIUS and
 * CHAN -- which reproduces, with no table at all, the same "does this type wear a
 * uniform" answer the DOS pack derives from its two house rows disagreeing.
 *
 * MAPPING IT. A livery is a sixteen-entry ramp and entries 0..7 are its main light-to-dark
 * run. A uniform texel's own brightness, normalised over the range the uniform actually
 * occupies in that frame, indexes that run and is INTERPOLATED between neighbours. A hard
 * eight-step lookup would quantise the Remaster's smooth shading back to 1995 banding,
 * which is the whole thing this art was chosen for; interpolating keeps the gradient and
 * still lands on our exact colours at both ends.
 */

typedef struct RiBand { float h0, h1; } RiBand;      /* the uniform hue band, in turns */

void ri_rgb2hsv(float r, float g, float b, float* h, float* s, float* v);

/* Is this texel part of the uniform? Hue inside the band and enough saturation to have a
   hue worth trusting -- a near-grey texel has a meaningless one and must not be caught,
   or boots and rifles get painted too. */
RI_MAYBE_UNUSED static int ri_is_uniform(const unsigned char* p, const RiBand* b)
{
    float h, s, v;
    if (p[3] < 8) return 0;
    ri_rgb2hsv(p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f, &h, &s, &v);
    return s >= 0.20f && v >= 0.05f && h >= b->h0 && h <= b->h1;
}

RI_MAYBE_UNUSED void ri_livery(unsigned char* rgba, int w, int h,
                                      const RiBand* band,
                                      const unsigned char ramp[16][3]);

RI_MAYBE_UNUSED int ri_read_band(RtMeg* cfg, RiBand* out);

/* ---- one strip -----------------------------------------------------------------------
 *
 * A DosStrip is a GRID: `frames` cells of fw x fh across `cols` columns of one texture,
 * addressed facing-major as facenum*stages + stage. Everything downstream -- the draw,
 * picking, health bars, the shadow, the codex page -- reads that geometry, so the
 * Remastered art is built into the same shape rather than a new one.
 *
 * THE CELL IS THE UNION OF EVERY FRAME'S CROP, IN LOGICAL COORDINATES. Each Remastered
 * frame is a tight crop of a logical frame that is constant per type, and the crops
 * differ frame to frame -- E1 alone has 85 distinct crop widths. Aligning them by their
 * own crop boxes would make the man jitter as he animates. Aligning them inside the
 * logical frame is exact, and taking the union of the crops rather than the whole logical
 * frame throws away only margin that is empty in every frame of the strip.
 *
 * THE WORLD SIZE IS THE DOS STRIP'S, NOT THE ART'S. infantry_quad_size sizes the man from
 * fw / sprite_texels_per_unit(), and that divisor is a global 24. A remastered frame is
 * about five times the DOS one, so left alone it would draw a man five times too big.
 * The strip therefore carries its OWN texels-per-unit, derived from the DOS strip it
 * replaces: tpu = rm_fw * 24 / dos_fw. Same footprint on the ground, five times the
 * texels inside it. A DOS strip leaves the field zero and the global constant stands.
 */

typedef struct RiSheet {
    unsigned char* rgba;
    int   texw, texh;                 /* power of two */
    int   frames, facings, stages;
    int   fw, fh, cols;
    float tpu;                        /* texels per world unit for THIS strip */
    float ox, drop;                   /* the cell against the type's anchor; see below */
} RiSheet;

RI_MAYBE_UNUSED static void ri_sheet_free(RiSheet* s)
{
    if (!s) return;
    free(s->rgba);
    memset(s, 0, sizeof *s);
}

static int ri_pot(int v) { int p = 1; while (p < v) p *= 2; return p; }

int ri_load_frame(const RiZip* z, const char* lowty, int shp, RiFrame* f);

int ri_action_box(const RiZip* z, const char* lowty, const short row[3],
                         int box[4]);

/* The same box as a width and a height, for the one caller that wants only the scale. */
RI_MAYBE_UNUSED static int ri_union_box(const RiZip* z, const char* lowty,
                                        const short row[3], int* w, int* h)
{
    int b[4];
    if (!ri_action_box(z, lowty, row, b)) return 0;
    *w = b[2] - b[0]; *h = b[3] - b[1];
    return 1;
}

RI_MAYBE_UNUSED int ri_type_anchor(const RiZip* z, const char* lowty,
                                          const short stand[3], int* ax, int* ay);

RI_MAYBE_UNUSED int ri_build_strip(const RiZip* z, const char* lowty,
                                          const short row[3], int dos_fw,
                                          const RiBand* band,
                                          const unsigned char ramp[16][3],
                                          float tpu, int ax, int ay, RiSheet* out);

#endif /* OPENCNC3D_REMASTER_INF_H */
