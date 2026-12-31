/* eyes_edit_model.cpp -- map editor: the map it edits.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* THE ATLAS PACKING IS A COMPILE-TIME CONSTANT HERE AND A PROPERTY OF THE PACK THERE,
   and until this nothing checked that the two agreed.

   terrain_tiles.h is GENERATED against n64_terrain.build_atlas's layout: TT_COLS columns
   on a TT_PITCH grid, each tile's TT_TS of art sitting inside a TT_GUTTER of its own
   replicated edge. tt_slot_rect answers in THAT atlas's pixels, and every caller below
   turns those pixels into UVs by dividing by the LOADED pack's used atlas size. Hand it a
   pack baked to a different packing and it divides right pixels by a wrong width: the art
   walks further sideways with every column, and past the last column u0 passes 1.0 and
   wraps to the far side of the sheet. That is exactly a terrain tile at the wrong offset,
   and it arrived in silence, because load_pack accepts every magic from PK5 to PKF and a
   pre-gutter pack is still perfectly self-consistent for the WORLD, which carries its own
   baked UVs and never consults this table. Only the editor reads it.

   The test is the packing's own arithmetic and nothing else: a matching atlas is TT_COLS
   tiles wide and a whole number of rows tall, both counted in TT_PITCH. The gutter packing
   measures 32 * 26 = 832 across; the pre-gutter one measured 32 * 24 = 768, which fails on
   both halves. Painting and the palette then refuse, rather than draw a lie. */
bool tt_atlas_matches(const PackTex& at)
{
    const bool ok = (at.uw == TT_COLS * TT_PITCH && at.uh > 0 && at.uh % TT_PITCH == 0);
    static bool said = false;
    if (!ok && !said) {
        said = true;
        fprintf(stderr, "edit: this pack's terrain atlas uses %dx%d, which is not the "
                        "%d-column %d-pixel-pitch packing terrain_tiles.h was generated "
                        "for. Terrain painting and the terrain palette are OFF rather "
                        "than drawn from the wrong rectangles; re-bake the pack with "
                        "bake5.py.\n", at.uw, at.uh, TT_COLS, TT_PITCH);
    }
    return ok;
}

bool g_editOn      = false;
int  g_editMode    = 0;
int  g_editCellX   = -1;
int  g_editCellY   = -1;
float g_editCellFx = 0.5f;
float g_editCellFz = 0.5f;
bool g_editOverMap = false;
unsigned long g_editFrame = 0;
double        g_editClockMs = 0.0;
Uint32        g_editClockAt = 0;

void edit_clock_step(void)
{
    double dt;
    if (g_ehqStep >= 0) { g_editFrame++; g_editClockMs = (double)g_editFrame * (1000.0 / 60.0); return; }
    {
        const Uint32 now = SDL_GetTicks();
        dt = g_editClockAt ? (double)(Uint32)(now - g_editClockAt) : 1000.0 / 60.0;
        if (dt > 100.0) dt = 100.0;
        g_editClockAt = now;
    }
    g_editClockMs += dt;
    g_editFrame = (unsigned long)(g_editClockMs * 0.06);
}

int  g_editArmed = -1;
int  g_euiRadarDirty = 1;
char g_editDir[512] = "";
char g_editScen[32] = "";
char g_editTitle[48] = "";

/* Trim CR, LF, tabs and the spaces at both ends, in place. A name arrives either off an
   INI line (carrying its line ending) or off a keyboard (carrying whatever was typed),
   and neither is trustworthy at the edges. */
void edit_title_trim(char* s)
{
    if (!s) return;
    char* b = s;
    while (*b == ' ' || *b == '\t') b++;
    if (b != s) memmove(s, b, strlen(b) + 1);
    for (char* e = s + strlen(s); e > s; ) {
        const char c = e[-1];
        if (c == '\r' || c == '\n' || c == ' ' || c == '\t') *--e = 0;
        else break;
    }
}

void edit_update_hover(float mouseC, float mouseR, int fbw, int fbh)
{
    if (!g_editOn) return;
    int cx = 0, cy = 0;
    /* ONLY OVER THE MAP. The game's sidebar stands down in edit mode, so the tactical
       viewport is the whole window and a pointer parked on the palette still resolved a
       cell behind it -- leaving a cyan cell outline and a footprint sitting out in the
       map, pointing at something nobody was pointing at. */
    const bool onMap = !edit_over_chrome(mouseC, mouseR, fbw, fbh);
    g_editOverMap = onMap && screen_to_cell(mouseC, mouseR, fbw, fbh, &cx, &cy);
    g_editCellX = g_editOverMap ? cx : -1;
    g_editCellY = g_editOverMap ? cy : -1;
    /* AND WHERE INSIDE THE CELL, which is the only thing that can say which of the five
       sub-cell positions an infantryman being placed goes on. screen_to_cell throws the
       fraction away, so the same unprojection is run a second time for it rather than a
       second copy of "which cell is this pixel" being kept here. It costs one more march
       down the heightfield per frame, and because both calls are pure functions of the
       same pixel, the cell this floors to is the cell above by construction. */
    if (g_editOverMap) {
        float wx = 0.0f, wz = 0.0f;
        screen_to_world(mouseC, mouseR, fbw, fbh, &wx, &wz);
        g_editCellFx = wx - (float)g_editCellX;
        g_editCellFz = wz - (float)g_editCellY;
    }
}

bool g_playFromEditor = false;
bool g_marqOn = false;
int  g_marqX = 0, g_marqY = 0;

