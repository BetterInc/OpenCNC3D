/* eyes_cursor3d.cpp -- the 3D pointer.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"
#include "cursor_green_mesh.h"

/* ---------- cursors.h ---------- */

const CurControl CUR_CONTROL[MOUSE_TYPE_COUNT] = {
    {0,   1,  0, 86,  0,  0,  "normal"},       /* MOUSE_NORMAL       */
    {1,   1,  0, -1,  15, 0,  "n"},            /* MOUSE_N            */
    {2,   1,  0, -1,  29, 0,  "ne"},           /* MOUSE_NE           */
    {3,   1,  0, -1,  29, 12, "e"},            /* MOUSE_E            */
    {4,   1,  0, -1,  29, 23, "se"},           /* MOUSE_SE           */
    {5,   1,  0, -1,  15, 23, "s"},            /* MOUSE_S            */
    {6,   1,  0, -1,  0,  23, "sw"},           /* MOUSE_SW           */
    {7,   1,  0, -1,  0,  13, "w"},            /* MOUSE_W            */
    {8,   1,  0, -1,  0,  0,  "nw"},           /* MOUSE_NW           */
    {130, 1,  0, -1,  15, 0,  "no-n"},         /* MOUSE_NO_N         */
    {131, 1,  0, -1,  29, 0,  "no-ne"},        /* MOUSE_NO_NE        */
    {132, 1,  0, -1,  29, 12, "no-e"},         /* MOUSE_NO_E         */
    {133, 1,  0, -1,  29, 23, "no-se"},        /* MOUSE_NO_SE        */
    {134, 1,  0, -1,  15, 23, "no-s"},         /* MOUSE_NO_S         */
    {135, 1,  0, -1,  0,  23, "no-sw"},        /* MOUSE_NO_SW        */
    {136, 1,  0, -1,  0,  13, "no-w"},         /* MOUSE_NO_W         */
    {137, 1,  0, -1,  0,  0,  "no-nw"},        /* MOUSE_NO_NW        */
    {11,  1,  0, 27,  15, 12, "no-move"},      /* MOUSE_NO_MOVE      */
    {10,  1,  0, 26,  15, 12, "move"},         /* MOUSE_CAN_MOVE     */
    {119, 3,  4, 148, 15, 12, "enter"},        /* MOUSE_ENTER        */
    {53,  9,  4, -1,  15, 12, "deploy"},       /* MOUSE_DEPLOY       */
    {12,  6,  4, -1,  15, 12, "select"},       /* MOUSE_CAN_SELECT   */
    {18,  8,  4, 140, 15, 12, "attack"},       /* MOUSE_CAN_ATTACK   */
    {62,  24, 2, -1,  15, 12, "sell"},         /* MOUSE_SELL_BACK    */
    {154, 24, 2, -1,  15, 12, "sell-unit"},    /* MOUSE_SELL_UNIT    */
    {29,  24, 2, -1,  15, 12, "repair"},       /* MOUSE_REPAIR       */
    {126, 1,  0, -1,  15, 12, "no-repair"},    /* MOUSE_NO_REPAIR    */
    {125, 1,  0, -1,  15, 12, "no-sell"},      /* MOUSE_NO_SELL_BACK */
    {87,  1,  0, 151, 0,  0,  "radar"},        /* MOUSE_RADAR_CURSOR */
    {103, 16, 2, -1,  15, 12, "ion"},          /* MOUSE_ION_CANNON   */
    {96,  7,  4, -1,  15, 12, "nuke"},         /* MOUSE_NUCLEAR_BOMB */
    {88,  8,  2, -1,  15, 12, "airstrike"},    /* MOUSE_AIR_STRIKE   */
    {122, 3,  4, 127, 15, 12, "demolitions"},  /* MOUSE_DEMOLITIONS  */
    {153, 1,  0, 152, 15, 12, "guard"},        /* MOUSE_AREA_GUARD   */
    /* Red Alert's own states, which Tiberian Dawn never sets: the plain arrow */
    {0,   1,  0, 86,  0,  0,  "heal-unavailable"},
    {0,   1,  0, 86,  0,  0,  "damage-unavailable"},
    {0,   1,  0, 86,  0,  0,  "grepair-unavailable"},
    {0,   1,  0, 86,  0,  0,  "stay-attack-unavailable"},
    {0,   1,  0, 86,  0,  0,  "no-deploy-unavailable"},
    {0,   1,  0, 86,  0,  0,  "no-enter-unavailable"},
    {0,   1,  0, 86,  0,  0,  "no-grepair-unavailable"},
    {0,   1,  0, 86,  0,  0,  "chrono-select-unavailable"},
    {0,   1,  0, 86,  0,  0,  "chrono-dest-unavailable"},
};

/* Red Alert mouse.cpp:332-389. Its MOUSE.SHP has 222 frames and reassigns nearly
 * every action after the eight edge arrows. Keep the host's logical action names
 * while selecting the original Red Alert frame, count, timer and hotspot. The ion
 * entry is TD-only, so it shows the plain arrow in the RA module. */
const CurControl RA_CUR_CONTROL[MOUSE_TYPE_COUNT] = {
    {0, 1, 0, 80, 0, 0, "normal"},
    {1, 1, 0, -1, 14, 0, "n"}, {2, 1, 0, -1, 29, 0, "ne"},
    {3, 1, 0, -1, 29, 11, "e"}, {4, 1, 0, -1, 29, 23, "se"},
    {5, 1, 0, -1, 14, 23, "s"}, {6, 1, 0, -1, 0, 23, "sw"},
    {7, 1, 0, -1, 0, 11, "w"}, {8, 1, 0, -1, 0, 0, "nw"},
    {124, 1, 0, -1, 14, 0, "no-n"}, {125, 1, 0, -1, 29, 0, "no-ne"},
    {126, 1, 0, -1, 29, 11, "no-e"}, {127, 1, 0, -1, 29, 23, "no-se"},
    {128, 1, 0, -1, 14, 23, "no-s"}, {129, 1, 0, -1, 0, 23, "no-sw"},
    {130, 1, 0, -1, 0, 11, "no-w"}, {131, 1, 0, -1, 0, 0, "no-nw"},
    {14, 1, 0, 33, 14, 11, "no-move"},
    {10, 4, 4, 29, 14, 11, "move"},
    {113, 3, 4, 142, 14, 11, "enter"},
    {59, 9, 4, -1, 14, 11, "deploy"},
    {15, 6, 4, -1, 14, 11, "select"},
    {21, 8, 4, 134, 14, 11, "attack"},
    {68, 12, 2, -1, 14, 11, "sell"},
    {148, 12, 2, -1, 14, 11, "sell-unit"},
    {35, 24, 2, -1, 14, 11, "repair"},
    {120, 1, 0, -1, 14, 11, "no-repair"},
    {119, 1, 0, -1, 14, 11, "no-sell"},
    {81, 1, 0, 145, 14, 11, "radar"},
    {0, 1, 0, 80, 0, 0, "ion-unavailable"},
    {90, 7, 4, -1, 14, 11, "nuke"},
    {82, 8, 2, 213, 14, 11, "airstrike"},
    {116, 3, 4, 121, 14, 11, "demolitions"},
    {147, 1, 0, 146, 14, 11, "guard"},
    /* mouse.cpp:376-387, Red Alert's own */
    {160, 4, 4, 194, 14, 11, "heal"},
    {164, 3, 4, 167, 14, 11, "damage"},
    {170, 24, 2, -1, 14, 11, "grepair"},
    {195, 8, 4, 203, 14, 11, "stay-attack"},
    {211, 1, 0, -1, 14, 11, "no-deploy"},
    {212, 1, 0, -1, 14, 11, "no-enter"},
    {213, 1, 0, -1, 14, 11, "no-grepair"},
    {97, 8, 3, -1, 14, 11, "chrono-select"},
    {105, 8, 2, -1, 14, 11, "chrono-dest"},
};

DB_Pack* g_raCurPack = NULL;
bool g_curRa = false;

/* ---- ActionType -> MouseType ------------------------------------------------------ *
 * DisplayClass::Mouse_Left_Up, display.cpp:3676-3750, the unshrouded branch,
 * transcribed case for case. ACTION_NONE falls to the default, MOUSE_NORMAL,
 * exactly as the engine's switch does. */
int cur_mouse_for_action(int action)
{
    switch (action) {
    case CUR_ACTION_TOGGLE_SELECT:
    case CUR_ACTION_SELECT:         return MOUSE_CAN_SELECT;
    case CUR_ACTION_MOVE:           return MOUSE_CAN_MOVE;
    case CUR_ACTION_GUARD_AREA:     return MOUSE_AREA_GUARD;
    case CUR_ACTION_HARVEST:
    case CUR_ACTION_ATTACK:         return MOUSE_CAN_ATTACK;
    case CUR_ACTION_SABOTAGE:       return MOUSE_DEMOLITIONS;
    case CUR_ACTION_ENTER:
    case CUR_ACTION_CAPTURE:        return MOUSE_ENTER;
    case CUR_ACTION_NOMOVE:         return MOUSE_NO_MOVE;
    case CUR_ACTION_NO_SELL:        return MOUSE_NO_SELL_BACK;
    case CUR_ACTION_NO_REPAIR:      return MOUSE_NO_REPAIR;
    case CUR_ACTION_SELF:           return MOUSE_DEPLOY;
    case CUR_ACTION_REPAIR:         return MOUSE_REPAIR;
    case CUR_ACTION_SELL_UNIT:      return MOUSE_SELL_UNIT;
    case CUR_ACTION_SELL:           return MOUSE_SELL_BACK;
    case CUR_ACTION_ION:            return MOUSE_ION_CANNON;
    case CUR_ACTION_NUKE_BOMB:      return MOUSE_NUCLEAR_BOMB;
    case CUR_ACTION_AIR_STRIKE:     return MOUSE_AIR_STRIKE;
    case CUR_ACTION_TOGGLE_PRIMARY: return MOUSE_DEPLOY;
    /* The engine's own switch has no case for this and falls to the plain arrow, which
       is faithful because 1995 answered a refused deploy with a spoken line instead. We
       do not play that line, so an unanswered click would be the only feedback there is.
       The no-move cursor is the nearest thing the cartridge already carries: it is what
       every other "the engine will not do this" answer uses. */
    case CUR_ACTION_NO_DEPLOY:      return MOUSE_NO_MOVE;
    default:                        return MOUSE_NORMAL;
    }
}

/* Red Alert's: DisplayClass::Mouse_Left_Up, redalert/display.cpp:3657-3760, the
   unshrouded branch, case for case. Two cases cannot be told apart through the probe:
   ACTION_ATTACK turns into MOUSE_STAY_ATTACK there when one unit is selected and the
   target is already in its range, and the probe answers the action alone, so the attack
   cursor is shown for both (under Enhanced the two are the same approved model). */
