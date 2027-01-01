/* eyes_ra_sprites.cpp -- classic and Red Alert sprites.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- dosclassic_mod.h ---------- */

int g_dos2dLoad = 0;
int g_dos2dMissing = 0;
unsigned char g_gunRaBase[16], g_gunRaColours[768];
int g_dos2dShadowsOff = 0;
char g_dos2dOmit[16] = "";
GLuint g_dos2dShimmerTex = 0;
unsigned char g_dos2dRemap[8][16];
unsigned char g_dos2dBase[16];
unsigned char g_dos2dPalette[3][768];
int g_dos2dTdPal = 0;
const unsigned char* g_dos2dTexPal = NULL;
char g_dos2dTexShade[16] = "";
unsigned char g_raTilePal[3][768];
CNCMapDataStruct g_raStaticMap;
unsigned g_raMapRev = 0;
int g_raTerrainLoad = 0;
int g_raStaticReady = 0;
int g_raLayersReported = 0;

bool ra2d_load_terrain(void)
{
    if (g_raTerrainLoad) return g_raTerrainLoad > 0;
    g_raTerrainLoad = -1;
    FILE* file = fopen("ra3d/terrain.pack", "rb");
    if (!file) { fprintf(stderr, "RA2D|missing ra3d/terrain.pack\n"); return false; }
    char magic[8]; uint32_t count;
    if (fread(magic, 1, 8, file) != 8 || memcmp(magic, "RA2DT002", 8) ||
        fread(&count, 4, 1, file) != 1 || count > 10000 ||
        fread(g_raTilePal, 1, sizeof g_raTilePal, file) != sizeof g_raTilePal) {
        fclose(file); return false;
    }
    g_raTiles.reserve(count);
    for (uint32_t i = 0; i < count; i++) {
        RaClassicTile tile;
        if (fread(&tile.theater, 1, 1, file) != 1 ||
            fread(tile.name, 1, 16, file) != 16 ||
            fread(&tile.icon, 2, 1, file) != 1 ||
            fread(tile.pixels, 1, 576, file) != 576) break;
        tile.name[15] = 0;
        g_raTileIndex[ra2d_key(tile.theater, tile.name, tile.icon)] = g_raTiles.size();
        g_raTiles.push_back(tile);
    }
    fclose(file);
    if (g_raTiles.size() != count) {
        fprintf(stderr, "RA2D|truncated terrain pack\n");
        g_raTiles.clear(); g_raTileIndex.clear(); return false;
    }
    g_raTerrainLoad = 1;
    fprintf(stderr, "RA2D|loaded %u original terrain icons\n", count);
    return true;
}

/* The engine's map again, after it changed templates under the mission (g_raMapStale):
   the cells that differ are taken over and g_raMapRev moves only when there are any, so a
   load that brings back the same map rebuilds nothing. */
void ra2d_refresh_map(void)
{
    g_raMapStale = false;
    static CNCMapDataStruct fresh;
    memset(&fresh, 0, sizeof fresh);
    if (!BrainGetState(GAME_STATE_STATIC_MAP, 0, (unsigned char*)&fresh, sizeof fresh)
        || fresh.MapCellX != g_raStaticMap.MapCellX || fresh.MapCellY != g_raStaticMap.MapCellY
        || fresh.MapCellWidth != g_raStaticMap.MapCellWidth
        || fresh.MapCellHeight != g_raStaticMap.MapCellHeight) return;
    int changed = 0;
    for (int i = 0; i < fresh.MapCellWidth * fresh.MapCellHeight; i++) {
        CNCStaticCellStruct& had = g_raStaticMap.StaticCells[i];
        const CNCStaticCellStruct& now = fresh.StaticCells[i];
        if (had.IconNumber == now.IconNumber
            && !strncmp(had.TemplateTypeName, now.TemplateTypeName, sizeof had.TemplateTypeName))
            continue;
        had = now;
        changed++;
    }
    if (!changed) return;
    g_raMapRev++;
    fprintf(stderr, "RA2D|map %s changed|cells=%d|rev=%u\n", g_bootScen, changed, g_raMapRev);
}

bool ra2d_fetch_map(void)
{
    if (g_raStaticReady && g_raStaticScene == g_bootScen) {
        if (g_raMapStale && BrainGetState) ra2d_refresh_map();
        return true;
    }
    if (!BrainGetState) return false;
    g_raMapStale = false;
    memset(&g_raStaticMap, 0, sizeof g_raStaticMap);
    if (!BrainGetState(GAME_STATE_STATIC_MAP, 0,
                       (unsigned char*)&g_raStaticMap, sizeof g_raStaticMap)) return false;
    if (g_raStaticMap.MapCellWidth <= 0 || g_raStaticMap.MapCellHeight <= 0 ||
        g_raStaticMap.MapCellWidth * g_raStaticMap.MapCellHeight > MAX_EXPORT_CELLS)
        return false;
    g_raStaticScene = g_bootScen;
    g_raStaticReady = 1;
    fprintf(stderr, "RA2D|map %s theater=%d bounds=%d,%d %dx%d\n",
            g_bootScen, (int)g_raStaticMap.Theater,
            g_raStaticMap.MapCellX, g_raStaticMap.MapCellY,
            g_raStaticMap.MapCellWidth, g_raStaticMap.MapCellHeight);
    return true;
}

RaClassicTile* ra2d_find_tile(char theater, const char* exported, int icon)
{
    char name[17];
    const char* suffix = strstr(exported, "_i");
    size_t len = suffix ? (size_t)(suffix - exported) : strcspn(exported, ".");
    if (len > 16) len = 16;
    memcpy(name, exported, len); name[len] = 0;
    std::unordered_map<std::string, size_t>::const_iterator it =
        g_raTileIndex.find(ra2d_key(theater, name, icon));
    return it == g_raTileIndex.end() ? NULL : &g_raTiles[it->second];
}

bool ra2d_upload_tile(RaClassicTile* tile)
{
    if (tile->texture) return true;
    unsigned char rgba[32 * 32 * 4] = {0};
    const unsigned char* pal = g_raTilePal[tile->theater == 'S' ? 0
                                       : tile->theater == 'I' ? 2 : 1];
    for (int y = 0; y < 24; y++)
        for (int x = 0; x < 24; x++) {
            const unsigned char ix = tile->pixels[y*24+x];
            unsigned char* out = &rgba[(y*32+x)*4];
            out[0] = pal[ix*3]; out[1] = pal[ix*3+1]; out[2] = pal[ix*3+2];
            out[3] = 255;
        }
    glGenTextures(1, &tile->texture);
    glBindTexture(GL_TEXTURE_2D, tile->texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 32, 32, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, rgba);
    return true;
}

void ra2d_draw_terrain(int viewX, int viewY, float ox, float oy,
                             int scale, int viewW, int viewH)
{
    if (!ra2d_load_terrain() || !ra2d_fetch_map()) return;
    const int width = g_raStaticMap.MapCellWidth;
    const int height = g_raStaticMap.MapCellHeight;
    const char theater = ra2d_theater_letter();
    glColor4f(1,1,1,1);
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++) {
            const int px = (g_raStaticMap.MapCellX+x)*24-viewX;
            const int py = (g_raStaticMap.MapCellY+y)*24-viewY;
            if (px < -24 || px >= viewW || py < -24 || py >= viewH) continue;
            const CNCStaticCellStruct& cell = g_raStaticMap.StaticCells[y*width+x];
            RaClassicTile* tile = ra2d_find_tile(theater, cell.TemplateTypeName,
                                                cell.IconNumber);
            if (!tile) tile = ra2d_find_tile(theater, "CLEAR1", 0);
            if (!tile || !ra2d_upload_tile(tile)) continue;
            glBindTexture(GL_TEXTURE_2D, tile->texture);
            glBegin(GL_QUADS);
            dos2d_quad(ox+px*scale, oy+py*scale, ox+(px+24)*scale, oy+(py+24)*scale,
                       0, 0, 24.0f/32.0f, 24.0f/32.0f);
            glEnd();
        }
}

unsigned long long g_dosShapeLookups=0,g_dosShapeChecks=0,g_dosShapeBad=0,g_dosShapeBuilds=0,g_dosShapeFallbacks=0;

bool dos2d_read_shape(FILE* f, Dos2DShape& s)
{
    uint16_t wh[2];
    uint32_t frames, bytes;
    if (fread(s.name, 1, sizeof s.name, f) != sizeof s.name || fread(wh, 2, 2, f) != 2
        || fread(&frames, 4, 1, f) != 1 || fread(&bytes, 4, 1, f) != 1
        || !wh[0] || !wh[1] || wh[0] > 1024 || wh[1] > 1024
        || !frames || frames > 1024 || bytes > 20000000) return false;
    s.name[15] = 0;
    s.w = wh[0]; s.h = wh[1]; s.frames = (int)frames;
    s.zipped.resize(bytes);
    return fread(s.zipped.data(), 1, bytes, f) == bytes;
}

bool dos2d_load_gun_ra()
{
    FILE* f = fopen("gunra-sprites.pack", "rb");
    if (!f) return false;
    char magic[8];
    uint32_t count = 0;
    bool ok = fread(magic, 1, sizeof magic, f) == sizeof magic && !memcmp(magic, "GUNRA001", 8)
        && fread(&count, 4, 1, f) == 1 && count > 0 && count <= 32
        && fread(g_gunRaBase, 1, sizeof g_gunRaBase, f) == sizeof g_gunRaBase
        && fread(g_gunRaColours, 1, sizeof g_gunRaColours, f) == sizeof g_gunRaColours;
    std::vector<Dos2DShape> shapes;
    for (uint32_t i = 0; ok && i < count; ++i) {
        Dos2DShape shape;
        ok = dos2d_read_shape(f, shape) && gun_ra_name(shape.name);
        if (ok) {
            shape.gunRa = true;
            shapes.push_back(std::move(shape));
        }
    }
    fclose(f);
    if (!ok) return false;
    for (auto& shape : shapes) g_dos2dShapes.push_back(std::move(shape));
    g_dosShapeIndex.clear();
    return true;
}

bool dos2d_load(void)
{
    if (g_dos2dLoad) return g_dos2dLoad > 0;
    g_dosShapeIndex.clear();
    g_dos2dLoad = -1;
    const char* path = g_dos2dRa ? "ra3d/dosclassic.pack" : "dosclassic.pack";
    FILE* f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "DOS2D|missing %s\n", path); return false; }
    char magic[8]; uint32_t count = 0;
    const bool got = fread(magic, 1, 8, f) == 8;
    /* Tiberian Dawn's DOS2D003 is DOS2D002 with the theater palettes after the remaps. */
    const bool tdPal = got && !g_dos2dRa && !memcmp(magic, "DOS2D003", 8);
    if (!got || (memcmp(magic, g_dos2dRa ? "DOS2D005" : "DOS2D002", 8) && !tdPal)
        || fread(&count, 4, 1, f) != 1 || count > 1024
        || (g_dos2dRa && fread(g_dos2dBase, 1, 16, f) != 16)
        || fread(g_dos2dRemap, 1, sizeof g_dos2dRemap, f) != sizeof g_dos2dRemap) { fclose(f); return false; }
    if (g_dos2dRa && fread(g_dos2dPalette, 1, sizeof g_dos2dPalette, f)
                      != sizeof g_dos2dPalette) { fclose(f); return false; }
    if (tdPal) {
        /* TEMPERAT.PAL and DESERT.PAL as the 1995 VGA palettes hold them, six bits a
           channel, widened as the sidebar's palette is (v << 2). */
        unsigned char pal6[2][768];
        if (fread(pal6, 1, sizeof pal6, f) != sizeof pal6) { fclose(f); return false; }
        for (int t = 0; t < 2; t++)
            for (int i = 0; i < 768; i++) g_dos2dPalette[t][i] = (unsigned char)(pal6[t][i] << 2);
        memcpy(g_dos2dPalette[2], g_dos2dPalette[0], 768);
        g_dos2dTdPal = 1;
    }
    if (!g_dos2dRa)
        for (int i = 0; i < 16; i++) g_dos2dBase[i] = (unsigned char)(176+i);
    for (uint32_t i = 0; i < count; i++) {
        Dos2DShape s;
        if (!dos2d_read_shape(f, s)) break;
        g_dos2dShapes.push_back(std::move(s));
    }
    fclose(f);
    if (g_dos2dShapes.size() != count) {
        fprintf(stderr, "DOS2D|truncated sprite pack\n"); g_dos2dShapes.clear(); return false;
    }
    if (!g_dos2dRa && g_sb.GunPlayers && !dos2d_load_gun_ra()) {
        g_dos2dShapes.clear();
        return false;
    }
    g_dos2dLoad = 1;
    /* Tiberian Dawn keeps the line its Classic gates read; Red Alert names itself. */
    fprintf(stderr, "DOS2D|loaded %u original %sSHP shapes\n", count,
            g_dos2dRa ? "Red Alert " : "");
    return true;
}

Dos2DShape* dos2d_shape(const char* name)
{
    const int mode=dos_shape_index_mode();
    if(!mode)return dos2d_shape_linear(name);
    ++g_dosShapeLookups;
    if(!g_dosShapeIndex.matches(g_dos2dShapes)){
        const char* allow=getenv("OPENCNC3D_SHAPE_INDEX_BUILD_OK");
        if((allow&&!strcmp(allow,"0")) || !g_dosShapeIndex.build(g_dos2dShapes)){
            ++g_dosShapeFallbacks;return dos2d_shape_linear(name);
        }
        ++g_dosShapeBuilds;
    }
    const int index=g_dosShapeIndex.find(g_dos2dShapes,name);
    Dos2DShape* result=index>=0?&g_dos2dShapes[(size_t)index]:NULL;
    if(mode==2){++g_dosShapeChecks;if(result!=dos2d_shape_linear(name))++g_dosShapeBad;}
    return result;
}

ScreenPoly dos2d_object_screen_poly(const SimObject& o, int fbw, int fbh)
{
    sb_layout(fbw, fbh);
    ScreenPoly poly;
    dop_reset(&poly);
    char theater_name[20];
    snprintf(theater_name, sizeof theater_name, "%c/%s",
             g_dos2dRa ? ra2d_theater_letter()
                       : g_pack.theater[0], o.type);
    const Dos2DShape* shape = dos2d_shape(theater_name);
    if (!shape) shape = dos2d_shape(o.type);
    const float worldScale = g_dos2dRa ? (float)g_ra95WorldScale : (float)g_dbScale;
    const float width = (float)(shape ? shape->w :
                                o.kind == K_BUILDING ? o.fw*24 : 24) * worldScale;
    const float height = (float)(shape ? shape->h :
                                 o.kind == K_BUILDING ? o.fh*24 : 24) * worldScale;
    float col, row;
    world_to_screen(o.ex, 0.0f, o.ez, fbw, fbh, &col, &row);
    if (o.kind == K_UNIT && o.alt)
        row -= (float)(o.alt * 24 / 256) * worldScale;
    if (g_sb.GunPlayers && !g_dos2dRa && o.kind == K_AIRCRAFT)
        row -= o.alt * worldScale;
    /* DLL_Draw_Intercept and dos2d_draw_shape both centre the SHP at the
       object's render coordinate. Use that rectangle for click and script aims. */
    dop_add(&poly, col-width*0.5f, row-height*0.5f);
    dop_add(&poly, col+width*0.5f, row-height*0.5f);
    dop_add(&poly, col+width*0.5f, row+height*0.5f);
    dop_add(&poly, col-width*0.5f, row+height*0.5f);
    dop_finish(&poly);
    return poly;
}

Dos2DShadowBlend dos2d_shadow_blend(void)
{
    static const Dos2DShadowBlend rows[] = {
        { "TEMPERAT", 36, 24,  0, 164 },
        { "WINTER",   36, 24,  0, 164 },
        { "DESERT",   46, 38,  6, 141 },
    };
    if (g_dos2dRa) { const Dos2DShadowBlend ra = { "RA", 0, 0, 0, 130 }; return ra; }
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
        if (!strcmp(g_pack.theater, rows[i].theater)) return rows[i];
    const Dos2DShadowBlend fade = { "", 0, 0, 0, 100 };
    return fade;
}

/* OPENCNC3D_REMAPDUMP=1: one line per building the first time a sprite path draws it in
 * its house colour, saying which remap row it was drawn through, so a check can hold the
 * drawn colour against the engine's own (the remap= of the object dump). `path` names the
 * drawing path: cls for the flat 2D view, card for Red Alert's sprite cards on 3D ground. */
void dos2d_remap_dump(const char* path, const CNCObjectStruct& o, int drawn)
{
    static const bool on = getenv("OPENCNC3D_REMAPDUMP") != NULL;
    static std::set<std::pair<std::string, int> > seen;
    if (!on || o.Type != BUILDING || o.SubObject) return;
    if (!seen.insert(std::make_pair(std::string(path), (int)o.ID)).second) return;
    printf("REMAP2D|%s|%s|id=%d|owner=%d|drawn=%d\n", path, o.AssetName, (int)o.ID,
           (int)o.Owner, drawn);
}

/* DisplayClass::FadingRed for the palette given: Build_Fading_Table(GamePalette, FadingRed,
 * RED, 140) (redalert/display.cpp, common/fading.cpp), every index moved 140/256 of the
 * way toward palette entry RED (8) and matched to the nearest other entry, ties to the
 * later one, on the 6-bit palette the engine holds. Index 0 stays transparent. */
const unsigned char* dos2d_fading_red(const unsigned char* pal)
{
    static const unsigned char* builtFor = NULL;
    static unsigned char table[256];
    if (builtFor == pal) return table;
    unsigned char p6[768];
    for (int i = 0; i < 768; i++) p6[i] = (unsigned char)(pal[i] >> 2);
    const int fraction = 140 >> 1;
    const int tr = p6[8 * 3], tg = p6[8 * 3 + 1], tb = p6[8 * 3 + 2];
    table[0] = 0;
    for (int i = 1; i < 256; i++) {
        /* (the engine's arithmetic: the signed step floored by an arithmetic shift, so
           each channel's ideal rounds up) */
        const int ideal[3] = {
            p6[i * 3]     - (((p6[i * 3]     - tr) * fraction * 2) >> 8),
            p6[i * 3 + 1] - (((p6[i * 3 + 1] - tg) * fraction * 2) >> 8),
            p6[i * 3 + 2] - (((p6[i * 3 + 2] - tb) * fraction * 2) >> 8) };
        unsigned best = 0xFFFFFFFFu;
        int match = 8;
        for (int j = 1; j < 256; j++) {
            if (j == i) continue;
            const int dr = p6[j * 3] - ideal[0], dg = p6[j * 3 + 1] - ideal[1],
                      db = p6[j * 3 + 2] - ideal[2];
            const unsigned v = (unsigned)(dr * dr + dg * dg + db * db);
            if (v <= best) { best = v; match = j; }
            if (v == 0) break;
        }
        table[i] = (unsigned char)match;
    }
    builtFor = pal;
    return table;
}

