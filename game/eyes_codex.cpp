/* eyes_codex.cpp -- the unit database, cards and briefings.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- verdict_mod.h ---------- */

GLuint g_vrdWin = 0, g_vrdLose = 0;
int    g_vrdW = 0, g_vrdH = 0;
int    g_vrdUW = 0, g_vrdUH = 0;
bool   g_vrdHave = false;

/* Call with a live GL context: it uploads textures. */
bool verdict_load(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "verdict: no banner pack at %s (run game/bake_verdict.py); "
                        "falling back to sidebar-font text\n", path);
        return false;
    }
    char magic[8];
    unsigned ver = 0, count = 0;
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "CNC3DVRD", 8) != 0 ||
        fread(&ver, 4, 1, f) != 1 || ver != 1 ||
        fread(&count, 4, 1, f) != 1 || count < 1 || count > 8) {
        fprintf(stderr, "verdict: %s is not a CNC3DVRD v1 pack; falling back to text\n",
                path);
        fclose(f);
        return false;
    }
    for (unsigned i = 0; i < count; i++) {
        char name[9]; memset(name, 0, sizeof name);
        unsigned w = 0, h = 0, uw = 0, uh = 0;
        if (fread(name, 1, 8, f) != 8 ||
            fread(&w, 4, 1, f) != 1 || fread(&h, 4, 1, f) != 1 ||
            fread(&uw, 4, 1, f) != 1 || fread(&uh, 4, 1, f) != 1 ||
            w < 1 || w > 1024 || h < 1 || h > 1024 || uw > w || uh > h) {
            fprintf(stderr, "verdict: %s record %u header unreadable\n", path, i);
            fclose(f);
            return false;
        }
        std::vector<unsigned char> px((size_t)w * h * 4);
        if (fread(&px[0], 1, px.size(), f) != px.size()) {
            fprintf(stderr, "verdict: %s record %s truncated\n", path, name);
            fclose(f);
            return false;
        }
        GLuint* slot = !strcmp(name, "MACCOMP") ? &g_vrdWin
                     : !strcmp(name, "MFAILED") ? &g_vrdLose
                     : NULL;
        if (!slot)
            continue;                       /* a localised pair, or a future record */
        glGenTextures(1, slot);
        glBindTexture(GL_TEXTURE_2D, *slot);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        /* NOT registered: UI art is never bilinear. See fx_filter.h. */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (int)w, (int)h, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
        g_vrdW = (int)w;  g_vrdH = (int)h;
        g_vrdUW = (int)uw; g_vrdUH = (int)uh;
    }
    fclose(f);
    g_vrdHave = (g_vrdWin != 0 && g_vrdLose != 0);
    if (g_vrdHave)
        fprintf(stderr, "verdict: %s: MACCOMP and MFAILED, %dx%d used of %dx%d "
                        "(the cartridge's own banners)\n",
                path, g_vrdUW, g_vrdUH, g_vrdW, g_vrdH);
    else
        fprintf(stderr, "verdict: %s carries no MACCOMP/MFAILED pair; falling back to "
                        "sidebar-font text\n", path);
    return g_vrdHave;
}

/* Draws the console's whole announcement: the black plate over EVERYTHING (battlefield
   and sidebar alike, which is what the cartridge's two BLACK.IMG widgets do) and the
   banner centred on it. Returns false when there is no pack, so the caller can fall back
   loudly. The caller wraps this in begin_overlay/end_overlay. */
bool verdict_draw(int fbw, int fbh, int win)
{
    if (!g_vrdHave)
        return false;

    /* The two BLACK.IMG plates, as one quad. */
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glColor4f(0.0f, 0.0f, 0.0f, 1.0f);
    glBegin(GL_QUADS);
    glVertex2f(0.0f,        0.0f);
    glVertex2f((float)fbw,  0.0f);
    glVertex2f((float)fbw, (float)fbh);
    glVertex2f(0.0f,       (float)fbh);
    glEnd();

    /* The banner. The console's screen is 320x240 and the widget's top-left is (60,99);
       we letterbox that space into the framebuffer at an INTEGER scale so the art stays
       pixel-exact. The banner's own width is 200*n where n = *RAM 0x800971F4, a word no
       code in the ROM ever writes, so n is taken as 1 -- and the placement is CENTRED
       either way, since the ROM computes x = (640 - 200*n) >> 1. */
    int s = (int)floorf(fminf((float)fbw / 320.0f, (float)fbh / 240.0f));
    if (s < 1) s = 1;
    const float ox = floorf(((float)fbw - 320.0f * (float)s) * 0.5f);
    const float oy = floorf(((float)fbh - 240.0f * (float)s) * 0.5f);
    const float x0 = ox + 60.0f * (float)s;
    const float y0 = oy + 99.0f * (float)s;
    const float x1 = x0 + (float)g_vrdUW * (float)s;
    const float y1 = y0 + (float)g_vrdUH * (float)s;
    const float u1 = (float)g_vrdUW / (float)g_vrdW;
    const float v1 = (float)g_vrdUH / (float)g_vrdH;

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, win ? g_vrdWin : g_vrdLose);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex2f(x0, y0);
    glTexCoord2f(u1,   0.0f); glVertex2f(x1, y0);
    glTexCoord2f(u1,   v1);   glVertex2f(x1, y1);
    glTexCoord2f(0.0f, v1);   glVertex2f(x0, y1);
    glEnd();
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    return true;
}

/* ---------- brief_mod.h ---------- */

char g_briefText[BRIEF_TEXT_MAX];
char g_briefMovie[16];
char g_actionMovie[16];
char g_scenTheme[24];
char g_briefFrom[32];

/* Trailing blanks and the CR a DOS file carries. Leading blanks too, as INIClass's
   loader trims both ends of every value (ini.cpp strtrim). */
void brief_trim(char* s)
{
    size_t n = strlen(s);
    char* p = s;
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n'))
        s[--n] = 0;
    while (*p == ' ' || *p == '\t') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
}

/* Get_TextBlock over an INI held in memory: find [section], then append every
   "key=value" line of it, in file order, with one space between values, until the
   next section or the buffer is full. Returns the number of characters written. */
int brief_text_block(const char* ini, size_t len, const char* section,
                            char* out, int cap)
{
    size_t i = 0;
    int in = 0, total = 0;
    char want[40];
    out[0] = 0;
    if (cap <= 1) return 0;
    snprintf(want, sizeof want, "[%s]", section);
    while (i < len) {
        char line[512];
        size_t n = 0;
        while (i < len && ini[i] != '\n' && n < sizeof line - 1) line[n++] = ini[i++];
        while (i < len && ini[i] != '\n') i++;       /* an over-long line is cut */
        if (i < len) i++;
        line[n] = 0;
        brief_trim(line);
        if (line[0] == '[') {
            if (in) break;                            /* the block has ended */
            /* section names compare case-insensitively, as INIClass does */
            {
                size_t k;
                int same = 1;
                for (k = 0; want[k] || line[k]; k++)
                    if (tolower((unsigned char)want[k]) != tolower((unsigned char)line[k])) {
                        same = 0;
                        break;
                    }
                in = same;
            }
            continue;
        }
        if (!in || !line[0] || line[0] == ';') continue;
        {
            const char* eq = strchr(line, '=');
            const char* val;
            char v[512];
            int vl;
            if (!eq) continue;
            val = eq + 1;
            snprintf(v, sizeof v, "%s", val);
            brief_trim(v);
            vl = (int)strlen(v);
            if (total > 0 && total + 1 < cap) { out[total++] = ' '; out[total] = 0; }
            if (vl > cap - 1 - total) vl = cap - 1 - total;
            if (vl <= 0) break;
            memcpy(out + total, v, (size_t)vl);
            total += vl;
            out[total] = 0;
            if (total >= cap - 1) break;
        }
    }
    return total;
}

/* One [Basic] key, or "" when it is not there. */
void brief_basic_key(const char* ini, size_t len, const char* key, char* out, int cap)
{
    size_t i = 0;
    int in = 0;
    const size_t kl = strlen(key);
    out[0] = 0;
    while (i < len) {
        char line[512];
        size_t n = 0;
        while (i < len && ini[i] != '\n' && n < sizeof line - 1) line[n++] = ini[i++];
        while (i < len && ini[i] != '\n') i++;
        if (i < len) i++;
        line[n] = 0;
        brief_trim(line);
        if (line[0] == '[') {
            if (in) return;
            in = !strncasecmp(line, "[Basic]", 7);
            continue;
        }
        if (!in) continue;
        if (!strncasecmp(line, key, kl) && line[kl] == '=') {
            snprintf(out, (size_t)cap, "%s", line + kl + 1);
            brief_trim(out);
            return;
        }
    }
}

char* brief_slurp(const char* path, size_t* len)
{
    FILE* f = fopen(path, "rb");
    long n;
    char* buf;
    *len = 0;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0 || n > (1 << 20)) { fclose(f); return NULL; }
    buf = (char*)malloc((size_t)n + 1);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(buf); return NULL; }
    fclose(f);
    buf[n] = 0;
    *len = (size_t)n;
    return buf;
}

/* MISSION.INI out of GENERAL.MIX. The archive is looked for where the sound engine
   looks for its own: the folder asked for, then the places a play folder and a
   working tree keep it. The first GENERAL.MIX found is the one read. */
char* brief_mission_ini(const char* dosdata, size_t* len)
{
    static const char* const places[] = {
        NULL, "dosdata", "../dosdata", "data/dosdata", "../data/dosdata", "../../data/dosdata"
    };
    unsigned k;
    *len = 0;
    /* a language pack's briefings first (lang_mod.h): its MISSION.INI, loose */
    {
        char lp[700];
        if (lang_path("MISSION.INI", lp, sizeof lp)) {
            char* b = brief_slurp(lp, len);
            if (b) return b;
        }
    }
    for (k = 0; k < sizeof places / sizeof places[0]; k++) {
        const char* d = (k == 0) ? dosdata : places[k];
        char path[600], err[128];
        MixFile* mx;
        long off = 0, size = 0;
        char* buf;
        if (!d || !d[0]) continue;
        snprintf(path, sizeof path, "%s/GENERAL.MIX", d);
        mx = mixfile_open(path, err, sizeof err);
        if (!mx) continue;
        if (!mixfile_find(mx, "MISSION.INI", &off, &size) || size <= 0 || size > (1 << 20)) {
            mixfile_close(mx);
            return NULL;
        }
        buf = (char*)malloc((size_t)size + 1);
        if (!buf) { mixfile_close(mx); return NULL; }
        if (mixfile_read(mx, off, buf, (int)size) != (int)size) {
            free(buf);
            mixfile_close(mx);
            return NULL;
        }
        mixfile_close(mx);
        buf[size] = 0;
        *len = (size_t)size;
        return buf;
    }
    return NULL;
}

/* Read everything for one mission. `dir` is the mission folder (with or without its
   trailing separator), `scen` the scenario name, `dosdata` the sound archive folder
   the command line asked for (NULL for the default search). Prints one line saying
   where the text came from, or that there is none, because a Restate button that is
   greyed for a mission that has a briefing is a fault this line is the evidence for. */
