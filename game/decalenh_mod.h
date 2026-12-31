/* ====================================================================================
 *  decalenh_mod.h -- Enhanced's remastered craters and scorch marks.
 *
 *  The 1995 PC game's CR1..CR6 and SC1..SC6, painted again at the resolution Enhanced draws
 *  the ground at (tools/art/remaster/decals, baked into decalenh.pack by bake_decalenh.py).
 *  Under Enhanced, with the decal_enh dial on and the pack loaded, draw_smudges hands every
 *  crater and scorch it has art for to draw_decalenh. Everything else about a smudge is
 *  unchanged: which cell, which frame, the console's priority against tiberium and walls,
 *  and the building aprons, which have their own remaster (bibenh_mod.h).
 *
 *  TWO LAYERS, because a decal laid over the ground never belongs to it: the eye finds the
 *  line where the painting stops and the ground starts.
 *    THE SOOT burns the ground: a doubled multiply (the ground times twice the texel), so
 *    mid-grey leaves it alone, darker chars it and lighter tints it, which is how the ring of
 *    scorched grass round a black heart is drawn. The grass or sand keeps its own grain under
 *    the burn and the burn fades into it with no edge at all. It covers the 3 x 3 cells round the decal's cell, each on
 *    its own four corners, so a burn spreads past its cell and is never cut by it. A scorch
 *    mark is soot alone; a crater lies on a blast.
 *    THE BODY, a crater's soil, is laid over that on its own cell as the cartridge's decal
 *    is laid, lit by the same per-corner shade and shroud, its edge faded into the ground.
 *
 *  THE TEXTURE IS PREMULTIPLIED AND MIPMAPPED, both built here from the pack's straight
 *  RGBA. A 144-texel decal seen from the default camera covers a few dozen pixels, so
 *  without a mip chain it shimmers; and a straight-alpha texture filtered across its soft
 *  edge pulls the colour of the transparent texels into the decal, a dark fringe. Each
 *  level is a 2x2 box of the premultiplied level above, and the pass blends ONE,
 *  ONE_MINUS_SRC_ALPHA. GL 1.1 calls only: the levels are uploaded one by one.
 *
 *  Tier 2 only in practice, as Enhanced is; nothing here needs more than fixed function.
 * ==================================================================================== */
#ifndef OPENCNC3D_DECALENH_MOD_H
#define OPENCNC3D_DECALENH_MOD_H
#include "decal_desert_blend.h"

enum { DECALENH_TYPES = 12, DECALENH_MAXFRAMES = 5 };

enum { DECALENH_BODY = 1, DECALENH_SOOT = 2 };

struct DecalEnhTheater {
    unsigned theaterId;
    int      texw, texh;                /* the body sheet */
    int      sootw, sooth;              /* the soot sheet */
    int      nframes[DECALENH_TYPES];   /* 0 = no remaster: the cartridge's art is drawn */
    int      layers[DECALENH_TYPES];    /* DECALENH_BODY | DECALENH_SOOT */
    GLuint   tex, soot;
    GLuint   sootSnow;                  /* the burn on snow (decalenh_snow_soot), or 0 */
};

extern std::vector<DecalEnhTheater> g_deTh;
extern int  g_deCell, g_deGutter;
extern int  g_deSootCell, g_deSootSpan, g_deSootGutter;
extern bool g_deHave;
extern bool g_deOn;            /* --nodecalenh is the A/B */
struct g_deStat_t { int path, cells; };
extern g_deStat_t g_deStat;   /* `decaldump`: this frame's pass */

void decalenh_free(void);

GLuint decalenh_upload(std::vector<unsigned char>& rgba, int w, int h, int nc = 4);

/* THE BURN ON SNOW, for a theater the pack has no set for (Red Alert's snow, which draws
   the temperate set): the temperate burn's char without its tint. The doubled multiply
   tints the ground wherever the painting is lighter than mid-grey, which on grass is the
   ring of scorched growth round a black heart; on white snow the same texels turn the
   snow peach, a glow round the crater rather than a burn. Here each texel is its own
   luminance and never lighter than mid-grey, so on snow a burn only darkens it, grey to
   black, and fades into it with the same soft edge. */
static void decalenh_snow_soot(std::vector<unsigned char>& rgb)
{
    for (size_t k = 0; k + 2 < rgb.size(); k += 3) {
        int l = (299 * rgb[k] + 587 * rgb[k + 1] + 114 * rgb[k + 2] + 500) / 1000;
        if (l > 128) l = 128;
        rgb[k] = rgb[k + 1] = rgb[k + 2] = (unsigned char)l;
    }
}

bool decalenh_inflate(FILE* f, std::vector<unsigned char>& out, size_t bytes);

/* WHICH SHEETS OF A SET GO ON THE CARD, asked of `want` per set by its theater number: the
   body, the burn, the burn on snow. A set with none wanted is read and checked like the
   others and then dropped, so decalenh_set_for never finds it; a sheet not wanted is never
   uploaded. No `want` uploads every sheet of every set. */
enum { DECALENH_WANT_BODY = 1, DECALENH_WANT_SOOT = 2, DECALENH_WANT_SNOW = 4,
       DECALENH_WANT_ALL = 7 };
typedef int (*DecalEnhWant)(unsigned theaterId);

bool decalenh_load(const char* path, bool snowToo = false, DecalEnhWant want = NULL);

static const DecalEnhTheater* decalenh_set_for(int theater)
{
    for (size_t i = 0; i < g_deTh.size(); i++)
        if ((int)g_deTh[i].theaterId == theater)
            return &g_deTh[i];
    return NULL;
}

/* Whether the remaster has art for this smudge: a crater or scorch (types 0..11) whose
   frame is in the strip. Anything else stays with the cartridge's pass. */
static bool decalenh_has(const DecalEnhTheater* de, int type, int frame)
{
    return de && type >= 0 && type < DECALENH_TYPES && frame >= 0
        && frame < de->nframes[type] && de->layers[type] != 0;
}

#endif
