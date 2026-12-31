/* eyes_infantry_art.cpp -- soldier art and faction colours.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- dosinf_mod.h ---------- */

/* Live (non-death) engine DoType -> anim slot, defines.h:1523: 2 PRONE,
   4 FIRE_WEAPON, 5 LIE_DOWN, 6 CRAWL, 7 GET_UP, 8 FIRE_PRONE. Everything else
   (stand/guard/walk/idles/gestures) returns -1: the caller keeps its own
   movement-based STAND/WALK pick, exactly the v1 behaviour. */
int dosinf_live_slot(int doing)
{
    switch (doing) {
    case 2: return DA_PRONE;
    case 4: return DA_FIRE;
    case 5: return DA_LIE_DOWN;
    case 6: return DA_CRAWL;
    case 7: return DA_GET_UP;
    case 8: return DA_FIRE_PRONE;
    /* DO_IDLE1 / DO_IDLE2, defines.h rows 9 and 10. The engine picks one out of the
       guard state machine (infantry.cpp Do_Action(DO_IDLE1)) and drives it with the same
       Fetch_Stage() every other live Do uses, so the caller's existing `anim == live`
       stage path already animates them with no further plumbing. */
    case 9: return DA_IDLE1;
    case 10: return DA_IDLE2;
    default: return -1;
    }
}

bool g_dosinfOn = false;
unsigned char g_dosPal8[768];

/* const.cpp:211 Facing32[256] -- DirType 0..255 to the 32-facing wheel, including
   Westwood's 3D-Studio 45-degree distortion compensation. Transcribed verbatim. */
const unsigned char DOSINF_Facing32[256] = {
    0,  0,  0,  0,  0,  1,  1,  1,  1,  1,  1,  1,  1,  1,  2,  2,  2,  2,  2,  2,  2,  2,  3,  3,  3,  3,  3,  3,  3,
    3,  3,  3,  3,  4,  4,  4,  4,  4,  4,  5,  5,  5,  5,  5,  5,  5,  6,  6,  6,  6,  6,  6,  6,  7,  7,  7,  7,  7,
    7,  7,  8,  8,  8,  8,  8,  8,  8,  9,  9,  9,  9,  9,  9,  9,  10, 10, 10, 10, 10, 10, 10, 11, 11, 11, 11, 11, 11,
    11, 12, 12, 12, 12, 12, 12, 12, 12, 13, 13, 13, 13, 13, 13, 13, 13, 14, 14, 14, 14, 14, 14, 14, 14, 14, 15, 15, 15,
    15, 15, 15, 15, 15, 15, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 17, 17, 17, 17, 17, 17, 17, 17, 17, 18, 18, 18,
    18, 18, 18, 18, 18, 18, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 20, 20, 20, 20, 20, 20, 21, 21, 21, 21, 21, 21, 21,
    22, 22, 22, 22, 22, 22, 22, 23, 23, 23, 23, 23, 23, 23, 24, 24, 24, 24, 24, 24, 24, 25, 25, 25, 25, 25, 25, 25, 26,
    26, 26, 26, 26, 26, 26, 27, 27, 27, 27, 27, 27, 27, 28, 28, 28, 28, 28, 28, 28, 28, 29, 29, 29, 29, 29, 29, 29, 29,
    30, 30, 30, 30, 30, 30, 30, 30, 30, 31, 31, 31, 31, 31, 31, 31, 31, 31, 0,  0,  0,  0,  0,  0};

const int DOSINF_HumanShape[32] = {0, 0, 7, 7, 7, 7, 6, 6, 6, 6, 5, 5, 5, 5, 5, 4,
                                          4, 4, 3, 3, 3, 3, 2, 2, 2, 2, 1, 1, 1, 1, 1, 0};

/* Engine DoType -> death slot. PUNCH_DEATH (17) and KICK_DEATH (20) have no strip in
   the pack (hand-to-hand only); they borrow the gun death rather than vanishing. */
int dosinf_death_slot(int doing)
{
    switch (doing) {
    case 23: return DA_D_EXPL;
    case 24: return DA_D_EXPL2;      /* differs from EXPL only for E6 */
    case 25: return DA_D_GREN;
    case 26: return DA_D_FIRE;
    default: return DA_D_GUN;        /* 22, and the 17/20 fallback */
    }
}

/* keep_index says whether the 8-bit source survives the load. It is the input
   dosinf_livery_build needs and NOTHING else reads it, so outside a skirmish it is
   4.7 MB read, converted and thrown away. Allocating and freeing it anyway cost a
   measured 10.6 MB of extra RSS on every boot/shutdown cycle -- the allocator does not
   hand those pages back -- which took G6's round-trip growth from 19608 KiB to
   30232 KiB against a 30000 limit. So the caller says up front whether it wants it, and
   when it does not the strips are read through one reused scratch buffer instead. */