void edit_draw_overlay(int fbw, int fbh)
{
    if (!g_editOn || !g_editOverMap) return;
    /* In SCRIPT mode the canvas is not the map -- EXCEPT while painting, tagging or
       dragging a wire at a world target, when the highlighted cell is exactly the
       feedback the gesture needs. The states live far below; one call answers. */
    if (g_editMode == 4 && !eui_script_map_live()) return;

    begin_overlay(fbw, fbh);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    /* The fill, then the outline over it. Two passes because a filled quad alone reads
       as a smear at a shallow camera angle, and an outline alone disappears over busy
       terrain. */
    glColor4f(0.56f, 0.89f, 1.0f, 0.22f);
    glBegin(GL_TRIANGLES);
    sb_place_cell_tris(g_editCellX, g_editCellY, fbw, fbh);
    glEnd();

    glColor4f(0.70f, 0.95f, 1.0f, 0.85f);
    glLineWidth(1.5f);
    {
        /* The cell's four corners at their real heights, in the same order the terrain
           pass walks them, so the outline sits on the ground rather than through it. */
        const float x0 = (float)g_editCellX, x1 = x0 + 1.0f;
        const float z0 = (float)g_editCellY, z1 = z0 + 1.0f;
        const float yNW = terrain_corner_y(g_editCellX,     g_editCellY);
        const float yNE = terrain_corner_y(g_editCellX + 1, g_editCellY);
        const float ySW = terrain_corner_y(g_editCellX,     g_editCellY + 1);
        const float ySE = terrain_corner_y(g_editCellX + 1, g_editCellY + 1);
        float c[4], r[4];
        world_to_screen(x0, yNW, z0, fbw, fbh, &c[0], &r[0]);
        world_to_screen(x1, yNE, z0, fbw, fbh, &c[1], &r[1]);
        world_to_screen(x1, ySE, z1, fbw, fbh, &c[2], &r[2]);
        world_to_screen(x0, ySW, z1, fbw, fbh, &c[3], &r[3]);
        glBegin(GL_LINE_LOOP);
        for (int i = 0; i < 4; i++) glVertex2f(c[i], r[i]);
        glEnd();
    }

    glDisable(GL_BLEND);
    end_overlay();
}

unsigned char g_editTmpl[EDIT_GRID_MAX];
unsigned char g_editIcon[EDIT_GRID_MAX];
bool          g_editHaveBin = false;
int g_editBinW = 64, g_editBinH = 64;

/* [MAP] Version=, Width= and Height=, read straight from the file so the answer does not
   depend on boot order. 0 = legacy 64-stride cells and a dense 8192-byte .BIN; 1 = the
   brain's MEGAMAPS big-map form: 128-stride cells and the sparse record .BIN that
   Read_Binary_Big (map.cpp:968) actually parses; 2 = MAP_VERSION_XL, the XL brain's own
   format, whose cell numbers are against ITS stride and whose .BIN carries a header.

   THE VERSION IS RETURNED AS WRITTEN. It used to come back as `ver == 1 ? 1 : 0`, which
   folded every version this editor did not know into the legacy answer, so a Version=2
   map was not rejected, it was read as a dense 64-wide one: the exact failure the XL
   format was introduced to make impossible, reproduced one layer up. An unknown version
   is the caller's to refuse, and it does.

   Width and Height are optional out-params: an XL .BIN says which stride its cells are
   in but not how much of that stride the map occupies, so its dims come from here. */
int edit_ini_map_info(const char* dir, const char* scen, int* w, int* h)
{
    if (w) *w = 0;
    if (h) *h = 0;
    char path[1024];
    snprintf(path, sizeof path, "%s%s%s.INI",
             dir ? dir : "", (dir && *dir && dir[strlen(dir) - 1] != '/') ? "/" : "",
             scen ? scen : "");
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    char line[512];
    bool in = false;
    int ver = 0;
    while (fgets(line, sizeof line, f)) {
        const char* q = line;
        while (*q == ' ' || *q == '\t') q++;
        if (*q == '[') { in = !strncasecmp(q, "[MAP]", 5); continue; }
        if (!in) continue;
        if (!strncasecmp(q, "Version=", 8))      ver = atoi(q + 8);
        else if (w && !strncasecmp(q, "Width=", 6))  *w = atoi(q + 6);
        else if (h && !strncasecmp(q, "Height=", 7)) *h = atoi(q + 7);
    }
    fclose(f);
    return ver;
}

/* The brain's own big-map .BIN record: {u16 cell, u8 template, u8 icon}, little-endian,
   ascending cell order, clear cells omitted (Write_Binary_Big, map.cpp:1286). Parsed
   with validation because an 8192-byte file could be EITHER a legacy dense map or a
   sparse one that happens to hold 2048 records -- ascending in-range cells is the
   discriminator, and a dense file read as records fails it immediately. */
bool edit_bin_parse_sparse(const unsigned char* raw, size_t n)
{
    if (n % 4 != 0) return false;
    long last = -1;
    for (size_t i = 0; i < n; i += 4) {
        const int cell = raw[i] | (raw[i + 1] << 8);
        if (cell <= last || cell >= C3D_INI_CELLS) return false;   /* the FORMAT's cell space */
        last = cell;
    }
    memset(g_editTmpl, 255, sizeof g_editTmpl);
    memset(g_editIcon, 0, sizeof g_editIcon);
    for (size_t i = 0; i < n; i += 4) {
        const int cell = raw[i] | (raw[i + 1] << 8);
        g_editTmpl[cell] = raw[i + 2];
        g_editIcon[cell] = raw[i + 3];
    }
    /* A sparse .BIN is the 128-wide format and says so nowhere, so the document it
       produces is 128 square -- the FORMAT's size, never this build's storage ceiling.
       These read C3D_MAP_MAX, which was the same number by accident. */
    g_editBinW = C3D_INI_STRIDE;
    g_editBinH = C3D_INI_STRIDE;
    return true;
}

