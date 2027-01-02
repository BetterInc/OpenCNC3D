/* eyes_sidebar_draw.cpp -- the sidebar: drawing and clicks.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"
#include "ra_language_names.h"
#include "unit_help.h"

/* ---------- ra_hud_pixels.h ---------- */

H6_Pack *g_raHudPack=0;

void rah_art(RAH_Surface s,const char *name,int x,int y,int frame,int w,int h){const H6_Asset *a=hud640_asset(g_raHudPack,name);if(!a)return;frame=std::max(0,std::min(a->frames-1,frame));if(!w)w=a->w;if(!h)h=a->h;
 if(w==a->w&&h==a->h){for(int yy=0;yy<h;yy++){const unsigned char *row=a->rgba+((size_t)yy*a->w*a->frames+(size_t)frame*a->w)*4;for(int xx=0;xx<w;xx++)rah_pixel(s,x+xx,y+yy,row+(size_t)xx*4);}return;}
 for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++){const unsigned char *q=a->rgba+((size_t)(yy*a->h/h)*a->w*a->frames+frame*a->w+xx*a->w/w)*4;rah_pixel(s,x+xx,y+yy,q);}}

/* ---------- hud_compose.h ---------- */

int hud_compose_mode(void)
{
    static int mode = -1;
    if (mode < 0) {
        const char* v = getenv("OPENCNC3D_HUD_COMPOSE");
        mode = (!v || !*v) ? 1 : !strcmp(v, "0") ? 0 : !strcmp(v, "verify") ? 2 : 1;
    }
    return mode;
}

unsigned g_hudGen = 1;
unsigned long g_hudComposed = 0, g_hudSkipped = 0, g_hudCellPatches = 0,
                     g_hudRadarPatches = 0, g_hudVerified = 0, g_hudMismatches = 0;
HudSurface* g_hudSurfaces[HUD_MAX_SURFACES];
int g_hudSurfaceN = 0;

/* Verify: compare what the skip path left with a compose from scratch. */
void hud_verify_compare(const char* surface, const unsigned char* kept,
                               const unsigned char* fresh, size_t n)
{
    g_hudVerified++;
    if (!memcmp(kept, fresh, n)) return;
    size_t at = 0, diff = 0;
    for (size_t k = 0; k < n; k++) if (kept[k] != fresh[k]) { if (!diff) at = k; diff++; }
    g_hudMismatches++;
    if (g_hudMismatches <= 40)
        printf("HUDCOMPOSEVERIFY|surface=%s|bytes=%zu|first=%zu|of=%zu\n", surface, diff, at, n);
}

/* ---------- cnc_sidebar.h ---------- */

/* One step of the drawer, per DRAWN FRAME. Deliberately not in sb_layout: that is called
   from sb_over_panel, sb_hit_at, minimap_layout, sb_click and several script verbs, so
   stepping there would advance the animation a variable number of times per frame and make
   the slide depend on how often the mouse was probed. */
void sb_slide_step(void)
{
    if (g_h6SlideX == g_h6SlideTarget) return;
    if (g_h6SlideX < g_h6SlideTarget) {
        g_h6SlideX += H6_SLIDE_STEP;
        if (g_h6SlideX > g_h6SlideTarget) g_h6SlideX = g_h6SlideTarget;
    } else {
        g_h6SlideX -= H6_SLIDE_STEP;
        if (g_h6SlideX < g_h6SlideTarget) g_h6SlideX = g_h6SlideTarget;
    }
}

bool g_sbTips = true;
unsigned char g_tipPx[SBTIP_W * SBTIP_H];
unsigned char g_tipRGBA[SBTIP_W * SBTIP_H * 4];
GLuint g_tipTex = 0;
char g_tipName[64] = {0};
char g_tipRequires[160]={0};
char g_tipHelp[256]={0};
int  g_tipCost = -1;
int   g_tipDrawW = 0, g_tipDrawH = 0;
float g_tipDrawZoom = 0.0f;

const char* sb_title_for(const char* asset)
{
    if (g_sbRa && asset) for (const RA_LanguageName& name : RA_LANGUAGE_NAMES)
        if (!strcmp(asset,name.asset)) {
            const char* localized=lang_txt(name.text);
            if (localized && *localized) return localized;
            break;
        }
    if(g_sbRa&&asset)for(size_t k=0;k<sizeof(rah_titles)/sizeof(rah_titles[0]);k++)if(!strcmp(asset,rah_titles[k].id))return rah_titles[k].title;
    /* A Red Alert type the authored HUD titles do not list (the Aftermath units, civilians,
       fakes) takes the engine's own English for its string number, so a selected Chrono
       Tank's card reads "Chrono Tank" and not its type code. */
    if (g_sbRa && asset) for (const RA_LanguageName& name : RA_LANGUAGE_NAMES)
        if (!strcmp(asset, name.asset)) {
            if (name.english && *name.english) return name.english;
            break;
        }
    if (!asset || !*asset) return 0;
    for (int i = 0; i < DOSNAMES_COUNT; i++)
        if (!strcmp(DOSNAMES[i].asset, asset)) {
            /* in a language pack's words where one is chosen (the same string number in
               its own table, lang_mod.h), the 1995 English name otherwise */
            const char* t = lang_txt(DOSNAMES[i].txt);
            return t && *t ? t : DOSNAMES[i].title;
        }
    /* the special weapons, which neither game's table names */
    const UnitHelp* h = unit_help(asset, g_sbRa);
    return h ? h->title : 0;
}

/* -> the asset key for whatever the pointer is over, and its cost through *cost.
   cost < 0 means "no price line". */
const char* sb_hover_subject(int* cost)
{
    *cost = -1;
    if (g_sbHover == SBH_REPAIR)  return "SB_REPAIR";
    if (g_sbHover == SBH_SELL)    return "SB_SELL";
    if (g_sbHover == SBH_MAP)     return "SB_MAP";
    if (g_sbHover == SBH_OPTIONS)  return "SB_OPTIONS";
    if (g_sbHover == SBH_DATABASE) return "SB_DATABASE";
    if (g_sbHover != SBH_ITEM || g_sbHoverCol < 0 || g_sbHoverSlot < 0) return 0;
    /* THE CLICK PATH'S OWN EXPRESSION, copied rather than re-derived. g_sbTop is the
       term a second copy gets wrong, and the bug only shows after the player scrolls. */
    const int idx = sb_display_index(g_sbHoverCol,g_sbHoverSlot);
    if (idx < 0 || idx >= (int)g_sbState.entry.size()) return 0;
    if (!eh_enabled() && g_sbState.entry[idx].column != g_sbHoverCol) return 0;
    const SbEntry& e = g_sbState.entry[idx];
    /* Cost 0 is not a free unit, it is a SPECIAL: Fetch_Techno_Type yields NULL for
       RTTI_SPECIAL and the export leaves Cost at 0 (dllinterface.cpp:4131-4139). 1995
       calls Help_Text with no cost argument for exactly those three
       (sidebar.cpp:2274-2286), so the price line is omitted rather than shown as $0. */
    *cost = e.cost > 0 ? e.cost : -1;
    return sb_art_name(e.name);
}

bool sb_prereq_met(const char* req)
{
    if (sb_owns(req)) return true;
    if (!g_sbRa) {
        for (const SbPrereqAlias& a : SB_TD_PREREQ_ALIAS)
            if (!strcasecmp(a.meets, req) && sb_owns(a.owned)) return true;
        return false;
    }
    if (!strcasecmp(req, "POWR") && sb_owns("APWR")) return true;
    if (g_sb.Roster) {
        if (!strcasecmp(req, "ATEK") && sb_owns("STEK")) return true;
        if (!strcasecmp(req, "STEK") && sb_owns("ATEK")) return true;
    }
    return false;
}

/* The building to NAME for a missing requirement: the player's own side's equivalent
   where the engine accepts one, so a Nod player reads "Airstrip" where the row says
   WEAP and a Soviet player in a match reads "Soviet Tech Center" where it says ATEK.
   Only the directions the engine honours: GDI has no building that stands in for an
   Airstrip, so a GDI player is never told to build a Weapons Factory for one. */
const char* sb_prereq_shown(const char* req)
{
    if (!g_sbRa) {
        if (g_sb.nod)
            for (const SbPrereqAlias& a : SB_TD_PREREQ_ALIAS)
                if (!strcasecmp(a.meets, req) && strcasecmp(a.owned, "NUK2") && strcasecmp(a.owned, "SAM"))
                    return a.owned;
        return req;
    }
    if (g_sb.Roster) {
        if (g_sb.nod && !strcasecmp(req, "ATEK")) return "STEK";
        if (!g_sb.nod && !strcasecmp(req, "STEK")) return "ATEK";
    }
    return req;
}

/* WHERE THE ITEM COMES OUT. A category's factory is no part of the catalog's prerequisite
   text, and Red Alert's rifleman, engineer, medic, walls and landing craft carry none at
   all, so with no factory standing their grey cameo used to claim "Requires mission
   unlock". Without one the item stays grey whatever else stands, so a missing factory is
   always named, first, as the catalog's own rows name it ("WEAP,EYE"): a Soviet Tanya
   with nothing built reads "Soviet Barracks, Soviet Tech Center", not the Tech Center
   alone. It is left out only when the requirement list already names the item's own
   producer (the Kennel trains the dog, the Helipad and the Airfield launch the aircraft). */
void sb_factory_need(int category, const char* required, std::string& need)
{
    static const char* const tdOwned[4][3] = {
        {"FACT",0,0}, {"PYLE","HAND",0}, {"WEAP","AFLD",0}, {"HPAD",0,0}};
    static const char* const raOwned[5][3] = {
        {"FACT",0,0}, {"TENT","BARR",0}, {"WEAP",0,0}, {"AFLD","HPAD",0}, {"SYRD","SPEN",0}};
    if (category < 0 || category >= (g_sbRa ? 5 : 4)) return;
    const char* const* owned = g_sbRa ? raOwned[category] : tdOwned[category];
    for (int k = 0; k < 3 && owned[k]; k++) if (sb_owns(owned[k])) return;
    char buf[128]; snprintf(buf, sizeof buf, "%s", required ? required : "");
    for (char* a = strtok(buf, ","); a; a = strtok(NULL, ",")) {
        if (!strcasecmp(a, "KENN")) return;
        for (int k = 0; k < 3 && owned[k]; k++) if (!strcasecmp(a, owned[k])) return;
    }
    /* Both sides' factories count as owned above (a captured one trains for its new
       owner); the one named is the player's own. */
    const char* name = owned[(g_sb.nod && owned[1]) ? 1 : 0];
    const char* t = sb_title_for(name);
    need = std::string(t ? t : name) + (need.empty() ? "" : ", ") + need;
}

/* What a thing does, under its name, and a building's power. */
static void sb_tip_explain(const char* asset, const SbEntry* e)
{
    char power[48] = "";
    if (!g_fx.hover_help) return;
    if (e && e->type == BUILDING_TYPE && e->power)
        snprintf(power, sizeof power, e->power > 0 ? "Gives %d power\n" : "Uses %d power\n", abs(e->power));
    const UnitHelp* h = unit_help(asset, g_sbRa);
    snprintf(g_tipHelp, sizeof g_tipHelp, "%s%s", power, h ? h->text : "");
}

/* THE POWER METER'S NUMBERS, the ones the engine compares. */
static bool sb_tip_meter(void)
{
    const int made = g_sbState.powerProduced, used = g_sbState.powerDrained;
    if (!g_sbState.valid) return false;
    snprintf(g_tipName, sizeof g_tipName, "Power");
    snprintf(g_tipHelp, sizeof g_tipHelp, used > made ? "Made: %d\nUsed: %d\nShort: %d" : "Made: %d\nUsed: %d\nLeft: %d",
             made, used, abs(made - used));
    return true;
}

/* Resolve only, no drawing, so the sbtip verb can report the truth right after a cursor
   move with no shot in between -- the same split sbstate already makes at :2549. */
bool sb_tip_resolve(void)
{
    g_tipName[0] = 0; g_tipRequires[0]=0; g_tipHelp[0]=0; g_tipCost = -1;
    if (g_sbTips && g_sbHover == SBH_METER) return sb_tip_meter();
    if(g_sbTips&&eh_enabled()&&(g_sbHover==SBH_LOCKED||g_sbHover==SBH_POWER||g_sbHover==SBH_CATEGORY)){
        if(g_sbHover==SBH_POWER){snprintf(g_tipName,sizeof g_tipName,"SWITCH BUILDING POWER");return true;}
        if(g_sbHover==SBH_CATEGORY){static const char *n[]={"STRUCTURES","INFANTRY","VEHICLES","AIRCRAFT","SHIPS"};if(g_sbHoverCol>=0&&g_sbHoverCol<(g_sbRa?5:4))snprintf(g_tipName,sizeof g_tipName,"%s",n[g_sbHoverCol]);return g_tipName[0]!=0;}
        const EH_Display *d=eh_display(g_sbHoverCol,g_sbHoverSlot);if(!d)return false;
        const char *title=sb_title_for(d->name);snprintf(g_tipName,sizeof g_tipName,"%s",title?title:d->name);
        g_tipCost=d->catalog?d->catalog->cost:-1;
        sb_tip_explain(sb_art_name(d->name),0);
        std::string need;
        if(d->catalog){
            char buf[128];snprintf(buf,sizeof buf,"%s",d->catalog->required);
            for(char *a=strtok(buf,",");a;a=strtok(NULL,",")){
                if(sb_prereq_met(a))continue;
                const char *shown=sb_prereq_shown(a),*t=sb_title_for(shown);
                if(!need.empty())need+=", ";need+=t?t:shown;
            }
            sb_factory_need(d->catalog->category,d->catalog->required,need);
        }
        const int level=d->catalog?d->catalog->level:0;
        /* Nothing named is missing. In a match the lobby's tech level is what is left;
           in the campaign the mission decides, as it always did. */
        if(!need.empty())snprintf(g_tipRequires,sizeof g_tipRequires,"Requires: %s / tech level %d",need.c_str(),level);
        else if(g_sb.Roster)snprintf(g_tipRequires,sizeof g_tipRequires,"Requires: tech level %d",level);
        else snprintf(g_tipRequires,sizeof g_tipRequires,"Requires mission unlock / tech level %d",level);
        return true;
    }
    if (!g_sbTips) return false;
    int cost = -1;
    const char* asset = sb_hover_subject(&cost);
    if (!asset) return false;
    const char* title = sb_title_for(asset);
    if (!title) return false;
    snprintf(g_tipName, sizeof g_tipName, "%s", title);
    g_tipCost = cost;
    sb_tip_explain(asset, g_sbHover == SBH_ITEM ? &g_sbState.entry[sb_display_index(g_sbHoverCol,g_sbHoverSlot)] : 0);
    return true;
}

void sb_draw_tooltip(int fbw, int fbh)
{
    if (g_sb.GunPlayers) return;
    /* Cleared ahead of the first refusal below, so a frame that draws no plate reads as
       0x0 rather than as whatever the last hover left behind. */
    g_tipDrawW = g_tipDrawH = 0;
    g_tipDrawZoom = 0.0f;
    if (!sb_tip_resolve() || !g_dbPack) return;
    const int cost = g_tipCost;
    const char* title = g_tipName;

    const DB_Font* f = db_font(g_dbPack, "6POINT");
    if (!f) return;
    char price[16]; price[0] = 0;
    if (cost > 0) snprintf(price, sizeof price, "$%d", cost);

    const int wName = db_string_width(f, title, DB_FONT6_XSPACING);
    const int wCost = price[0] ? db_string_width(f, price, DB_FONT6_XSPACING) : 0;
    const int lh    = 10;
    std::vector<std::string> requirements;
    if(g_tipRequires[0]){
        char text[160];snprintf(text,sizeof text,"%s",g_tipRequires);char *word=strtok(text," ");std::string line;
        while(word){std::string next=line.empty()?word:line+" "+word;
            if(!line.empty()&&db_string_width(f,next.c_str(),DB_FONT6_XSPACING)>SBTIP_W-4){requirements.push_back(line);line=word;}else line=next;
            word=strtok(NULL," ");}
        if(!line.empty())requirements.push_back(line);
    }
    /* the explanation goes between the price and what is still required, in white */
    std::vector<std::string> help;
    for (const char* p = g_tipHelp; *p; ) {
        const char* end = strchr(p, '\n');
        std::string word, line, rest(p, end ? (size_t)(end - p) : strlen(p));
        rest += ' ';
        for (char ch : rest) {
            if (ch != ' ') { word += ch; continue; }
            if (word.empty()) continue;
            const std::string next = line.empty() ? word : line + " " + word;
            if (!line.empty() && db_string_width(f, next.c_str(), DB_FONT6_XSPACING) > SBTIP_HELP_W) { help.push_back(line); line = word; }
            else line = next;
            word.clear();
        }
        if (!line.empty()) help.push_back(line);
        p = end ? end + 1 : p + strlen(p);
    }
    const size_t helps = help.size();
    requirements.insert(requirements.begin(), help.begin(), help.end());
    int w=(wName>wCost?wName:wCost)+4;
    for(size_t k=0;k<requirements.size();k++){int rw=db_string_width(f,requirements[k].c_str(),DB_FONT6_XSPACING)+4;if(rw>w)w=rw;}
    const int h=(price[0]?lh*2:lh)+(int)requirements.size()*lh+2;
    if (w > SBTIP_W || h > SBTIP_H) return;

    /* The plate is a function of its lines, its box and the palette, so the texture is
       specified again only when one of them changed (hud_compose.h). */
    static HudPlate tipPlate;
    static HudKey tipKey;
    tipKey.clear(); tipKey.p(g_dbPack); tipKey.raw(g_dbPack->pal8, 768); tipKey.s(title);
    tipKey.s(price); tipKey.i(w); tipKey.i(h); tipKey.i((int)helps);
    for (size_t k = 0; k < requirements.size(); k++) tipKey.s(requirements[k].c_str());
    const bool tipFresh = hud_plate_fresh(tipPlate, g_tipTex, tipKey);
    if (!tipFresh || hud_compose_verify()) {
    DB_Surface surf; surf.w = SBTIP_W; surf.h = SBTIP_H; surf.px = g_tipPx;
    db_clip_reset(&surf);
    memset(g_tipPx, DB_BLACK, sizeof g_tipPx);
    unsigned char fp[16], white[16];
    db_font_palette(fp, DB_GREEN, DB_TBLACK);
    db_font_palette(white, DB_WHITE, DB_TBLACK);
    db_print(&surf, f, title, 2, 1, fp, DB_FONT6_XSPACING);
    if (price[0]) db_print(&surf, f, price, 2, 1 + lh, fp, DB_FONT6_XSPACING);
    for(size_t k=0;k<requirements.size();k++)db_print(&surf,f,requirements[k].c_str(),2,1+(price[0]?lh*2:lh)+(int)k*lh,k<helps?white:fp,DB_FONT6_XSPACING);
    /* the 1995 box: one pixel of the text colour around the plate */
    db_line_h(&surf, 0, w - 1, 0,     DB_GREEN);
    db_line_h(&surf, 0, w - 1, h - 1, DB_GREEN);
    db_line_v(&surf, 0,     0, h - 1, DB_GREEN);
    db_line_v(&surf, w - 1, 0, h - 1, DB_GREEN);

    {   /* one conversion, into the scratch's own top-left w x h */
        DB_Surface c; c.w = SBTIP_W; c.h = SBTIP_H; c.px = g_tipPx;
        db_clip_reset(&c);
        db_surface_to_rgba(&c, g_dbPack->pal8, g_tipRGBA, 0);
    }
    }
    if (!g_tipTex) {
        glGenTextures(1, &g_tipTex);
        glBindTexture(GL_TEXTURE_2D, g_tipTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glBindTexture(GL_TEXTURE_2D, g_tipTex);
    if (tipFresh) {
        g_hudSkipped++;
        if (hud_compose_verify())
            hud_verify_compare("tooltip", tipPlate.rgba.data(), g_tipRGBA, sizeof g_tipRGBA);
    } else {
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SBTIP_W, SBTIP_H, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, g_tipRGBA);
    g_hudComposed++;
    hud_plate_store(tipPlate, g_tipTex, tipKey, g_tipRGBA, sizeof g_tipRGBA);
    }

    /* WHERE IT SITS. Right-aligned flush to the LEFT of the hovered control, top edges
       level, which is help.cpp:315-318's own placement. Clamped on screen after, the way
       help.cpp:325-331 clamps. */
    float ix0 = 0, iy0 = 0, ix1 = 0, iy1 = 0;
    if (g_sbHover == SBH_ITEM) {
        const int idx = sb_display_index(g_sbHoverCol,g_sbHoverSlot);
        if (!sb_item_rect(idx, &ix0, &iy0, &ix1, &iy1)) return;
    } else {
        /* The chrome controls have a hit test but no rect helper (the hit test works in
           DOS/HUD coordinates directly), so anchor to the POINTER for those rather than
           add a second geometry source that could drift from the first. */
        ix0 = g_mouseScrC; iy0 = g_mouseScrR;
        ix1 = ix0; iy1 = iy0;
    }
    /* The plate is rasterised in DOS pixels, so it is magnified by whatever a DOS pixel
       is worth in the HUD that is on screen. This used to be the window height over the
       200-row DOS screen, which is neither HUD's zoom.

       HALF a DOS pixel, though, not a whole one: at the full zoom the plate came out at
       twice the size it wants. At 1280x720 the 640 HUD drew "Med. Tank" at 88x44 beside a
       bar 160 wide and the longest name in the table at 228 across; halved they are 44x22
       and 114x22. sb_dos_px_half carries why the half is taken in whole steps. */
    const float sc = sb_dos_px_half();
    const float tw = (float)w * sc, th = (float)h * sc;
    g_tipDrawW = w; g_tipDrawH = h; g_tipDrawZoom = sc;
    float x1 = ix0 - 2.0f, x0 = x1 - tw;
    float y0 = iy0,        y1 = y0 + th;
    if (x0 < 0.0f) { x0 = 0.0f; x1 = tw; }
    if (y1 > (float)fbh) { y1 = (float)fbh; y0 = y1 - th; }

    const float u1 = (float)w / (float)SBTIP_W, v1 = (float)h / (float)SBTIP_H;
    glEnable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);          /* begin_overlay leaves blending off; opaque is also
                                     what 1995 draws -- a black plate, not a wash */
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex2f(x0, y0);
    glTexCoord2f(u1,   0.0f); glVertex2f(x1, y0);
    glTexCoord2f(u1,   v1);   glVertex2f(x1, y1);
    glTexCoord2f(0.0f, v1);   glVertex2f(x0, y1);
    glEnd();
}