bool dosinf_load(const char* path, bool keep_index)
{
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "dosinf: cannot open %s -- keeping the N64 infantry\n", path);
        return false;
    }
    char magic[8];
    if (!dosinf_read(f, magic, 8, path)) return false;
    if (memcmp(magic, "DOSINF01", 8) != 0) {
        fprintf(stderr, "dosinf: bad magic in %s (want DOSINF01)\n", path);
        fclose(f);
        return false;
    }
    uint32_t ver = 0, nstrip = 0, ntype = 0;
    if (!dosinf_read(f, &ver, 4, path)) return false;
    if (!dosinf_read(f, &nstrip, 4, path)) return false;
    if (!dosinf_read(f, &ntype, 4, path)) return false;
    if (ver != 4) {
        /* v2 added the FIRE slot and the per-strip src_stages field; v3 widened the
           per-strip name from 16 to 24 bytes (MOEBIUS_D_EXPL2#0 is 17) when the three
           named characters landed. Either older pack would misparse from here on.
           Loud fallback, never a quiet garble. */
        fprintf(stderr, "dosinf: %s is pack version %u, this build wants 4 -- "
                        "rebake with bake_dosinfantry.py; keeping the N64 infantry\n",
                path, ver);
        fclose(f);
        return false;
    }
    unsigned char pal6[768];
    if (!dosinf_read(f, pal6, 768, path)) return false;
    if (!dosinf_read(f, g_dosPal8, 768, path)) return false;

    g_dosStrips.resize(nstrip);
    g_dosIdx.clear();
    if (keep_index) g_dosIdx.resize(nstrip);
    std::vector<unsigned char> rgba;
    std::vector<unsigned char> scratch;   /* one buffer, reused, when nothing keeps the index */
    for (uint32_t i = 0; i < nstrip; i++) {
        DosStrip& s = g_dosStrips[i];
        memset(s.name, 0, sizeof(s.name));
        /* dosinf_free clears g_dosStrips, so resize() value-initialises and these are
           already zero on every path today. Cleared explicitly anyway, because the cost
           is nothing and the alternative is a live GL handle inherited by a strip that
           did not upload it. */
        memset(s.gl_extra, 0, sizeof(s.gl_extra));
        if (!dosinf_read(f, s.name, 24, path)) return false;
        uint32_t q[9];
        if (!dosinf_read(f, q, sizeof(q), path)) return false;
        s.frames = (int)q[0]; s.facings = (int)q[1]; s.stages = (int)q[2];
        s.fw = (int)q[3]; s.fh = (int)q[4]; s.cols = (int)q[5];
        s.texw = (int)q[6]; s.texh = (int)q[7];
        s.src_stages = (int)q[8];
        if (s.src_stages < s.stages) s.src_stages = s.stages;
        std::vector<unsigned char>& idx = keep_index ? g_dosIdx[i] : scratch;
        idx.resize((size_t)s.texw * s.texh);
        if (!dosinf_read(f, &idx[0], idx.size(), path)) return false;

        /* 8-bit palette indices -> RGBA once, at load. Index 0 transparent, index 4
           the DOS ghost shadow: both alpha 0 (see the header comment). */
        rgba.resize(idx.size() * 4);
        for (size_t p = 0; p < idx.size(); p++) {
            const unsigned v = idx[p];
            unsigned char* o = &rgba[p * 4];
            if (v == 0 || v == 4) {
                o[0] = o[1] = o[2] = o[3] = 0;
            } else {
                o[0] = g_dosPal8[v * 3];
                o[1] = g_dosPal8[v * 3 + 1];
                o[2] = g_dosPal8[v * 3 + 2];
                o[3] = 255;
            }
        }
        /* Bleed the artwork's colour into the transparent texels before it goes
           up, so bilinear has something to average that is not a key colour.
           No-op for the nearest path. See fx_bleed_rgba. */
        fx_bleed_rgba(&rgba[0], s.texw, s.texh, 4);
        glGenTextures(1, &s.gl);
        glBindTexture(GL_TEXTURE_2D, s.gl);
        /* NEAREST, ALWAYS, AND NOT REGISTERED WITH THE BILINEAR SWITCH: infantry
           sprites are deliberately left out of bilinear filtering.
           These are 1995 DOS SHP frames -- a rifleman is about twenty pixels
           tall -- and smoothing them does to a man what it would do to the sidebar:
           there is not enough art there to interpolate, so it reads as a smear rather
           than as detail. That is the same judgement the sidebar, the cameos, the fonts,
           the cursors and the menus already got.

           The exclusion is BY OMISSION, which is fx_filter.h's own design: a texture
           that is never handed to fx_filter_note is not in the register, and the switch
           cannot reach it however it is flipped. There is no "is this a sprite?"
           predicate for a later change to get wrong.

           fx_bleed_rgba above stays. It is a no-op for the nearest path and costs
           nothing, and leaving it means the decision here is one line to revisit rather
           than two. */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        /* GL_CLAMP, not GL_CLAMP_TO_EDGE: the Win98/Voodoo2 GL debt ledger (see the
           wrap_mode comment in cnc_eyes.cpp) is a closed set of four audited call
           sites and this loader must not grow it. With GL_NEAREST sampling and
           frame rects laid out on a grid the two are pixel-identical here: no
           sample point ever reaches the texture border, so the border colour that
           GL_CLAMP could theoretically expose never participates. */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, s.texw, s.texh, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, &rgba[0]);
    }

    for (uint32_t i = 0; i < ntype; i++) {
        char ini[9] = {0};
        if (!dosinf_read(f, ini, 8, path)) return false;
        DosInfType t;
        for (int r = 0; r < 2; r++)
            for (int a = 0; a < DA_COUNT; a++) {
                int32_t v;
                if (!dosinf_read(f, &v, 4, path)) return false;
                if (v >= (int32_t)nstrip) {
                    fprintf(stderr, "dosinf: %s slot %d/%d out of range\n", ini, r, a);
                    fclose(f);
                    return false;
                }
                t.strip[r][a] = (int)v;
            }
        g_dosInfTypes[ini] = t;
    }
    fclose(f);
    fprintf(stderr, "dosinf %s: %u strips, %u infantry types -- DOS infantry ON\n",
            path, nstrip, ntype);
    g_dosinfOn = true;
    return true;
}