/* The XL-native .BIN. Sparse like the big-map form, but with a header, and its cell
   numbers are the XL BRAIN's own: cell = y * hdr.Stride + x, where the stride is 1024 at
   every XL tier and is nothing to do with how wide the map is. So the two numbers have to
   be kept apart here exactly as they are on the brain's side: the STRIDE decodes x and y,
   the map's own WIDTH indexes this editor's grid.

   Everything it cannot vouch for it refuses, and says which thing was wrong. A .BIN this
   size read as the wrong thing is a map with its rows fanned out across the array, which
   is the failure the format exists to prevent, and a reader that clamped or guessed here
   would hand that failure straight back. */
bool edit_bin_parse_xl(const unsigned char* raw, size_t n, int iniW, int iniH)
{
    if (n < EDIT_XL_BIN_HDR) return false;
    if (memcmp(raw, EDIT_XL_BIN_MAGIC, 4) != 0) return false;

    const unsigned ver    = (unsigned)raw[4]  | ((unsigned)raw[5]  << 8);
    const unsigned stride = (unsigned)raw[6]  | ((unsigned)raw[7]  << 8);
    const unsigned count  = (unsigned)raw[8]  | ((unsigned)raw[9]  << 8)
                          | ((unsigned)raw[10] << 16) | ((unsigned)raw[11] << 24);

    if (ver != EDIT_MAP_VERSION_XL) {
        fprintf(stderr, "edit: this .BIN carries the XL magic but version %u; refusing "
                        "rather than reading it as a version this build knows.\n", ver);
        return false;
    }
    if (stride == 0) {
        fprintf(stderr, "edit: the XL .BIN declares a zero cell stride.\n");
        return false;
    }
    if (n < (size_t)EDIT_XL_BIN_HDR + (size_t)count * EDIT_XL_BIN_REC) {
        fprintf(stderr, "edit: the XL .BIN ends before the %u records its own header "
                        "claims.\n", count);
        return false;
    }
    /* HOW WIDE THE DOCUMENT IS, which the file does NOT state and which is not the
       stride. The legacy sparse reader can store a cell at its own raw cell number
       because that format's stride squared fits this editor's grid; 1024 squared is a
       million cells and does not, so an XL map has to be re-indexed at a width of this
       reader's choosing, and the only rule that matters is that the width used to STORE
       is the width later used to READ (g_editBinW, further down).

       The extent of the records is what the file itself asserts, so that is the floor.
       [MAP] X/Y/Width/Height is the PLAYABLE RECT and not the map: a generated 256 map
       declares 252 inside a two-cell border, so believing the INI alone would refuse
       every border cell. Its far edge is used only to raise the answer, never to lower
       it. A column of clear ground at the right edge simply is not stored, and the
       bounds test in edit_land_at already answers rock outside the document. */
    unsigned maxX = 0, maxY = 0;
    for (unsigned r = 0; r < count; r++) {
        const unsigned char* p = raw + EDIT_XL_BIN_HDR + (size_t)r * EDIT_XL_BIN_REC;
        const unsigned cell = (unsigned)p[0] | ((unsigned)p[1] << 8)
                            | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
        const unsigned x = cell % stride, y = cell / stride;
        if (x > maxX) maxX = x;
        if (y > maxY) maxY = y;
    }
    int w = (int)maxX + 1, h = (int)maxY + 1;
    if (iniW > w) w = iniW;
    if (iniH > h) h = iniH;

    /* CHECKED AGAINST THIS BUILD'S STORAGE, not clamped into it. The grids are static at
       the ceiling, so a map wider than the ceiling has nowhere to go, and taking the
       smaller number would load part of a map and say nothing. */
    if (w > C3D_MAP_MAX || h > C3D_MAP_MAX) {
        fprintf(stderr, "edit: this XL map reaches %dx%d and this build's editor holds %d "
                        "square. Refusing rather than loading part of it.\n",
                w, h, C3D_MAP_MAX);
        return false;
    }

    memset(g_editTmpl, 255, sizeof g_editTmpl);
    memset(g_editIcon, 0, sizeof g_editIcon);
    for (unsigned r = 0; r < count; r++) {
        const unsigned char* p = raw + EDIT_XL_BIN_HDR + (size_t)r * EDIT_XL_BIN_REC;
        const unsigned cell = (unsigned)p[0] | ((unsigned)p[1] << 8)
                            | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
        const size_t idx = (size_t)(cell / stride) * (size_t)w + (size_t)(cell % stride);
        g_editTmpl[idx] = p[4];
        g_editIcon[idx] = p[5];
    }
    g_editBinW = w;
    g_editBinH = h;
    return true;
}