/* Drop every cached sprite texture, so the next draw decodes through the palette and
 * shadow colour in force now; a campaign that moves from a Temperate map to a Desert
 * one changes both. */
void dos2d_flush_textures(void)
{
    for (size_t i = 0; i < g_dos2dShapes.size(); i++) {
        Dos2DShape& s = g_dos2dShapes[i];
        glDeleteTextures((GLsizei)(sizeof s.tex / sizeof s.tex[0]), s.tex);
        memset(s.tex, 0, sizeof s.tex);
    }
    g_dos2dTexPal = NULL;
    g_dos2dTexShade[0] = 0;
}

bool dos2d_upload(Dos2DShape* s, int remap, bool ghost, bool flash, bool shadow,
                         bool trans)
{
    const int slot = remap >= 0 && remap < 8 ? remap+1 : 0;
    const unsigned char* iron = remap == DOS2D_REMAP_IRON ? dos2d_fading_red(dos2d_palette()) : NULL;
    const int texSlot = dos2d_tex_slot(remap, ghost, flash, shadow, trans);
    if (g_dos2dTexPal != dos2d_palette()
        || strcmp(g_dos2dTexShade, dos2d_shadow_blend().theater)) {
        dos2d_flush_textures();
        g_dos2dTexPal = dos2d_palette();
        snprintf(g_dos2dTexShade, sizeof g_dos2dTexShade, "%s", dos2d_shadow_blend().theater);
    }
    if (s->tex[texSlot]) return true;
    const size_t rawbytes = (size_t)s->w * s->h * s->frames;
    std::vector<unsigned char> indices(rawbytes);
    uLongf outbytes = (uLongf)rawbytes;
    if (uncompress(indices.data(), &outbytes, s->zipped.data(), (uLong)s->zipped.size()) != Z_OK
        || outbytes != rawbytes) return false;
    s->cols = 1024 / s->w;
    if (s->cols < 1) s->cols = 1;
    if (s->cols > s->frames) s->cols = s->frames;
    s->tw = dos2d_pow2(s->cols * s->w);
    s->th = dos2d_pow2(((s->frames + s->cols - 1) / s->cols) * s->h);
    std::vector<unsigned char> rgba((size_t)s->tw * s->th * 4, 0);
    const unsigned char* basePalette = dos2d_palette();
    const unsigned char* ramp = s->gunRa ? g_gunRaBase : g_dos2dBase;
    for (int fr = 0; fr < s->frames; fr++) {
        const int sx = (fr % s->cols) * s->w, sy = (fr / s->cols) * s->h;
        for (int y = 0; y < s->h; y++)
            for (int x = 0; x < s->w; x++) {
                const unsigned char ix = indices[((size_t)fr * s->h + y) * s->w + x];
                const unsigned char* pal = s->gunRa ? g_gunRaColours : basePalette;
                unsigned char colour = ix;
                if (iron)
                    colour = iron[ix];
                else if (slot)
                    for (int band = 0; band < 16; band++)
                        if (ix == ramp[band]) {
                            colour = g_dos2dRemap[slot-1][band];
                            pal = basePalette;
                            break;
                        }
                unsigned char* p = &rgba[((size_t)(sy+y) * s->tw + sx+x) * 4];
                if (shadow && ix) {
                    /* SHAPE_FADING | SHAPE_PREDATOR darkens the ground under the
                       whole silhouette rather than drawing a second aircraft, in the
                       theater's shadow colour (dos2d_shadow_blend). */
                    const Dos2DShadowBlend sb = dos2d_shadow_blend();
                    p[0] = sb.r; p[1] = sb.g; p[2] = sb.b; p[3] = sb.a;
                } else if ((trans || (ghost && g_dos2dRa && strcmp(s->name, "MOVEFLSH")))
                           && ix) {
                    /* TranslucentTable (dos2d_magic_alpha). Drawing those source
                       colours raw gives a muzzle flash a white disc and makes corpses
                       green. Red Alert's ghost draws also shade LTGREEN, as
                       Map.UnitShadow does, at 130. */
                    bool shaded;
                    int alpha = dos2d_magic_alpha(ix, &shaded);
                    if (!trans && ix == 4) { alpha = 130; shaded = true; }
                    p[0] = shaded ? 0 : pal[colour*3];
                    p[1] = shaded ? 0 : pal[colour*3+1];
                    p[2] = shaded ? 0 : pal[colour*3+2];
                    p[3] = (unsigned char)alpha;
                } else if (ghost && ix == 4) {
                    p[0] = p[1] = p[2] = 0; p[3] = 130;
                } else if (ghost && !strcmp(s->name, "MOVEFLSH") && ix == 1) {
                    /* AnimClass uses Map.WhiteTranslucentTable for MOVEFLSH.
                     * Its only drawn index is 1, faded 80/256 toward white. */
                    p[0] = p[1] = p[2] = 255; p[3] = 80;
                } else if (!strcmp(s->name, "SHADOW")) {
                    /* DisplayClass::Init_Theater: BLACK is solid; palette indices
                     * 16,15,14,13 fade toward black by 130,170,250,250/255. */
                    p[0] = p[1] = p[2] = 0;
                    p[3] = ix == 0 ? 0 : ix == 16 ? 130 : ix == 15 ? 170
                         : ix == 14 || ix == 13 ? 250 : 255;
                } else {
                    p[0] = pal[colour*3]; p[1] = pal[colour*3+1]; p[2] = pal[colour*3+2];
                    if (flash && ix) {
                        /* Map.FadingLight fades the base palette 85/255 toward white. */
                        p[0] = (unsigned char)((p[0]*170 + 255*85) / 255);
                        p[1] = (unsigned char)((p[1]*170 + 255*85) / 255);
                        p[2] = (unsigned char)((p[2]*170 + 255*85) / 255);
                    }
                    p[3] = ix == 0 ? 0 : 255;
                }
            }
    }
    glGenTextures(1, &s->tex[texSlot]);
    glBindTexture(GL_TEXTURE_2D, s->tex[texSlot]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, s->tw, s->th, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, rgba.data());
    return true;
}

void dos2d_draw_shape(const char* name, int frame, int px, int py,
                             bool centered, float ox, float oy, int scale, int remap,
                             bool ghost, bool flash, bool shadow,
                             bool trans)
{
    Dos2DShape* s = dos2d_shape(name);
    if (!s) {
        static std::set<std::string> missing;
        g_dos2dMissing++;
        if (missing.insert(name).second) fprintf(stderr, "DOS2D|missing original SHP %s\n", name);
        return;
    }
    if (!dos2d_upload(s,remap,ghost,flash,shadow,trans)) return;
    const int fr = frame < s->frames && frame >= 0 ? frame : 0;
    const int sx = (fr % s->cols)*s->w, sy = (fr/s->cols)*s->h;
    const float x0 = ox + (px-(centered ? s->w/2 : 0))*scale;
    const float y0 = oy + (py-(centered ? s->h/2 : 0))*scale;
    const int texSlot = dos2d_tex_slot(remap, ghost, flash, shadow, trans);
    if (ghost || shadow || trans) {
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glAlphaFunc(GL_GREATER,0.0f); /* white move flash has alpha below 0.5 */
    }
    glBindTexture(GL_TEXTURE_2D,s->tex[texSlot]);
    glBegin(GL_QUADS);
    dos2d_quad(x0,y0,x0+s->w*scale,y0+s->h*scale,
               (float)sx/s->tw,(float)sy/s->th,
               (float)(sx+s->w)/s->tw,(float)(sy+s->h)/s->th);
    glEnd();
    if (ghost || shadow || trans) { glDisable(GL_BLEND); glAlphaFunc(GL_GREATER,0.5f); }
}

int dos2d_visual(int cloak, int stage, bool ours)
{
    enum { UNCLOAKED, CLOAKING, CLOAKED, UNCLOAKING };
    const int MAX_UNCLOAK_STAGE = 38;
    if (cloak == UNCLOAKED) return D2V_NORMAL;
    if (cloak == CLOAKED) return ours ? D2V_SHADOWY : D2V_HIDDEN;
    if (stage < 0) return D2V_SHADOWY;          /* stage unknown: see above */
    if (cloak == UNCLOAKING) stage = MAX_UNCLOAK_STAGE - stage;
    if (stage <= 0) return D2V_NORMAL;
    stage = (stage << 8) / MAX_UNCLOAK_STAGE;   /* Cardinal_To_Fixed */
    if (stage < 0x40) return D2V_INDISTINCT;
    if (stage < 0x80) return D2V_DARKEN;
    if (stage < 0xC0) return D2V_SHADOWY;
    if (ours) return D2V_SHADOWY;
    if (stage < 0xFF) return D2V_RIPPLE;
    return D2V_HIDDEN;
}

/* The cloaking device's stage for a layer's unit, from the object dump, or -1 when the
   dump does not carry this unit or its cloak. A dump without the two cloak fields (Red
   Alert's) reads UNCLOAKED with stage 0 for everything, so the stage is taken only where
   the dump's cloak state is the layer's own. */
int dos2d_cloak_stage(const CNCObjectStruct& o)
{
    const int kind = o.Type == UNIT ? K_UNIT : o.Type == INFANTRY ? K_INFANTRY
                   : o.Type == AIRCRAFT ? K_AIRCRAFT : o.Type == BUILDING ? K_BUILDING : -1;
    if (kind < 0) return -1;
    for (size_t i = 0; i < g_objects.size(); i++)
        if (g_objects[i].id == o.ID && g_objects[i].kind == kind)
            return g_objects[i].cloak == o.Cloak ? g_objects[i].cstage : -1;
    return -1;
}

/* SHAPE_PREDATOR, the cloaking shimmer: BF_Predator_Trans (common/keybuff.cpp) as
 * CC_Draw_Shape (conquer.cpp) sets it up. Every pixel under the shape takes the colour
 * already on the screen a few pixels away: 1 3 2 5 2 3 4 1 to the right along its own
 * row, the step moving on one place per pixel drawn and starting at the game frame modulo
 * 8; when the shape's centre is right of the middle of the tactical view, the same steps
 * to the left along the row below. A step that would leave the view keeps the pixel.
 * Done on the 1995 pixel grid: the picture under the shape is read back, one sample per
 * 1995 pixel, shifted, and drawn over itself. */