/* Undo dosinf_load. One texture per strip was uploaded, so one glDeleteTextures per
   strip goes back. Needs the SAME live GL context the upload happened on: the app
   shell keeps exactly one, for exactly this reason. */
void dosinf_free(void)
{
    for (size_t i = 0; i < g_dosStrips.size(); i++) {
        if (g_dosStrips[i].gl)
            glDeleteTextures(1, &g_dosStrips[i].gl);
        /* The team-colour sheets go back the same way and on the same context. */
        for (int c = 0; c < 7; c++)
            if (g_dosStrips[i].gl_extra[c])
                glDeleteTextures(1, &g_dosStrips[i].gl_extra[c]);
    }
    g_dosStrips.clear();
    g_dosIdx.clear();
    g_dosInfTypes.clear();
    g_dosinfOn = false;
}

/* ---------- n64inf_mod.h ---------- */

/* The engine's DoType (defines.h: 2 PRONE, 4 FIRE_WEAPON, 6 CRAWL, 8 FIRE_PRONE) to a
   slot, -1 for every Do the scenario pack's strips already answer. */
int n64inf_slot(int doing)
{
    switch (doing) {
    case 2: return N64A_PRONE;
    case 4: return N64A_FIRE;
    case 6: return N64A_CRAWL;
    case 8: return N64A_FIRE_PRONE;
    default: return -1;
    }
}

/* Undo n64inf_load, on the same live GL context the upload used. */
void n64inf_free(void)
{
    for (size_t i = 0; i < g_n64Strips.size(); i++) {
        for (int c = 0; c < 7; c++)
            if (g_n64Strips[i].gl_livery[c]) {
                fx_filter_forget(g_n64Strips[i].gl_livery[c]);
                glDeleteTextures(1, &g_n64Strips[i].gl_livery[c]);
            }
        if (g_n64Strips[i].gl) {
            fx_filter_forget(g_n64Strips[i].gl);
            glDeleteTextures(1, &g_n64Strips[i].gl);
        }
    }
    g_n64Strips.clear();
    g_n64InfTypes.clear();
}

/* A missing or unreadable pack is one line on stderr, and the cartridge soldiers stand
   while they fight, which is what they did before this pack existed. */
bool n64inf_load(const char* path)
{
    n64inf_free();          /* a second boot without a teardown must not orphan the first */
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "n64inf: cannot open %s -- the cartridge infantry will not "
                        "show firing, prone or crawling\n", path);
        return false;
    }
    char magic[8];
    uint32_t hdr[3];
    if (!n64inf_read(f, magic, 8, path) || !n64inf_read(f, hdr, sizeof hdr, path))
        return false;
    if (memcmp(magic, "N64INF01", 8) != 0 || hdr[0] != 1) {
        fprintf(stderr, "n64inf: %s is not a version 1 N64INF01 pack -- rebake with "
                        "game/bake_n64infantry.py\n", path);
        fclose(f);
        return false;
    }
    const uint32_t nstrip = hdr[1], ntype = hdr[2];
    g_n64Strips.resize(nstrip);
    std::vector<unsigned char> rgba;
    for (uint32_t i = 0; i < nstrip; i++) {
        N64InfStrip& s = g_n64Strips[i];
        memset(s.name, 0, sizeof s.name);
        uint32_t q[6];
        if (!n64inf_read(f, s.name, 16, path) || !n64inf_read(f, q, sizeof q, path))
            return false;
        s.frames = (int)q[0]; s.facings = (int)q[1]; s.fw = (int)q[2]; s.fh = (int)q[3];
        s.texw = (int)q[4]; s.texh = (int)q[5];
        rgba.resize((size_t)s.texw * s.texh * 4);
        if (!n64inf_read(f, &rgba[0], rgba.size(), path)) return false;
        s.rgba = rgba;  /* authored paired decode, before alpha bleed */
        /* Uploaded exactly as load_pack uploads the scenario pack's own strips, so the
           two sets of cartridge frames filter and bleed alike under the F5 switch. */
        fx_bleed_rgba(&rgba[0], s.texw, s.texh, 4);
        glGenTextures(1, &s.gl);
        glBindTexture(GL_TEXTURE_2D, s.gl);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fx_filter_mode(GL_NEAREST));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fx_filter_mode(GL_NEAREST));
        fx_filter_note(s.gl, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, s.texw, s.texh, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, &rgba[0]);
    }
    for (uint32_t i = 0; i < ntype; i++) {
        char code[9] = {0};
        N64InfType t;
        if (!n64inf_read(f, code, 8, path) || !n64inf_read(f, t.strip, sizeof t.strip, path)
            || !n64inf_read(f, t.lift, sizeof t.lift, path))
            return false;
        for (int r = 0; r < 2; r++)
            for (int a = 0; a < N64A_COUNT; a++)
                if (t.strip[r][a] >= (int)nstrip) {
                    fprintf(stderr, "n64inf: %s slot %d/%d out of range\n", code, r, a);
                    fclose(f);
                    return false;
                }
        g_n64InfTypes[code] = t;
    }
    fclose(f);
    fprintf(stderr, "n64inf %s: %u strips, %u infantry types\n", path, nstrip, ntype);
    return true;
}