int cur_mouse_for_action_ra(int action)
{
    switch (action) {
    case RA_ACTION_NO_DEPLOY:       return MOUSE_NO_DEPLOY;
    case RA_ACTION_NO_ENTER:        return MOUSE_NO_ENTER;
    case RA_ACTION_NO_GREPAIR:      return MOUSE_NO_GREPAIR;
    case RA_ACTION_DAMAGE:          return MOUSE_DAMAGE;
    case RA_ACTION_GREPAIR:         return MOUSE_GREPAIR;
    case CUR_ACTION_TOGGLE_SELECT:
    case CUR_ACTION_SELECT:         return MOUSE_CAN_SELECT;
    case CUR_ACTION_MOVE:           return MOUSE_CAN_MOVE;
    case RA_ACTION_GUARD_AREA:      return MOUSE_AREA_GUARD;
    case CUR_ACTION_ATTACK:
    case CUR_ACTION_HARVEST:        return MOUSE_CAN_ATTACK;
    case CUR_ACTION_SABOTAGE:       return MOUSE_DEMOLITIONS;
    case CUR_ACTION_ENTER:
    case CUR_ACTION_CAPTURE:        return MOUSE_ENTER;
    case CUR_ACTION_NOMOVE:         return MOUSE_NO_MOVE;
    case CUR_ACTION_NO_SELL:        return MOUSE_NO_SELL_BACK;
    case CUR_ACTION_NO_REPAIR:      return MOUSE_NO_REPAIR;
    case CUR_ACTION_SELF:           return MOUSE_DEPLOY;
    case CUR_ACTION_REPAIR:         return MOUSE_REPAIR;
    case CUR_ACTION_SELL_UNIT:      return MOUSE_SELL_UNIT;
    case CUR_ACTION_SELL:           return MOUSE_SELL_BACK;
    case RA_ACTION_NUKE_BOMB:       return MOUSE_NUCLEAR_BOMB;
    case RA_ACTION_AIR_STRIKE:
    case RA_ACTION_PARA_BOMB:
    case RA_ACTION_PARA_INFANTRY:
    case RA_ACTION_SPY_MISSION:
    case RA_ACTION_IRON_CURTAIN:    return MOUSE_AIR_STRIKE;
    case RA_ACTION_CHRONOSPHERE:    return MOUSE_CHRONO_SELECT;
    case RA_ACTION_CHRONO2:         return MOUSE_CHRONO_DEST;
    case RA_ACTION_HEAL:            return MOUSE_HEAL;
    case RA_ACTION_TOGGLE_PRIMARY:  return MOUSE_DEPLOY;
    default:                        return MOUSE_NORMAL;
    }
}

/* An armed Red Alert special's cursor, by its SpecialWeaponType (redalert/defines.h:753):
   the targeting arm of display.cpp:3229-3277 run through Mouse_Left_Up. The sonar pulse
   and the GPS satellite are never aimed. 8 is SPC_CHRONO2, the chronosphere's second
   click. */
int cur_mouse_for_special_ra(int spc)
{
    switch (spc) {
    case 1:  return MOUSE_NUCLEAR_BOMB;            /* SPC_NUCLEAR_BOMB  */
    case 2:  return MOUSE_CHRONO_SELECT;           /* SPC_CHRONOSPHERE  */
    case 3:                                        /* SPC_PARA_BOMB     */
    case 4:                                        /* SPC_PARA_INFANTRY */
    case 5:                                        /* SPC_SPY_MISSION   */
    case 6:  return MOUSE_AIR_STRIKE;              /* SPC_IRON_CURTAIN  */
    case 8:  return MOUSE_CHRONO_DEST;             /* SPC_CHRONO2       */
    default: return MOUSE_NORMAL;
    }
}

const DB_Shape*      g_curShape = NULL;
const unsigned char* g_curPal8 = NULL;
GLuint g_curTex = 0;
int    g_curType = MOUSE_NORMAL;
int    g_curFrame = 0;
int    g_curUploaded = -1;
double g_curStepMs = 0.0;
bool   g_curLocked = false;
int    g_curPrevType = MOUSE_NORMAL;

bool cur_init(const DB_Pack* pack, char* err, int errlen, int ra_theater)
{
    g_curRa = ra_theater != 0;
    if (g_curRa) {
        /* a pack a title screen loaded before the mission (cur_dialog_pointer) goes first */
        if (g_raCurPack) {
            g_curShape = NULL;
            g_curUploaded = -1;
            db_pack_free(g_raCurPack);
            g_raCurPack = NULL;
        }
        g_raCurPack = db_pack_load(ra_theater == 1 ? "ra3d/cursor-snow.pack"
                                 : ra_theater == 3 ? "ra3d/cursor-interior.pack"
                                                   : "ra3d/cursor-temperat.pack", err, errlen);
        if (!g_raCurPack) return false;
        pack = g_raCurPack;
    }
    g_curShape = pack ? db_shape(pack, "MOUSE") : NULL;
    if (!g_curShape || g_curShape->w != 30 || g_curShape->h != 24 ||
        g_curShape->frames < (g_curRa ? 222 : 178)) {
        if (err)
            snprintf(err, (size_t)errlen,
                     "cursor pack has no usable MOUSE shape");
        g_curShape = NULL;
        db_pack_free(g_raCurPack); g_raCurPack = NULL;
        return false;
    }
    g_curPal8 = pack->pal8;
    return true;
}

/* Undo cur_init. g_curShape and g_curPal8 point INTO the sidebar's DB_Pack, which
   sb_free is about to release, so they have to be dropped here first or the next
   frame drawn would read a freed pack. */
void cur_free(void)
{
    if (g_curTex)
        glDeleteTextures(1, &g_curTex);
    g_curTex = 0;
    g_curShape = NULL;
    g_curPal8 = NULL;
    db_pack_free(g_raCurPack);
    g_raCurPack = NULL;
    g_curRa = false;
    g_curType = MOUSE_NORMAL;
    g_curFrame = 0;
    g_curUploaded = -1;
    g_curStepMs = 0.0;
    /* The mission is over; any override it left up goes with it, or the next mission
       starts with a pointer nothing can change. */
    g_curLocked = false;
    g_curPrevType = MOUSE_NORMAL;
}

/* The assignment itself, which the override uses and the map's cursor logic does not. */
void cur_set_now(int mousetype)
{
    if (mousetype < 0 || mousetype >= MOUSE_TYPE_COUNT) mousetype = MOUSE_NORMAL;
    if (mousetype == g_curType) return;
    g_curType = mousetype;
    /* Override_Mouse_Shape: a shape change resets Frame to 0 and re-arms the timer. */
    g_curFrame = 0;
    g_curStepMs = -1.0;      /* re-arm from the next cur_draw's clock */
}

/* Advance the animation the way MouseClass::AI does: when the cursor animates
   (FrameRate != 0), Frame steps by one each time FrameRate 60ths of a second pass. */
void cur_animate(double now_ms)
{
    const CurControl* c = cur_control(g_curType);
    if (!c->rate || c->count <= 1) return;
    if (g_curStepMs < 0.0) { g_curStepMs = now_ms; return; }
    const double period = (double)c->rate * CUR_TICK_MS;
    while (now_ms - g_curStepMs >= period) {
        g_curFrame = (g_curFrame + 1) % c->count;
        g_curStepMs += period;
    }
}

/* Draw the cursor at screen pixel (col, row), hotspot applied, magnified `scale`
   times (the DOS sidebar's whole-number scale, so 1995 pixels stay square and all
   the same size). Call inside begin_overlay()'s pixel-space ortho. */
/* `scale` is a FLOAT, not an int. It has to be: the sprite stands in for the 3D cursor
   when the pointer leaves the map, and the 3D cursor is a world-space mesh whose screen
   size varies continuously with camera distance. Snapping the stand-in to whole numbers
   would make it jump a visible step against the thing it is imitating. */
void cur_draw(float col, float row, float scale, double now_ms)
{
    if (!g_curShape || scale <= 0.0f) return;
    cur_animate(now_ms);

    const CurControl* c = cur_control(g_curType);
    const int absframe = c->start + g_curFrame;
    if (absframe >= g_curShape->frames) return;    /* cannot happen with the real table */

    /* One-time texture; per-frame-change refill. 8-bit indices -> RGBA through the
       pack's own palette, index 0 transparent, exactly like db_surface_to_rgba's
       want_alpha path. */
    if (!g_curTex) {
        unsigned char zero[CUR_TEX_POT * CUR_TEX_POT * 4];
        memset(zero, 0, sizeof(zero));
        glGenTextures(1, &g_curTex);
        glBindTexture(GL_TEXTURE_2D, g_curTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        /* NOT registered: UI art is never bilinear. See fx_filter.h. */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, CUR_TEX_POT, CUR_TEX_POT, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, zero);
        g_curUploaded = -1;
    }
    glBindTexture(GL_TEXTURE_2D, g_curTex);
    if (g_curUploaded != absframe) {
        const int w = g_curShape->w, h = g_curShape->h;
        const unsigned char* src = g_curShape->pixels + (size_t)absframe * w * h;
        unsigned char rgba[30 * 24 * 4];
        for (int i = 0; i < w * h; i++) {
            const unsigned char v = src[i];
            rgba[i * 4 + 0] = g_curPal8[v * 3 + 0];
            rgba[i * 4 + 1] = g_curPal8[v * 3 + 1];
            rgba[i * 4 + 2] = g_curPal8[v * 3 + 2];
            rgba[i * 4 + 3] = v ? 255 : 0;
        }
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        g_curUploaded = absframe;
    }

    const float x0 = col - (float)c->hx * scale;
    const float y0 = row - (float)c->hy * scale;
    const float x1 = x0 + (float)g_curShape->w * scale;
    const float y1 = y0 + (float)g_curShape->h * scale;
    const float u1 = (float)g_curShape->w / (float)CUR_TEX_POT;
    const float v1 = (float)g_curShape->h / (float)CUR_TEX_POT;

    glEnable(GL_TEXTURE_2D);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex2f(x0, y0);
    glTexCoord2f(u1,   0.0f); glVertex2f(x1, y0);
    glTexCoord2f(u1,   v1);   glVertex2f(x1, y1);
    glTexCoord2f(0.0f, v1);   glVertex2f(x0, y1);
    glEnd();
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
}

/* ---------- cursor3d_mod.h ---------- */

const unsigned char C3D_STATE[20][4] = {
    { 0,  0,   1, 0}, { 0,  0,   1, 0}, { 1,  1,   1, 0}, { 2,  2,   1, 0},
    { 3,  3, 100, 0}, { 4,  4, 100, 0}, { 5,  5, 100, 0}, { 6,  6, 100, 0},
    { 7,  7,   1, 0}, { 8,  8, 100, 0}, { 9,  9, 100, 0}, {10, 10, 100, 0},
    {11, 11, 100, 0}, {12, 12,   1, 0}, { 7,  7,   1, 1}, { 5,  5,   1, 1},
    { 4,  4, 100, 0}, { 6,  6, 100, 0}, {13, 13,   1, 0}, {13, 13,   1, 1},
};

