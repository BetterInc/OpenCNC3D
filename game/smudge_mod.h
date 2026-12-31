/* ================================================================================== *
 *  smudge_mod.h -- the cartridge's scorch marks, craters and building aprons.
 *
 *  The pack is bake_smudges.py's output: fifteen strips per theater, laid out as a
 *  fixed grid so no slot table is needed (column = frame, row = art index - 1).
 *
 *  THE ENGINE SIDE IS ALREADY TRUTHFUL, which is why this file is small. A smudge is
 *  per-CELL state (CellClass::Smudge / SmudgeData, cell.h:122) and the brain emits one
 *  SMUDGE|x|y|type|data line per such cell. `data` is the console's frame VERBATIM:
 *  SmudgeClass::Mark computes w + h * Class->Width for the multi-cell aprons and stacks
 *  craters by incrementing then clamping to 4, and the cartridge does the same
 *  arithmetic at ROM 0x16D824. So drawing is a lookup and nothing else.
 *
 *      art  = (type <= 11) ? type + 4 : type - 11
 *
 *  because the engine enumerates CRATER1..6, SCORCH1..6, BIB1..3 while the cartridge's
 *  terrain loader reads the bibs FIRST into slots 1..3 (terrainState+0xC068), then the
 *  craters, then the scorches.
 *
 *  RENDER RULES, all read out of the ROM rather than chosen:
 *
 *   - GEOMETRY: the console reuses the terrain cell's OWN four corner vertices, so the
 *     decal follows the hills exactly and needs no lift of its own.
 *   - DEPTH is ZMODE_DEC (rendermode low half 0x4E50): a hardware depth decal. GL's
 *     equivalent is glPolygonOffset, which is what this uses. There is deliberately NO
 *     invented Y bias; the console does not have one.
 *   - ALPHA: the cartridge sets G_AC_NONE (ROM 0x19CB70) and composites under FORCE_BL,
 *     i.e. it BLENDS rather than testing. We alpha-test at 0.5, which is EXACTLY
 *     equivalent here and only here, because the alpha in all thirty art files is a
 *     strict 1-bit key -- bake_smudges.py asserts that and refuses to bake anything
 *     else. It also costs Tier 1 nothing, where a blend would be one more state change
 *     per cell. Recorded as the swap it is.
 *   - COLOUR: texel * the terrain's own per-corner shade, no CM tint. The combiner is
 *     0xFC15FE2B/0xFFFFF3F9.
 *
 *  ONE DECAL PER CELL, and the cartridge's own priority (ROM 0x35E5C): a BIB beats
 *  everything, then an overlay (tiberium or a wall) beats a crater or a scorch. So a
 *  scorch under a tiberium field is not drawn -- the DOS original drew both, and
 *  following the console here is a decode, not a preference.
 *
 *  A missing pack is announced ONCE and nothing is drawn. Absent art must never look
 *  like working art.
 * ================================================================================== */

#ifndef OPENCNC3D_SMUDGE_MOD_H
#define OPENCNC3D_SMUDGE_MOD_H

struct SmudgeSet {
    unsigned    theaterId;
    int         texw, texh;     /* the sheet ON THE CARD: the gutter layout below, or the
                                   pack's own grid when the gutter is switched off */
    int         rawW, rawH;     /* the pack's own gutterless grid, as read off disk */
    int         slotW, slotH;   /* one frame's slot on the card, gutter included */
    int         gut;            /* texels of gutter on each side of a frame: 1 or 0 */
    GLuint      tex;
    int         nframes[16];
    /* The sheet as it came off disk, kept so the feathered alpha can be rebuilt when the
       dial moves. 192x360 RGBA per theater, so about 270 KB each: cheap against having to
       re-read the pack, and the alternative (feathering in place) would lose the original
       and make the dial one-way. */
    std::vector<unsigned char> raw;
};