/* The cartridge's strip for what the engine has this man doing, or NULL to keep the
   stand/run pick, and its anchor byte in *lift. `row` is sprite_house's, the same row the
   scenario pack is read by. */
const N64InfStrip* n64inf_strip(const char* type, int row, int doing, int* lift)
{
    *lift = 0;
    const int slot = n64inf_slot(doing);
    if (slot < 0 || row < 0 || row > 1) return NULL;
    std::map<std::string, N64InfType>::const_iterator it = g_n64InfTypes.find(type);
    if (it == g_n64InfTypes.end()) return NULL;
    const int si = it->second.strip[row][slot];
    if (si < 0 || si >= (int)g_n64Strips.size()) return NULL;
    *lift = it->second.lift[slot];
    return &g_n64Strips[si];
}

/* ---------- dosmake_mod.h ---------- */

bool g_dosmakeOn = false;

bool dosmake_load(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "dosmake: cannot open %s -- buildings will pop in finished, "
                        "as before\n", path);
        return false;
    }
    char magic[8];
    if (!dosmake_read(f, magic, 8, path)) return false;
    if (memcmp(magic, "DOSMAKE1", 8) != 0) {
        fprintf(stderr, "dosmake: bad magic in %s (want DOSMAKE1 -- re-run "
                        "bake_dosmake.py)\n", path);
        fclose(f);
        return false;
    }
    uint32_t ver = 0, nstrip = 0, ntype = 0;
    if (!dosmake_read(f, &ver, 4, path)) return false;
    if (!dosmake_read(f, &nstrip, 4, path)) return false;
    if (!dosmake_read(f, &ntype, 4, path)) return false;
    if (ver != 1) {
        fprintf(stderr, "dosmake: %s is pack version %u, this build wants 1 -- "
                        "rebake; buildings pop in finished\n", path, ver);
        fclose(f);
        return false;
    }
    unsigned char pal6[768], pal8[768];
    if (!dosmake_read(f, pal6, 768, path)) return false;
    if (!dosmake_read(f, pal8, 768, path)) return false;

    g_dosMakeStrips.resize(nstrip);
    std::vector<unsigned char> idx, rgba;
    for (uint32_t i = 0; i < nstrip; i++) {
        DosMakeStrip& s = g_dosMakeStrips[i];
        memset(&s, 0, sizeof(s));
        if (!dosmake_read(f, s.name, 16, path)) return false;
        uint32_t q[8];
        if (!dosmake_read(f, q, sizeof(q), path)) return false;
        s.frames = (int)q[0]; s.fw = (int)q[1]; s.fh = (int)q[2];
        s.cols = (int)q[3]; s.rows = (int)q[4];
        s.texw = (int)q[5]; s.texh = (int)q[6]; s.nsheets = (int)q[7];
        if (s.nsheets > DOSMAKE_MAX_SHEETS) {
            fprintf(stderr, "dosmake: %s wants %d sheets (limit %d)\n",
                    s.name, s.nsheets, DOSMAKE_MAX_SHEETS);
            fclose(f);
            return false;
        }
        idx.resize((size_t)s.texw * s.texh);
        rgba.resize(idx.size() * 4);
        for (int sh = 0; sh < s.nsheets; sh++) {
            if (!dosmake_read(f, &idx[0], idx.size(), path)) return false;
            for (size_t p = 0; p < idx.size(); p++) {
                const unsigned v = idx[p];
                unsigned char* o = &rgba[p * 4];
                if (v == 0 || v == 4) {
                    o[0] = o[1] = o[2] = o[3] = 0;
                } else {
                    o[0] = pal8[v * 3];
                    o[1] = pal8[v * 3 + 1];
                    o[2] = pal8[v * 3 + 2];
                    o[3] = 255;
                }
            }
            glGenTextures(1, &s.gl[sh]);
            glBindTexture(GL_TEXTURE_2D, s.gl[sh]);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fx_filter_mode(GL_NEAREST));
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fx_filter_mode(GL_NEAREST));
            fx_filter_note(s.gl[sh], GL_NEAREST);   /* the F5 bilinear toggle reaches it */
            /* GL_CLAMP on purpose: same audited-ledger reasoning as dosinf_mod.h --
               grid layout + GL_NEAREST means no sample ever reaches the border. */
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, s.texw, s.texh, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, &rgba[0]);
        }
    }

    for (uint32_t i = 0; i < ntype; i++) {
        char ini[9] = {0};
        if (!dosmake_read(f, ini, 8, path)) return false;
        DosMakeType t;
        for (int r = 0; r < 2; r++) {
            int32_t v;
            if (!dosmake_read(f, &v, 4, path)) return false;
            if (v >= (int32_t)nstrip) {
                fprintf(stderr, "dosmake: %s row %d out of range\n", ini, r);
                fclose(f);
                return false;
            }
            t.strip[r] = (int)v;
        }
        g_dosMakeTypes[ini] = t;
    }
    fclose(f);
    fprintf(stderr, "dosmake %s: %u strips, %u building types -- "
                    "1995 construction animation ON\n", path, nstrip, ntype);
    g_dosmakeOn = true;
    return true;
}