void brief_load(const char* dir, const char* scen, const char* dosdata)
{
    char path[1024];
    size_t len = 0;
    char* ini;

    g_briefText[0] = 0;
    g_briefMovie[0] = 0;
    g_actionMovie[0] = 0;
    g_scenTheme[0] = 0;
    g_briefFrom[0] = 0;
    if (!scen || !scen[0]) return;

    snprintf(path, sizeof path, "%s%s%s.INI", dir ? dir : "",
             (dir && *dir && dir[strlen(dir) - 1] != '/') ? "/" : "", scen);
    /* IN ANOTHER LANGUAGE THE PACK'S BRIEFING COMES FIRST: a mission file's own [Briefing]
       block is English, and the language's MISSION.INI carries every campaign mission */
    if (lang_dir()) {
        char* mini = brief_mission_ini(dosdata, &len);
        if (mini) {
            /* (Red Alert's MISSION.INI names its blocks with the file's extension,
               [SCG01EA.INI], as its scenario.cpp asks for them) */
            char withExt[64];
            snprintf(withExt, sizeof withExt, "%s.INI", scen);
            if (brief_text_block(mini, len, scen, g_briefText, BRIEF_TEXT_MAX) > 0
                || brief_text_block(mini, len, withExt, g_briefText, BRIEF_TEXT_MAX) > 0)
                snprintf(g_briefFrom, sizeof g_briefFrom, "MISSION.INI");
            free(mini);
        }
    }
    ini = brief_slurp(path, &len);
    if (ini) {
        brief_basic_key(ini, len, "Brief", g_briefMovie, sizeof g_briefMovie);
        brief_basic_key(ini, len, "Action", g_actionMovie, sizeof g_actionMovie);
        brief_basic_key(ini, len, "Theme", g_scenTheme, sizeof g_scenTheme);
        if (!g_briefText[0] && brief_text_block(ini, len, "Briefing", g_briefText, BRIEF_TEXT_MAX) > 0)
            snprintf(g_briefFrom, sizeof g_briefFrom, "INI");
        free(ini);
    }
    if (!g_briefText[0]) {
        char* mini = brief_mission_ini(dosdata, &len);
        if (mini) {
            if (brief_text_block(mini, len, scen, g_briefText, BRIEF_TEXT_MAX) > 0)
                snprintf(g_briefFrom, sizeof g_briefFrom, "MISSION.INI");
            free(mini);
        }
    }
    /* "x" is how the INIs spell "no movie" */
    if (!strcmp(g_briefMovie, "x") || !strcmp(g_briefMovie, "X")) g_briefMovie[0] = 0;
    if (!strcmp(g_actionMovie, "x") || !strcmp(g_actionMovie, "X")) g_actionMovie[0] = 0;
    if (lang_dir() && g_briefText[0])
        printf("BRIEFLANG|%s|%s|%.70s\n", scen, g_langCode, g_briefText);
    printf("BRIEF|%s|from=%s|chars=%d|brief=%s|action=%s\n", scen,
           g_briefFrom[0] ? g_briefFrom : "none", (int)strlen(g_briefText),
           g_briefMovie[0] ? g_briefMovie : "-", g_actionMovie[0] ? g_actionMovie : "-");
    fflush(stdout);
}

/* Which movie Restate's Video button plays: goptions.cpp:377-381, the requirement if its
   file is there, otherwise the action movie. Returns "" when neither file exists,
   which is scenario.cpp:797-803's "no video button" case. */
const char* brief_video_name(void)
{
    static const char* const names[2] = { g_briefMovie, g_actionMovie };
    int k;
    for (k = 0; k < 2; k++) {
        char path[512];
        FILE* f;
        if (!names[k][0]) continue;
        snprintf(path, sizeof path, "dosdata/movies/%s.VQA", names[k]);
        f = fopen(path, "rb");
        if (f) { fclose(f); return names[k]; }
    }
    return "";
}

/* ---------- dosopt_gl.h ---------- */

DOPT_State g_optState;
bool       g_optOpen = false;
bool       g_optRedAlert = false;
bool       g_optEnhanced = false;
bool       g_optOnTitle = false;
GLuint     g_optTex = 0;
unsigned char g_optScreen[DOPT_SCREEN_W * DOPT_SCREEN_H];
unsigned char g_optRGBA[DOPT_SCREEN_W * DOPT_SCREEN_H * 4];
DB_Surface g_optSurf;
int g_optScale = 1, g_optX0 = 0, g_optY0 = 0;

/* Red Alert's title screen uses red controls over a dark radar grid. Keep the
   existing dialog geometry and hit boxes, but give its indexed pixels a Red
   Alert palette after rasterisation. This also makes the colour independent of
   the snow, temperate or interior mission palette used by the sidebar pack. */
void opt_ra_palette(void)
{
    int x, y;
    for (y = 0; y < DOPT_SCREEN_H; y++) for (x = 0; x < DOPT_SCREEN_W; x++) {
        const int i = y * DOPT_SCREEN_W + x;
        const unsigned char c = g_optScreen[i];
        unsigned char *rgb = g_optRGBA + i * 4;
        switch (c) {
        case DB_BLACK:
            rgb[0] = (x % 24 == 0 || y % 18 == 0) ? 39 : 16;
            rgb[1] = 0; rgb[2] = 2; break;
        case DOPT_GREEN_SHADOW:
            rgb[0] = 66; rgb[1] = 0; rgb[2] = 0; break;
        case DOPT_GREEN_BKGD:
            rgb[0] = 122; rgb[1] = 0; rgb[2] = 0; break;
        case DOPT_LIGHT_GREEN:
            rgb[0] = 205; rgb[1] = 18; rgb[2] = 9; break;
        case DOPT_BRIGHT_GREEN:
            rgb[0] = 247; rgb[1] = 67; rgb[2] = 28; break;
        case DOPT_CC_GREEN:
            rgb[0] = 225; rgb[1] = 169; rgb[2] = 69; break;
        case DOPT_TEXT_MEDIUM:
            rgb[0] = 220; rgb[1] = 37; rgb[2] = 20; break;
        case DOPT_TEXT_BRIGHT:
            rgb[0] = 255; rgb[1] = 244; rgb[2] = 221; break;
        case DB_PINK: /* disabled label, separate from the gold caption */
            rgb[0] = 133; rgb[1] = 42; rgb[2] = 33; break;
        case DOPT_DIS_FILL:
            rgb[0] = 51; rgb[1] = 9; rgb[2] = 8; break;
        case DOPT_DIS_HILITE:
            rgb[0] = 103; rgb[1] = 35; rgb[2] = 27; break;
        default: break;
        }
    }
}

/* One frame of the dialog over whatever the tactical view just drew. The mission
   underneath is still on the glass: the 1995 dialog was drawn over Map.Render()'s
   output too, in the mission's own palette, which is why this uses the sidebar's
   pack rather than the menu's. */
void opt_draw(int fbw, int fbh, int mouse_fx, int mouse_fy)
{
    if (!g_optOpen || !g_dbPack) return;
    g_optState.vis.drawable_w = fbw;
    g_optState.vis.drawable_h = fbh;
    /* The title shell draws in another translation unit and uploads its plate
       between visits. Its raw GL calls can replace the texture binding that our
       cache still associates with the cursor. Forget those answers before drawing
       this dialog, just as draw_frame does before returning from the shell. */
    gls_frame_begin();
    opt_layout(fbw, fbh);
    if (g_optEnhanced && em_available()) {
        em_title_mode(g_optOnTitle ? 1 : 0);
        em_options(&g_optState); em_viewport(fbw, fbh);
        int unused_x, unused_y; em_to_legacy(mouse_fx, mouse_fy, &unused_x, &unused_y);
        gls_foreign_begin("options dialog");
        em_draw(fbw, fbh, g_optOnTitle ? 2 : 0); g_optScale = em_density();
        gls_forget_foreign();   /* the dialog drew in another translation unit, unseen by the cache */
        return;
    }

    /* 1. rasterise. Index 0 is transparent, so the surface starts as all-transparent
          and only the dialog's own pixels end up opaque. */
    db_surface_init(&g_optSurf, DOPT_SCREEN_W, DOPT_SCREEN_H, g_optScreen);
    memset(g_optScreen, DB_TBLACK, sizeof(g_optScreen));
    dopt_draw(&g_optSurf, g_dbPack, &g_optState);
    /* NO cursor in here any more: the dialog used to rasterise its own DOS cursor
       into the plate while draw_frame's cursor pass also ran, and the two pointers
       (one at plate scale, one at framebuffer scale) were the reported "double cursor in
       the pause menu". The ONE cursor is the game's, drawn by the caller on top of
       this dialog (draw_cursor_top), as MOUSE_NORMAL, the way 1995 draws an arrow
       over a modal dialog. mouse_fx/fy stay in the signature: the hit test above
       still wants them. */
    (void)mouse_fx;
    (void)mouse_fy;

    /* 2. one conversion, with alpha: want_alpha makes index 0 come out fully
          transparent so the battlefield shows around the box. */
    db_surface_to_rgba(&g_optSurf, g_dbPack->pal8, g_optRGBA, 1);
    if (g_raModule || g_optRedAlert) opt_ra_palette();

    /* 3. one upload */
    if (!g_optTex) {
        std::vector<unsigned char> zero((size_t)OPT_TEX_POT * OPT_TEX_POT * 4, 0);
        glGenTextures(1, &g_optTex);
        glBindTexture(GL_TEXTURE_2D, g_optTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        /* NOT registered: UI art is never bilinear. See fx_filter.h. */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, OPT_TEX_POT, OPT_TEX_POT, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, &zero[0]);
    }
    glBindTexture(GL_TEXTURE_2D, g_optTex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, DOPT_SCREEN_W, DOPT_SCREEN_H,
                    GL_RGBA, GL_UNSIGNED_BYTE, g_optRGBA);

    /* 4. one quad */
    begin_overlay(fbw, fbh);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    {
        const float u1 = (float)DOPT_SCREEN_W / (float)OPT_TEX_POT;
        const float v1 = (float)DOPT_SCREEN_H / (float)OPT_TEX_POT;
        const float x0 = (float)g_optX0, y0 = (float)g_optY0;
        const float x1 = x0 + (float)(DOPT_SCREEN_W * g_optScale);
        const float y1 = y0 + (float)(DOPT_SCREEN_H * g_optScale);
        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, 0.0f); glVertex2f(x0, y0);
        glTexCoord2f(u1,   0.0f); glVertex2f(x1, y0);
        glTexCoord2f(u1,   v1);   glVertex2f(x1, y1);
        glTexCoord2f(0.0f, v1);   glVertex2f(x0, y1);
        glEnd();
    }
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    end_overlay();
}

/* ---------- codex_mod.h ---------- */

bool     g_cxOpen = false;
int      g_cxCat = 0;
int      g_cxSel[CODEX_CATS] = { 0, 0, 0, 0 };
int      g_cxTop[CODEX_CATS] = { 0, 0, 0, 0 };
unsigned g_cxHouse = CODEX_HOUSE_NOD;
int g_cxDetail = 0;
unsigned long g_cxFrame = 0;
bool     g_cxDirty = true;
int      g_cxSlideWas = 0;
int            g_cxW = 0, g_cxH = 0;
unsigned char* g_cxPx = NULL;
unsigned char* g_cxRGBA = NULL;
GLuint         g_cxTex = 0;
DB_Surface     g_cxSurf;
Logo3D g_cxLogos;
bool   g_cxLogosTried = false;
CodexLayout g_cxL;

int codex_current(void)
{
    int buf[CODEX_N];
    const int n = codex_rows(g_cxCat, buf, CODEX_N);
    if (n <= 0) return -1;
    int s = g_cxSel[g_cxCat];
    if (s < 0) s = 0;
    if (s >= n) s = n - 1;
    return buf[s];
}

const CodexBounds* codex_bounds(int mi)
{
    std::map<int, CodexBounds>::iterator it = g_cxBounds.find(mi);
    if (it != g_cxBounds.end()) return &it->second;
    if (mi < 0 || mi >= (int)g_pack.mesh.size()) return NULL;
    const std::vector<PackTri>& tris = g_pack.mesh[mi].tris;
    if (tris.empty()) return NULL;
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
    bool any = false;
    for (size_t t = 0; t < tris.size(); t++) {
        if (tris[t].mode == MODE_SHADOW) continue;
        any = true;
        for (int k = 0; k < 3; k++) {
            const PackVert& v = tris[t].v[k];
            const float p[3] = { v.x, v.y, v.z };
            for (int a = 0; a < 3; a++) {
                if (p[a] < lo[a]) lo[a] = p[a];
                if (p[a] > hi[a]) hi[a] = p[a];
            }
        }
    }
    if (!any) return NULL;
    CodexBounds b;
    b.cx = (lo[0] + hi[0]) * 0.5f * MODEL_SCALE;
    b.cy = (lo[1] + hi[1]) * 0.5f * MODEL_SCALE;
    b.cz = (lo[2] + hi[2]) * 0.5f * MODEL_SCALE;
    const float dx = (hi[0] - lo[0]) * MODEL_SCALE;
    const float dy = (hi[1] - lo[1]) * MODEL_SCALE;
    const float dz = (hi[2] - lo[2]) * MODEL_SCALE;
    b.dx = dx; b.dy = dy; b.dz = dz;
    b.r = sqrtf(dx * dx + dy * dy + dz * dz) * 0.5f;
    if (b.r < 0.01f) b.r = 0.01f;
    g_cxBounds[mi] = b;
    return &g_cxBounds[mi];
}

