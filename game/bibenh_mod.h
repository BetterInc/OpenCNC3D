/* ================================================================================== *
 *  bibenh_mod.h -- the remastered building aprons, Enhanced only.
 *
 *  WHAT IT REPLACES. The cartridge draws the dirt apron in front of a bibbed building
 *  (BIB1 4x2, BIB2 3x2, BIB3 2x2 cells) from 24-texel frames with a 1-bit alpha key,
 *  alpha-blended over the ground and lit by the ground's own corner shade
 *  (smudge_mod.h). Under Enhanced, with the bib_enh dial on and bibenh.pack loaded,
 *  those three are drawn from new art instead:
 *
 *   - THE MS-DOS APRONS, one set per theater as the PC game had, redrawn at 50 percent
 *     more resolution (36 texels a cell; the pack says how many) with their own ragged
 *     outline and loose specks, so the apron keeps the shape it always had.
 *   - A SOFT EDGE: the outline carries a little partial alpha instead of a 1-bit key.
 *   - MULTIPLIED INTO THE GROUND: the ground already drawn under the apron is scaled by
 *     the art, so the grass or sand, its light and the shroud carry through the dirt
 *     instead of being painted over.
 *
 *  WHY A MULTIPLY ALONE IS NOT ENOUGH. The apron has to turn Enhanced's dark green grass
 *  brown: measured on the DOS terrain art Enhanced draws, the cartridge apron sits at
 *  3.98 x the red, 1.97 x the green and 2.03 x the blue of the ground it covers (K, per
 *  theater, in the pack). A multiply
 *  that does that to grass does it to everything under the apron: grey rock at the edge
 *  of a cliff comes out pink, and the reddish texels in the grass come out as red
 *  specks. So the apron is two passes, and bib_enh_cover (c) sets the split:
 *
 *   1. COVER. The painted dirt, alpha-blended at a * c and lit by the ground's shade,
 *      exactly as the cartridge draws its apron. On typical ground this alone would
 *      land at the old apron's colour.
 *   2. MULTIPLY. What cover left of the ground's own colour is corrected by
 *      H = K / ((1 - c) + c K), and the painting's detail rides on it at (1 - c):
 *
 *          M = (1 + (1 - c) (dirt / mean - 1)) * H
 *
 *  c = 0 is a pure multiply (every hue of the ground carries through); c = 1 is the
 *  painted dirt laid over the ground, as opaque as the fade. Whatever c is, over typical
 *  ground the apron comes out the old apron's colour.
 *
 *  THE MULTIPLY GOES UP TO 4 X. A plain multiply can only darken. Each apron cell is
 *  drawn TWICE with a doubled multiply,
 *
 *      dst' = dst * src + src * dst = dst * src * 2,  twice:  dst * (2 src)^2
 *
 *  i.e. glBlendFunc(GL_DST_COLOR, GL_SRC_COLOR), so the texel is 0.5 + a (sqrt(M)/2 - 0.5):
 *  128 leaves the ground as it is, and the fade takes the factor to neutral.
 *
 *  NO GROUND SHADE ON THE MULTIPLY. Its destination is the lit ground, so it carries the
 *  light already; shading it as well would darken the apron twice.
 *
 *  THE DIALS MOVE THE TEXTURES, NOT THE DRAW. bib_enh_strength scales a in both passes
 *  and bib_enh_cover sets c; the textures are rebuilt on the CPU and re-uploaded when
 *  either moves, because a doubled multiply has no vertex-colour form of "less", and the
 *  texture combiners that would give one are not on the Voodoo 2.
 *
 *  FRAMES. The engine's frame number for an apron cell is w + h * Width
 *  (SmudgeClass::Mark), so a cell's rectangle in the apron's texture is column
 *  frame % Width, row frame / Width. Each apron is its own texture, padded up to a
 *  power of two with neutral texels, so nothing bleeds between aprons.
 *
 *  TIER 1. Everything here is fixed function: per theater, textures of 256x128, 128x128
 *  and 128x128 after padding, immediate-mode triangles drawn three times, an ordinary alpha blend
 *  and a DST_COLOR / SRC_COLOR blend, both of which the Voodoo 2's blender has. In
 *  16-bit colour each multiply pass rounds to 5 or 6 bits, which may band the fade; a
 *  single multiply pass capped at 2 x, with the cover dial raised, is the fallback if it
 *  does. Absent on Win98 today only because Enhanced is.
 *
 *  A missing pack is announced ONCE and the cartridge's aprons are drawn as before.
 *
 *  WHY THE MULTIPLY ALONE TURNED ROADS PINK, and what Tier 2 draws instead. K is one
 *  colour ratio per theater, right for one ground colour only: the one it was
 *  calibrated on. The temperate K lifts red 3.3 x and green and blue about 1.9 x,
 *  which takes dark green grass to brown, but takes anything that is already brown or
 *  grey (a dirt road, bare earth, rock, the shore) to salmon pink, because that ground
 *  has no excess green for the red gain to cancel. Measured on the road in front of
 *  SCG15EA's Temple of Nod: ground (56, 51, 42) came out (111, 81, 72).
 *
 *  The cure has to know the ground under each pixel, which a blend cannot: so the
 *  Tier 2 path draws every apron cell ONCE through a shader that reads the ground
 *  already drawn there (a copy of the scene under the aprons' screen rectangle) and
 *  splits it into two parts. With L the ground's luminance and G the calibration
 *  ground's colour scaled to luminance 1 (in the pack, per theater):
 *
 *      gc = G * L                  the ground as the calibration colour, same brightness
 *      oc = cover(gc) * M          what the passes above make of THAT, exactly
 *      o  = oc + (1 - a c) (1 - f) Ms (g - gc)
 *
 *  gc goes through the cover and the multiply exactly as before, so on the ground K
 *  was calibrated on (g = gc) the apron is what it always was. The rest of the ground,
 *  its own colour away from the calibration colour (it has no luminance of its own),
 *  is carried through the multiply as a plain brightness gain Ms (the multiply's
 *  luminance gain on gc) instead of per channel, and only the share f of it the apron
 *  does NOT recolour: f is how far the apron takes gc toward the dirt's own colour.
 *  Where the multiply is neutral (the fade's edge, the cover dial at 1) f is 0 and
 *  the result is the old one; at an apron's core on a road the road's own colour is
 *  mostly replaced by the apron's, as it is on grass, and nothing turns pink.
 *
 *  TIER 1 has no shader and no copy of the scene, so it keeps the three passes above,
 *  and with them the pink cast on any ground that is not the calibration colour.
 * ================================================================================== */