unsigned char g_qdPx[SBQD_W * SBQD_H];
unsigned char g_qdRGBA[SBQD_W * SBQD_H * 4];
GLuint g_qdTex = 0;
int   g_qdDrawW = 0, g_qdDrawH = 0;
float g_qdDrawZoom = 0.0f;

void sb_draw_queue_digits(int fbw, int fbh)
{
    if (g_sb.GunPlayers) return;
    g_qdDrawW = g_qdDrawH = 0;
    g_qdDrawZoom = 0.0f;
    if (!g_sbQueueOn || sb_queue_empty() || !g_dbPack || !g_sbState.valid) return;
    const DB_Font* f = db_font(g_dbPack, "6POINT");
    if (!f) return;
    if (!g_qdTex) {
        glGenTextures(1, &g_qdTex);
        glBindTexture(GL_TEXTURE_2D, g_qdTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glEnable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    for (size_t i = 0; i < g_sbState.entry.size(); i++) {
        const SbEntry& e = g_sbState.entry[i];
        const int n = sb_queued(e);
        if (n <= 0) continue;
        float x0, y0, x1, y1;
        if (!sb_item_rect((int)i, &x0, &y0, &x1, &y1)) continue;
        char d[4]; snprintf(d, sizeof d, "%d", n > 9 ? 9 : n);
        const int w = db_string_width(f, d, DB_FONT6_XSPACING) + 3;
        const int hh = 9;                     /* hug the glyph; 6POINT is 6 tall */
        /* One texture serves every badge, so it is specified again only when this badge's
           digit or palette is not the one it holds already (hud_compose.h). */
        static HudPlate qdPlate;
        static HudKey qdKey;
        qdKey.clear(); qdKey.p(g_dbPack); qdKey.raw(g_dbPack->pal8, 768); qdKey.s(d);
        const bool qdFresh = hud_plate_fresh(qdPlate, g_qdTex, qdKey);
        if (!qdFresh || hud_compose_verify()) {
        DB_Surface surf; surf.w = SBQD_W; surf.h = SBQD_H; surf.px = g_qdPx;
        db_clip_reset(&surf);
        memset(g_qdPx, DB_BLACK, sizeof g_qdPx);
        unsigned char fp[16];
        db_font_palette(fp, DB_GREEN, DB_TBLACK);
        db_print(&surf, f, d, 2, 1, fp, DB_FONT6_XSPACING);
        db_line_h(&surf, 0, w - 1, 0,      DB_GREEN);
        db_line_h(&surf, 0, w - 1, hh - 1, DB_GREEN);
        db_line_v(&surf, 0,     0, hh - 1, DB_GREEN);
        db_line_v(&surf, w - 1, 0, hh - 1, DB_GREEN);
        {
            DB_Surface c; c.w = SBQD_W; c.h = SBQD_H; c.px = g_qdPx;
            db_clip_reset(&c);
            db_surface_to_rgba(&c, g_dbPack->pal8, g_qdRGBA, 0);
        }
        }
        glBindTexture(GL_TEXTURE_2D, g_qdTex);
        if (qdFresh) {
            g_hudSkipped++;
            if (hud_compose_verify())
                hud_verify_compare("queue digit", qdPlate.rgba.data(), g_qdRGBA, sizeof g_qdRGBA);
        } else {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SBQD_W, SBQD_H, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, g_qdRGBA);
        g_hudComposed++;
        hud_plate_store(qdPlate, g_qdTex, qdKey, g_qdRGBA, sizeof g_qdRGBA);
        }
        /* bottom-right of the cameo, the corner the build clock does not use. Same
           DOS-pixel magnification as the tooltip, and for the same reason: this plate is
           rasterised in DOS pixels too, so the digit has to keep its size relative to the
           cameo it is sitting on in either HUD. HALF a DOS pixel, though, not a whole
           one: at the full zoom the badge came out at twice the size it wants, 18x18 on a
           61x45 cameo at 1280x720 and 27x27 on the DOS bar's 96x72 one. */
        const float sc = sb_dos_px_half();
        const float dw = (float)w * sc, dh = (float)hh * sc;
        g_qdDrawW = w; g_qdDrawH = hh; g_qdDrawZoom = sc;
        const float qx1 = x1 - 1.0f, qx0 = qx1 - dw;
        const float qy1 = y1 - 1.0f, qy0 = qy1 - dh;
        const float u1 = (float)w / (float)SBQD_W, v1 = (float)hh / (float)SBQD_H;
        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, 0.0f); glVertex2f(qx0, qy0);
        glTexCoord2f(u1,   0.0f); glVertex2f(qx1, qy0);
        glTexCoord2f(u1,   v1);   glVertex2f(qx1, qy1);
        glTexCoord2f(0.0f, v1);   glVertex2f(qx0, qy1);
        glEnd();
    }
}

/* ---------- cnc_sidebar_enhanced.h ---------- */

unsigned char g_ehBar[EH_WIDTH*EH_MAX_H*4];
unsigned char g_ehHeader[EH_MAIN_W*H6_TAB_H*4];

float eh_smooth_progress(const SbEntry& e,float time){
    std::map<std::string,EH_Progress>::iterator found=g_ehProgress.find(e.name);
    if(found==g_ehProgress.end()){EH_Progress p={e.progress,e.progress,time};g_ehProgress[e.name]=p;return e.progress;}
    EH_Progress& p=found->second;
    float u=(time-p.at)/.12f;if(u<0)u=0;if(u>1)u=1;
    float value=p.from+(p.to-p.from)*u*u*(3-2*u);
    if(time<p.at||e.progress<p.to){p.from=p.to=e.progress;p.at=time;return e.progress;}
    if(e.progress!=p.to){p.from=value;p.to=e.progress;p.at=time;}
    return value;
}

void eh_cameo(unsigned char *dst,const char *name,const SbEntry *entry)
{
    memset(dst,0,64*48*4);
    const char *art=sb_art_name(name);
    const unsigned char *tdr=h6_tdr_find(art);
    const DB_Pack *cp=g_h6CamPack;
    const DB_Shape *cam=cp?db_shape(cp,art):0;
    if(!cam){cp=g_dbPack;cam=cp?db_shape(cp,art):0;}
    if(tdr)memcpy(dst,tdr,64*48*4);
    else if(cam&&cp){
        unsigned char pixels[64*48];memset(pixels,0,sizeof pixels);
        DB_Surface surf;db_surface_init(&surf,cam->w,cam->h,pixels);
        db_draw_shape(&surf,cam,0,0,0);
        int zoom=cam->w<=32?2:1;
        for(int y=0;y<48;y++)for(int x=0;x<64;x++){
            int sx=x/zoom,sy=y/zoom;if(sx>=cam->w||sy>=cam->h)continue;
            unsigned char pi=pixels[sy*cam->w+sx];if(!pi)continue;
            unsigned char *q=dst+(y*64+x)*4;
            memcpy(q,cp->pal8+pi*3,3);q[3]=255;
        }
    }
    if(!entry){hud_enhanced_gray(dst);return;}
    if(!entry->completed&&(entry->constructing||entry->onHold||entry->busy))
        hud_enhanced_clock(dst,eh_smooth_progress(*entry,g_sb.EffectTime?g_sb.EffectTime():0),entry->busy&&!entry->constructing&&!entry->onHold,g_sb.nod,g_sb.EffectTime?g_sb.EffectTime():0);
    if(cp&&(entry->completed||entry->onHold)){
        const DB_Shape *pip=db_shape(cp,"PIPS");
        if(pip){
            unsigned char pixels[64*48];memset(pixels,0,sizeof pixels);
            int w=cam?cam->w:64,h=cam?cam->h:48,z=w<=32?2:1;
            DB_Surface surf;db_surface_init(&surf,w,h,pixels);
            db_draw_shape_centered(&surf,pip,entry->completed?DB_PIP_READY:DB_PIP_HOLDING,w/2,h-pip->h-8);
            for(int y=0;y<48;y++)for(int x=0;x<64;x++)if(y/z<h&&x/z<w){
                unsigned char pi=pixels[(y/z)*w+x/z];if(pi){unsigned char *q=dst+(y*64+x)*4;memcpy(q,cp->pal8+pi*3,3);q[3]=255;}
            }
        }
    }
}

float g_ehqNow = 0;
float g_ehqStep = -1;
float g_ehqLastEffect = -1;
Uint64 g_ehqLastCounter = 0;
bool g_ehqLog = false;
unsigned char g_ehqStrip[EHQ_STRIP_W*EH_MAX_H*4];
unsigned char g_ehqCard[EHQ_W*EHQ_H*4];
unsigned char g_ehqCameo[64*48*4];
GLuint g_ehqTex = 0;

void ehq_clock_step(void)
{
    const float effect=g_sb.EffectTime?g_sb.EffectTime():0;
    float dt;
    if(g_ehqStep>=0){
        float ran=g_ehqLastEffect<0?0:effect-g_ehqLastEffect;if(ran<0)ran=0;
        dt=(g_ehqLastEffect<0?0:g_ehqStep)+ran;
    }else{
        const Uint64 now=SDL_GetPerformanceCounter();
        dt=g_ehqLastCounter?(float)((double)(now-g_ehqLastCounter)/(double)SDL_GetPerformanceFrequency()):0;
        g_ehqLastCounter=now;
        /* a stall (a save, a window drag) finishes a move rather than replaying it */
        if(dt<0)dt=0;
        if(dt>.25f)dt=.25f;
    }
    g_ehqLastEffect=effect;
    g_ehqNow+=dt;
}

void ehq_wanted(std::vector<EHQ_Item>& out)
{
    out.clear();
    if(g_sbSpectator||!g_sbState.valid)return;
    for(int cat=0;cat<SB_QCATS;cat++){
        int active=-1;
        for(size_t i=0;i<g_sbState.entry.size();i++){
            const SbEntry& e=g_sbState.entry[i];
            if(!ehq_built(e))continue;
            if(eh_category(e)==cat&&(e.constructing||e.onHold)&&!e.completed){active=(int)i;break;}
        }
        const std::deque<SbQItem>& q=g_sbQ[cat];
        const SbOpenStart& o=g_sbOpen[cat];
        size_t from=0;
        std::pair<int,int> lastKey(-1,-1);
        if(active>=0){
            const SbEntry& e=g_sbState.entry[active];
            const std::pair<int,int> key(e.btype,e.bid);
            int run;
            /* The front item's start, once the factory has it, IS the item in the factory
               until the pump next runs and pops it: count it once, not twice, and give
               the factory its run. */
            if(o.on&&o.queued&&o.key==key&&!q.empty()&&q.front().key==key){
                run=q.front().run;from=1;
                g_sbActiveRun[cat].key=key;g_sbActiveRun[cat].run=run;
            }else run=sb_active_run(cat,key);
            EHQ_Item it;it.key=ehq_card_key(key,run);
            snprintf(it.name,sizeof it.name,"%s",e.name);
            it.progress=e.progress;
            it.state=e.onHold?EHQ_HOLD:EHQ_BUILDING;
            it.count=1;
            out.push_back(it);lastKey=key;
        }
        for(size_t k=from;k<q.size();k++){
            const std::pair<int,int> key=q[k].key;
            if(key==lastKey){out.back().count++;continue;}
            const int i=sb_find_key(key);
            if(i<0||!ehq_built(g_sbState.entry[i]))continue;
            EHQ_Item it;it.key=ehq_card_key(key,q[k].run);
            snprintf(it.name,sizeof it.name,"%s",g_sbState.entry[i].name);
            it.progress=0;it.state=EHQ_WAITING;it.count=1;
            out.push_back(it);lastKey=key;
        }
    }
}

void ehq_update(int fbh)
{
    std::vector<EHQ_Item> want;ehq_wanted(want);
    /* OVERFLOW: the last place on the strip becomes a "+N" card counting the items that
       did not fit, so nothing in production is ever silently missing from it. */
    const int cap=ehq_capacity(fbh);
    if((int)want.size()>cap){
        int more=0;for(size_t i=cap-1;i<want.size();i++)more+=want[i].count;
        want.resize(cap-1);
        EHQ_Item it;it.key=std::make_pair(-1,-1);strcpy(it.name,"+");it.progress=0;it.state=EHQ_MORE;it.count=more;
        want.push_back(it);
    }
    /* departures first: anything no longer wanted turns round and slides back in */
    for(size_t c=0;c<g_ehqCards.size();c++){
        EHQ_Card& k=g_ehqCards[c];
        bool found=false;
        for(size_t w=0;w<want.size();w++)if(want[w].key==k.key){found=true;break;}
        if(!found&&!k.leaving){
            /* finished rather than cancelled: it leaves full. A building waits completed
               for placement, so the engine says so; a unit is out of the factory the tick
               after it completes and is caught only when a frame lands on that tick, so
               otherwise it leaves on its last reading, which in play is the high nineties */
            for(size_t i=0;i<g_sbState.entry.size();i++){
                const SbEntry& e=g_sbState.entry[i];
                if(e.btype==(k.key.first&255)&&e.bid==k.key.second&&e.completed){k.progress=k.progFrom=1;k.progAt=g_ehqNow-1;}
            }
            k.leaving=true;k.outFrom=ehq_out(k);k.outTo=0;k.outAt=g_ehqNow;k.outDur=EHQ_IN_S;
        }
    }
    /* arrivals, and returns: a card already on its way back in comes straight back out */
    std::vector<EHQ_Card> next;
    for(size_t w=0;w<want.size();w++){
        const EHQ_Item& it=want[w];
        EHQ_Card *old=0;
        for(size_t c=0;c<g_ehqCards.size();c++)if(g_ehqCards[c].key==it.key){old=&g_ehqCards[c];break;}
        EHQ_Card k;
        if(old){
            k=*old;
            if(k.leaving){k.leaving=false;k.outFrom=ehq_out(k);k.outTo=1;k.outAt=g_ehqNow;k.outDur=EHQ_OUT_S;}
        }else{
            k=EHQ_Card();k.key=it.key;k.outFrom=0;k.outTo=1;k.outAt=g_ehqNow;k.outDur=EHQ_OUT_S;
            k.slotFrom=k.slotTo=-1;k.index=-1;
        }
        /* the engine moves progress fifteen times a second; the clock and the figure
           glide between readings on the presentation clock, and snap when it goes back
           (the next item of a kind started) */
        if(!old||it.progress<ehq_progress(k)){k.progFrom=it.progress;k.progAt=g_ehqNow-1;}
        else if(it.progress!=k.progress){k.progFrom=ehq_progress(k);k.progAt=g_ehqNow;}
        snprintf(k.name,sizeof k.name,"%s",it.name);k.progress=it.progress;k.count=it.count;k.state=it.state;
        next.push_back(k);
    }
    /* a leaving card keeps its place in the column until it is gone, so the cards below
       wait for the space and then close it, rather than sliding under a card still there */
    for(size_t c=0;c<g_ehqCards.size();c++){
        const EHQ_Card& k=g_ehqCards[c];
        if(!k.leaving)continue;
        if(ehq_out(k)<=0&&g_ehqNow>=k.outAt+k.outDur)continue;   /* home: gone */
        size_t at=k.index<0?next.size():(size_t)k.index;if(at>next.size())at=next.size();
        next.insert(next.begin()+at,k);
    }
    for(size_t i=0;i<next.size();i++){
        EHQ_Card& k=next[i];
        if(k.slotTo<0){k.slotFrom=k.slotTo=(float)i;k.slotAt=g_ehqNow;}
        else if(k.slotTo!=(float)i){k.slotFrom=ehq_slot(k);k.slotTo=(float)i;k.slotAt=g_ehqNow;}
        k.index=(int)i;
    }
    g_ehqCards.swap(next);
}

unsigned char g_ehVerify[EH_WIDTH*EH_MAX_H*4];
unsigned char g_ehRadarShown[EH_RADAR_W*EH_RADAR_H*4];

/* Exactly what eh_cameo reads for one cameo. The smoothed progress is asked for under the
   very condition eh_cameo asks for it; eh_smooth_progress gives the same answer to a
   second question in the same frame, so a compose that follows sees the same value. */
void eh_cameo_key(HudKey& key,const char *name,const SbEntry *entry)
{
    key.s(name);
    if(!entry){key.i(-1);return;}
    key.i(entry->completed?1:0);key.i(entry->constructing?1:0);key.i(entry->onHold?1:0);key.i(entry->busy?1:0);
    if(!entry->completed&&(entry->constructing||entry->onHold||entry->busy)){
        const float t=g_sb.EffectTime?g_sb.EffectTime():0;
        key.f(eh_smooth_progress(*entry,t));key.f(t);key.i(g_sb.nod?1:0);
    }
}

/* The strip's cards into g_ehqStrip, as the queue lays them out at g_ehqNow. */
void ehq_compose(int h)
{
    memset(g_ehqStrip,0,(size_t)EHQ_STRIP_W*h*4);
    for(size_t c=0;c<g_ehqCards.size();c++){
        const EHQ_Card& k=g_ehqCards[c];
        const float out=ehq_out(k),slot=ehq_slot(k);
        const int cx=EHQ_X+(int)floorf((1-out)*EHQ_HIDE+.5f);
        const int cy=EHQ_TOP+(int)floorf(slot*EHQ_PITCH+.5f);
        const unsigned char *cameo=0;
        if(k.state!=EHQ_MORE){
            SbEntry plain;memset(plain.name,0,sizeof plain.name);snprintf(plain.name,sizeof plain.name,"%s",k.name);
            plain.progress=0;plain.completed=plain.constructing=plain.onHold=plain.busy=false;
            eh_cameo(g_ehqCameo,k.name,&plain);cameo=g_ehqCameo;
        }
        hud_enhanced_queue_card(g_ehqCard,g_h6Pack,cameo,ehq_progress(k),k.state,k.count,g_sb.nod,g_sb.EffectTime?g_sb.EffectTime():0);
        for(int y=0;y<EHQ_H;y++){
            const int ty=cy+y;if(ty<0||ty>=h)continue;
            for(int x=0;x<EHQ_W;x++){
                const int tx=cx+x;if(tx<0||tx>=EHQ_STRIP_W)continue;
                const unsigned char *q=g_ehqCard+(y*EHQ_W+x)*4;
                if(q[3])memcpy(g_ehqStrip+((size_t)ty*EHQ_STRIP_W+tx)*4,q,4);
            }
        }
    }
}

void ehq_draw(float barX,float barY,float sc,int fbh)
{
    ehq_update(fbh);
    char head[96];
    snprintf(head,sizeof head,"HUDQ|t=%.4f|cap=%d|n=%d",g_ehqNow,ehq_capacity(fbh),(int)g_ehqCards.size());
    g_ehqLine=head;
    if(g_ehqCards.empty()){if(g_ehqLog){printf("%s\n",head);fflush(stdout);}return;}
    const int h=hud_enhanced_height(g_h6Rows);
    /* The key holds every card's place, state, count, name and progress, and the time
       where a card draws a clock, whose clouds move with it. */
    HudKey& key=g_ehqKey;key.clear();key.p(g_h6Pack);key.p(g_h6CamPack);key.p(g_dbPack);key.i(h);key.i(g_sb.nod?1:0);
    const float time=g_sb.EffectTime?g_sb.EffectTime():0;
    for(size_t c=0;c<g_ehqCards.size();c++){
        const EHQ_Card& k=g_ehqCards[c];
        const float out=ehq_out(k),slot=ehq_slot(k);
        const int cx=EHQ_X+(int)floorf((1-out)*EHQ_HIDE+.5f);
        const int cy=EHQ_TOP+(int)floorf(slot*EHQ_PITCH+.5f);
        key.i(cx);key.i(cy);key.i(k.state);key.i(k.count);key.s(k.name);key.f(ehq_progress(k));
        if(k.state==EHQ_BUILDING||k.state==EHQ_HOLD)key.f(time);
        char one[96];
        const int pct=k.state==EHQ_BUILDING||k.state==EHQ_HOLD?(int)floorf(ehq_progress(k)*100):0;
        snprintf(one,sizeof one,"|%s:%d:%d:%c:x=%d:y=%d:out=%.3f%s",k.name,k.count,pct,"BHWM"[k.state],
                 (int)(barX+cx*sc),(int)(barY+cy*sc),out,k.leaving?":leaving":"");
        g_ehqLine+=one;
    }
    if(g_ehqLog){printf("%s\n",g_ehqLine.c_str());fflush(stdout);}
    HudSurface& surf=g_ehqSurf;hud_surface_register(surf,"ehq strip",&g_ehqTex);
    const size_t n=(size_t)EHQ_STRIP_W*h*4;
    if(hud_surface_fresh(surf,key)){
        g_hudSkipped++;
        if(hud_compose_verify()){
            memcpy(g_ehVerify,g_ehqStrip,n);ehq_compose(h);
            hud_verify_compare("ehq strip",g_ehVerify,g_ehqStrip,n);memcpy(g_ehqStrip,g_ehVerify,n);
        }
    }else{
        ehq_compose(h);h6_upload(&g_ehqTex,g_ehqStrip,EHQ_STRIP_W,h);g_hudComposed++;hud_surface_store(surf,key);
    }
    h6_tex_quad(g_ehqTex,EHQ_STRIP_W,h,barX,barY,barX+EHQ_STRIP_W*sc,barY+h*sc);
}

/* The cameos of the visible slots, then the bar, into g_ehBar. */
void eh_bar_compose(EH_State& state)
{
    for(int row=0;row<g_h6Rows;row++)for(int col=0;col<2;col++){
        int at=2*(g_ehTop[g_ehCategory]+row)+col;if(at>=(int)g_ehItems.size())continue;
        const EH_Display& d=g_ehItems[at];int slot=row*2+col;
        const SbEntry *e=d.engine>=0?&g_sbState.entry[d.engine]:0;
        eh_cameo(g_h6Cameo[slot],d.name,e);
    }
    hud_enhanced_bar(g_ehBar,g_h6Pack,&state);
}

/* Where the bar will stand in the frame now being made, told to seen_mask.h so that nothing
   is lit under it. Its texture is last frame's; the shape of it changes with the rows alone,
   and a drawer that slides, or one the database page has sent away, is not counted. */