int codex_mesh_for(const char* code)
{
    if (g_fx.enabled) return codex_enhanced_mesh(code);
    std::map<std::string, PackType>::iterator it = g_pack.type.find(code);
    if (it == g_pack.type.end() || it->second.conf < 1) return -1;
    /* Under Enhanced a building with an approved fixed model turns on this page as the
       fixed model, the same one the map draws; the turntable is where the cartridge's
       missing north sides show most. */
    return n64fix_codex_mesh(it->second.mesh);
}

void codex_layout(int fbw, int fbh)
{
    int sc = fbw / CODEX_PAGE_W;
    if (sc < 1) sc = 1;
    /* The page is ONE texture, so the logical size has a ceiling as well as a target. */
    while (fbw / sc > CODEX_TEX_POT || fbh / sc > CODEX_TEX_POT) sc++;
    g_cxL.scale = sc;
    const int W = fbw / sc, H = fbh / sc;

    if (W != g_cxW || H != g_cxH) {
        g_cxW = W; g_cxH = H;
        delete[] g_cxPx;   g_cxPx   = new unsigned char[(size_t)W * H];
        delete[] g_cxRGBA; g_cxRGBA = new unsigned char[(size_t)W * H * 4];
        g_cxDirty = true;
    }

    /* THE WHOLE PAGE IS ONE DIALOG BOX, the way the Options screen is one dialog box.
       It starts BELOW the tab strip and is inset from the window edges so the green
       border reads as a border and not as a screen edge.

       THE STRIP'S HEIGHT IS MEASURED, NOT ASSUMED. It is drawn at the HUD's scale and
       this page at its own, and the two are not the same number -- so `H6_TAB_H + 2`
       page pixels is the strip's height only by accident. Where they diverged the page's
       top edge rode UP behind the OPTIONS and DATABASE plates, with the green border and
       the faction emblem passing underneath them. Convert the strip's real framebuffer
       height into this page's pixels and round UP, so the box clears it whatever the two
       scales are doing. */
    g_cxL.stripFb = (int)((float)H6_TAB_H * g_h6Scale + 0.5f);
    const int top = (g_cxL.stripFb + sc - 1) / sc + 2;
    g_cxL.boxX = 4;
    g_cxL.boxY = top;
    g_cxL.boxW = W - 8;
    g_cxL.boxH = H - top - 4;

    /* The caption band: goptions.cpp puts the text at CAPTION_Y and rules it at
       CAPTION_Y + font height + spacing, and the two filigrees sit on row 11. Twenty
       rows clears all three. */
    const int capH = 26;

    /* The emblems sit in the caption band, INBOARD of the dialog's own two filigrees
       rather than on top of them. dopt_style_caption puts those at box x+12 and
       x+w-14; on a full-screen box that leaves a couple of hundred clear pixels each
       side of the centred caption, which is where these go. Placed over them, the GDI
       coin simply ate the left filigree. */
    const int emb = 36;
    g_cxL.embX = g_cxL.boxX + 32;   g_cxL.embY = g_cxL.boxY + 1;
    g_cxL.embW = emb;               g_cxL.embH = emb;
    g_cxL.evaW = emb * 2;           g_cxL.evaH = emb;
    g_cxL.evaX = g_cxL.boxX + g_cxL.boxW - 32 - g_cxL.evaW;
    g_cxL.evaY = g_cxL.boxY + 1;

    g_cxL.catY   = g_cxL.boxY + capH + 12;
    g_cxL.catH   = 13;
    g_cxL.catGap = 3;
    g_cxL.catW   = (g_cxL.boxW - 12 - g_cxL.catGap * (CODEX_CATS - 1)) / CODEX_CATS;

    const int bodyY = g_cxL.catY + g_cxL.catH + 5;
    const int bodyH = g_cxL.boxY + g_cxL.boxH - bodyY - 5;

    g_cxL.listX = g_cxL.boxX + 6;
    g_cxL.listY = bodyY;
    g_cxL.listW = 138;
    g_cxL.listH = bodyH;
    g_cxL.rowH  = 10;
    g_cxL.rows  = (g_cxL.listH - 6) / g_cxL.rowH;
    if (g_cxL.rows < 1) g_cxL.rows = 1;

    g_cxL.detX = g_cxL.listX + g_cxL.listW + 5;
    g_cxL.detY = bodyY;
    g_cxL.detW = g_cxL.boxX + g_cxL.boxW - g_cxL.detX - 6;
    g_cxL.detH = bodyH;

    g_cxL.viewX = g_cxL.detX + 4;
    g_cxL.viewY = g_cxL.detY + 4;
    g_cxL.viewW = g_cxL.detW * 42 / 100;
    /* The well takes the room the stats do not. The stats are four gauge rows, a gap and
       up to three two-line relation rows -- about 125 page pixels at their worst -- and
       what is left goes to the model, which is the thing worth looking at. */
    g_cxL.viewH = g_cxL.detH * 56 / 100;
    if (g_cxL.viewH > g_cxL.detH - 125) g_cxL.viewH = g_cxL.detH - 125;
    if (g_cxL.viewH < 60) g_cxL.viewH = 60;
}

/* Word wrap in the FONT'S OWN METRICS, so a line breaks where the game would break it
   rather than where a guess at character width would. */
int codex_wrap_print(DB_Surface* s, const DB_Font* f, const char* text,
                            int x, int y, int maxw, int lineh, int maxlines,
                            const unsigned char* fp)
{
    char line[256];
    int lines = 0;
    const char* p = text;
    while (*p && lines < maxlines) {
        int n = 0, lastSpace = -1;
        while (p[n] && n < (int)sizeof(line) - 1) {
            line[n] = p[n];
            line[n + 1] = 0;
            if (p[n] == ' ') lastSpace = n;
            if (db_string_width(f, line, DB_FONT6_XSPACING) > maxw) {
                if (lastSpace > 0) n = lastSpace;
                break;
            }
            n++;
        }
        memcpy(line, p, (size_t)n);
        line[n] = 0;
        db_print(s, f, line, x, y + lines * lineh, fp, DB_FONT6_XSPACING);
        lines++;
        p += n;
        while (*p == ' ') p++;
    }
    return lines * lineh;
}

/* A label in the medium green with its value in the bright one, which is the pairing
   every row of the Game Controls page uses. */
void codex_stat(DB_Surface* s, const DB_Font* f,
                       const unsigned char* fpDim, const unsigned char* fpLit,
                       int x, int y, int labw, int barw,
                       const char* label, int value, int maxv, int invert,
                       const char* unit)
{
    db_print(s, f, label, x, y, fpDim, DB_FONT6_XSPACING);
    if (value < 0) {
        db_print(s, f, "--", x + labw, y, fpDim, DB_FONT6_XSPACING);
        return;
    }
    float frac = (maxv > 0) ? (float)value / (float)maxv : 0.0f;
    /* ATTACK SPEED READS BACKWARDS. The engine's number is the tick DELAY between shots,
       so a small figure is a fast weapon; the gauge is drawn from its complement so a
       long bar means fast, and the printed figure stays the engine's own. */
    if (invert) frac = 1.0f - frac;
    codex_bar(s, x + labw, y - 1, barw, 8, frac);
    char buf[32];
    snprintf(buf, sizeof buf, "%d%s", value, unit ? unit : "");
    db_print(s, f, buf, x + labw + barw + 4, y, fpLit, DB_FONT6_XSPACING);
}