bool edit_load_bin(const char* dir, const char* scen)
{
    g_editHaveBin = false;
    if (!scen || !*scen) return false;

    char path[1024];
    snprintf(path, sizeof path, "%s%s%s.BIN",
             dir ? dir : "", (dir && *dir && dir[strlen(dir) - 1] != '/') ? "/" : "", scen);
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "edit: no %s -- every cell will read as clear ground, so nothing "
                        "will be refused. Terrain legality needs the .BIN.\n", path);
        return false;
    }
    /* The whole file: a dense 128 map is 32 KB and a sparse one at most 64 KB. */
    static unsigned char raw[EDIT_GRID_MAX * 4];
    const size_t got = fread(raw, 1, sizeof raw, f);
    fclose(f);

    /* WHICH .BIN THIS IS. Three forms exist and the file length alone cannot always
       say (see edit_bin_parse_sparse): the INI's own Version key is asked first, so a
       big map is read the way the brain will read it, then the two dense forms by
       their exact lengths (8192 = 64x64 legacy, 32768 = the tooling's dense 128
       interchange, tools/bin_to_n64map.py grid_width), then a validated sparse parse
       as the last resort for a big .BIN whose INI went missing. */
    int iniW = 0, iniH = 0;
    const int ver = edit_ini_map_info(dir, scen, &iniW, &iniH);
    bool ok = false;
    if (ver == EDIT_MAP_VERSION_XL) {
        /* NO FALLBACK FROM HERE. A map that says it is XL is read as XL or not at all:
           every other arm below decodes cell numbers against a stride this file did not
           write, so falling through would load the map as scattered rows and report
           success. That is the whole reason the format carries a header. */
        ok = edit_bin_parse_xl(raw, got, iniW, iniH);
        if (!ok) {
            fprintf(stderr, "edit: %s says [MAP] Version=%d, so it is not read as any "
                            "other format.\n", path, ver);
            return false;
        }
    } else if (ver < 0 || ver > EDIT_MAP_VERSION_XL) {
        /* Versions 0, 1 and 2 are the whole universe today. A map declaring anything else
           was written by something newer than this build, and the one thing that must not
           happen is reading it against a stride it was not written in. */
        fprintf(stderr, "edit: %s says [MAP] Version=%d, which this build does not know. "
                        "Refusing rather than guessing which stride its cells are in.\n",
                path, ver);
        return false;
    } else if (ver == 1 && edit_bin_parse_sparse(raw, got)) {
        ok = true;
    } else if (got == 64 * 64 * 2 || got == (size_t)C3D_INI_CELLS * 2) {
        /* A dense .BIN is recognised BY ITS LENGTH, so both the length tested and the
           stride derived from it are the format's, not this build's. */
        const int w = (got == 64 * 64 * 2) ? 64 : C3D_INI_STRIDE;
        for (int i = 0; i < w * w; i++) {
            g_editTmpl[i] = raw[i * 2];
            g_editIcon[i] = raw[i * 2 + 1];
        }
        g_editBinW = g_editBinH = w;
        ok = true;
    } else if (edit_bin_parse_sparse(raw, got)) {
        ok = true;
    }
    if (!ok) {
        fprintf(stderr, "edit: %s is %zu bytes; a dense .BIN is 8192 (64x64) or 32768 "
                        "(128x128), a Version=1 sparse one a multiple of 4 with ascending "
                        "cells. Ignoring it.\n", path, got);
        return false;
    }
    g_editHaveBin = true;
    g_euiRadarDirty = 1;

    const int cells = g_editBinW * g_editBinH;
    int build = 0;
    for (int i = 0; i < cells; i++)
        if (EDIT_LAND_BUILD[edit_land_of(g_editTmpl[i], g_editIcon[i])]) build++;
    fprintf(stderr, "edit: %s -- %d of %d cells are buildable ground\n", path, build, cells);
    return true;
}

/* Does anything already stand on this cell? The document is g_objects, so this is a
   walk over it -- there are a couple of hundred objects on a map and this runs once per
   footprint cell per frame, which is nothing. */
bool edit_cell_occupied(int cx, int cy)
{
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_BUILDING && o.kind != K_TERRAIN) continue;
        const int w = o.fw > 0 ? o.fw : 1, h = o.fh > 0 ? o.fh : 1;
        if (cx >= o.cx && cx < o.cx + w && cy >= o.cy && cy < o.cy + h) return true;
    }
    return false;
}

const int EDIT_TIB_ADJ[9] = { 0, 1, 3, 4, 6, 7, 8, 10, 11 };

void edit_tib_stage(int cx, int cy)
{
    const int me = edit_tib_index(cx, cy);
    if (me < 0) return;
    int nb = 0;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            if (!dx && !dy) continue;
            if (edit_tib_index(cx + dx, cy + dy) >= 0) nb++;
        }
    g_tib[me].stage = (unsigned char)EDIT_TIB_ADJ[nb];
}

float g_uiBacking = 1.0f;
float g_uiZoom = 1.0f;

float eui_scale(int fbw, int fbh)
{
    (void)fbw;
    /* THE LAYOUT IS SIZED IN POINTS, NOT DEVICE PIXELS, and this is the correction that
       matters most.
     *
     * The first version multiplied the whole layout by the backing scale, so a Retina
     * display got a panel twice as BIG rather than twice as SHARP. On a small window
     * that made the type enormous and pushed the boxes through each other -- which is
     * exactly what the project owner reported: unreadable fonts and menus clipping into one another.
     *
     * A high-DPI display should give the same design more pixels, not a bigger design.
     * So the design size is chosen from the window in POINTS, and the backing scale is
     * applied afterwards purely to convert points to device pixels.
     *
     * It is allowed to go BELOW 1: the panel was drawn for a window about 900 points
     * tall, and on a shorter one it has to shrink or it does not fit. Clamped at 0.62,
     * under which the cartridge font stops being legible at all. */
    const float backing = g_uiBacking > 0.0f ? g_uiBacking : 1.0f;
    const float pointsH = (float)fbh / backing;
    float byFrame = pointsH / 900.0f;
    if (byFrame < 0.62f) byFrame = 0.62f;
    if (byFrame > 1.35f) byFrame = 1.35f;
    return backing * byFrame * g_uiZoom;
}