extern std::vector<SmudgeSet> g_smSet;
extern int  g_smFW, g_smFH, g_smTypes, g_smMax;
extern bool g_smHave;
extern bool g_smOn;          /* --nosmudge is the A/B */

void smudge_feather(unsigned char* dst, const unsigned char* src,
                           int w, int h, int fw, int fh, float amount);

/* A ONE-TEXEL GUTTER ROUND EVERY FRAME, built at load, so bilinear filtering cannot
 * reach into the wrong art.
 *
 * WHY. The pack is a gutterless grid: frame after frame along a row, one row per smudge
 * type, and each cell's texture coordinates run exactly to its frame's edges. Under
 * GL_NEAREST that is exact. Under GL_LINEAR (the bilinear switch reaches this sheet) a
 * texel on a frame's edge is averaged half a texel into whatever lies beyond it: along
 * the top and bottom that is the NEXT SMUDGE TYPE's strip, which is different art and
 * partly transparent, and at the end of an apron row it is the first frame of the row
 * below. The result was a dark, partly cut line across every building apron at the join
 * between its two rows of cells and along its south edge, plus fainter lines at its
 * outer left and right edges.
 *
 * WHAT GOES IN THE GUTTER is what the texel beyond the edge really is on the ground.
 * An apron (types 12..14) is one picture cut into Width x Height cells, and the engine
 * numbers its cells w + h * Width, so the texel beyond a cell's edge is the matching
 * texel of the cell beside it in that picture: the internal joins filter across exactly
 * as one unbroken texture would. Beyond the apron's own outer edge, and for every crater
 * and scorch frame (each frame is a separate state of one cell, not a neighbour), the
 * edge texel is repeated: GL's clamp-to-edge, per frame.
 *
 * NEAREST IS UNCHANGED: every cell still reads the same texels it always read, they have
 * only moved one texel right and down per slot. --nobilfix drops the gutter and uploads
 * the pack's own grid, which is the A/B gate G451 renders against. */
static const int SMUDGE_BIB_W[3] = { 4, 3, 2 };  /* BIB1..3, tiberiandawn/sdata.cpp */
static const int SMUDGE_BIB_H[3] = { 2, 2, 2 };

void smudge_gutter(const SmudgeSet& s, const unsigned char* src,
                          std::vector<unsigned char>& out);

/* Re-upload every theater's sheet when the dial has moved, and only then. The compare is
   one float per frame; the rebuild is 270 KB of box blur and happens when a
   slider is dragged, which is not a frame budget anybody is counting. */
extern float g_smSoftApplied;

/* WHAT THE DECALS ARE ACTUALLY DRAWN WITH, as opposed to what the preset holds. Zero
   unless something pushes the dial in, and the only things that do are the Enhanced path
   the shipping binary boots through and the Visuals dialog -- exactly like the bilinear
   filter and the New HUD beside it.

   The reason is the same and it is load-bearing: a bare `cnc_eyes` run is a MEASURING
   INSTRUMENT and must keep the cartridge's own picture, or every pixel gate that has a
   scorch mark or a building apron in frame re-baselines the moment this default moves.
   G35 measures smudges directly. So the default lives in fx_defaults for the player and
   reaches the renderer only when a player's path applies it. */
extern float g_smSoftLive;
static void  decal_set_soft(float v) { g_smSoftLive = (v < 0.0f) ? 0.0f : v; }

void smudge_apply_soft(float amount);

bool smudge_load(const char* path);

void smudge_free(void);

/* The set for this scenario's theater, or none. The cartridge loads smudge art for
   TEMPERATE (2) and DESERT (0) only, and draws none in the others -- that is its own
   answer and not a gap, so an unmatched theater draws nothing rather than borrowing. */
static const SmudgeSet* smudge_set_for(int theater)
{
    for (size_t i = 0; i < g_smSet.size(); i++)
        if ((int)g_smSet[i].theaterId == theater)
            return &g_smSet[i];
    return NULL;
}

#endif /* OPENCNC3D_SMUDGE_MOD_H */