static int g_ehBarDrawnH=0;
void eh_bar_covers(int fbw,int fbh)
{
    if(!sb_enabled()||!eh_enabled()||rah_enabled()||g_h6SlideX||g_h6SlideTarget||!g_h6TexBar||fbw<1||fbh<1)return;
    sb_layout(fbw,fbh);
    const int h=hud_enhanced_height(g_h6Rows);
    if(h!=g_ehBarDrawnH)return;
    const float x=g_dbX0-73*g_h6Scale,y=g_dbY0;
    SeenBar& b=g_seenBar;
    b.x0=x/fbw;b.x1=(x+EH_WIDTH*g_h6Scale)/fbw;
    b.y1=1-y/fbh;b.y0=1-(y+h*g_h6Scale)/fbh;
    b.u=(float)EH_WIDTH/H6_POT_W;b.v=(float)h/H6_POT_H;b.tex=g_h6TexBar;
}

void eh_draw_panel(const H6_State& original,int fbw,int fbh)
{
    EH_State state;memset(&state,0,sizeof state);state.base=original;state.rows=g_h6Rows;
    memset(state.base.slot,0,sizeof state.base.slot);
    eh_refresh();
    /* The bar's key: every field hud_enhanced_bar reads, each cameo's own inputs and the
       radar's pixels. The credits and the header plates' frames live in the same struct
       but are drawn by the plates, so they stay out of it. */
    HudKey& key=g_ehKey;key.clear();key.p(g_h6Pack);key.p(g_h6CamPack);key.p(g_dbPack);key.i(hud640_cell_frame_on);
    for(int row=0;row<g_h6Rows;row++)for(int col=0;col<2;col++){
        int at=2*(g_ehTop[g_ehCategory]+row)+col;if(at>=(int)g_ehItems.size())continue;
        const EH_Display& d=g_ehItems[at];int slot=row*2+col;
        const SbEntry *e=d.engine>=0?&g_sbState.entry[d.engine]:0;
        key.i(slot);eh_cameo_key(key,d.name,e);
        state.base.slot[slot].used=1;state.base.slot[slot].rgba=g_h6Cameo[slot];state.base.slot[slot].progress=-1;
    }
    state.tool_frame[0]=g_sbSpectator?-1:sb_frame_for(SBH_REPAIR,-1,g_sbRepairOn);
    state.tool_frame[1]=g_sbSpectator?-1:sb_frame_for(SBH_SELL,-1,g_sbSellOn);
    state.tool_frame[2]=g_sbSpectator?-1:sb_frame_for(SBH_POWER,-1,g_sbPowerOn);
    state.tool_hover[0]=g_sbHover==SBH_REPAIR;state.tool_hover[1]=g_sbHover==SBH_SELL;state.tool_hover[2]=g_sbHover==SBH_POWER;
    for(int i=0;i<4;i++){state.category_frame[i]=sb_frame_for(SBH_CATEGORY,i,g_ehCategory==i);state.category_hover[i]=g_sbHover==SBH_CATEGORY&&g_sbHoverCol==i;}
    {
        const H6_State& b=state.base;
        key.i(state.rows);key.i(b.rows);key.i(b.power_level);key.i(b.power_color);key.i(b.power_drain_level);
        key.i(b.radar_active);key.i(b.radar_rgba?1:0);key.i(b.nod);key.i(g_sb.nod?1:0);
        for(int a=0;a<4;a++)key.i(b.arrow_frame[a]);
        for(int k=0;k<3;k++){key.i(state.tool_frame[k]);key.i(state.tool_hover[k]);}
        for(int k=0;k<4;k++){key.i(state.category_frame[k]);key.i(state.category_hover[k]);}
    }
    const bool radar=state.base.radar_active&&state.base.radar_rgba;
    int h=hud_enhanced_height(g_h6Rows);
    HudSurface& surf=g_ehBarSurf;hud_surface_register(surf,"eh bar",&g_h6TexBar);
    if(hud_surface_fresh(surf,key)){
        /* Only the radar's pixels can differ now: the minimap rectangle is composed again
           on its own (hud_enhanced_map_region) and only its rows are sent. */
        if(radar&&memcmp(g_ehRadarShown,state.base.radar_rgba,sizeof g_ehRadarShown)){
            hud_enhanced_map_region(g_ehBar,g_h6Pack,&state);
            memcpy(g_ehRadarShown,state.base.radar_rgba,sizeof g_ehRadarShown);
            h6_upload_rows(&g_h6TexBar,g_ehBar,EH_WIDTH,h,31,31+EH_RADAR_H);hud_surface_store(surf,key);
            g_hudRadarPatches++;
        }
        g_hudSkipped++;
        if(hud_compose_verify()){
            const size_t n=(size_t)EH_WIDTH*h*4;memcpy(g_ehVerify,g_ehBar,n);eh_bar_compose(state);
            hud_verify_compare("eh bar",g_ehVerify,g_ehBar,n);memcpy(g_ehBar,g_ehVerify,n);
        }
    }else{
        eh_bar_compose(state);h6_upload(&g_h6TexBar,g_ehBar,EH_WIDTH,h);g_hudComposed++;hud_surface_store(surf,key);
        if(radar)memcpy(g_ehRadarShown,state.base.radar_rgba,sizeof g_ehRadarShown);
    }
    /* Half-opacity cameos must blend even after a world cutout alpha test. */
    GLboolean alphaTest=glIsEnabled(GL_ALPHA_TEST);glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);glColor4f(1,1,1,1);
    float x=g_dbX0-73*g_h6Scale,y=g_dbY0,sc=g_h6Scale;
    /* the queue strip first, so the panel's edge covers a card sliding under it */
    ehq_clock_step();
    ehq_draw(x,y,sc,fbh);
    h6_tex_quad(g_h6TexBar,EH_WIDTH,h,x,y,x+EH_WIDTH*sc,y+h*sc);
    g_ehBarDrawnH=h;
    struct Header {const char *label;int value,frame,width;float x;GLuint *texture;};
    const int leftWidth=fbw<664*sc?148:160;
    Header tabs[]={
        {0,original.credits,original.credits_frame,160,fbw-344*sc,&g_h6TexCred},
        {"OPTIONS",0,original.options_frame,leftWidth,0,&g_h6TexOpt},
        {"DATABASE",0,original.database_frame,leftWidth,leftWidth*sc,&g_h6TexDb},
        {"SIDEBAR",0,original.sidebar_frame,184,fbw-184*sc,&g_h6TexSide}
    };
    for(int i=0;i<4;i++){
        if(i==2&&!codex_available())continue;
        Header& t=tabs[i];
        const int wide=t.width==184?1:t.width==148?148:0;
        HudSurface& hs=g_ehHeadSurf[i];hud_surface_register(hs,"eh header",t.texture);
        HudKey& hk=g_ehHeadKey;hk.clear();hk.p(g_h6Pack);hk.s(t.label);hk.i(t.value);hk.i(t.frame);hk.i(wide);hk.i(t.width);
        const size_t n=(size_t)t.width*17*4;
        if(hud_surface_fresh(hs,hk)){
            g_hudSkipped++;
            if(hud_compose_verify()){hud_enhanced_tab(g_ehHeader,g_h6Pack,t.label,t.value,t.frame,wide);hud_verify_compare("eh header",hs.pixels.data(),g_ehHeader,n);}
        }else{
            hud_enhanced_tab(g_ehHeader,g_h6Pack,t.label,t.value,t.frame,wide);
            h6_upload(t.texture,g_ehHeader,t.width,17);g_hudComposed++;hud_surface_store(hs,hk,g_ehHeader,n);
        }
        if(i==3&&g_sbCodexUp)glColor4f(.42f,.42f,.44f,1);
        h6_tex_quad(*t.texture,t.width,17,t.x,y,t.x+t.width*sc,y+17*sc);
        glColor4f(1,1,1,1);
    }
    /* Retain the meter diagnostics used by the power gates. Read off g_ehBar on every
       frame, composed this frame or not: an unchanged bar reads the same. */
    int *counts=g_sbDrawnHudCount;counts[0]=counts[1]=counts[2]=0;
    for(int py=275;py<h-30;py++)for(int px=73;px<90;px++){
        const unsigned char *q=g_ehBar+(py*EH_WIDTH+px)*4;if(!q[3])continue;int r=q[0],g=q[1],b=q[2];
        if(g>r+24&&g>b+24)counts[0]++;
        else if(r>b+24&&abs(r-g)<=8)counts[1]++;
        else if(r>g*2+24&&r>b*2+24)counts[2]++;
    }
    g_sbDrawnHudPower=counts[0]+counts[1]+counts[2]==0?-1:counts[2]>=counts[1]&&counts[2]>=counts[0]?2:counts[1]>=counts[0]?1:0;
    glDisable(GL_TEXTURE_2D);if(alphaTest)glEnable(GL_ALPHA_TEST);
}

/* ---------- cnc_sidebar_ra_enhanced.h ---------- */

unsigned char g_rahBar[RAH_W*RAH_H*4],g_rahWing[RAH_WING_W*RAH_WING_H*4],g_rahHeader[RAH_W*17*4];
GLuint g_rahTex=0,g_rahWingTex=0,g_rahHeadTex[5]={0};

const unsigned char *rah_cameo_plain(const char *name){
 const char *art=sb_art_name(name);std::vector<unsigned char>& out=g_rahCameos[art];if(!out.empty())return out.data();
 out.assign(64*48*4,0);const DB_Pack *p=g_ra95Pack;const DB_Shape *a=p?db_shape(p,art):0;
 if(!a){p=g_dbPack;a=p?db_shape(p,art):0;}if(!a){g_rahCameoNone.insert(art);return out.data();}
 std::vector<unsigned char> ix(a->w*a->h);DB_Surface surf;db_surface_init(&surf,a->w,a->h,ix.data());db_draw_shape(&surf,a,0,0,0);
 for(int y=0;y<48;y++)for(int x=0;x<64;x++){unsigned c=ix[(y*a->h/48)*a->w+x*a->w/64];unsigned char *q=out.data()+(y*64+x)*4;memcpy(q,p->pal8+c*3,3);q[3]=255;}
 return out.data();
}

void rah_cameo(RAH_Surface dst,const EH_Display& d,int x,int y){
 const SbEntry *e=d.engine>=0?&g_sbState.entry[d.engine]:0;unsigned char image[RAH_CW*RAH_CH*4];RAH_Surface c={image,RAH_CW,RAH_CH};memset(image,0,sizeof image);
 rah_raw(c,rah_cameo_plain(d.name),64,48,0,0,RAH_CW,RAH_CH);
 if(!e){for(int k=0;k<RAH_CW*RAH_CH;k++){unsigned char *q=image+k*4;q[0]=q[1]=q[2]=(q[0]*3+q[1]*6+q[2])/10;q[3]=128;}}
 else if(!e->completed&&(e->constructing||e->onHold||e->busy)){
  const float tm=g_sb.EffectTime?g_sb.EffectTime():0;const float progress=e->constructing||e->onHold?eh_smooth_progress(*e,tm):0;
  const double tau=6.283185307179586,angle=std::max(0.f,std::min(1.f,progress))*tau;
  for(int yy=0;yy<RAH_CH;yy++)for(int xx=0;xx<RAH_CW;xx++){
   double dx=xx+.5-RAH_CW*.5,dy=yy+.5-RAH_CH*.5,a=atan2(dy,dx)+tau*.25;if(a<0)a+=tau;if(a>=tau)a-=tau;
   unsigned char *q=image+(yy*RAH_CW+xx)*4;
   if(a>=angle){double v=(xx+yy)/(double)(RAH_CW+RAH_CH);const double tint[2][3]={{10+7*v,28+11*v,65+13*v},{65+21*v,7+7*v,5+2*v}};double alpha=.90-.08*sin(v*3.14159);for(int k=0;k<3;k++)q[k]=(unsigned char)(q[k]*(1-alpha)+tint[g_sb.nod?1:0][k]*alpha);}
   double vx=sin(angle),vy=-cos(angle),along=dx*vx+dy*vy,dist=fabs(dx*vy-dy*vx);
   if(progress>0&&along>=0&&dist<2.5){double a=(dist<1.5?.75:.22)*(0.85+.15*sin(tm*4));const int col[2][3]={{141,173,212},{236,102,82}};for(int k=0;k<3;k++)q[k]=(unsigned char)(q[k]*(1-a)+col[g_sb.nod?1:0][k]*a);}
  }
 }
 rah_raw(dst,image,RAH_CW,RAH_CH,x,y,RAH_CW,RAH_CH);
 if(e&&(e->completed||e->onHold))rah_text(dst,e->completed?"READY":"HOLD",x+40,y+24,"gold",true);
 if(g_sbHoverCol>=0&&g_sbHoverSlot>=0){const EH_Display *h=eh_display(g_sbHoverCol,g_sbHoverSlot);if(h&&!strcmp(h->name,d.name)&&(g_sbHover==SBH_ITEM||g_sbHover==SBH_LOCKED))rah_outline(dst,x,y,RAH_CW,RAH_CH);}
}

unsigned char g_rahUnder[RAH_W*RAH_H*4],g_rahVerify[RAH_W*RAH_H*4];
RAH_RadarShown g_rahRadarShown;

/* Exactly what rah_cameo (or the empty cell) reads for cell k. The smoothed progress is
   asked for under the very condition rah_cameo asks for it, and eh_smooth_progress gives
   the same answer to a second question in the same frame, so the compose that may follow
   sees the same value. The time goes in only where the sweep line's pulse is drawn. */
void rah_cell_key(HudKey& key,int k,const char *outlined){
 key.clear();const int at=g_ehTop[g_ehCategory]*2+k;
 if(at>=(int)g_ehItems.size()){key.i(-2);return;}
 const EH_Display& d=g_ehItems[at];key.s(d.name);key.i(g_sb.nod?1:0);
 const SbEntry *e=d.engine>=0?&g_sbState.entry[d.engine]:0;
 if(!e)key.i(-1);
 else{
  key.i(e->completed?1:0);key.i(e->constructing?1:0);key.i(e->onHold?1:0);key.i(e->busy?1:0);
  if(!e->completed&&(e->constructing||e->onHold||e->busy)){
   const float tm=g_sb.EffectTime?g_sb.EffectTime():0;const float progress=e->constructing||e->onHold?eh_smooth_progress(*e,tm):0;
   key.f(progress);if(progress>0)key.f(tm);
  }
 }
 key.i(outlined&&!strcmp(outlined,d.name)?1:0);
}

void rah_bar_compose(const H6_State& st,bool keepUnder){
 memset(g_rahBar,0,sizeof g_rahBar);const int height=rah_height(g_h6Rows),base=height-49,foot=height-33;RAH_Surface s={g_rahBar,RAH_W,height};
 rah_art(s,"map",0,18);rah_bar_radar(s,st);
 char bodyName[16]="body",glassName[16]="glass";if(g_h6Rows<6){snprintf(bodyName,sizeof bodyName,"body%d",g_h6Rows);snprintf(glassName,sizeof glassName,"glass%d",g_h6Rows);}const H6_Asset *glass=hud640_asset(g_raHudPack,glassName);const int gy=height-glass->h,limit=base-gy-22;rah_art(s,bodyName,0,205);rah_art(s,glassName,0,gy);
 int produced=std::max(0,g_sbState.powerProduced),drained=std::max(0,g_sbState.powerDrained),status=drained>produced*2?2:drained>produced?1:0;
 const int cols[3][2][3]={{{89,255,85},{0,170,0}},{{239,174,85},{215,121,16}},{{255,0,0},{178,0,0}}};int ph=rah_power_height(produced,limit),dh=rah_power_height(drained,limit);
 for(int k=0;k<2;k++)if(ph)rah_rect(s,10+k*2,base-ph,2,ph+1,cols[status][k][0],cols[status][k][1],cols[status][k][2]);
 rah_art(s,"demand",2,base-dh-4);rah_art(s,"corner",0,205);
 static const char *cats[]={"STRUCTURES","INFANTRY","VEHICLES","AIRCRAFT","SHIPS"},*icons[]={"structures","infantry","vehicles","aircraft","ships"};
 for(int k=0;k<5;k++){rah_art(s,"tab",32+31*k,229,rah_skin(SBH_CATEGORY,k,g_ehCategory==k));rah_art(s,icons[k],36+31*k,234);}
 rah_text(s,cats[g_ehCategory],112,263,"gold",true);eh_refresh();
 if(keepUnder)memcpy(g_rahUnder+(size_t)RAH_GRID_Y*RAH_W*4,g_rahBar+(size_t)RAH_GRID_Y*RAH_W*4,(size_t)(foot-RAH_GRID_Y)*RAH_W*4);
 for(int k=0;k<g_h6Rows*2;k++)rah_bar_cell(s,k);
 char readout[64];snprintf(readout,sizeof readout,"%d/%d",produced,drained);rah_well(s,30,foot,114,16);rah_text(s,readout,87,foot+4,"gold",true,110);
 const int maxTop=std::max(0,((int)g_ehItems.size()+1)/2-g_h6Rows);
 if(maxTop>0)for(int k=0;k<2;k++){SbHit hit=k?SBH_DOWN:SBH_UP;bool disabled=k?g_ehTop[g_ehCategory]>=maxTop:g_ehTop[g_ehCategory]<=0;int x=k?176:152;rah_art(s,"scroll",x,foot,rah_skin(hit,0,false,disabled));rah_scroll_arrow(s,x+9,foot+5,k!=0,disabled?"muted":"font");}
}

/* A TOOL THAT IS ON IS LIT: its plate takes the approved active frame and its icon the
   HUD's gold ink, the pair the mission timer's plate lights with. The active plate alone is
   a lighter grey, and a lightning button that only turned a shade lighter did not read as
   on beside Tiberian Dawn's, whose plate turns orange. The icon keeps its own dark outline
   and shading: only its light body takes the gold, scaled by how light it was. */
void rah_tool_icon(RAH_Surface s,const char *name,int x,int y,bool lit){
 const H6_Asset *a=hud640_asset(g_raHudPack,name);if(!a)return;
 if(!lit||a->w>32||a->h>32){rah_art(s,name,x,y);return;}
 unsigned char px[32*32*4];
 for(int yy=0;yy<a->h;yy++)for(int xx=0;xx<a->w;xx++){
  const unsigned char *q=a->rgba+((size_t)yy*a->w*a->frames+xx)*4;unsigned char *o=px+(yy*a->w+xx)*4;memcpy(o,q,4);
  const int lum=(q[0]+q[1]+q[2])/3;
  if(q[3]&&lum>=96){o[0]=(unsigned char)std::min(255,231*lum/224);o[1]=(unsigned char)std::min(255,167*lum/224);o[2]=0;}
 }
 rah_raw(s,px,a->w,a->h,x,y,a->w,a->h);
}

void rah_wing_compose(void){
 memset(g_rahWing,0,sizeof g_rahWing);RAH_Surface wing={g_rahWing,85,165};rah_art(wing,"wing",0,0);
 static const char *tools[]={"repair","sell","power"};bool modes[]={g_sbRepairOn,g_sbSellOn,g_sbPowerOn};SbHit hits[]={SBH_REPAIR,SBH_SELL,SBH_POWER};
 for(int k=0;k<3;k++){const bool disabled=g_sbSpectator||(k==0&&!g_sbState.repairEnabled)||(k==1&&!g_sbState.sellEnabled);rah_art(wing,"tool",21,23+42*k,rah_skin(hits[k],-1,modes[k],disabled));rah_tool_icon(wing,tools[k],29,31+42*k,modes[k]&&!disabled);}
}

/* Bring the plate's texture to what (art, w, frame, text, font) describe, composing only
   when the texture does not already show it. */
void rah_header_plate(int k,const char *art,int w,int frame,const char *text,const char *font,int maxw){
 HudSurface& surf=g_rahHeadSurf[k];hud_surface_register(surf,"rah header",&g_rahHeadTex[k]);
 HudKey& key=g_rahHeadKey;key.clear();key.p(g_raHudPack);key.s(art);key.i(w);key.i(frame);key.s(text);key.s(font);key.i(maxw);
 const size_t n=(size_t)w*17*4;
 if(hud_surface_fresh(surf,key)){
  g_hudSkipped++;
  if(hud_compose_verify()){rah_header_compose(art,w,frame,text,font,maxw);hud_verify_compare("rah header",surf.pixels.data(),g_rahHeader,n);}
  return;
 }
 rah_header_compose(art,w,frame,text,font,maxw);h6_upload(&g_rahHeadTex[k],g_rahHeader,w,17);g_hudComposed++;hud_surface_store(surf,key,g_rahHeader,n);
}