const EuiHouse EUI_HOUSES[] = {
    { "GoodGuy", "GDI",     0xe0b070 },
    { "BadGuy",  "NOD",     0xff6a5a },
    { "Neutral", "NEUTRAL", 0x9aa7b4 },
    { "Special", "SPECIAL", 0xb98fe4 },
    { "Multi1",  "MP1",     0xc3c3d3 },   /* light blue */
    { "Multi2",  "MP2",     0xd77910 },   /* orange     */
    { "Multi3",  "MP3",     0xa2e31c },   /* green      */
    { "Multi4",  "MP4",     0x65828a },   /* blue       */
    { "Multi5",  "MP5",     0xc7aa5d },   /* gold       */
    { "Multi6",  "MP6",     0xc72814 },   /* red        */
    { "Multi7",  "MP7",     0xa2a2a2 },   /* grey       */
    { "Multi8",  "MP8",     0xaa714d },   /* brown      */
};

const char* const TOOL_NAME[TOOL_COUNT] = { "PLACE", "MOVE", "PICK", "ERASE" };
int g_editTool = TOOL_PLACE;
int g_editDragObj = -1;
int g_editDragCX = 0, g_editDragCY = 0;
const char* const TERR_GROUP_NAME[TG_COUNT] = {
    "GROUND", "WATER", "SHORE", "RIVER", "ROAD", "ROCK", "BRIDGE"
};
bool g_terrBuilt = false;
int  g_terrGroup = TG_GROUND;
int  g_terrArmed = -1;
int  g_terrScroll = 0;
int g_elevTierSel  = 2;
int g_elevTool     = 0;
int g_elevBrush    = 1;
char g_elevWhy[220] = "";

const SbrSlider SBR_SLIDERS[SBR_SLIDER_N] = {
    { "CENTRE SIZE", SBR_SIZE_MIN, SBR_SIZE_MAX, "cells" },
    { "FALLOFF",     SBR_FALL_MIN, SBR_FALL_MAX, "cells" },
    { "STRENGTH",    SBR_STR_MIN,  SBR_STR_MAX,  ""      },
};

const char* const SBR_TOOL_NAME[3] = { "RAISE", "LOWER", "ERASE" };
int   g_sbrPage = 0;
int   g_sbrTool = 0;
float g_sbrVal[SBR_SLIDER_N] = { 2.0f, 3.0f, 0.60f };
int   g_sbrDragSlider = -1;
char  g_sbrWhy[220] = "";
bool  g_elevSmoothUnlock = false;
bool  g_elevIniUnlock = false;
int  g_elevOffLadder, g_elevTotal;
AhReport      g_ah;
bool          g_ahArmed   = false;
unsigned long g_ahArmedAt = 0;
float g_camSpeed = 0.55f;
int g_waypoint[EDIT_WAYPT_COUNT];
int g_waypointArmed = -1;

/* WHAT A WAYPOINT IS CALLED, AND WHICH NUMBER IT CARRIES.

   26 and 27 are the two the engine reserves, so they are named rather than numbered. The
   other twenty-six are general-purpose cells, and everything that refers to one refers to
   it BY INDEX: the [Waypoints] key edit_emit_waypoints writes, a trigger, a TeamType order
   argument (the order chip prints "goes to waypoint 5" straight from the raw argument),
   and on a skirmish map the brain's own StartLocationIndex, which cnc_eyes.cpp defaults to
   the seat's number counting from ZERO and which --starts takes as a raw index.

   Labelling these rows starts and counting them from one disagreed with all of that. The
   row picked as START 6 is the one written to the file as 5, reached with --starts 5, and
   sent a team by order argument 5. While the row said START the number read as a seat
   ordinal and nobody matched it against the file; a row that says WAYPOINT will be matched,
   so it has to carry the number the file uses.

   On a skirmish map the first eight ARE the seats, and the panel says so in its heading
   (PLAYER STARTS) rather than in the number. That is deliberate: a seat number here would
   have to be zero-based to agree with StartLocationIndex, at which point it says nothing
   the heading did not already say. */
const char* edit_waypoint_label(int i)
{
    static char b[32];
    if (i == EDIT_WAYPT_HOME)  return "HOME";
    if (i == EDIT_WAYPT_REINF) return "REINFORCE";
    snprintf(b, sizeof b, "WAYPOINT %d", i);
    return b;
}

const char* const TRIG_EVENT[] = {
    "None", "Player Enters", "Discovered", "Attacked", "Destroyed", "Any",
    "House Discov.", "Units Destr.", "Bldgs Destr.", "All Destr.", "Credits",
    "Time", "# Bldgs Dstr.", "# Units Dstr.", "No Factories", "Civ. Evac.", "Built It"
};

const char* const TRIG_ACTION[] = {
    "None", "Win", "Lose", "Production", "Create Team", "Dstry Teams", "All to Hunt",
    "Reinforce.", "DZ at 'Z'", "Airstrike", "Nuclear Missile", "Ion Cannon",
    "Dstry Trig 'XXXX'", "Dstry Trig 'YYYY'", "Dstry Trig 'ZZZZ'", "Autocreate",
    "Cap=Win/Des=Lose", "Allow Win"
};