void dos2d_shimmer(const char* name, int frame, int px, int py, float ox, float oy,
                          int scale, int viewW, int viewH, int fbh)
{
    Dos2DShape* s = dos2d_shape(name);
    if (!s || scale < 1) return;
    if (s->raw.empty()) {
        const size_t rawbytes = (size_t)s->w * s->h * s->frames;
        s->raw.resize(rawbytes);
        uLongf outbytes = (uLongf)rawbytes;
        if (uncompress(s->raw.data(), &outbytes, s->zipped.data(), (uLong)s->zipped.size()) != Z_OK
            || outbytes != rawbytes) { s->raw.clear(); return; }
    }
    const int fr = frame < s->frames && frame >= 0 ? frame : 0;
    const unsigned char* idx = &s->raw[(size_t)fr * s->w * s->h];
    const int sx0 = px - s->w/2, sy0 = py - s->h/2;
    /* the 1995 pixels the steps can read: five either side, one row below */
    const int rx0 = std::max(0, sx0 - 5), rx1 = std::min(viewW, sx0 + s->w + 5);
    const int ry0 = std::max(0, sy0),     ry1 = std::min(viewH, sy0 + s->h + 1);
    if (rx1 <= rx0 || ry1 <= ry0) return;
    const int rw = (rx1 - rx0) * scale, rh = (ry1 - ry0) * scale;
    std::vector<unsigned char> under((size_t)rw * rh * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels((int)lroundf(ox) + rx0*scale, fbh - ((int)lroundf(oy) + ry1*scale), rw, rh,
                 GL_RGBA, GL_UNSIGNED_BYTE, under.data());
    /* glReadPixels rows run bottom up; sample the middle of each 1995 pixel */
    auto at = [&](int x, int y) -> const unsigned char* {
        const int col = (x - rx0)*scale + scale/2, row = (ry1 - 1 - y)*scale + scale/2;
        return &under[((size_t)row * rw + col) * 4];
    };
    static const int steps[8] = { 1, 3, 2, 5, 2, 3, 4, 1 };
    const int engineFrame = g_engineFrame > 0 ? g_engineFrame : 0;
    const bool left = px > viewW / 2;
    unsigned step = left ? (unsigned)(-engineFrame) % 8u : (unsigned)engineFrame % 8u;
    const int tw = dos2d_pow2(s->w), th = dos2d_pow2(s->h);
    std::vector<unsigned char> rgba((size_t)tw * th * 4, 0);
    for (int y = 0; y < s->h; y++)
        for (int x = 0; x < s->w; x++) {
            const int vx = sx0 + x, vy = sy0 + y;
            if (!idx[y * s->w + x] || vx < 0 || vx >= viewW || vy < 0 || vy >= viewH) continue;
            const int fx = left ? vx - steps[step] : vx + steps[step];
            const int fy = left ? vy + 1 : vy;
            step = (step + 1) % 8;
            const bool inside = fx >= rx0 && fx < rx1 && fy >= ry0 && fy < ry1;
            const unsigned char* c = inside ? at(fx, fy) : at(vx, vy);
            unsigned char* p = &rgba[((size_t)y * tw + x) * 4];
            p[0] = c[0]; p[1] = c[1]; p[2] = c[2]; p[3] = 255;
        }
    if (!g_dos2dShimmerTex) glGenTextures(1, &g_dos2dShimmerTex);
    glBindTexture(GL_TEXTURE_2D, g_dos2dShimmerTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tw, th, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    const float x0 = ox + sx0*scale, y0 = oy + sy0*scale;
    glColor4f(1,1,1,1);
    glBegin(GL_QUADS);
    dos2d_quad(x0, y0, x0 + s->w*scale, y0 + s->h*scale,
               0.0f, 0.0f, (float)s->w/tw, (float)s->h/th);
    glEnd();
}

/* TechnoClass::Draw_It in the 1995 source uses WHITE one-pixel corners sized
 * from Class_Of().Dimensions, and a four-row black-outlined health bar. */
void dos2d_solid(float x, float y, float w, float h, unsigned char colour)
{
    const unsigned char* pal = dos2d_palette();
    glColor3ub(pal[colour*3],pal[colour*3+1],pal[colour*3+2]);
    glBegin(GL_QUADS);
    glVertex2f(x,y); glVertex2f(x+w,y);
    glVertex2f(x+w,y+h); glVertex2f(x,y+h);
    glEnd();
}

unsigned int dos2d_player_mask(void)
{
    /* Selection and target flashing both use HousesType bit positions, the order of
       each game's house table (Tiberian Dawn's hdata.cpp: GoodGuy, BadGuy, Neutral,
       Special, then the eight multiplayer houses). A skirmish player is one of those
       Multi houses, so a mask that knew only GoodGuy and BadGuy hid every selection
       bracket and target flash of a skirmish. */
    static const char* const ra_houses[] = {
        "Spain", "Greece", "USSR", "England", "Ukraine", "Germany",
        "France", "Turkey", "GoodGuy", "BadGuy", "Neutral", "JP",
        "Multi1", "Multi2", "Multi3", "Multi4", "Multi5", "Multi6",
        "Multi7", "Multi8"
    };
    static const char* const td_houses[] = {
        "GoodGuy", "BadGuy", "Neutral", "Special",
        "Multi1", "Multi2", "Multi3", "Multi4", "Multi5", "Multi6",
        "Multi7", "Multi8"
    };
    const char* const* houses = g_dos2dRa ? ra_houses : td_houses;
    const unsigned int count = g_dos2dRa ? sizeof ra_houses / sizeof ra_houses[0]
                                         : sizeof td_houses / sizeof td_houses[0];
    for (unsigned int i = 0; i < count; i++)
        if (!strcmp(g_playerHouse, houses[i])) return 1u << i;
    return 1u;
}

void dos2d_selection(const CNCObjectStruct& o, int px, int py,
                            float ox, float oy, int scale)
{
    const bool selected = (o.IsSelectedMask & dos2d_player_mask()) != 0;
    if (!selected) {
        const bool hovered = g_hbHovId >= 0 && o.ID == g_hbHovId
                          && (int)o.Type == dll_type_of((ObjKind)g_hbHovKind);
        const bool mortal = o.Type == INFANTRY || o.Type == UNIT || o.Type == AIRCRAFT
                         || o.Type == BUILDING || o.Type == VESSEL;
        if (!mortal || !hb_should_show(o.Strength, o.MaxStrength, hovered ? 1 : 0)) return;
    }
    const int w = std::max(4,std::min(192,(int)o.DimensionX));
    const int h = std::max(4,std::min(192,(int)o.DimensionY));
    if (o.Type == INFANTRY) py -= 6;
    if (o.Type == BUILDING && !strcmp(o.TypeName,"PYLE")) py -= 5;
    const int lx = w/2, ly = h/2, dx = std::max(1,w/5), dy = std::max(1,h/5);
    const bool health = o.Strength > 0 && o.MaxStrength > 0;
    const int fudge = health ? 4 : 0;
    const float x0=ox+(px-lx)*scale, x1=ox+(px+lx)*scale;
    const float yt=oy+(py-ly+fudge)*scale, yb=oy+(py+ly)*scale;
    glDisable(GL_TEXTURE_2D);
    if (health) {
        const float hy=oy+(py-ly)*scale;
        dos2d_solid(x0,hy,w*scale,4*scale,12); /* BLACK */
        const float ratio=std::max(0.0f,std::min(1.0f,(float)o.Strength/o.MaxStrength));
        const int filled=std::max(1,std::min(w-2,(int)((w-2)*ratio)));
        dos2d_solid(x0+scale,hy+scale,filled*scale,2*scale,
                    ratio<0.25f ? 8 : ratio<0.5f ? 5 : 4);
    }
    if (!selected) { glColor4f(1,1,1,1); glEnable(GL_TEXTURE_2D); return; }   /* under the pointer */
    const float t=(float)scale, hx=dx*scale, vy=dy*scale;
    dos2d_solid(x0,yt,hx,t,15); dos2d_solid(x0,yt,t,vy,15);
    dos2d_solid(x1-hx,yt,hx,t,15); dos2d_solid(x1-t,yt,t,vy,15);
    dos2d_solid(x1-hx,yb-t,hx,t,15); dos2d_solid(x1-t,yb-vy,t,vy,15);
    dos2d_solid(x0,yb-t,hx,t,15); dos2d_solid(x0,yb-vy,t,vy,15);
    glColor4f(1,1,1,1);
    glEnable(GL_TEXTURE_2D);
    /* RED ALERT'S CONTROL GROUP, as Draw_It hands Draw_Pips the pip origin (x-lx)+5,
       y+ly-3 and Draw_Pips centres PIP_NUMBERS+digit two right of it and one up, four
       further up for a type with a pip row (grp_atlas in cnc_eyes.cpp has the rest).
       Draw_Pips runs only for a selected object of the player's side; the selected half
       is this function's own first test. The bottom is the row the bottom strokes above
       are drawn on, py+ly-1 (Draw_Line's is py+ly), so the digit keeps the place 1996
       gave it against the stroke: its last row of ink directly above it. */
    if (g_grpOn && g_dos2dRa && o.ControlGroup < 10 && o.Owner >= 0 && o.Owner < 32
        && ((1u << o.Owner) & dos2d_player_mask()) && grp_atlas()) {
        const int digit = grp_digit((int)o.ControlGroup);
        const int bottom = py + ly - 1;
        const int gx = px - lx + 5 + 2, gy = bottom - 3 + (o.MaxPips > 0 ? -5 : -1);
        const float gx0 = ox + (float)(gx - g_grpW/2)*scale;
        const float gy0 = oy + (float)(gy - g_grpH/2)*scale;
        const float gx1 = gx0 + (float)(g_grpW*scale), gy1 = gy0 + (float)(g_grpH*scale);
        glBindTexture(GL_TEXTURE_2D, g_grpTex);
        glBegin(GL_QUADS);
        grp_quad(digit, gx0, gy0, gx1, gy1);
        glEnd();
        if (g_dos2dGroupRecs.size() < 256) {
            Dos2DGroupRec r;
            memset(&r, 0, sizeof r);
            snprintf(r.type, sizeof r.type, "%s", o.TypeName);
            r.id = o.ID; r.group = (int)o.ControlGroup; r.digit = digit;
            r.x0 = gx0; r.y0 = gy0; r.x1 = gx1; r.y1 = gy1;
            g_dos2dGroupRecs.push_back(r);
        }
    }
    /* RED ALERT: WHAT A SPY SHOWS over a selected building (spyinfo_mod.h), from the same
       pip origin, (px-lx)+5 and the box's bottom less three, and the building's centre,
       where Draw_It draws a spied factory's cameo. */
    if (g_dos2dRa && o.Type == BUILDING)
        spy_draw_classic((int)o.ID, px - lx + 5, py + ly - 1 - 3, px, py, ox, oy, scale);
}

/* THE OBELISK'S BEAM, as TechnoClass::Draw_It drew it: the firer's three lines, each in
 * its own palette colour (two outer 0x7D, the core 0x7F, drawn in that order so the core
 * is on top), from the source pixel moved by the line's own x offset to the target pixel,
 * one 1995 pixel wide. Drawn straight after the firer's own sprite, which is where Draw_It
 * drew them, so whatever is drawn later covers them as it did then; a firer that is not
 * drawn draws no beam. The beams and their five-frame clock are laser_mod.h's. The ends are
 * the engine's coordinates in 1995 pixels, by the same lepton-to-pixel rule the anims use
 * here; Bresenham, both ends included, as the 1995 line routine. */
void dos2d_line(int x0, int y0, int x1, int y1, unsigned char colour,
                       float ox, float oy, int scale, int* rgb)
{
    const unsigned char* pal = g_dos2dRa ? g_dos2dPalette[ra2d_pal_index()]
                             : g_dbPack ? g_dbPack->pal8 : g_dosPal8;
    rgb[0] = pal[colour * 3]; rgb[1] = pal[colour * 3 + 1]; rgb[2] = pal[colour * 3 + 2];
    const int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    const int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (int guard = 0; guard < 4096; guard++) {
        dos2d_solid(ox + x0 * scale, oy + y0 * scale, (float)scale, (float)scale, colour);
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

int dos2d_draw_lasers(const CNCObjectStruct& o, int viewX, int viewY,
                             float ox, float oy, int scale)
{
    /* the layer export's object types against the engine's RTTI numbers */
    const int rtti = o.Type == INFANTRY ? 1 : o.Type == UNIT ? 3 : o.Type == AIRCRAFT ? 5
                   : o.Type == BUILDING ? 7 : -1;
    if (rtti < 0 || g_lasers.empty()) return 0;
    int drawn = 0;
    for (size_t i = 0; i < g_lasers.size(); i++) {
        const LaserBeam& b = g_lasers[i];
        if (b.l.kind != rtti || b.l.id != (int)o.ID || !laser_live(b, NULL)) continue;
        const int sx = (int)floorf(b.l.sx * 24.0f) - viewX;
        const int sy = (int)floorf(b.l.sz * 24.0f) - viewY;
        const int tx = (int)floorf(b.l.tx * 24.0f) - viewX;
        const int ty = (int)floorf(b.l.tz * 24.0f) - viewY;
        glDisable(GL_TEXTURE_2D);
        for (int k = 0; k < b.l.count && k < 3; k++)
            if (b.l.colour[k] >= 0)
                dos2d_line(sx + b.l.off[k], sy, tx, ty, (unsigned char)b.l.colour[k],
                           ox, oy, scale, g_laserClassicRGB[k]);
        glColor4f(1, 1, 1, 1);
        glEnable(GL_TEXTURE_2D);
        drawn++;
    }
    g_laserDrawn += drawn;
    if (drawn) g_laserDrawnMode = FX_MODE_CLASSIC;
    return drawn;
}

/* The engine's EFX|ANIM export carries the original AnimType, shape name, Start and
 * live Stage. WINDOW_VIRTUAL replaces several legacy animations with 3D variants,
 * so GAME_STATE_LAYERS cannot supply their DOS sprites. Use the original records,
 * omitting only the five *_VIRTUAL types at the end of AnimType. */
int dos2d_draw_anims(bool ground, int viewX, int viewY,
                            float ox, float oy, int scale, int viewW, int viewH)
{
    int drawn=0;
    for (size_t i=0;i<g_efxAnims.size();i++) {
        const EfxAnim& a=g_efxAnims[i];
        char theater_name[16];
        snprintf(theater_name,sizeof theater_name,"%c/%s",
                 ra2d_theater_letter(),a.name);
        const char* art = g_dos2dRa && dos2d_shape(theater_name) ? theater_name : a.name;
        const Dos2DShape* shape=dos2d_shape(art);
        /* (the engine's own number, etype: under Red Alert `type` is Tiberian Dawn's
           counterpart for the 3D effects, ra3d_effects_mod.h, and -2 for none) */
        if (a.etype<0 || (!g_dos2dRa && a.etype>=80)
            || (a.ground!=0)!=ground || a.stages<=0
            || a.stage<0 || a.stage>=a.stages || !shape
            || a.start+a.stage<0 || a.start+a.stage>=shape->frames) continue;
        const int px=(int)floorf(a.wx*24.0f)-viewX;
        const int py=(int)floorf(a.wz*24.0f)-viewY;
        if (px<-192 || px>viewW+192 || py<-192 || py>viewH+192
            || shroud_cell_hidden((int)floorf(a.wx),(int)floorf(a.wz))) continue;
        bool translucent, trans = false;
        if (g_dos2dRa) {
            translucent = !strcmp(a.name,"MOVEFLSH") || !strcmp(a.name,"GUNFIRE") ||
                          !strcmp(a.name,"CORPSE1") || !strcmp(a.name,"CORPSE2") ||
                          !strcmp(a.name,"CORPSE3");
        } else {
            /* Tiberian Dawn's AnimClass::Draw_It (anim.cpp): the dinosaur deaths, the
               atom blast and the flag go through Map.UnitShadow, MOVEFLSH (IsWhiteTrans)
               through WhiteTranslucentTable, and the two types adata.cpp flags
               IsTranslucent, the muzzle flash GUNFIRE and the smoke puff SMOKEY, through
               TranslucentTable. Without it GUNFIRE's white rim draws as a solid disc. */
            /* The ghost draws: dos2d_upload gives MOVEFLSH its white table and the
               rest UnitShadow's shaded LTGREEN. */
            static const char* const ghosted[] = {
                "TRIC", "TREX", "STEG", "RAPT", "ATOMSFX", "FLAGFLY", "MOVEFLSH"
            };
            translucent = false;
            for (size_t k = 0; k < sizeof ghosted / sizeof ghosted[0]; k++)
                if (!strcmp(a.name, ghosted[k])) translucent = true;
            trans = !strcmp(a.name,"GUNFIRE") || !strcmp(a.name,"SMOKEY");
        }
        dos2d_draw_shape(art,a.start+a.stage,px,py,true,ox,oy,scale,-1,
                         translucent,false,false,trans);
        if (g_dos2dAnimRecs.size() < 256) {
            Dos2DAnimRec r;
            memset(&r, 0, sizeof r);
            snprintf(r.name, sizeof r.name, "%s", a.name);
            r.frame = a.start+a.stage; r.ghost = translucent; r.trans = trans;
            r.x0 = ox + (px - shape->w/2)*scale; r.y0 = oy + (py - shape->h/2)*scale;
            r.x1 = r.x0 + shape->w*scale;      r.y1 = r.y0 + shape->h*scale;
            g_dos2dAnimRecs.push_back(r);
        }
        drawn++;
    }
    return drawn;
}

/* CellClass::Draw_It stamps TransIconset frame 0 or 2 into every occupied
 * foundation cell. The proximity verdict belongs to the cursor origin, while
 * clearance belongs to each cell. Draw these before units and buildings, as
 * the original tactical renderer does.
 *
 * BOTH GAMES, and Tiberian Dawn's is the same routine (cell.cpp, IsCursorHere:
 * frame 0 when Map.ProximityCheck && Is_Generally_Clear(), else 2). This was Red
 * Alert's only, and Classic is the one look that never reaches sb_draw_placement
 * (draw_frame hands the whole picture to dos2d_scene), so a Tiberian Dawn building
 * held over the map in Classic showed no footprint at all. No guard on the shape:
 * a pack without TRANS says so through dos2d_draw_shape's missing line rather than
 * drawing nothing in silence. */
void dos2d_place_cursor(int viewX, int viewY,
                               float ox, float oy, int scale, int viewW, int viewH)
{
    if (!g_sbPlacing || g_sbPlaceIdx < 0
        || g_sbPlaceIdx >= (int)g_sbState.entry.size()
        || g_sbHoverX < 0 || g_sbHoverY < 0) return;
    const int oi = sb_grid_index(g_sbHoverX, g_sbHoverY);
    const bool prox = oi >= 0 && g_sbPlaceProx[oi];
    const SbEntry& entry = g_sbState.entry[g_sbPlaceIdx];
    const int origin = g_sbHoverY * SB_STRIDE + g_sbHoverX;
    glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.5f);
    for (size_t k = 0; k < entry.occupy.size(); k++) {
        const int c = origin + entry.occupy[k];
        const int cx = c % SB_STRIDE, cy = c / SB_STRIDE;
        const int px = cx * 24 - viewX, py = cy * 24 - viewY;
        if (px < -24 || px >= viewW || py < -24 || py >= viewH
            || shroud_cell_hidden(cx, cy)) continue;
        const int ci = sb_grid_index(cx, cy);
        const bool clear = prox && ci >= 0 && g_sbPlaceClear[ci]
                           && sb_on_play_map(cx, cy);
        dos2d_draw_shape("TRANS", clear ? 0 : 2, px, py, false,
                         ox, oy, scale);
    }
}

/* The Gap Generator's range ring in Classic (gap_ring_of in cnc_eyes.cpp says what it
   shows and why): a circle one 1995 pixel wide in the palette's WHITE, the colour of the
   selection corners, laid on the same pixel grid as the sprites. Drawn after the shroud,
   as the 3D modes draw it, and inside the tactical view's scissor. */
void dos2d_gap_rings(int viewX, int viewY, float ox, float oy, int scale)
{
    g_gapRingRecs.clear();
    if (!g_dos2dRa || g_selected.empty()) return;
    const unsigned char* pal = dos2d_palette();
    bool begun = false;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        float cx, cz, r;
        if (!gap_ring_of(o, &cx, &cz, &r)) continue;
        const int pcx = (int)floorf(cx * 24.0f) - viewX, pcy = (int)floorf(cz * 24.0f) - viewY;
        const int rp = (int)floorf(r * 24.0f + 0.5f);
        if (!begun) {
            begun = true;
            glDisable(GL_TEXTURE_2D);
            glColor3ub(pal[15 * 3], pal[15 * 3 + 1], pal[15 * 3 + 2]);
            glBegin(GL_QUADS);
        }
        /* the midpoint circle, one octant mirrored eight ways */
        int x = rp, y = 0, err = 1 - rp;
        while (x >= y) {
            const int pts[8][2] = { { x, y }, { y, x }, { -y, x }, { -x, y },
                                    { -x, -y }, { -y, -x }, { y, -x }, { x, -y } };
            for (int k = 0; k < 8; k++) {
                const float x0 = ox + (float)((pcx + pts[k][0]) * scale);
                const float y0 = oy + (float)((pcy + pts[k][1]) * scale);
                glVertex2f(x0, y0);                  glVertex2f(x0 + scale, y0);
                glVertex2f(x0 + scale, y0 + scale);  glVertex2f(x0, y0 + scale);
            }
            y++;
            if (err < 0) err += 2 * y + 1;
            else { x--; err += 2 * (y - x) + 1; }
        }
        float col[16], row[16];
        for (int k = 0; k < 16; k++) {
            const float a = 2.0f * (float)M_PI * (float)k / 16.0f;
            col[k] = ox + ((float)pcx + (float)rp * cosf(a) + 0.5f) * (float)scale;
            row[k] = oy + ((float)pcy + (float)rp * sinf(a) + 0.5f) * (float)scale;
        }
        gap_ring_record(o, true, cx, cz, r, col, row);
    }
    if (!begun) return;
    glEnd();
    glColor4f(1, 1, 1, 1);
}

/* The weapon range outlines in Classic (range_ring_of in cnc_eyes.cpp says which objects
   have one and what they show, and why it is a circle): the same travelling dashes as the
   3D modes, at the same angle off the same clock, as a circle one 1995 pixel wide in the
   palette's WHITE, laid on the same pixel grid as the sprites. A dash and its gap together
   are about 18 of those pixels and the dash a little over half of it, so the ring keeps
   the weight of a lighter guide than the solid Gap Generator ring and the selection
   corners. Drawn after the shroud and inside the tactical view's scissor, as that ring is. */
void dos2d_range_rings(int viewX, int viewY, float ox, float oy, int scale)
{
    g_rangeRingRecs.clear();
    if (g_selected.empty() || !BrainWeaponRange) return;
    const unsigned char* pal = dos2d_palette();
    bool begun = false;
    for (size_t i = 0; i < g_objects.size() && g_rangeRingRecs.size() < (size_t)RANGE_RING_MAX; i++) {
        const SimObject& o = g_objects[i];
        float cx, cz, r;
        int range, muzzle;
        if (!range_ring_of(o, &cx, &cz, &r, &range, &muzzle)) continue;
        const int pcx = (int)floorf(cx * 24.0f) - viewX, pcy = (int)floorf(cz * 24.0f) - viewY;
        /* the reach in 1995 pixels: 24 to the cell, as the engine's 256 leptons are */
        const int rp = ((range + muzzle) * 24 + 128) / 256;
        if (rp <= 0) continue;
        if (!begun) {
            begun = true;
            glDisable(GL_TEXTURE_2D);
            glColor3ub(pal[15 * 3], pal[15 * 3 + 1], pal[15 * 3 + 2]);
            glBegin(GL_QUADS);
        }
        RangeRingRec q = range_ring_rec(o, true, range, muzzle, cx, cz, r);
        /* the midpoint circle, each of its pixels lit when its angle falls on a dash */
        int x = rp, y = 0, err = 1 - rp;
        while (x >= y) {
            const int px[8] = { x, y, -y, -x, -x, -y, y, x };
            const int py[8] = { y, x, x, y, -y, -x, -x, -y };
            for (int s = 0; s < 8; s++) {
                if (!range_ring_on(atan2((double)py[s], (double)px[s]), q.phase, q.dashes))
                    continue;
                const float x0 = ox + (float)((pcx + px[s]) * scale);
                const float y0 = oy + (float)((pcy + py[s]) * scale);
                glVertex2f(x0, y0);                  glVertex2f(x0 + scale, y0);
                glVertex2f(x0 + scale, y0 + scale);  glVertex2f(x0, y0 + scale);
                range_ring_measure(&q, (float)px[s] / 24.0f, (float)py[s] / 24.0f);
            }
            y++;
            if (err < 0) err += 2 * y + 1;
            else { x--; err += 2 * (y - x) + 1; }
        }
        for (int k = 0; k < 16; k++) {
            const int j = k * q.dashes / 16;
            for (int g = 0; g < 2; g++) {
                const double a = range_ring_dash_mid(q.phase, q.dashes, j, g != 0);
                const float dx = (float)rp * (float)cos(a), dz = (float)rp * (float)sin(a);
                const float sc = ox + ((float)pcx + dx + 0.5f) * (float)scale;
                const float sr = oy + ((float)pcy + dz + 0.5f) * (float)scale;
                if (g) { q.gcol[k] = sc; q.grow[k] = sr; }
                else {
                    q.col[k] = sc; q.row[k] = sr;
                    q.wx[k] = cx + r * (float)cos(a); q.wz[k] = cz + r * (float)sin(a);
                }
            }
        }
        g_rangeRingRecs.push_back(q);
    }
    if (!begun) return;
    glEnd();
    glColor4f(1, 1, 1, 1);
}

void dos2d_scene(int fbw, int fbh)
{
    hb_hover_find(fbw, fbh);
    g_fbW = fbw; g_fbH = fbh;
    g_laserDrawn = 0;      /* the beams this picture draws, counted by dos2d_draw_lasers */
    sb_layout(fbw, fbh);
    const int scale = classic_scale();
    const int viewW = classic_view_w();
    const int viewH = classic_view_h();
    /* The map window (winX, winY, the scissor) stays where the bar puts it; the map
       drawn inside it moves by whole screen pixels between two 1995 pixels
       (classic_view_origin), so ox and oy sit up to one 1995 pixel up and left of the
       window and one more column and row are drawn to fill its far edges. */
    int viewX = 0, viewY = 0;
    float subX = 0.0f, subY = 0.0f;
    classic_view_origin(viewW, viewH, scale, &viewX, &viewY, &subX, &subY);
    const float winX = g_dbX0 - (float)viewW * scale, winY = g_dbY0;
    const float ox = winX - subX, oy = winY - subY;
    const int cullW = viewW + 1, cullH = viewH + 1;
    const PackTex& atlas = g_pack.tex[g_pack.terrainTexDos >= 0 ? g_pack.terrainTexDos : g_pack.terrainTex];
    glViewport(0,0,fbw,fbh);
    glClearColor(0,0,0,1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    begin_overlay(fbw,fbh);
    glEnable(GL_SCISSOR_TEST);
    glScissor((int)winX, fbh - (int)(winY + viewH*scale), viewW*scale, viewH*scale);
    if (g_dos2dRa && g_raStaticReady) {
        /* MapCell includes a one-cell engine sampling collar. Keep terrain,
           objects and fog inside OriginalMapCell, the playable rectangle used
           by the camera clamp, even at a high-resolution viewport. */
        const int mapX = g_raStaticMap.OriginalMapCellWidth > 0
                       ? g_raStaticMap.OriginalMapCellX : g_raStaticMap.MapCellX;
        const int mapY = g_raStaticMap.OriginalMapCellHeight > 0
                       ? g_raStaticMap.OriginalMapCellY : g_raStaticMap.MapCellY;
        const int mapW = g_raStaticMap.OriginalMapCellWidth > 0
                       ? g_raStaticMap.OriginalMapCellWidth : g_raStaticMap.MapCellWidth;
        const int mapH = g_raStaticMap.OriginalMapCellHeight > 0
                       ? g_raStaticMap.OriginalMapCellHeight : g_raStaticMap.MapCellHeight;
        /* in screen pixels from the window's corner, the map's shift included */
        const int sx = (int)subX, sy = (int)subY;
        const int x0 = std::max(0, (mapX*24-viewX)*scale - sx);
        const int y0 = std::max(0, (mapY*24-viewY)*scale - sy);
        const int x1 = std::min(viewW*scale,
            ((mapX+mapW)*24-viewX)*scale - sx);
        const int y1 = std::min(viewH*scale,
            ((mapY+mapH)*24-viewY)*scale - sy);
        glScissor((int)winX+x0, fbh-(int)winY-y1,
                  std::max(0,x1-x0), std::max(0,y1-y0));
    }
    if (!g_dos2dRa && classic_large()) {
        /* and the same for Dawn3D, whose 1995 view never reached past a mission's edge */
        const int x0 = std::max(0, (g_mapX*24-viewX)*scale - (int)subX);
        const int y0 = std::max(0, (g_mapY*24-viewY)*scale - (int)subY);
        const int x1 = std::min(viewW*scale, ((g_mapX+g_mapW)*24-viewX)*scale - (int)subX);
        const int y1 = std::min(viewH*scale, ((g_mapY+g_mapH)*24-viewY)*scale - (int)subY);
        glScissor((int)winX+x0, fbh-(int)winY-y1, std::max(0,x1-x0), std::max(0,y1-y0));
    }
    glEnable(GL_TEXTURE_2D);
    if (g_dos2dRa) {
        ra2d_draw_terrain(viewX, viewY, ox, oy, scale, cullW, cullH);
    } else {
        glBindTexture(GL_TEXTURE_2D, g_pack.terrainClassicGL ? g_pack.terrainClassicGL : atlas.gl);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glColor4f(1,1,1,1);
        glBegin(GL_QUADS);
        for (size_t i = 0; i < g_pack.cell.size(); i++) {
            const PackCell& c = g_pack.cell[i];
            const int px = c.x*24-viewX, py = c.y*24-viewY;
            if (px < -24 || px >= cullW || py < -24 || py >= cullH || !cell_shown(c.x,c.y)) continue;
            dos2d_quad(ox+px*scale, oy+py*scale, ox+(px+24)*scale, oy+(py+24)*scale,
                       c.u0*(float)atlas.uw/atlas.w, c.v0*(float)atlas.uh/atlas.h,
                       c.u1*(float)atlas.uw/atlas.w, c.v1*(float)atlas.uh/atlas.h);
        }
        glEnd();
    }

    if (dos2d_load() && BrainGetState && BrainGetView) {
        static std::vector<unsigned char> bytes(sizeof(CNCObjectListStruct) + 8192*sizeof(CNCObjectStruct));
        int view[11]; BrainGetView(view);
        static std::vector<unsigned char> dynbytes(sizeof(CNCDynamicMapStruct) + 8192*sizeof(CNCDynamicMapEntryStruct));
        glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.5f);
        const bool dynok = BrainGetState(GAME_STATE_DYNAMIC_MAP, 0, dynbytes.data(), (unsigned)dynbytes.size());
        static bool dynreported = false;
        if (!dynreported) { fprintf(stderr, "DOS2D|dynamic ok=%d count=%d\n", dynok ? 1 : 0,
                                     dynok ? ((const CNCDynamicMapStruct*)dynbytes.data())->Count : 0);
                            dynreported = true; }
        if (dynok) {
            const CNCDynamicMapStruct* dyn = (const CNCDynamicMapStruct*)dynbytes.data();
            const int count = dyn->Count < 8192 ? dyn->Count : 8192;
            for (int i = 0; i < count; i++) {
                const CNCDynamicMapEntryStruct& d = dyn->Entries[i];
                if (shroud_cell_hidden(d.CellX,d.CellY)) continue;
                const int px = d.PositionX + (view[4]*24)/256 - viewX;
                const int py = d.PositionY + (view[5]*24)/256 - viewY;
                if (px < -192 || px > viewW+192 || py < -192 || py > viewH+192) continue;
                char key[16];
                snprintf(key,sizeof key,"%c/%s",g_dos2dRa ?
                         ra2d_theater_letter() :
                         g_pack.theater[0],d.AssetName);
                dos2d_draw_shape(dos2d_shape(key) ? key : d.AssetName,d.ShapeIndex,
                                 px,py,d.IsOverlay || d.IsFlag,ox,oy,scale,-1,
                                 (d.DrawFlags & 0x1000) != 0 /* SHAPE_GHOST */);
            }
        }
        dos2d_place_cursor(viewX,viewY,ox,oy,scale,cullW,cullH);
        g_dos2dAnimRecs.clear();
        dos2d_draw_anims(true,viewX,viewY,ox,oy,scale,cullW,cullH);
        const bool layers_ok = BrainGetState(GAME_STATE_LAYERS, 0, bytes.data(),
                                             (unsigned)bytes.size());
        if (g_dos2dRa && !g_raLayersReported) {
            const CNCObjectListStruct* probe = (const CNCObjectListStruct*)bytes.data();
            int infantry = 0, vehicles = 0, buildings = 0, terrain = 0;
            if (layers_ok)
                for (int i = 0; i < probe->Count && i < 8192; i++) {
                    const CNCObjectStruct& item = probe->Objects[i];
                    infantry += item.Type == INFANTRY;
                    vehicles += item.Type == UNIT || item.Type == VESSEL || item.Type == AIRCRAFT;
                    buildings += item.Type == BUILDING;
                    terrain += item.Type == TERRAIN;
                }
            fprintf(stderr, "RA2D|sprites|ok=%d|records=%d|infantry=%d|vehicles=%d|buildings=%d|terrain=%d\n",
                    layers_ok ? 1 : 0, layers_ok ? probe->Count : 0,
                    infantry, vehicles, buildings, terrain);
            g_raLayersReported = 1;
        }
        g_dos2dAirRecs.clear();
        g_dos2dGroupRecs.clear();
        g_spyRecs.clear();
        if (layers_ok) {
            const CNCObjectListStruct* list = (const CNCObjectListStruct*)bytes.data();
            std::vector<int> order;
            const int count = list->Count < 8192 ? list->Count : 8192;
            for (int i = 0; i < count; i++) order.push_back(i);
            std::stable_sort(order.begin(), order.end(), [list](int a,int b) {
                return list->Objects[a].SortOrder < list->Objects[b].SortOrder;
            });
            /* The export moves a FADING|PREDATOR sub-object under its unit, which is right
               for an aircraft's shadow. A darkening unit's darkening is drawn over the unit
               (Techno_Draw_Object), so it goes back above it. */
            for (size_t j = 0; j < order.size(); j++) {
                const CNCObjectStruct& d = list->Objects[order[j]];
                if (!d.SubObject || (d.DrawFlags & 0x0300) != 0x0300 || d.Type == AIRCRAFT
                    || d.Cloak == 0) continue;
                for (size_t k = j + 1; k < order.size(); k++) {
                    const CNCObjectStruct& u = list->Objects[order[k]];
                    if (u.SubObject || u.CNCInternalObjectPointer != d.CNCInternalObjectPointer)
                        continue;
                    std::rotate(order.begin() + j, order.begin() + j + 1, order.begin() + k + 1);
                    j--;
                    break;
                }
            }
            g_dos2dCloakRecs.clear();
            glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.5f);
            /* A RED ALERT BUILDING'S BOX IS DRAWN AFTER ITS OVERLAYS. The export hands a
               building's extra layers (the War Factory's door and roof) over as sub-objects
               after it, but BuildingClass::Draw_It draws them BEFORE TechnoClass::Draw_It's
               box, health bar and pips and before a spied factory's cameo. So the box of a
               building waits here until the next object that is not one of its layers. */
            const CNCObjectStruct* selPend = nullptr;
            int selPx = 0, selPy = 0;
            for (size_t j = 0; j < order.size(); j++) {
                const CNCObjectStruct& o = list->Objects[order[j]];
                if (selPend && o.CNCInternalObjectPointer != selPend->CNCInternalObjectPointer) {
                    dos2d_selection(*selPend,selPx,selPy,ox,oy,scale);
                    selPend = nullptr;
                }
                if (o.Type == ANIM) continue; /* original EFX|ANIM records above/below */
                const int wx = o.PositionX + (view[4]*24)/256;
                const int wy = o.PositionY + (view[5]*24)/256;
                const SimObject* dodge = nullptr;
                if (g_sb.GunPlayers && (o.Type == UNIT || o.Type == INFANTRY)) {
                    const ObjKind kind = o.Type == UNIT ? K_UNIT : K_INFANTRY;
                    for (const SimObject& object : g_objects)
                        if (object.kind == kind && object.id == o.ID) { dodge = &object; break; }
                }
                const int lift = dodge && dodge->kind == K_UNIT ? dodge->alt * 24 / 256 : 0;
                const int px = wx-viewX, py = wy-viewY-lift;
                if (px < -192 || px > viewW+192 || py < -192 || py > viewH+192) continue;
                /* A building or terrain sprite can extend into mapped cells even
                   when its anchor is still shrouded. The fog pass below clips its
                   hidden pixels; culling the whole shape at the anchor leaves a
                   visible hole. Mobile objects still need the centre-cell test. */
                if (shroud_cell_hidden(o.CellX,o.CellY) &&
                    (!g_dos2dRa || (o.Type != BUILDING && o.Type != TERRAIN))) continue;
                char key[16];
                snprintf(key,sizeof key,"%c/%s",g_dos2dRa ?
                         ra2d_theater_letter() :
                         g_pack.theater[0],o.AssetName);
                const unsigned int playerMask = dos2d_player_mask();
                const bool flash = o.IsBlushing && (o.FlashingFlags & playerMask);
                /* Tiberian Dawn's HouseClass::Remap_Table gives single-player Nod
                 * (HOUSE_BAD, house 1) structures the red table; BadGuy's stored house
                 * colour is blue-grey for units. The rule is Tiberian Dawn's only: Red
                 * Alert's Remap_Table returns the house's own colour for every object,
                 * and its house 1 is Greece, whose buildings are light blue. */
                const bool rotor = g_dos2dRa && (!strcmp(o.AssetName,"RROTOR") ||
                                                   !strcmp(o.AssetName,"LROTOR"));
                /* SHAPE_FADING | SHAPE_PREDATOR is what the engine asks for an aircraft's
                   shadow, a flying rotor, a cloaking unit's darkening and a shadowy unit
                   itself, and both games draw it as the shadow blend (dos2d_shadow_blend),
                   as CC_Draw_Shape turns every one of them into Map.SpecialGhost. The
                   control toggle below reads the engine's flags, not `shadow`, so a gate
                   still finds those layers by difference on a build where `shadow` misses
                   some of them. SHAPE_PREDATOR alone is the cloaking shimmer. */
                const bool fadepred = (o.DrawFlags & 0x0300) == 0x0300;
                const bool shadow = fadepred;
                const bool shimmer = (o.DrawFlags & 0x0300) == 0x0200;
                /* An Iron Curtain object is drawn through FadingRed in place of its house
                   colour and its blush (DOS2D_REMAP_IRON); its shadow and rotors are not. */
                const bool iron = g_dos2dRa && o.IsIronCurtain && !rotor && !shadow;
                /* Red Alert's remap bands are PALETTE.CPS rows, and its library numbers grey
                   and blue the other way round (ra_library_colour). */
                /* A Funpark mission's Multi4 (HOUSE_MULTI4, 7) is drawn through RemapLtBlue,
                   units and buildings alike (house.cpp Remap_Table), where the export's
                   RemapColor names Multi4's own RemapBlue. */
                const int remap = iron ? DOS2D_REMAP_IRON
                                : flash || rotor || shadow ? -1
                                : g_dos2dRa ? ra_library_colour(o.RemapColor)
                                : (o.Type == BUILDING && o.Owner == 1
                                   ? 2 /* REMAP_RED, Tiberian Dawn's Nod structures */
                                   : g_funparkMode && o.Owner == 7
                                   ? 1 /* REMAP_LTBLUE */
                                   : o.RemapColor);
                if (remap >= 0 && !iron) dos2d_remap_dump("cls", o, remap);
                const char* art = o.IsTheaterSpecific && dos2d_shape(key) ? key : o.AssetName;
                /* A unit the 1995 engine would not draw at all: hidden by its cloak
                   (dos2d_visual), or one the export marks invisible to this player (Red
                   Alert's mines, IsInvisible). */
                const bool techno = o.Type == UNIT || o.Type == INFANTRY || o.Type == AIRCRAFT
                                 || o.Type == BUILDING || o.Type == VESSEL;
                const bool ours = o.Owner >= 0 && o.Owner < 32
                               && ((1u << o.Owner) & playerMask) != 0;
                const int cstage = techno && (o.Cloak == 1 || o.Cloak == 3)
                                 ? dos2d_cloak_stage(o) : -1;
                const int visual = techno ? dos2d_visual(o.Cloak, cstage, ours) : D2V_NORMAL;
                const bool invisible = !(o.VisibleFlags & playerMask);
                const bool omitted = g_dos2dOmit[0] && !strcmp(o.TypeName, g_dos2dOmit);
                if ((o.Type == UNIT || o.Type == VESSEL) && g_dos2dCloakRecs.size() < 256) {
                    const Dos2DShape* s = dos2d_shape(art);
                    Dos2DCloakRec r;
                    memset(&r, 0, sizeof r);
                    snprintf(r.type, sizeof r.type, "%s", o.TypeName);
                    r.id = o.ID; r.sub = o.SubObject; r.owner = o.Owner; r.ours = ours;
                    r.cloak = o.Cloak; r.cstage = cstage; r.visual = visual;
                    r.flags = o.DrawFlags;
                    r.as = omitted ? "omitted" : visual == D2V_HIDDEN ? "hidden"
                         : invisible ? "invisible" : shimmer ? "shimmer"
                         : shadow ? "darken" : "sprite";
                    if (s) {
                        r.x0 = ox + (px - s->w/2)*scale; r.y0 = oy + (py - s->h/2)*scale;
                        r.x1 = r.x0 + s->w*scale;      r.y1 = r.y0 + s->h*scale;
                    }
                    g_dos2dCloakRecs.push_back(r);
                }
                if (omitted || visual == D2V_HIDDEN || invisible) continue;
                if (o.Type == AIRCRAFT && g_dos2dAirRecs.size() < 256) {
                    const Dos2DShape* s = dos2d_shape(art);
                    Dos2DAirRec r;
                    memset(&r, 0, sizeof r);
                    snprintf(r.asset, sizeof r.asset, "%s", o.AssetName);
                    r.id = o.ID; r.sub = o.SubObject; r.flags = o.DrawFlags;
                    r.shadow = shadow; r.drawn = !(g_dos2dShadowsOff && fadepred);
                    if (s) {
                        r.x0 = ox + (px - s->w/2)*scale; r.y0 = oy + (py - s->h/2)*scale;
                        r.x1 = r.x0 + s->w*scale;      r.y1 = r.y0 + s->h*scale;
                    }
                    g_dos2dAirRecs.push_back(r);
                }
                if (g_dos2dShadowsOff && fadepred) continue;
                const bool rolling = dodge && dodge->roll;
                if (rolling) {
                    const float x = ox + px * scale, y = oy + py * scale;
                    const float angle = rollfall_angle(dodge->roll) * (180.0f / (float)M_PI);
                    glPushMatrix();
                    glTranslatef(x, y, 0);
                    glRotatef(dodge->face < 128 ? angle : -angle, 0, 0, 1);
                    glTranslatef(-x, -y, 0);
                }
                if (shimmer)
                    dos2d_shimmer(art,o.ShapeIndex,px,py,ox,oy,scale,cullW,cullH,fbh);
                else
                    dos2d_draw_shape(art,
                                     o.ShapeIndex,px,py,(o.DrawFlags & 0x0020) != 0,ox,oy,scale,remap,
                                     (o.DrawFlags & 0x1000) != 0,flash && !iron,shadow);
                if (rolling) glPopMatrix();
                /* Draw_It draws the lines before the selection box */
                if (!o.SubObject) dos2d_draw_lasers(o,viewX,viewY,ox,oy,scale);
                if (!o.SubObject) {
                    if (g_dos2dRa && o.Type == BUILDING) { selPend = &o; selPx = px; selPy = py; }
                    else dos2d_selection(o,px,py,ox,oy,scale);
                }
            }
            if (selPend) dos2d_selection(*selPend,selPx,selPy,ox,oy,scale);
        }
        dos2d_draw_anims(false,viewX,viewY,ox,oy,scale,cullW,cullH);
        glDisable(GL_ALPHA_TEST);
    }
    /* Deep DOS shroud is opaque black; draw the partial SHADOW.SHP rims after it. */
    glDisable(GL_TEXTURE_2D);
    glColor3f(0,0,0);
    glBegin(GL_QUADS);
    const bool ra_fog_cells = g_dos2dRa && g_raStaticReady;
    const size_t fog_cells = ra_fog_cells ?
        (size_t)g_raStaticMap.MapCellWidth * g_raStaticMap.MapCellHeight : g_pack.cell.size();
    for (size_t i = 0; i < fog_cells; i++) {
        const int cx = ra_fog_cells ? g_raStaticMap.MapCellX + (int)(i % g_raStaticMap.MapCellWidth)
                                 : g_pack.cell[i].x;
        const int cy = ra_fog_cells ? g_raStaticMap.MapCellY + (int)(i / g_raStaticMap.MapCellWidth)
                                 : g_pack.cell[i].y;
        const int px = cx*24-viewX, py = cy*24-viewY;
        if (px < -24 || px >= cullW || py < -24 || py >= cullH || !shroud_cell_hidden(cx,cy)) continue;
        const float x0=ox+px*scale,y0=oy+py*scale,x1=x0+24*scale,y1=y0+24*scale;
        glVertex2f(x0,y0); glVertex2f(x1,y0); glVertex2f(x1,y1); glVertex2f(x0,y1);
    }
    glEnd();
    /* Redraw_Shadow in the DOS source overlays SHADOW.SHP at the engine's own
     * Cell_Shadow index on visible-but-unmapped edge cells. */
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER,0.0f);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(1,1,1,1);
    for (size_t i=0;i<fog_cells;i++) {
        const int cx = ra_fog_cells ? g_raStaticMap.MapCellX + (int)(i % g_raStaticMap.MapCellWidth)
                                 : g_pack.cell[i].x;
        const int cy = ra_fog_cells ? g_raStaticMap.MapCellY + (int)(i / g_raStaticMap.MapCellWidth)
                                 : g_pack.cell[i].y;
        const int shadow=shroud_shadow_at(cx,cy);
        /* Red Alert's Cell_Shadow table uses frames 0..46. The old 12-frame
           limit dropped most edge combinations and left square gaps. */
        if (shadow<0 || shadow>=48) continue;
        const int px=cx*24-viewX, py=cy*24-viewY;
        if (px<-24 || px>=cullW || py<-24 || py>=cullH) continue;
        dos2d_draw_shape("SHADOW",shadow,px,py,false,ox,oy,scale);
    }
    /* Only transient firing patches use this fade; the original SHADOW.SHP
       rims, all permanently explored cells and the Classic artwork stay intact. */
    if(!g_shroudFireFading.empty()) {
        glDisable(GL_TEXTURE_2D);glDisable(GL_ALPHA_TEST);
        for(size_t fi=0;fi+1<g_shroudFireFading.size();fi+=2) {
            const int cx=g_shroudFireFading[fi],cy=g_shroudFireFading[fi+1];
            const float alpha=shroud_fire_alpha(cx,cy);if(alpha<=0.0f)continue;
            const int px=cx*24-viewX,py=cy*24-viewY;
            if(px<-24||px>=cullW||py<-24||py>=cullH)continue;
            const float x0=ox+px*scale,y0=oy+py*scale,x1=x0+24*scale,y1=y0+24*scale;
            glColor4f(0,0,0,alpha);glBegin(GL_QUADS);
            glVertex2f(x0,y0);glVertex2f(x1,y0);glVertex2f(x1,y1);glVertex2f(x0,y1);glEnd();
        }
        glEnable(GL_TEXTURE_2D);
    }
    glDisable(GL_BLEND); glDisable(GL_ALPHA_TEST);
    glColor4f(1,1,1,1);
    dos2d_range_rings(viewX, viewY, ox, oy, scale);
    dos2d_gap_rings(viewX, viewY, ox, oy, scale);
    if (g_bandOn) {
        /* The rubber band, as DisplayClass::Draw_It lays it over the tactical page in
           both games: Draw_Rect in WHITE, one 1995 pixel wide, on the same pixel grid as
           the sprites it is drawn round. The pointer corner is held inside the tactical
           view (Mouse_Left_Held bounds it); the press corner follows the ground it was
           pressed on (band_track), so once the map has scrolled under a held band that
           corner can lie off the page. A side whose line lies off the page is then not
           drawn, so the box reads as running on past the edge rather than closing on it. */
        band_track(fbw, fbh);
        const int ux0 = (int)floorf((std::min(g_bandC0,g_bandC1)-ox)/scale);
        const int ux1 = (int)floorf((std::max(g_bandC0,g_bandC1)-ox)/scale);
        const int uy0 = (int)floorf((std::min(g_bandR0,g_bandR1)-oy)/scale);
        const int uy1 = (int)floorf((std::max(g_bandR0,g_bandR1)-oy)/scale);
        const int bx0 = std::max(0, std::min(viewW-1, ux0));
        const int bx1 = std::max(0, std::min(viewW-1, ux1));
        const int by0 = std::max(0, std::min(viewH-1, uy0));
        const int by1 = std::max(0, std::min(viewH-1, uy1));
        const float x0 = ox + bx0*scale, y0 = oy + by0*scale;
        const float w = (float)(bx1-bx0+1)*scale, h = (float)(by1-by0+1)*scale;
        glDisable(GL_TEXTURE_2D);
        if (uy0 == by0) dos2d_solid(x0, y0, w, (float)scale, 15);          /* WHITE */
        if (uy1 == by1) dos2d_solid(x0, y0+h-scale, w, (float)scale, 15);
        if (ux0 == bx0) dos2d_solid(x0, y0, (float)scale, h, 15);
        if (ux1 == bx1) dos2d_solid(x0+w-scale, y0, (float)scale, h, 15);
        glColor4f(1,1,1,1);
    }
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_TEXTURE_2D);
    end_overlay();
    if (sb_enabled()) {
        begin_overlay(fbw,fbh);
        sb_draw_panel(fbw,fbh);
        sb_draw_queue_digits(fbw,fbh);
        sb_draw_tooltip(fbw,fbh);
        end_overlay();
    }
    if (g_dos2dRa && g_gameOver.valid) {
        /* Red Alert's Win95 Do_Win/Do_Lose prints over the tactical scene;
           the N64 black verdict plate is not part of this mode. */
        const char* message = g_gameOver.win ? "MISSION ACCOMPLISHED" : "MISSION FAILED";
        const float ink_scale = 1.5f * g_ra95WorldScale;
        const float x = g_dbX0 * 0.5f - sb_text_w(message, ink_scale) * 0.5f;
        const float y = 90.0f * g_ra95WorldScale;
        begin_overlay(fbw,fbh);
        /* The map pass leaves blending disabled. FONT.SHP has transparent cells;
           drawing it without alpha rejection paints an opaque box per glyph. */
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.5f);
        sb_text(x + 2.0f,y + 2.0f,message,ink_scale,0.0f,0.0f,0.0f);
        sb_text(x,y,message,ink_scale,1.0f,0.1f,0.1f);
        glDisable(GL_ALPHA_TEST);
        end_overlay();
    }
    if (!g_optOpen && !g_gameOver.valid) pad_draw_frame(fbw,fbh);
    if (!g_optOpen && !g_gameOver.valid) draw_cursor_top(fbw,fbh,false,0.0f,true);
    gmw_frame(fbw,fbh);
    fxp_draw_stats(fbw,fbh);
    fxp_draw(fbw,fbh);
}