void rah_draw_panel(const H6_State& st,int fbw,int fbh){
 const int height=rah_height(g_h6Rows),base=height-49;
 eh_refresh();
 /* What the power gates read (G69), and the readout, worked out whether or not the bar is
    composed this frame. */
 char glassName[16]="glass";if(g_h6Rows<6)snprintf(glassName,sizeof glassName,"glass%d",g_h6Rows);const H6_Asset *glass=hud640_asset(g_raHudPack,glassName);const int gy=height-glass->h,limit=base-gy-22;
 const int produced=std::max(0,g_sbState.powerProduced),drained=std::max(0,g_sbState.powerDrained),status=drained>produced*2?2:drained>produced?1:0,ph=rah_power_height(produced,limit);
 char readout[64];snprintf(readout,sizeof readout,"%d/%d",produced,drained);
 /* the bar's frame key: everything rah_bar_compose reads outside the cells and the radar */
 const int cells=g_h6Rows*2,maxTop=std::max(0,((int)g_ehItems.size()+1)/2-g_h6Rows);
 HudKey& key=g_rahKey;key.clear();key.p(g_raHudPack);key.i(g_h6Rows);key.i(height);key.i(produced);key.i(drained);key.i(g_sb.nod?1:0);key.i(g_ehCategory);
 for(int k=0;k<5;k++)key.i(rah_skin(SBH_CATEGORY,k,g_ehCategory==k));
 key.i(maxTop);
 if(maxTop>0)for(int k=0;k<2;k++){SbHit hit=k?SBH_DOWN:SBH_UP;bool disabled=k?g_ehTop[g_ehCategory]>=maxTop:g_ehTop[g_ehCategory]<=0;key.i(disabled?1:0);key.i(rah_skin(hit,0,false,disabled));}
 const char *outlined=rah_outlined_name();
 for(int k=0;k<cells;k++)rah_cell_key(g_rahCellKey[k],k,outlined);
 HudSurface& bar=g_rahBarSurf;hud_surface_register(bar,"rah bar",&g_rahTex);
 const bool barFresh=hud_surface_fresh(bar,key);
 int dirty0=height,dirty1=0;
 if(!barFresh){
  rah_bar_compose(st,true);rah_radar_shown_note(st);
  for(int k=0;k<cells;k++)g_rahCellShown[k]=g_rahCellKey[k].b;
  g_hudComposed++;
 }else{
  RAH_Surface s={g_rahBar,RAH_W,height};
  if(!rah_radar_shown_same(st)){rah_bar_radar(s,st);rah_radar_shown_note(st);g_hudRadarPatches++;dirty0=std::min(dirty0,RAH_RADAR_Y);dirty1=std::max(dirty1,RAH_RADAR_Y+RAH_RADAR_H);}
  for(int k=0;k<cells;k++){
   if(g_rahCellShown[k]==g_rahCellKey[k].b)continue;
   const int x=RAH_GRID_X+(k%2)*RAH_DX,y=RAH_GRID_Y+(k/2)*RAH_DY;
   for(int yy=y;yy<y+RAH_CH;yy++)memcpy(g_rahBar+((size_t)yy*RAH_W+x)*4,g_rahUnder+((size_t)yy*RAH_W+x)*4,(size_t)RAH_CW*4);
   rah_bar_cell(s,k);g_rahCellShown[k]=g_rahCellKey[k].b;g_hudCellPatches++;dirty0=std::min(dirty0,y);dirty1=std::max(dirty1,y+RAH_CH);
  }
  g_hudSkipped++;
  if(hud_compose_verify()){
   const size_t n=(size_t)height*RAH_W*4;memcpy(g_rahVerify,g_rahBar,n);rah_bar_compose(st,false);
   hud_verify_compare("rah bar",g_rahVerify,g_rahBar,n);memcpy(g_rahBar,g_rahVerify,n);
  }
 }
 /* the wing: the three tool plates, as rah_skin draws them */
 HudKey& wkey=g_rahWingKey;wkey.clear();wkey.p(g_raHudPack);
 {bool modes[]={g_sbRepairOn,g_sbSellOn,g_sbPowerOn};SbHit hits[]={SBH_REPAIR,SBH_SELL,SBH_POWER};
  for(int k=0;k<3;k++){wkey.i(modes[k]?1:0);wkey.i(rah_skin(hits[k],-1,modes[k],g_sbSpectator||(k==0&&!g_sbState.repairEnabled)||(k==1&&!g_sbState.sellEnabled)));}}
 HudSurface& wingSurf=g_rahWingSurf;hud_surface_register(wingSurf,"rah wing",&g_rahWingTex);
 const bool wingFresh=hud_surface_fresh(wingSurf,wkey);
 if(!wingFresh)rah_wing_compose();
 else{g_hudSkipped++;if(hud_compose_verify()){unsigned char kept[sizeof g_rahWing];memcpy(kept,g_rahWing,sizeof kept);rah_wing_compose();hud_verify_compare("rah wing",kept,g_rahWing,sizeof kept);memcpy(g_rahWing,kept,sizeof kept);}}
 glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_TEXTURE_BIT|GL_CURRENT_BIT);glDisable(GL_ALPHA_TEST);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glEnable(GL_TEXTURE_2D);glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);glColor4f(1,1,1,1);
 const float sc=g_h6Scale,x=g_dbX0,y=g_dbY0;
 if(!wingFresh){h6_upload(&g_rahWingTex,g_rahWing,85,165);g_hudComposed++;hud_surface_store(wingSurf,wkey);}
 h6_tex_quad(g_rahWingTex,85,165,x-63*sc,y+27*sc,x+22*sc,y+192*sc);
 if(!barFresh){h6_upload(&g_rahTex,g_rahBar,216,height);hud_surface_store(bar,key);}
 else if(dirty0<dirty1){h6_upload_rows(&g_rahTex,g_rahBar,216,height,dirty0,dirty1);hud_surface_store(bar,key);}
 h6_tex_quad(g_rahTex,216,height,x,y,x+216*sc,y+height*sc);
 const char *labels[]={"OPTIONS","DATABASE",readout,"SIDEBAR"};char credits[32];snprintf(credits,sizeof credits,"%d",st.credits);labels[2]=credits;
 const int left=fbw<696*sc?132:160;const int widths[]={left,left,160,216};const float xs[]={0,left*sc,fbw-376*sc,fbw-216*sc};SbHit hh[]={SBH_OPTIONS,SBH_DATABASE,SBH_CREDITS,SBH_SIDEBAR};
 for(int k=0;k<4;k++){if(k==1&&!codex_available())continue;int w=widths[k];rah_header_plate(k,k==3?"sidebar":w==132?"header132":"header",w,rah_skin(hh[k],-1,k==3&&g_h6SlideTarget),labels[k],"font",w-12);h6_tex_quad(g_rahHeadTex[k],w,17,xs[k],0,xs[k]+w*sc,17*sc);}
 /* The mission timer: a header plate directly left of the credits plate, as tab.cpp:154 puts
    the 1995 timer tab directly left of the credits tab. Lit (the active frame, gold letters)
    under two minutes and briefly at each spoken reminder, when the 1995 tab lights. A window
    too narrow for it to clear OPTIONS and DATABASE hangs it under the credits plate instead. */
 {char tt[24];bool lit=false;if(sb_mission_timer(tt,sizeof tt,&lit)){float tx=fbw-536*sc,ty=0;if(tx<(codex_available()?2:1)*left*sc){tx=fbw-376*sc;ty=17*sc;}rah_header_plate(4,"header",160,lit?3:0,tt,lit?"gold":"font",148);h6_tex_quad(g_rahHeadTex[4],160,17,tx,ty,tx+160*sc,ty+17*sc);g_sbDrawnTimer=g_sbState.missionTimer;g_sbDrawnTimerLight=lit?1:0;snprintf(g_sbDrawnTimerText,sizeof g_sbDrawnTimerText,"%s",tt);}}
 glPopAttrib();g_sbDrawnHudPower=ph?status:-1;for(int k=0;k<3;k++)g_sbDrawnHudCount[k]=status==k?ph*4:0;
}

/* ---------- cnc_sidebar.h ---------- */

void sb_draw_panel_640(int fbw, int fbh)
{
    H6_State st;
    if (!sb_hud_active()) return;
    sb_slide_step();
    sb_layout(fbw, fbh);
    sb_pointer_refresh(fbw, fbh);
    sb_fill_dos_state();
    h6_fill_state(&st);
    if(rah_enabled()){rah_draw_panel(st,fbw,fbh);return;}
    if(eh_enabled()){eh_draw_panel(st,fbw,fbh);return;}

    hud640_draw_bar(g_h6Bar, g_h6Pack, &st);
    const int barh = hud640_bar_h(g_h6Rows);
    /* WHAT THE POWER METER WAS DRAWN IN, read off the composed bar. The whole lit fill is
       read, from its top edge (hud640_meter_y, the same lattice the fill is tiled on) down
       to the channel floor, and not only its bottom segment: a warning that reached one
       segment and left the rest green would read as a warning there and show the player a
       green meter. The delivered segment is green; hud640.c signals overdraw by rotating
       it (amber lifts red up to the green, red also quarters green and blue), so each lit
       pixel is sorted by hue, every class is counted and the most common class wins.
       Chassis greys, the empty channel and the blue drain marker fall in no class. */
    {
        const int y1 = H6_METER_Y0 + hud640_meter_h(g_h6Rows);
        int n[3] = { 0, 0, 0 };
        for (int py = hud640_meter_y(g_h6Rows, st.power_level); py < y1 && py < barh; py++) {
            if (py < 0) continue;
            for (int px = H6_METER_X; px < H6_METER_X + H6_METER_W && px < H6_BAR_W; px++) {
                const unsigned char* q = g_h6Bar + ((size_t)py * H6_BAR_W + px) * 4;
                const int r = q[0], g = q[1], b = q[2];
                if (!q[3]) continue;
                if (g > r + 24 && g > b + 24)                                n[0]++;
                else if (r > b + 24 && (r > g ? r - g : g - r) <= 8)         n[1]++;
                else if (r > g * 2 + 24 && r > b * 2 + 24)                   n[2]++;
            }
        }
        g_sbDrawnHudCount[0] = n[0];
        g_sbDrawnHudCount[1] = n[1];
        g_sbDrawnHudCount[2] = n[2];
        g_sbDrawnHudPower = (n[0] + n[1] + n[2] == 0) ? -1
                          : (n[2] >= n[1] && n[2] >= n[0]) ? 2
                          : (n[1] >= n[0]) ? 1 : 0;
    }
    h6_upload(&g_h6TexBar, g_h6Bar, H6_BAR_W, barh);

    const float bw = (float)H6_BAR_W * g_h6Scale, bh = (float)barh * g_h6Scale;
    /* READ THE LAYOUT, do not recompute it: g_dbX0 is where the drawer has slid to, and
       the hit test, the item rects and the minimap hotspot all read the same value. A
       local `fbw - bw` would leave the picture behind while the clicks moved. */
    const float bx = g_dbX0;
    const float by = g_dbY0;
    /* The three plates are PINNED to the window edge and do not slide: the bar comes out
       from under its own handle, and the handle stays in the corner it is clicked in. */
    const float px = (float)fbw - bw;
    const float th = (float)H6_TAB_H * g_h6Scale;

    /* the letterbox, in the HUD's own near-black rather than the DOS palette's */
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
    glColor3ub(8, 9, 11);
    glBegin(GL_QUADS); sb_quad(bx, 0.0f, (float)fbw, (float)fbh); glEnd();

    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    h6_tex_quad(g_h6TexBar, H6_BAR_W, barh, bx, by, bx + bw, by + bh);

    hud640_draw_tab(g_h6Tab, g_h6Pack, NULL, st.credits, st.credits_frame);
    h6_upload(&g_h6TexCred, g_h6Tab, H6_BAR_W, H6_TAB_H);
    h6_tex_quad(g_h6TexCred, H6_BAR_W, H6_TAB_H, px - bw, by, px, by + th);

    /* OPTIONS anchors to the LEFT edge of the window, which is where the DOS tab bar
       puts it (tab.cpp draws the TABS plate at x=0 and again at width-Eva_Width). At
       640x480 the strip spans the screen; on a wider window the two ends stay pinned to
       their own edges rather than floating in the middle of the battlefield. */
    hud640_draw_tab(g_h6Tab, g_h6Pack, "OPTIONS", 0, st.options_frame);
    h6_upload(&g_h6TexOpt, g_h6Tab, H6_BAR_W, H6_TAB_H);
    h6_tex_quad(g_h6TexOpt, H6_BAR_W, H6_TAB_H, 0.0f, by, bw, by + th);

    /* DATABASE, in the plate-width slot right of OPTIONS. That slot is where the 1995
       pre-release strip put this very caption, and it is the slot this HUD has been
       leaving empty. Enhanced HUD only -- see codex_available(). */
    if (codex_available()) {
        hud640_draw_tab(g_h6Tab, g_h6Pack, "DATABASE", 0, st.database_frame);
        h6_upload(&g_h6TexDb, g_h6Tab, H6_BAR_W, H6_TAB_H);
        h6_tex_quad(g_h6TexDb, H6_BAR_W, H6_TAB_H, bw, by, bw * 2.0f, by + th);
    }

    /* THE HANDLE, drawn LAST so it sits over the bar for the whole travel. Its word used
       to be baked into the chassis art, which meant it could not survive the bar sliding
       out from under it -- so it is its own quad now, lettered from the game's own
       GRAD6FNT exactly the way OPTIONS is. */
    hud640_draw_tab(g_h6Tab, g_h6Pack, "SIDEBAR", 0, st.sidebar_frame);
    h6_upload(&g_h6TexSide, g_h6Tab, H6_BAR_W, H6_TAB_H);
    /* GREYED WHILE THE CODEX IS UP. The drawer is folded away and cannot be pulled back
       out without closing the screen, so the handle says so instead of pretending. */
    if (g_sbCodexUp) glColor4f(0.42f, 0.42f, 0.44f, 1.0f);
    h6_tex_quad(g_h6TexSide, H6_BAR_W, H6_TAB_H, px, by, px + bw, by + th);
    if (g_sbCodexUp) glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    glDisable(GL_TEXTURE_2D);
}

/* The engine's own placement verdict, painted on the ground. Drawn in the same pixel
   ortho as the panel by projecting each cell's four corners through the renderer's
   world_to_screen, so it needs no second copy of the camera maths. */
/* ONE PLACEMENT CELL, DRAPED ON THE GROUND rather than laid on the y = 0 plane.
 *
 * The overlay used to project every corner at a hard-coded world height of zero, and zero
 * is not the ground: the renderer re-zeroes the world on the median corner height of the
 * playable rect, so y = 0 is the mainland level only and every plateau, ramp and shoreline
 * sits somewhere else. Under a pitched camera a wrong height does not read as "too high",
 * it slides the whole footprint diagonally up-screen off the cells it is naming, which is
 * what "building projection ignores the height of the level" describes.
 *
 * The cell is split into two triangles on the SW-NE diagonal, which is the same split the
 * terrain pass uses (its two triangles are NW,SW,NE and NE,SW,SE, the console's own G_TRI2
 * order). That has to match: on a cell whose four corners are not coplanar the other
 * diagonal is a genuinely different surface, and the overlay would lift off the ground it
 * is meant to be describing. No depth offset is needed, because this pass runs with the
 * depth test off. */
void sb_place_cell_tris(int cx, int cz, int fbw, int fbh)
{
    /* WorldToScreen IS CHECKED FOR THE SAME REASON TerrainCornerY ALWAYS WAS, and it was
       the one pointer here that was not. The host wires these hooks when the sidebar comes
       up and they are absent while it is being rebuilt, which is exactly what opening a
       different map from inside the editor does. An overlay drawn in that window called
       straight through a null and the editor died on the spot: EXC_BAD_ACCESS,
       KERN_INVALID_ADDRESS at 0x0, reported from a map open. Guarding one pointer and not
       its neighbour is not a guard, it is a coin toss. */
    if (!g_sb.WorldToScreen) return;
    const float yNW = g_sb.TerrainCornerY ? g_sb.TerrainCornerY(cx,     cz)     : 0.0f;
    const float ySW = g_sb.TerrainCornerY ? g_sb.TerrainCornerY(cx,     cz + 1) : 0.0f;
    const float yNE = g_sb.TerrainCornerY ? g_sb.TerrainCornerY(cx + 1, cz)     : 0.0f;
    const float ySE = g_sb.TerrainCornerY ? g_sb.TerrainCornerY(cx + 1, cz + 1) : 0.0f;
    const float x = (float)cx, z = (float)cz;
    float cNW, rNW, cSW, rSW, cNE, rNE, cSE, rSE;
    g_sb.WorldToScreen(x,        yNW, z,        fbw, fbh, &cNW, &rNW);
    g_sb.WorldToScreen(x,        ySW, z + 1.0f, fbw, fbh, &cSW, &rSW);
    g_sb.WorldToScreen(x + 1.0f, yNE, z,        fbw, fbh, &cNE, &rNE);
    g_sb.WorldToScreen(x + 1.0f, ySE, z + 1.0f, fbw, fbh, &cSE, &rSE);
    glVertex2f(cNW, rNW); glVertex2f(cSW, rSW); glVertex2f(cNE, rNE);
    glVertex2f(cNE, rNE); glVertex2f(cSW, rSW); glVertex2f(cSE, rSE);
}

unsigned char g_ptPx[SBPT_W * SBPT_H];
unsigned char g_ptRGBA[SBPT_W * SBPT_H * 4];
GLuint g_ptTex = 0;

void sb_draw_place_tip(int fbw, int fbh)
{
    if (!g_sbTips || !g_dbPack) return;
    if (g_mouseScrC < 0.0f || g_mouseScrR < 0.0f) return;
    const char* what = sb_place_blocker(g_sbHoverX, g_sbHoverY);
    if (!what) return;

    const DB_Font* f = db_font(g_dbPack, "6POINT");
    if (!f) return;
    const int w = db_string_width(f, what, DB_FONT6_XSPACING) + 4;
    const int h = SBPT_H;
    if (w > SBPT_W) return;

    /* The name plate is specified again only when the name or the palette changed, not
       on every frame of a placement (hud_compose.h). */
    static HudPlate ptPlate;
    static HudKey ptKey;
    ptKey.clear(); ptKey.p(g_dbPack); ptKey.raw(g_dbPack->pal8, 768); ptKey.s(what); ptKey.i(w);
    const bool ptFresh = hud_plate_fresh(ptPlate, g_ptTex, ptKey);
    if (!ptFresh || hud_compose_verify()) {
    DB_Surface surf; surf.w = SBPT_W; surf.h = SBPT_H; surf.px = g_ptPx;
    db_clip_reset(&surf);
    memset(g_ptPx, DB_BLACK, sizeof g_ptPx);
    unsigned char fp[16];
    db_font_palette(fp, DB_RED, DB_TBLACK);
    db_print(&surf, f, what, 2, 1, fp, DB_FONT6_XSPACING);
    db_line_h(&surf, 0, w - 1, 0,     DB_RED);
    db_line_h(&surf, 0, w - 1, h - 1, DB_RED);
    db_line_v(&surf, 0,     0, h - 1, DB_RED);
    db_line_v(&surf, w - 1, 0, h - 1, DB_RED);
    {
        DB_Surface c; c.w = SBPT_W; c.h = SBPT_H; c.px = g_ptPx;
        db_clip_reset(&c);
        db_surface_to_rgba(&c, g_dbPack->pal8, g_ptRGBA, 0);
    }
    }
    if (!g_ptTex) {
        glGenTextures(1, &g_ptTex);
        glBindTexture(GL_TEXTURE_2D, g_ptTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glBindTexture(GL_TEXTURE_2D, g_ptTex);
    if (ptFresh) {
        g_hudSkipped++;
        if (hud_compose_verify())
            hud_verify_compare("place tip", ptPlate.rgba.data(), g_ptRGBA, sizeof g_ptRGBA);
    } else {
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SBPT_W, SBPT_H, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, g_ptRGBA);
    g_hudComposed++;
    hud_plate_store(ptPlate, g_ptTex, ptKey, g_ptRGBA, sizeof g_ptRGBA);
    }

    /* Right-aligned flush to the LEFT of the pointer, top edges level, then clamped on
       screen: help.cpp:315-331's own placement. Leftward is also away from the panel, so
       a caption raised at the panel's edge cannot slide under a bar drawn after it. */
    const float sc = sb_dos_px();
    const float tw = (float)w * sc, th = (float)h * sc;
    float x1 = g_mouseScrC - 2.0f, x0 = x1 - tw;
    float y0 = g_mouseScrR,        y1 = y0 + th;
    if (x0 < 0.0f) { x0 = 0.0f; x1 = tw; }
    if (y1 > (float)fbh) { y1 = (float)fbh; y0 = y1 - th; }

    const float u1 = (float)w / (float)SBPT_W, v1 = (float)h / (float)SBPT_H;
    glEnable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);          /* opaque, the same black plate 1995 draws */
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex2f(x0, y0);
    glTexCoord2f(u1,   0.0f); glVertex2f(x1, y0);
    glTexCoord2f(u1,   v1);   glVertex2f(x1, y1);
    glTexCoord2f(0.0f, v1);   glVertex2f(x0, y1);
    glEnd();
    glDisable(GL_TEXTURE_2D);
    (void)fbw;
}

/* THE BUILDING'S OWN SIZE, which is not the size of its occupy list. The list carries
   the apron (Occupy_List(true) prepends the bib's cells), and centring or drawing the
   ghost on that would put every bibbed building half a cell too far south. These are the
   BSIZE each type declares in bdata.cpp; BuildingClass::Center_Coord is the origin plus
   half of exactly this rectangle. Anything not listed falls back to the occupy list's
   bounding box, which is right for every building without an apron. */
bool sb_bsize(const char* name, int* w, int* h)
{
    static const struct { const char* n; unsigned char w, h; } T[] = {
        { "AFLD", 4, 2 }, { "ARCO", 2, 1 }, { "ATWR", 1, 2 }, { "BIO",  2, 2 },
        { "EYE",  2, 2 }, { "FACT", 3, 2 }, { "FIX",  3, 3 }, { "GTWR", 1, 1 },
        { "GUN",  1, 1 }, { "HAND", 2, 3 }, { "HOSP", 2, 2 }, { "HPAD", 2, 2 },
        { "HQ",   2, 2 }, { "MISS", 3, 2 }, { "NUK2", 2, 2 }, { "NUKE", 2, 2 },
        { "OBLI", 1, 2 }, { "PROC", 3, 3 }, { "PYLE", 2, 2 }, { "SAM",  2, 1 },
        { "SILO", 2, 1 }, { "TMPL", 3, 3 }, { "WEAP", 3, 3 },
        { "SBAG", 1, 1 }, { "CYCL", 1, 1 }, { "BRIK", 1, 1 }, { "BARB", 1, 1 },
        { "WOOD", 1, 1 }, { "ROAD", 1, 1 },
    };
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++)
        if (!strcmp(T[i].n, name)) { *w = T[i].w; *h = T[i].h; return true; }
    return false;
}

int sb_place_wall_kind(void)
{
    if (!g_sbPlacing || g_sbPlaceIdx < 0
        || g_sbPlaceIdx >= (int)g_sbState.entry.size()) return -1;
    /* (the wall cells' own kinds: Red Alert's barbed-wire fence FENC is its sixth,
       ra3d_sprites_mod.h, and its engine lays a FENC line as it does the others) */
    static const char* const K[6] = { "SBAG", "CYCL", "BRIK", "BARB", "WOOD", "FENC" };
    for (int k = 0; k < 6; k++)
        if (!strcmp(g_sbState.entry[g_sbPlaceIdx].name, K[k])) return k;
    return -1;
}