void dosmake_free(void)
{
    for (size_t i = 0; i < g_dosMakeStrips.size(); i++)
        for (int s = 0; s < g_dosMakeStrips[i].nsheets; s++)
            if (g_dosMakeStrips[i].gl[s])
                glDeleteTextures(1, &g_dosMakeStrips[i].gl[s]);
    g_dosMakeStrips.clear();
    g_dosMakeTypes.clear();
    g_dosmakeOn = false;
}

/* ---------- ra_barrel_visual.h ---------- */

bool ra_barrel_visual_matrix(bool redAlert, bool enhanced, bool classic,
                                   const char* meshName, bool shadowPlate,
                                   bool alreadyApplied, const float* before, float* after)
{
    if (!redAlert || !enhanced || classic || alreadyApplied || !meshName) return false;
    if (strncmp(meshName,"ebld:BARL:",10) && strncmp(meshName,"ebld:BRL3:",10)) return false;
    /* The death's scorch and fireball remain the engine's original effect size. */
    if (!meshName[10] || !strcmp(meshName+10,"scorch")) return false;
    const float scale=RA_BARREL_VISUAL_SCALE;
    for (int row=0;row<3;++row) for (int col=0;col<4;++col)
        after[row*4+col]=before?scale*before[row*4+col]:(col==row?scale:0.0f);
    /* Native shadow plates lie on y0 instead of the slightly embedded barrel foot. */
    if (!shadowPlate) after[7]+=(1.0f-scale)*RA_BARREL_VISUAL_BASE_Y;
    return true;
}

/* ---------- stone_materials.h ---------- */

bool g_stoneMapsTried=false;
GLuint g_stoneMeshNormalProgram=0;

GLuint stone_data_upload(const unsigned char* pixels,int w,int h)
{
    if(!pixels||w<1||h<1)return 0;
    GLint was=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&was);
    GLuint tex=0;glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    std::vector<unsigned char> data(pixels,pixels+(size_t)w*h*4);int level=0;
    for(;;) {
        glTexImage2D(GL_TEXTURE_2D,level++,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,data.data());
        if(w==1&&h==1)break;
        const int nw=std::max(1,w/2),nh=std::max(1,h/2);std::vector<unsigned char> next((size_t)nw*nh*4);
        for(int y=0;y<nh;y++)for(int x=0;x<nw;x++)for(int c=0;c<4;c++) {
            unsigned sum=0,count=0;
            for(int dy=0;dy<2;dy++)for(int dx=0;dx<2;dx++) {int sx=std::min(w-1,x*2+dx),sy=std::min(h-1,y*2+dy);sum+=data[((size_t)sy*w+sx)*4+c];count++;}
            next[((size_t)y*nw+x)*4+c]=(unsigned char)((sum+count/2)/count);
        }
        data.swap(next);w=nw;h=nh;
    }
    glBindTexture(GL_TEXTURE_2D,(GLuint)was);return tex;
}

void stone_maps_load(void)
{
    if(g_stoneMapsTried)return;g_stoneMapsTried=true;if(!stone_maps_enabled())return;
    const char* roots[]={"","game/","../game/","../"};
    for(auto root:roots) {
        std::string p=std::string(root)+"stonematerials.pack";FILE* f=fopen(p.c_str(),"rb");if(!f)continue;
        fseek(f,0,SEEK_END);long n=ftell(f);if(n>=16&&n<=256L*1024*1024&&fseek(f,0,SEEK_SET)==0){g_stoneMapsBytes.resize(n);if(fread(g_stoneMapsBytes.data(),1,n,f)!=(size_t)n)g_stoneMapsBytes.clear();}fclose(f);break;
    }
    const auto& b=g_stoneMapsBytes;if(b.size()<16||memcmp(b.data(),"C3DSTNM\0",8)||stone_u32(b.data()+8)!=1)return;
    unsigned count=stone_u32(b.data()+12);if(count>1024||16+(size_t)count*20>b.size())return;
    for(unsigned i=0;i<count;i++) {
        const unsigned char* p=b.data()+16+i*20;StoneMapRecord r={stone_u32(p),stone_u32(p+4),stone_u32(p+8),stone_u32(p+12),stone_u32(p+16)};
        if(r.w<1||r.h<1||r.w>4096||r.h>4096||r.off<16+count*20||(size_t)r.off+r.size>b.size()){g_stoneMaps.clear();return;}
        g_stoneMaps[stone_map_key(r.crc,r.w,r.h)]=r;
    }
    fprintf(stderr,"STONEMATERIAL|loaded|uv-paired=%lu\n",(unsigned long)g_stoneMaps.size());
}

GLuint stone_map_for_rgba(const std::vector<unsigned char>& rgba,int w,int h)
{
    if(!stone_maps_enabled()||rgba.size()!=(size_t)w*h*4)return 0;stone_maps_load();
    unsigned crc=(unsigned)crc32(0,rgba.data(),(uInt)rgba.size());auto i=g_stoneMaps.find(stone_map_key(crc,w,h));if(i==g_stoneMaps.end())return 0;
    const auto& r=i->second;std::vector<unsigned char> pixels((size_t)w*h*4);uLongf n=pixels.size();
    if(uncompress(pixels.data(),&n,g_stoneMapsBytes.data()+r.off,r.size)!=Z_OK||n!=pixels.size())return 0;
    return stone_data_upload(pixels.data(),w,h);
}