void dos2d_free(void)
{
    g_dosShapeIndex.clear();
    dos2d_flush_textures();
    g_dos2dShapes.clear();
    g_dos2dTdPal = 0;
    if (g_dos2dShimmerTex) { glDeleteTextures(1, &g_dos2dShimmerTex); g_dos2dShimmerTex = 0; }
    for (size_t i = 0; i < g_raTiles.size(); i++)
        if (g_raTiles[i].texture) glDeleteTextures(1, &g_raTiles[i].texture);
    g_raTiles.clear();
    g_raTileIndex.clear();
    g_raTerrainLoad = 0;
    g_raStaticReady = 0;
    g_raStaticScene.clear();
    g_raLayersReported = 0;
    g_dos2dLoad = 0;
    g_dos2dMissing = 0;
}

/* ---------- ra3d_props_mod.h ---------- */

bool g_ra3dPropsOn = true;
int g_ra3dPropCellsDrawn = 0, g_ra3dMinesHidden = 0, g_ra3dMineCardsHidden = 0;

/* ON EVERY PARSE, after the engine's map is read: the mines the player cannot see, off the
   layer export the sprite pass reads (its VisibleFlags, which the engine clears for every
   house not allied to the mine's owner). */
void ra3d_props_tick(void)
{
    g_ra3dHiddenMines.clear();
    if (!g_raModule || !BrainGetState) return;
    static std::vector<unsigned char> bytes(sizeof(CNCObjectListStruct) + 8192 * sizeof(CNCObjectStruct));
    if (!BrainGetState(GAME_STATE_LAYERS, 0, bytes.data(), (unsigned)bytes.size())) return;
    const CNCObjectListStruct* list = (const CNCObjectListStruct*)bytes.data();
    const int count = list->Count < 8192 ? list->Count : 8192;
    const unsigned int player = dos2d_player_mask();
    for (int i = 0; i < count; i++) {
        const CNCObjectStruct& r = list->Objects[i];
        if (r.Type != BUILDING || r.SubObject || !ra3d_mine_type(r.AssetName)) continue;
        if (!(r.VisibleFlags & player)) g_ra3dHiddenMines.insert(r.ID);
    }
    g_ra3dMinesHidden = (int)g_ra3dHiddenMines.size();
}