#ifndef OPENCNC3D_BIBENH_MOD_H
#define OPENCNC3D_BIBENH_MOD_H

struct BibEnhApron {
    int      wcells, hcells;
    int      w, h;                      /* texels as baked */
    int      texw, texh;                /* padded to a power of two */
    float    mean[3];                   /* the dirt's mean over the fade, 0..1 */
    std::vector<unsigned char> rgba;    /* as baked: dirt RGB, fade A */
    GLuint   cover;                     /* the cover pass's texture */
    GLuint   mult;                      /* the multiply pass's texture */
};
struct BibEnhTheater {                  /* each theater has its own art, as on DOS */
    unsigned    theaterId;
    float       k[3];
    float       ground[3];              /* the ground K was calibrated on, luminance 1 */
    int         hasGround;              /* 0 for a version 3 pack, which has none */
    BibEnhApron ap[3];
};

extern std::vector<BibEnhTheater> g_beTh;
extern int   g_beCell;             /* texels per cell, read from the pack */
extern bool  g_beHave;
extern bool  g_beOn;           /* --nobibenh is the A/B */
extern bool  g_beHue;           /* --nobibhue / `bibhue 0`: the three passes only */
extern float g_beStrBuilt, g_beCoverBuilt;

static int bibenh_pot(int v) { int p = 1; while (p < v) p <<= 1; return p; }

GLuint bibenh_newtex(void);

void bibenh_free(void);

bool bibenh_read_apron(FILE* f, const char* path, const char* nm, int b, BibEnhApron& A);

bool bibenh_load(const char* path);

void bibenh_build(float str, float cover);

static const BibEnhTheater* bibenh_set_for(int theater)
{
    for (size_t i = 0; i < g_beTh.size(); i++)
        if ((int)g_beTh[i].theaterId == theater)
            return &g_beTh[i];
    return NULL;
}

extern const char* BIBENH_VS;

extern const char* BIBENH_FS;

extern GLuint g_beProg;
extern int    g_beProgTried;

GLuint bibenh_prog(void);

/* THE GROUND UNDER THE APRONS, copied out of the frame just before they draw. The
   texture is the viewport's size and only the aprons' rectangle is copied into it, at
   its own place, so the shader reads it at the fragment's own window position. Float
   when the scene target is (the post chain's high range), so nothing is clipped. */
extern GLuint g_beScene;
extern int    g_beSceneW, g_beSceneH, g_beSceneHdr;

void bibenh_grab(const GLint vp[4], const int r[4], int hdr);

/* WHAT THE LAST APRON DRAW DID, for `bibdump`: which path, how many cells, where. And
   on request (`bibdump arm`) a read-back of the aprons' rectangle before and after the
   draw, measured over the pixels the apron changed: the ground there, the result, and
   how many came out in the PINK BAND. The band is HSV hue below 22 or from 330 degrees,
   saturation at least 0.12, value at least 0.10: the salmon the road went to sits at
   hue 13 to 17, the approved apron on grass at 40 to 60, the dirt painting at 26.
   gate_bibhue.py uses the same band on the screen shot. */
struct BibEnhStat {
    int   path;              /* 0 nothing drawn, 1 the three passes, 2 the shader */
    int   cells, theater, hue;
    int   rect[4];
    int   armed, probed, px, pink;
    double ground[3], out[3];
};
extern BibEnhStat g_beStat;

int bibenh_pink(double r, double g, double b);

#endif /* OPENCNC3D_BIBENH_MOD_H */