void codex_raster(void)
{
    if (!g_dbPack || !g_cxPx) return;
    /* GRAD6FNT, which is the ONLY font any of these screens prints with: dosopt.c asks
       for it ten times and for nothing else. */
    const DB_Font* f = db_font(g_dbPack, "GRAD6FNT");
    if (!f) return;

    DB_Surface* s = &g_cxSurf;
    db_surface_init(s, g_cxW, g_cxH, g_cxPx);
    /* Index 0 is transparent, so outside the box the darkened battlefield shows through
       exactly as it does around the pause dialog. */
    memset(g_cxPx, DB_TBLACK, (size_t)g_cxW * g_cxH);

    unsigned char fpDim[16], fpLit[16], fpOff[16];
    db_font_palette_grad(fpDim, DOPT_TEXT_MEDIUM, DB_TBLACK);
    db_font_palette_grad(fpLit, DOPT_TEXT_BRIGHT, DB_TBLACK);
    /* The disabled ramp, taken the way dopt_draw_button takes it: every nibble class
       above 3 flattened onto one ungraded green. */
    {
        int i;
        for (i = 0; i < 16; i++) fpOff[i] = (i >= 4) ? DOPT_TEXT_DISABLED : DB_TBLACK;
    }

    /* ---- the page, as one dialog box with its filigreed caption ---- */
    dopt_style_dialog(s, g_cxL.boxX, g_cxL.boxY, g_cxL.boxW, g_cxL.boxH);
    dopt_style_caption(s, g_dbPack, "Database", g_cxL.boxX, g_cxL.boxY, g_cxL.boxW);
    {
        const char* sub = (g_cxHouse == CODEX_HOUSE_NOD)
                        ? "Brotherhood of Nod Field Archive"
                        : "Global Defense Initiative Field Archive";
        const int w = db_string_width(f, sub, DB_FONT6_XSPACING);
        db_print(s, f, sub, g_cxL.boxX + (g_cxL.boxW - w) / 2, g_cxL.boxY + 22,
                 fpDim, DB_FONT6_XSPACING);
    }

    /* ---- the horizontal axis, as green button plates ---- */
    for (int i = 0; i < CODEX_CATS; i++) {
        const int x = g_cxL.boxX + 6 + i * (g_cxL.catW + g_cxL.catGap);
        const int on = (i == g_cxCat);
        dopt_style_plate(s, x, g_cxL.catY, g_cxL.catW, g_cxL.catH, on, 0);
        const char* label = CODEX_CAT_NAME[i];
        const int w = db_string_width(f, label, DB_FONT6_XSPACING);
        db_print(s, f, label, x + (g_cxL.catW - w) / 2, g_cxL.catY + 2,
                 on ? fpLit : fpDim, DB_FONT6_XSPACING);
    }

    /* ---- the vertical axis ---- */
    dopt_style_dialog(s, g_cxL.listX, g_cxL.listY, g_cxL.listW, g_cxL.listH);
    {
        int buf[CODEX_N];
        const int n = codex_rows(g_cxCat, buf, CODEX_N);
        int sel = g_cxSel[g_cxCat];
        if (sel >= n) sel = n > 0 ? n - 1 : 0;
        int top = g_cxTop[g_cxCat];
        if (sel < top) top = sel;
        if (sel >= top + g_cxL.rows) top = sel - g_cxL.rows + 1;
        if (top > n - g_cxL.rows) top = n - g_cxL.rows;
        if (top < 0) top = 0;
        g_cxTop[g_cxCat] = top;
        g_cxSel[g_cxCat] = sel;

        /* CLIPPED TO THE BOX. "Communications Center" and "Advanced Com. Center" are
           longer than any list column this page can afford, and db_print does not
           truncate -- it printed them straight out through the green border and across
           the model. The clip is the engine's own, and it is reset immediately after. */
        db_clip(s, g_cxL.listX + 2, g_cxL.listY + 1,
                g_cxL.listX + g_cxL.listW - 5, g_cxL.listY + g_cxL.listH - 2);
        for (int i = 0; i < g_cxL.rows && top + i < n; i++) {
            const CodexRow* r = &CODEX[buf[top + i]];
            const int y = g_cxL.listY + 4 + i * g_cxL.rowH;
            const int on = (top + i == sel);
            /* The sound-track list's own selected row: filled with the button plate's
               background green, no border, and the text steps up to bright. */
            if (on)
                db_fill_rect(s, g_cxL.listX + 2, y - 1,
                             g_cxL.listX + g_cxL.listW - 3, y + g_cxL.rowH - 3,
                             DOPT_GREEN_BKGD);
            /* TRUNCATED WITH TWO DOTS, not sliced by the clip. The clip is still set
               (a stray glyph must never reach the border) but "Mobile Construction Ya"
               reads as a bug where "Mobile Construction.." reads as a long name. Same
               device edit_font.h's ef_text_fit uses. */
            char nm[64];
            snprintf(nm, sizeof nm, "%s", r->name);
            const int room = g_cxL.listW - 10;
            if (db_string_width(f, nm, DB_FONT6_XSPACING) > room) {
                size_t k = strlen(nm);
                while (k > 2) {
                    nm[--k] = 0;
                    char probe[68];
                    snprintf(probe, sizeof probe, "%s..", nm);
                    if (db_string_width(f, probe, DB_FONT6_XSPACING) <= room) {
                        snprintf(nm, sizeof nm, "%s..", probe[0] ? nm : "");
                        break;
                    }
                }
            }
            db_print(s, f, nm, g_cxL.listX + 5, y, on ? fpLit : fpDim,
                     DB_FONT6_XSPACING);
        }
        db_clip_reset(s);
        /* The scroll thumb, so a list that runs past the box says so. */
        if (n > g_cxL.rows) {
            const int track = g_cxL.listH - 8;
            const int th = track * g_cxL.rows / n;
            const int ty = g_cxL.listY + 4 + track * top / n;
            db_fill_rect(s, g_cxL.listX + g_cxL.listW - 4, ty,
                         g_cxL.listX + g_cxL.listW - 3, ty + (th > 2 ? th : 2),
                         DOPT_BRIGHT_GREEN);
        }
    }

    /* ---- the entry ---- */
    const int ci = codex_current();
    dopt_style_dialog(s, g_cxL.detX, g_cxL.detY, g_cxL.detW, g_cxL.detH);
    if (ci < 0) return;
    const CodexRow* r = &CODEX[ci];

    /* the viewport well, framed the same way. The model is drawn over this in GL. */
    dopt_style_dialog(s, g_cxL.viewX, g_cxL.viewY, g_cxL.viewW, g_cxL.viewH);

    const int tx = g_cxL.viewX + g_cxL.viewW + 8;
    const int tw = g_cxL.detX + g_cxL.detW - 6 - tx;

    db_print(s, f, r->name, tx, g_cxL.detY + 6, fpLit, DB_FONT6_XSPACING);
    {
        char line[96];
        if (r->cost >= 0) snprintf(line, sizeof line, "%s   $%d", r->code, r->cost);
        else              snprintf(line, sizeof line, "%s", r->code);
        db_print(s, f, line, tx, g_cxL.detY + 16, fpDim, DB_FONT6_XSPACING);
        db_line_h(s, tx, tx + tw, g_cxL.detY + 26, DOPT_GREEN_SHADOW);
    }
    {
        const int used = codex_wrap_print(s, f, r->brief, tx, g_cxL.detY + 30, tw, 9, 8,
                                          fpDim);
        /* RANGE IS NOT A GAUGE. Every other stat is a quantity to compare; range is a
           distance in cells and the player reads it against the map. */
        int dy = g_cxL.detY + 30 + used + 6;
        char line[96];
        if (r->range256 > 0) {
            snprintf(line, sizeof line, "Range");
            db_print(s, f, line, tx, dy, fpDim, DB_FONT6_XSPACING);
            snprintf(line, sizeof line, "%.1f cells", r->range256 / 256.0f);
            db_print(s, f, line, tx + 46, dy, fpLit, DB_FONT6_XSPACING);
            dy += 10;
        }
        if (r->armour && r->armour[0]) {
            db_print(s, f, "Armour", tx, dy, fpDim, DB_FONT6_XSPACING);
            db_print(s, f, r->armour, tx + 46, dy, fpLit, DB_FONT6_XSPACING);
        }
    }

    /* ---- the stats, under the well and running the panel's full width ---- */
    int y = g_cxL.viewY + g_cxL.viewH + 8;
    const int sx = g_cxL.detX + 6;
    /* 80, not the 66 the 6POINT layout used: GRAD6FNT is a wider face and "Attack Speed"
       ran under its own gauge at 66. Measured against the longest label on the page. */
    const int labw = 80;
    const int barw = 74;
    codex_stat(s, f, fpDim, fpLit, sx, y, labw, barw, "Hit Points",
               r->hitpoints, CODEX_MAX_HP, 0, "");
    y += 11;
    codex_stat(s, f, fpDim, fpLit, sx, y, labw, barw, "Damage",
               r->damage, CODEX_MAX_DAMAGE, 0, "");
    y += 11;
    codex_stat(s, f, fpDim, fpLit, sx, y, labw, barw, "Speed",
               r->speed, CODEX_MAX_SPEED, 0, " mph");
    y += 11;
    codex_stat(s, f, fpDim, fpLit, sx, y, labw, barw, "Attack Speed",
               r->rof, CODEX_MAX_ROF, 1, " ticks");
    y += 15;

    const int relw = g_cxL.detW - 12 - labw;
    struct { const char* label; const char* text; } REL[3] = {
        { "Strong vs", r->strong },
        { "Weak vs",   r->weak },
        { "Unlocks",   r->unlocks },
    };
    for (int i = 0; i < 3; i++) {
        const int any = REL[i].text && REL[i].text[0];
        if (!any && i == 2) continue;            /* nothing unlocks: say nothing */
        if (y + 9 > g_cxL.detY + g_cxL.detH - 6) break;
        db_print(s, f, REL[i].label, sx, y, fpDim, DB_FONT6_XSPACING);
        y += codex_wrap_print(s, f, any ? REL[i].text : "nothing in the table",
                              sx + labw, y, relw, 9, 2, any ? fpLit : fpOff);
        y += 2;
    }
}

/* Frame one mesh in its own GL viewport. draw_mesh works in world space and stands the
   model on terrain_y under its anchor, so the ylift here cancels that ground back out
   and the model sits at the origin whatever map is loaded underneath. Everything the
   world pass leaves set -- the shadow flag, the tint, the alpha -- is off; the model is
   drawn exactly the way the battlefield draws it, which is the point. */
void codex_draw_model(int mi, int fx, int fy, int fw, int fh, int fbh,
                             float yaw, int house, int m3)
{
    CodexBounds authored;
    const CodexBounds* b = codex_bounds(mi);
    if (m3 >= 0) {
        M3Model& m = g_m3[m3];
        float lo[3]={1e30f,1e30f,1e30f},hi[3]={-1e30f,-1e30f,-1e30f};
        if(!m.bone.empty())m3_pose(m,m3_clip(m,"idle"),0);
        const float *p=m.drawPosed?m.drawPosed:!m.posed.empty()?m.posed.data():m.vert.data();
        const int stride=m.drawPosed?6:8;
        for(size_t i=0;i<m.vert.size()/8;i++)for(int a=0;a<3;a++){
            float value=p[i*stride+a]*MODEL_SCALE;lo[a]=std::min(lo[a],value);hi[a]=std::max(hi[a],value);
        }
        authored.cx=(lo[0]+hi[0])/2;authored.cy=(lo[1]+hi[1])/2;authored.cz=(lo[2]+hi[2])/2;
        authored.dx=hi[0]-lo[0];authored.dy=hi[1]-lo[1];authored.dz=hi[2]-lo[2];
        authored.r=std::max(.01f,sqrtf(authored.dx*authored.dx+authored.dy*authored.dy+authored.dz*authored.dz)/2);
        b=&authored;
    }
    if (!b || fw < 4 || fh < 4) return;

    glViewport(fx, fbh - (fy + fh), fw, fh);
    glScissor(fx, fbh - (fy + fh), fw, fh);
    glEnable(GL_SCISSOR_TEST);
    glClear(GL_DEPTH_BUFFER_BIT);

    const float asp = (float)fw / (float)fh;
    const float fov = 0.62f;
    /* FIT THE BOX, NOT ITS BOUNDING SPHERE. A sphere around a squat building is mostly
       air, so framing by its radius leaves a Power Plant sitting in the middle of an
       empty well. The horizontal extent used is the DIAGONAL, because the camera orbits
       and a long building must still fit when it is side on; the vertical is the height
       plus what the camera's own pitch adds to it. 1.12 is the margin. */
    const float halfW = sqrtf(b->dx * b->dx + b->dz * b->dz) * 0.5f;
    const float pitch = 0.42f;
    const float halfH = b->dy * 0.5f * cosf(pitch) + halfW * sinf(pitch);
    float need = halfH;
    if (halfW / asp > need) need = halfW / asp;
    const float d = (need / tanf(fov * 0.5f)) * 1.22f;
    const float znear = b->r * 0.05f, zfar = d + b->r * 8.0f;
    const float f = 1.0f / tanf(fov * 0.5f);
    const float proj[16] = {
        f / asp, 0, 0, 0,
        0, f, 0, 0,
        0, 0, (zfar + znear) / (znear - zfar), -1,
        0, 0, 2.0f * zfar * znear / (znear - zfar), 0
    };

    /* THE CAMERA ORBITS, THE MODEL DOES NOT TURN. Spinning it through draw_mesh's own
       `face` was the first try and it is wrong for a structure: a building's anchor is a
       corner of its footprint, not its middle, so the model swings round the room
       instead of turning on the spot. An orbiting camera is centred on the bounding box
       and behaves the same for a rifleman, a tank and a Temple. */
    /* The model is MOVED so its box centre lands on the origin, rather than the camera
       being aimed at wherever the centre happens to be. draw_mesh's cx/cz/ylift are a
       translation and this is what they are for; aiming instead works out the same for a
       static mesh and stops working the moment anything rotates. */
    const float ground = terrain_y(0.0f, 0.0f);
    if(m3>=0&&!g_m3[m3].bone.empty())yaw+=(float)M_PI;
    const float ex = d * cosf(pitch) * sinf(yaw);
    const float ey = d * sinf(pitch);
    const float ez = d * cosf(pitch) * cosf(yaw);
    float zx = ex, zy = ey, zz = ez;
    float L = sqrtf(zx * zx + zy * zy + zz * zz); if (L <= 0.0f) L = 1.0f;
    zx /= L; zy /= L; zz /= L;
    /* x = cross(up, z) with up = (0,1,0) is (zz, 0, -zx). Writing it with the signs the
       other way round flips the basis and turns the picture through 180 degrees, which
       reads as a model that is upside down for no reason a reader could see. */
    float xx = zz, xy = 0.0f, xz = -zx;
    L = sqrtf(xx * xx + xz * xz); if (L <= 0.0f) L = 1.0f;
    xx /= L; xz /= L;
    const float yx = zy * xz - zz * xy;
    const float yy = zz * xx - zx * xz;
    const float yz = zx * xy - zy * xx;
    const float view[16] = {
        xx, yx, zx, 0,
        xy, yy, zy, 0,
        xz, yz, zz, 0,
        -(xx * ex + xy * ey + xz * ez),
        -(yx * ex + yy * ey + yz * ez),
        -(zx * ex + zy * ey + zz * ez), 1
    };

    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadMatrixf(proj);
    glMatrixMode(GL_MODELVIEW);  glPushMatrix(); glLoadMatrixf(view);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    /* THE SHROUD DOES NOT REACH INTO A REFERENCE BOOK, and this is the one line that
       stops the page being useless. draw_mesh subtracts the shroud envelope sampled at
       each vertex's WORLD position, and this draw stands the model at world (0,0) --
       a corner of the map that in a real mission is unexplored, so every vertex came
       back at zero and the model rendered as a black silhouette on a black plate. It
       looked like a lighting bug and it is a location bug. The cursor already opts out
       through this same flag; the codex is the second caller with the same reason.
       g_meshGroundPerVertex goes off with it: per-vertex ground is a terrain query, and
       sampling terrain across a model parked at the map corner warps it. */
    const bool shroudWas = g_meshNoShroud;
    const bool groundWas = g_meshGroundPerVertex;
    g_meshNoShroud = true;
    g_meshGroundPerVertex = false;

    const float ox = -b->cx, oz = -b->cz;
    const float lift = -ground - b->cy;
    if(m3>=0)codex_enhanced_draw_m3(m3,ox,-b->cy,oz,house);
    else {
    draw_mesh(mi, ox, oz, -1, MODE_OPAQUE, 0, 0.0f, house, 1.0f, lift);
    glEnable(GL_TEXTURE_2D);
    draw_mesh(mi, ox, oz, -1, MODE_CUTOUT, 0, 0.0f, house, 1.0f, lift);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    draw_mesh(mi, ox, oz, -1, MODE_XLU, 0, 0.0f, house, 1.0f, lift);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    }
    g_meshNoShroud = shroudWas;
    g_meshGroundPerVertex = groundWas;

    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW);  glPopMatrix();
    glDisable(GL_SCISSOR_TEST);
}