/* A cell decoration's stand-in: a terrain object of its type on its cell, at its middle. */
SimObject ra3d_prop_object(const Ra3dPropCell& c)
{
    SimObject o = SimObject();
    o.kind = K_TERRAIN;
    snprintf(o.type, sizeof o.type, "%s", c.type);
    snprintf(o.house, sizeof o.house, "%s", "Neutral");
    o.cx = o.tcx = c.x; o.cy = o.tcy = c.y;
    o.wx = o.ex = (float)c.x + 0.5f; o.wz = o.ez = (float)c.y + 0.5f;
    o.fw = o.fh = 1;
    o.face = o.tface = -1;
    o.id = -1;
    o.str = o.maxstr = 1;
    o.act = o.pips = o.maxpips = o.doing = o.dostage = o.remap = o.makecnt = -1;
    o.doorstage = o.status = o.flashme = o.group = o.nav = o.tar = -1;
    o.wobmode = -1;
    return o;
}

/* The cell decorations in one pass (the colour passes, the casters, the normals). */
void ra3d_props_draw_cells(int pass)
{
    if (!g_raModule || g_ra3dPropCells.empty()) return;
    for (size_t i = 0; i < g_ra3dPropCells.size(); i++) {
        const Ra3dPropCell& c = g_ra3dPropCells[i];
        if (!cell_shown(c.x, c.y) || shroud_cell_hidden(c.x, c.y)) continue;
        const SimObject o = ra3d_prop_object(c);
        if (!ra3d_prop_claims(o)) continue;
        if (ebld_draw_object(-1, o, pass) && pass == MODE_OPAQUE && !ebld_aux_pass())
            g_ra3dPropCellsDrawn++;
    }
}

int g_ra3dWaveSources = 0;

/* The press of one water crate at engine frame `frame`, or 0 when it is not pressing (not
   drawn by its model, under the shroud, or no clip). */
float ra3d_wwcrate_press(const Ra3dPropCell& c, int frame)
{
    if (strcmp(c.type, "WWCRATE") || shroud_cell_hidden(c.x, c.y)) return 0.0f;
    const SimObject o = ra3d_prop_object(c);
    if (!ra3d_prop_claims(o)) return 0.0f;
    const EbldModel& B = g_ebld[(size_t)ra3d_prop_model(o.type)];
    if (B.clipIntact < 0) return 0.0f;
    const EbldClip& C = B.clip[(size_t)B.clipIntact];
    if (C.frames <= 0 || !(C.fps > 0.0f)) return 0.0f;
    const double T = ebld_idle_t((float)frame, ra3d_prop_phase(o, C));
    const double period = (double)C.frames / (double)C.fps;
    return g_fx.water_wake * WWCRATE_WAVE_PRESS * (float)cos(2.0 * M_PI * T / period);
}

/* The water crates pressing the wave field at engine frame `frame` (water_wave_sim asks once
   a step): each its cell's middle and radius in field uv, and its press. */
int ra3d_props_wave_sources(int frame, float out[][4], int max)
{
    int n = 0;
    if (g_raModule && g_gridW > 0 && g_gridH > 0) {
        for (size_t i = 0; i < g_ra3dPropCells.size() && n < max; i++) {
            const Ra3dPropCell& c = g_ra3dPropCells[i];
            if (strcmp(c.type, "WWCRATE")) continue;
            const float p = ra3d_wwcrate_press(c, frame);
            if (p == 0.0f) continue;
            out[n][0] = ((float)c.x + 0.5f) / (float)g_gridW;
            out[n][1] = ((float)c.y + 0.5f) / (float)g_gridH;
            out[n][2] = p;
            out[n][3] = WWCRATE_WAVE_RADIUS / (float)g_gridW;
            n++;
        }
    }
    g_ra3dWaveSources = n;
    return n;
}

/* `raprops`: one line per prop the engine has (its objects and the map's cells) and
   whether its model draws it, for a gate. */
void ra3d_props_dump(void)
{
    int n = 0;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        const bool prop = (o.kind == K_TERRAIN && ra3d_prop_terrain_type(o.type))
                       || (o.kind == K_BUILDING && (ra3d_mine_type(o.type)
                           || !strcmp(o.type, "BARL") || !strcmp(o.type, "BRL3")));
        if (!prop) continue;
        const int m = ebld_model_of(o.type);
        printf("RA3DPROP|obj|%s|id=%d|cell=%d,%d|at=%.3f,%.3f|house=%s|str=%d|model=%d|"
               "nset=%d|ready=%d|hidden=%d|spec=%d\n",
               o.type, o.id, o.cx, o.cy, o.wx, o.wz, o.house, o.str, m,
               m >= 0 ? g_ebld[(size_t)m].nset : 0, ebld_ra_ready(o) ? 1 : 0,
               ra3d_mine_hidden(o) ? 1 : 0, m >= 0 && g_ebld[(size_t)m].hasSpec ? 1 : 0);
        n++;
    }
    for (size_t i = 0; i < g_ra3dPropCells.size(); i++) {
        const Ra3dPropCell& c = g_ra3dPropCells[i];
        const SimObject o = ra3d_prop_object(c);
        const int m = ebld_model_of(c.type);
        int clip = -1, frame = -1;
        if (m >= 0 && g_ebld[(size_t)m].clipIntact >= 0) {
            const EbldClip& C = g_ebld[(size_t)m].clip[(size_t)g_ebld[(size_t)m].clipIntact];
            clip = C.frames;
            frame = ebld_clip_frame(C, -1.0f, ebld_idle_t(engine_time(), ra3d_prop_phase(o, C)));
        }
        int parts = -1;
        if (m >= 0 && g_ebld[(size_t)m].clipIntact >= 0)
            parts = g_ebld[(size_t)m].clip[(size_t)g_ebld[(size_t)m].clipIntact].nparts;
        /* (the water crate: its press on the sea's wave field now, and the field's tallest
           ripple 0.35 to 1.2 cells out, where its rings are; -1 with no field) */
        const bool ww = !strcmp(c.type, "WWCRATE");
        printf("RA3DPROP|cell|%s|cell=%d,%d|model=%d|claims=%d|clipframes=%d|frame=%d|parts=%d|"
               "press=%.5f|ring=%.5f\n",
               c.type, c.x, c.y, m, ra3d_prop_claims(o) ? 1 : 0, clip, frame, parts,
               ww ? ra3d_wwcrate_press(c, g_engineFrame) : 0.0f,
               ww ? water_wave_ring((float)c.x + 0.5f, (float)c.y + 0.5f, 0.35f, 1.2f) : 0.0f);
        n++;
    }
    int fence = 0, fenceModel = 0;
    ebld_wall_models();
    for (size_t i = 0; i < g_walls.size(); i++) {
        const WallCell& w = g_walls[i];
        if (w.kind != 5) continue;
        fence++;
        /* (a fence cell going up: its rise, and whether the fence's placement draws it) */
        const float t = wall_rise_secs(w.x, w.y);
        if (t >= 0.0f)
            printf("RA3DPROP|rise|FENC|cell=%d,%d|owner=%s|icon=%d|t=%.3f|placement=%d\n",
                   w.x, w.y, w.owner, (int)w.icon, t, eplc_model_of("FENC") >= 0 ? 1 : 0);
    }
    fenceModel = g_ebldWallModel[5];
    printf("RA3DPROP|end|props=%d|cells=%d|mineshidden=%d|minecards=%d|celldrawn=%d|fence=%d|"
           "fencemodel=%d|wavesources=%d|wavebobs=%d|wavesteps=%d|frame=%d\n", n,
           (int)g_ra3dPropCells.size(), g_ra3dMinesHidden, g_ra3dMineCardsHidden,
           g_ra3dPropCellsDrawn, fence, fenceModel, g_ra3dWaveSources, g_waveBobs, g_waveStepped,
           g_engineFrame);
    fflush(stdout);
}

/* ---------- ra3d_sprites_mod.h ---------- */

bool g_ra3dSprites = false;
int  g_ra3dCards = 0, g_ra3dDecals = 0, g_ra3dMissing = 0;
int  g_ra3dModelRoots = 0, g_ra3dModelSubs = 0, g_ra3dFallbackBuildings = 0;
bool g_ra3dVehicleMaskCapture = false, g_ra3dVehicleMaskNext = false;
bool g_ra3dTreeMaskNext = false;
int  g_ra3dPlacedModels = 0, g_ra3dPlacedCards = 0;
int  g_ra3dZapCards = 0;
int  g_ra3dOreDecals = 0, g_ra3dMineCards = 0;
bool g_ra3dZapOff = false;
int  g_ra3dAnimCards = 0;
int  g_ra3dBulletsLifted = 0;
bool g_ra3dCentreAll = false;
int g_ra3dTreeModels = 0;
int g_ra3dVehicleModels = 0, g_ra3dVehicleCards = 0;
Ra3dCardRec* g_ra3dCardOut = NULL;
float g_ra3dBodyR[3] = { 1, 0, 0 }, g_ra3dBodyU[3] = { 0, 1, 0 };
bool g_ra3dVisArm = false, g_ra3dVisNow = false;
int  g_ra3dVisNext = -2;
void (APIENTRY *ra3d_q_gen)(GLsizei, GLuint*) = NULL;
void (APIENTRY *ra3d_q_del)(GLsizei, const GLuint*) = NULL;
void (APIENTRY *ra3d_q_begin)(GLenum, GLuint) = NULL;
void (APIENTRY *ra3d_q_end)(GLenum) = NULL;
void (APIENTRY *ra3d_q_get)(GLuint, GLenum, GLuint*) = NULL;

bool ra3d_vis_ready(void)
{
    static int ok = -1;
    if (ok < 0) {
        ra3d_q_gen = (decltype(ra3d_q_gen))SDL_GL_GetProcAddress("glGenQueries");
        ra3d_q_del = (decltype(ra3d_q_del))SDL_GL_GetProcAddress("glDeleteQueries");
        ra3d_q_begin = (decltype(ra3d_q_begin))SDL_GL_GetProcAddress("glBeginQuery");
        ra3d_q_end = (decltype(ra3d_q_end))SDL_GL_GetProcAddress("glEndQuery");
        ra3d_q_get = (decltype(ra3d_q_get))SDL_GL_GetProcAddress("glGetQueryObjectuiv");
        ok = ra3d_q_gen && ra3d_q_del && ra3d_q_begin && ra3d_q_end && ra3d_q_get ? 1 : 0;
        if (!ok) printf("RA3DPROBE|vis|unavailable|no occlusion queries\n");
    }
    return ok == 1;
}

void ra3d_bolt_place(const Ra3dBolt& b, float px, float pz, float* x, float* z, float* lift)
{
    const float dx = b.tx - b.sx, dz = b.tz - b.sz;
    const float len2 = dx * dx + dz * dz;
    float t = len2 > 1e-6f ? ((px - b.sx) * dx + (pz - b.sz) * dz) / len2 : 0.0f;
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    const float nx = (px - b.sx) - t * dx, nz = (pz - b.sz) - t * dz;   /* the wander */
    *x = b.cx + t * (b.tx - b.cx) + nx;
    *z = b.cz + t * (b.tz - b.cz) + nz;
    const float y = b.cy + t * (terrain_y(b.tx, b.tz) - b.cy);
    /* never into a rise of the ground between the two: a straight line from the crown to
       a target up a slope passes under the slope, and the ground hid the middle of it */
    *lift = fmaxf(y - terrain_y(*x, *z), RA3D_BOLT_CLEAR);
}

