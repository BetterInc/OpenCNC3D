/* ================================================================================== *
 *  verdict_mod.h -- the cartridge's own MISSION ACCOMPLISHED / MISSION FAILED banner.
 *
 *  THE CONSOLE DOES NOT PRINT TEXT AT THE END OF A MISSION. The BriefingCode routine at
 *  ROM 0x1CDBB8 (RAM 0x801D99E8) builds three widgets:
 *
 *    "I0" / "I1"   BLACK.IMG, stretched to 328x240 at x=0 and 320x240 at x=320. Both
 *                  name pointers (RAM 0x801EC2FC and 0x801EC304) are the SAME string
 *                  "BLACK.IMG". Together, with the -160 view origin, they cover the
 *                  WHOLE screen -- the battlefield AND the sidebar.
 *    "I2" / "I3"   a pre-rendered gold bevelled 200x53 banner, MACCOMP.IMG when the win
 *                  flag at RAM 0x80093864 is set and MFAILED.IMG when it is clear
 *                  (ROM 0x1CDD6C), placed at ((640 - 200*n) >> 1, 99.0f) -- the 99.0
 *                  being the `lui $a3,0x42c6` at ROM 0x1CDE14. That is x=60, y=99 on a
 *                  320x240 screen.
 *
 *  1995 DOS did something else entirely: Do_Win / Do_Lose (scenario.cpp:428) print two
 *  VCR.FNT strings over the live battlefield. We follow the CONSOLE, because that is
 *  what this project is; the DOS-shaped fallback below exists only so a MISSING PACK
 *  fails loudly instead of showing a black screen with nothing on it.
 *
 *  RENDER RULES (Voodoo2-safe): GL 1.1 immediate mode, one untextured black quad over
 *  the whole framebuffer, then one textured quad. GL_NEAREST and an INTEGER scale, so
 *  the banner is pixel-exact rather than resampled. GL_CLAMP, not GL_CLAMP_TO_EDGE --
 *  the charter is GL 1.1 (cnc_sidebar.h already breaks that rule; do not spread it).
 *  ALPHA TEST rather than blending: the art's alpha is a hard 0/255 cutout straight out
 *  of RGBA5551, so the two give identical pixels today, and the alpha test keeps giving
 *  the right answer if anyone ever re-encodes the art with soft edges.
 * ================================================================================== */

#ifndef OPENCNC3D_VERDICT_MOD_H
#define OPENCNC3D_VERDICT_MOD_H

extern GLuint g_vrdWin, g_vrdLose;
extern int    g_vrdW, g_vrdH;       /* padded texture size, e.g. 256x64 */
extern int    g_vrdUW, g_vrdUH;     /* used sub-rect, 200x53            */
extern bool   g_vrdHave;

bool verdict_load(const char* path);

bool verdict_draw(int fbw, int fbh, int win);

static void verdict_free(void)
{
    if (g_vrdWin)  glDeleteTextures(1, &g_vrdWin);
    if (g_vrdLose) glDeleteTextures(1, &g_vrdLose);
    g_vrdWin = g_vrdLose = 0;
    g_vrdHave = false;
}

#endif /* OPENCNC3D_VERDICT_MOD_H */