/* DOS MouseType -> console cursor state.
   NOW READ OUT OF THE ROM, not recognised from the art. The cartridge's own ActionType
   jump table (ROM 0x3FB0, reached from ROM 0x31F08) picks the state, and transcribing it
   fixed three cursors that the old art-derived guess had wrong:

     MOUSE_DEPLOY      12 -> 7    THIS IS THE "SQUEEZED" CURSOR. State 12's model is
                                  code 0x0B, a tall narrow stack of two down-arrows only
                                  240 mesh units wide where every other cursor is
                                  790..1010; drawn at the same 0.25 node scale it reads
                                  as a squashed sliver. The console's deploy state is 7,
                                  model 0x06, the grey four-way diamond (908 x 35 x 904).
                                  Nothing was ever wrong with the bake, the scale or the
                                  aspect: we were drawing the wrong model.
     MOUSE_ENTER        9 -> 12   9 is the AIR STRIKE hexagon.
     MOUSE_AREA_GUARD  11 -> 18   11 is the ion ground ring; 18 is the shield.

   The old comment claimed the 20-entry table holds no superweapon entry. It does:
   demolitions 13, ion cannon 11, nuclear 10, air strike 9, all of which used to fall
   through to the plain arrow. The DOS scroll arrows are a separate matter -- the console
   does have eight of them (model code 0x0E) but it selects them by testing the cursor's
   world position against the map bounds, not through this table at all, and they are
   still unimplemented; left open deliberately.

   ONE case cannot be expressed here: ACTION_TOGGLE_PRIMARY wants state 19, but
   cur_mouse_for_action() folds it into MOUSE_DEPLOY, so through a MouseType it can only
   come out as the deploy diamond. Recorded as a known gap rather than faked.
   (ACTION_HARVEST vs ATTACK and ACTION_SELF over a building vs elsewhere look like two
   more lossy cases but are not: the console's state rows 16/5 and 17/7 are byte-identical
   to each other, so the distinction is invisible.) */
int c3d_state_for_mouse(int mt)
{
    switch (mt) {
    case MOUSE_CAN_MOVE:      return 2;
    case MOUSE_NO_MOVE:       return 3;
    case MOUSE_CAN_SELECT:    return 4;
    case MOUSE_CAN_ATTACK:    return 5;
    case MOUSE_REPAIR:        return 6;
    case MOUSE_DEPLOY:        return 7;
    case MOUSE_ENTER:         return 12;
    case MOUSE_AREA_GUARD:    return 18;
    case MOUSE_DEMOLITIONS:   return 13;
    case MOUSE_ION_CANNON:    return 11;
    case MOUSE_NUCLEAR_BOMB:  return 10;
    case MOUSE_AIR_STRIKE:    return 9;
    case MOUSE_SELL_BACK:
    case MOUSE_SELL_UNIT:     return 8;
    case MOUSE_NO_SELL_BACK:  return 14;
    case MOUSE_NO_REPAIR:     return 15;
    default:                  return 0;
    }
}

int  g_c3dMesh[14];
int  g_c3dFlip[14][8];
int  g_c3dFlipN[14];
int  g_c3dEdgeMesh = -1;
bool g_c3dEdgeArrow = true;
bool g_c3dPush = false;
bool g_c3dFogHole = false;
int g_c3dGreenMesh = -1;

void c3d_green_add(void)
{
    g_c3dGreenMesh = -1;
    for (size_t i = 0; i < g_pack.mesh.size(); i++)
        if (!strcmp(g_pack.mesh[i].name, C3D_GREEN_NAME)) { g_c3dGreenMesh = (int)i; return; }
    PackMesh m;
    memset(m.name, 0, sizeof m.name);
    snprintf(m.name, sizeof m.name, "%s", C3D_GREEN_NAME);
    m.tris.resize(CURSOR_GREEN_NTRIS);
    for (int t = 0; t < CURSOR_GREEN_NTRIS; t++) {
        PackTri& pt = m.tris[t];
        pt.tex = -1;
        pt.mode = MODE_OPAQUE;
        pt.wrap = 0;
        for (int k = 0; k < 3; k++) {
            const CursorGreenVert& g = CURSOR_GREEN_TRIS[t][k];
            PackVert& v = pt.v[k];
            v.x = g.x; v.y = g.y; v.z = g.z;
            v.u = v.v = 0.0f;
            v.r = g.r; v.g = g.g; v.b = g.b; v.a = 255;
        }
    }
    g_pack.mesh.push_back(m);
    g_c3dGreenMesh = (int)g_pack.mesh.size() - 1;
}

bool g_ecurLoaded = false;
bool g_ecurDraw = true;
int  g_ecurMesh[14];
int  g_ecurFlip[14][8];
int  g_ecurEdge = -1;
int  g_ecurCirc = -1;
int  g_ecurAttached = 0;
int  g_ecurMarkDraws = 0;
bool g_ecurRaLoaded = false;
int  g_ecurRaMesh[C3D_RA_N][C3D_RA_MAXFLIP];
int  g_ecurRaFlipN[C3D_RA_N];
const EcurMesh* g_ecurRaDoc[C3D_RA_N];
int  g_ecurRaFirst = -1, g_ecurRaEnd = -1;
int  g_ecurRaAttached = 0;

/* One cursor file, read whole: 0 read, 1 missing, 2 refused (short, foreign, or another
   version than `want`). Version 1 is Tiberian Dawn's ecur.bin; version 2 is Red Alert's
   ecur_ra.bin, whose meshes carry their own parts, turn, flipbook and tracks after their
   triangles (tools/art/remaster/ra/bake_ecur_ra.py has the layout). */
int ecur_read(const char* path, unsigned int want, std::vector<EcurTex>& texs,
                     std::vector<EcurMesh>& meshes)
{
    FILE* f = fopen(path, "rb");
    if (!f) return 1;
    std::vector<unsigned char> b;
    {
        unsigned char buf[65536];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + n);
        fclose(f);
    }
    size_t o = 0;
    bool bad = false;
    unsigned int ver = 0, ntex = 0, nmesh = 0;
    /* bounds-checked little-endian reads: a short or foreign file is refused whole */
    #define ECUR_NEED(n) do { if (o + (size_t)(n) > b.size()) { bad = true; goto done; } } while (0)
    ECUR_NEED(16);
    if (memcmp(&b[0], "ECUR", 4)) { bad = true; goto done; }
    memcpy(&ver, &b[4], 4); memcpy(&ntex, &b[8], 4); memcpy(&nmesh, &b[12], 4);
    o = 16;
    if (ver != want || ntex > 256 || nmesh > 256) { bad = true; goto done; }
    for (unsigned int t = 0; t < ntex; t++) {
        unsigned short w, h;
        ECUR_NEED(4);
        memcpy(&w, &b[o], 2); memcpy(&h, &b[o + 2], 2); o += 4;
        if (!w || !h || w > 256 || h > 256) { bad = true; goto done; }
        ECUR_NEED((size_t)w * h * 4);
        {
            EcurTex tx; tx.w = w; tx.h = h;
            tx.px.assign(b.begin() + o, b.begin() + o + (size_t)w * h * 4);
            texs.push_back(tx);
        }
        o += (size_t)w * h * 4;
    }
    for (unsigned int m = 0; m < nmesh; m++) {
        ECUR_NEED(20);
        EcurMesh em;
        {
            char name[17]; memcpy(name, &b[o], 16); name[16] = 0; em.name = name;
        }
        unsigned int ntri; memcpy(&ntri, &b[o + 16], 4); o += 20;
        ECUR_NEED((size_t)ntri * (4 + 3 * 24));
        em.tris.resize(ntri);
        for (unsigned int t = 0; t < ntri; t++) {
            EcurTri& et = em.tris[t];
            short tex; memcpy(&tex, &b[o], 2);
            et.tex = tex; et.mode = b[o + 2]; et.part = b[o + 3]; o += 4;
            if (et.tex >= (int)ntex || (et.mode != MODE_OPAQUE && et.mode != MODE_XLU)) { bad = true; goto done; }
            for (int k = 0; k < 3; k++) {
                float fv[5]; memcpy(fv, &b[o], 20);
                PackVert& v = et.v[k];
                v.x = fv[0]; v.y = fv[1]; v.z = fv[2]; v.u = fv[3]; v.v = fv[4];
                v.r = b[o + 20]; v.g = b[o + 21]; v.b = b[o + 22]; v.a = b[o + 23];
                o += 24;
            }
        }
        if (ver == 2) {
            ECUR_NEED(6);
            em.nparts = b[o]; em.flags = b[o + 1]; em.nflip = b[o + 2];
            unsigned short nseq; memcpy(&nseq, &b[o + 4], 2); o += 6;
            ECUR_NEED(nseq);
            em.seq.assign(b.begin() + o, b.begin() + o + nseq); o += nseq;
            ECUR_NEED(4);
            unsigned short na; memcpy(&na, &b[o], 2); o += 4;
            em.animFrames = na;
            const size_t nf = (size_t)na * (size_t)em.nparts * 12;
            ECUR_NEED(nf * 4);
            em.animMat.resize(nf);
            if (nf) memcpy(&em.animMat[0], &b[o], nf * 4);
            o += nf * 4;
            for (size_t t = 0; t < em.tris.size(); t++)
                if ((int)em.tris[t].part >= em.nparts) { bad = true; goto done; }
            for (size_t k = 0; k < em.seq.size(); k++)
                if ((int)em.seq[k] >= (em.nflip > 0 ? em.nflip : 1)) { bad = true; goto done; }
        }
        meshes.push_back(em);
    }
done:
    #undef ECUR_NEED
    if (bad || o != b.size()) {
        meshes.clear(); texs.clear();
        return 2;
    }
    return 0;
}

void ecur_load(const char* dir)
{
    if (g_ecurLoaded) return;
    g_ecurLoaded = true;
    char path[512];
    snprintf(path, sizeof path, "%secur/ecur.bin", dir && *dir ? dir : "");
    const int r = ecur_read(path, 1, g_ecurTex, g_ecurFile);
    if (r == 1) {
        fprintf(stderr, "ecur: %s is missing -- Enhanced draws the cartridge's cursors\n", path);
        return;
    }
    if (r == 2) {
        fprintf(stderr, "ecur: %s is not a cursor file this renderer reads -- refused, "
                        "Enhanced draws the cartridge's cursors\n", path);
        return;
    }
    size_t ntris = 0;
    for (size_t m = 0; m < g_ecurFile.size(); m++) ntris += g_ecurFile[m].tris.size();
    printf("ECUR|loaded|meshes %d|textures %d|triangles %d\n", (int)g_ecurFile.size(),
           (int)g_ecurTex.size(), (int)ntris);
    fflush(stdout);
}