void ra3d_frame_begin(void)
{
    g_ra3dSprites = g_raModule && !g_fx.dos_classic;
    /* whether OpenCNC3D's effects draw this frame, which decides the anim cards below, read
       now rather than from the last tick: an Enhanced effects switch thrown between two
       ticks left a frame with neither the cards nor the effects */
    if (g_ra3dSprites) efx_enh_follow();
    /* The theater letter that picks a theater's art (S/, T/, I/) reads the brain's static
       map, which only Classic's terrain pass fetched: a mission that never drew a Classic
       frame looked up its interior crates as temperate ones. */
    if (g_ra3dSprites) ra2d_fetch_map();
}

/* ONLY A CONVERTED MISSION LEAVES CLASSIC. A Red Alert mission's 3D scene is its own pack
   (ra3d/3d/<SCEN>.pack, theater RASNOW and its kin); a mission not converted yet is handed
   the shared placeholder, which is Tiberian Dawn's ground and not this mission's. Asked
   for N64 or Enhanced there, the mode itself goes back to Classic -- not just the picture,
   because the click mapping, the camera and the HUD all follow the mode. Called at the top
   of every frame, before anything reads it. */
void ra3d_enforce_scene(void)
{
    static int said = 0;
    if (!g_raModule || g_fx.dos_classic) return;
    if (g_pack.theater[0] == 'R' && g_pack.theater[1] == 'A') return;
    g_fx.dos_classic = 1;
    g_fx.enabled = 0;
    if (!said) {
        fprintf(stderr, "RA3D|visuals|%s has no 3D scene yet; it stays in Classic\n", g_bootScen);
        said = 1;
    }
}

bool ra3d_ore_off(void)
{
    static int off = -1;
    if (off < 0) { const char* e = getenv("OPENCNC3D_RA3DORE"); off = (e && !strcmp(e, "off")) ? 1 : 0; }
    return off != 0;
}

/* The shape and its frame rectangle, uploaded for this remap/ghost/flash/shadow. */
Dos2DShape* ra3d_shape(const char* name, int frame, int remap, bool ghost, bool flash,
                              bool shadow, float uv[4])
{
    Dos2DShape* s = dos2d_shape(name);
    if (!s) {
        static std::set<std::string> missing;
        g_ra3dMissing++;
        if (missing.insert(name).second) fprintf(stderr, "RA3D|sprite|missing original SHP %s\n", name);
        return NULL;
    }
    if (!dos2d_upload(s, remap, ghost, flash, shadow, false)) return NULL;
    const int fr = frame < s->frames && frame >= 0 ? frame : 0;
    const int sx = (fr % s->cols) * s->w, sy = (fr / s->cols) * s->h;
    glBindTexture(GL_TEXTURE_2D, s->tex[dos2d_tex_slot(remap, ghost, flash, shadow, false)]);
    uv[0] = (float)sx / s->tw; uv[1] = (float)sy / s->th;
    uv[2] = (float)(sx + s->w) / s->tw; uv[3] = (float)(sy + s->h) / s->th;
    return s;
}

void ra3d_blend(bool on)
{
    if (on) {
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glAlphaFunc(GL_GREATER, 0.0f);
    } else {
        glDisable(GL_BLEND); glAlphaFunc(GL_GREATER, 0.5f);
    }
}

/* An upright card: its centre at (cx, gy, cz) in the world, in cells. */
void ra3d_card_at(const char* name, int frame, float cx, float gy, float cz,
                         int remap, bool ghost, bool flash,
                         bool shadow)
{
    float uv[4];
    Dos2DShape* s = ra3d_shape(name, frame, remap, ghost, flash, shadow, uv);
    if (!s) { g_ra3dVisNext = -2; return; }
    const float hw = s->w / 48.0f, hh = s->h / 48.0f;     /* 24 texels a cell, halved */
    const float R[3] = { g_bbRight[0] * hw, g_bbRight[1] * hw, g_bbRight[2] * hw };
    const float U[3] = { g_bbUp[0] * hh, g_bbUp[1] * hh, g_bbUp[2] * hh };
    if (g_ra3dVehicleMaskCapture) {
        Ra3dVehicleMaskCard card;
        card.tex = s->tex[dos2d_tex_slot(remap, ghost, flash, shadow, false)];
        card.vehicle = g_ra3dVehicleMaskNext && !shadow;
        card.tree = g_ra3dTreeMaskNext && !shadow;
        for (int k = 0; k < 4; k++) card.uv[k] = uv[k];
        const float sR[4] = { -1, 1, 1, -1 }, sU[4] = { 1, 1, -1, -1 };
        for (int k = 0; k < 4; k++) {
            card.v[k][0] = cx + sR[k] * R[0] + sU[k] * U[0];
            card.v[k][1] = gy + sR[k] * R[1] + sU[k] * U[1];
            card.v[k][2] = cz + sR[k] * R[2] + sU[k] * U[2];
        }
        g_ra3dVehicleMaskCards.push_back(card);
    }
    if (g_ra3dCardOut) {
        const float sR[4] = { -1, 1, 1, -1 }, sU[4] = { 1, 1, -1, -1 };
        for (int k = 0; k < 4; k++) {
            g_ra3dCardOut->v[k][0] = cx + sR[k] * R[0] + sU[k] * U[0];
            g_ra3dCardOut->v[k][1] = gy + sR[k] * R[1] + sU[k] * U[1];
            g_ra3dCardOut->v[k][2] = cz + sR[k] * R[2] + sU[k] * U[2];
        }
        g_ra3dCardOut = NULL;
    }
    ra3d_blend(ghost || shadow);
    const auto quad = [&]() {
        glBegin(GL_QUADS);
        glTexCoord2f(uv[0], uv[1]); glVertex3f(cx - R[0] + U[0], gy - R[1] + U[1], cz - R[2] + U[2]);
        glTexCoord2f(uv[2], uv[1]); glVertex3f(cx + R[0] + U[0], gy + R[1] + U[1], cz + R[2] + U[2]);
        glTexCoord2f(uv[2], uv[3]); glVertex3f(cx + R[0] - U[0], gy + R[1] - U[1], cz + R[2] - U[2]);
        glTexCoord2f(uv[0], uv[3]); glVertex3f(cx - R[0] - U[0], gy - R[1] - U[1], cz - R[2] - U[2]);
        glEnd();
    };
    const bool measure = g_ra3dVisNow && g_ra3dVisNext != -2 && !shadow
                      && g_ra3dVis.size() < 1024 && ra3d_vis_ready();
    if (measure) {
        Ra3dCardVis v = {};
        snprintf(v.art, sizeof v.art, "%s", name);
        v.type = g_ra3dVisNext;
        ra3d_q_gen(2, v.q);
        GLboolean mask[4];
        glGetBooleanv(GL_COLOR_WRITEMASK, mask);
        const GLboolean depth = glIsEnabled(GL_DEPTH_TEST);
        glDisable(GL_DEPTH_TEST);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        ra3d_q_begin(GL_SAMPLES_PASSED, v.q[0]); quad(); ra3d_q_end(GL_SAMPLES_PASSED);
        glColorMask(mask[0], mask[1], mask[2], mask[3]);
        if (depth) glEnable(GL_DEPTH_TEST);
        ra3d_q_begin(GL_SAMPLES_PASSED, v.q[1]); quad(); ra3d_q_end(GL_SAMPLES_PASSED);
        g_ra3dVis.push_back(v);
    } else {
        quad();
    }
    g_ra3dVisNext = -2;
    if (ghost || shadow) ra3d_blend(false);
    g_ra3dCards++;
}

/* THE LOWEST ROW A FRAME DRAWS, from its top: the sprite's foot. A frame that draws
   nothing reports its last row. */
int ra3d_foot_row(const Dos2DShape* s, int frame)
{
    if (!s) return 0;
    static std::map<std::string, std::vector<int> > feet;
    std::vector<int>& rows = feet[s->name];
    if (rows.empty()) {
        const size_t size = (size_t)s->w * s->h * s->frames;
        std::vector<unsigned char> indices(size);
        uLongf bytes = (uLongf)size;
        rows.assign(s->frames, s->h - 1);
        if (uncompress(indices.data(), &bytes, s->zipped.data(), (uLong)s->zipped.size()) == Z_OK
            && bytes == size) {
            for (int f = 0; f < s->frames; f++) {
                bool found = false;
                for (int y = s->h - 1; y >= 0 && !found; y--)
                    for (int x = 0; x < s->w; x++)
                        if (indices[((size_t)f * s->h + y) * s->w + x]) {
                            rows[f] = y; found = true; break;
                        }
            }
        }
    }
    const int f = frame >= 0 && frame < s->frames ? frame : 0;
    return rows[f];
}

bool g_ra3dStandOff = false;

void ra3d_stand(const Dos2DShape* s, int frame, float cx, float cz, float c[3])
{
    if (!s) { c[0] = cx; c[1] = terrain_y(cx, cz); c[2] = cz; return; }
    const float d = ((ra3d_foot_row(s, frame) + 1.0f) - s->h * 0.5f) / 24.0f;  /* centre to foot */
    const float zf = cz + d;                                                     /* the foot's row */
    c[0] = cx + g_bbUp[0] * d;
    c[1] = terrain_y(cx, zf) + g_bbUp[1] * d + 0.02f;
    c[2] = zf + g_bbUp[2] * d;
}

/* WHERE A SOLDIER'S CARD PUTS HIM, for picking (object_screen_poly). His card stands on its
   foot as ra3d_stand stands it, so the man the player aims at has his feet `south` cells
   south of his coordinate, his middle `side` cells along the card's right from its centre,
   and is as wide and as tall as the drawn pixels of his frame rather than the frame, which
   is mostly empty. Measured over the first eight frames, the standing frame of each facing,
   so the box keeps one shape as he turns; cached by sprite. False when the sprite is not
   loaded or draws nothing, and the caller keeps its own measure. */
bool ra3d_infantry_figure(const char* type, float* south, float* side,
                                 float* wid, float* hgt)
{
    const Dos2DShape* s = type ? dos2d_shape(type) : NULL;
    if (!s || s->w <= 0 || s->h <= 0 || s->frames <= 0) return false;
    static std::map<std::string, std::vector<int> > boxes;
    std::vector<int>& b = boxes[s->name];
    if (b.empty()) {
        b.assign(4, -1);
        const size_t size = (size_t)s->w * s->h * s->frames;
        std::vector<unsigned char> indices(size);
        uLongf bytes = (uLongf)size;
        int x0 = s->w, y0 = s->h, x1 = -1, y1 = -1;
        if (uncompress(indices.data(), &bytes, s->zipped.data(), (uLong)s->zipped.size()) == Z_OK
            && bytes == size) {
            const int n = s->frames < 8 ? s->frames : 8;
            for (int f = 0; f < n; f++)
                for (int y = 0; y < s->h; y++)
                    for (int x = 0; x < s->w; x++)
                        if (indices[((size_t)f * s->h + y) * s->w + x]) {
                            if (x < x0) x0 = x;
                            if (x > x1) x1 = x;
                            if (y < y0) y0 = y;
                            if (y > y1) y1 = y;
                        }
        }
        if (x1 >= x0 && y1 >= y0) { b[0] = x0; b[1] = y0; b[2] = x1; b[3] = y1; }
    }
    if (b[2] < 0) return false;
    *south = ((b[3] + 1.0f) - s->h * 0.5f) / 24.0f;            /* centre to foot, as ra3d_stand */
    *side  = ((b[0] + b[2] + 1) * 0.5f - s->w * 0.5f) / 24.0f;
    *wid   = (float)(b[2] - b[0] + 1) / 24.0f;
    *hgt   = (float)(b[3] - b[1] + 1) / 24.0f;
    return true;
}

/* A decal: the sprite's own rectangle (top-left x0, z0 in cells) laid on the ground,
   each corner at the terrain's height there, lifted a hair so it does not fight it. */
void ra3d_decal(const char* name, int frame, float x0, float z0, bool ghost)
{
    float uv[4];
    Dos2DShape* s = ra3d_shape(name, frame, -1, ghost, false, false, uv);
    if (!s) return;
    const float x1 = x0 + s->w / 24.0f, z1 = z0 + s->h / 24.0f, lift = 0.01f;
    ra3d_blend(ghost);
    glBegin(GL_QUADS);
    glTexCoord2f(uv[0], uv[1]); glVertex3f(x0, terrain_y(x0, z0) + lift, z0);
    glTexCoord2f(uv[2], uv[1]); glVertex3f(x1, terrain_y(x1, z0) + lift, z0);
    glTexCoord2f(uv[2], uv[3]); glVertex3f(x1, terrain_y(x1, z1) + lift, z1);
    glTexCoord2f(uv[0], uv[3]); glVertex3f(x0, terrain_y(x0, z1) + lift, z1);
    glEnd();
    if (ghost) ra3d_blend(false);
    g_ra3dDecals++;
}

/* WHICH DECAL SHEETS A MISSION START PUTS ON THE CARD (decalenh_load's want, boot_art.h):
   every sheet either of the two passes that draw them can ask for in this mission, read
   before any frame from the engine's theater number (g_theater, the same map value
   ra2d_theater_letter reads later). draw_smudges asks for the set of the engine's own
   theater, body and burn, in either game; ra3d_marks_set above asks Red Alert's outdoor
   theaters for the temperate set, its body, and its burn on snow or else its plain burn.
   Neither looks at the graphics mode, and nor does this. The editor, and the switch that
   restores the old loads, take every sheet. */
int ra3d_decal_sheets_wanted(unsigned theaterId)
{
    if (g_editOn || boot_art_all_theaters()) return DECALENH_WANT_ALL;
    int w = 0;
    if ((int)theaterId == g_theater) w |= DECALENH_WANT_BODY | DECALENH_WANT_SOOT;
    if (g_raModule && theaterId == 2) {
        const char th = ra2d_theater_letter_of(g_theater);
        if (th != 'I') w |= DECALENH_WANT_BODY | (th == 'S' ? DECALENH_WANT_SNOW : DECALENH_WANT_SOOT);
    }
    return w;
}

int g_ra3dMarks = 0;
const char* const RA3D_WALL_NAMES[6] = { "SBAG", "CYCL", "BRIK", "BARB", "WOOD", "FENC" };
int g_ra3dCellsCrates = 0, g_ra3dCellsFields = 0, g_ra3dCellsWalls = 0;

/* WHICH WALL KINDS STAND ON THE MAP, as a mask of ra3d_wall_kind's answers, read from the
   engine's map whatever mode is on screen: Classic collects no wall cells (below), and the
   remastered walls' files are read ahead of a switch to Enhanced for the kinds it will show
   (ebld_wall_step). */
unsigned ra3d_wall_kinds_on_map(void)
{
    if (!g_raModule || !BrainGetState) return 0;
    static std::vector<unsigned char> buf(sizeof(CNCDynamicMapStruct) + 8192 * sizeof(CNCDynamicMapEntryStruct));
    if (!BrainGetState(GAME_STATE_DYNAMIC_MAP, 0, buf.data(), (unsigned)buf.size())) return 0;
    const CNCDynamicMapStruct* dyn = (const CNCDynamicMapStruct*)buf.data();
    const int count = dyn->Count < 8192 ? dyn->Count : 8192;
    unsigned kinds = 0;
    for (int i = 0; i < count; i++) {
        const CNCDynamicMapEntryStruct& d = dyn->Entries[i];
        if (!d.IsOverlay) continue;
        const int wk = ra3d_wall_kind(d.AssetName);
        if (wk >= 0 && wk < 32) kinds |= 1u << wk;
    }
    return kinds;
}

void ra3d_cells_from_map(void)
{
    g_ra3dCellsCrates = g_ra3dCellsFields = g_ra3dCellsWalls = 0;
    g_ra3dMarkCells.clear();
    g_crushApronRa.clear();
    g_ra3dPropCells.clear();
    ra3d_ore_cells_clear();
    if (!g_raModule || !BrainGetState) return;
    static std::vector<unsigned char> buf(sizeof(CNCDynamicMapStruct) + 8192 * sizeof(CNCDynamicMapEntryStruct));
    if (!BrainGetState(GAME_STATE_DYNAMIC_MAP, 0, buf.data(), (unsigned)buf.size())) return;
    const CNCDynamicMapStruct* dyn = (const CNCDynamicMapStruct*)buf.data();
    const int count = dyn->Count < 8192 ? dyn->Count : 8192;
    for (int i = 0; i < count; i++) {
        const CNCDynamicMapEntryStruct& d = dyn->Entries[i];
        const int t = ra3d_mark_type(d);
        if (t >= 0) {
            SmudgeCell c = {};
            c.x = d.CellX; c.y = d.CellY;
            c.type = (unsigned char)t; c.data = (unsigned char)d.ShapeIndex;
            g_ra3dMarkCells.push_back(c);
            continue;
        }
        /* A building's apron cell (BIB1..BIB3, SmudgeType 12..14): the grass claims it as
           it claims the footprint, so no blades stand on the apron's lower row
           (grass_field.h, crush_apron_rects). */
        if (d.IsSmudge && !strncmp(d.AssetName, "BIB", 3) && d.AssetName[3] >= '1'
            && d.AssetName[3] <= '3' && d.AssetName[4] == 0) {
            SmudgeCell c = {};
            c.x = d.CellX; c.y = d.CellY;
            c.type = (unsigned char)(12 + d.AssetName[3] - '1');
            c.data = (unsigned char)d.ShapeIndex;
            g_crushApronRa.push_back(c);
            continue;
        }
        /* (the cells below in the 3D modes only: Classic draws Red Alert's whole map from
           the engine's own records, dosclassic_mod.h, and keeps its behaviour exactly) */
        if (!d.IsOverlay || g_fx.dos_classic) continue;
        const int wk = ra3d_wall_kind(d.AssetName);
        if (wk >= 0) {
            WallCell w;
            w.x = d.CellX; w.y = d.CellY;
            w.kind = (unsigned char)wk;
            w.icon = (unsigned char)(d.ShapeIndex & 15);
            w.dmg = (unsigned char)((d.ShapeIndex >> 4) & 15);
            snprintf(w.owner, sizeof w.owner, "%s",
                     (d.Owner >= 0 && d.Owner < 20) ? RA3D_HOUSE_NAMES[(int)d.Owner] : "None");
            g_walls.push_back(w);
            g_ra3dCellsWalls++;
        } else if (!strcmp(d.AssetName, "SCRATE") || !strcmp(d.AssetName, "WCRATE")) {
            CrateCell c; c.x = d.CellX; c.y = d.CellY; c.steel = d.AssetName[0] == 'S' ? 1 : 0;
            g_crates.push_back(c);
            g_ra3dCellsCrates++;
        } else if (ra3d_field_kind(d.AssetName) >= 0) {
            FieldCell f; f.x = d.CellX; f.y = d.CellY;
            f.kind = (unsigned char)ra3d_field_kind(d.AssetName);
            g_fields.push_back(f);
            g_ra3dCellsFields++;
        } else if (ra3d_ore_kind(d.AssetName) >= 0) {
            /* an ore or gem cell: its arrangement and the density frame the engine draws */
            ra3d_ore_cell_add(d.CellX, d.CellY, ra3d_ore_kind(d.AssetName), d.ShapeIndex);
        } else if (ra3d_prop_cell_type(d.AssetName)) {
            /* (the water crate and the flag location, Red Alert's own: ra3d_props_mod.h) */
            Ra3dPropCell c;
            snprintf(c.type, sizeof c.type, "%s", d.AssetName);
            c.x = d.CellX; c.y = d.CellY;
            g_ra3dPropCells.push_back(c);
        }
    }
    ra3d_ore_grass_claims();
}