int sb_wall_fill_cells(int* out, int maxn)
{
    const int kind = sb_place_wall_kind();
    const int reach = place_wall_reach();
    if (kind < 0 || reach <= 0 || !g_sb.OwnWallKind || g_sbHoverX < 0) return 0;
    if (!sb_legal_origin(g_sbHoverX, g_sbHoverY)) return 0;
    static const int DX[4] = { 0, 1, 0, -1 }, DY[4] = { -1, 0, 1, 0 };
    const int cost = g_sbState.entry[g_sbPlaceIdx].cost;
    long long money = (long long)g_sbState.credits + (long long)g_sbState.tiberium;
    int n = 0;
    for (int d = 0; d < 4; d++) {
        int gap[16], ng = 0;
        bool anchored = false;
        for (int step = 1; step <= reach && step <= 16; step++) {
            const int ax = g_sbHoverX + DX[d] * step, ay = g_sbHoverY + DY[d] * step;
            if (!sb_on_play_map(ax, ay)) break;
            if (g_sb.OwnWallKind(ax, ay) == kind) { anchored = true; break; }
            const int gi = sb_grid_index(ax, ay);
            if (gi < 0 || !g_sbPlaceClear[gi]) break;
            gap[ng++] = ay * SB_STRIDE + ax;
        }
        if (!anchored || ng == 0) continue;
        const long long price = (long long)ng * (long long)(cost > 0 ? cost : 0);
        if (money < price) continue;
        money -= price;
        for (int i = 0; i < ng && n < maxn; i++) out[n++] = gap[i];
    }
    return n;
}

/* The pending building's size in cells (its BSIZE, apron excluded). */
bool sb_place_dims(int* w, int* h)
{
    *w = *h = 1;
    if (!g_sbPlacing || g_sbPlaceIdx < 0
        || g_sbPlaceIdx >= (int)g_sbState.entry.size()) return false;
    const SbEntry& e = g_sbState.entry[g_sbPlaceIdx];
    if (sb_bsize(e.name, w, h)) return true;
    int mx = 0, my = 0;
    for (size_t k = 0; k < e.occupy.size(); k++) {
        const int o = e.occupy[k];
        if (o < 0) continue;
        if (o % SB_STRIDE > mx) mx = o % SB_STRIDE;
        if (o / SB_STRIDE > my) my = o / SB_STRIDE;
    }
    *w = mx + 1; *h = my + 1;
    return true;
}

/* The ground under a world point, on the terrain's own two triangles (the SW-NE split
   sb_place_cell_tris documents), so a mark inside a cell lies on the surface drawn. */
float sb_ground_y(float x, float z)
{
    if (!g_sb.TerrainCornerY) return 0.0f;
    const int cx = (int)floorf(x), cz = (int)floorf(z);
    const float fx = x - (float)cx, fz = z - (float)cz;
    const float nw = g_sb.TerrainCornerY(cx, cz),     ne = g_sb.TerrainCornerY(cx + 1, cz);
    const float sw = g_sb.TerrainCornerY(cx, cz + 1), se = g_sb.TerrainCornerY(cx + 1, cz + 1);
    if (fx + fz <= 1.0f) return nw + fx * (ne - nw) + fz * (sw - nw);
    return se + (1.0f - fx) * (sw - se) + (1.0f - fz) * (ne - se);
}

SbmField g_sbm;

/* HOW STRONGLY THE FIELD SHOWS AT A WORLD POINT. Measured from the footprint's EDGE
   rather than its centre, so a Weapons Factory and a Guard Tower both have bright marks
   right up against them, and falling off all the way out rather than holding full
   strength for a while: the field is brightest where the building is and thins steadily
   toward its rim, which is how a modern placement grid reads. Under the shroud it fades
   as well. */
float sbm_fade(float x, float z)
{
    const float dx = x < g_sbm.fx0 ? g_sbm.fx0 - x : (x > g_sbm.fx1 ? x - g_sbm.fx1 : 0.0f);
    const float dz = z < g_sbm.fz0 ? g_sbm.fz0 - z : (z > g_sbm.fz1 ? z - g_sbm.fz1 : 0.0f);
    const float d = sqrtf(dx * dx + dz * dz);
    if (d >= SBM_R) return 0.0f;
    const float t = 1.0f - d / SBM_R;
    float f = t * t;                            /* bright at the building, thin at the rim */
    if (g_sb.GroundSeen) {
        float v = g_sb.GroundSeen(x, z);
        if (v < 0.0f) v = 0.0f;
        f *= v * v;
    }
    return f;
}

void sbm_build(void)
{
    const SbEntry& e = g_sbState.entry[g_sbPlaceIdx];
    int bw, bh;
    sb_place_dims(&bw, &bh);
    g_sbm.ctrX = (float)g_sbHoverX + (float)bw * 0.5f;
    g_sbm.ctrZ = (float)g_sbHoverY + (float)bh * 0.5f;
    g_sbm.x0 = (int)floorf(g_sbm.ctrX) - SBM_HALF;
    g_sbm.y0 = (int)floorf(g_sbm.ctrZ) - SBM_HALF;
    memset(g_sbm.ok, 0, sizeof g_sbm.ok);
    memset(g_sbm.bld, 0, sizeof g_sbm.bld);
    /* the footprint's box, apron included, for the fall-off */
    {
        const int origin = g_sbHoverY * SB_STRIDE + g_sbHoverX;
        int mnx = g_sbHoverX, mxx = g_sbHoverX, mnz = g_sbHoverY, mxz = g_sbHoverY;
        for (size_t k = 0; k < e.occupy.size(); k++) {
            const int c = origin + e.occupy[k];
            const int cx = c % SB_STRIDE, cz = c / SB_STRIDE;
            if (cx < mnx) mnx = cx;
            if (cx > mxx) mxx = cx;
            if (cz < mnz) mnz = cz;
            if (cz > mxz) mxz = cz;
        }
        g_sbm.fx0 = (float)mnx; g_sbm.fx1 = (float)(mxx + 1);
        g_sbm.fz0 = (float)mnz; g_sbm.fz1 = (float)(mxz + 1);
    }

    /* IN RANGE: some origin that passes the engine's proximity test would cover the
       cell. Proximity is the engine's verdict on an ORIGIN for THIS building, so the
       union of the footprints of every passing origin is exactly "cells this building
       can reach". Origins are walked over the window grown by the widest footprint, so
       a cell at the window's edge still hears from an origin outside it. */
    for (int oy = g_sbm.y0 - SBM_FOOT; oy < g_sbm.y0 + SBM_N; oy++)
        for (int ox = g_sbm.x0 - SBM_FOOT; ox < g_sbm.x0 + SBM_N; ox++) {
            const int oi = sb_grid_index(ox, oy);
            if (oi < 0 || !g_sbPlaceProx[oi]) continue;
            const int origin = oy * SB_STRIDE + ox;
            for (size_t k = 0; k < e.occupy.size(); k++) {
                const int c = origin + e.occupy[k];
                const int i = c % SB_STRIDE - g_sbm.x0, j = c / SB_STRIDE - g_sbm.y0;
                if (i >= 0 && j >= 0 && i < SBM_N && j < SBM_N) g_sbm.ok[j * SBM_N + i] = 1;
            }
        }
    /* ... and the cell itself takes a foundation and is on the playable map. */
    for (int j = 0; j < SBM_N; j++)
        for (int i = 0; i < SBM_N; i++) {
            const int ax = g_sbm.x0 + i, ay = g_sbm.y0 + j;
            const int gi = sb_grid_index(ax, ay);
            unsigned char& ok = g_sbm.ok[j * SBM_N + i];
            if (gi < 0 || !g_sbPlaceClear[gi] || !sb_on_play_map(ax, ay)) ok = 0;
            if (g_sb.CellStructure && gi >= 0 && !g_sbPlaceClear[gi]
                && g_sb.CellStructure(ax, ay))
                g_sbm.bld[j * SBM_N + i] = 1;
        }
}

GLuint g_sbmMarkTex = 0, g_sbmCellTex = 0;

GLuint sbm_upload_mipped(int w, int h, std::vector<unsigned char>& px)
{
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    int level = 0;
    for (;;) {
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
        if (w == 1 && h == 1) break;
        const int nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1;
        std::vector<unsigned char> nx((size_t)nw * nh * 4);
        for (int y = 0; y < nh; y++)
            for (int x = 0; x < nw; x++)
                for (int ch = 0; ch < 4; ch++) {
                    const int x0 = x * w / nw, x1 = (w > 1) ? x0 + 1 : x0;
                    const int y0 = y * h / nh, y1 = (h > 1) ? y0 + 1 : y0;
                    const int sum = px[((size_t)y0 * w + x0) * 4 + ch] + px[((size_t)y0 * w + x1) * 4 + ch]
                                  + px[((size_t)y1 * w + x0) * 4 + ch] + px[((size_t)y1 * w + x1) * 4 + ch];
                    nx[((size_t)y * nw + x) * 4 + ch] = (unsigned char)((sum + 2) / 4);
                }
        px.swap(nx);
        w = nw; h = nh;
        level++;
    }
    return id;
}

void sbm_make_materials(void)
{
    if (g_sbmMarkTex && g_sbmCellTex) return;
    /* the mark */
    {
        std::vector<unsigned char> px((size_t)SBM_MARK_W * SBM_MARK_H * 4);
        for (int y = 0; y < SBM_MARK_H; y++)
            for (int x = 0; x < SBM_MARK_W; x++) {
                const float u = ((float)x + 0.5f) / (float)SBM_MARK_W;
                const float t = fabsf(((float)y + 0.5f) / (float)SBM_MARK_H - 0.5f) * 2.0f;
                const float taper = 1.0f - 0.22f * u;             /* the core narrows a little outward */
                const float ct = t / (0.17f * taper);
                float core = expf(-ct * ct * ct * ct);
                core *= 1.0f - sbm_clamp01((u - 0.84f) / 0.16f);  /* and rounds off at the tip */
                const float ht = t / 0.55f;
                float halo = 0.38f * expf(-ht * ht) * (1.0f - u * u);
                const float a = sbm_clamp01(core + halo * (1.0f - core));
                const float k = a > 0.0f ? core / a : 0.0f;       /* how much of it is core */
                unsigned char* p = &px[((size_t)y * SBM_MARK_W + x) * 4];
                p[0] = (unsigned char)(255.0f * (0.78f + 0.22f * k));
                p[1] = (unsigned char)(255.0f * (0.90f + 0.10f * k));
                p[2] = 255;
                p[3] = (unsigned char)(255.0f * a + 0.5f);
            }
        g_sbmMarkTex = sbm_upload_mipped(SBM_MARK_W, SBM_MARK_H, px);
    }
    /* the cell */
    {
        const int N = SBM_CELL_N;
        std::vector<unsigned char> px((size_t)N * N * 4);
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                const float u = ((float)x + 0.5f) / (float)N, v = ((float)y + 0.5f) / (float)N;
                const float e = fminf(fminf(u, 1.0f - u), fminf(v, 1.0f - v));   /* to the edge */
                const float re = (e - 0.035f) / 0.011f;
                const float rim = expf(-re * re);
                /* the corner brackets: the rim, heavier, for the first fifth of each side */
                const bool corner = (u < 0.2f || u > 0.8f) && (v < 0.2f || v > 0.8f);
                const float be = (e - 0.045f) / 0.022f;
                const float bracket = corner ? expf(-be * be) : 0.0f;
                const float glow = 0.55f * expf(-e / 0.07f);
                const float sl = 0.5f + 0.5f * cosf(6.2831853f * 16.0f * v);
                const float scan = 0.06f * sl * sl * sl * sl;
                const float body = 0.15f;
                const float hot = sbm_clamp01(rim + bracket);
                const float a = sbm_clamp01(body + scan + glow + hot);
                const float L = 0.70f + 0.30f * sbm_clamp01(hot + 0.5f * glow);
                unsigned char* p = &px[((size_t)y * N + x) * 4];
                p[0] = p[1] = p[2] = (unsigned char)(255.0f * L);
                p[3] = (unsigned char)(255.0f * a + 0.5f);
            }
        g_sbmCellTex = sbm_upload_mipped(N, N, px);
    }
}

void sbm_arm(float vx, float vz, float dx, float dz)
{
    const float rx = vx - dx * SBM_BACK, rz = vz - dz * SBM_BACK;   /* root */
    const float tx = vx + dx * SBM_ARM,  tz = vz + dz * SBM_ARM;    /* tip  */
    const float px = -dz * SBM_HALO, pz = dx * SBM_HALO;            /* across */
    glTexCoord2f(0.0f, 0.0f); glVertex3f(rx + px, sb_ground_y(rx + px, rz + pz), rz + pz);
    glTexCoord2f(1.0f, 0.0f); glVertex3f(tx + px, sb_ground_y(tx + px, tz + pz), tz + pz);
    glTexCoord2f(1.0f, 1.0f); glVertex3f(tx - px, sb_ground_y(tx - px, tz - pz), tz - pz);
    glTexCoord2f(0.0f, 1.0f); glVertex3f(rx - px, sb_ground_y(rx - px, rz - pz), rz - pz);
}

/* THE FOOTPRINT AS A SET OF CELLS. The occupy list names a cell twice wherever the apron
   overlaps the building (Occupy_List(true) is the bib's list followed by the building's,
   unmerged), and a translucent cell painted twice comes out twice as strong. Absolute
   cell numbers, each once, in list order. */
int sbm_footprint(int origin, int* out, int maxn)
{
    const SbEntry& e = g_sbState.entry[g_sbPlaceIdx];
    int n = 0;
    for (size_t k = 0; k < e.occupy.size() && n < maxn; k++) {
        const int c = origin + e.occupy[k];
        bool seen = false;
        for (int i = 0; i < n && !seen; i++) seen = (out[i] == c);
        if (!seen) out[n++] = c;
    }
    return n;
}

/* Layers 1 to 3, in the world pass. The host calls this with the world's projection
   current and nothing bound; it leaves blending on, depth test off, no depth write and
   texturing off, and the host restores what it needs after.

   EVERY LAYER IS DRAWN TWICE: once blended, which is its body, and once ADDED at a
   fraction of that, which is its glow. The added pass is what makes the marks and the
   rims read as light on the ground rather than as paint, and under Enhanced's bloom it
   also gives them a soft bleed. */
void sb_draw_place_world(void)
{
    if (!place_modern() || !g_sbOn || !g_sbPlacing || g_sbHoverX < 0
        || g_sbPlaceIdx < 0 || g_sbPlaceIdx >= (int)g_sbState.entry.size()
        || g_sbPlaceProx.empty()) return;
    sbm_build();
    sbm_make_materials();

    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisable(GL_ALPHA_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    /* THE FIELD AND THE BASE ARE PART OF THE GROUND, so they are depth tested and a
       building or a tree standing on a cell hides that cell's marks, the way a decal sits
       under what stands on it. Pulled toward the camera so they never fight the terrain
       they are draped on. The footprint is NOT: like the 1995 cells it must show whatever
       stands in front of it. */
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-2.0f, -8.0f);

    for (int pass = 0; pass < 2; pass++) {
        const bool glow = (pass == 1);
        glBlendFunc(GL_SRC_ALPHA, glow ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);

        /* 2. THE BASE, under the grid: the cell material in amber. */
        glBindTexture(GL_TEXTURE_2D, g_sbmCellTex);
        glBegin(GL_QUADS);
        for (int j = 0; j < SBM_N; j++)
            for (int i = 0; i < SBM_N; i++) {
                if (!g_sbm.bld[j * SBM_N + i]) continue;
                const int ax = g_sbm.x0 + i, ay = g_sbm.y0 + j;
                const float f = sbm_fade((float)ax + 0.5f, (float)ay + 0.5f);
                if (f <= 0.0f) continue;
                if (glow) glColor4f(1.0f, 0.62f, 0.16f, 0.22f * f);
                else      glColor4f(1.0f, 0.66f, 0.18f, 0.70f * f);
                sbm_cell(ax, ay);
            }
        glEnd();

        /* 1. THE FIELD. One "+" per grid corner, each of its four arms drawn only if a
           cell on either side of that arm's edge can take this building. */
        glBindTexture(GL_TEXTURE_2D, g_sbmMarkTex);
        glBegin(GL_QUADS);
        for (int j = 1; j < SBM_N; j++)
            for (int i = 1; i < SBM_N; i++) {
                const int ax = g_sbm.x0 + i, ay = g_sbm.y0 + j;     /* the corner (ax, ay) */
                const float vx = (float)ax, vz = (float)ay;
                const float f = sbm_fade(vx, vz);
                if (f <= 0.0f) continue;
                const bool nw = sbm_ok(ax - 1, ay - 1), ne = sbm_ok(ax, ay - 1);
                const bool sw = sbm_ok(ax - 1, ay),     se = sbm_ok(ax, ay);
                if (!(nw || ne || sw || se)) continue;
                if (glow) glColor4f(0.75f, 0.88f, 1.0f, 0.45f * f);
                else      glColor4f(1.0f, 1.0f, 1.0f, 0.95f * f);
                if (ne || se) sbm_arm(vx, vz,  1.0f,  0.0f);    /* east  */
                if (nw || sw) sbm_arm(vx, vz, -1.0f,  0.0f);    /* west  */
                if (sw || se) sbm_arm(vx, vz,  0.0f,  1.0f);    /* south */
                if (nw || ne) sbm_arm(vx, vz,  0.0f, -1.0f);    /* north */
            }
        glEnd();
    }

    glDisable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(0.0f, 0.0f);
    glDisable(GL_DEPTH_TEST);

    /* 3. THE FOOTPRINT, over both, in the cell material: green where the cell takes the
       foundation, red where it does not. The verdict is the same one sb_legal_origin
       gives: proximity on the origin, and every cell clear and on the map. */
    const int oi = sb_grid_index(g_sbHoverX, g_sbHoverY);
    const bool prox = (oi >= 0 && g_sbPlaceProx[oi]);
    const int origin = g_sbHoverY * SB_STRIDE + g_sbHoverX;
    int foot[64];
    const int nfoot = sbm_footprint(origin, foot, 64);
    glBindTexture(GL_TEXTURE_2D, g_sbmCellTex);
    for (int pass = 0; pass < 2; pass++) {
        const bool glow = (pass == 1);
        glBlendFunc(GL_SRC_ALPHA, glow ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
        glBegin(GL_QUADS);
        for (int k = 0; k < nfoot; k++) {
            const int ax = foot[k] % SB_STRIDE, ay = foot[k] / SB_STRIDE;
            if (sbm_cell_refused(ax, ay, prox)) {
                if (glow) glColor4f(1.0f, 0.22f, 0.16f, 0.40f);
                else      glColor4f(1.0f, 0.16f, 0.12f, 0.95f);
            } else {
                if (glow) glColor4f(0.30f, 1.0f, 0.42f, 0.36f);
                else      glColor4f(0.24f, 0.98f, 0.36f, 0.90f);
            }
            sbm_cell(ax, ay);
        }
        /* and the wall line's pieces, which the brain lays with this one */
        int fill[64];
        const int nfill = sb_wall_fill_cells(fill, 64);
        for (int k = 0; k < nfill; k++) {
            if (glow) glColor4f(0.30f, 1.0f, 0.42f, 0.36f);
            else      glColor4f(0.24f, 0.98f, 0.36f, 0.90f);
            sbm_cell(fill[k] % SB_STRIDE, fill[k] / SB_STRIDE);
        }
        glEnd();
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_TEXTURE_2D);
}

/* The prohibition sign, a red ring and bar over a pale disc with a dark halo, centred on
   the screen point (cx, cy) with outer radius r, in the pixel pass. */
void sbm_no_sign(float cx, float cy, float r)
{
    const int N = 28;
    const float t = r * 0.24f;                 /* ring and bar thickness */
    #define SBM_RING(r0, r1) do {                                                   \
        glBegin(GL_TRIANGLE_STRIP);                                                 \
        for (int k = 0; k <= N; k++) {                                              \
            const float a = (float)k * 6.2831853f / (float)N;                       \
            const float ca = cosf(a), sa = sinf(a);                                 \
            glVertex2f(cx + ca * (r1), cy + sa * (r1));                             \
            glVertex2f(cx + ca * (r0), cy + sa * (r0));                             \
        }                                                                           \
        glEnd(); } while (0)
    /* the pale face */
    glColor4f(1.0f, 0.92f, 0.90f, 0.42f);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(cx, cy);
    for (int k = 0; k <= N; k++) {
        const float a = (float)k * 6.2831853f / (float)N;
        glVertex2f(cx + cosf(a) * (r - t), cy + sinf(a) * (r - t));
    }
    glEnd();
    /* the halo, so the sign reads on bright ground and on the red fill alike */
    glColor4f(0.0f, 0.0f, 0.0f, 0.55f);
    SBM_RING(r - 0.5f, r + 1.5f);
    SBM_RING(r - t - 1.5f, r - t + 0.5f);
    /* the ring */
    glColor4f(0.86f, 0.06f, 0.05f, 1.0f);
    SBM_RING(r - t, r);
    #undef SBM_RING
    /* the bar, top left to bottom right, inside the ring */
    const float d = 0.70710678f * (r - t * 0.5f), h = t * 0.5f * 0.70710678f;
    glBegin(GL_QUADS);
    glVertex2f(cx - d + h, cy - d - h);
    glVertex2f(cx + d + h, cy + d - h);
    glVertex2f(cx + d - h, cy + d + h);
    glVertex2f(cx - d - h, cy - d + h);
    glEnd();
}

/* The pixel-pass half: a sign on every refused footprint cell, or one sign on the
   footprint's centre when the whole of it is merely out of range. */