const char* const TRIG_EVENT_HUMAN[] = {
    "never", "the player enters the zone", "the player discovers it",
    "it is attacked", "it is destroyed", "anything happens to it",
    "a house is discovered", "all its units die", "all its buildings die",
    "everything it owns dies", "credits reach", "the timer reaches",
    "buildings destroyed reaches", "units destroyed reaches",
    "it has no factories left", "a civilian is evacuated", "it gets built"
};

const char* const TRIG_ACTION_HUMAN[] = {
    "do nothing", "win the mission", "lose the mission", "begin production",
    "create a team", "destroy all teams", "send everything hunting",
    "send reinforcements", "drop a supply crate", "call an airstrike",
    "grant the nuclear missile", "grant the ion cannon",
    "cancel trigger XXXX", "cancel trigger YYYY", "cancel trigger ZZZZ",
    "start auto-creating teams", "capture wins, destroy loses", "allow winning"
};

/* Built It stores a raw StructType index. Turn it into something a person can read. */
const char* trig_struct_name(int data)
{
    if (data < 0 || data >= EDIT_STRUCT_N) return "not a building";
    const char* code = EDIT_STRUCT_CODE[data];
    for (int i = 0; i < EDIT_ITEM_N; i++)
        if (EDIT_ITEMS[i].kind == EDIT_KIND_BUILDING && !strcmp(EDIT_ITEMS[i].code, code))
            return EDIT_ITEMS[i].name;
    return code;      /* the civilian structures, which have no cameo entry */
}

int  g_trigSel = -1;
bool g_trigDirty = false;

void edit_read_triggers(const char* path)
{
    g_triggers.clear();
    g_trigSel = -1;
    g_trigDirty = false;
    FILE* f = fopen(path, "rb");
    if (!f) return;
    char line[1024];
    bool in = false;
    while (fgets(line, sizeof line, f)) {
        char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '[') { in = !strncasecmp(p, "[Triggers]", 10); continue; }
        if (!in || *p == ';' || *p == '\r' || *p == '\n' || !*p) continue;
        char* eq = strchr(p, '=');
        if (!eq) continue;
        *eq = 0;
        EditTrigger t;
        memset(&t, 0, sizeof t);
        snprintf(t.name, sizeof t.name, "%.4s", p);
        /* Split on bare commas, exactly as Fill_In does -- and note it does NOT trim,
           so a space after a comma breaks the name match in the engine too. */
        char* v = eq + 1;
        char* tok[6] = {0};
        int n = 0;
        for (char* q = v; *q && n < 6; ) {
            tok[n++] = q;
            char* c = strchr(q, ',');
            if (!c) break;
            *c = 0;
            q = c + 1;
        }
        for (int i = 0; i < n; i++)
            if (tok[i]) {
                char* e = tok[i] + strlen(tok[i]);
                while (e > tok[i] && (e[-1] == '\r' || e[-1] == '\n')) *--e = 0;
            }
        t.event  = tok[0] ? trig_name_index(tok[0], TRIG_EVENT, TRIG_EVENT_N) : 0;
        t.action = tok[1] ? trig_name_index(tok[1], TRIG_ACTION, TRIG_ACTION_N) : 0;
        t.data   = tok[2] ? atoi(tok[2]) : 0;
        snprintf(t.house, sizeof t.house, "%s", tok[3] ? tok[3] : "None");
        snprintf(t.team,  sizeof t.team,  "%s", tok[4] ? tok[4] : "None");
        t.persist = tok[5] ? atoi(tok[5]) : 0;
        g_triggers.push_back(t);
    }
    fclose(f);
    fprintf(stderr, "edit: %d triggers\n", (int)g_triggers.size());
}

const char* const TEAM_MIS[TEAM_MIS_N] = {
    "Attack Base", "Attack Units", "Attack Civil.", "Rampage", "Defend Base",
    "Move", "Move to Cell", "Retreat", "Guard", "Loop", "Attack Tarcom", "Unload"
};

int  g_teamSel = -1;
int  g_teamOrder = -1;
int  g_teamMember = 0;
bool g_teamDirty = false;
int g_scriptView = 0;

void edit_team_defaults(EditTeam* t)
{
    /* teamtype.cpp:114-136. Prebuilt and Reinforcable default TRUE, and are the two
       fields the format comment omits -- a team written without them is not a team
       with them off. */
    memset(t, 0, sizeof *t);
    snprintf(t->house, sizeof t->house, "BadGuy");
    t->priority = 7;
    t->reinforcable = 1;
    t->prebuilt = 1;
}