/* Whether a 1996 overlay stands down for its reused model (ra3d_draw_cells draws a crate
   or a field, draw_walls a wall: whole, worn or in pieces). */
bool ra3d_cell_model(const CNCDynamicMapEntryStruct& d)
{
    if (!d.IsOverlay) return false;
    /* (an ore or gem cell drawn as its model, ra3d_ore_draw) */
    if (ra3d_ore_claims_overlay(d.AssetName)) return true;
    const int wk = ra3d_wall_kind(d.AssetName);
    if (wk >= 0) {
        /* (the fence, kind 5, where its own approved model is staged: ra3d_props_mod.h) */
        if (wk > 5 || !g_wallsDraw || g_ebld.empty() || !ebld_rule_now()) return false;
        if (wk == 5 && !ra3d_props_on()) return false;
        ebld_wall_models();
        return g_ebldWallModel[wk] >= 0;
    }
    if (ra3d_prop_cell_type(d.AssetName)) return ra3d_prop_cell_model(d.AssetName);
    if (!strcmp(d.AssetName, "SCRATE") || !strcmp(d.AssetName, "WCRATE"))
        return eterr_model(d.AssetName) >= 0;
    const int k = ra3d_field_kind(d.AssetName);
    return k >= 0 && eterr_model(FIELD_MESH_KEY[k]) >= 0;
}

/* The colour pass's draw of them, in the object passes' pass: each at its cell's centre,
   as Tiberian Dawn draws them (draw_crates, draw_fields); a cell whose type has no reused
   model draws nothing here. */
void ra3d_draw_cells(int pass)
{
    if (!g_ra3dSprites) return;
    /* (and Red Alert's own cell decorations, the water crate and the flag location) */
    if (pass == MODE_OPAQUE) g_ra3dPropCellsDrawn = 0;
    ra3d_props_draw_cells(pass);
    for (size_t i = 0; g_cratesDraw && i < g_crates.size(); i++) {
        const CrateCell& c = g_crates[i];
        if (!cell_shown(c.x, c.y) || shroud_cell_hidden(c.x, c.y)) continue;
        eterr_cell_draw(ETERR_CRATE, c.steel ? "SCRATE" : "WCRATE", c.x, c.y, pass);
    }
    for (size_t i = 0; g_fieldsDraw && i < g_fields.size(); i++) {
        const FieldCell& f = g_fields[i];
        if (!cell_shown(f.x, f.y) || shroud_cell_hidden(f.x, f.y)) continue;
        eterr_cell_draw(ETERR_FIELD, FIELD_MESH_KEY[f.kind], f.x, f.y, pass);
    }
}