/* THE INFANTRY HAVE NO MESH, and that is the cartridge's doing rather than a gap in the
   bake: this project draws its infantry from the 1995 MS-DOS art (dosinfantry.pack), and
   the N64 billboards it replaced were billboards too. So an infantry entry gets a
   TURNTABLE OF THE EIGHT BAKED FACINGS instead of an orbit -- the same rotation, out of
   the art that exists, stepped in the engine's own facing order. */
bool codex_draw_infantry(const char* code, int px, int py, int pw, int ph,
                                int scale, float turn)
{
    std::map<std::string, DosInfType>::iterator ti = g_dosInfTypes.find(code);
    if (ti == g_dosInfTypes.end()) return false;
    const int hs = (g_cxHouse == CODEX_HOUSE_NOD) ? SPRH_NOD : SPRH_GDI;
    int si = ti->second.strip[hs][DA_STAND];
    if (si < 0) si = ti->second.strip[0][DA_STAND];
    if (si < 0) return false;
    const DosStrip& sp = g_dosStrips[si];

    int facenum = (int)turn % 8;
    if (facenum < 0) facenum += 8;
    int frame = facenum * sp.stages;
    if (frame >= sp.frames) frame = sp.frames - 1;

    const int gx = (frame % sp.cols) * sp.fw;
    const int gy = (frame / sp.cols) * sp.fh;
    const float u0 = (float)gx / (float)sp.texw, u1 = (float)(gx + sp.fw) / (float)sp.texw;
    const float v0 = (float)gy / (float)sp.texh, v1 = (float)(gy + sp.fh) / (float)sp.texh;

    /* Fit the frame in the well at a WHOLE-NUMBER magnification: a DOS sprite at 2.5x is
       a smeared DOS sprite. */
    int mag = ph * 3 / (4 * (sp.fh > 0 ? sp.fh : 1));
    if (mag < 1) mag = 1;
    if (mag > 7) mag = 7;   /* past seven a 20-pixel man is a mosaic, not a soldier */
    const float w = (float)(sp.fw * mag * scale), h = (float)(sp.fh * mag * scale);
    const float x0 = (float)px + ((float)pw * scale - w) * 0.5f;
    const float y0 = (float)py + ((float)ph * scale - h) * 0.5f;

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, sp.gl);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glBegin(GL_QUADS);
    glTexCoord2f(u0, v0); glVertex2f(x0, y0);
    glTexCoord2f(u1, v0); glVertex2f(x0 + w, y0);
    glTexCoord2f(u1, v1); glVertex2f(x0 + w, y0 + h);
    glTexCoord2f(u0, v1); glVertex2f(x0, y0 + h);
    glEnd();
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
    return true;
}

void codex_logos_open(void)
{
    if (g_cxLogosTried) return;
    g_cxLogosTried = true;
    char err[256];
    if (logo3d_open(&g_cxLogos, "logos.pack", err, sizeof err)) return;
    /* Beside the BINARY, not just beside the working directory: a build started from a
       shortcut has a working directory somewhere else entirely. Same reasoning and same
       call as find_brain above. */
    char* base = SDL_GetBasePath();
    if (base) {
        char beside[1024];
        snprintf(beside, sizeof beside, "%slogos.pack", base);
        SDL_free(base);
        if (logo3d_open(&g_cxLogos, beside, err, sizeof err)) return;
    }
    fprintf(stderr, "codex: no logos.pack (%s); the emblems will be absent\n", err);
}

void codex_enhanced_page(int fbw,int fbh){
    const int ci=codex_current();if(ci<0)return;
    const CodexRow &r=CODEX[ci];int rows[CODEX_N];const char* names[CODEX_N];
    int n=codex_rows(g_cxCat,rows,CODEX_N),sel=g_cxSel[g_cxCat],top=g_cxTop[g_cxCat];
    if(sel<top)top=sel;if(sel>=top+8)top=sel-7;top=std::max(0,std::min(top,std::max(0,n-8)));g_cxTop[g_cxCat]=top;
    for(int i=0;i<n;i++)names[i]=CODEX[rows[i]].name;
    EM_Database st={};st.category=g_cxCat;st.house=g_cxHouse;st.selected=sel;st.top=top;st.count=n;st.detail=g_cxDetail;st.names=names;
    st.name=r.name;st.code=r.code;st.brief=r.brief;st.armour=r.armour;st.strong=r.strong;st.weak=r.weak;st.unlocks=r.unlocks;
    st.cost=r.cost;st.hp=r.hitpoints;st.damage=r.damage;st.speed=r.speed;st.rof=r.rof;st.range256=r.range256;
    int mi=codex_mesh_for(r.code),m3=codex_enhanced_m3(r.code);st.model_available=mi>=0||m3>=0;
    em_database(&st);em_viewport(fbw,fbh);em_pick(int(g_mouseScrC),int(g_mouseScrR));em_database(&st);
    gls_foreign_begin("codex dialog");em_draw(fbw,fbh,0);
    gls_forget_foreign();   /* the dialog drew in another translation unit, unseen by the cache */
    int x,y,w,h;if(st.model_available&&em_database_view(&x,&y,&w,&h)){
        glPushAttrib(GL_ALL_ATTRIB_BITS);
        codex_draw_model(mi,x,y,w,h,fbh,(getenv("OPENCNC3D_BACKGROUND")?.65f:float(SDL_GetTicks()%30000)*2.f*M_PI/30000.f+.65f),g_cxHouse==CODEX_HOUSE_NOD?0:1,m3);
        glPopAttrib();
    }
    g_cxL.scale=em_density();g_cxL.stripFb=int(H6_TAB_H*g_h6Scale+.5f);
    g_cxL.boxY=(fbh-636*g_cxL.scale)/2/g_cxL.scale;
}

void codex_draw(int fbw, int fbh)
{
    if (!g_cxOpen) return;
    if(codex_enhanced_ui()){codex_enhanced_page(fbw,fbh);return;}
    codex_layout(fbw, fbh);
    if (g_cxDirty) {
        codex_raster();
        g_cxDirty = false;
        if (!g_cxTex) {
            std::vector<unsigned char> zero((size_t)CODEX_TEX_POT * CODEX_TEX_POT * 4, 0);
            glGenTextures(1, &g_cxTex);
            glBindTexture(GL_TEXTURE_2D, g_cxTex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, CODEX_TEX_POT, CODEX_TEX_POT, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, &zero[0]);
        }
        db_surface_to_rgba(&g_cxSurf, g_dbPack->pal8, g_cxRGBA, 1);
        glBindTexture(GL_TEXTURE_2D, g_cxTex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, g_cxW, g_cxH,
                        GL_RGBA, GL_UNSIGNED_BYTE, g_cxRGBA);
    }
    if (!g_cxTex) return;

    const int sc = g_cxL.scale;
    const int top = g_cxL.boxY * sc;   /* the measured strip, in framebuffer pixels */

    begin_overlay(fbw, fbh);

    /* 1. THE WASH. The battlefield stays on the glass and goes dark under it, which is
       the whole reason this is a screen over the game and not a screen instead of it. */
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.0f, 0.0f, 0.02f, 0.78f);
    glBegin(GL_QUADS);
    glVertex2f(0.0f, (float)top);
    glVertex2f((float)fbw, (float)top);
    glVertex2f((float)fbw, (float)fbh);
    glVertex2f(0.0f, (float)fbh);
    glEnd();

    /* 2. the page */
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glBindTexture(GL_TEXTURE_2D, g_cxTex);
    {
        const float u1 = (float)g_cxW / (float)CODEX_TEX_POT;
        const float v1 = (float)g_cxH / (float)CODEX_TEX_POT;
        const float x1 = (float)(g_cxW * sc), y1 = (float)(g_cxH * sc);
        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, 0.0f); glVertex2f(0.0f, 0.0f);
        glTexCoord2f(u1, 0.0f);   glVertex2f(x1, 0.0f);
        glTexCoord2f(u1, v1);     glVertex2f(x1, y1);
        glTexCoord2f(0.0f, v1);   glVertex2f(0.0f, y1);
        glEnd();
    }
    glDisable(GL_TEXTURE_2D);

    /* 3. the selection's own picture, in the well the page left for it */
    const int ci = codex_current();
    /* One turn every twelve seconds at 60fps: slow enough to read a silhouette by, which
       is what the screen is for. */
    const float turn = (float)(g_cxFrame % 720) * (2.0f * (float)M_PI / 720.0f);
    if (ci >= 0) {
        const CodexRow* r = &CODEX[ci];
        const int mi = codex_mesh_for(r->code);
        if (mi >= 0) {
            end_overlay();
            /* INSET BY THE FRAME. The viewport is also the scissor, so a viewport the
               size of the well lets the model paint over the well's own green border --
               which read as a broken frame under the Hum-vee's nose. */
            codex_draw_model(mi, (g_cxL.viewX + 2) * sc, (g_cxL.viewY + 2) * sc,
                             (g_cxL.viewW - 4) * sc, (g_cxL.viewH - 4) * sc, fbh, turn,
                             (g_cxHouse == CODEX_HOUSE_NOD) ? 0 : 1);
            glViewport(0, 0, fbw, fbh);
            begin_overlay(fbw, fbh);
        } else if (g_dosinfOn) {
            codex_draw_infantry(r->code, g_cxL.viewX * sc, g_cxL.viewY * sc,
                                g_cxL.viewW, g_cxL.viewH, sc,
                                (float)(g_cxFrame / 45));
        }
    }
    end_overlay();

    /* 4. the two emblems. logo3d saves only some of the GL state it changes (its texture
       binding, texture environment, alpha function, current colour and matrix mode stay
       as it left them), and opening the pack uploads its textures, so the state cache
       forgets everything around both (gl_state_cache.h, gls_forget_foreign). */
    gls_foreign_begin("emblems");
    codex_logos_open();
    if (g_cxLogos.n > 0) {
        const int which = (g_cxHouse == CODEX_HOUSE_NOD) ? LOGO3D_NOD : LOGO3D_GDI;
        const float deg = (float)(g_cxFrame % 900) * (360.0f / 900.0f);
        logo3d_draw(&g_cxLogos, which, fbh,
                    g_cxL.embX * sc, g_cxL.embY * sc, g_cxL.embW * sc, g_cxL.embH * sc,
                    deg, 256, 0.0f, 0.0f, 1.0f, 1.0f, LOGO3D_TILT_DEFAULT);
        if (g_cxLogos.n > LOGO3D_EVA)
            logo3d_draw(&g_cxLogos, LOGO3D_EVA, fbh,
                        g_cxL.evaX * sc, g_cxL.evaY * sc,
                        g_cxL.evaW * sc, g_cxL.evaH * sc,
                        deg, 256, 0.0f, 0.0f, 1.0f, 1.0f, LOGO3D_TILT_DEFAULT);
    }
    gls_forget_foreign();   /* opened and drawn by another translation unit, unseen by the cache */
    glViewport(0, 0, fbw, fbh);
}

float  g_cxDuck = 1.0f;
int    g_cxCeilingSeen = -1;
float  g_cxDuckFrom = 1.0f;
float  g_cxDuckTo = 1.0f;
double g_cxDuckT0 = -1.0;
int    g_cxDuckApplied = -1;

void codex_duck_to(float target, double now_ms)
{
    if (target == g_cxDuckTo && g_cxDuckT0 >= 0.0) return;
    /* Retarget from WHERE IT IS, not from where the last fade began: reversing halfway
       must not jump. */
    g_cxDuckFrom = g_cxDuck;
    g_cxDuckTo = target;
    g_cxDuckT0 = now_ms;
}