void sb_draw_place_signs(int fbw, int fbh)
{
    const int oi = sb_grid_index(g_sbHoverX, g_sbHoverY);
    const bool prox = (oi >= 0 && g_sbPlaceProx[oi]);
    const int origin = g_sbHoverY * SB_STRIDE + g_sbHoverX;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_TEXTURE_2D);
    /* the size follows the cell on screen, so the sign zooms with the grid */
    #define SBM_SIGN_AT(wx, wz) do {                                                \
        const float gy = sb_ground_y((wx), (wz));                                   \
        float c0, r0, c1, r1, c2, r2;                                               \
        g_sb.WorldToScreen((wx), gy, (wz), fbw, fbh, &c0, &r0);                     \
        g_sb.WorldToScreen((wx) - 0.5f, gy, (wz), fbw, fbh, &c1, &r1);              \
        g_sb.WorldToScreen((wx) + 0.5f, gy, (wz), fbw, fbh, &c2, &r2);              \
        float rad = 0.30f * sqrtf((c2 - c1) * (c2 - c1) + (r2 - r1) * (r2 - r1));   \
        if (rad < 7.0f) rad = 7.0f;                                                 \
        if (rad > 26.0f) rad = 26.0f;                                               \
        sbm_no_sign(c0, r0, rad);                                                   \
    } while (0)
    if (!prox) {
        int bw, bh;
        sb_place_dims(&bw, &bh);
        SBM_SIGN_AT((float)g_sbHoverX + (float)bw * 0.5f, (float)g_sbHoverY + (float)bh * 0.5f);
    } else {
        int foot[64];
        const int nfoot = sbm_footprint(origin, foot, 64);
        for (int k = 0; k < nfoot; k++) {
            const int ax = foot[k] % SB_STRIDE, ay = foot[k] / SB_STRIDE;
            if (sbm_cell_refused(ax, ay, true))
                SBM_SIGN_AT((float)ax + 0.5f, (float)ay + 0.5f);
        }
    }
    #undef SBM_SIGN_AT
    glDisable(GL_BLEND);
}

void sb_draw_placement(int fbw, int fbh)
{
    if (!g_sbOn || !g_sbPlacing || g_sbPlaceIdx < 0 || !g_sb.WorldToScreen) return;
    /* ENHANCED: the field, the footprint and the ghost were drawn in the world pass;
       only the signs and the caption are left for the glass. */
    if (place_modern()) {
        if (g_sbHoverX >= 0 && g_sbPlaceIdx < (int)g_sbState.entry.size()
            && !g_sbPlaceProx.empty())
            sb_draw_place_signs(fbw, fbh);
        sb_draw_place_tip(fbw, fbh);
        return;
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_TEXTURE_2D);

    /* THE FOOTPRINT AND NOTHING ELSE, which is what the original draws.
       
       There used to be a pass before this one that painted every legal cell on the whole
       map, hundreds of them at once. Its own comment said what it was: the decoded
       placement grid "shown so the overlay can be read rather than trusted" -- a
       diagnostic, printed over the battlefield, that shipped. 1995 marks only the cells
       the pending building would occupy (Cursor_Mark walks the CursorSize list, and
       CellClass::Draw_It paints on IsCursorHere alone), so a player sees the building
       they are holding and not a map-wide legality field.
       
       The diagnostic itself is not lost. sb_placemap still prints the whole grid as
       ASCII, which is what the gates read; it simply is not painted on the glass. */
    if (g_sbHoverX >= 0 && g_sbPlaceIdx >= 0
        && g_sbPlaceIdx < (int)g_sbState.entry.size()) {
        const SbEntry& e = g_sbState.entry[g_sbPlaceIdx];
        /* PROXIMITY IS PART OF THE COLOUR NOW, not just the alpha. The engine evaluates
           it for the ORIGIN and it already folds in the whole footprint, so it answers
           "may this building start here". With the map-wide field gone there is nothing
           left to compare a footprint against, and a Power Plant dragged outside the base
           ring would otherwise paint solid green and then refuse the click. 1995 ANDs the
           same two facts: the proximity check and the per-cell clear flag. A cell off
           the playable map is red as well, because the flags do not say so and the
           engine refuses any foundation that covers one (sb_on_play_map). */
        const int oi = sb_grid_index(g_sbHoverX, g_sbHoverY);
        const bool prox = (oi >= 0 && g_sbPlaceProx[oi]);
        const int origin = g_sbHoverY * SB_STRIDE + g_sbHoverX;
        glBegin(GL_TRIANGLES);
        for (size_t k = 0; k < e.occupy.size(); k++) {
            int c = origin + e.occupy[k];
            int cxx = c % SB_STRIDE, cyy = c / SB_STRIDE;
            int gi = sb_grid_index(cxx, cyy);
            bool cellok = prox && (gi >= 0 && g_sbPlaceClear[gi])
                          && sb_on_play_map(cxx, cyy);
            glColor4f(cellok ? 0.2f : 1.0f, cellok ? 1.0f : 0.2f, 0.2f, 0.45f);
            sb_place_cell_tris(cxx, cyy, fbw, fbh);
        }
        glEnd();
    }
    glDisable(GL_BLEND);

    /* 3. and what is standing on it, if the player cannot see that for themselves. Drawn
          from in here rather than added to the host's overlay list because it belongs to
          the cursor above it and nothing else may raise it. */
    sb_draw_place_tip(fbw, fbh);
}

/* dx,dy are DOS screen pixels. For SBH_ITEM/UP/DOWN *column is the strip and, for
   SBH_ITEM, *slot is the visible row. */
SbHit sb_hit_dos(int dx, int dy, int* column, int* slot)
{
    *column = -1;
    *slot = -1;

    /* the three text buttons.  sidebar.cpp:371-384 Init_IO, lo-res branch */
    if (g_sbRa && dy >= 75 && dy < 89) {
        if (dx >= 249 && dx < 266) return SBH_REPAIR;
        if (dx >= 271 && dx < 288) return SBH_SELL;
        if (dx >= 294 && dx < 311) return SBH_MAP;
    } else if (!g_sbRa && dy >= DB_REPAIR_Y && dy < DB_REPAIR_Y + DB_BUTTON_HEIGHT) {
        if (dx >= DB_REPAIR_X && dx < DB_REPAIR_X + DB_REPAIR_W) return SBH_REPAIR;
        if (dx >= DB_SELL_X   && dx < DB_SELL_X   + DB_SELL_W)   return SBH_SELL;
        if (dx >= DB_MAP_X    && dx < DB_MAP_X    + DB_MAP_W)    return SBH_MAP;
    }

    /* the radar interior.  radar.cpp:141-144 */
    if (dx >= (g_sbRa ? 246 : DB_RAD_X + DB_RAD_OFF_X) &&
        dx < (g_sbRa ? 319 : DB_RAD_X + DB_RAD_OFF_X + DB_RAD_I_WIDTH) &&
        dy >= (g_sbRa ? 14 : DB_RAD_Y + DB_RAD_OFF_Y) &&
        dy < (g_sbRa ? 79 : DB_RAD_Y + DB_RAD_OFF_Y + DB_RAD_I_HEIGHT))
        return SBH_RADAR;

    for (int c = 0; c < DB_COLUMNS; c++) {
        const int sx = sb_strip_x(c);
        /* the scroll pair, drawn flush with the bottom of the screen */
        const int stripy = g_sbRa ? 90 : DB_COLUMN_Y;
        const int arrow_y = stripy - 1 + DB_UP_Y_OFFSET +
            (g_sbRa && g_fx.dos_classic && g_ra95Pack
             ? 24 * g_ra95ExtraRows + g_ra95Pad / 2 : 0);
        if (dy >= arrow_y && dy < arrow_y + DB_SBUTTON_HEIGHT) {
            if (dx >= sx + DB_UP_X_OFFSET && dx < sx + DB_UP_X_OFFSET + DB_BUTTON_WIDTH)
                { *column = c; return SBH_UP; }
            if (dx >= sx + DB_DOWN_X_OFFSET && dx < sx + DB_DOWN_X_OFFSET + DB_BUTTON_WIDTH)
                { *column = c; return SBH_DOWN; }
        }
        /* Cameo buttons use the same native 24-pixel row interval as the art. */
        if (dx >= sx && dx < sx + DB_OBJECT_WIDTH &&
            dy >= stripy && dy < stripy + sb_visible_rows() * DB_OBJECT_HEIGHT + sb_partial_row_pixels()) {
            *column = c;
            *slot = (dy - stripy) / DB_OBJECT_HEIGHT;
            return SBH_ITEM;
        }
    }
    /* the power gauge, the column left of the strips (after them: they never overlap) */
    if (dx >= DB_POW_X && dx < DB_POW_X + DB_POW_WIDTH && dy >= (g_sbRa ? 89 : DB_POW_Y)) return SBH_METER;
    return SBH_NONE;
}

/* The same verdicts as sb_hit_dos, read off the generated layout instead of the DOS
   constants. Every rectangle here was measured on the reference art. */
SbHit sb_hit_h6(int hx, int hy, int* column, int* slot)
{
    int i, c, r;
    *column = -1;
    *slot = -1;

    if(rah_enabled()){
        if(hx>=-42&&hx< -7)for(i=0;i<3;i++)if(hy>=50+i*42&&hy<85+i*42)return g_sbSpectator||(i==0&&!g_sbState.repairEnabled)||(i==1&&!g_sbState.sellEnabled)?SBH_NONE:i==0?SBH_REPAIR:i==1?SBH_SELL:SBH_POWER;
        if(hy>=229&&hy<259)for(i=0;i<5;i++)if(hx>=32+31*i&&hx<60+31*i){*column=i;return SBH_CATEGORY;}
        if(hx>=30&&hx<186&&hy>=34&&hy<185)return SBH_RADAR;
        eh_refresh();int maxTop=std::max(0,((int)g_ehItems.size()+1)/2-g_h6Rows);
        if((hx>=2&&hx<28&&hy>=229&&hy<rah_height(g_h6Rows)-33)||(hx>=30&&hx<144&&hy>=rah_height(g_h6Rows)-33&&hy<rah_height(g_h6Rows)-17))return SBH_METER;
        if(hy>=rah_height(g_h6Rows)-33&&hy<rah_height(g_h6Rows)-17&&maxTop>0){*column=0;if(hx>=152&&hx<170&&g_ehTop[g_ehCategory]>0)return SBH_UP;if(hx>=176&&hx<194&&g_ehTop[g_ehCategory]<maxTop)return SBH_DOWN;}
        for(c=0;c<2;c++)if(hx>=RAH_GRID_X+c*RAH_DX&&hx<RAH_GRID_X+c*RAH_DX+RAH_CW)for(r=0;r<g_h6Rows;r++)if(hy>=RAH_GRID_Y+r*RAH_DY&&hy<RAH_GRID_Y+r*RAH_DY+RAH_CH){*column=c;*slot=r;const EH_Display *d=eh_display(c,r);return d?(d->engine<0?SBH_LOCKED:SBH_ITEM):SBH_NONE;}
        return SBH_NONE;
    }
    if(eh_enabled()) {
        static const int tx[4]={7,44,81,118};
        if(hx>=-54&&hx< -19)for(i=0;i<3;i++)if(hy>=52+i*42&&hy<87+i*42)return i==0?SBH_REPAIR:i==1?SBH_SELL:SBH_POWER;
        if(hy>=229&&hy<264)for(i=0;i<4;i++)if(hx>=tx[i]&&hx<tx[i]+35){*column=i;return SBH_CATEGORY;}
        if(hx>=-1&&hx<159&&hy>=31&&hy<175)return SBH_RADAR;
        for(c=0;c<2;c++)if(hx>=H6_COL_X[c]&&hx<H6_COL_X[c]+61)for(r=0;r<g_h6Rows;r++)if(hy>=hud640_row_y(r)+66&&hy<hud640_row_y(r)+111){
            *column=c;*slot=r;const EH_Display *d=eh_display(c,r);return d?(d->engine<0?SBH_LOCKED:SBH_ITEM):SBH_NONE;
        }
        if (hx >= H6_METER_X && hx < H6_METER_X + H6_METER_W && hy >= 264 && hy < hud_enhanced_height(g_h6Rows) - 30) return SBH_METER;
        return SBH_NONE;
    }
    if (hx >= H6_METER_X && hx < H6_METER_X + H6_METER_W &&
        hy >= H6_METER_Y0 && hy < H6_METER_Y0 + hud640_meter_h(g_h6Rows)) return SBH_METER;
    if (hy >= H6_BTN_REPAIR_Y && hy < H6_BTN_REPAIR_Y + H6_BTN_REPAIR_H) {
        if (hx >= H6_BTN_REPAIR_X && hx < H6_BTN_REPAIR_X + H6_BTN_REPAIR_W) return SBH_REPAIR;
        if (hx >= H6_BTN_SELL_X   && hx < H6_BTN_SELL_X   + H6_BTN_SELL_W)   return SBH_SELL;
        if (hx >= H6_BTN_MAP_X    && hx < H6_BTN_MAP_X    + H6_BTN_MAP_W)    return SBH_MAP;
    }

    if (hx >= H6_RADAR_X && hx < H6_RADAR_X + H6_RADAR_W &&
        hy >= H6_RADAR_Y && hy < H6_RADAR_Y + H6_RADAR_H)
        return SBH_RADAR;

    /* four arrows on one row: up/down, up/down, one pair per column */
    const int arrowY = hud640_arrow_y(g_h6Rows);
    if (hy >= arrowY && hy < arrowY + H6_ARROW_UP_H) {
        for (i = 0; i < 4; i++) {
            if (hx >= H6_ARROW_X[i] && hx < H6_ARROW_X[i] + H6_ARROW_UP_W) {
                *column = i / 2;
                return (i & 1) ? SBH_DOWN : SBH_UP;
            }
        }
    }

    for (c = 0; c < H6_COLUMNS; c++) {
        if (hx < H6_COL_X[c] || hx >= H6_COL_X[c] + H6_CELL_W) continue;
        for (r = 0; r < g_h6Rows; r++) {
            const int ry = hud640_row_y(r);
            if (hy >= ry && hy < ry + H6_CELL_H) {
                *column = c;
                *slot = r;
                return SBH_ITEM;
            }
        }
    }
    return SBH_NONE;
}

/* One seam for both HUDs, so every caller stays HUD-agnostic. */
SbHit sb_hit_at(float col, float row, int* c, int* slot)
{
    int ax, ay;
    /* The window-pinned plates first: they are in SCREEN space and converting them to
       bar-local coordinates would put OPTIONS at a negative x. Bar-local rows 0..16 hit
       nothing today, so claiming them costs no existing control. */
    {
        const SbHit ch = sb_chrome_hit(col, row, g_dbFbw, g_dbFbh);
        if (ch != SBH_NONE) { if (c) *c = -1; if (slot) *slot = -1; return ch; }
    }
    if (sb_hud_active()) {
        sb_screen_to_h6(col, row, &ax, &ay);
        return sb_hit_h6(ax, ay, c, slot);
    }
    sb_screen_to_dos(col, row, &ax, &ay);
    return sb_hit_dos(ax, ay, c, slot);
}

/* Called once at the top of the panel draw, off the same virtual mouse the click path
   reads, so what lights up under the pointer and what a click does can never disagree. */
void sb_pointer_refresh(int fbw, int fbh)
{
    int c, slot;
    g_sbHover = SBH_NONE;
    g_sbHoverCol = -1;
    g_sbHoverSlot = -1;
    if (g_mouseScrC < 0.0f || !sb_over_panel(g_mouseScrC, g_mouseScrR, fbw, fbh))
        return;
    g_sbHover = sb_hit_at(g_mouseScrC, g_mouseScrR, &c, &slot);
    g_sbHoverCol = c;
    g_sbHoverSlot = slot;
}

/* One control's frame index: pressed beats engaged beats hover beats resting. Pressed
   only wins while the pointer is still on the control the press started on. */
int sb_frame_for(SbHit which, int column, int engaged)
{
    if (g_sbPress == which && (column < 0 || g_sbPressCol == column) &&
        g_sbHover == which && (column < 0 || g_sbHoverCol == column))
        return H6_FR_PRESSED;
    if (engaged)
        return H6_FR_ACTIVE;
    if (g_sbHover == which && (column < 0 || g_sbHoverCol == column))
        return H6_FR_HOVER;
    return H6_FR_NORMAL;
}

void sb_toggle_repair(void)
{
    if (!g_sbState.repairEnabled) { printf("SIDEBAR-INPUT|repair|DISABLED\n"); return; }
    g_sbPowerOn=false;
    g_sbRepairOn = !g_sbRepairOn;
    if (g_sbRepairOn) g_sbSellOn = false;
    if (g_sb.StructureReq)
        g_sb.StructureReq(g_sbRepairOn ? INPUT_STRUCTURE_REPAIR_START : INPUT_STRUCTURE_CANCEL,
                          0, 0);
    printf("SIDEBAR-INPUT|repair|%s\n", g_sbRepairOn ? "on" : "off");
}

void sb_toggle_sell(void)
{
    if (!g_sbState.sellEnabled) { printf("SIDEBAR-INPUT|sell|DISABLED\n"); return; }
    g_sbPowerOn=false;
    g_sbSellOn = !g_sbSellOn;
    if (g_sbSellOn) g_sbRepairOn = false;
    if (g_sb.StructureReq)
        g_sb.StructureReq(g_sbSellOn ? INPUT_STRUCTURE_SELL_START : INPUT_STRUCTURE_CANCEL,
                          0, 0);
    printf("SIDEBAR-INPUT|sell|%s\n", g_sbSellOn ? "on" : "off");
}

bool sb_item_press(int idx, bool right);   /* the last arm of sb_click */

/* returns true when the click was consumed by the panel */
bool sb_click(float col, float row, int fbw, int fbh, bool right)
{
    if (!sb_over_panel(col, row, fbw, fbh)) return false;

    /* THE THREE PINNED PLATES, handled ABOVE the g_sbState.valid guard: OPTIONS has to
       work before the first sidebar poll, and the credits readout has to eat its click
       either way rather than letting it fall through to the map. */
    {
        const SbHit ch = sb_chrome_hit(col, row, fbw, fbh);
        if (ch == SBH_OPTIONS) {
            if (!right) {
                g_sbPress = ch; g_sbHover = ch;
                g_sbOptionsReq = true;
                printf("SIDEBAR-INPUT|options|open\n");
                fflush(stdout);
            }
            return true;
        }
        if (ch == SBH_DATABASE) {
            if (!right) {
                g_sbPress = ch; g_sbHover = ch;
                g_sbDatabaseReq = true;
                printf("SIDEBAR-INPUT|database|toggle\n");
                fflush(stdout);
            }
            return true;
        }
        if (ch == SBH_CREDITS)
            return true;              /* a readout, not a button */
        if (ch == SBH_SIDEBAR) {
            /* NOT WHILE THE CODEX HOLDS THE SCREEN. The handle is drawn dimmed there
               because the drawer is folded away and cannot come back until the page
               closes -- but dimming it only changed how it looked. The click still
               toggled g_h6SlideTarget, and codex_close() then overwrote that with the
               position it had remembered, so the press did nothing and said nothing. A
               control that looks dead has to be dead. */
            if (!right && !g_sbCodexUp) {
                g_sbPress = ch; g_sbHover = ch;
                g_h6SlideTarget = g_h6SlideTarget ? 0 : eh_travel();
                printf("SIDEBAR-INPUT|slide|%s\n", g_h6SlideTarget ? "hide" : "show");
                fflush(stdout);
            }
            return true;
        }
    }

    if (g_sb.GunPlayers) return true;
    if (!g_sbState.valid) return false;

    int c, slot;
    const SbHit hit = sb_hit_at(col, row, &c, &slot);

    /* Remember what the press landed on so the art HUD can draw it held. Cleared by
       sb_pointer_up() on the button-up event. Right-clicks do not depress a control:
       in this UI they mean hold/cancel on a cameo, not "push this button". */
    if (!right) {
        g_sbPress = hit;
        g_sbPressCol = c;
        g_sbHover = hit;
        g_sbHoverCol = c;
    }

    if (hit == SBH_UP || hit == SBH_DOWN) {
        /* sidebar.cpp:1521-1541 Scroll: one row per press, clamped at both ends. */
        if(rah_enabled()){int before=g_ehTop[g_ehCategory];g_ehTop[g_ehCategory]+=(hit==SBH_UP?-1:1);eh_refresh();printf("SIDEBAR-INPUT|scroll|category=%d|top=%d->%d\n",g_ehCategory,before,g_ehTop[g_ehCategory]);return true;}
        const int before = g_sbTop[c];
        g_sbTop[c] += (hit == SBH_UP) ? -1 : 1;
        sb_clamp_top();
        printf("SIDEBAR-INPUT|scroll|col=%d|%s|top=%d->%d\n", c,
               hit == SBH_UP ? "up" : "down", before, g_sbTop[c]);
        return true;
    }
    /* NOT WHILE WATCHING. The list is already empty, so a cameo cannot be reached, but
       the two building buttons keep their rectangles whatever the state says -- and a
       button that still latches a mode a spectator cannot use is a control that lies. */
    if (g_sbSpectator && (hit == SBH_REPAIR || hit == SBH_SELL || hit == SBH_ITEM))
        return true;
    if(hit==SBH_CATEGORY){if(!right){g_ehCategory=c;eh_refresh();printf("SIDEBAR-INPUT|category|%d\n",c);}return true;}
    if(hit==SBH_POWER){if(!right&&!g_sbSpectator){g_sbPowerOn=!g_sbPowerOn;if(g_sbPowerOn&&g_sb.Unselect)g_sb.Unselect();g_sbRepairOn=g_sbSellOn=false;sb_cancel_placement();if(g_sb.StructureReq)g_sb.StructureReq(INPUT_STRUCTURE_CANCEL,0,0);printf("SIDEBAR-INPUT|power|%s\n",g_sbPowerOn?"on":"off");}return true;}
    if (hit == SBH_REPAIR) { if (!right) sb_toggle_repair(); return true; }
    if (hit == SBH_SELL)   { if (!right) sb_toggle_sell();   return true; }
    if (hit == SBH_MAP) {
        if (!right) {
            /* sidebar.cpp:2626-2650 Zoom_Mode_Control, which is what the Map button
               calls. Two arms, and the campaign takes neither of the new ones.
                 radar live (:2634):  zoomed | GAME_NORMAL -> zoom;  otherwise player
                              names, and the press after that clears them and zooms back.
                 radar down (:2645):  nothing at all in a campaign; in multiplayer it
                              still toggles the player names, because the list needs no
                              radar.
               There is no zoom in this renderer -- the Map button has always been the
               plot's on/off switch here, which is our addition and not 1995's -- so the
               three 1995 states map onto plot, list, nothing, in that order. A skirmish
               player who wants the hole empty presses twice instead of once; nothing the
               button could do before has been taken away. */
            const bool live = (g_sbState.radarActive || g_sbRadarForce);
            if (!g_sb.Roster) {                       /* campaign: exactly as before */
                if (!live) { printf("SIDEBAR-INPUT|map|DISABLED\n"); return true; }
                g_sbRadarShown = !g_sbRadarShown;
                printf("SIDEBAR-INPUT|map|radar %s\n", g_sbRadarShown ? "on" : "off");
                return true;
            }
            if (!live) {                              /* Zoom_Mode_Control's else arm */
                g_sbRoster = !g_sbRoster;
                printf("SIDEBAR-INPUT|map|players %s|no radar\n",
                       g_sbRoster ? "on" : "off");
                return true;
            }
            if (g_sbRoster)          { g_sbRoster = false; g_sbRadarShown = false; }
            else if (g_sbRadarShown) { g_sbRoster = true; }
            else                     { g_sbRadarShown = true; }
            printf("SIDEBAR-INPUT|map|%s\n",
                   g_sbRoster ? "players" : (g_sbRadarShown ? "radar" : "off"));
        }
        return true;
    }
    if (hit != SBH_ITEM) return true;   /* the panel ate it, but there is nothing there */

    const int idx = sb_display_index(c,slot);
    if (idx < 0 || idx >= (int)g_sbState.entry.size()) return true;
    if (!eh_enabled() && g_sbState.entry[idx].column != c) return true;   /* past the end of this column */
    return sb_item_press(idx, right);
}

