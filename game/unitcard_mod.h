/* ====================================================================================
 *  unitcard_mod.h -- the UNIT CARD: what is selected, in the bottom-left corner.
 *
 *  A card in the corner of the Enhanced HUD showing the selected unit's cameo, name,
 *  health and damage; a row of smaller cameos for the rest of the selection, each of
 *  which can be clicked to make that unit the whole selection; and the ten control-group
 *  tabs, keyed 1..9 then 0 the way the keyboard is, each printing how many units the
 *  group holds and recalling the group when clicked.
 *
 *  ENHANCED ONLY, AND ONLY WITH THE 640x480 HUD, on the gate the DATABASE plate starts
 *  from (enhanced_hud_ready). Classic is the 1995 game and the 1995 game has no such card.
 *  Not the plate's own answer, codex_available, which is no in Red Alert: the card is not.
 *
 *  HOW IT DRAWS. The card is composed on the CPU by hud640_draw_card out of the HUD's
 *  own pack -- the radar bezel widened, slices of the blank tab plate, the well at half
 *  size, GRAD6FNT at the tab strip's scale -- and reaches the screen as one texture and
 *  one quad through the same h6_upload / h6_tex_quad the bar uses. So the Tier 1 answer
 *  is the bar's answer: a blit. Nothing here needs a shader.
 *
 *  WHAT IT READS. The selection is the engine's own CurrentObject list, mirrored into
 *  g_selected by sync_selection_from_brain after every selection change. Group
 *  membership is FootClass::Group, exported per object as group= on the OBJ| line; a
 *  brain that predates that export reads as no groups known and the tabs all show empty.
 *  Damage is the primary weapon's, out of the same 1995 table the DATABASE page prints
 *  (codex_table.h); -1 there means unarmed and the card says so.
 *
 *  WHAT IT SENDS. A tab click is Handle_Team's recall, through the same ui_group the
 *  number keys use. A click on a smaller cameo clears the selection and re-selects that
 *  one object through the engine's own CNC_Select_Object, then re-reads the list, so the
 *  card never keeps a selection of its own. A click on the main cameo centres the camera
 *  on that unit.
 *
 *  Included by cnc_eyes.cpp after codex_mod.h: it uses the sidebar's pack, the codex
 *  table, ui_group and the selection mirror, all of which are defined by then.
 * ==================================================================================== */

#ifndef UNITCARD_MOD_H
#define UNITCARD_MOD_H

#include "ra_hud_card.h"
extern unsigned char g_ucBuf[H6_CARD_W * H6_CARD_H * 4];
extern GLuint        g_ucTex;
/* The selection keys behind the wells, filled at draw time and read by the click, so a
   click always lands on what the picture showed. -1 is an empty or overflow slot. */
extern int  g_ucMainKey;
extern int  g_ucMiniKey[H6_CARD_MINIS];
extern int  g_ucMiniN;
extern int  g_ucGroupCount[H6_CARD_TABS];
extern bool g_ucShownNow;   /* what the last draw decided; the hit tests follow it */

/* Only in Enhanced, only on the 640x480 HUD, never over the editor or the codex page,
   and only when the pack carries the card's art. */
static bool uc_available(void)
{
    return !g_sb.GunPlayers && enhanced_hud_ready() && !g_editOn
        && (rah_enabled() || hud640_card_ok(g_h6Pack));
}

static bool uc_shown(void)
{
    return uc_available() && sb_enabled() && !g_cxOpen && !fxp_is_open() && g_selCount > 0;
}

/* Where the card is, in framebuffer pixels: pinned to the window's bottom-left corner
   at the bar's own zoom, so the card and the sidebar share one pixel size. */
typedef struct { float x0, y0, s; } UcLayout;

UcLayout uc_layout(int fbw, int fbh);

enum { UC_NONE = 0, UC_BODY, UC_MAIN, UC_MINI, UC_TAB };

int uc_hit(float col, float row, int fbw, int fbh, int* idx);

static bool uc_over(float col, float row, int fbw, int fbh)
{
    return uc_hit(col, row, fbw, fbh, NULL) != UC_NONE;
}

int uc_object_for_key(int key);

static int uc_damage_for(const char* code)
{
    for (size_t i = 0; i < sizeof(CODEX) / sizeof(CODEX[0]); i++)
        if (!strcasecmp(CODEX[i].code, code)) return CODEX[i].damage;
    return -1;
}

/* The health bar's own colour, reduced to the meter's three classes: green while the
   bar draws green, amber while it draws amber, red below that. Taking it from hb_colour
   rather than from a threshold typed here keeps the card and the bar on one rule. */
static int uc_health_class(int str, int maxstr)
{
    float r, g, b;
    hb_colour(hb_ratio256(str, maxstr), &r, &g, &b);
    if (r < g) return 0;
    return g > 0.25f ? 1 : 2;
}

static bool uc_groupable(const SimObject& o)
{
    return o.id >= 0 && o.rideKey < 0 && !o.limbo && is_players(o) &&
           (o.kind == K_UNIT || o.kind == K_INFANTRY || o.kind == K_AIRCRAFT || (g_sbRa && o.kind==K_VESSEL));
}

void uc_fill(H6_Card* c, int fbw, int fbh);

void uc_draw(int fbw, int fbh);

void uc_select_only(int key);

void uc_centre_on(int key, int fbw, int fbh);

void uc_control_centre(int what, int idx, int fbw, int fbh, float* cx, float* cy);

void uc_script_report(int fbw, int fbh);

void uc_script_click(const char* arg, int fbw, int fbh);

#endif /* UNITCARD_MOD_H */