/* Mipmapped by hand, as the authored models' textures are (m3_upload_tex): no GLU. */
GLuint ecur_upload(const EcurTex& t)
{
    GLuint gl = 0;
    glGenTextures(1, &gl);
    glBindTexture(GL_TEXTURE_2D, gl);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    std::vector<unsigned char> cur = t.px;
    int w = t.w, h = t.h, level = 0;
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, &cur[0]);
    while (w > 1 || h > 1) {
        const int nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1;
        std::vector<unsigned char> next((size_t)nw * nh * 4);
        for (int y = 0; y < nh; y++)
            for (int x = 0; x < nw; x++) {
                const int sx = x * 2, sy = y * 2;
                const int sx1 = (w > 1 ? sx + 1 : sx), sy1 = (h > 1 ? sy + 1 : sy);
                for (int c = 0; c < 4; c++)
                    next[((size_t)y * nw + x) * 4 + c] = (unsigned char)((
                        cur[((size_t)sy * w + sx) * 4 + c] + cur[((size_t)sy * w + sx1) * 4 + c] +
                        cur[((size_t)sy1 * w + sx) * 4 + c] + cur[((size_t)sy1 * w + sx1) * 4 + c] + 2) / 4);
            }
        cur.swap(next);
        w = nw; h = nh; level++;
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, &cur[0]);
    }
    return gl;
}

/* The cartridge mesh a remastered model stands in for, by its name in the file. */
int ecur_cart_mesh(const std::string& n)
{
    if (n == "CUR0E") return g_c3dEdgeMesh;
    if (n == "CURCIRC") {
        std::map<std::string, PackType>::iterator it = g_pack.type.find("CURCIRC");
        return it == g_pack.type.end() ? -1 : it->second.mesh;
    }
    unsigned int code = 0; int fr = -1;
    if (n.size() == 5 && sscanf(n.c_str(), "CUR%2X", &code) == 1 && code < 14)
        return g_c3dMesh[code];
    if (n.size() == 7 && n[5] == 'F' && sscanf(n.c_str(), "CUR%2XF%d", &code, &fr) == 2
        && code < 14 && fr >= 0 && fr < g_c3dFlipN[code])
        return g_c3dFlip[code][fr];
    return -1;
}

/* After c3d_init has resolved the cartridge's models for this pack: append the textures
   and one mesh per remastered model, each given its cartridge model's part table and
   animation. pack_free deletes them with the rest of the pack. */
void ecur_attach(void)
{
    for (int i = 0; i < 14; i++) {
        g_ecurMesh[i] = -1;
        for (int f = 0; f < 8; f++) g_ecurFlip[i][f] = -1;
    }
    g_ecurEdge = g_ecurCirc = -1;
    g_ecurAttached = 0;
    if (g_ecurFile.empty()) return;
    const int tex0 = (int)g_pack.tex.size();
    for (size_t t = 0; t < g_ecurTex.size(); t++) {
        PackTex pt;
        pt.w = pt.uw = g_ecurTex[t].w;
        pt.h = pt.uh = g_ecurTex[t].h;
        pt.gl = ecur_upload(g_ecurTex[t]);
        pt.gl_gdi = 0;
        for (int e = 0; e < 7; e++) pt.gl_extra[e] = 0;
        g_pack.tex.push_back(pt);
    }
    for (size_t m = 0; m < g_ecurFile.size(); m++) {
        const EcurMesh& em = g_ecurFile[m];
        const int cm = ecur_cart_mesh(em.name);
        if (cm < 0) continue;
        /* copied out before the push_back below can move g_pack.mesh */
        const PackMesh cart = g_pack.mesh[cm];
        const int nparts = (int)cart.parts.size();
        PackMesh pm;
        memset(pm.name, 0, sizeof pm.name);
        snprintf(pm.name, sizeof pm.name, "E%s", em.name.c_str());
        bool fits = true;
        pm.tris.resize(em.tris.size());
        for (size_t t = 0; t < em.tris.size(); t++) {
            const EcurTri& et = em.tris[t];
            if ((int)et.part >= (nparts > 0 ? nparts : 1)) fits = false;
            PackTri& pt = pm.tris[t];
            pt.tex = et.tex >= 0 ? tex0 + et.tex : -1;
            pt.mode = et.mode;
            pt.wrap = 0;
            for (int k = 0; k < 3; k++) pt.v[k] = et.v[k];
        }
        if (!fits) {
            fprintf(stderr, "ecur: %s names a part its cartridge model does not have -- "
                            "drawing the cartridge's\n", em.name.c_str());
            continue;
        }
        /* the file sorts its triangles by part, so each part is one run */
        for (int p = 0; p < nparts; p++) {
            PackPart pp = cart.parts[p];
            int first = -1, n = 0;
            for (size_t t = 0; t < em.tris.size(); t++)
                if (em.tris[t].part == p) { if (first < 0) first = (int)t; n++; }
            if (first < 0) {                     /* empty: placed where it would start */
                first = 0;
                for (size_t t = 0; t < em.tris.size(); t++)
                    if (em.tris[t].part < p) first = (int)t + 1;
            }
            pp.tri0 = first; pp.ntris = n;
            pm.parts.push_back(pp);
        }
        pm.animFrames = cart.animFrames;
        pm.animTicksPerFrame = cart.animTicksPerFrame;
        pm.clips = cart.clips;
        pm.animMat = cart.animMat;
        pm.animVis = cart.animVis;
        g_pack.mesh.push_back(pm);
        const int mi = (int)g_pack.mesh.size() - 1;
        const std::string& n = em.name;
        unsigned int code = 0; int fr = -1;
        if (n == "CUR0E") g_ecurEdge = mi;
        else if (n == "CURCIRC") g_ecurCirc = mi;
        else if (n.size() == 7 && sscanf(n.c_str(), "CUR%2XF%d", &code, &fr) == 2) g_ecurFlip[code][fr] = mi;
        else if (sscanf(n.c_str(), "CUR%2X", &code) == 1) g_ecurMesh[code] = mi;
        g_ecurAttached++;
    }
    printf("ECUR|attached|%d of %d remastered cursor models\n", g_ecurAttached, (int)g_ecurFile.size());
    fflush(stdout);
}

/* Red Alert's file, read once, for the Red Alert module only. */
void ecur_ra_load(const char* dir)
{
    if (!g_raModule || g_ecurRaLoaded) return;
    g_ecurRaLoaded = true;
    char path[512];
    snprintf(path, sizeof path, "%sra3d/ecur/ecur_ra.bin", dir && *dir ? dir : "");
    const int r = ecur_read(path, 2, g_ecurRaTex, g_ecurRaFile);
    if (r) {
        fprintf(stderr, "ecur: %s is %s -- Red Alert draws its own six cursors with the "
                        "cartridge models they came from\n", path,
                r == 1 ? "missing" : "not a cursor file this renderer reads");
        return;
    }
    size_t ntris = 0;
    for (size_t m = 0; m < g_ecurRaFile.size(); m++) ntris += g_ecurRaFile[m].tris.size();
    printf("ECURRA|loaded|meshes %d|textures %d|triangles %d\n", (int)g_ecurRaFile.size(),
           (int)g_ecurRaTex.size(), (int)ntris);
    fflush(stdout);
}

/* After ecur_attach: append Red Alert's textures and models, each with a part table of its
   own (every pivot at the hot spot: nothing turns about a part) and its own tracks. A
   flipbook model's frames are <NAME>F1.. beside <NAME>, its frame 0. */
void ecur_ra_attach(void)
{
    for (int r = 0; r < C3D_RA_N; r++) {
        for (int f = 0; f < C3D_RA_MAXFLIP; f++) g_ecurRaMesh[r][f] = -1;
        g_ecurRaFlipN[r] = 0;
        g_ecurRaDoc[r] = NULL;
    }
    g_ecurRaFirst = g_ecurRaEnd = -1;
    g_ecurRaAttached = 0;
    if (!g_raModule || g_ecurRaFile.empty()) return;
    const int tex0 = (int)g_pack.tex.size();
    for (size_t t = 0; t < g_ecurRaTex.size(); t++) {
        PackTex pt;
        pt.w = pt.uw = g_ecurRaTex[t].w;
        pt.h = pt.uh = g_ecurRaTex[t].h;
        pt.gl = ecur_upload(g_ecurRaTex[t]);
        pt.gl_gdi = 0;
        for (int e = 0; e < 7; e++) pt.gl_extra[e] = 0;
        g_pack.tex.push_back(pt);
    }
    g_ecurRaFirst = (int)g_pack.mesh.size();
    for (size_t m = 0; m < g_ecurRaFile.size(); m++) {
        const EcurMesh& em = g_ecurRaFile[m];
        int r = -1, fr = 0;
        for (int k = 0; k < C3D_RA_N && r < 0; k++) {
            const size_t n = strlen(C3D_RA_NAME[k]);
            if (em.name == C3D_RA_NAME[k]) r = k;
            else if (em.name.size() > n + 1 && !em.name.compare(0, n, C3D_RA_NAME[k])
                     && em.name[n] == 'F' && sscanf(em.name.c_str() + n + 1, "%d", &fr) == 1
                     && fr > 0 && fr < C3D_RA_MAXFLIP) r = k;
        }
        if (r < 0) continue;
        if (em.name == C3D_RA_NAME[r]) fr = 0;
        PackMesh pm;
        memset(pm.name, 0, sizeof pm.name);
        snprintf(pm.name, sizeof pm.name, "E%s", em.name.c_str());
        pm.tris.resize(em.tris.size());
        for (size_t t = 0; t < em.tris.size(); t++) {
            const EcurTri& et = em.tris[t];
            PackTri& pt = pm.tris[t];
            pt.tex = et.tex >= 0 ? tex0 + et.tex : -1;
            pt.mode = et.mode;
            pt.wrap = 0;
            for (int k = 0; k < 3; k++) pt.v[k] = et.v[k];
        }
        /* the file sorts its triangles by part, so each part is one run */
        for (int p = 0; p < em.nparts; p++) {
            PackPart pp;
            pp.role = ROLE_STATIC;
            pp.px = pp.py = pp.pz = 0.0f;
            int first = -1, n = 0;
            for (size_t t = 0; t < em.tris.size(); t++)
                if (em.tris[t].part == p) { if (first < 0) first = (int)t; n++; }
            if (first < 0) {
                first = 0;
                for (size_t t = 0; t < em.tris.size(); t++)
                    if (em.tris[t].part < p) first = (int)t + 1;
            }
            pp.tri0 = first; pp.ntris = n;
            pm.parts.push_back(pp);
        }
        if (fr == 0 && em.animFrames > 0) {
            pm.animFrames = em.animFrames;
            pm.animTicksPerFrame = 1;
            PackClip c; c.t0 = 0; c.t1 = em.animFrames; c.loop = 1;
            pm.clips.push_back(c);
            pm.animMat = em.animMat;
        }
        g_pack.mesh.push_back(pm);
        g_ecurRaMesh[r][fr] = (int)g_pack.mesh.size() - 1;
        if (fr == 0) {
            g_ecurRaDoc[r] = &em;
            g_ecurRaFlipN[r] = em.nflip > 0 ? em.nflip : 1;
        }
        g_ecurRaAttached++;
    }
    g_ecurRaEnd = (int)g_pack.mesh.size();
    /* a model missing a frame its flipbook names is drawn as its frame 0 throughout,
       rather than on a sequence that points at nothing */
    for (int r = 0; r < C3D_RA_N; r++)
        for (int f = 1; f < g_ecurRaFlipN[r]; f++)
            if (g_ecurRaMesh[r][f] < 0) {
                fprintf(stderr, "ecur: Red Alert's %s lacks flipbook frame %d -- drawn still\n",
                        C3D_RA_NAME[r], f);
                g_ecurRaFlipN[r] = 1;
                break;
            }
    printf("ECURRA|attached|%d of %d Red Alert cursor meshes\n", g_ecurRaAttached,
           (int)g_ecurRaFile.size());
    fflush(stdout);
}