void edit_read_teams(const char* path)
{
    g_teams.clear();
    g_teamSel = -1;
    g_teamOrder = -1;
    g_teamDirty = false;
    FILE* f = fopen(path, "rb");
    if (!f) return;
    char line[1024];
    bool in = false;
    while (fgets(line, sizeof line, f)) {
        char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '[') { in = !strncasecmp(p, "[TeamTypes]", 11); continue; }
        if (!in || *p == ';' || *p == '\r' || *p == '\n' || !*p) continue;
        char* eq = strchr(p, '=');
        if (!eq) continue;
        *eq = 0;
        EditTeam t;
        edit_team_defaults(&t);
        snprintf(t.name, sizeof t.name, "%.8s", p);

        /* Fill_In walks this with strtok on "," and then ",:" inside the two lists.
           strtok_r keeps that behaviour without the shared static. */
        char buf[TEAM_LINE_MAX + 64];
        snprintf(buf, sizeof buf, "%s", eq + 1);
        for (char* e = buf + strlen(buf); e > buf && (e[-1] == '\r' || e[-1] == '\n'); )
            *--e = 0;
        char* save = 0;
        char* tk = strtok_r(buf, ",", &save);
        #define TEAM_NEXT() (tk = strtok_r(0, ",", &save))
        #define TEAM_NUM()  (TEAM_NEXT() ? atoi(tk) : 0)
        if (!tk) continue;
        snprintf(t.house, sizeof t.house, "%s", tk);
        t.roundabout = TEAM_NUM();
        t.learning   = TEAM_NUM();
        t.suicide    = TEAM_NUM();
        t.autocreate = TEAM_NUM();
        t.mercenary  = TEAM_NUM();
        t.priority   = TEAM_NUM();
        t.maxallowed = TEAM_NUM();
        t.initnum    = TEAM_NUM();
        t.fear       = TEAM_NUM();
        int nc = TEAM_NUM();
        for (int i = 0; i < nc; i++) {
            char* nm = strtok_r(0, ",:", &save);
            char* qty = strtok_r(0, ",:", &save);
            if (!nm || !qty) { nc = i; break; }
            if (t.nclass >= TEAM_CLASS_MAX) continue;      /* engine drops the extras */
            snprintf(t.cls[t.nclass].code, sizeof t.cls[0].code, "%s", nm);
            t.cls[t.nclass].num = atoi(qty);
            t.nclass++;
        }
        int nm2 = TEAM_NUM();
        for (int i = 0; i < nm2; i++) {
            char* mn = strtok_r(0, ",:", &save);
            char* ma = strtok_r(0, ",:", &save);
            if (!mn) break;
            if (t.nmission >= TEAM_MISSION_MAX) continue;
            int k = -1;
            for (int j = 0; j < TEAM_MIS_N; j++)
                if (!strcasecmp(TEAM_MIS[j], mn)) k = j;
            /* An unknown name is TMISSION_NONE in the engine, and a team whose current
               order is NONE never advances and never times out. Keep it out of the
               editor's model rather than round-tripping a soft-lock. */
            if (k < 0) continue;
            t.mis[t.nmission].mission = k;
            t.mis[t.nmission].arg = ma ? atoi(ma) : 0;
            t.nmission++;
        }
        /* Both optional. Absent means the constructor default stands, which is 1. */
        if (TEAM_NEXT()) t.reinforcable = atoi(tk);
        if (TEAM_NEXT()) t.prebuilt = atoi(tk);
        #undef TEAM_NEXT
        #undef TEAM_NUM
        g_teams.push_back(t);
    }
    fclose(f);
    fprintf(stderr, "edit: %d teams\n", (int)g_teams.size());
}

/* Back to one INI line. Returns the length so the caller can refuse to write one that
   would smash the engine's stack buffer. */
int edit_team_line(const EditTeam& t, char* out, int cap)
{
    /* Same accumulate-safely rule as enh_rule_line: a truncating snprintf pushes n past
       cap, and then out + n is off the end and cap - n is a negative int read as a
       size_t. Twenty missions carry twenty orders. */
    int n = 0;
    if (cap > 0) out[0] = 0;
    n = enh_append(out, cap, n, "%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",
                   t.house, t.roundabout, t.learning, t.suicide, t.autocreate,
                   t.mercenary, t.priority, t.maxallowed, t.initnum, t.fear, t.nclass);
    for (int i = 0; i < t.nclass; i++)
        n = enh_append(out, cap, n, ",%s:%d", t.cls[i].code, t.cls[i].num);
    n = enh_append(out, cap, n, ",%d", t.nmission);
    for (int i = 0; i < t.nmission; i++)
        n = enh_append(out, cap, n, ",%s:%d", TEAM_MIS[t.mis[i].mission], t.mis[i].arg);
    n = enh_append(out, cap, n, ",%d,%d", t.reinforcable, t.prebuilt);
    return n;
}

const char* edit_team_type_at(int i)
{
    const int ni = EDIT_KIND_N[EDIT_KIND_INFANTRY];
    const int nu = EDIT_KIND_N[EDIT_KIND_UNIT];
    if (i < 0) return "E1";
    if (i < ni) return EDIT_ITEMS[EDIT_KIND_FIRST[EDIT_KIND_INFANTRY] + i].code;
    if (i < ni + nu) return EDIT_ITEMS[EDIT_KIND_FIRST[EDIT_KIND_UNIT] + (i - ni)].code;
    if (i < ni + nu + 4) return TEAM_AIRCRAFT[i - ni - nu];
    return "E1";
}

short g_cellTrig[EDIT_GRID_MAX];
bool  g_zoneDirty = false;
bool  g_zonePaint = false;
bool  g_tagMode = false;
int   g_zoneBrush = 1;
int  g_editTraceReq = 0;
int  g_editTraceMin = 20;
bool g_nogoPin = false;
int g_editOwner = 0;
float g_euiMouseX = -1.0f, g_euiMouseY = -1.0f;
int   g_euiHotKind = 0;
int   g_euiHotArg  = -1;
int g_editTab = 0;
int g_editArmedTab = -1;
int g_editScroll = 0;

void eui_rect(float x, float y, float w, float h, unsigned c, float a)
{
    glDisable(GL_TEXTURE_2D);
    glColor4f(EUI_RGB(c), a);
    glBegin(GL_TRIANGLES);
    glVertex2f(x, y);         glVertex2f(x + w, y);     glVertex2f(x + w, y + h);
    glVertex2f(x, y);         glVertex2f(x + w, y + h); glVertex2f(x, y + h);
    glEnd();
}