/* The whole pass: called from draw_frame in place of the model and infantry passes. */
void ra3d_draw_sprites(void)
{
    g_fxVehicleCards = g_raModule ? ra3d_draw_vehicle_mask : NULL;
    g_ra3dVehicleMaskCards.clear();
    g_ra3dVehicleMaskCapture = g_ra3dSprites && (fx_vehicle_active(&g_fx) || fx_unified_lighting());
    g_ra3dVehicleMaskNext = false;
    g_ra3dCards = g_ra3dDecals = g_ra3dZapCards = g_ra3dAnimCards = g_ra3dBulletsLifted = 0;
    g_ra3dOreDecals = g_ra3dMineCards = 0;
    g_ra3dAnimCardNames.clear();
    g_ra3dMineCardsHidden = 0;
    g_ra3dTerrainRecs.clear();
    g_ra3dCardRecs.clear();
    g_ra3dCardRecs.reserve(512);           /* never moved while a card writes into it */
    g_ra3dVisNow = g_ra3dVisArm;
    g_ra3dVisArm = false;
    g_ra3dVisNext = -2;
    if (g_ra3dVisNow) g_ra3dVis.clear();
    g_ra3dCardOut = NULL;
    if (!dos2d_load() || !BrainGetState || !BrainGetView) {
        g_ra3dVehicleMaskCapture = false;
        return;
    }
    static std::vector<unsigned char> bytes(sizeof(CNCObjectListStruct) + 8192 * sizeof(CNCObjectStruct));
    static std::vector<unsigned char> dynbytes(sizeof(CNCDynamicMapStruct) + 8192 * sizeof(CNCDynamicMapEntryStruct));
    int view[11]; BrainGetView(view);
    const float vx = (float)((view[4] * 24) / 256), vy = (float)((view[5] * 24) / 256);

    glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.5f);
    glColor4f(1, 1, 1, 1);

    /* the ground layer: overlays, ore and smudges, then the ground animations */
    if (BrainGetState(GAME_STATE_DYNAMIC_MAP, 0, dynbytes.data(), (unsigned)dynbytes.size())) {
        const CNCDynamicMapStruct* dyn = (const CNCDynamicMapStruct*)dynbytes.data();
        const int count = dyn->Count < 8192 ? dyn->Count : 8192;
        /* Reuse OpenCNC3D's approved g3s gravel, on RA's own cell/frame layout. RA has
           no desert theater; its exterior aprons use the temperate set on grass and
           snow. Interior keeps its original art. No apron cells are invented. */
        const BibEnhTheater* bib = (g_beOn && g_beHave && g_fx.enabled && g_fx.bib_enh
                                   && ra2d_theater_letter() != 'I') ? bibenh_set_for(2) : NULL;
        if (bib) {
            std::vector<SmudgeCell> cells;
            for (int i = 0; i < count; i++) {
                const CNCDynamicMapEntryStruct& d = dyn->Entries[i];
                if (!d.IsSmudge || shroud_cell_hidden(d.CellX, d.CellY)
                    || strncmp(d.AssetName, "BIB", 3) || d.AssetName[3] < '1'
                    || d.AssetName[3] > '3' || d.AssetName[4] != 0) continue;
                SmudgeCell cell = {};
                cell.x = d.CellX; cell.y = d.CellY;
                cell.type = 12 + d.AssetName[3] - '1'; cell.data = d.ShapeIndex;
                cells.push_back(cell);
            }
            draw_bibenh(bib, cells, ra2d_theater_letter() == 'S');
            /* draw_bibenh restores TD pass defaults; resume this sprite pass. */
            glEnable(GL_TEXTURE_2D);
            glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.5f);
            glDepthMask(GL_FALSE);
            static bool said = false;
            if (!said && !cells.empty()) {
                fprintf(stderr, "RA3D|gravel|OpenCNC3D g3s|cells=%zu|texels=%d\n", cells.size(), g_beCell);
                said = true;
            }
        }
        /* THE CRATERS AND SCORCH MARKS, in OpenCNC3D's remastered art: every one the pack
           has a frame for leaves the 1996 decals below for draw_decalenh, on the same cell
           and frame the engine gives (its own burn round it, its body on the cell). Drawn
           here, before the ore and the overlays, which Red Alert draws over a smudge on the
           same cell (cell.cpp draws the smudge first). */
        const DecalEnhTheater* marks = ra3d_marks_set();
        g_ra3dMarks = 0;
        if (marks) {
            /* (the parse's list, the death craters of a reused building already held back) */
            std::vector<SmudgeCell> cells;
            for (size_t i = 0; i < g_ra3dMarkCells.size(); i++) {
                const SmudgeCell& c = g_ra3dMarkCells[i];
                if (decalenh_has(marks, c.type, c.data) && !shroud_cell_hidden(c.x, c.y))
                    cells.push_back(c);
            }
            if (!cells.empty()) {
                draw_decalenh(marks, cells, ra2d_theater_letter() == 'S', false);
                /* draw_decalenh restores TD pass defaults; resume this sprite pass. */
                glEnable(GL_TEXTURE_2D);
                glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.5f);
                glDepthMask(GL_FALSE);
                g_ra3dMarks = (int)cells.size();
                static bool said = false;
                if (!said) {
                    fprintf(stderr, "RA3D|marks|OpenCNC3D remastered craters and scorches|cells=%zu\n",
                            cells.size());
                    said = true;
                }
            }
        }
        for (int pass = 0; pass < 2; pass++)            /* flat first, then the walls */
            for (int i = 0; i < count; i++) {
                const CNCDynamicMapEntryStruct& d = dyn->Entries[i];
                if (shroud_cell_hidden(d.CellX, d.CellY)) continue;
                if (bib && d.IsSmudge && !strncmp(d.AssetName, "BIB", 3)
                    && d.AssetName[3] >= '1' && d.AssetName[3] <= '3' && !d.AssetName[4]) continue;
                /* (a crater or scorch the remastered set drew above, or held back as a
                   remastered building's death mark: ebld_marks_filter_ra) */
                if (marks && ra3d_mark_type(d) >= 0
                    && decalenh_has(marks, ra3d_mark_type(d), d.ShapeIndex)) continue;
                /* (a steel crate or a field drawn as its reused model, ra3d_draw_cells) */
                if (ra3d_cell_model(d)) continue;
                /* OPENCNC3D_RA3DORE=off leaves the ore out. The Red Alert engine seeds its random
                   numbers from the clock, so the same mission's ore patches take different
                   densities from run to run; a gate comparing two runs' ground uses this. */
                if (ra3d_ore_off() && (!strncmp(d.AssetName, "GOLD", 4) || !strncmp(d.AssetName, "GEM", 3)))
                    continue;
                const bool stand = ra3d_standing_overlay(d);
                if (stand != (pass == 1)) continue;
                char key[24];
                snprintf(key, sizeof key, "%c/%s", ra2d_theater_letter(), d.AssetName);
                const char* art = dos2d_shape(key) ? key : d.AssetName;
                const Dos2DShape* s = dos2d_shape(art);
                if (!s) { g_ra3dMissing++; continue; }
                /* PLACED BY ITS CELL, not by its screen position: PositionX/Y are relative
                   to the engine's tactical view, which the engine moves on its own schedule,
                   so the same ore drew a cell off from one run to the next. An overlay or a
                   flag is centred on its cell, anything else hangs from its top left. */
                const bool centred = d.IsOverlay || d.IsFlag;
                const float x0 = centred ? (float)d.CellX + 0.5f - s->w / 48.0f : (float)d.CellX;
                const float z0 = centred ? (float)d.CellY + 0.5f - s->h / 48.0f : (float)d.CellY;
                const bool ghost = (d.DrawFlags & 0x1000) != 0;
                if (stand && g_ra3dStandOff) {
                    g_ra3dVisNext = -1;
                    ra3d_card(art, d.ShapeIndex, x0 + s->w / 48.0f, z0 + s->h / 48.0f, -1, ghost);
                } else if (stand) {
                    /* a wall or a fence stands on its own foot, as an object does */
                    float c[3];
                    ra3d_stand(s, d.ShapeIndex, x0 + s->w / 48.0f, z0 + s->h / 48.0f, c);
                    g_ra3dVisNext = -1;
                    ra3d_card_at(art, d.ShapeIndex, c[0], c[1], c[2], -1, ghost);
                } else {
                    ra3d_decal(art, d.ShapeIndex, x0, z0, ghost);
                    if (!strncmp(d.AssetName, "GOLD", 4) || !strncmp(d.AssetName, "GEM", 3)) g_ra3dOreDecals++;
                }
            }
    }
    for (size_t i = 0; i < g_efxAnims.size(); i++) {
        const EfxAnim& a = g_efxAnims[i];
        if (!a.ground || a.stages <= 0 || a.stage < 0 || a.stage >= a.stages) continue;
        if (ant3d::enabled() && !strncmp(a.name,"ANTDIE",6) && ant3d::dead.count(a.id)) continue;
        if (!ra3d_anim_card(a)) continue;
        if (shroud_cell_hidden((int)floorf(a.wx), (int)floorf(a.wz))) continue;
        char key[24];
        snprintf(key, sizeof key, "%c/%s", ra2d_theater_letter(), a.name);
        const char* art = dos2d_shape(key) ? key : a.name;
        const Dos2DShape* s = dos2d_shape(art);
        if (!s || a.start + a.stage < 0 || a.start + a.stage >= s->frames) continue;
        ra3d_decal(art, a.start + a.stage, a.wx - s->w / 48.0f, a.wz - s->h / 48.0f, true);
        g_ra3dAnimCardNames += g_ra3dAnimCardNames.empty() ? "" : ",";
        g_ra3dAnimCardNames += a.name;
    }

    /* Imported intact buildings replace all engine subobjects of that same heap entry,
       including WEAP2 and the sprite shadow. Keep fallback cards in the depth test so a
       soldier or vehicle behind a solid building does not paint through it. */
    glEnable(GL_DEPTH_TEST);
    /* the objects, in the engine's own painter order */
    if (BrainGetState(GAME_STATE_LAYERS, 0, bytes.data(), (unsigned)bytes.size())) {
        const CNCObjectListStruct* list = (const CNCObjectListStruct*)bytes.data();
        const int count = list->Count < 8192 ? list->Count : 8192;
        std::vector<int> order;
        for (int i = 0; i < count; i++) order.push_back(i);
        std::stable_sort(order.begin(), order.end(), [list](int a, int b) {
            return list->Objects[a].SortOrder < list->Objects[b].SortOrder;
        });
        const unsigned int playerMask = dos2d_player_mask();
        std::set<int> models;
        std::map<int, float> lifts;
        g_ra3dModelRoots = g_ra3dModelSubs = g_ra3dFallbackBuildings = 0;
        g_ra3dPlacedModels = g_ra3dPlacedCards = 0;
        std::map<int, size_t> modelObject;
        std::map<int, size_t> buildingObject;
        /* (a civilian building reused from OpenCNC3D's art also while it is in pieces or
           wrecked, ebld_ra_owns; a reused tree while its model, burning stage or snag
           stands, its terrain heap id apart from the buildings') */
        std::set<int> trees;
        g_ra3dTreeModels = 0;
        /* (a unit, aircraft or ship drawn by its remastered model, evhc_mod.h: its body and
           every part of its picture, the turret, the rotors and the shadow, keyed as the
           parts name their body) */
        std::set<long long> vehicles;
        g_ra3dVehicleModels = g_ra3dVehicleCards = 0;
        for (size_t bi = 0; bi < g_objects.size(); bi++) {
            const SimObject& b = g_objects[bi];
            if (b.kind == K_BUILDING && b.id >= 0) buildingObject[b.id] = bi;
            if (b.kind == K_BUILDING && ebld_ra_owns(b)) {
                models.insert(b.id);
                if (ebld_ra_ready(b)) modelObject[b.id] = bi;
            } else if (b.kind == K_TERRAIN && ebld_ra_ready(b)) {
                trees.insert(b.id);
            } else if ((b.kind == K_UNIT || b.kind == K_AIRCRAFT || b.kind == K_VESSEL)
                       && b.id >= 0 && evhc_ra_ready(b)) {
                vehicles.insert(((long long)(b.kind == K_UNIT ? UNIT
                                             : b.kind == K_VESSEL ? VESSEL : AIRCRAFT) << 32)
                                | (unsigned)b.id);
            }
        }
        /* the bolts of the coils a model draws, laid from the model's crown */
        std::map<int, Ra3dBolt> bolts;
        for (int pass = 0; pass < 2 && !g_ra3dZapOff; pass++)
            for (int i = 0; i < count; i++) {
                const CNCObjectStruct& o = list->Objects[i];
            if (ant3d_card(o)) continue;
                if (o.BaseObjectType != BUILDING || strcmp(o.AssetName, "LITNING")
                    || !modelObject.count(o.BaseObjectID)) continue;
                const float px = (o.PositionX + vx) / 24.0f, pz = (o.PositionY + vy) / 24.0f;
                if (pass == 0) {
                    if (bolts.count(o.BaseObjectID)) continue;
                    const SimObject& c = g_objects[modelObject[o.BaseObjectID]];
                    Ra3dBolt b;
                    b.sx = c.ex; b.sz = c.ez - RA3D_TESLA_VOFFSET;
                    b.tx = px; b.tz = pz; b.far2 = -1.0f; b.near2 = 1e9f;
                    b.cx = c.ex; b.cz = c.ez; b.cy = terrain_y(c.ex, c.ez) + 1.0f;
                    const WorldBox w = mesh_world_box(ebld_ra_pick_mesh(c), c.ex, c.ez, draw_facing(c));
                    if (w.ok) { b.cx = (w.x0 + w.x1) * 0.5f; b.cz = (w.z0 + w.z1) * 0.5f; b.cy = w.y1; }
                    bolts[o.BaseObjectID] = b;
                } else {
                    Ra3dBolt& b = bolts[o.BaseObjectID];
                    const float d2 = (px - b.sx) * (px - b.sx) + (pz - b.sz) * (pz - b.sz);
                    if (d2 > b.far2) { b.far2 = d2; b.tx = px; b.tz = pz; }
                    if (d2 < b.near2) b.near2 = d2;
                }
            }
        g_ra3dBolts.clear();
        for (std::map<int, Ra3dBolt>::const_iterator it = bolts.begin(); it != bolts.end(); ++it)
            g_ra3dBolts.push_back(it->second);
        /* WHICH ART A RECORD DRAWS AND WHERE ITS CENTRE LIES ON THE 2D GROUND.
           Interior's crates (BOXES01..09) exist only as interior art, yet the brain
           does not flag them theater specific: a name with no generic shape takes the
           theater's, as Classic's layer path does.
           THE SPRITE'S OWN ANCHOR, as Classic draws it (dosclassic_mod.h). The engine
           hands every record the point it drew at, and only a record drawn with
           SHAPE_CENTER (0x0020) is centred on it; a tree or the ore mine
           (TerrainClass::Draw_It, SHAPE_NORMAL) hangs from its top left. Centring
           those stood every tree half its picture north west of its own cells.
           `ra3danchor 0` centres every record again, the old drawing. */
        auto place2d = [&](const CNCObjectStruct& o, std::string* art, const Dos2DShape** drawnOut,
                           float* cx, float* cz, bool* topLeftOut) {
            char key[24];
            snprintf(key, sizeof key, "%c/%s", ra2d_theater_letter(), o.AssetName);
            const bool theater = o.IsTheaterSpecific || !dos2d_shape(o.AssetName);
            *art = theater && dos2d_shape(key) ? key : o.AssetName;
            const Dos2DShape* drawn = dos2d_shape(art->c_str());
            const bool topLeft = !(o.DrawFlags & 0x0020) && !g_ra3dCentreAll && drawn;
            *cx = (o.PositionX + vx) / 24.0f;
            *cz = (o.PositionY + vy) / 24.0f;
            if (topLeft) { *cx += drawn->w / 48.0f; *cz += drawn->h / 48.0f; }
            *drawnOut = drawn;
            *topLeftOut = topLeft;
        };
        /* EVERY OBJECT'S BODY STANDS ON ITS OWN FOOT (ra3d_stand), and its parts (a
           turret, a factory's door, a flag, a shadow) lie on the body's own card at the
           offset the 2D picture gives them, so the composite stays the one picture the
           2D game draws. Keyed by the record's type and id, as the parts name their
           body. */
        struct Ra3dBody { float cx, cz, c[3]; };
        std::map<long long, Ra3dBody> bodies;
        /* A PROJECTILE FLIES AT ITS OWN HEIGHT. The 2D game draws a bullet that far up the
           screen from its ground point (BulletClass::Draw_It), so its picture stood on the
           ground north of where it really was; the brain's EFX|BULLET line gives the ground
           point and the height, and the card is centred there, as high as a 3D projectile
           flies (efx_bullet_lift's cell per 256 leptons). */
        std::map<int, const EfxBullet*> flying;
        for (size_t bi = 0; bi < g_efxBullets.size(); bi++) flying[g_efxBullets[bi].id] = &g_efxBullets[bi];
        for (int i = 0; i < count; i++) {
            const CNCObjectStruct& o = list->Objects[i];
            if (ant3d_card(o)) continue;
            if (o.Type == ANIM || o.SubObject) continue;
            if (o.Type == BUILDING && models.count(o.ID)) continue;
            if (g_ra3dStandOff) {
                if (o.Type != BUILDING) continue;
                char key[24];
                snprintf(key, sizeof key, "%c/%s", ra2d_theater_letter(), o.AssetName);
                const Dos2DShape* shape = dos2d_shape(o.IsTheaterSpecific ? key : o.AssetName);
                if (!shape) shape = dos2d_shape(key);
                lifts[o.ID] = ra3d_building_lift(shape, o.ShapeIndex);
                continue;
            }
            std::string art; const Dos2DShape* drawn; bool topLeft;
            Ra3dBody b;
            place2d(o, &art, &drawn, &b.cx, &b.cz, &topLeft);
            ra3d_stand(drawn, o.ShapeIndex, b.cx, b.cz, b.c);
            const std::map<int, const EfxBullet*>::const_iterator fl = flying.find(o.ID);
            if (o.Type == BULLET && fl != flying.end()) {
                const EfxBullet& eb = *fl->second;
                b.c[0] = eb.wx;
                b.c[1] = terrain_y(eb.wx, eb.wz) + efx_bullet_lift(eb) + 0.05f;
                b.c[2] = eb.wz;
                g_ra3dBulletsLifted++;
                /* a V2's rocket leaves from the nose on its raised rail (evhc_mod.h) */
                evhc_v2_bullet_from(eb.id, b.c);
            }
            bodies[((long long)o.Type << 32) | (unsigned)o.ID] = b;
        }
        g_ra3dBodyCards.clear();
        for (std::map<long long, Ra3dBody>::const_iterator bi = bodies.begin(); bi != bodies.end(); ++bi) {
            Ra3dBodyCard k;
            k.cx = bi->second.cx; k.cz = bi->second.cz;
            for (int m = 0; m < 3; m++) k.c[m] = bi->second.c[m];
            g_ra3dBodyCards[bi->first] = k;
        }
        for (int m = 0; m < 3; m++) { g_ra3dBodyR[m] = g_bbRight[m]; g_ra3dBodyU[m] = g_bbUp[m]; }
        for (size_t j = 0; j < order.size(); j++) {
            const CNCObjectStruct& o = list->Objects[order[j]];
            if (ant3d_card(o)) continue;
            if (o.Type == ANIM) continue;
            const bool vehicleCard = ra3d_vehicle_type(o.Type)
                || (o.SubObject && ra3d_vehicle_type(o.BaseObjectType));
            if (vehicleCard && !g_vShowUnits) continue;
            /* A UNIT OR AIRCRAFT ITS REMASTERED MODEL DRAWS stands down whole, its parts with
               it (the model turns its own turret and rotors, and the sun casts its shadow) */
            if (!vehicles.empty()) {
                const long long vk = o.SubObject
                    ? (((long long)o.BaseObjectType << 32) | (unsigned)o.BaseObjectID)
                    : (((long long)o.Type << 32) | (unsigned)o.ID);
                if (vehicles.count(vk)) {
                    if (o.SubObject) g_ra3dVehicleCards++; else g_ra3dVehicleModels++;
                    continue;
                }
            }
            /* A V2'S ROCKET IN FLIGHT that its model's rocket draws (evhc_mod.h) stands down
               whole; any V2 projectile still drawn as its card under Enhanced is counted */
            if (o.Type == BULLET || (o.SubObject && o.BaseObjectType == BULLET)) {
                const int bid = o.SubObject ? o.BaseObjectID : o.ID;
                if (evhc_v2_flight_has(bid)) {
                    if (!o.SubObject) g_evhcV2StandDown++;
                    continue;
                }
                const std::map<int, const EfxBullet*>::const_iterator fb = flying.find(bid);
                if (!o.SubObject && evhc_rule_now() && fb != flying.end()
                    && !strcmp(fb->second->img, "V2"))
                    g_evhcV2Cards++;
            }
            const bool buildingRoot = o.Type == BUILDING && !o.SubObject;
            const bool buildingPart = o.BaseObjectType == BUILDING;
            const int buildingID = buildingRoot ? o.ID : o.BaseObjectID;
            /* the bolt is the coil's shot, not a part of its picture: it draws whatever
               draws the coil */
            const bool zap = buildingPart && !strcmp(o.AssetName, "LITNING") && !g_ra3dZapOff;
            if (buildingRoot && buildingObject.count(buildingID)) {
                const SimObject& so = g_objects[buildingObject[buildingID]];
                if (building_constructing(so) && eplc_model_of(so.type) >= 0) {
                    if (models.count(buildingID)) g_ra3dPlacedModels++;
                    else g_ra3dPlacedCards++;
                }
            }
            if ((buildingRoot || buildingPart) && models.count(buildingID) && !zap) {
                if (buildingRoot) g_ra3dModelRoots++; else g_ra3dModelSubs++;
                continue;
            }
            /* a soldier with a remastered model is drawn by the infantry pass, not here */
            if (o.Type == INFANTRY && m3inf_find(o.AssetName) >= 0) continue;
            /* A MINE ANOTHER SIDE LAID is not shown to the player, as the 1996 engine never
               drew it (the layer export clears the player's bit; ra3d_props_mod.h) */
            if (buildingRoot && ra3d_mine_type(o.AssetName) && !(o.VisibleFlags & playerMask)) {
                g_ra3dMineCardsHidden++;
                continue;
            }
            /* (and the parts the engine files under it, its shadow among them) */
            if (buildingPart && !buildingRoot && g_ra3dHiddenMines.count(buildingID)) continue;
            if (shroud_cell_hidden(o.CellX, o.CellY) && o.Type != BUILDING && o.Type != TERRAIN)
                continue;
            const bool flash = o.IsBlushing && (o.FlashingFlags & playerMask);
            const bool rotor = !strcmp(o.AssetName, "RROTOR") || !strcmp(o.AssetName, "LROTOR");
            const bool shadow = o.SubObject && (o.DrawFlags & 0x0300) == 0x0300;
            /* the Iron Curtain's red, as Classic draws it (DOS2D_REMAP_IRON) */
            const bool iron = o.IsIronCurtain && !rotor && !shadow;
            /* the PALETTE.CPS row of the library's colour, as Classic takes it. Red
               Alert has no per-house building rule: house 1 is Greece, and its buildings
               wear the house's own colour like its units do. */
            const int remap = iron ? DOS2D_REMAP_IRON
                            : flash || rotor || shadow ? -1
                            : ra_library_colour(o.RemapColor);
            if (remap >= 0 && !iron) dos2d_remap_dump("card", o, remap);
            std::string art; const Dos2DShape* drawn; bool topLeft;
            float cx, cz;
            place2d(o, &art, &drawn, &cx, &cz, &topLeft);
            const bool treeModel = o.Type == TERRAIN && trees.count(o.ID) != 0;
            /* WHERE THE CARD'S CENTRE GOES IN THE WORLD */
            float c[3];
            if (zap && bolts.count(buildingID)) {
                /* the bolt is laid in 3D from the model's crown (ra3d_bolt_place), from the
                   point the engine drew the piece at */
                float bx = (o.PositionX + vx) / 24.0f, bz = (o.PositionY + vy) / 24.0f;
                float lift = lifts[buildingID];
                ra3d_bolt_place(bolts[buildingID], bx, bz, &bx, &bz, &lift);
                if (topLeft) { bx += drawn->w / 48.0f; bz += drawn->h / 48.0f; }
                c[0] = bx; c[1] = terrain_y(bx, bz) + lift; c[2] = bz;
            } else if (g_ra3dStandOff) {
                const float lift = (buildingRoot || buildingPart) ? lifts[buildingID] : 0.0f;
                c[0] = cx; c[1] = terrain_y(cx, cz) + lift; c[2] = cz;
            } else {
                const long long bodyKey = o.SubObject
                    ? (((long long)o.BaseObjectType << 32) | (unsigned)o.BaseObjectID)
                    : (((long long)o.Type << 32) | (unsigned)o.ID);
                const std::map<long long, Ra3dBody>::const_iterator b = bodies.find(bodyKey);
                if (b != bodies.end()) {
                    /* on the body's card: across it and down it by the 2D offset */
                    const float dx = cx - b->second.cx, dz = cz - b->second.cz;
                    for (int k = 0; k < 3; k++)
                        c[k] = b->second.c[k] + g_bbRight[k] * dx - g_bbUp[k] * dz;
                } else {
                    ra3d_stand(drawn, o.ShapeIndex, cx, cz, c);
                }
            }
            if (o.Type == TERRAIN && drawn && g_ra3dTerrainRecs.size() < 512) {
                Ra3dTerrainRec r;
                snprintf(r.type, sizeof r.type, "%s", o.TypeName);
                r.cellX = o.CellX; r.cellY = o.CellY; r.flags = o.DrawFlags;
                r.w = drawn->w; r.h = drawn->h; r.cx = cx; r.cz = cz; r.topLeft = topLeft;
                r.model = treeModel; r.mx = r.mz = -1.0f;
                for (size_t k = 0; treeModel && k < g_objects.size(); k++)
                    if (g_objects[k].kind == K_TERRAIN && g_objects[k].id == o.ID) {
                        r.mx = g_objects[k].wx; r.mz = g_objects[k].wz;
                        break;
                    }
                g_ra3dTerrainRecs.push_back(r);
            }
            /* A REUSED TREE IS ITS MODEL (ebld_terr.h): drawn whole by the object passes at
               the engine's Center_Coord, the CenterBase both games' tree types share, so it
               stands where Tiberian Dawn's stands on the same cells; the card stands down */
            if (treeModel) { g_ra3dTreeModels++; continue; }
            if (o.Type == TERRAIN && !o.SubObject && !strcmp(o.TypeName, "MINE")) g_ra3dMineCards++;
            if (buildingRoot) g_ra3dFallbackBuildings++;
            if (buildingRoot && g_ra3dCardRecs.size() < 512) {
                Ra3dCardRec r = {};
                r.id = o.ID;
                r.foot = ra3d_foot_row(drawn, o.ShapeIndex);
                r.h = drawn ? drawn->h : 0;
                r.cx = cx; r.cz = cz;
                snprintf(r.art, sizeof r.art, "%s", art.c_str());
                g_ra3dCardRecs.push_back(r);
                g_ra3dCardOut = &g_ra3dCardRecs.back();
            }
            const int before = g_ra3dCards;
            if (!o.SubObject && !zap) g_ra3dVisNext = (int)o.Type;
            g_ra3dVehicleMaskNext = vehicleCard && !shadow;
            const char* treeArt=strrchr(art.c_str(),'/');treeArt=treeArt?treeArt+1:art.c_str();
            g_ra3dTreeMaskNext = o.Type==TERRAIN && treeArt[0]=='T' && (treeArt[1]=='C'||(treeArt[1]>='0'&&treeArt[1]<='9'));
            GLint gradeWas=0;
            if(zap && fx_gl_ready)glGetIntegerv(GL_CURRENT_PROGRAM,&gradeWas);
            const bool gradedZap=zap && efx_grade_begin(true);
            ra3d_card_at(art.c_str(), o.ShapeIndex, c[0], c[1], c[2], remap,
                         (o.DrawFlags & 0x1000) != 0, flash && !iron, shadow);
            if(gradedZap)fx_glUseProgram((GLuint)gradeWas);
            g_ra3dVehicleMaskNext = false; g_ra3dTreeMaskNext = false;
            g_ra3dCardOut = NULL;
            if (!strcmp(o.AssetName, "LITNING")) g_ra3dZapCards += g_ra3dCards - before;
        }
    }

    /* the air: explosions, muzzle flashes and the move marker, whichever stay cards. Each
       stands on its own foot as an object's card does (ra3d_stand): centred on its point,
       the lower half of an explosion lay under the ground. */
    for (size_t i = 0; i < g_efxAnims.size(); i++) {
        const EfxAnim& a = g_efxAnims[i];
        if (a.ground || a.stages <= 0 || a.stage < 0 || a.stage >= a.stages) continue;
        if (ant3d::enabled() && !strncmp(a.name,"ANTDIE",6) && ant3d::dead.count(a.id)) continue;
        if (!ra3d_anim_card(a)) continue;
        if (shroud_cell_hidden((int)floorf(a.wx), (int)floorf(a.wz))) continue;
        char key[24];
        snprintf(key, sizeof key, "%c/%s", ra2d_theater_letter(), a.name);
        const char* art = dos2d_shape(key) ? key : a.name;
        const Dos2DShape* s = dos2d_shape(art);
        if (!s || a.start + a.stage < 0 || a.start + a.stage >= s->frames) continue;
        const bool translucent = !strcmp(a.name, "MOVEFLSH") || !strcmp(a.name, "GUNFIRE")
            || !strcmp(a.name, "CORPSE1") || !strcmp(a.name, "CORPSE2") || !strcmp(a.name, "CORPSE3");
        if (g_ra3dStandOff) {
            ra3d_card(art, a.start + a.stage, a.wx, a.wz, -1, translucent);
        } else {
            float c[3];
            ra3d_stand(s, a.start + a.stage, a.wx, a.wz, c);
            ra3d_card_at(art, a.start + a.stage, c[0], c[1], c[2], -1, translucent);
        }
        g_ra3dAnimCards++;
        g_ra3dAnimCardNames += g_ra3dAnimCardNames.empty() ? "" : ",";
        g_ra3dAnimCardNames += a.name;
    }
    g_ra3dVehicleMaskCapture = false;
    glPopAttrib();
    glAlphaFunc(GL_GREATER, 0.5f);
    if (g_ra3dVisNow) {
        for (size_t i = 0; i < g_ra3dVis.size(); i++) {
            Ra3dCardVis& v = g_ra3dVis[i];
            ra3d_q_get(v.q[0], GL_QUERY_RESULT, &v.full);
            ra3d_q_get(v.q[1], GL_QUERY_RESULT, &v.seen);
            ra3d_q_del(2, v.q);
            v.q[0] = v.q[1] = 0;
        }
        g_ra3dVisNow = false;
    }
    static char reported[16] = "";
    if (g_ra3dCards > 0 && strcmp(reported, g_bootScen)) {
        snprintf(reported, sizeof reported, "%s", g_bootScen);
        fprintf(stderr, "RA3D|sprites3d|%s|cards=%d|decals=%d|missing=%d|theater=%s"
                "|modelroots=%d|modelsubs=%d|fallbackbuildings=%d\n",
                g_bootScen, g_ra3dCards, g_ra3dDecals, g_ra3dMissing, g_pack.theater,
                g_ra3dModelRoots, g_ra3dModelSubs, g_ra3dFallbackBuildings);
    }
}

/* Called by the post chain with the scene's depth attached read-only to its
   separate mask target. No scene colour, depth, or normal data is written. */
void ra3d_draw_vehicle_mask(void)
{
    if (!g_ra3dSprites || !fx_vehicle_active(&g_fx) || g_ra3dVehicleMaskCards.empty()) return;
    const GLuint prog = str_class_prog();
    if (!prog) return;
    GLint was = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &was);
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT
                 | GL_TEXTURE_BIT | GL_CURRENT_BIT);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    fx_glUseProgram(prog);
    fx_set1i(prog, "uTex", 0);
    fx_set1i(prog, "uCut", 1);
    for (size_t i = 0; i < g_ra3dVehicleMaskCards.size(); i++) {
        const Ra3dVehicleMaskCard& card = g_ra3dVehicleMaskCards[i];
        glBindTexture(GL_TEXTURE_2D, card.tex);
        fx_set1f(prog, "uClass", card.vehicle ? 1.0f : 0.0f);
        glBegin(GL_QUADS);
        glTexCoord2f(card.uv[0], card.uv[1]); glVertex3fv(card.v[0]);
        glTexCoord2f(card.uv[2], card.uv[1]); glVertex3fv(card.v[1]);
        glTexCoord2f(card.uv[2], card.uv[3]); glVertex3fv(card.v[2]);
        glTexCoord2f(card.uv[0], card.uv[3]); glVertex3fv(card.v[3]);
        glEnd();
    }
    fx_glUseProgram((GLuint)was);
    glPopAttrib();
}

/* Fallback trees use their actual sprite cards, never a different proxy mesh. */
void ra3d_tree_card_classes(void)
{
    if (!g_ra3dSprites || !fx_unified_lighting() || g_ra3dVehicleMaskCards.empty()) return;
    const GLuint prog = str_class_prog();
    if (!prog) return;
    GLint was = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &was);
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT
                 | GL_TEXTURE_BIT | GL_CURRENT_BIT);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
    fx_glUseProgram(prog);
    fx_set1i(prog, "uTex", 0);
    fx_set1i(prog, "uCut", 1);
    for (size_t i = 0; i < g_ra3dVehicleMaskCards.size(); i++) {
        const Ra3dVehicleMaskCard& card = g_ra3dVehicleMaskCards[i];
        glBindTexture(GL_TEXTURE_2D, card.tex);
        fx_set1f(prog, "uClass", card.tree ? 0.247f : 0.0f);
        glBegin(GL_QUADS);
        glTexCoord2f(card.uv[0], card.uv[1]); glVertex3fv(card.v[0]);
        glTexCoord2f(card.uv[2], card.uv[1]); glVertex3fv(card.v[1]);
        glTexCoord2f(card.uv[2], card.uv[3]); glVertex3fv(card.v[2]);
        glTexCoord2f(card.uv[0], card.uv[3]); glVertex3fv(card.v[3]);
        glEnd();
    }
    fx_glUseProgram((GLuint)was);
    glPopAttrib();
}