/* A press on one buildable, wherever its picture was: here or on the controller's build
   wheel (pad_wheel.h), which draws the same list its own way. */
bool sb_item_press(int idx, bool right)
{
    {
        const size_t i = (size_t)idx;
        const SbEntry& e = g_sbState.entry[i];
        if (right) {
            /* C&C's right-click ladder, in this order:
                 mid-build            -> HOLD (progress and money are kept)
                 held, or done but
                 not being placed     -> CANCEL (ABANDON, which refunds)
                 done AND being placed-> just leave placement mode, still READY.
               The last one matters: a misclick on the map should not cost the building. */
            if (e.type == SPECIAL) {
                /* There is nothing to hold or refund on a special: 1995's right click
                   over one does nothing at all. The only state it can have out here is
                   armed, so this is a disarm and nothing else. */
                if (sb_super_is(e)) sb_super_disarm("right click");
            } else if (g_sbPlacing && (int)i == g_sbPlaceIdx) {
                sb_cancel_placement();
                printf("SIDEBAR-INPUT|cancelplace|%s\n", e.name);
            } else if (g_sbQueueOn && sb_queued(e) > 0) {
                /* ONE RUNG ABOVE THE EXISTING LADDER, which is left intact below:
                   placing -> leave placement, constructing -> HOLD, onHold/completed ->
                   CANCEL. Taking one off the queue before touching the thing actually
                   building is what EA's own surviving comment says their UI did
                   (dllinterface.cpp:3906-3908, "subsequenct right-clicks to decrement
                   that queue count"), so this rung is faithful rather than invented. */
                const int n = sb_queue_sub(e);
                printf("SBQUEUE|sub|%s|btype=%d|bid=%d|n=%d\n", e.name, e.btype, e.bid, n);
                fflush(stdout);
            } else if (e.constructing) {
                sb_hold((int)i);
                printf("SIDEBAR-INPUT|hold|%s\n", e.name);
            } else if (e.onHold || e.completed) {
                sb_cancel((int)i);
                printf("SIDEBAR-INPUT|cancel|%s\n", e.name);
            }
        } else {
            /* A SPECIAL is fired, not built. Before v0.5.9 it fell into the sb_start
               arm below and went out as a construction request, which the engine has
               nothing to do with, so the icon read as dead: the whole click path after
               `spc = buildable_id` was guarded by `if (spc == 0 && choice)` with no
               `else if (spc)` anywhere. Clicking a READY special now arms targeting and
               the next map click fires it; clicking one that is still charging says so
               rather than doing nothing silently. */
            if (e.type == SPECIAL) {
                if (sb_super_is(e)) {
                    sb_super_disarm("clicked again");
                } else if (e.completed) {
                    sb_cancel_placement();          /* the two modes are exclusive */
                    sb_super_arm(e);
                } else {
                    printf("SUPER|notready|%s|progress=%.2f\n", e.name, e.progress);
                    fflush(stdout);
                }
            } else if (e.completed && e.type == BUILDING_TYPE) {
                sb_start_placement((int)i);
                printf("SIDEBAR-INPUT|startplace|%s\n", e.name);
            } else {
                /* Start, resume or queue: sb_click_build holds the ladder, and prints the
                   SBQUEUE|add line itself when it queues. */
                const char* nm = e.name;
                if (sb_click_build((int)i) == SBCB_START)
                    printf("SIDEBAR-INPUT|build|%s\n", nm);
            }
        }
    }
    return true;    /* clicked the panel background: still consumed */
}

/* The wheel scrolls the strip the pointer is over; over anything else in the panel it
   scrolls both, which is what a wheel over the frame ought to do. */
void sb_scroll_at(float col, float row, int fbw, int fbh, int dir)
{
    if (g_sb.GunPlayers) return;
    sb_layout(fbw, fbh);
    if(eh_enabled()){g_ehTop[g_ehCategory]+=dir;eh_refresh();return;}
    int c, slot;
    const SbHit hit = sb_hit_at(col, row, &c, &slot);
    if (hit == SBH_ITEM || hit == SBH_UP || hit == SBH_DOWN) {
        g_sbTop[c] += dir;
    } else {
        g_sbTop[0] += dir;
        g_sbTop[1] += dir;
    }
    sb_clamp_top();
}

void sb_report(const char* tag)
{
    if (!g_sbState.valid) { printf("SIDEBAR|%s|INVALID\n", tag); return; }
    printf("SIDEBAR|%s|credits=%d|tib=%d/%d|power=%d/%d|entries=%d|placing=%d\n",
           tag, g_sbState.credits, g_sbState.tiberium, g_sbState.maxTiberium,
           g_sbState.powerProduced, g_sbState.powerDrained,
           (int)g_sbState.entry.size(), g_sbPlacing ? 1 : 0);
    for (size_t i = 0; i < g_sbState.entry.size(); i++) {
        const SbEntry& e = g_sbState.entry[i];
        printf("SBITEM|%d|col=%d|%s|btype=%d|bid=%d|cost=%d|time=%d|power=%+d"
               "|prog=%.3f|constructing=%d|hold=%d|ready=%d|busy=%d|occupy=%d\n",
               (int)i, e.column, e.name, e.btype, e.bid, e.cost, e.buildTime, e.power,
               e.progress, e.constructing ? 1 : 0, e.onHold ? 1 : 0,
               e.completed ? 1 : 0, e.busy ? 1 : 0, (int)e.occupy.size());
    }
    fflush(stdout);
}

void sb_placemap(void)
{
    if (!g_sbPlacing) { printf("PLACEMAP|not in placement mode\n"); return; }
    int prox = 0, clear = 0, legal = 0;
    for (int i = 0; i < g_sb.mapW * g_sb.mapH; i++) {
        if (g_sbPlaceProx[i]) prox++;
        if (g_sbPlaceClear[i]) clear++;
    }
    for (int y = 0; y < g_sb.mapH; y++)
        for (int x = 0; x < g_sb.mapW; x++)
            if (sb_legal_origin(g_sb.mapX + x, g_sb.mapY + y)) legal++;
    /* HOW BIG THE UNREADABLE PART OF THE REFUSAL IS. noart counts cells inside the
       buildable region that will not take a foundation and carry something this renderer
       draws no pixels for: that set IS the reported fault, so a gate can watch it shrink
       to nothing rather than photograph a plate. noartname comes from the caption's own
       resolver instead of from the cell test beside it, so the word printed here is the
       word the plate would print, range guard and footprint walk included. */
    int noart = 0;
    const char* noartname = 0;
    if (g_sb.CellBlocker) {
        for (int y = 0; y < g_sb.mapH; y++) {
            for (int x = 0; x < g_sb.mapW; x++) {
                const int cx = g_sb.mapX + x, cy = g_sb.mapY + y;
                const int i = y * g_sb.mapW + x;
                if (g_sbPlaceProx[i] && !g_sbPlaceClear[i] && g_sb.CellBlocker(cx, cy))
                    noart++;
                if (!noartname) noartname = sb_place_blocker(cx, cy);
            }
        }
    }
    printf("PLACEMAP|origin=%d,%d|size=%dx%d|cells=%d|prox=%d|clear=%d|legal=%d"
           "|noart=%d|noartname=%s\n",
           g_sb.mapX, g_sb.mapY, g_sb.mapW, g_sb.mapH, g_sb.mapW * g_sb.mapH,
           prox, clear, legal, noart, noartname ? noartname : "-");
    printf("PLACEMAP|  # legal origin, p proximity only, c clear only, . neither\n");
    for (int y = 0; y < g_sb.mapH; y++) {
        printf("PLACEMAP|%3d ", g_sb.mapY + y);
        for (int x = 0; x < g_sb.mapW; x++) {
            int i = y * g_sb.mapW + x;
            char ch;
            if (sb_legal_origin(g_sb.mapX + x, g_sb.mapY + y)) ch = '#';
            else if (g_sbPlaceProx[i]) ch = 'p';
            else if (g_sbPlaceClear[i]) ch = 'c';
            else ch = '.';
            putchar(ch);
        }
        putchar('\n');
    }
    /* DOES THE OVERLAY TELL THE TRUTH? The grid above paints the brain's per-cell
       proximity flag; a placement is judged by DisplayClass::Passes_Proximity_Check, the
       routine OpenCNC3D_Proximity_Ok answers. They are separate code and must agree on
       every origin: over= counts origins the overlay offers and the engine refuses (a
       green cell that says no when clicked), under= the reverse. */
    if (BrainProximityOk && g_sbPlaceIdx >= 0 && g_sbPlaceIdx < (int)g_sbState.entry.size()) {
        const char* code = g_sbState.entry[g_sbPlaceIdx].name;
        int over = 0, under = 0, legalover = 0, firstx = -1, firsty = -1;
        for (int y = 0; y < g_sb.mapH; y++)
            for (int x = 0; x < g_sb.mapW; x++) {
                const int cx = g_sb.mapX + x, cy = g_sb.mapY + y;
                const bool overlay = g_sbPlaceProx[y * g_sb.mapW + x] != 0;
                const bool engine = BrainProximityOk(0, code, cx, cy);
                if (overlay && !engine) {
                    over++;
                    /* legalover= is the part a player meets: a whole origin offered as
                       legal, ground and all, that the engine then refuses. */
                    if (sb_legal_origin(cx, cy) && !legalover++) { firstx = cx; firsty = cy; }
                } else if (!overlay && engine) under++;
            }
        printf("PLACEMAP|engine|%s|over=%d|under=%d|legalover=%d|firstlegalover=%d,%d\n", code,
               over, under, legalover, firstx, firsty);
    }
    fflush(stdout);
}

int g_sbFails = 0;

/* Returns true when the verb belonged to the sidebar (handled or refused with a printed
   reason). The host's script_line should try this first and fall through otherwise. */
bool sb_script_verb(const char* v, const char* a1, const char* a2, const char* a3,
                           SbTickFn tick, int fbw, int fbh)
{
    if(!strcasecmp(v,"sbcategory")){if(a1){static const char *names[]={"structures","infantry","vehicles","aircraft","ships"};for(int i=0;i<(g_sbRa?5:4);i++)if(!strcasecmp(a1,names[i]))g_ehCategory=i;}eh_refresh();printf("EHUD|category=%d|items=%d|rows=%d|top=%d\n",g_ehCategory,(int)g_ehItems.size(),g_h6Rows,g_ehTop[g_ehCategory]);return true;}
    /* The production queue strip: hudqlog 1 prints a HUDQ line every drawn frame,
       hudqdump prints the last one, hudqstep S sets the automated clock's seconds per
       drawn frame. */
    if(!strcasecmp(v,"hudqlog")){g_ehqLog=a1&&atoi(a1)!=0;printf("HUDQLOG|%d\n",g_ehqLog?1:0);fflush(stdout);return true;}
    if(!strcasecmp(v,"hudqdump")){printf("%s\n",g_ehqLine.empty()?"HUDQ|none":g_ehqLine.c_str());fflush(stdout);return true;}
    if(!strcasecmp(v,"hudqstep")){g_ehqStep=a1?(float)atof(a1):-1.0f;printf("HUDQSTEP|%.4f\n",g_ehqStep);fflush(stdout);return true;}
    if(!strcasecmp(v,"sbtool")){int k=a1&&!strcasecmp(a1,"sell")?1:a1&&!strcasecmp(a1,"power")?2:0;sb_layout(fbw,fbh);float x=g_dbX0-36.5f*g_h6Scale,y=g_dbY0+(69.5f+k*42)*g_h6Scale;sb_click(x,y,fbw,fbh,false);sb_pointer_up();return true;}

    (void)a3;
    if (!strcasecmp(v, "sidebar")) {
        sb_poll();
        sb_report((a1 && *a1) ? a1 : "script");
        return true;
    }
    if (!strcasecmp(v, "timerdump")) {
        /* The mission timer as the brain exports it (whole seconds, -1 when none runs)
           beside what the last drawn frame put on screen; take a `shot` first. */
        sb_poll();
        printf("SBTIMER|engine=%d|drawn=%d|light=%d|text=%s|panel=%s\n",
               g_sbState.valid ? g_sbState.missionTimer : -1, g_sbDrawnTimer,
               g_sbDrawnTimerLight, g_sbDrawnTimerText[0] ? g_sbDrawnTimerText : "-",
               sb_hud_active() ? "hud"
               : (g_sbRa && g_ra95Pack && g_fx.dos_classic) ? "classic95" : "dos");
        fflush(stdout);
        return true;
    }
    if (!strcasecmp(v, "placemap")) { sb_poll(); sb_placemap(); return true; }
    if (!strcasecmp(v, "aidump")) {
        char diagnostics[16384] = {};
        if (BrainAIDiagnostics) {
            BrainAIDiagnostics(diagnostics, sizeof diagnostics);
            printf("%s", diagnostics);
        } else { printf("FAIRAI|unavailable\n"); g_sbFails++; }
        return true;
    }
    if (!strcasecmp(v, "objdump")) {
        /* The brain's own art-free enumerator, straight to stdout. This is the evidence
           a placement really happened: the new building shows up with limbo=0 at the
           cell that was asked for. */
        if (g_sb.Dump) g_sb.Dump();
        else printf("OBJDUMP|OpenCNC3D_Dump_Objects not exported\n");
        return true;
    }

    if (!strcasecmp(v, "queue")) {
        /* queue NAME [N] -- add N to the queue for that buildable, exactly as N extra
           left clicks on its cameo would. Drives the same map the clicks drive, so a gate
           tests the feature rather than a parallel path. */
        sb_poll();
        int i = sb_find(a1);
        if (i < 0) { printf("SCRIPT|queue|%s|FAIL not in sidebar\n", a1 ? a1 : "");
                     g_sbFails++; return true; }
        int n = a2 ? atoi(a2) : 1;
        const SbEntry& e = g_sbState.entry[i];
        if (!sb_queueable(e)) {
            printf("SBQUEUE|refused|%s|type=%d|reason=not-a-unit\n", e.name, e.type);
            fflush(stdout); return true;
        }
        int q = sb_queued(e);
        for (int k = 0; k < n && q < SB_QUEUE_MAX; k++) q = sb_queue_add(e);
        printf("SBQUEUE|add|%s|btype=%d|bid=%d|n=%d\n", e.name, e.btype, e.bid, q);
        fflush(stdout);
        return true;
    }
    if (!strcasecmp(v, "queuedump")) {
        sb_poll();
        /* entries= is every item waiting, then one line per item in the order it will
           be built, category by category: pos= is its place in its own category. */
        printf("SBQUEUEDUMP|entries=%d\n", sb_queue_total());
        for (int c = 0; c < SB_QCATS; c++)
            for (size_t k = 0; k < g_sbQ[c].size(); k++) {
                const std::pair<int,int> key = g_sbQ[c][k].key;
                const int i = sb_find_key(key);
                printf("SBQUEUEITEM|%s|btype=%d|bid=%d|cat=%d|pos=%d|n=%d|run=%d%s\n",
                       i >= 0 ? g_sbState.entry[i].name : "-", key.first, key.second, c,
                       (int)k, sb_qcount(c, key), g_sbQ[c][k].run,
                       (k == 0 && g_sbOpen[c].on && g_sbOpen[c].queued) ? "|open=1" : "");
            }
        fflush(stdout);
        return true;
    }
    if (!strcasecmp(v, "build") || !strcasecmp(v, "hold")
        || !strcasecmp(v, "cancelbuild") || !strcasecmp(v, "startplace")) {
        sb_poll();
        int i = sb_find(a1);
        if (i < 0) {
            printf("SCRIPT|%s|%s|FAIL not in sidebar\n", v, a1 ? a1 : "");
            g_sbFails++;
            return true;
        }
        printf("SCRIPT|%s|%s|btype=%d|bid=%d|cost=%d|credits=%d\n", v, a1,
               g_sbState.entry[i].btype, g_sbState.entry[i].bid,
               g_sbState.entry[i].cost, g_sbState.credits);
        if (!strcasecmp(v, "build")) sb_start(i);
        else if (!strcasecmp(v, "hold")) sb_hold(i);
        else if (!strcasecmp(v, "cancelbuild")) sb_cancel(i);
        else sb_start_placement(i);
        if (tick) tick(1);
        sb_poll();
        return true;
    }

    if (!strcasecmp(v, "ready")) {
        int maxt = (a2 && *a2) ? atoi(a2) : 6000;
        int n = 0;
        sb_poll();
        while (n < maxt) {
            int i = sb_find(a1);
            if (i >= 0 && g_sbState.entry[i].completed) break;
            if (!tick) break;
            tick(1);
            n++;
            sb_poll();
        }
        int i = sb_find(a1);
        bool ok = (i >= 0 && g_sbState.entry[i].completed);
        printf("SCRIPT|ready|%s|%s after %d ticks|progress=%.3f\n", a1,
               ok ? "COMPLETED" : "FAIL TIMED OUT", n,
               i >= 0 ? g_sbState.entry[i].progress : -1.0f);
        if (!ok) g_sbFails++;
        return true;
    }

    /* Gate-only: submit a completed placement without trusting the local overlay.
       Remote PLACE events must be validated by the engine at execution time too. */
    if (!strcasecmp(v, "gateplace")) {
        if (!g_sbPlacing || !g_sb.SidebarReq || !a1 || !a2) {
            printf("SCRIPT|gateplace|FAIL no pending placement or coordinates\n");
            g_sbFails++; return true;
        }
        const int cx = atoi(a1), cy = atoi(a2);
        sb_request(SIDEBAR_REQUEST_PLACE, g_sbPlaceIdx,
                   (short)(cx - g_sb.mapX), (short)(cy - g_sb.mapY));
        printf("GATEPLACE|submitted|cell=%d,%d\n", cx, cy);
        return true;
    }
    if (!strcasecmp(v, "place")) {
        sb_poll();
        if (!g_sbPlacing) {
            printf("SCRIPT|place|FAIL not in placement mode\n");
            g_sbFails++;
            return true;
        }
        int cx, cy;
        if (a1 && !strcasecmp(a1, "auto")) {
            if (!sb_first_legal(&cx, &cy)) {
                printf("SCRIPT|place|FAIL no legal cell in the overlay\n");
                g_sbFails++;
                return true;
            }
            printf("SCRIPT|place|auto -> cell %d,%d\n", cx, cy);
        } else {
            cx = a1 ? atoi(a1) : -1;
            cy = a2 ? atoi(a2) : -1;
        }
        sb_set_hover(cx, cy);
        sb_place_at(cx, cy);
        if (tick) tick(1);
        sb_poll();
        printf("SCRIPT|place|placementmode now %d\n", g_sbPlacing ? 1 : 0);
        return true;
    }

    if (!strcasecmp(v, "cancelplace")) {
        sb_cancel_placement();
        if (tick) tick(1);
        sb_poll();
        printf("SCRIPT|cancelplace|placementmode now %d\n", g_sbPlacing ? 1 : 0);
        return true;
    }

    if (!strcasecmp(v, "hover")) {
        sb_set_hover(a1 ? atoi(a1) : -1, a2 ? atoi(a2) : -1);
        {   /* The caption the overlay would raise here, as text. What can be wrong with
               a caption is whether it appears and which word it uses, and both are
               strings the renderer looked up: a photograph passes on the wrong word in
               the right font. */
            const char* why = sb_place_blocker(g_sbHoverX, g_sbHoverY);
            printf("SCRIPT|hover|%d,%d|legal=%d|blocked=%s\n", g_sbHoverX, g_sbHoverY,
                   sb_legal_origin(g_sbHoverX, g_sbHoverY) ? 1 : 0, why ? why : "-");
        }
        if (sb_place_wall_kind() >= 0) {
            /* The wall line's preview as cells, on its own line: the pieces the ghost
               stands on here, which the brain must lay and charge for exactly. */
            int fill[64];
            const int nfill = sb_wall_fill_cells(fill, 64);
            printf("WALLFILLPREVIEW|%d,%d|n=%d|cost=%d|money=%d|cells=", g_sbHoverX,
                   g_sbHoverY, nfill, g_sbState.entry[g_sbPlaceIdx].cost,
                   g_sbState.credits + g_sbState.tiberium);
            for (int k = 0; k < nfill; k++)
                printf("%s%d,%d", k ? ";" : "", fill[k] % SB_STRIDE, fill[k] / SB_STRIDE);
            printf("\n");
        }
        return true;
    }

    /* Every buildable the brain is offering, with the art stem the lookup will use.
       Written for the superweapon work: "the icon is missing" and "the icon is there
       under a name nothing is filed under" look identical on screen, and only this
       tells them apart. */
    if (!strcasecmp(v, "sbdump")) {
        sb_poll();
        printf("SBDUMP|entries=%d\n", (int)g_sbState.entry.size());
        for (size_t i = 0; i < g_sbState.entry.size(); i++) {
            const SbEntry& e = g_sbState.entry[i];
            printf("SBENT|%d|name=%s|art=%s|type=%d|btype=%d|bid=%d|col=%d"
                   "|constructing=%d|completed=%d|progress=%.2f|special=%d\n",
                   (int)i, e.name, sb_art_name(e.name), e.type, e.btype, e.bid,
                   e.column, e.constructing ? 1 : 0, e.completed ? 1 : 0,
                   e.progress, e.type == SPECIAL ? 1 : 0);
        }
        /* The armed special is printed by NAME as well as id because the latch is an
           identity now: a gate that only reads the id cannot tell a correct latch from
           one that has drifted onto whatever entry happens to share the id. */
        printf("SBDUMP|armed=%d|armedid=%d|armedname=%s\n",
               sb_super_armed() ? 1 : 0, sb_super_id(),
               sb_super_armed() ? g_sbSuperName : "-");
        return true;
    }

    /* sbmap -- press the Map button at its own drawn centre, through sb_click, so a
       script exercises the same path the mouse does without having to be told the window
       size. sbclickitem cannot do it: that verb resolves BUILDABLES by name.
       sbroster -- what the list would draw right now, in text, so the rows, the ink each
       name is printed in and the kill totals can be asserted without reading pixels. */
    if (!strcasecmp(v, "sbmap")) {
        float mc, mr;
        bool hit;
        sb_poll();
        sb_layout(fbw, fbh);
        sb_map_button_centre(&mc, &mr);
        hit = sb_click(mc, mr, fbw, fbh, false);
        sb_pointer_up();
        printf("SCRIPT|sbmap|at %.0f,%.0f|onpanel=%d%s\n", mc, mr, hit ? 1 : 0,
               hit ? "" : "|FAIL the click missed the Map button");
        if (!hit) g_sbFails++;
        if (tick) tick(1);
        sb_poll();
        return true;
    }
    if (!strcasecmp(v, "sbroster")) {
        int i;
        sb_roster_refresh();
        printf("SBROSTER|available=%d|shown=%d|radar=%d|rows=%d\n",
               g_sb.Roster ? 1 : 0, sb_roster_shown() ? 1 : 0,
               sb_radar_shown() ? 1 : 0, g_sbRosterN);
        for (i = 0; i < g_sbRosterN; i++) {
            const SbRosterRow& r = g_sbRosterRow[i];
            printf("SBROW|%d|name=%s|house=%d|colour=%d|ink=%d|kills=%d|defeated=%d\n",
                   i, r.name, r.house, r.colour,
                   r.defeated ? (int)sb_roster_defeated_ink() : (int)sb_roster_ink(r.colour),
                   r.kills, r.defeated);
        }
        fflush(stdout);
        return true;
    }

    if (!strcasecmp(v, "sbitem")) {
        sb_poll();
        sb_layout(fbw, fbh);
        int i = sb_find(a1);
        float x0, y0, x1, y1;
        if (i >= 0 && sb_item_rect(i, &x0, &y0, &x1, &y1))
            printf("SBRECT|%s|%d|%.0f,%.0f..%.0f,%.0f|centre=%.0f,%.0f\n",
                   a1, i, x0, y0, x1, y1, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f);
        else
            printf("SBRECT|%s|not visible\n", a1 ? a1 : "");
        return true;
    }

    /* sbplates -- the size the two DOS-pixel overlays were last DRAWN at. Two things can
       be wrong with either plate and a photograph separates neither: it can be the wrong
       size, and it can be at a magnification that is not a whole number, which is what
       makes it change shape from one window size to the next. Both are numbers here: the
       DOS box the renderer rasterised, the whole step it was blown up by, and the product
       that landed on screen. These are what the LAST FRAME drew, so a script takes a shot
       before asking, exactly as the tooltip's own verb needs. */
    if (!strcasecmp(v, "sbplates")) {
        sb_layout(fbw, fbh);
        const float full = sb_dos_px(), half = sb_dos_px_half();
        printf("SBPLATE|zoom|full=%.0f|half=%.0f|whole=%d|hud=%s\n", full, half,
               half == floorf(half) ? 1 : 0, (sb_hud_active()) ? "640" : "dos");
        printf("SBPLATE|tip|dos=%dx%d|zoom=%.0f|px=%dx%d\n",
               g_tipDrawW, g_tipDrawH, g_tipDrawZoom,
               (int)(g_tipDrawW * g_tipDrawZoom), (int)(g_tipDrawH * g_tipDrawZoom));
        printf("SBPLATE|queue|dos=%dx%d|zoom=%.0f|px=%dx%d\n",
               g_qdDrawW, g_qdDrawH, g_qdDrawZoom,
               (int)(g_qdDrawW * g_qdDrawZoom), (int)(g_qdDrawH * g_qdDrawZoom));
        fflush(stdout);
        return true;
    }

    if (!strcasecmp(v, "sbclickitem") || !strcasecmp(v, "sbrclickitem")) {
        /* Same path as sbclick, but the script does not have to know the pixel layout:
           the rectangle comes from sb_item_rect, which is the rectangle that was drawn. */
        sb_poll();
        sb_layout(fbw, fbh);
        int i = sb_find(a1);
        if(eh_enabled()&&i>=0&&eh_category(g_sbState.entry[i])!=g_ehCategory){
            const int category=eh_category(g_sbState.entry[i]);static const int tx[]={7,44,81,118};
            sb_click(g_dbX0+(rah_enabled()?32+31*category+14:tx[category]+17.5f)*g_h6Scale,g_dbY0+(rah_enabled()?244:246.5f)*g_h6Scale,fbw,fbh,false);sb_pointer_up();
        }
        /* (and its row scrolled into view, as the wheel would: a special weapon sits at
           the end of a long structures list) */
        if(eh_enabled()&&i>=0){
            eh_refresh();int at=-1;
            for(size_t k=0;k<g_ehItems.size();k++)if(g_ehItems[k].engine==i){at=(int)k;break;}
            if(at>=0&&(at/2<g_ehTop[g_ehCategory]||at/2>=g_ehTop[g_ehCategory]+g_h6Rows)){
                g_ehTop[g_ehCategory]=at/2;eh_refresh();
            }
        }
        float x0, y0, x1, y1;
        if (i < 0 || !sb_item_rect(i, &x0, &y0, &x1, &y1)) {
            printf("SCRIPT|%s|%s|FAIL not a visible button\n", v, a1 ? a1 : "");
            g_sbFails++;
            return true;
        }
        float c = (x0 + x1) * 0.5f, r = (y0 + y1) * 0.5f;
        bool right = !strcasecmp(v, "sbrclickitem");
        bool hit = sb_click(c, r, fbw, fbh, right);
        printf("SCRIPT|%s|%s|at %.0f,%.0f|onpanel=%d%s\n", v, a1, c, r, hit ? 1 : 0,
               hit ? "" : "|FAIL click missed the panel");
        if (!hit) g_sbFails++;
        if (tick) tick(1);
        sb_poll();
        return true;
    }

    if (!strcasecmp(v, "sbslide")) {
        /* Drive and read the drawer in text. `settle` is what keeps every EXISTING
           sidebar gate byte-identical: the default is 0/0, so a script that never says
           sbslide moves nothing at all. */
        if (a1 && !strcasecmp(a1, "hide"))        g_h6SlideTarget = eh_travel();
        else if (a1 && !strcasecmp(a1, "show"))   g_h6SlideTarget = 0;
        else if (a1 && !strcasecmp(a1, "toggle")) g_h6SlideTarget = g_h6SlideTarget ? 0 : eh_travel();
        else if (a1 && !strcasecmp(a1, "settle")) g_h6SlideX = g_h6SlideTarget;
        sb_layout(fbw, fbh);
        printf("SBSLIDE|x=%d|target=%d|dbx0=%.0f\n",
               g_h6SlideX, g_h6SlideTarget, (double)g_dbX0);
        return true;
    }
    if (!strcasecmp(v, "sbclick") || !strcasecmp(v, "sbrclick")) {
        sb_poll();
        float c = a1 ? (float)atof(a1) : -1.0f, r = a2 ? (float)atof(a2) : -1.0f;
        bool right = !strcasecmp(v, "sbrclick");
        bool hit = sb_click(c, r, fbw, fbh, right);
        /* A click is down THEN up. Without the release the control would stay drawn
           held for the rest of the run, which is not what a click looks like. Use
           sbhold/sbrelease when you want to photograph the pressed frame. */
        sb_pointer_up();
        printf("SCRIPT|%s|%.0f,%.0f|onpanel=%d%s\n", v, c, r, hit ? 1 : 0,
               hit ? "" : "|FAIL click missed the panel");
        if (!hit) g_sbFails++;
        if (tick) tick(1);
        sb_poll();
        return true;
    }

    /* sbhold C R / sbrelease: the two halves of a click, so a script can stop between
       them and screenshot a control while it is actually held down. sbhold also parks
       the virtual mouse on the control, because a press only draws pressed while the
       pointer is still over what it started on. */
    if (!strcasecmp(v, "sbhold")) {
        sb_poll();
        float c = a1 ? (float)atof(a1) : -1.0f, r = a2 ? (float)atof(a2) : -1.0f;
        g_mouseScrC = c; g_mouseScrR = r;
        bool hit = sb_click(c, r, fbw, fbh, false);
        printf("SCRIPT|sbhold|%.0f,%.0f|onpanel=%d%s\n", c, r, hit ? 1 : 0,
               hit ? "" : "|FAIL hold missed the panel");
        if (!hit) g_sbFails++;
        sb_poll();
        return true;
    }
    if (!strcasecmp(v, "sbrelease")) {
        sb_pointer_up();
        printf("SCRIPT|sbrelease|ok\n");
        return true;
    }

    /* What the HUD would draw right now for each control, so button states can be
       asserted in text instead of eyeballed in a screenshot. */
    if (!strcasecmp(v, "sbstates")) {
        static const char* NAME[4] = { "normal", "hover", "pressed", "active" };
        int a;
        sb_poll();
        /* The draw path is what normally refreshes hover; do it here too so the verb
           reports the truth right after a `cursor` move, with no `shot` in between. */
        sb_pointer_refresh(fbw, fbh);
        printf("SBSTATE|repair=%s|sell=%s|map=%s",
               NAME[sb_frame_for(SBH_REPAIR, -1, g_sbRepairOn ? 1 : 0)],
               NAME[sb_frame_for(SBH_SELL,   -1, g_sbSellOn   ? 1 : 0)],
               NAME[sb_frame_for(SBH_MAP,    -1, 0)]);
        for (a = 0; a < 4; a++)
            printf("|arrow%d=%s", a,
                   NAME[sb_frame_for((a & 1) ? SBH_DOWN : SBH_UP, a / 2, 0)]);
        printf("\n");
        return true;
    }
    return false;
}