void codex_audio_step(double now_ms)
{
    if (g_cxDuckT0 >= 0.0) {
        double t = (now_ms - g_cxDuckT0) / CODEX_DUCK_MS;
        if (t >= 1.0) { t = 1.0; g_cxDuckT0 = -1.0; }
        if (t < 0.0) t = 0.0;
        g_cxDuck = g_cxDuckFrom + (g_cxDuckTo - g_cxDuckFrom) * (float)t;
    } else if (g_cxDuck == g_cxDuckTo && g_cxDuckTo == 1.0f && g_cxDuckApplied < 0) {
        return;                        /* never touched the mixer, never will unasked */
    }
    if (!g_au) return;
    const int base = codex_music_ceiling();
    int v = (int)((float)base * g_cxDuck + 0.5f);
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    if (v == g_cxDuckApplied) return;
    g_cxDuckApplied = v;
    cnc_audio_set_music_volume(g_au, v);
}

void codex_open(void)
{
    if (g_cxOpen || !codex_available()) return;
    g_cxOpen = true;
    codex_set_house_from_player();
    g_cxBounds.clear();g_cxDetail=0;em_reset();
    /* FOLD THE DRAWER AWAY and remember where it was, so closing the screen gives the
       player back the sidebar they had rather than the one this decided they should
       have. The three plates are pinned to the window and stay. */
    g_cxSlideWas = g_h6SlideTarget;
    g_h6SlideTarget = eh_travel();
    g_cxDirty = true;
    codex_duck_to(CODEX_DUCK_TO, (double)SDL_GetTicks());
    printf("CODEX|open|house=%s|cat=%d|frame=%d\n",
           g_cxHouse == CODEX_HOUSE_NOD ? "NOD" : "GDI", g_cxCat, g_engineFrame);
    fflush(stdout);
}

void codex_close(void)
{
    if (!g_cxOpen) return;
    g_cxOpen = false;
    g_h6SlideTarget = g_cxSlideWas;
    codex_duck_to(1.0f, (double)SDL_GetTicks());
    printf("CODEX|close|frame=%d\n", g_engineFrame);
    fflush(stdout);
}

void codex_select(int cat, int sel)
{
    const int n = codex_count(cat);
    if (n <= 0) return;
    if (sel < 0) sel = 0;
    if (sel >= n) sel = n - 1;
    g_cxCat = cat;
    g_cxSel[cat] = sel;
    g_cxDirty = true;
    const int ci = codex_current();
    printf("CODEX|select|cat=%s|row=%d|code=%s\n", CODEX_CAT_NAME[cat], sel,
           ci >= 0 ? CODEX[ci].code : "-");
    fflush(stdout);
}

/* Returns true when the click belonged to this screen, which is EVERY click inside it
   below the tab strip: a modal that lets clicks fall through to the battlefield is a
   modal that gives orders while the player is reading. */
bool codex_click(float col, float row, int fbw, int fbh)
{
    if (!g_cxOpen) return false;
    if(codex_enhanced_ui()){
        if(row<H6_TAB_H*g_h6Scale)return false;
        int hit=em_pick(int(col),int(row));
        if(hit>=1000&&hit<1004)codex_select(hit-1000,g_cxSel[hit-1000]);
        else if(hit>=2000&&hit<2000+CODEX_N)codex_select(g_cxCat,hit-2000);
        else if(hit==3000||hit==3001)codex_select(g_cxCat,g_cxSel[g_cxCat]+(hit==3000?-8:8));
        else if(hit==4000||hit==4001){g_cxHouse=hit==4000?CODEX_HOUSE_GDI:CODEX_HOUSE_NOD;for(int i=0;i<CODEX_CATS;i++)g_cxSel[i]=g_cxTop[i]=0;}
        else if(hit>=5000&&hit<5004)g_cxDetail=hit-5000;
        else if(hit==6000)codex_close();
        return true;
    }
    codex_layout(fbw, fbh);
    const int sc = g_cxL.scale;
    const int x = (int)col / sc, y = (int)row / sc;
    /* The strip belongs to the sidebar, and its height is the MEASURED one for the same
       reason the box's top edge is: the two are drawn at different scales. */
    if ((int)row < g_cxL.stripFb) return false;

    for (int i = 0; i < CODEX_CATS; i++) {
        const int bx = g_cxL.boxX + 6 + i * (g_cxL.catW + g_cxL.catGap);
        if (x >= bx && x < bx + g_cxL.catW &&
            y >= g_cxL.catY && y < g_cxL.catY + g_cxL.catH) {
            codex_select(i, g_cxSel[i]);
            return true;
        }
    }
    if (x >= g_cxL.listX && x < g_cxL.listX + g_cxL.listW &&
        y >= g_cxL.listY && y < g_cxL.listY + g_cxL.listH) {
        const int i = (y - g_cxL.listY - 4) / g_cxL.rowH;
        if (i >= 0 && i < g_cxL.rows)
            codex_select(g_cxCat, g_cxTop[g_cxCat] + i);
        return true;
    }
    return true;
}

bool codex_key(int sym)
{
    if (!g_cxOpen) return false;
    switch (sym) {
    case SDLK_ESCAPE:
    case SDLK_RETURN:
        codex_close();
        return true;
    case SDLK_UP:
        codex_select(g_cxCat, g_cxSel[g_cxCat] - 1);
        return true;
    case SDLK_DOWN:
        codex_select(g_cxCat, g_cxSel[g_cxCat] + 1);
        return true;
    case SDLK_LEFT:
        codex_select((g_cxCat + CODEX_CATS - 1) % CODEX_CATS, 0);
        return true;
    case SDLK_RIGHT:
    case SDLK_TAB:
        codex_select((g_cxCat + 1) % CODEX_CATS, 0);
        return true;
    default:
        break;
    }
    /* Every other key is swallowed. A hotkey that builds a barracks while the player is
       reading about barracks is the bug this line exists to prevent. */
    return true;
}

/* ---------- unitcard_mod.h ---------- */

unsigned char g_ucBuf[H6_CARD_W * H6_CARD_H * 4];
GLuint        g_ucTex = 0;
int  g_ucMainKey = -1;
int  g_ucMiniKey[H6_CARD_MINIS];
int  g_ucMiniN = 0;
int  g_ucGroupCount[H6_CARD_TABS];
bool g_ucShownNow = false;

UcLayout uc_layout(int fbw, int fbh)
{
    UcLayout L;
    sb_layout(fbw, fbh);
    L.s = g_h6Scale;
    L.x0 = 0.0f;
    L.y0 = (float)fbh - (float)H6_CARD_H * L.s;
    return L;
}

/* What is under a point. `idx` is the tab slot (0..9, key 1..9 then 0) or the mini
   slot. Answers UC_NONE whenever the card is not on screen, so every caller can ask
   without first asking whether to ask. */
int uc_hit(float col, float row, int fbw, int fbh, int* idx)
{
    if (idx) *idx = -1;
    if (!g_ucShownNow || g_sb.GunPlayers) return UC_NONE;
    const UcLayout L = uc_layout(fbw, fbh);
    const float cx = (col - L.x0) / L.s, cy = (row - L.y0) / L.s;   /* card pixels */
    if(rah_enabled()){
        if(cx<0||cy<0||cx>=272||cy>=166)return UC_NONE;
        if(cy>=130&&cy<149)for(int k=0;k<10;k++)if(cx>=33+21*k&&cx<52+21*k){if(idx)*idx=k;return UC_TAB;}
        if(cx>=34&&cx<98&&cy>=40&&cy<88)return UC_MAIN;
        if(cy>=82&&cy<94)for(int k=0;k<g_ucMiniN;k++)if(cx>=108+20*k&&cx<124+20*k){if(idx)*idx=k;return UC_MINI;}
        return UC_BODY;
    }
    if (cx < 0.0f || cy < 0.0f || cx >= (float)H6_CARD_W || cy >= (float)H6_CARD_H)
        return UC_NONE;
    if (cy >= (float)H6_CARD_BODY_H) {
        int t = (int)(cx / (float)H6_CARD_TAB_W);
        if (t < 0) t = 0;
        if (t >= H6_CARD_TABS) t = H6_CARD_TABS - 1;
        if (idx) *idx = t;
        return UC_TAB;
    }
    {
        const float wx = cx - (float)H6_CARD_WIN_X, wy = cy - (float)H6_CARD_WIN_Y;
        if (wx >= (float)H6_CARD_CELL_X && wx < (float)(H6_CARD_CELL_X + H6_CELL_W) &&
            wy >= (float)H6_CARD_CELL_Y && wy < (float)(H6_CARD_CELL_Y + H6_CELL_H))
            return UC_MAIN;
        if (wy >= (float)H6_CARD_MINI_Y && wy < (float)(H6_CARD_MINI_Y + H6_CARD_MINI_H)) {
            const float mx = wx - (float)H6_CARD_MINI_X;
            if (mx >= 0.0f) {
                const int m = (int)(mx / (float)H6_CARD_MINI_PITCH);
                if (m < g_ucMiniN && mx - (float)(m * H6_CARD_MINI_PITCH) < (float)H6_CARD_MINI_W) {
                    if (idx) *idx = m;
                    return UC_MINI;
                }
            }
        }
    }
    return UC_BODY;
}

int uc_object_for_key(int key)
{
    if (key < 0) return -1;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.id >= 0 && o.rideKey < 0 && (int)o.kind * 100000 + o.id == key) return (int)i;
    }
    return -1;
}

/* Fill the card from the world. Also decides the hover frames, from the pointer. */
void uc_fill(H6_Card* c, int fbw, int fbh)
{
    memset(c, 0, sizeof *c);
    c->damage = -1;
    g_ucMainKey = -1;
    g_ucMiniN = 0;
    for (int i = 0; i < H6_CARD_MINIS; i++) g_ucMiniKey[i] = -1;

    int hoverWhat, hoverIdx = -1;
    hoverWhat = (g_mouseScrC >= 0.0f) ? uc_hit(g_mouseScrC, g_mouseScrR, fbw, fbh, &hoverIdx)
                                      : UC_NONE;

    /* 1. the selection: the engine's list, first object first */
    c->count = (int)g_selected.size();
    if (c->count > 0) {
        const int oi = uc_object_for_key(g_selected[0]);
        if (oi >= 0) {
            const SimObject& o = g_objects[oi];
            const char* title = object_title(o.type);
            g_ucMainKey = g_selected[0];
            snprintf(c->name, sizeof c->name, "%s", title ? title : o.type);
            snprintf(c->code, sizeof c->code, "%s", o.type);
            c->cameo = rah_enabled()?rah_cameo_art(o.type):h6_tdr_find(o.type);
            c->str = o.str;
            c->maxstr = o.maxstr;
            c->health_color = uc_health_class(o.str, o.maxstr);
            c->damage = uc_damage_for(o.type);
        }
        /* The rest, one well each; the last well says how many did not fit. */
        const int rest = c->count - 1;
        int slots = rest;
        if (slots > H6_CARD_MINIS) slots = H6_CARD_MINIS;
        c->nmini = slots;
        if (rest > H6_CARD_MINIS) c->overflow = rest - (H6_CARD_MINIS - 1);
        for (int m = 0; m < slots; m++) {
            if (c->overflow > 0 && m == slots - 1) break;   /* the +N well */
            const int oi = uc_object_for_key(g_selected[(size_t)m + 1]);
            g_ucMiniKey[m] = g_selected[(size_t)m + 1];
            if (oi >= 0) c->mini[m].rgba = rah_enabled()?rah_cameo_art(g_objects[oi].type):h6_tdr_find(g_objects[oi].type);
            c->mini[m].frame = (hoverWhat == UC_MINI && hoverIdx == m) ? 1 : 0;
        }
        g_ucMiniN = slots;
    }

    /* 2. the groups: counted off the brain's own field, player's units only */
    int selInGroup[H6_CARD_TABS];
    memset(selInGroup, 0, sizeof selInGroup);
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (!uc_groupable(o) || o.group < 0 || o.group >= H6_CARD_TABS) continue;
        c->group_count[o.group]++;
        if (is_selected(o)) selInGroup[o.group]++;
    }
    for (int g = 0; g < H6_CARD_TABS; g++) {
        g_ucGroupCount[g] = c->group_count[g];
        if (c->group_count[g] <= 0) { c->group_frame[g] = 0; continue; }
        /* ACTIVE when the selection IS the group: every member selected and nothing
           else. A selection that merely overlaps it is not that group. */
        const bool active = selInGroup[g] == c->group_count[g] && c->count == c->group_count[g];
        if (hoverWhat == UC_TAB && hoverIdx == g) c->group_frame[g] = 2;
        else if (active)                           c->group_frame[g] = 3;
        else                                       c->group_frame[g] = 1;
    }
}