/* The glow of a remastered model, drawn after its body: additive, depth tested, depth not
   written, so it never hides what is behind it and never cuts the next cursor. */
void ecur_glow(int mi, float wx, float wz, int face, float ylift, float animT)
{
    if (!ecur_is(mi) || g_c3dFogHole) return;
    /* the caller's state comes back as it was: the on-top cursor has depth writes off */
    GLboolean mask = GL_TRUE;
    GLint src = GL_SRC_ALPHA, dst = GL_ONE_MINUS_SRC_ALPHA;
    const GLboolean blend = glIsEnabled(GL_BLEND);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &mask);
    glGetIntegerv(GL_BLEND_SRC, &src);
    glGetIntegerv(GL_BLEND_DST, &dst);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDepthMask(GL_FALSE);
    draw_mesh(mi, wx, wz, face, MODE_XLU, 0, 0.0f, 0, 1.0f, ylift, false, WOBBLE_NONE, animT);
    glDepthMask(mask);
    glBlendFunc((GLenum)src, (GLenum)dst);
    if (!blend) glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
}

bool g_c3dReady = false;
bool g_c3dUsable = false;
bool g_c3dDraw = true;
bool g_c3dAnim = true;
int  g_c3dForceState = -1;
int  g_c3dForceMouse = -1;
int  g_c3dEdgeFace = -1;
bool g_c3dEdgeBlocked = false;
int  g_c3dOverlayDraws = 0;

void c3d_init(void)
{
    int have = 0;
    for (int i = 0; i < 14; i++) {
        char key[16];
        snprintf(key, sizeof key, "CUR%02X", i);
        std::map<std::string, PackType>::iterator it = g_pack.type.find(key);
        g_c3dMesh[i] = (it == g_pack.type.end() || it->second.conf < 1) ? -1
                                                                       : it->second.mesh;
        if (g_c3dMesh[i] >= 0) have++;
        g_c3dFlipN[i] = 0;
        for (int f = 0; f < 8; f++) {
            snprintf(key, sizeof key, "CUR%02XF%d", i, f);
            std::map<std::string, PackType>::iterator jt = g_pack.type.find(key);
            if (jt == g_pack.type.end() || jt->second.mesh < 0)
                break;
            g_c3dFlip[i][f] = jt->second.mesh;
            g_c3dFlipN[i] = f + 1;
        }
        /* A PARTIAL flipbook is worse than none, and silently so: c3d_flip_index takes
           the PERIOD from times[count], so three of the ion ring's four variants would
           make the cycle 12000 ticks long instead of 16000 and every index after the
           first would be wrong. The count the cartridge's own time table implies is
           fixed, so demand exactly it or take none. */
        const int wantflip = (i == 0x0A) ? 4 : (i == 0x0B) ? 3 : 0;
        if (g_c3dFlipN[i] != wantflip) {
            if (g_c3dFlipN[i] > 0)
                fprintf(stderr, "cursor3d: cursor 0x%02X has %d of %d flipbook frames in "
                                "this pack -- drawing it STATIC rather than on a wrong "
                                "period. Re-bake with tools/bakery/bake5.py.\n",
                        i, g_c3dFlipN[i], wantflip);
            g_c3dFlipN[i] = 0;
        }
    }
    {
        std::map<std::string, PackType>::iterator it = g_pack.type.find("CUR0E");
        g_c3dEdgeMesh = (it == g_pack.type.end() || it->second.conf < 1) ? -1
                                                                        : it->second.mesh;
        if (g_c3dEdgeMesh < 0)
            fprintf(stderr, "cursor3d: no CUR0E in this pack -- the screen-edge scroll "
                            "arrows will not draw. Re-bake with tools/bakery/bake5.py.\n");
    }
    g_c3dReady = true;
    /* REFUSE on a pack that predates the cursor bake, and say so once. Falling back to
       the flat 1995 sprite is the honest failure here: half a cursor set would leave the
       pointer vanishing over some terrain and not others. */
    g_c3dUsable = (have == 14);
    g_c3dGreenMesh = -1;
    if (g_c3dUsable) {
        c3d_green_add();
        ecur_attach();
        ecur_ra_attach();
        int nanim = 0;
        for (int i = 0; i < 14; i++)
            if (g_c3dMesh[i] >= 0 && g_pack.mesh[g_c3dMesh[i]].animFrames > 0)
                nanim++;
        fprintf(stderr, "cursor3d: 14 of 14 console cursor models resolved from the pack; "
                        "%d carry node animation, %d carry a texture flipbook\n",
                nanim, (g_c3dFlipN[0x0A] ? 1 : 0) + (g_c3dFlipN[0x0B] ? 1 : 0));
    }
    else
        fprintf(stderr, "cursor3d: ONLY %d of 14 console cursor models in this pack -- "
                        "keeping the 1995 DOS sprite everywhere. Re-bake with "
                        "tools/bakery/bake5.py.\n", have);
}

int c3d_spin_face(int code, int frame)
{
    /* Red Alert's ground-repair spanner turns by the same law: it is the same spanner in
       gold, and its state row carries the same 100 frames (c3d_ra_row). */
    if ((code != C3D_WRENCH_CODE && code != C3D_RA_GREPAIR) || frame < 0)
        return -1;
    const int frames = C3D_STATE[C3D_WRENCH_STATE][2];
    if (frames <= 1)
        return -1;
    return (frame * 256 / frames) & 255;
}

/* RAM 0x80080FAC: tt = (u32)t mod period, then the first slot whose upper bound is not
   below tt. t is the same t the tracks use, frame * 160 + 1. */
int c3d_flip_index(int code, int frame)
{
    const int* times = (code == 0x0A) ? C3D_FLIP_TIMES_0A
                     : (code == 0x0B) ? C3D_FLIP_TIMES_0B : NULL;
    const int n = g_c3dFlipN[code];
    if (!times || n <= 0 || frame < 0)
        return 0;
    const int period = times[n];
    const int tt = (frame * 160 + 1) % period;
    for (int i = 0; i < n; i++)
        if (tt <= times[i + 1])
            return i;
    return 0;
}

/* RED ALERT'S MODEL CODES. Under Enhanced with its file attached: the model's flipbook frame
   for this clock frame (its own sequence over the cycle; frame 0 when the state does not
   animate). Otherwise the cartridge model its shape came from, by the ordinary rule. */
int c3d_ra_mesh_for(int code, int frame)
{
    const int r = code - C3D_RA_FIRST;
    if (r < 0 || r >= C3D_RA_N) return -1;
    if (ecur_on() && g_ecurRaMesh[r][0] >= 0) {
        int k = 0;
        const EcurMesh* d = g_ecurRaDoc[r];
        if (g_ecurRaFlipN[r] > 1 && frame >= 0 && d && !d->seq.empty())
            k = d->seq[(size_t)frame % d->seq.size()];
        if (k >= g_ecurRaFlipN[r] || g_ecurRaMesh[r][k] < 0) k = 0;
        return g_ecurRaMesh[r][k];
    }
    return C3D_RA_CART[r] >= 0 ? c3d_mesh_for(C3D_RA_CART[r], frame) : -1;
}

int c3d_mesh_for(int code, int frame)
{
    if (code >= C3D_RA_FIRST) return c3d_ra_mesh_for(code, frame);
    if (code == 0x00 && c3d_green_on()) return g_c3dGreenMesh;
    int mi = g_c3dMesh[code];
    int fi = -1;
    if (g_c3dFlipN[code] > 0) {
        fi = frame < 0 ? 0 : c3d_flip_index(code, frame);
        mi = g_c3dFlip[code][fi];
    }
    /* Enhanced: the remastered model, the flipbook's frame for the same index */
    if (ecur_on()) {
        const int em = fi >= 0 ? g_ecurFlip[code][fi] : g_ecurMesh[code];
        if (em >= 0) return em;
    }
    return mi;
}

bool g_c3dOnTop = true;
bool g_c3dShadow = true;
float g_c3dZoomK = 1.0f;
float g_c3dShadowAlpha = 64.0f;
float g_c3dShadowOff   = 56.0f;