/* Called for every textured run of every normal-target draw. The bound program comes
   from the state cache's shadow, and the two uniforms' locations are kept until a
   program is linked or deleted or a frame begins (g_glsProgramEpoch). This is the only
   place that sets either uniform, so their values are kept too and set only when they
   change; a link resets them, and the epoch forgets them with it. */
void stone_mesh_normal_bind(GLuint tex)
{
    if(!g_stoneMeshNormalProgram)return;
    GLint p=0;glGetIntegerv(GL_CURRENT_PROGRAM,&p);if((GLuint)p!=g_stoneMeshNormalProgram)return;
    if(gls_program_shadow()) {
        static GLuint prog=0;static unsigned epoch=0;static GLint locMap=-1,locOn=-1;static int valMap=-1,valOn=-1;
        if(prog!=g_stoneMeshNormalProgram||epoch!=g_glsProgramEpoch) {
            prog=g_stoneMeshNormalProgram;epoch=g_glsProgramEpoch;valMap=valOn=-1;
            locMap=fx_glGetUniformLocation(prog,"uStoneMap");locOn=fx_glGetUniformLocation(prog,"uStoneMapOn");
        }
        const int on=tex?1:0;
        if(locMap>=0&&valMap!=1){fx_glUniform1i(locMap,1);valMap=1;}
        if(locOn>=0&&valOn!=on){fx_glUniform1i(locOn,on);valOn=on;}
    } else {
        fx_set1i(g_stoneMeshNormalProgram,"uStoneMap",1);fx_set1i(g_stoneMeshNormalProgram,"uStoneMapOn",tex?1:0);
    }
    /* unit 1, then unit 0 selected again; nothing is sent when unit 1 already holds it */
    gls_bind_texture_on(GL_TEXTURE1,tex,GL_TEXTURE0);
}

const char* STONE_TBN_GLSL =
    "vec3 stoneNormal(vec3 N, vec3 P, vec2 uv, vec3 m) {\n"
    "    vec3 dp1=dFdx(P), dp2=dFdy(P);vec2 a=dFdx(uv), b=dFdy(uv);\n"
    "    vec3 p2=cross(dp2,N), p1=cross(N,dp1);\n"
    "    vec3 T=p2*a.x+p1*b.x, B=p2*a.y+p1*b.y;\n"
    "    float d=max(dot(T,T),dot(B,B));if(d<0.000000000001)return N;\n"
    "    return normalize(mat3(T*inversesqrt(d),B*inversesqrt(d),N)*m);\n"
    "}\n";

/* ---------- ra_infantry_colour.h ---------- */

const unsigned char RA_RADAR_BAR[8][3] = {
    { 144, 136, 76 }, { 104, 116, 160 }, { 176, 0, 0 },   { 120, 152, 100 },
    { 212, 120, 16 }, { 148, 124, 112 }, { 64, 132, 116 }, { 152, 76, 56 } };

/* A valid owner remap is authoritative for both explicit paint masks. It must not go
   through Tiberian Dawn's campaign gold/red or its differently ordered extra colours.
   E6 retains its original uniform: its Red Alert sprite carries no remapped cloth. */
void ra_infantry_colours(int ownerRemap, const char* type, bool enhanced,
                               bool campaign, float* team, float* cloth, float* amount)
{
    const int remap = ra_infantry_uniform_remap(ownerRemap, campaign);
    if (remap < 0 || remap >= 8) return;
    for (int i = 0; i < 3; ++i) team[i] = RA_SOLDIER_CLOTH[remap][i];
    if (!type || strcmp(type, "E6") == 0) return;
    const float scale = ra_infantry_source_cloth(ownerRemap, type, enhanced, campaign)
                        ? 1.0f : RA_SOLDIER_CLOTH_SCALE;
    for (int i = 0; i < 3; ++i) cloth[i] = RA_SOLDIER_CLOTH[remap][i] * scale;
    *amount = 1.0f;
}

/* ---------- faction_livery.h ---------- */