/* Drawn inside the sidebar's overlay, right after the bar, so it shares its pixel
   space and its depth-off state. */
void uc_draw(int fbw, int fbh)
{
    g_ucShownNow = uc_shown();
    if (!g_ucShownNow) return;
    H6_Card c;
    uc_fill(&c, fbw, fbh);
    /* COMPOSED ONLY ON CHANGE (hud_compose.h). uc_fill memsets the card and fills it in
       place, so its bytes, padding included, are exactly what the compose reads: the
       cameo pointers name pixels that never change while the pack is loaded. */
    static HudSurface raSurf, tdSurf;
    static HudKey key;
    const bool ra = rah_enabled();
    HudSurface& surf = ra ? raSurf : tdSurf;
    hud_surface_register(surf, ra ? "ra card" : "td card", &g_ucTex);
    key.clear(); key.p(ra ? g_raHudPack : g_h6Pack); key.i(hud640_cell_frame_on); key.raw(&c, sizeof c);
    unsigned char* const px = ra ? g_rahCard : g_ucBuf;
    const size_t n = ra ? sizeof g_rahCard : sizeof g_ucBuf;
    const bool fresh = hud_surface_fresh(surf, key);
    if (fresh) {
        g_hudSkipped++;
        if (hud_compose_verify()) {
            static std::vector<unsigned char> kept;
            kept.assign(px, px + n);
            if (ra) rah_card_pixels(c); else hud640_draw_card(g_ucBuf, g_h6Pack, &c);
            hud_verify_compare(surf.name, kept.data(), px, n);
            memcpy(px, kept.data(), n);
        }
    }
    if(ra){
        if (!fresh) rah_card_pixels(c);
        const UcLayout L=uc_layout(fbw,fbh);
        glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_TEXTURE_BIT|GL_CURRENT_BIT);glDisable(GL_ALPHA_TEST);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glEnable(GL_TEXTURE_2D);glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);glColor4f(1,1,1,1);
        if (!fresh) { h6_upload(&g_ucTex,g_rahCard,272,166); g_hudComposed++; hud_surface_store(surf, key); }
        h6_tex_quad(g_ucTex,272,166,L.x0,L.y0,L.x0+272*L.s,L.y0+166*L.s);glPopAttrib();return;
    }
    if (!fresh) {
        hud640_draw_card(g_ucBuf, g_h6Pack, &c);
        h6_upload(&g_ucTex, g_ucBuf, H6_CARD_W, H6_CARD_H);
        g_hudComposed++;
        hud_surface_store(surf, key);
    }
    const UcLayout L = uc_layout(fbw, fbh);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    h6_tex_quad(g_ucTex, H6_CARD_W, H6_CARD_H, L.x0, L.y0,
                L.x0 + (float)H6_CARD_W * L.s, L.y0 + (float)H6_CARD_H * L.s);
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
}

/* Select exactly one object, through the engine, and re-read what it says. */
void uc_select_only(int key)
{
    const int oi = uc_object_for_key(key);
    if (oi < 0 || !BrainSelect || !BrainClearSel) {
        printf("UNITCARD|pick|key=%d|MISSING\n", key);
        return;
    }
    const SimObject& o = g_objects[oi];
    BrainClearSel(0);
    const bool ok = BrainSelect(0, dll_type_of(o.kind), o.id) != 0;
    sync_selection_from_brain();
    printf("UNITCARD|pick|%s|id=%d|ok=%d|selection=%d\n", o.type, o.id, ok ? 1 : 0, g_selCount);
}

void uc_centre_on(int key, int fbw, int fbh)
{
    const int oi = uc_object_for_key(key);
    if (oi < 0) return;
    g_camX = (float)g_objects[oi].ex;
    g_camZ = (float)g_objects[oi].ez;
    clamp_camera(fbw, fbh);
    printf("UNITCARD|centre|%s|id=%d|to=%.2f,%.2f\n",
           g_objects[oi].type, g_objects[oi].id, g_camX, g_camZ);
}

/* The left button on the card. Answers true when the press was the card's, whether or
   not it did anything, so nothing behind it -- the map, a band -- sees the press. */
bool uc_click(float col, float row, int fbw, int fbh)
{
    int idx = -1;
    const int what = uc_hit(col, row, fbw, fbh, &idx);
    switch (what) {
    case UC_NONE:
        return false;
    case UC_TAB:
        if (g_ucGroupCount[idx] > 0) {
            printf("UNITCARD|tab|key=%d|slot=%d|count=%d\n", (idx + 1) % 10, idx, g_ucGroupCount[idx]);
            ui_group(idx, 0, fbw, fbh);
        } else {
            printf("UNITCARD|tab|key=%d|slot=%d|EMPTY\n", (idx + 1) % 10, idx);
        }
        return true;
    case UC_MINI:
        if (g_ucMiniKey[idx] >= 0) uc_select_only(g_ucMiniKey[idx]);
        else printf("UNITCARD|mini|slot=%d|overflow well, nothing to pick\n", idx);
        return true;
    case UC_MAIN:
        uc_centre_on(g_ucMainKey, fbw, fbh);
        return true;
    default:
        return true;                     /* the bezel: consumed, nothing to do */
    }
}

/* ---- the script's view of it -------------------------------------------------------
   `unitcard` prints the card's state and where its controls are, in framebuffer pixels.
   `cardclick tab N` / `cardclick mini N` / `cardclick main` press a control through
   uc_click at that control's own centre, so a gate exercises the same code a hand does
   without hard-coding pixels that move with the window size. */
void uc_control_centre(int what, int idx, int fbw, int fbh, float* cx, float* cy)
{
    const UcLayout L = uc_layout(fbw, fbh);
    float x = 0.0f, y = 0.0f;
    if(rah_enabled()){
        if(what==UC_TAB){x=33+21*idx+9.5f;y=139.5f;}
        else if(what==UC_MINI){x=116+20*idx;y=88;}
        else{x=66;y=64;}
    }else if (what == UC_TAB) {
        x = (float)(idx * H6_CARD_TAB_W) + (float)H6_CARD_TAB_W * 0.5f;
        y = (float)H6_CARD_BODY_H + (float)H6_CARD_TAB_H * 0.5f;
    } else if (what == UC_MINI) {
        x = (float)(H6_CARD_WIN_X + H6_CARD_MINI_X + idx * H6_CARD_MINI_PITCH) + (float)H6_CARD_MINI_W * 0.5f;
        y = (float)(H6_CARD_WIN_Y + H6_CARD_MINI_Y) + (float)H6_CARD_MINI_H * 0.5f;
    } else {
        x = (float)(H6_CARD_WIN_X + H6_CARD_CELL_X) + (float)H6_CELL_W * 0.5f;
        y = (float)(H6_CARD_WIN_Y + H6_CARD_CELL_Y) + (float)H6_CELL_H * 0.5f;
    }
    *cx = L.x0 + x * L.s;
    *cy = L.y0 + y * L.s;
}

void uc_script_report(int fbw, int fbh)
{
    if (!uc_available()) {
        printf("UNITCARD|unavailable|enhanced=%d|newhud=%d|pack=%d|edit=%d\n",
               g_fx.enabled ? 1 : 0, g_hudNew ? 1 : 0, g_h6Pack ? 1 : 0, g_editOn ? 1 : 0);
        return;
    }
    H6_Card c;
    g_ucShownNow = uc_shown();
    uc_fill(&c, fbw, fbh);
    const UcLayout L = uc_layout(fbw, fbh);
    /* cameo_lit: how many of the picture's pixels carry colour. A picture the card
       is handed but that is all clear draws an empty well, which cameo=1 alone cannot
       tell from a portrait. */
    int lit = 0;
    for (int k = 0; c.cameo && k < H6_CAMEO_W * H6_CAMEO_H; k++)
        if (c.cameo[k * 4 + 3] && (c.cameo[k * 4] | c.cameo[k * 4 + 1] | c.cameo[k * 4 + 2])) lit++;
    printf("UNITCARD|shown=%d|count=%d|main=%s|name=%s|str=%d/%d|dmg=%d|cameo=%d"
           "|minis=%d|overflow=%d|groups=%d,%d,%d,%d,%d,%d,%d,%d,%d,%d|cameo_lit=%d\n",
           g_ucShownNow ? 1 : 0, c.count, c.code[0] ? c.code : "-", c.name[0] ? c.name : "-",
           c.str, c.maxstr, c.damage, c.cameo ? 1 : 0, c.nmini, c.overflow,
           c.group_count[0], c.group_count[1], c.group_count[2], c.group_count[3],
           c.group_count[4], c.group_count[5], c.group_count[6], c.group_count[7],
           c.group_count[8], c.group_count[9], lit);
    printf("UNITCARD|rect|x=%.0f|y=%.0f|w=%.0f|h=%.0f|scale=%.2f\n",
           L.x0, L.y0, (float)(rah_enabled()?272:H6_CARD_W) * L.s, (float)H6_CARD_H * L.s, L.s);
    for (int g = 0; g < H6_CARD_TABS; g++) {
        float cx, cy;
        uc_control_centre(UC_TAB, g, fbw, fbh, &cx, &cy);
        printf("UNITCARD|tab|key=%d|slot=%d|count=%d|frame=%d|at=%.0f,%.0f\n",
               (g + 1) % 10, g, c.group_count[g], c.group_frame[g], cx, cy);
    }
    for (int m = 0; m < c.nmini; m++) {
        float cx, cy;
        const int oi = uc_object_for_key(g_ucMiniKey[m]);
        uc_control_centre(UC_MINI, m, fbw, fbh, &cx, &cy);
        printf("UNITCARD|mini|slot=%d|type=%s|id=%d|at=%.0f,%.0f\n", m,
               oi >= 0 ? g_objects[oi].type : "+",
               oi >= 0 ? g_objects[oi].id : -1, cx, cy);
    }
    fflush(stdout);
}

void uc_script_click(const char* arg, int fbw, int fbh)
{
    char what[16] = {0};
    int idx = 0;
    if (!arg || sscanf(arg, "%15s %d", what, &idx) < 1) {
        printf("UNITCARD|cardclick wants tab N | mini N | main\n");
        return;
    }
    int w = UC_NONE;
    if (!strcmp(what, "tab"))  w = UC_TAB;
    if (!strcmp(what, "mini")) w = UC_MINI;
    if (!strcmp(what, "main")) w = UC_MAIN;
    if (w == UC_NONE) { printf("UNITCARD|cardclick|unknown control %s\n", what); return; }
    /* The picture decides what is clickable, so make sure it has been drawn once. */
    g_ucShownNow = uc_shown();
    if (g_ucShownNow) { H6_Card c; uc_fill(&c, fbw, fbh); }
    float cx, cy;
    uc_control_centre(w, idx, fbw, fbh, &cx, &cy);
    const bool took = uc_click(cx, cy, fbw, fbh);
    printf("UNITCARD|cardclick|%s|%d|at=%.0f,%.0f|%s\n", what, idx, cx, cy,
           took ? "taken" : "NOT ON THE CARD");
    fflush(stdout);
}

/* ---------- spyinfo_mod.h ---------- */

unsigned char        g_spyPx[SPY_ATLAS_W * SPY_ATLAS_H];
unsigned char        g_spyRGBA[SPY_ATLAS_W * SPY_ATLAS_H * 4];
GLuint               g_spyTex  = 0;
const unsigned char* g_spyFrom = NULL;
int                  g_spyW = 0, g_spyH = 0, g_spyFrames = 0;
bool                 g_spyOn = true;