void c3d_draw_shadow(int code, float wx, float wz, int frame)
{
    if (!g_c3dShadow || g_c3dFogHole) return;
    const int mi = c3d_mesh_for(code, frame);
    if (mi < 0) return;
    /* THE SHADOW ANIMATES WITH THE CURSOR. This used to pass -1 for the animation time
       while the body passed the real frame, so a spinning or pulsing cursor cast a
       frozen silhouette -- it was seen immediately. The flipbook cursors were already
       right (their frame picks the MESH, above); it was the PKB node animation that was
       switched off. Same expression as c3d_draw_one uses, so the two cannot drift. */
    const float animT = (frame < 0) ? -1.0f : (float)frame;
    /* A REAL PROJECTED SHADOW, not a blob. The cursor's own mesh is drawn a second
       time, FLATTENED onto the ground and filled flat black, so the shape on the
       terrain is the cursor's actual silhouette -- the reported "the N64's were real 3D
       shadows". The blob this replaces used the infantry shadow art and read as a soft
       smudge that had nothing to do with the cursor's shape.

       The flattening is a 3x4 through draw_mesh's extraMat slot -- the same slot the
       debris chunks use for their tumble -- with the Y row zeroed, so every vertex
       collapses to the model's y=0 plane while x and z are untouched. No new draw path,
       no second copy of the vertex pipeline.

       STILL AUTHORED, and still on the report rather than on a decode: the ROM
       search for a cursor shadow came up empty (all fourteen meshes carry no shadow
       triangles; the type-2 handler calls no shadow routine; its one cursor-specific
       routine only draws the node). What is decoded here is the ART -- it is the
       cursor's own geometry -- and what is ours is the projection and the alpha. */
    static const float FLATTEN[12] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 0.0f,      /* y row zeroed: the model collapses to y = 0 */
        0.0f, 0.0f, 1.0f, 0.0f,
    };
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDisable(GL_DEPTH_TEST);
    g_meshShadowPass  = true;
    g_meshShadowAlpha = (unsigned char)g_c3dShadowAlpha;
    /* Thrown along the SAME diagonal every other shadow in the game uses (+X east,
       -Z north), just further, because a cursor floats well clear of the ground and a
       shadow directly beneath it reads as dirt rather than as a shadow. */
    /* The throw is in world leptons, so it takes the pointer's zoom factor too, or the
       shadow would drift away from a pointer held at constant size. 1 at the default
       distance and always under Classic. */
    /* Enhanced cursors can be much smaller than their cartridge counterparts.
       Their old world-space throw ignored both size dials, leaving a detached
       silhouette. Keep the shadow close and scale its throw with the same body. */
    const float throwScale = g_fx.enabled
        ? 0.25f * g_fx.cursor_scale * c3d_green_rescale(code) * ecur_rescale(mi) : 1.0f;
    const float ox = g_c3dShadowOff / 256.0f * g_c3dZoomK * throwScale;
    const float oz = -g_c3dShadowOff / 256.0f * g_c3dZoomK * throwScale;
    /* THE SPIN REACHES THE SILHOUETTE, for exactly the reason the animation time above
       does: a wrench that turned while its shadow lay still would be the same defect in
       a different channel. Same call, same argument, so the two cannot drift. */
    const int face = c3d_screen_face(c3d_spin_face(code, frame));
    /* The green pointer's own size dial, undone below with nothing between. */
    const float shadowScaleSave = MODEL_SCALE;
    MODEL_SCALE = shadowScaleSave * c3d_green_rescale(code) * ecur_rescale(mi);
    /* Both passes, so a cursor whose marker is cutout still casts its whole shape. */
    draw_mesh(mi, wx + ox, wz + oz, face, MODE_OPAQUE,
              0, 0.0f, 0, 1.0f, C3D_CURSOR_LIFT, false, WOBBLE_NONE, animT, FLATTEN);
    /* Same coverage rule as the body above, or the marker we just stopped drawing would
       still cast a wedge-shaped shadow on the ground. */
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    draw_mesh(mi, wx + ox, wz + oz, face, MODE_CUTOUT,
              0, 0.0f, 0, 1.0f, C3D_CURSOR_LIFT, false, WOBBLE_NONE, animT, FLATTEN);
    glDisable(GL_ALPHA_TEST);
    MODEL_SCALE = shadowScaleSave;
    g_meshShadowPass = false;
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
    glColor3f(1.0f, 1.0f, 1.0f);
}

void c3d_draw_one(int code, float wx, float wz, int frame,
                         float ylift, C3dDepth depth, bool marker)
{
    if (code < 0 || (code >= 14 && (code < C3D_RA_FIRST || code >= C3D_RA_FIRST + C3D_RA_N))) return;
    /* A flipbook cursor draws one of its per-frame variants instead of the base mesh;
       the variants differ only in the image the G_SETTIMG address selects, which is
       exactly what the console's texture animation rewrites. The green pointer replaces
       code 0x00 here too; see c3d_mesh_for. */
    const int mi = c3d_mesh_for(code, frame);
    if (mi < 0) return;
    /* Its own size dial, restored at the end of this function. */
    const float oneScaleSave = MODEL_SCALE;
    MODEL_SCALE = oneScaleSave * c3d_green_rescale(code) * ecur_rescale(mi);
    /* The PKB node animation, driven off the console's own frame index. Static states
       pass -1 and take the identical path they always did. */
    const float animT = (frame < 0) ? -1.0f : (float)frame;
    /* DEPTH. The cursor is an ordinary node in the console's scene, so it is depth
       TESTED and depth WRITING, and a hill in front of the picked point occludes it.
       That is the decoded behaviour and it is still the default.

       It also means a BUILDING the cursor is standing on cuts through it, because the
       cursor body sits only y 100..250 (0.10..0.24 cell) above the ground while a
       structure is far taller. It was reported exactly that, and --cursorontop lifts the
       cursor out of the depth buffer so it always draws over the scene. That is a
       DEVIATION and is off by default: what the console does about it has not been
       decoded, and the cursor's own draw-command handler (type 2, RAM 0x8004C890) has
       not been read far enough to say. Recorded as a known gap. */
    if (depth == C3D_DEPTH_OVER_NO_DEPTH) {
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
    } else if (depth == C3D_DEPTH_OVER_WRITE_DEPTH) {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_ALWAYS);
        glDepthMask(GL_TRUE);
    }
    /* The spin, and the ONLY place this model's yaw comes from. See c3d_spin_face:
       every code but 0x05 gets -1 back, which is draw_mesh's "no yaw", so nothing that
       drew still before this line moves after it. */
    const int face = c3d_screen_face(c3d_spin_face(code, frame));
    draw_mesh(mi, wx, wz, face, MODE_OPAQUE, 0, 0.0f, 0, 1.0f, ylift, true,
              WOBBLE_NONE, animT);
    ecur_glow(mi, wx, wz, face, ylift, animT);
    /* THE GROUND MARKER OBEYS ITS OWN ALPHA BIT, and that is a REVERSAL. Ten of the
       fourteen models end their display list with one flat triangle at exactly y=0 --
       a wedge under the floating pointer -- and every one of them textures it from the
       same 2x2 CI8 image, palette index 0x82. Through the cartridge's own TLUT that
       index is (165,165,165) with the **RGBA5551 alpha bit CLEAR**, i.e. the cartridge
       itself marks those four texels transparent.

       This used to draw with the alpha test switched OFF, on the reading that the
       console shows the wedge anyway because its rendermode (G_SETOTHERMODE_L
       0x00553078) does not take coverage from that alpha. That reading put a solid
       165,165,165 wedge under every cursor, and it is exactly the "small grey triangle
       connected to every 3D cursor" was reported on 18 Aug -- twice, the second time
       with a photograph, after a first round had gone looking at the slab's side walls
       instead. He is right and the earlier reading was wrong: the only thing that
       argued for drawing it was an interpretation of footage, while the cartridge's own
       texture data says transparent in as many words.

       So the ordinary cutout rule applies here like everywhere else. The alpha test is
       enabled explicitly rather than inherited, because this is the last world pass and
       what the pass before it left behind is not this function's business.

       Every cursor mesh's only cutout triangle IS this marker (audited across all 14),
       except CUR0C, which is entirely cutout and which no state in c3d_state_for_mouse
       ever selects -- so this switch cannot silently remove a cursor anyone can see. */
    /* AND OVER A BUILDING IT IS NOT DRAWN AT ALL, which is a choice and not an
       omission. The triangle is a GROUND marker: it names the map cell the floating
       pointer is over, and it is modelled at exactly y=0 for that job. A wrench standing
       over a roof is over no cell in that sense -- its anchor cell is the building's own,
       which the building already occupies -- so a marker there would be a claim about the
       ground that the ground cannot see anyway, lying inside the structure's mesh.
       WHAT IT COSTS TODAY, MEASURED RATHER THAN ASSUMED: CUR05 bakes 65 triangles, 64
       opaque and exactly 1 cutout, and that one cutout triangle IS the marker (wrenchdump
       prints all three numbers). So this switch removes a real triangle from a real draw
       and is not a no-op dressed up as a decision. What it does NOT do is change what the
       pointer looks like: the pointer still asks for the marker, and the alpha test still
       throws its texels away on this bake for the reason written above. If a later bake
       gives that triangle opaque texels, the pointer grows a wedge and the wrench does
       not, which is the difference this argument is about. */
    if (marker) {
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.5f);
        draw_mesh(mi, wx, wz, face, MODE_CUTOUT, 0, 0.0f, 0, 1.0f, ylift, true,
                  WOBBLE_NONE, animT);
        glDisable(GL_ALPHA_TEST);
    }
    if (depth == C3D_DEPTH_OVER_NO_DEPTH) {
        glDepthMask(GL_TRUE);
        glEnable(GL_DEPTH_TEST);
    } else if (depth == C3D_DEPTH_OVER_WRITE_DEPTH) {
        glDepthFunc(GL_LEQUAL);   /* the frame's own function, set once at its start */
    }
    MODEL_SCALE = oneScaleSave;
}

/* ---- RED ALERT'S STATE TABLE ---------------------------------------------------------
   Red Alert's MouseType (redalert/defines.h) is longer than Tiberian Dawn's and ordered
   differently past the shared head; cursors.h carries its extra states after Tiberian
   Dawn's in the one enum the host speaks, and this is the table that turns each into what
   the cartridge's state rows hold: the model, the frame count of its clock (1 still, 100 a
   cycle) and the no-entry overlay flag. The fifteen states Red Alert shares with Tiberian
   Dawn take Tiberian Dawn's own row, as the cross-reference approved them (the same move,
   no-move, deploy, attack, sell, repair, nuke, air strike, demolitions and area guard; the
   sell-unit dollar is the gold one, as on the cartridge). The rest:

     HEAL           its own disc and cross, pulsing          100
     DAMAGE         its own red arrows, chasing              100
     GREPAIR        its own gold spanner, turning            100
     STAY_ATTACK    the attack cursor (CUR04)                100
     NO_DEPLOY      the deploy diamond (CUR06), still, under the sign
     NO_ENTER       the enter arrows (CUR0B), still, under the sign
     NO_GREPAIR     the gold spanner, still, under the sign
     CHRONO_SELECT  its own green brackets, pulsing          100
     CHRONO_DEST    the move cursor and its closing rings    100
     RADAR_CURSOR   its own frame, drawn over the radar map (c3d_overlay), never on the
                    ground

   The refused cursors are the cartridge's own rule (state rows 14, 15 and 19): the model
   held still with the no-entry sign drawn over it. NO_SCROLL is not a row: the scroll arrow
   is chosen by where the cursor stands, and c3d_draw_body answers it at the map's edge. */
void c3d_ra_row(int mt, int* code, int* frames, int* noentry)
{
    *frames = 1; *noentry = 0;
    switch (mt) {
    case MOUSE_HEAL:          *code = C3D_RA_HEAL;          *frames = 100; return;
    case MOUSE_DAMAGE:        *code = C3D_RA_DAMAGE;        *frames = 100; return;
    case MOUSE_GREPAIR:       *code = C3D_RA_GREPAIR;       *frames = 100; return;
    case MOUSE_STAY_ATTACK:   *code = 0x04;                 *frames = 100; return;
    case MOUSE_NO_DEPLOY:     *code = 0x06;                 *noentry = 1;  return;
    case MOUSE_NO_ENTER:      *code = 0x0B;                 *noentry = 1;  return;
    case MOUSE_NO_GREPAIR:    *code = C3D_RA_GREPAIR;       *noentry = 1;  return;
    case MOUSE_CHRONO_SELECT: *code = C3D_RA_CHRONO_SELECT; *frames = 100; return;
    case MOUSE_CHRONO_DEST:   *code = C3D_RA_CHRONO_DEST;   *frames = 100; return;
    case MOUSE_RADAR_CURSOR:  *code = C3D_RA_RADAR;                        return;
    default: {
        const int st = c3d_state_for_mouse(mt);
        *code = C3D_STATE[st][0]; *frames = C3D_STATE[st][2]; *noentry = C3D_STATE[st][3];
        return;
    }
    }
}