bool sb_init(const SbHooks& h, const char* cameopack, const char* dospack)
{
    char err[256];
    hud_gen_bump();
    g_sb = h;
    /* The N64 cameo pack is still loaded: FONT.SHP out of it is what the camera HUD and
       the debug overlays print with. The SIDEBAR's art now comes entirely from the DOS
       pack, which is the one the player sees.

       AND THE CARTRIDGE'S OWN CAMEOS ARE IN THAT SAME PACK, which is easy to miss because
       nothing in this file draws them. cameos.pack holds 53 records at a native 32x25
       (RMBO alone is 32x24), the GDI colourway only, straight out of the ROM. All 53 are
       uploaded here as GL textures, and the map editor's palette draws them, magnified to
       whatever rectangle its layout gives it. So on the GDI side the console art is
       already resident and already paid for; what the build column lacks is a draw path,
       not an asset. The Nod colourway is a further 48 records that no pack carries yet,
       and the two sets are separately drawn art rather than one set under two palettes,
       so a side-correct build column would need both. */
    sb_load_cameos(cameopack);
    if (g_sb.GunPlayers) sb_load_cameos("gunra-cameos.pack");

    /* The 640x480 HUD is OPTIONAL and OFF by default: it is signed off on look but not
       yet on behaviour, so the DOS bar stays the one the player gets until it is.
       OPENCNC3D_HUD=new switches it on. A missing pack is not fatal; it just means the new
       path is unavailable and we say so once. */
    {
        const char* want = getenv("OPENCNC3D_HUD");
        char h6err[256];
        std::string h6path(dospack ? dospack : "");
        size_t slash = h6path.find_last_of("/\\");
        h6path = (slash == std::string::npos ? std::string() : h6path.substr(0, slash + 1))
                 + "hud640.pack";
        g_h6Pack = hud640_load(h6path.c_str(), h6err, sizeof h6err);
        if (!g_h6Pack)
            fprintf(stderr, "sidebar: optional TD 640x480 HUD unavailable (%s)\n", h6err);
        else
            fprintf(stderr, "sidebar: 640x480 HUD loaded, %d assets\n", g_h6Pack->nassets);
        /* The dial, if anything has set one; otherwise the environment; otherwise off. */
        if (g_hudNewWish < 0 && want && *want)
            g_hudNewWish = (strcmp(want, "new") == 0) ? 1 : 0;
        g_hudNew = sb_hud_active();
        if (g_hudNew)
            fprintf(stderr, "sidebar: drawing the 640x480 HUD\n");
        /* the project owner's true-colour cameos, beside the HUD pack. Absent is not an error: every
           buildable he has not drawn keeps the palette path it had. */
        {
            std::string tdr(h6path);
            size_t sl = tdr.find_last_of("/\\");
            tdr = (sl == std::string::npos ? std::string() : tdr.substr(0, sl + 1))
                  + "cameos_tdr.pack";
            h6_tdr_load(tdr.c_str());
        }

        /* The C&C95 cameos, 61x45 to fill the opening, in the same DOSBAR01 container so
           db_pack_load reads them with no new code. Optional: without it every cell falls
           back to its DOS 32x24 cameo doubled, which is what shipped before. */
        h6path.replace(h6path.size() - strlen("hud640.pack"), std::string::npos,
                       "cameos95.pack");
        g_h6CamPack = db_pack_load(h6path.c_str(), h6err, sizeof h6err);
        if (g_h6CamPack)
            fprintf(stderr, "sidebar: C&C95 cameos loaded, %d shapes\n", g_h6CamPack->nshapes);
        else
            fprintf(stderr, "sidebar: no C&C95 cameo pack (%s); using the DOS cameos\n", h6err);
    }

    db_state_clear(&g_dbState);
    g_dbPack = db_pack_load(dospack, err, sizeof err);
    if (!g_dbPack) {
        fprintf(stderr, "sidebar: FATAL: %s\n", err);
        fprintf(stderr, "sidebar: the DOS sidebar cannot be drawn without dossidebar.pack; "
                        "pass --dospack PATH\n");
        return false;
    }
    g_sbRa = db_shape(g_dbPack, "SIDE1NA") != NULL;
    if(g_sbRa){
        std::string dir(dospack);size_t slash=dir.find_last_of("/\\");dir=slash==std::string::npos?"":dir.substr(0,slash+1);
        g_raHudPack=hud640_load((dir+"enhanced-hud.pack").c_str(),err,sizeof err);
        if(g_raHudPack&&!rah_pack_ok(g_raHudPack)){hud640_free(g_raHudPack);g_raHudPack=0;}
        sb_set_hud_new(g_hudNewWish==1);
        fprintf(stderr,"RAHUD|loaded|approved-v06|pack=%d|enhanced=%d|rows=6|cameo=80x60|categories=5\n",g_raHudPack?1:0,g_hudNew?1:0);
    }
    if (g_sbRa) {
        std::string path(dospack);
        const size_t suffix = path.rfind(".pack");
        if (suffix != std::string::npos) path.erase(suffix);
        path += "-win95.pack";
        g_ra95Pack = db_pack_load(path.c_str(), err, sizeof err);
        if (g_ra95Pack && (!db_shape(g_ra95Pack, "SIDE1NA") ||
                           db_shape(g_ra95Pack, "SIDE1NA")->w != 160)) {
            db_pack_free(g_ra95Pack);
            g_ra95Pack = NULL;
        }
        if (g_ra95Pack)
            fprintf(stderr, "sidebar: Red Alert Win95 pack %s (%d shapes)\n",
                    path.c_str(), g_ra95Pack->nshapes);
        else
            fprintf(stderr, "sidebar: Red Alert Win95 pack unavailable (%s)\n",
                    err);
    }
    fprintf(stderr, "sidebar: DOS pack %s (%d shapes, %d fonts)\n", dospack,
            g_dbPack->nshapes, g_dbPack->nfonts);
    return true;
}

/* Undo sb_init, exactly. Every glGenTextures in this file has its glDeleteTextures
   here, all three packs sb_init reads go back to their own free, and every latch that
   describes a MISSION rather than the program is reset: the build columns' scroll position, the
   pending placement, the repair/sell toggles and the radar's forced state. Leaving
   any of those set would carry mission one's sidebar into mission two.

   cur_free() must run BEFORE this: the cursor holds pointers into g_dbPack. */
void sb_free(void)
{
    hud_gen_bump();
    g_h6UploadMirror.clear();
    sb_queue_clear();
    for (size_t i = 0; i < g_sbCameo.size(); i++)
        if (g_sbCameo[i].gl)
            glDeleteTextures(1, &g_sbCameo[i].gl);
    g_sbCameo.clear();
    if (g_sbFont.gl)
        glDeleteTextures(1, &g_sbFont.gl);
    memset(&g_sbFont, 0, sizeof(g_sbFont));
    g_sbHaveFont = false;
    if (g_dbTex)
        glDeleteTextures(1, &g_dbTex);
    g_dbTex = 0;
    glDeleteTextures(RA95_CHUNKS + 2, g_ra95Tex);
    memset(g_ra95Tex, 0, sizeof g_ra95Tex);
    if (g_gunClockTex) glDeleteTextures(1, &g_gunClockTex);
    g_gunClockTex = 0;
    if (g_gunRewardTex) glDeleteTextures(1, &g_gunRewardTex);
    g_gunRewardTex = 0;

    if (g_dbPack)
        db_pack_free(g_dbPack);
    g_dbPack = NULL;
    if (g_ra95Pack)
        db_pack_free(g_ra95Pack);
    g_ra95Pack = NULL;
    rah_free();
    g_sbRa = false;
    db_state_clear(&g_dbState);

    /* THE OTHER TWO PACKS sb_init READS GO BACK HERE AS WELL, and until now neither did.
       sb_init loads three containers -- the DOS sidebar, the 640x480 HUD and the C&C95
       cameo set -- and only the first was released, so every boot/shutdown round trip
       allocated a fresh copy of the other two and dropped the previous one on the floor.
       Measured over six boot/shutdown cycles in one process: 950 KB a cycle for the HUD
       pack and 524 KB a cycle for the cameo pack, both climbing with no ceiling.
       g_hudNew follows the module's own pack, so it has to go false with it; g_hudNewWish is
       the PLAYER'S dial and is deliberately left alone, exactly like the tuning dials
       fx_shutdown keeps. */
    if (g_h6Pack)
        hud640_free(g_h6Pack);
    g_h6Pack = NULL;
    g_hudNew = false;
    if (g_h6CamPack)
        db_pack_free(g_h6CamPack);
    g_h6CamPack = NULL;

    memset(&g_sb, 0, sizeof(g_sb));
    g_sbState.valid = false;
    g_sbState.entry.clear();
    g_sbState.potential.clear();
    g_sbReady = false;
    g_sbPlacing = false;
    g_sbPlaceIdx = -1;
    g_sbPlaceProx.clear();
    g_sbPlaceClear.clear();
    g_sbHoverX = g_sbHoverY = -1;
    g_sbTop[0] = g_sbTop[1] = 0;
    g_sbRepairOn = g_sbSellOn = g_sbPowerOn = false;
    g_ehCategory=0;for(int k=0;k<5;k++)g_ehTop[k]=0;g_ehItems.clear();g_ehProgress.clear();g_ehqCards.clear();
    g_sbRadarShown = true;
    g_sbRadarForce = false;      /* see the declaration: faithful by default */
    g_sbRoster = false;          /* a mission latch like the two above */
    g_sbRosterN = 0;
    g_sbFails = 0;
    g_sbTimerFlashAt = -1.0f;    /* the timer's reminder flash: mission latches */
    g_sbTimerLast = -1;
    g_sbDrawnTimer = -2;
    g_sbDrawnTimerText[0] = 0;
    /* THE ARMED SPECIAL IS A MISSION LATCH TOO, and it is the one that bites hardest.
       While the latch was an INDEX into g_sbState.entry a leftover was inert: both
       readers bailed on `index >= entry.size()` and the next mission starts with an
       empty entry list. The identity latch has no such guard, so an armed special left
       behind here boots the next mission with the targeting cursor painted over the
       whole map, and its first left click is eaten and fired at the clicked cell
       carrying the PREVIOUS mission's building type and id. */
    g_sbSuperOn = false;
    g_sbSuperPending = false;
    memset(g_sbSuperName, 0, sizeof(g_sbSuperName));
    g_sbSuperBType = g_sbSuperBId = 0;
}

/* ---------- ra_hud_card.h ---------- */

unsigned char g_rahCard[272*166*4];

void rah_card_pixels(const H6_Card& c){
 memset(g_rahCard,0,sizeof g_rahCard);RAH_Surface s={g_rahCard,272,166};rah_art(s,"card",0,0);
 char line[64];rah_text(s,c.name[0]?c.name:c.code,136,18,"font",true,208);
 rah_raw(s,c.cameo,64,48,34,40,64,48);rah_text(s,"HEALTH",108,41,"gold");rah_well(s,108,55,128,8);
 const int colors[3][3]={{108,176,86},{231,180,54},{215,58,45}};int hc=std::max(0,std::min(2,c.health_color));int fill=c.maxstr>0?std::max(0,std::min(124,c.str*124/c.maxstr)):0;rah_rect(s,110,57,fill,4,colors[hc][0],colors[hc][1],colors[hc][2]);
 snprintf(line,sizeof line,"%d / %d",c.str,c.maxstr);rah_text(s,line,108,72);
 for(int k=0;k<c.nmini;k++){int x=108+k*20;rah_raw(s,c.mini[k].rgba,64,48,x,82,16,12);if(c.overflow&&k==c.nmini-1){snprintf(line,sizeof line,"+%d",c.overflow);rah_text(s,line,x,84,"gold",false,18);}if(c.mini[k].frame)rah_outline(s,x,82,16,12);}
 snprintf(line,sizeof line,"%d UNIT%s SELECTED",c.count,c.count==1?"":"S");rah_text(s,line,34,96,"font",false,204);rah_text(s,"CONTROL GROUPS",34,113,"gold");
 for(int k=0;k<10;k++){int x=33+21*k,f=c.group_frame[k]==3?3:c.group_frame[k]==2?1:0;rah_art(s,"group",x,130,f);snprintf(line,sizeof line,"%d",(k+1)%10);rah_text(s,line,x+9,135,c.group_count[k]?"font":"muted",true);}
}
