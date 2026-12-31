/* ====================================================================================
 *  edit_font.h -- the editor's text, drawn with a real face.
 *
 *  WHY. The panel used to borrow the game's FONT.SHP through sb_text: an 8x11
 *  fixed-cell bitmap, caps only, whole-number scales only. Every glyph the same width,
 *  nothing available between 1x and 2x, and "one step down" from body meant HALF. The
 *  result was reported three times as unreadable, because it was.
 *
 *  HOW. DejaVu Sans baked at a ladder of pixel sizes (tools/gen_editor_font.py ->
 *  edit_font_data.h) and drawn 1:1 -- never scaled. A call asks in the OLD units (the
 *  scale that meant "glyphs 11*s px tall"), the ladder snaps it to the nearest rung,
 *  and measuring and drawing snap identically, so the misalignment class the old font
 *  suffered -- measure at one scale, draw at another -- cannot exist here.
 *
 *  Alignment contract: ef_text(x, y, s, scale) places the CAPITAL'S CENTRE where the
 *  old font's capital centre sat (y + 5.2*scale), so the hundreds of existing
 *  "y + h*0.5 - 3*S" centrings in the panel keep working unchanged.
 *
 *  The GAME keeps FONT.SHP everywhere: the sidebar, the HUD, the menus. That font is
 *  the 1995 look and belongs there. This face is for the tool.
 * ==================================================================================== */

#ifndef EDIT_FONT_H
#define EDIT_FONT_H

#include "edit_font_data.h"

extern GLuint ef_tex_reg[EF_N_REG];
extern GLuint ef_tex_bold[EF_N_BOLD];

GLuint ef_upload(const EfSize* sz);

int ef_pick(const EfSize* const* ladder, int n, float scale);

float ef_measure(const EfSize* sz, const char* s);

float ef_draw(const EfSize* sz, GLuint tex, float x, float y, const char* s,
                     float scale, float r, float g, float b);

/* ---- the four calls the panel uses --------------------------------------------------
   Signatures mirror sb_text/sb_text_w/sb_text_fit exactly, so the swap in edit_mod.h is
   a rename and nothing else. */

static float ef_text(float x, float y, const char* s, float scale,
                     float r, float g, float b)
{
    const int i = ef_pick(ef_reg, EF_N_REG, scale);
    if (!ef_tex_reg[i]) ef_tex_reg[i] = ef_upload(ef_reg[i]);
    return ef_draw(ef_reg[i], ef_tex_reg[i], x, y, s, scale, r, g, b);
}

static float ef_textb(float x, float y, const char* s, float scale,
                      float r, float g, float b)
{
    const int i = ef_pick(ef_bold, EF_N_BOLD, scale);
    if (!ef_tex_bold[i]) ef_tex_bold[i] = ef_upload(ef_bold[i]);
    return ef_draw(ef_bold[i], ef_tex_bold[i], x, y, s, scale, r, g, b);
}

static float ef_text_w(const char* s, float scale)
{
    return ef_measure(ef_reg[ef_pick(ef_reg, EF_N_REG, scale)], s);
}

static float ef_textb_w(const char* s, float scale)
{
    return ef_measure(ef_bold[ef_pick(ef_bold, EF_N_BOLD, scale)], s);
}

void ef_text_fit(float x, float y, const char* s, float scale, float maxw,
                        float r, float g, float b);

#endif /* EDIT_FONT_H */