/* The row this draw uses: Red Alert's table in the Red Alert module, the cartridge's
   twenty states everywhere else. One place, so the dump and the draw agree. */
void c3d_row_now(int mousetype, int* code, int* frames, int* noentry)
{
    if (g_raModule) {
        c3d_ra_row(c3d_ra_mouse_now(mousetype), code, frames, noentry);
        return;
    }
    const int st = c3d_state_now(mousetype);
    *code = C3D_STATE[st][0]; *frames = C3D_STATE[st][2]; *noentry = C3D_STATE[st][3];
}

/* The ground footprint of a mesh in raw mesh units, x east and z south, its body only
   (the glow is left out). Measured once a mesh and kept. False for a mesh with nothing. */
bool c3d_mesh_footprint(int mi, float* x0, float* x1, float* z0, float* z1)
{
    /* kept per mesh AND per triangle list, so a pack loaded for the next mission that
       puts another model at the same index is measured afresh */
    static int lastMi = -2;
    static const void* lastTris = NULL;
    static size_t lastCount = 0;
    static float fx0, fx1, fz0, fz1;
    static bool ok = false;
    if (mi < 0 || mi >= (int)g_pack.mesh.size()) return false;
    const void* tris = g_pack.mesh[mi].tris.data();
    const size_t count = g_pack.mesh[mi].tris.size();
    if (mi != lastMi || tris != lastTris || count != lastCount) {
        lastMi = mi; lastTris = tris; lastCount = count; ok = false;
        fx0 = fz0 = 1e30f; fx1 = fz1 = -1e30f;
        for (const PackTri& t : g_pack.mesh[mi].tris) {
            if (t.mode == MODE_XLU) continue;
            for (int k = 0; k < 3; k++) {
                if (t.v[k].x < fx0) fx0 = t.v[k].x;
                if (t.v[k].x > fx1) fx1 = t.v[k].x;
                if (t.v[k].z < fz0) fz0 = t.v[k].z;
                if (t.v[k].z > fz1) fz1 = t.v[k].z;
                ok = true;
            }
        }
    }
    if (!ok) return false;
    *x0 = fx0; *x1 = fx1; *z0 = fz0; *z1 = fz1;
    return true;
}

float c3d_edge_heading(float wx, float wz)
{
    /* Cells to leptons, the engine's own 256 per cell. The bounds are the map rect the
       renderer already keeps: cells g_mapX..g_mapX+g_mapW-1 inclusive. */
    const float lx = wx * 256.0f, lz = wz * 256.0f;
    const float x0 = (float)g_mapX * 256.0f;
    const float y0 = (float)g_mapY * 256.0f;
    const float x1 = (float)(g_mapX + g_mapW - 1) * 256.0f + 255.0f;
    const float y1 = (float)(g_mapY + g_mapH - 1) * 256.0f + 255.0f;
    const float m = (float)C3D_EDGE_LEPTONS;

    if (lx - x0 < m) {                       /* west edge */
        if (lz - y0 < m) return 45.0f;       /* NW */
        if (y1 - lz < m) return 135.0f;      /* SW */
        return 90.0f;                        /* W  */
    }
    if (x1 - lx < m) {                       /* east edge */
        if (lz - y0 < m) return 315.0f;      /* NE */
        if (y1 - lz < m) return 225.0f;      /* SE */
        return 270.0f;                       /* E  */
    }
    if (lz - y0 < m) return 0.0f;            /* N */
    if (y1 - lz < m) return 180.0f;          /* S */
    return -1.0f;
}

void c3d_draw_push(float wx, float wz)
{
    static const int   FACE[4] = { 0, 64, 128, 192 };
    static const float OFF[4][2] = { { 0.0f, -1.0f }, { 1.0f, 0.0f },
                                     { 0.0f,  1.0f }, { -1.0f, 0.0f } };
    const float save = MODEL_SCALE;
    int i;
    const int em = c3d_edge_mesh();
    if (em < 0) return;
    glColor3f(1.0f, 1.0f, 1.0f);
    if (g_c3dOnTop) { glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); }
    MODEL_SCALE = save * C3D_PUSH_HALF * ecur_rescale(em);
    /* UNDER THE PERSPECTIVE ROW'S YAW the four arrows follow the SCREEN's edges, which
       is what they illustrate (rpush_step pushes in screen space): each heading gains
       the yaw in DirType units and each offset is turned by it. The sign runs the other
       way from sprite_facing_bias, because this turns a screen direction into a world
       one where that turns a world direction into a screen one; check a diagonal, not a
       cardinal, as the note above says. At yaw 0 every number here is what it was. */
    {
        const float yaw = (g_camMode == CAM_N64) ? g_camYaw : 0.0f;
        const float c = cosf(yaw), s = sinf(yaw);
        const int   turn = (int)lroundf(yaw * 256.0f / (2.0f * (float)M_PI));
        for (i = 0; i < 4; i++) {
            const float ox = OFF[i][0] * c - OFF[i][1] * s;
            const float oz = OFF[i][0] * s + OFF[i][1] * c;
            const float px = wx + ox * C3D_PUSH_SPREAD * g_c3dZoomK;
            const float pz = wz + oz * C3D_PUSH_SPREAD * g_c3dZoomK;
            draw_mesh(em, px, pz, (FACE[i] + turn) & 255, MODE_OPAQUE, 0, 0.0f, 0, 1.0f,
                      C3D_PUSH_LIFT, true, WOBBLE_NONE, -1.0f);
            ecur_glow(em, px, pz, (FACE[i] + turn) & 255, C3D_PUSH_LIFT, -1.0f);
        }
    }
    MODEL_SCALE = save;
    if (g_c3dOnTop) { glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); }
    glDisable(GL_TEXTURE_2D);
}

/* THE CURSOR'S SIZE UNDER ENHANCED: the cursor_scale dial (0.7 by request, 5 Sep 2026).
   MODEL_SCALE is the one knob draw_mesh has, and the push pointer already nests a scale
   of its own inside it, so the multiply wraps the whole draw and is undone on the way
   out. Classic never multiplies, so it never rounds. */
/* AND THROUGH THE ZOOM IT HOLDS ITS SIZE, under Enhanced: cursor_zoom_factor scales the
   model by the ratio of the ground's depth under this screen row now to its depth at the
   default distance, which is exactly 1 there and always under Classic. The tip is the
   model's anchor and a uniform scale about the anchor leaves it on the picked point, so
   picking is untouched. g_c3dZoomK carries the same number to the two things that are
   measured in WORLD units rather than through MODEL_SCALE -- the shadow's throw and the
   push pointer's spread -- and is 1 outside this call, so the repair wrench over a
   building (which draws through c3d_draw_one directly and is a world marker, not the
   pointer) keeps its world size. */
void c3d_draw(int mousetype, float wx, float wz)
{
    const float save = MODEL_SCALE;
    g_c3dZoomK = cursor_zoom_factor(wx, wz);
    if (g_fx.enabled) MODEL_SCALE = save * g_fx.cursor_scale * g_c3dZoomK;
    c3d_draw_body(mousetype, wx, wz);
    MODEL_SCALE = save;
    g_c3dZoomK = 1.0f;
}

void c3d_draw_body(int mousetype, float wx, float wz)
{
    if (!c3d_have()) return;

    /* THE PUSH POINTER WINS, and it is asked BEFORE the map-edge arrow rather than folded
       into it. The edge arrow's own block below is left exactly as it was, so with the
       push inactive this function behaves byte for byte as it did. */
    if (g_c3dPush) { c3d_draw_push(wx, wz); return; }

    /* AT THE EDGE the cartridge draws the scroll arrow INSTEAD of the ordinary cursor --
       its handler binds cursorNodeTable[0x0E] and returns, never reaching the state
       table's own model. */
    if (g_c3dEdgeArrow && g_c3dEdgeMesh >= 0) {
        /* DirType units, 256 to the turn, already turned round out of the cartridge's
           counter-clockwise degrees. draw_mesh spends this through facing_rot() with no
           model_face_bias in the way, so what c3d_edge_face returns is what the model turns
           by. */
        const int face = c3d_edge_face(wx, wz);
        g_c3dEdgeFace = face;
        g_c3dEdgeBlocked = false;
        if (face >= 0) {
            glColor3f(1.0f, 1.0f, 1.0f);
            if (g_c3dOnTop) { glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); }
            const int em = c3d_edge_mesh();
            const float esave = MODEL_SCALE;
            MODEL_SCALE = esave * ecur_rescale(em);
            draw_mesh(em, wx, wz, face, MODE_OPAQUE, 0, 0.0f, 0, 1.0f, 0.012f,
                      true, WOBBLE_NONE, -1.0f);
            ecur_glow(em, wx, wz, face, 0.012f, -1.0f);
            MODEL_SCALE = esave;
            if (g_c3dOnTop) { glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); }
            /* RED ALERT'S NO_SCROLL: the view cannot go any further the way the arrow
               points, so the arrow is refused as the cartridge refuses a cursor, held still
               with the no-entry sign over it. The arrow points the way the cartridge's
               counter-clockwise degrees say (0 north, 90 west), which in world cells is
               (-sin, -cos). Tiberian Dawn keeps the plain arrow, as the cartridge does. */
            if (g_raModule) {
                const float h = c3d_edge_heading(wx, wz) * (float)M_PI / 180.0f;
                g_c3dEdgeBlocked = c3d_cam_blocked(-sinf(h), -cosf(h));
                if (g_c3dEdgeBlocked)
                    c3d_draw_one(C3D_NOENTRY_CODE, wx, wz, -1, C3D_CURSOR_LIFT,
                                 g_c3dOnTop ? C3D_DEPTH_OVER_NO_DEPTH : C3D_DEPTH_TESTED, true);
            }
            glDisable(GL_TEXTURE_2D);
            return;
        }
    }

    int code = 0, frames = 1, noentry = 0;
    c3d_row_now(mousetype, &code, &frames, &noentry);
    const int frame = c3d_anim_frame(frames);
    /* Shadow first, so the cursor body composites over it. Drawn once for the whole
       cursor rather than per model, or the no-entry ring would double the darkness. */
    c3d_draw_shadow(code, wx, wz, frame);
    glColor3f(1.0f, 1.0f, 1.0f);
    const C3dDepth pdepth = g_c3dOnTop ? C3D_DEPTH_OVER_NO_DEPTH : C3D_DEPTH_TESTED;
    c3d_draw_one(code, wx, wz, frame, C3D_CURSOR_LIFT, pdepth, true);
    /* The overlay ring is state 3's model, whose own state row carries frameCount 1: it
       is static on the cartridge and stays static here. */
    if (noentry)                       /* no-sell / no-repair: the ring goes on top */
        c3d_draw_one(C3D_NOENTRY_CODE, wx, wz, -1, C3D_CURSOR_LIFT, pdepth, true);
    glDisable(GL_TEXTURE_2D);
}