/* Every PIPS frame up to the decoy word, side by side, cut again when the pack changes. */
bool spy_atlas(void)
{
    if (!g_raModule || !g_dbPack) return false;
    const DB_Shape* pips = db_shape(g_dbPack, "PIPS");
    if (!pips || pips->frames <= SPY_PIP_DECOY || pips->w <= 0 || pips->h <= 0) return false;
    const int frames = SPY_PIP_DECOY + 1;
    if (pips->w * frames > SPY_ATLAS_W || pips->h > SPY_ATLAS_H) return false;
    if (g_spyTex && g_spyFrom == pips->pixels) return true;
    DB_Surface surf;
    db_surface_init(&surf, SPY_ATLAS_W, SPY_ATLAS_H, g_spyPx);
    for (int f = 0; f < frames; f++)
        db_draw_shape(&surf, pips, f, f * pips->w, 0);
    db_surface_to_rgba(&surf, g_dbPack->pal8, g_spyRGBA, 1);
    if (!g_spyTex) {
        glGenTextures(1, &g_spyTex);
        glBindTexture(GL_TEXTURE_2D, g_spyTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glBindTexture(GL_TEXTURE_2D, g_spyTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SPY_ATLAS_W, SPY_ATLAS_H, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, g_spyRGBA);
    g_spyFrom = pips->pixels;
    g_spyW = pips->w;
    g_spyH = pips->h;
    g_spyFrames = frames;
    return true;
}

/* The cameo of a type, 64x48 in a 64x64 texture, uploaded once per name. 0 for a name the
   packs have no cameo for, which then draws nothing. */
GLuint spy_cameo_tex(const char* name)
{
    static std::map<std::string, GLuint> cache;
    if (!name || !name[0]) return 0;
    std::map<std::string, GLuint>::iterator it = cache.find(name);
    if (it != cache.end()) return it->second;
    const char* art = sb_art_name(name);
    const bool have = (g_ra95Pack && db_shape(g_ra95Pack, art)) || (g_dbPack && db_shape(g_dbPack, art));
    GLuint tex = 0;
    if (have) {
        std::vector<unsigned char> pot((size_t)64 * 64 * 4, 0);
        memcpy(&pot[0], rah_cameo_plain(name), (size_t)64 * 48 * 4);
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, &pot[0]);
    }
    cache[name] = tex;
    return tex;
}

/* Lay out everything one selected building shows, as 1996 does, from the pip origin
   (px, py) and the building's centre (cx, cy), in screen pixels, at sc screen pixels per
   1996 pixel. Pips first, then the cameo, which Draw_It draws last. Returns false when
   there is nothing to draw. */
bool spy_layout(const SimObject& o, float px, float py, float cx, float cy, float sc,
                       std::vector<SpyQuad>& qs, SpyRec& rec)
{
    memset(&rec, 0, sizeof rec);
    snprintf(rec.type, sizeof rec.type, "%s", o.type);
    rec.id = o.id; rec.spied = o.spied; rec.fake = o.fake;
    const size_t first = qs.size();
    const float fw = (float)g_spyW * sc, fh = (float)g_spyH * sc;
    /* SHAPE_CENTER puts the frame's middle on the point, by whole 1996 pixels */
    const float hw = (float)(g_spyW / 2) * sc, hh = (float)(g_spyH / 2) * sc;
    if (o.powpip >= 0 && o.powpip <= 2) {
        const int frame = o.powpip == 0 ? SPY_PIP_FULL : o.powpip == 1 ? SPY_PIP_ENGINEER
                        : SPY_PIP_COMMANDO;
        for (int i = 0; i < 5; i++) {
            SpyQuad q; q.frame = frame;
            q.x0 = px - hw; q.y0 = py - (float)(i * 3) * sc - hh;
            q.x1 = q.x0 + fw; q.y1 = q.y0 + fh;
            qs.push_back(q);
        }
        rec.powpips = 5; rec.powframe = frame;
    }
    if (o.fake && (o.spied || is_players(o))) {
        /* the one shape Draw_Pips places by its corner rather than its middle */
        SpyQuad q; q.frame = SPY_PIP_DECOY;
        q.x0 = px; q.y0 = py - 16.0f * sc;
        q.x1 = q.x0 + fw; q.y1 = q.y0 + fh;
        qs.push_back(q);
        rec.decoy = 1;
    }
    if (o.spied && o.spymoney > 0) {
        int money = o.spymoney, digits, factor = 10;
        for (digits = 1; digits < 9; digits++) {
            if (money < factor) break;
            factor *= 10;
        }
        char text[16];
        snprintf(text, sizeof text, "%d", money);
        snprintf(rec.money, sizeof rec.money, "%s", text);
        float sx = px + (float)(6 * digits - 3) * sc;
        while (money) {
            SpyQuad q; q.frame = SPY_PIP_DIGIT0 + money % 10;
            money /= 10;
            q.x0 = sx - hw; q.y0 = py - 6.0f * sc - hh;
            q.x1 = q.x0 + fw; q.y1 = q.y0 + fh;
            qs.push_back(q);
            sx -= 6.0f * sc;
        }
    }
    if (o.spied && o.spyprod[0] && spy_cameo_tex(o.spyprod)) {
        SpyQuad q; q.frame = -1;
        q.x0 = cx - 32.0f * sc; q.y0 = cy - 24.0f * sc;
        q.x1 = q.x0 + 64.0f * sc; q.y1 = q.y0 + 48.0f * sc;
        qs.push_back(q);
        snprintf(rec.prod, sizeof rec.prod, "%s", o.spyprod);
    }
    if (qs.size() == first) return false;
    rec.x0 = rec.y0 = 1e9f; rec.x1 = rec.y1 = -1e9f;
    for (size_t i = first; i < qs.size(); i++) {
        rec.x0 = fminf(rec.x0, qs[i].x0); rec.y0 = fminf(rec.y0, qs[i].y0);
        rec.x1 = fmaxf(rec.x1, qs[i].x1); rec.y1 = fmaxf(rec.y1, qs[i].y1);
    }
    return true;
}

/* Draw laid-out quads. The caller has a 2D pixel projection, texturing on and an alpha
   test (or nothing that would hide a hard 0/255 alpha) in force. */
void spy_draw_quads(const std::vector<SpyQuad>& qs, const char* prod)
{
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    const float v1 = (float)g_spyH / (float)SPY_ATLAS_H;
    glBindTexture(GL_TEXTURE_2D, g_spyTex);
    glBegin(GL_QUADS);
    for (size_t i = 0; i < qs.size(); i++) {
        const SpyQuad& q = qs[i];
        if (q.frame < 0) continue;
        const float u0 = (float)(q.frame * g_spyW) / (float)SPY_ATLAS_W;
        const float u1 = (float)((q.frame + 1) * g_spyW) / (float)SPY_ATLAS_W;
        glTexCoord2f(u0, 0.0f); glVertex2f(q.x0, q.y0);
        glTexCoord2f(u1, 0.0f); glVertex2f(q.x1, q.y0);
        glTexCoord2f(u1, v1);   glVertex2f(q.x1, q.y1);
        glTexCoord2f(u0, v1);   glVertex2f(q.x0, q.y1);
    }
    glEnd();
    for (size_t i = 0; i < qs.size(); i++) {
        const SpyQuad& q = qs[i];
        if (q.frame >= 0) continue;
        glBindTexture(GL_TEXTURE_2D, spy_cameo_tex(prod));
        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, 0.0f);  glVertex2f(q.x0, q.y0);
        glTexCoord2f(1.0f, 0.0f);  glVertex2f(q.x1, q.y0);
        glTexCoord2f(1.0f, 0.75f); glVertex2f(q.x1, q.y1);
        glTexCoord2f(0.0f, 0.75f); glVertex2f(q.x0, q.y1);
        glEnd();
    }
}

/* CLASSIC: called by dos2d_selection for a selected building, with the 1996 pip origin and
   centre in 1996 pixels of the view and the view's own origin and scale. */
void spy_draw_classic(int id, int pipx, int pipy, int cx, int cy,
                             float ox, float oy, int scale)
{
    if (!g_spyOn || !spy_atlas()) return;
    const SimObject* o = spy_building(id);
    if (!o || !spy_candidate(*o)) return;
    std::vector<SpyQuad> qs;
    SpyRec rec;
    const float sc = (float)scale;
    if (!spy_layout(*o, ox + (float)pipx * sc, oy + (float)pipy * sc,
                    ox + (float)cx * sc, oy + (float)cy * sc, sc, qs, rec)) return;
    spy_draw_quads(qs, o->spyprod);
    rec.classic = true;
    if (g_spyRecs.size() < 256) g_spyRecs.push_back(rec);
}

std::vector<Spy3D> collect_spy_3d(int fbw, int fbh)
{
    std::vector<Spy3D> out;
    if (!g_spyOn || g_editOn || g_selected.empty()) return out;
    if (!spy_atlas()) return out;
    sb_layout(fbw, fbh);
    /* the control-group digit's zoom (collect_group_digits) */
    const int   hp    = g_fxHidpi > 1 ? g_fxHidpi : 1;
    const int   dosz  = (fbh / hp) / 200 < 1 ? 1 : (fbh / hp) / 200;
    const float sc    = fmaxf(sb_dos_px_half(), (float)((dosz + 1) / 2 * hp));
    const float right = sb_tactical_right(fbw, fbh);
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (!spy_candidate(o)) continue;
        if (!is_selected(o)) continue;              /* Draw_Pips' and Draw_It's rule */
        if (!visible(o)) continue;
        float x0, z0, x1, z1;
        sel_bracket_rect(o, &x0, &z0, &x1, &z1);
        /* THE BRACKET'S OWN BOTTOM-LEFT CORNER, as draw_selection strokes it: of the four
           projected corners, the two lowest on screen are the near edge, and the left one
           of those is the corner. The bounding box of all four (leftmost column, lowest
           row) is not a point of the bracket under perspective: the far edge can project
           further left than the near one, and pips anchored there stood just outside the
           bracket instead of inside it, where Draw_Pips puts them. */
        const float bx[4] = { x0, x1, x1, x0 }, bz[4] = { z0, z0, z1, z1 };
        float pc[4], pr[4];
        bool front = true;
        for (int k = 0; k < 4 && front; k++)
            front = project_point(bx[k], terrain_y(bx[k], bz[k]) + SEL_LIFT, bz[k],
                                  fbw, fbh, &pc[k], &pr[k]);
        if (!front) continue;
        int n0 = 0;                                  /* the lowest corner on screen */
        for (int k = 1; k < 4; k++) if (pr[k] > pr[n0]) n0 = k;
        int n1 = -1;                                 /* and the next lowest */
        for (int k = 0; k < 4; k++)
            if (k != n0 && (n1 < 0 || pr[k] > pr[n1])) n1 = k;
        const int   nl     = pc[n1] < pc[n0] ? n1 : n0;
        const float left   = pc[nl];
        const float bottom = pr[nl];
        const ScreenPoly s = object_screen_poly(o, fbw, fbh, false);
        if (!s.ok) continue;
        Spy3D d;
        d.idx = i;
        if (!spy_layout(o, left + 5.0f * sc, bottom - 3.0f * sc,
                        (s.c0 + s.c1) * 0.5f, (s.r0 + s.r1) * 0.5f, sc, d.qs, d.rec)) continue;
        /* CULL, NEVER CLAMP, the primary label's rule. */
        if (d.rec.x1 <= 0.0f || d.rec.x0 >= right || d.rec.y1 <= 0.0f || d.rec.y0 >= (float)fbh)
            continue;
        out.push_back(d);
    }
    return out;
}

/* Drawn below the seam beside the control-group digit, so it is neither bloomed nor
   graded and the sidebar paints over it. */
void draw_spy_info(int fbw, int fbh)
{
    const std::vector<Spy3D> ds = collect_spy_3d(fbw, fbh);
    if (!g_fx.dos_classic) {
        g_spyRecs.clear();
        for (size_t i = 0; i < ds.size(); i++) g_spyRecs.push_back(ds[i].rec);
    }
    if (ds.empty()) return;
    begin_overlay(fbw, fbh);
    glEnable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    for (size_t i = 0; i < ds.size(); i++)
        spy_draw_quads(ds[i].qs, g_objects[ds[i].idx].spyprod);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
    end_overlay();
}
