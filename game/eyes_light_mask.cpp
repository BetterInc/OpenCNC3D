/* eyes_light_mask.cpp -- light only where it can be seen, and the copy of the picture that overlays are told apart by.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

int g_fxQuadDepthTest = 0;
FxRT g_fxHdrGain, g_fxHdrSnap;
int g_fxHdrReady = 0;
int g_fxDither = 0;

#include "light_tiles.h"
#include "seen_mask.h"
#include "gtao_fast.h"

GLuint g_fxOvColour = 0;
static int g_fxOvColourW = 0, g_fxOvColourH = 0, g_fxOvColourHdr = -1;
int    g_fxOvColourOk = 0;
void fx_overlay_colour_keep(void)
{
    g_fxOvColourOk = 0;
    if (!g_fxActive || !g_fxScene.fbo || !g_fxCloakMask || !g_fxCloakMask(NULL, NULL, 0)) return;
    static const int off = [](){ const char* e = getenv("OPENCNC3D_OVERLAY_COLOUR");
                                 return e && !strcmp(e, "0") ? 1 : 0; }();
    GLint fbo = 0, bound = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
    if (off || (GLuint)fbo != g_fxScene.fbo) return;
    const int w = g_fxScene.w, h = g_fxScene.h, hdr = g_fxScene.hdr ? 1 : 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    if (!g_fxOvColour) glGenTextures(1, &g_fxOvColour);
    glBindTexture(GL_TEXTURE_2D, g_fxOvColour);
    if (g_fxOvColourW != w || g_fxOvColourH != h || g_fxOvColourHdr != hdr) {
        glTexImage2D(GL_TEXTURE_2D, 0, hdr ? GL_RGBA16F : GL_RGBA8, w, h, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        g_fxOvColourW = w; g_fxOvColourH = h; g_fxOvColourHdr = hdr;
    }
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    glBindTexture(GL_TEXTURE_2D, (GLuint)bound);
    g_fxOvColourOk = 1;
}