bool c3d_overlay(int code, float col, float row, float pxPerCell, int fbw, int fbh,
                        bool cartridge)
{
    if (!c3d_have() || pxPerCell <= 0.0f) return false;
    const int mi = c3d_mesh_for(code, -1);
    /* the remastered set's, or with cartridge set the console's own model of the state */
    if (mi < 0 || !(ecur_is(mi) || cartridge)) return false;
    return c3d_overlay_mesh(mi, -1, col, row, pxPerCell, fbw, fbh);
}

/* The same flat draw for a mesh named directly, turned to a facing in DirType units (0
   north, 64 east), or -1 for the model's own. The view looks north, so north is up the
   screen and a facing is a screen direction. The screen-edge scroll arrow is the caller
   that turns: one model, eight ways. */
bool c3d_overlay_mesh(int mi, int face, float col, float row, float pxPerCell,
                             int fbw, int fbh)
{
    if (!c3d_have() || pxPerCell <= 0.0f || mi < 0) return false;
    const float ax = (float)g_mapX + 0.5f, az = (float)g_mapY + 0.5f;
    const float ay = terrain_y(ax, az) + C3D_CURSOR_LIFT;
    const float t = 55.0f * (float)M_PI / 180.0f, c = cosf(t), sn = sinf(t);
    /* world (x east, y up, z south) to screen (x right, y down): column-major */
    const GLfloat tilt[16] = { 1.0f, 0.0f, 0.0f, 0.0f,
                               0.0f, -c,   -sn,  0.0f,
                               0.0f, sn,   -c,   0.0f,
                               0.0f, 0.0f, 0.0f, 1.0f };
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0.0, (double)fbw, (double)fbh, 0.0, -4096.0, 4096.0);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glTranslatef(col, row, 0.0f);
    glScalef(pxPerCell, pxPerCell, pxPerCell);
    glMultMatrixf(tilt);
    glTranslatef(-ax, -ay, -az);
    const GLboolean depth = glIsEnabled(GL_DEPTH_TEST);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glColor3f(1.0f, 1.0f, 1.0f);
    const float save = MODEL_SCALE;
    const bool noShroud = g_meshNoShroud;    /* a sidebar picture: no fog of war on it */
    g_meshNoShroud = true;
    MODEL_SCALE = 1.0f / 1024.0f;
    draw_mesh(mi, ax, az, face, MODE_OPAQUE, 0, 0.0f, 0, 1.0f, C3D_CURSOR_LIFT, true,
              WOBBLE_NONE, -1.0f);
    ecur_glow(mi, ax, az, face, C3D_CURSOR_LIFT, -1.0f);
    MODEL_SCALE = save;
    g_meshNoShroud = noShroud;
    glDepthMask(GL_TRUE);
    if (depth) glEnable(GL_DEPTH_TEST);
    glDisable(GL_TEXTURE_2D);
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    g_c3dOverlayDraws++;
    return true;
}

void c3d_dump(int mousetype)
{
    if (!g_c3dReady) c3d_init();
    if (g_raModule) { c3d_ra_dump(mousetype); return; }
    const int st = c3d_state_now(mousetype);
    const int code = C3D_STATE[st][0];
    const int frames = C3D_STATE[st][2];
    const int frame = c3d_anim_frame(frames);
    const int flip = (g_c3dFlipN[code] > 0 && frame >= 0)
                     ? c3d_flip_index(code, frame) : -1;
    const int mi = c3d_mesh_for(code, frame);
    const int nf = (mi >= 0) ? g_pack.mesh[mi].animFrames : 0;
    const int np = (mi >= 0) ? (int)g_pack.mesh[mi].parts.size() : 0;
    printf("CURSOR3D|usable=%d|draw=%d|anim=%d|state=%d|code=0x%02X|frames=%d|frame=%d"
           "|flipvariants=%d|flip=%d|mesh=%d|animframes=%d|parts=%d\n",
           g_c3dUsable ? 1 : 0, g_c3dDraw ? 1 : 0, g_c3dAnim ? 1 : 0, st, code, frames,
           frame, g_c3dFlipN[code], flip, mi, nf, np);
    /* The green pointer's own line, so a gate can tell the swap happened from the mesh
       index and the size it was drawn at, not from the colour of some pixels. */
    printf("CURSOR3DGREEN|have=%d|on=%d|drawn=%d|mesh=%d|tris=%d|size=%.2f\n",
           g_c3dGreenMesh >= 0 ? 1 : 0, c3d_green_on() ? 1 : 0,
           (code == 0x00 && mi >= 0 && mi == g_c3dGreenMesh) ? 1 : 0, g_c3dGreenMesh,
           g_c3dGreenMesh >= 0 ? (int)g_pack.mesh[g_c3dGreenMesh].tris.size() : 0,
           (g_fx.enabled ? g_fx.cursor_scale : 1.0f) * c3d_green_rescale(code));
    /* The remastered cursors' own line: which mesh this state draws, whether it is the
       remastered one, its body and glow triangles, the size it is drawn at against the
       cartridge's, and the cartridge mesh whose animation it borrowed. */
    {
        int body = 0, glow = 0;
        if (mi >= 0)
            for (size_t t = 0; t < g_pack.mesh[mi].tris.size(); t++)
                (g_pack.mesh[mi].tris[t].mode == MODE_XLU ? glow : body)++;
        printf("CURSOR3DECUR|have=%d|on=%d|drawn=%d|name=%s|body=%d|glow=%d|size=%.4f|scale=%.4f"
               "|cart=%d|cartframes=%d|markdraws=%d\n",
               g_ecurAttached, ecur_on() ? 1 : 0, ecur_is(mi) ? 1 : 0,
               mi >= 0 ? g_pack.mesh[mi].name : "-", body, glow,
               (g_fx.enabled ? g_fx.cursor_scale : 1.0f) * ecur_rescale(mi), ecur_rescale(mi),
               g_c3dMesh[code], g_c3dMesh[code] >= 0 ? g_pack.mesh[g_c3dMesh[code]].animFrames : 0,
               g_ecurMarkDraws);
    }
    if (mi < 0 || nf <= 0 || frame < 0)
        return;
    const PackMesh& m = g_pack.mesh[mi];
    const int f = (frame < nf) ? frame : nf - 1;
    for (int pi = 0; pi < np; pi++) {
        const float* a = &m.animMat[((size_t)f * np + pi) * 12];
        const PackPart& p = m.parts[pi];
        /* The node's own rest anchor carried through this frame's delta. |moved| is the
           distance that node has travelled from its rest pose in MESH units, which is
           the number the cartridge's own tracks are quoted in (cursor 0x06's arms are
           authored to travel 200). The raw translation column is printed too because it
           is what draw_mesh adds, and for a rotating node the two differ. */
        const float mx = a[0] * p.px + a[1] * p.py + a[2]  * p.pz + a[3];
        const float my = a[4] * p.px + a[5] * p.py + a[6]  * p.pz + a[7];
        const float mz = a[8] * p.px + a[9] * p.py + a[10] * p.pz + a[11];
        const float dx = mx - p.px, dy = my - p.py, dz = mz - p.pz;
        printf("CURSOR3DPART|p=%d|tri0=%d|ntris=%d|pivot=%.1f,%.1f,%.1f"
               "|moved=%.2f|t=%.2f,%.2f,%.2f\n",
               pi, p.tri0, p.ntris, p.px, p.py, p.pz,
               sqrtf(dx * dx + dy * dy + dz * dz), a[3], a[7], a[11]);
    }
}

/* Red Alert's line: the mouse state (forced or the engine's), the row it took, the mesh
   drawn for it this frame and whether that mesh is a remastered one (ecur) and Red Alert's
   own (own), the flipbook frame of its count, the spanner's facing, the body and glow
   triangles, and what the last world draw did at the map's edge. A model with tracks
   prints each part's scale this frame. */
void c3d_ra_dump(int mousetype)
{
    const int mt = c3d_ra_mouse_now(mousetype);
    int code = 0, frames = 1, noentry = 0;
    c3d_ra_row(mt, &code, &frames, &noentry);
    const int frame = c3d_anim_frame(frames);
    const int mi = c3d_mesh_for(code, frame);
    int flip = -1, nflip = 0;
    if (code >= C3D_RA_FIRST && code < C3D_RA_FIRST + C3D_RA_N) {
        const int r = code - C3D_RA_FIRST;
        nflip = g_ecurRaFlipN[r];
        for (int k = 0; k < C3D_RA_MAXFLIP; k++)
            if (g_ecurRaMesh[r][k] == mi && mi >= 0) { flip = k; break; }
    }
    int body = 0, glow = 0;
    if (mi >= 0)
        for (size_t t = 0; t < g_pack.mesh[mi].tris.size(); t++)
            (g_pack.mesh[mi].tris[t].mode == MODE_XLU ? glow : body)++;
    printf("CURSOR3DRA|mouse=%s|forced=%d|code=0x%02X|frames=%d|frame=%d|noentry=%d|mesh=%s"
           "|ecur=%d|own=%d|flip=%d/%d|spin=%d|body=%d|glow=%d|animframes=%d|size=%.4f"
           "|attached=%d|edge=%d|blocked=%d|overlays=%d\n",
           cur_name(mt), g_c3dForceMouse >= 0 ? 1 : 0, code, frames, frame, noentry,
           mi >= 0 ? g_pack.mesh[mi].name : "-", ecur_is(mi) ? 1 : 0, ecur_ra_is(mi) ? 1 : 0,
           flip, nflip, c3d_spin_face(code, frame), body, glow,
           mi >= 0 ? g_pack.mesh[mi].animFrames : 0,
           (g_fx.enabled ? g_fx.cursor_scale : 1.0f) * ecur_rescale(mi), g_ecurRaAttached,
           g_c3dEdgeFace, g_c3dEdgeBlocked ? 1 : 0, g_c3dOverlayDraws);
    if (mi < 0 || frame < 0 || g_pack.mesh[mi].animFrames <= 0) return;
    const PackMesh& m = g_pack.mesh[mi];
    const int np = (int)m.parts.size();
    const int f = frame < m.animFrames ? frame : m.animFrames - 1;
    if (m.animMat.size() < (size_t)m.animFrames * np * 12) return;
    for (int pi = 0; pi < np; pi++)
        printf("CURSOR3DRAPART|p=%d|ntris=%d|scale=%.3f\n", pi, m.parts[pi].ntris,
               m.animMat[((size_t)f * np + pi) * 12]);
}