void eui_frame(float x, float y, float w, float h, unsigned c, float a)
{
    glDisable(GL_TEXTURE_2D);
    glColor4f(EUI_RGB(c), a);
    glBegin(GL_LINE_LOOP);
    glVertex2f(x + 0.5f, y + 0.5f);         glVertex2f(x + w - 0.5f, y + 0.5f);
    glVertex2f(x + w - 0.5f, y + h - 0.5f); glVertex2f(x + 0.5f, y + h - 0.5f);
    glEnd();
}

/* One ground tone per kind, so the groups read apart before a word is read. Dark
   enough that the armed and hovered treatments the tile draws behind still show. */
unsigned eui_kind_tone(int kind)
{
    switch (kind) {
    case EDIT_KIND_BUILDING: return 0x16202c;
    case EDIT_KIND_UNIT:     return 0x122630;
    case EDIT_KIND_INFANTRY: return 0x241f18;
    case EDIT_KIND_TERRAIN:  return 0x14241a;
    case EDIT_KIND_WALL:     return 0x231e1c;
    case EDIT_KIND_TIBERIUM: return 0x1c2a12;
    case EDIT_KIND_SMUDGE:   return 0x2a1a14;
    default:                 return 0x0d1520;
    }
}

/* The occupy list as a plan, at ONE cell size for every item, so a three-by-three
   construction yard reads bigger than a one-cell turret instead of merely different.
   The anchor cell is forced into the bounds even when nothing stands on it: most tree
   types occupy the cell one SOUTH of the one that was clicked, and that offset is the
   difference between a tree that lands where it was put and one that does not. An
   empty cell that is not the anchor draws nothing, which keeps a two-by-two bound
   around a single tree down to two primitives. */
void eui_footprint_plan(float x, float y, float w, float h,
                               const EditItem* it, float ts)
{
    int n = (int)it->n;
    if (n > EDIT_CELL_MAX) n = EDIT_CELL_MAX;
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    for (int k = 0; k < n; k++) {
        if (it->dx[k] < x0) x0 = it->dx[k];
        if (it->dx[k] > x1) x1 = it->dx[k];
        if (it->dy[k] < y0) y0 = it->dy[k];
        if (it->dy[k] > y1) y1 = it->dy[k];
    }
    const int gw = x1 - x0 + 1, gh = y1 - y0 + 1;
    float c = w / (float)gw;
    if (h / (float)gh < c) c = h / (float)gh;
    if (c > 13.0f * ts) c = 13.0f * ts;
    if (c < 4.0f * ts) return;          /* too small to read: the name carries the tile */
    const float gut = ts > 1.0f ? ts : 1.0f;
    const float ox = x + (w - c * gw) * 0.5f, oy = y + (h - c * gh) * 0.5f;
    for (int gy = 0; gy < gh; gy++)
        for (int gx = 0; gx < gw; gx++) {
            const int cx = gx + x0, cy = gy + y0;
            const bool anchor = (cx == 0 && cy == 0);
            bool on = false;
            for (int k = 0; k < n; k++)
                if (it->dx[k] == cx && it->dy[k] == cy) { on = true; break; }
            if (!on && !anchor) continue;
            const float px = ox + gx * c, py = oy + gy * c, s = c - gut;
            if (on) eui_rect(px, py, s, s, EUI_CYAN, 0.42f);
            eui_frame(px, py, s, s, anchor ? EUI_GOLD : EUI_LINE, on ? 0.85f : 0.55f);
        }
}

/* The scale comes in rather than being worked back out of the box. The box width is a
   fixed multiple of the panel scale only while the sidebar is at its design width, and
   it stops being one the moment a narrow window clamps the sidebar -- a size that is
   right only because of how the caller happened to be laid out is the kind of thing
   that goes quietly wrong later. */
void eui_cameo(float x, float y, float w, float h, const char* code, float ts)
{
    const SbTex* t = sb_cameo(code);
    /* The cartridge set first, then our own true-colour art where the cartridge has no
       picture for that type at all. The two fences and the two boats were never buildable
       on the console, so they fell through to the plate with usable art sitting in the
       other pack. */
    if (!t || !t->gl) t = sb_cameo_true(code);
    if (!t || !t->gl) {
        /* A linear walk of the item table, once per art-less tile. It is bounded by
           the PAGE rather than by the table: a few dozen tiles are on screen, not a
           hundred and forty. */
        const EditItem* it = eui_item_by_code(code);
        eui_rect(x, y, w, h, it ? eui_kind_tone((int)it->kind) : 0x0d1520, 1.0f);
        if (!it) return;
        const float nh = 11.0f * ts;
        if (h > nh * 2.0f) eui_footprint_plan(x, y, w, h - nh, it, ts);
        ef_text_fit(x + 2.0f * ts, y + h - nh, it->name, ts, w - 4.0f * ts,
                    EUI_RGB(EUI_DIM));
        return;
    }
    const float u = (t->uw > 0 && t->w > 0) ? (float)t->uw / (float)t->w : 1.0f;
    const float v = (t->uh > 0 && t->h > 0) ? (float)t->uh / (float)t->h : 1.0f;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t->gl);
    glColor4f(1, 1, 1, 1);
    glBegin(GL_TRIANGLES);
    glTexCoord2f(0, 0); glVertex2f(x, y);
    glTexCoord2f(u, 0); glVertex2f(x + w, y);
    glTexCoord2f(u, v); glVertex2f(x + w, y + h);
    glTexCoord2f(0, 0); glVertex2f(x, y);
    glTexCoord2f(u, v); glVertex2f(x + w, y + h);
    glTexCoord2f(0, v); glVertex2f(x, y + h);
    glEnd();
    glDisable(GL_TEXTURE_2D);
}