void livery_faction_load(PackTex& tx, const char* model, unsigned texture,
                               const std::vector<unsigned char>& gold,
                               const std::vector<unsigned char>& nod,
                               const std::vector<unsigned char>& mask)
{
    if (!tx.faction.empty()) return;
    const std::string path = std::string(model) + ".fclv";
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return;
    char magic[8]; uint32_t entries = 0;
    bool ok = fread(magic, 1, 8, f) == 8 && !memcmp(magic, "FCLV0001", 8)
           && livery_faction_u32(f, &entries) && entries > 0 && entries <= 64;
    std::vector<LiveryFactionTexel> result;
    for (uint32_t e = 0; ok && e < entries; e++) {
        uint32_t h[8];
        for (int i = 0; i < 8 && ok; i++) ok = livery_faction_u32(f, &h[i]);
        if (!ok) break;
        const uint32_t ti=h[0], w=h[1], height=h[2], count=h[6], size=h[7];
        if (!w || !height || w > 4096 || height > 4096 || !count
            || count > w*height || !size || size > 16u*1024u*1024u) { ok=false; break; }
        if (ti != texture) { if (fseek(f, size, SEEK_CUR)) ok=false; continue; }
        if (w != (unsigned)tx.w || height != (unsigned)tx.h
            || gold.size() != (size_t)w*height*4 || nod.size() != gold.size()
            || mask.size() != (size_t)w*height || h[3] != livery_faction_crc(gold)
            || h[4] != livery_faction_crc(nod) || h[5] != livery_faction_crc(mask)) {
            ok=false; break;
        }
        std::vector<unsigned char> z(size), raw((size_t)count*9);
        uLongf got=(uLongf)raw.size();
        ok=fread(&z[0],1,z.size(),f)==z.size()
            && uncompress(&raw[0],&got,&z[0],(uLong)z.size())==Z_OK && got==raw.size();
        if (!ok) break;
        result.reserve(count);
        for (uint32_t i=0; i<count; i++) {
            const unsigned char* p=&raw[(size_t)i*9];
            LiveryFactionTexel q;
            q.pixel=(uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
            if (q.pixel >= w*height || (!result.empty() && q.pixel <= result.back().pixel)
                || p[7] != gold[(size_t)q.pixel*4+3]) { ok=false; break; }
            memcpy(q.rgba,p+4,4);q.mask=p[8];result.push_back(q);
        }
        break;
    }
    fclose(f);
    if (ok && !result.empty()) {
        tx.faction.swap(result);
        fprintf(stderr,"TEAMCOLOUR|faction|texture=%u|patch-texels=%zu\n",texture,tx.faction.size());
    } else if (!ok) fprintf(stderr,"TEAMCOLOUR|faction|ignored incompatible %s texture=%u\n",path.c_str(),texture);
}

/* ---------- model_cloth_reference.h ---------- */

/* The explicit ORM alpha is linear coverage, not a colour classification. Only its
   paired albedo participates. Keep every shade and pattern relative to this material's
   measured mean instead of borrowing the luminance of an older soldier's texture. */
float m3_cloth_reference_rgba(const unsigned char* base,
                                   const unsigned char* orm, size_t pixels)
{
    if (!base || !orm) return 0.0f;
    double sum = 0.0, weight = 0.0;
    const double luma[3] = { 0.2126, 0.7152, 0.0722 };
    for (size_t p = 0; p < pixels; ++p) {
        const double mask = (double)orm[p * 4 + 3] / 255.0;
        if (mask <= 0.0) continue;
        double lum = 0.0;
        for (int c = 0; c < 3; ++c) {
            const double s = (double)base[p * 4 + c] / 255.0;
            const double linear = s <= 0.04045 ? s / 12.92 : pow((s + 0.055) / 1.055, 2.4);
            lum += linear * luma[c];
        }
        sum += lum * mask;
        weight += mask;
    }
    return weight > 0.0 ? (float)(sum / weight) : 0.0f;
}

/* ---------- new_sprites_data.h ---------- */

bool ns_read_pack(const char* path, NsPack* result)
{
    FILE* f=fopen(path,"rb");if(!f)return false;
    fseek(f,0,SEEK_END);long length=ftell(f);rewind(f);
    if(length<240||length>2*1024*1024){fclose(f);return false;}
    std::vector<unsigned char> bytes((size_t)length);
    bool ok=fread(bytes.data(),1,bytes.size(),f)==bytes.size();fclose(f);
    if(!ok||memcmp(bytes.data(),"NSPRV015",8))return false;
    NsRead r={bytes,8,true};NsPack p;
    if(r.u32()!=1||r.u32()!=100||r.u32()!=78||r.u32()!=532||r.u32()!=33||r.u32()!=31||r.u32()!=54||r.u32()!=40)return false;
    memcpy(p.palette,&bytes[r.at],sizeof p.palette);r.at+=sizeof p.palette;
    memcpy(p.paint,&bytes[r.at],sizeof p.paint);r.at+=sizeof p.paint;
    if(p.palette[0][3]!=0||p.paint[0]!=0)return false;
    for(int i=1;i<33;i++)if(p.palette[i][3]!=255||p.paint[i]>16)return false;
    for(int i=0;i<31;i++) {
        NsAction a;a.count=r.u32();a.facings=r.u32();a.x0=r.u32();a.y0=r.u32();a.x1=r.u32();a.y1=r.u32();
        unsigned n=r.u32(),reserved=r.u32();
        if(!r.good||!a.count||a.count>32||(a.facings!=1&&a.facings!=2&&a.facings!=8)||n!=a.count*a.facings||reserved||a.x1>100||a.y1>78||a.x0>=a.x1||a.y0>=a.y1)return false;
        for(unsigned k=0;k<n;k++){unsigned frame=r.u16();if(!r.good||frame>=532)return false;a.frames.push_back((unsigned short)frame);}
        p.actions.push_back(a);
    }
    unsigned raw=r.u32(),compressed=r.u32(),crc=r.u32();
    if(!r.good||raw!=532*100*78||r.at+compressed!=bytes.size())return false;
    p.pixels.resize(raw);uLongf size=raw;
    if(uncompress(p.pixels.data(),&size,&bytes[r.at],compressed)!=Z_OK||size!=raw||crc32(0,p.pixels.data(),raw)!=crc)return false;
    for(size_t k=0;k<p.pixels.size();k++)if(p.pixels[k]>=33)return false;
    *result=std::move(p);return true;
}

/* ---------- new_sprites_colour.h ---------- */

void ns_grade_colour(unsigned char rgba[4],const NsGrade& g)
{
    const NsGrade neutral={1,1,0,1,1};
    /* Preserve exact approved bytes at neutral, including transparent pixels. */
    if(!rgba[3]||ns_grade_equal(g,neutral))return;
    float rgb[3];
    for(int i=0;i<3;i++) {
        float c=rgba[i]/255.f;
        /* Exposure is measured in stops, in linear light. */
        if(g.exposure!=0) {
            c=c<=.04045f?c/12.92f:powf((c+.055f)/1.055f,2.4f);
            c*=exp2f(g.exposure);
            c=c<=.0031308f?12.92f*c:1.055f*powf(c,1/2.4f)-.055f;
        }
        rgb[i]=(c*g.brightness-.5f)*g.contrast+.5f;
    }
    float luminance=.2126f*rgb[0]+.7152f*rgb[1]+.0722f*rgb[2];
    for(int i=0;i<3;i++) {
        float c=ns_colour_clamp(luminance+(rgb[i]-luminance)*g.saturation);
        if(g.gamma!=1)c=powf(c,1/g.gamma);
        rgba[i]=(unsigned char)floorf(ns_colour_clamp(c)*255.f+.5f);
    }
    /* Alpha is deliberately unchanged: no new edges, shadows or picking bounds. */
}

/* ---------- new_sprites_mod.h ---------- */

bool g_nsTried=false,g_nsReady=false;

bool new_sprite_active(const SimObject& o)
{
    if(!g_fx.new_sprites||g_raModule||g_fx.dos_classic||o.kind!=K_INFANTRY||strcmp(o.type,"E1"))return false;
    if(!g_nsTried){
        g_nsTried=true;g_nsReady=ns_read_pack("sprites/e1-v15.pack",&g_nsPack);
        fprintf(stderr,"NEWSPRITES|pack|%s|frames=532|actions=31|anchor=54,40|tpu=48\n",g_nsReady?"loaded":"unavailable; original art retained");
    }
    return g_nsReady;
}

int new_sprite_strip(int action,int livery)
{
    if(action<0||action>=31||!g_nsReady)return -1;
    if(livery<0||livery>=LIVERY_COUNT)livery=0;
    int key=action*LIVERY_COUNT+livery;
    const NsGrade grade={g_fx.ns_bright,g_fx.ns_contrast,g_fx.ns_exposure,g_fx.ns_gamma,g_fx.ns_sat};
    std::map<int,NsCachedStrip>::iterator found=g_nsStrips.find(key);
    bool fresh=found==g_nsStrips.end();
    if(!fresh&&ns_grade_equal(found->second.grade,grade))return found->second.slot;
    const NsAction& a=g_nsPack.actions[action];
    DosStrip s={};snprintf(s.name,sizeof s.name,"E1_NEW_V15");
    s.fw=a.x1-a.x0;s.fh=a.y1-a.y0;s.frames=(int)a.frames.size();s.stages=s.src_stages=a.count;s.facings=a.facings;
    s.cols=1;while((s.cols*2)*s.fw<=512&&s.cols*2<=s.frames)s.cols*=2;
    s.texw=s.texh=1;while(s.texw<s.cols*s.fw)s.texw*=2;
    while(s.texh<((s.frames+s.cols-1)/s.cols)*s.fh)s.texh*=2;
    s.tpu=48;s.ox=(a.x0+a.x1)*.5f-54;s.drop=(float)a.y1-40;
    /* Always derive from the original palette, after explicit player paint. */
    unsigned char palette[33][4];memcpy(palette,g_nsPack.palette,sizeof palette);
    for(int i=0;i<33;i++) {
        if(livery&&g_nsPack.paint[i])memcpy(palette[i],LIVERY_BAND[livery][g_nsPack.paint[i]-1],3);
        ns_grade_colour(palette[i],grade);
    }
    std::vector<unsigned char> rgba((size_t)s.texw*s.texh*4,0);
    for(int frame=0;frame<s.frames;frame++)for(int y=0;y<s.fh;y++)for(int x=0;x<s.fw;x++) {
        unsigned index=g_nsPack.pixels[(size_t)a.frames[frame]*7800+(y+a.y0)*100+x+a.x0];
        unsigned char* dst=&rgba[((frame/s.cols*s.fh+y)*(size_t)s.texw+frame%s.cols*s.fw+x)*4];
        memcpy(dst,palette[index],4);
    }
    GLint previous=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous);
    if(fresh)glGenTextures(1,&s.gl);else s.gl=g_dosStrips[found->second.slot].gl;
    glBindTexture(GL_TEXTURE_2D,s.gl);
    /* Native pixels remain crisp regardless of terrain filtering. */
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    if(fresh)glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,s.texw,s.texh,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
    else glTexSubImage2D(GL_TEXTURE_2D,0,0,0,s.texw,s.texh,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
    glBindTexture(GL_TEXTURE_2D,(GLuint)previous);
    int slot=fresh?(int)g_dosStrips.size():found->second.slot;
    if(fresh) {
        g_dosStrips.push_back(s);
        fprintf(stderr,"NEWSPRITES|strip|action=%d|livery=%d|frames=%d|cell=%dx%d|ox=%.1f|drop=%.1f\n",action,livery,s.frames,s.fw,s.fh,s.ox,s.drop);
    }
    g_nsStrips[key]={slot,grade};
    fprintf(stderr,"NEWSPRITES|grade|action=%d|livery=%d|slot=%d|brightness=%.2f|contrast=%.2f|exposure=%.2f|gamma=%.2f|saturation=%.2f|cached=%zu\n",action,livery,slot,grade.brightness,grade.contrast,grade.exposure,grade.gamma,grade.saturation,g_nsStrips.size());
    return slot;
}
