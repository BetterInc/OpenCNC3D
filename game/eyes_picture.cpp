/* eyes_picture.cpp -- the player's own brightness, contrast and colour.
 *
 * One pass over the finished frame, menus included, just before it goes to the screen, so
 * the three sliders do the same in Classic, N64 and Enhanced. In the middle position
 * nothing runs at all and the frame is the one that was always shown. */
#include "eyes_internal.h"

static const char* PICTURE_FS =
    "#version 120\n"
    "varying vec2 uv;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec3 uLook;\n"     /* the brightness as an exponent, contrast, colour */
    "void main() {\n"
    /* An exponent and not a gain: black stays black and white stays white. */
    "    vec3 c = pow(texture2D(uTex, uv).rgb, vec3(uLook.x));\n"
    "    c = (c - 0.5) * uLook.y + 0.5;\n"
    "    c = mix(vec3(dot(c, vec3(0.2126, 0.7152, 0.0722))), c, uLook.z);\n"
    "    gl_FragColor = vec4(clamp(c, 0.0, 1.0), 1.0);\n"
    "}\n";

static GLuint g_picProg = 0, g_picTex = 0;
static int g_picTried = 0, g_picW = 0, g_picH = 0;

/* What is bound to draw, through the pass and back into the same place. */
static void picture_pass(int w, int h)
{
    glBindTexture(GL_TEXTURE_2D, g_picTex);
    if (w != g_picW || h != g_picH) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        g_picW = w; g_picH = h;
    }
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    fx_fullscreen_quad();
}

void picture_before_swap(SDL_Window* win)
{
    const float b = g_fx.pic_bright, c = g_fx.pic_contrast, s = g_fx.pic_colour;
    if (b == FX_PIC_MID && c == FX_PIC_MID && s == FX_PIC_MID) return;
    int w = 0, h = 0;
    SDL_GL_GetDrawableSize(win, &w, &h);
    if (w < 1 || h < 1) return;
    if (!g_picTried) {
        g_picTried = 1;
        if (fx_gl_load()) g_picProg = fx_program(PICTURE_FS, "picture");
        if (g_picProg) glGenTextures(1, &g_picTex);
    }
    if (!g_picProg) return;

    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glActiveTexture(GL_TEXTURE0);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_TEXTURE_2D);
    fx_glUseProgram(g_picProg);
    fx_set1i(g_picProg, "uTex", 0);
    const GLint look = fx_glGetUniformLocation(g_picProg, "uLook");
    fx_glUniform3f(look, exp2f((FX_PIC_MID - b) * 0.16f),
                   1.0f + (c - FX_PIC_MID) * 0.10f, s / FX_PIC_MID);

    /* AN HDR SCREEN knows the battlefield by comparing the frame with the snapshot taken
       before the sidebar (hdr_present.h), so the snapshot takes the same step. */
    if (g_fxHdrReady && g_fxHdrSnap.fbo) {
        fx_rt_bind(&g_fxHdrSnap);
        picture_pass(g_fxHdrSnap.w, g_fxHdrSnap.h);
    }
    fx_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    picture_pass(w, h);
    fx_glUseProgram(0);
    glPopAttrib();
}
