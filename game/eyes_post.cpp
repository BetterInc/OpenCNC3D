/* eyes_post.cpp -- the light and colour passes.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

int      g_fxTaaSnapOk[FX_TAA_SNAPS];
int      g_fxTaaSync = 0;
int      g_fxTaaSettling = 0;
float    g_fxTaaProjSave[16];
int      g_fxTaaUnjit = 0;
int g_fxHidpi = 1;

/* Called by set_camera with the projection stack current and freshly loaded with the
   identity, before the camera's own frustum or ortho. A translate there moves the
   CLIP position by (dx, dy) times its w, which is a shift of (dx, dy) in normalised
   device units for the perspective and the orthographic camera alike. */
void fx_taa_jitter_projection(void)
{
    g_fxTaaJit[0] = g_fxTaaJit[1] = 0.0f;
    g_fxTaaCaptured = 0;
    for (int k = 0; k < FX_TAA_SNAPS; k++) g_fxTaaSnapOk[k] = 0;
    if (!fx_taa_live() || g_fxW < 1 || g_fxH < 1) {
        /* A frame drawn without the blend breaks the history's chain of custody. */
        g_fxTaaValid = 0;
        return;
    }
    const int i = (int)(g_fxTaaFrame % 8u) + 1;
    g_fxTaaJit[0] = 2.0f * (fx_taa_halton(i, 2) - 0.5f) / (float)g_fxW;
    g_fxTaaJit[1] = 2.0f * (fx_taa_halton(i, 3) - 0.5f) / (float)g_fxH;
    glTranslatef(g_fxTaaJit[0], g_fxTaaJit[1], 0.0f);
}

/* Called by fx_capture_camera with the jittered view-projection it just read back. The
   jitter is a translate applied after the projection, T(j) * P * V, so taking it off is
   one row operation: x -= jx * w and y -= jy * w, column by column. */
void fx_taa_capture(const float* vp)
{
    if (!fx_taa_live()) return;
    for (int i = 0; i < 16; i++) g_fxTaaVP[i] = vp[i];
    for (int c = 0; c < 4; c++) {
        g_fxTaaVP[c * 4 + 0] -= g_fxTaaJit[0] * vp[c * 4 + 3];
        g_fxTaaVP[c * 4 + 1] -= g_fxTaaJit[1] * vp[c * 4 + 3];
    }
    g_fxTaaCaptured = 1;
}

/* A COPY OF THE SCENE AS IT STANDS, taken by the world pass at three moments (see the
   FX_TAA_SNAP_ names). The difference between two of them is exactly what was drawn in
   between, which is how the blend learns where the overlays and the effects are without
   any of their draw code knowing about it. glCopyTexSubImage2D is OpenGL 1.1; it reads
   the bound scene target, so nothing is rebound and the world pass's state is untouched
   apart from the texture binding, which is put back. Nothing at all with the blend off. */
void fx_taa_snapshot(int k)
{
    g_fxTaaSnapOk[k] = 0;
    if (!fx_taa_live() || !g_fxTaaCaptured || !g_fxScene.fbo || !g_fxScene.tex) return;
    GLint fbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
    if ((GLuint)fbo != g_fxScene.fbo) return;
    const int w = g_fxScene.w, h = g_fxScene.h;
    GLint bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    if (!g_fxTaaSnap[k] || g_fxTaaSnapW[k] != w || g_fxTaaSnapH[k] != h) {
        if (!g_fxTaaSnap[k]) glGenTextures(1, &g_fxTaaSnap[k]);
        glBindTexture(GL_TEXTURE_2D, g_fxTaaSnap[k]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        g_fxTaaSnapW[k] = w; g_fxTaaSnapH[k] = h;
    } else {
        glBindTexture(GL_TEXTURE_2D, g_fxTaaSnap[k]);
    }
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    /* An automated run finishes the copy before the frame draws on over the scene it was
       taken from, for the reason given at the end of fx_taa_apply. */
    if (g_fxTaaSync) glFinish();
    glBindTexture(GL_TEXTURE_2D, (GLuint)bound);
    g_fxTaaSnapOk[k] = 1;
}

/* THE OVERLAYS ARE DRAWN WITHOUT THE JITTER. The pointer, the selection brackets, the
   health bars and the placement marks are the reactive part of the picture: where they
   stand, the blend takes the current frame (the mask above). A jittered overlay taken
   from the current frame alone would crawl by a fraction of a pixel every frame, so they
   are drawn with the camera's own projection, which is the jittered one with the
   jitter's translate taken back off the front. Still depth tested against the world,
   which keeps its jitter; the difference is under a pixel. */
void fx_taa_overlays_begin(void)
{
    fx_taa_snapshot(FX_TAA_SNAP_OVERLAY);
    g_fxTaaUnjit = 0;
    if (!g_fxTaaSnapOk[FX_TAA_SNAP_OVERLAY]) return;
    GLint mode = 0;
    glGetIntegerv(GL_MATRIX_MODE, &mode);
    glMatrixMode(GL_PROJECTION);
    glGetFloatv(GL_PROJECTION_MATRIX, g_fxTaaProjSave);
    glLoadIdentity();
    glTranslatef(-g_fxTaaJit[0], -g_fxTaaJit[1], 0.0f);
    glMultMatrixf(g_fxTaaProjSave);
    glMatrixMode((GLenum)mode);
    g_fxTaaUnjit = 1;
}

GLuint g_fxOvDepth = 0;
int    g_fxOvDepthW = 0, g_fxOvDepthH = 0;
int    g_fxOvDepthOk = 0;

void fx_overlay_depth_keep(void)
{
    g_fxOvDepthOk = 0;
    static const int off = [](){ const char* e = getenv("OPENCNC3D_OVERLAY_DEPTH");
                                 return e && !strcmp(e, "0") ? 1 : 0; }();
    if (off || !g_fxActive || !g_fxScene.fbo || !g_fxScene.depth) return;
    GLint fbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
    if ((GLuint)fbo != g_fxScene.fbo) return;
    const int w = g_fxScene.w, h = g_fxScene.h;
    GLint bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    if (!g_fxOvDepth || g_fxOvDepthW != w || g_fxOvDepthH != h) {
        if (!g_fxOvDepth) glGenTextures(1, &g_fxOvDepth);
        glBindTexture(GL_TEXTURE_2D, g_fxOvDepth);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0,
                     GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
        g_fxOvDepthW = w; g_fxOvDepthH = h;
    } else {
        glBindTexture(GL_TEXTURE_2D, g_fxOvDepth);
    }
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    glBindTexture(GL_TEXTURE_2D, (GLuint)bound);
    g_fxOvDepthOk = 1;
}

int    g_fxInGroundNormals = 0;
GLuint g_fxPOvStamp = 0;
int    g_fxOvStampTried = 0;
int    g_fxOvStamped = 0;

void fx_overlay_stamp(void)
{
    g_fxOvStamped = 0;
    if (!g_fxOvDepthOk || !g_fxScene.depth) return;
    if (!g_fxOvStampTried) {
        g_fxOvStampTried = 1;
        g_fxPOvStamp = fx_program(
            "#version 120\n"
            "varying vec2 uv;\n"
            "uniform sampler2D uScene;\n"
            "uniform sampler2D uWorld;\n"
            "void main(){\n"
            "    if(texture2D(uScene,uv).r>=texture2D(uWorld,uv).r)discard;\n"
            "    gl_FragColor=vec4(1.0,0.0,1.0,0.0);\n"
            "}\n", "overlay stamp");
    }
    if (!g_fxPOvStamp) return;
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    fx_glUseProgram(g_fxPOvStamp);
    fx_set1i(g_fxPOvStamp, "uScene", 0);
    fx_set1i(g_fxPOvStamp, "uWorld", 1);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, g_fxOvDepth);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_fxScene.depth);
    fx_fullscreen_quad();
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    fx_glUseProgram(0);
    glPopAttrib();
    g_fxOvStamped = 1;
}

/* The jittered projection back, before the chain reads anything from the GL stack. */
void fx_taa_overlays_end(void)
{
    if (!g_fxTaaUnjit) return;
    GLint mode = 0;
    glGetIntegerv(GL_MATRIX_MODE, &mode);
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(g_fxTaaProjSave);
    glMatrixMode((GLenum)mode);
    g_fxTaaUnjit = 0;
}

int g_fxTaaShotWarm = 1;

int fx_taa_warm_frames(void)
{
    if (!g_fxTaaShotWarm || !g_fx.enabled || g_fx.aa_mode < 0.5f || !g_fxUsable) return 0;
    const float fb = fx_clampf(g_fx.taa_feedback, 0.5f, 0.97f);
    int n = (int)ceilf(logf(0.02f) / logf(fb));
    if (n < 8) n = 8;
    if (n > 64) n = 64;
    return n;
}

/* A scripted still's settle frames begin: the history is emptied and the jitter index
   (which also turns the occlusion's noise) starts again from zero, so the picture depends
   only on the frames this shot draws and not on how many the run drew before it, and the
   housekeeping waits (g_fxTaaSettling). Returns how many frames to draw before the one
   that is kept; with the blend off that is zero and nothing here changes. */
int fx_taa_settle_begin(void)
{
    const int n = fx_taa_warm_frames();
    if (n <= 0) return 0;
    g_fxTaaFrame = 0;
    g_fxTaaValid = 0;
    g_fxTaaSettling = 1;
    return n;
}

const char* FX_FS_TAA =
    "#version 120\n"
    "varying vec2 uv;\n"
    "uniform sampler2D uCur;\n"      /* this frame, jittered, display referred        */
    "uniform sampler2D uHist;\n"     /* the blended picture up to last frame          */
    "uniform sampler2D uDepth;\n"    /* this frame's depth                            */
    "uniform mat4 uReproj;\n"        /* this frame's NDC to last frame's, no jitter   */
    "uniform vec2 uTexel;\n"
    "uniform float uFeedback;\n"
    "uniform float uHistOn;\n"
    "uniform sampler2D uMask;\n"     /* reactive mask: R overlay, G overlay strength, B effects */
    "uniform vec2 uMaskTexel;\n"
    "uniform float uMaskOn;\n"
    "uniform float uReactFx;\n"
    "vec3 taa_ycocg(vec3 c) {\n"
    "    return vec3(0.25 * c.r + 0.5 * c.g + 0.25 * c.b,\n"
    "                0.5 * c.r - 0.5 * c.b,\n"
    "               -0.25 * c.r + 0.5 * c.g - 0.25 * c.b);\n"
    "}\n"
    "vec3 taa_rgb(vec3 c) { return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }\n"
    /* Catmull-Rom over the history in five bilinear taps (the four corner taps of the
       full sixteen carry almost nothing and are dropped, the rest renormalised). At a
       texel centre the weights collapse to that one texel, so a still camera reads its
       history back exactly. */
    "vec4 taa_history(vec2 p) {\n"
    "    vec2 sp = p / uTexel;\n"
    "    vec2 t1 = floor(sp - 0.5) + 0.5;\n"
    "    vec2 f = sp - t1;\n"
    "    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));\n"
    "    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);\n"
    "    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));\n"
    "    vec2 w3 = f * f * (-0.5 + 0.5 * f);\n"
    "    vec2 w12 = w1 + w2;\n"
    "    vec2 t0 = (t1 - 1.0) * uTexel;\n"
    "    vec2 t3 = (t1 + 2.0) * uTexel;\n"
    "    vec2 t12 = (t1 + w2 / w12) * uTexel;\n"
    "    vec4 c = texture2D(uHist, vec2(t12.x, t0.y)) * (w12.x * w0.y)\n"
    "           + texture2D(uHist, vec2(t0.x, t12.y)) * (w0.x * w12.y)\n"
    "           + texture2D(uHist, t12) * (w12.x * w12.y)\n"
    "           + texture2D(uHist, vec2(t3.x, t12.y)) * (w3.x * w12.y)\n"
    "           + texture2D(uHist, vec2(t12.x, t3.y)) * (w12.x * w3.y);\n"
    "    float n = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;\n"
    "    return clamp(c / n, 0.0, 1.0);\n"
    "}\n"
    /* THE REACTIVE MASK, widened by a pixel: four bilinear taps on the texel corners
       around this pixel cover its 3x3, so a sub-pixel edge or the jitter cannot leave an
       outline pixel outside it. A corner tap averages four texels, so a one-pixel line
       reads half there; doubling the corners brings it back to full. */
    "vec3 taa_mask(vec2 p) {\n"
    "    vec3 a = texture2D(uMask, p + vec2(-0.5, -0.5) * uMaskTexel).rgb;\n"
    "    vec3 b = texture2D(uMask, p + vec2( 0.5, -0.5) * uMaskTexel).rgb;\n"
    "    vec3 c = texture2D(uMask, p + vec2(-0.5,  0.5) * uMaskTexel).rgb;\n"
    "    vec3 d = texture2D(uMask, p + vec2( 0.5,  0.5) * uMaskTexel).rgb;\n"
    "    vec3 m = min(2.0 * max(max(a, b), max(c, d)), vec3(1.0));\n"
    "    return max(m, texture2D(uMask, p).rgb);\n"
    "}\n"
    "void main() {\n"
    "    vec3 cur = texture2D(uCur, uv).rgb;\n"
    /* What this pixel holds that the camera's motion cannot carry, kept in the history's
       alpha for the next frame to compare with: an overlay's coverage, or how strongly an
       effect lit it. */
    "    vec3 mk = uMaskOn > 0.5 ? taa_mask(uv) : vec3(0.0);\n"
    "    float cov = max(step(0.004, mk.r), mk.b);\n"
    "    if (uHistOn < 0.5) { gl_FragColor = vec4(cur, cov); return; }\n"
    /* The neighbourhood's first two moments and its bounds, and the NEAREST depth in it:
       an edge pixel takes the motion of whatever is in front, so a hull's outline
       follows the hull rather than the ground behind it. */
    "    vec3 m1 = vec3(0.0), m2 = vec3(0.0), lo = vec3(1.0e3), hi = vec3(-1.0e3);\n"
    "    float dn = 1.0;\n"
    "    for (int j = -1; j <= 1; j++) {\n"
    "        for (int i = -1; i <= 1; i++) {\n"
    "            vec2 o = vec2(float(i), float(j)) * uTexel;\n"
    "            vec3 s = taa_ycocg(texture2D(uCur, uv + o).rgb);\n"
    "            m1 += s; m2 += s * s; lo = min(lo, s); hi = max(hi, s);\n"
    "            dn = min(dn, texture2D(uDepth, uv + o).r);\n"
    "        }\n"
    "    }\n"
    "    vec4 q = uReproj * vec4(uv * 2.0 - 1.0, dn * 2.0 - 1.0, 1.0);\n"
    "    vec2 huv = q.xy / q.w * 0.5 + 0.5;\n"
    "    if (q.w <= 0.0 || huv.x < 0.0 || huv.y < 0.0 || huv.x > 1.0 || huv.y > 1.0) {\n"
    "        gl_FragColor = vec4(cur, cov); return;\n"
    "    }\n"
    "    vec3 mu = m1 / 9.0;\n"
    "    vec3 sd = sqrt(max(m2 / 9.0 - mu * mu, 0.0));\n"
    "    vec3 bmin = max(lo, mu - 1.0 * sd), bmax = min(hi, mu + 1.0 * sd);\n"
    "    vec4 hh = taa_history(huv);\n"
    "    vec3 h = taa_ycocg(hh.rgb);\n"
    /* Clip toward the box's centre rather than clamp per channel: a clamp moves each
       channel on its own and can turn a grey history into a colour neither frame had.
       THE BOX IS NEVER NARROWER THAN ONE DISPLAY LEVEL EACH SIDE. On a grey surface (a
       cliff, a rock, a concrete roof) the neighbourhood's two chroma channels hardly vary,
       and with a floor of a ten-thousandth a history one level off in chroma lies dozens of
       box widths outside it: the clip then drags its brightness to the box's centre as
       well, and the weight cut below halves the history's share. Whether that happens
       hangs on differences under a level, so the settle frames turned a one-level change in
       the frame (another unit's bloom reaching the rock) into up to 28 levels in the
       picture, scattered over grey pixels far from anything that changed. With the floor
       the same change stays one level. A history that agrees with the frame to within the
       frame's own rounding is not a disagreement. */
    "    vec3 c = 0.5 * (bmax + bmin), e = 0.5 * (bmax - bmin) + 1.0 / 255.0;\n"
    "    vec3 v = h - c; vec3 a = abs(v / e);\n"
    "    float m = max(a.x, max(a.y, a.z));\n"
    "    if (m > 1.0) h = c + v / m;\n"
    /* WHILE THE VIEW MOVES the history is resampled every frame, and each resample
       softens it a little; a history that is remembered for fewer frames carries less of
       that softness. Up to a quarter less weight at two pixels a frame and faster. */
    "    float vpx = length((uv - huv) / uTexel);\n"
    "    float fb = uFeedback * (1.0 - 0.25 * clamp(vpx * 0.5, 0.0, 1.0));\n"
    /* AND WHERE THE HISTORY HAD TO BE CLIPPED it disagreed with this frame: something
       moved across the pixel. There is no per-object motion, so a tank driving under a
       still camera left its old picture in the history at the full weight, a trail behind
       it that grows with the game speed. The further outside the box the history was, the
       less of it is kept, down to half; a history inside the box keeps its full weight, so
       still edges stay as smooth as before. The box itself is a standard deviation wide
       (it was a quarter more), which catches the same trail sooner. */
    "    fb *= 1.0 - 0.5 * clamp((m - 1.0) * 2.0, 0.0, 1.0);\n"
    /* REACTIVE PIXELS take this frame instead of the history: where an overlay or an
       effect arrived or left since last frame (so a moving pointer is drawn whole where it
       is now and leaves nothing where it was), wherever an overlay covers the ground
       solidly (the pointer, the brackets, the bars), and, by the reactive dial, wherever
       fire, smoke or rain lights the pixel, which moves faster than any history can
       follow without motion vectors. */
    "    float react = max(clamp(abs(cov - hh.a), 0.0, 1.0), max(mk.g, mk.b * uReactFx));\n"
    "    fb *= 1.0 - clamp(react, 0.0, 1.0);\n"
    "    gl_FragColor = vec4(clamp(taa_rgb(mix(taa_ycocg(cur), h, fb)), 0.0, 1.0), cov);\n"
    "}\n";

/* THE REACTIVE MASK, at the scene's own resolution, from the copies the world pass made
   of itself (fx_taa_snapshot): R where the overlays changed the picture at all, G how
   solidly, B how strongly the effects and the rain did. Compared on the scene colours
   before any light, which is all a mask needs: whether something was drawn there. */
const char* FX_FS_TAA_MASK =
    "#version 120\n"
    "varying vec2 uv;\n"
    "uniform sampler2D uScene;\n"
    "uniform sampler2D uSnapOv;\n"
    "uniform sampler2D uSnapFx0;\n"
    "uniform sampler2D uSnapFx1;\n"
    "uniform float uOvOn;\n"
    "uniform float uFxOn;\n"
    "float taa_maxdiff(vec3 a, vec3 b) { vec3 d = abs(a - b); return max(d.r, max(d.g, d.b)); }\n"
    "void main() {\n"
    "    float ov = 0.0, ovs = 0.0, fx = 0.0;\n"
    "    if (uOvOn > 0.5) {\n"
    "        float d = taa_maxdiff(texture2D(uScene, uv).rgb, texture2D(uSnapOv, uv).rgb);\n"
    "        ov = d > (1.5 / 255.0) ? 1.0 : 0.0;\n"
    "        ovs = smoothstep(0.08, 0.25, d);\n"
    "    }\n"
    "    if (uFxOn > 0.5)\n"
    "        fx = smoothstep(0.03, 0.20, taa_maxdiff(texture2D(uSnapFx1, uv).rgb,\n"
    "                                                texture2D(uSnapFx0, uv).rgb));\n"
    "    gl_FragColor = vec4(ov, ovs, fx, 1.0);\n"
    "}\n";

/* The copy back into the view the HUD is drawn on, with a light unsharp mask. Here and
   not in the blend, so the sharpening is never fed back and compounded frame on frame. */
const char* FX_FS_TAA_SHARPEN =
    "#version 120\n"
    "varying vec2 uv;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec2 uTexel;\n"
    "uniform float uAmount;\n"
    "void main() {\n"
    "    vec3 c = texture2D(uTex, uv).rgb;\n"
    "    vec3 n = texture2D(uTex, uv + vec2(uTexel.x, 0.0)).rgb\n"
    "           + texture2D(uTex, uv - vec2(uTexel.x, 0.0)).rgb\n"
    "           + texture2D(uTex, uv + vec2(0.0, uTexel.y)).rgb\n"
    "           + texture2D(uTex, uv - vec2(0.0, uTexel.y)).rgb;\n"
    "    gl_FragColor = vec4(clamp(c + uAmount * (c - 0.25 * n), 0.0, 1.0), 1.0);\n"
    "}\n";

/* Compiled the first time the blend is asked for, so a run with it off never builds
   it. A failure is said once and switches the blend off for the process; the rest of
   the chain is untouched by it. */
int fx_taa_build(void)
{
    if (g_fxTaaBuilt) return g_fxTaaBuilt > 0;
    g_fxPTaa = fx_program(FX_FS_TAA, "taa");
    g_fxPTaaSharpen = fx_program(FX_FS_TAA_SHARPEN, "taa-sharpen");
    g_fxPTaaMask = fx_program(FX_FS_TAA_MASK, "taa-mask");
    g_fxTaaBuilt = (g_fxPTaa && g_fxPTaaSharpen && g_fxPTaaMask) ? 1 : -1;
    printf("FX|taa|built=%d\n", g_fxTaaBuilt > 0 ? 1 : 0);
    fflush(stdout);
    return g_fxTaaBuilt > 0;
}

void fx_taa_free(void)
{
    fx_rt_free(&g_fxTaaHist[0]);
    fx_rt_free(&g_fxTaaHist[1]);
    fx_rt_free(&g_fxTaaOut);
    fx_rt_free(&g_fxTaaMask);
    for (int k = 0; k < FX_TAA_SNAPS; k++) {
        if (g_fxTaaSnap[k]) glDeleteTextures(1, &g_fxTaaSnap[k]);
        g_fxTaaSnap[k] = 0;
        g_fxTaaSnapW[k] = g_fxTaaSnapH[k] = 0;
        g_fxTaaSnapOk[k] = 0;
    }
    g_fxTaaValid = 0;
    g_fxTaaW = g_fxTaaH = 0;
}

/* The pass itself: the reactive mask, the blend into the history target, then the
   sharpened copy into a second view target that is swapped in for g_fxNativeA (as the
   Unity explosion's composite does), so no pass ever writes a target an earlier pass of
   the same frame is still reading. Called by fx_world_end once the view is final and
   before the CRT and the HUD. */
void fx_taa_apply(void)
{
    if (!fx_taa_live() || !g_fxTaaCaptured) { g_fxTaaValid = 0; return; }
    if (!fx_taa_build()) { g_fxTaaValid = 0; return; }
    const int w = g_fxNativeA.w, h = g_fxNativeA.h;
    for (int k = 0; k < 2; k++) {
        if (!fx_rt_init(&g_fxTaaHist[k], w, h, FX_RT_COLOUR | g_fxTaaFmt, GL_LINEAR)) {
            g_fxTaaValid = 0;
            return;
        }
        /* A refused float format is remembered, or fx_rt_init would see a format it was
           not asked for on every frame and rebuild the history each time. */
        if (g_fxTaaFmt && !g_fxTaaHist[k].hdr) {
            g_fxTaaFmt = 0;
            printf("FX|taa|history is eight bit: the driver refused a float target\n");
            fflush(stdout);
        }
    }
    if (!fx_rt_init(&g_fxTaaOut, w, h, FX_RT_COLOUR | FX_RT_DEPTH | (g_fxNativeA.hdr ? FX_RT_FLOAT : 0),
                    GL_LINEAR)) {
        g_fxTaaValid = 0;
        return;
    }
    if (w != g_fxTaaW || h != g_fxTaaH) { g_fxTaaValid = 0; g_fxTaaW = w; g_fxTaaH = h; }

    /* This frame's NDC to last frame's, both without jitter. */
    float reproj[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
    int histOn = g_fxTaaValid;
    if (histOn) {
        float inv[16];
        if (fx_mat_invert(g_fxTaaVP, inv)) fx_mat_mul(g_fxTaaPrevVP, inv, reproj);
        else histOn = 0;
    }
    FxRT* dst = &g_fxTaaHist[g_fxTaaCur];
    const FxRT* prev = &g_fxTaaHist[g_fxTaaCur ^ 1];

    /* The reactive mask, when the world pass made its copies this frame. */
    const int ovOn = g_fxTaaSnapOk[FX_TAA_SNAP_OVERLAY];
    const int fxOn = g_fxTaaSnapOk[FX_TAA_SNAP_FX0] && g_fxTaaSnapOk[FX_TAA_SNAP_FX1];
    int maskOn = 0;
    if ((ovOn || fxOn) &&
        fx_rt_init(&g_fxTaaMask, g_fxScene.w, g_fxScene.h, FX_RT_COLOUR, GL_LINEAR)) {
        fx_glUseProgram(g_fxPTaaMask);
        fx_set1i(g_fxPTaaMask, "uScene", 0);
        fx_set1i(g_fxPTaaMask, "uSnapOv", 1);
        fx_set1i(g_fxPTaaMask, "uSnapFx0", 2);
        fx_set1i(g_fxPTaaMask, "uSnapFx1", 3);
        fx_set1f(g_fxPTaaMask, "uOvOn", ovOn ? 1.0f : 0.0f);
        fx_set1f(g_fxPTaaMask, "uFxOn", fxOn ? 1.0f : 0.0f);
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, fxOn ? g_fxTaaSnap[FX_TAA_SNAP_FX1] : 0);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, fxOn ? g_fxTaaSnap[FX_TAA_SNAP_FX0] : 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, ovOn ? g_fxTaaSnap[FX_TAA_SNAP_OVERLAY] : 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g_fxScene.tex);
        fx_rt_bind(&g_fxTaaMask);
        fx_fullscreen_quad();
        maskOn = 1;
    }

    fx_glUseProgram(g_fxPTaa);
    fx_set1i(g_fxPTaa, "uCur", 0);
    fx_set1i(g_fxPTaa, "uHist", 1);
    fx_set1i(g_fxPTaa, "uDepth", 2);
    fx_setmat(g_fxPTaa, "uReproj", reproj);
    fx_set2f(g_fxPTaa, "uTexel", 1.0f / (float)w, 1.0f / (float)h);
    fx_set1f(g_fxPTaa, "uFeedback", fx_clampf(g_fx.taa_feedback, 0.5f, 0.97f));
    fx_set1f(g_fxPTaa, "uHistOn", histOn ? 1.0f : 0.0f);
    fx_set1i(g_fxPTaa, "uMask", 3);
    fx_set2f(g_fxPTaa, "uMaskTexel", 1.0f / (float)g_fxScene.w, 1.0f / (float)g_fxScene.h);
    fx_set1f(g_fxPTaa, "uMaskOn", maskOn ? 1.0f : 0.0f);
    fx_set1f(g_fxPTaa, "uReactFx", fx_clampf(g_fx.taa_reactive, 0.0f, 1.0f));
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, maskOn ? g_fxTaaMask.tex : 0);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, g_fxScene.depth);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, prev->tex);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, g_fxNativeA.tex);
    fx_rt_bind(dst);
    fx_fullscreen_quad();

    fx_glUseProgram(g_fxPTaaSharpen);
    fx_set1i(g_fxPTaaSharpen, "uTex", 0);
    fx_set2f(g_fxPTaaSharpen, "uTexel", 1.0f / (float)w, 1.0f / (float)h);
    fx_set1f(g_fxPTaaSharpen, "uAmount", fx_clampf(g_fx.taa_sharpen, 0.0f, 1.0f));
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, dst->tex);
    fx_rt_bind(&g_fxTaaOut);
    fx_fullscreen_quad();
    fx_glUseProgram(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    {
        FxRT t = g_fxNativeA; g_fxNativeA = g_fxTaaOut; g_fxTaaOut = t;
    }

    /* AN AUTOMATED RUN FINISHES EACH BLEND ON THE CARD before the next frame starts.
       Measured with one script run eight times at once on one machine: with the jitter
       switched off, so that every frame fed the blend the same scene, the frames left to
       run ahead settled on five different pictures, off by one level in a few pixels,
       and with this finish all eight agreed. With the jitter on, the finish brings the
       share of runs that disagree from about one in three to about one in ten; a finish
       before this pass as well does not lower it further, so what remains comes from
       earlier in the frame. The likely cause is the driver letting one frame's blend
       overlap the next (the history this pass reads is the one the frame before wrote).
       A player's run keeps its frames pipelined: its picture is never compared bit for
       bit, and a level of difference in a pixel is not something an eye can see. */
    if (g_fxTaaSync) glFinish();
    for (int i = 0; i < 16; i++) g_fxTaaPrevVP[i] = g_fxTaaVP[i];
    g_fxTaaValid = 1;
    g_fxTaaCur ^= 1;
    g_fxTaaFrame++;
}

/* Generate the cloud mask and hand it to GL, once.

   THE MIP CHAIN IS UPLOADED LEVEL BY LEVEL rather than asked for, and that is a
   deliberate refusal to widen this file's contract. fx_gl.h resolves its entry points
   one at a time and treats a missing REQUIRED one as a reason to switch the entire
   chain off; glGenerateMipmap is not among the ones it resolves, and adding it would
   put shadows, occlusion, bloom, the grade and the CRT behind a pointer that only this
   one texture needs. Everything used below is OpenGL 1.1 and cannot be absent.

   A failure here is not fatal to anything else: g_fxCloudTex stays 0, the uniform
   binding sees that and forces uCloudOn off, and the rest of the chain runs. */
void fx_cloud_boot(void)
{
    if (g_fxCloudTex) return;

    int levels = 0, off[16];
    unsigned char* tex = fxc_bake(&levels, off);
    if (!tex) {
        fprintf(stderr, "FX|cloud|the mask could not be generated; cloud shadows stay off\n");
        return;
    }

    glGenTextures(1, &g_fxCloudTex);
    glBindTexture(GL_TEXTURE_2D, g_fxCloudTex);
    /* REPEAT is the whole point of the thing: the mask is periodic by construction
       (fx_cloud.h), so the wrap is not a join, it is the continuation. */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (int L = 0, s = FXC_SIZE; L < levels; L++, s >>= 1)
        glTexImage2D(GL_TEXTURE_2D, L, GL_LUMINANCE, s, s, 0,
                     GL_LUMINANCE, GL_UNSIGNED_BYTE, tex + off[L]);
    glBindTexture(GL_TEXTURE_2D, 0);
    free(tex);
    fprintf(stderr, "FX|cloud|mask generated, %dx%d, %d levels\n", FXC_SIZE, FXC_SIZE, levels);
}

/* The lighting program's source: its uniforms, the linear light helpers, the shared
   reconstruction, the helpers of the materials, the bounce, the glints and the ground
   materials, then its body. Concatenated
   here because GLSL 1.20 has no #include and a many-source glShaderSource call is harder
   to read than one buffer. The materials' #extension line goes straight after the
   #version line, where every compiler accepts one, and `defines` straight after that,
   the only other place GLSL allows them; "" is the pass fx_boot builds, and
   fx_light_variant builds the other combinations. The caller frees it. */
char* fx_light_source(const char* defines)
{
    GLint ssrBuffers=0;glGetIntegerv(0x8824,&ssrBuffers);
    const char* ssrDefines=ssrBuffers>=4 ? "#define CNC3D_SSR_MRT 1\n#define CNC3D_LIT_OUTPUT gl_FragData[0]\n" : "#define CNC3D_LIT_OUTPUT gl_FragColor\n";
    const char* rest = strchr(FX_FS_LIGHT, '\n');
    rest = rest ? rest + 1 : FX_FS_LIGHT;
    const size_t head = (size_t)(rest - FX_FS_LIGHT);
    const size_t n = strlen(FX_FS_LIGHT) + strlen(PBR_GLSL_EXT) + strlen(defines)
                   + strlen(FX_LINEAR_GLSL) + strlen(FX_COMMON)
                   + strlen(RAIN_GLSL_RIPPLE) + strlen(RAIN_GLSL_PUDDLE) + strlen(PBR_GLSL)
                   + strlen(BOUNCE_GLSL) + strlen(FX_GLSL_GLINT) + strlen(GM_GLSL)
                   + strlen(FX_FS_LIGHT_BODY) + strlen(ssrDefines) + 1;
    char* lit = (char*)malloc(n);
    if (!lit) return NULL;
    memcpy(lit, FX_FS_LIGHT, head); lit[head] = 0;
    strcat(lit, PBR_GLSL_EXT); strcat(lit, defines); strcat(lit, ssrDefines); strcat(lit, rest);
    strcat(lit, FX_LINEAR_GLSL);
    strcat(lit, FX_COMMON); strcat(lit, RAIN_GLSL_RIPPLE); strcat(lit, RAIN_GLSL_PUDDLE);
    strcat(lit, PBR_GLSL);
    strcat(lit, BOUNCE_GLSL);
    strcat(lit, FX_GLSL_GLINT);
    strcat(lit, GM_GLSL);
    strcat(lit, FX_FS_LIGHT_BODY);
    return lit;
}

/* Counts the samplers a linked light program really uses (the compiler drops any it
   never reads) and says where each one sits. At build time the unit is the table's; at
   the first draw of a build (atDraw) it is read back from the program, after the pass
   has set every uniform, so a bind site that drifts from the table shows here. A build
   over the units, a sampler missing from the table, or two samplers on one unit is
   logged as a fault: on GL a sampler2D and a samplerCube on one unit fail the draw. */
void fx_light_units_audit(GLuint prog, const char* label, int atDraw)
{
    if (!prog || !fx_glGetActiveUniform) return;
    GLint maxUnits = 0, nUni = 0;
    glGetIntegerv(0x8872 /* GL_MAX_TEXTURE_IMAGE_UNITS */, &maxUnits);
    fx_glGetProgramiv(prog, 0x8B86 /* GL_ACTIVE_UNIFORMS */, &nUni);
    int count = 0, fault = 0, owner[32];
    for (int i = 0; i < 32; i++) owner[i] = 0;
    char list[640]; list[0] = 0;
    for (GLint i = 0; i < nUni; i++) {
        char name[64]; GLsizei len = 0; GLint size = 0; GLenum type = 0;
        fx_glGetActiveUniform(prog, (GLuint)i, (GLsizei)sizeof name, &len, &size, &type, name);
        name[len < (GLsizei)sizeof name ? len : (GLsizei)sizeof name - 1] = 0;
        if (type != 0x8B5E && type != 0x8B60 && type != 0x8B62)   /* 2D, cube, 2D shadow */
            continue;
        count++;
        int unit = -1;
        for (size_t k = 0; k < sizeof FX_LIGHT_UNITS / sizeof FX_LIGHT_UNITS[0]; k++)
            if (!strcmp(FX_LIGHT_UNITS[k].name, name)) { unit = FX_LIGHT_UNITS[k].unit; break; }
        if (atDraw && fx_glGetUniformiv) {
            GLint u = -1;
            const GLint loc = fx_glGetUniformLocation(prog, name);
            if (loc >= 0) fx_glGetUniformiv(prog, loc, &u);
            if (u != unit) fault = 1;
            unit = u;
        }
        if (unit < 0 || unit >= 32 || unit >= maxUnits || owner[unit]) fault = 1;
        if (unit >= 0 && unit < 32) owner[unit] = 1;
        const size_t at = strlen(list);
        snprintf(list + at, sizeof list - at, "%s%s=%d", at ? "," : "", name, unit);
    }
    printf("FX|light|units|%s|%s|samplers=%d|of=%d|%s|%s\n", label, atDraw ? "drawn" : "built",
           count, (int)maxUnits, fault || count > maxUnits ? "FAULT" : "fits", list);
    fflush(stdout);
}

GLuint        g_fxLightVar[2][3];
unsigned char g_fxLightVarTried[2][3], g_fxLightVarAudited[2][3];

GLuint fx_light_variant(int gtao, int bounce)
{
    gtao = gtao ? 1 : 0;
    if (bounce < 0 || bounce > 2) bounce = 0;
    if (g_fxLightVar[gtao][bounce] || g_fxLightVarTried[gtao][bounce])
        return g_fxLightVar[gtao][bounce];
    g_fxLightVarTried[gtao][bounce] = 1;
    char defs[128];
    snprintf(defs, sizeof defs, "%s%s%s", gtao ? "#define FX_GTAO 1\n" : "",
             bounce ? "#define BOUNCE_LIGHT 1\n" : "", bounce == 2 ? "#define BOUNCE_LINEAR 1\n" : "");
    static const char* const names[2][3] = {
        { "light", "light+bounce", "light+bounce+linear" },
        { "light-gtao", "light-gtao+bounce", "light-gtao+bounce+linear" } };
    const Uint64 t0 = SDL_GetPerformanceCounter();
    if (char* src = fx_light_source(defs)) {
        g_fxLightVar[gtao][bounce] = fx_program(src, names[gtao][bounce]);
        free(src);
    }
    fprintf(stderr, "FX|light|build %s: %s (%.0f ms)\n", names[gtao][bounce],
            g_fxLightVar[gtao][bounce] ? "built" : "FAILED",
            (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency());
    fx_light_units_audit(g_fxLightVar[gtao][bounce], names[gtao][bounce], 0);
    return g_fxLightVar[gtao][bounce];
}

/* The first draw of each build audits its units as the pass set them. */
void fx_light_units_audit_draw(GLuint prog)
{
    for (int g = 0; g < 2; g++)
        for (int b = 0; b < 3; b++)
            if (g_fxLightVar[g][b] == prog && !g_fxLightVarAudited[g][b]) {
                g_fxLightVarAudited[g][b] = 1;
                static const char* const names[2][3] = {
                    { "light", "light+bounce", "light+bounce+linear" },
                    { "light-gtao", "light-gtao+bounce", "light-gtao+bounce+linear" } };
                fx_light_units_audit(prog, names[g][b], 1);
            }
}

int fx_boot(void)
{
    if (g_fxBooted) return g_fxUsable;
    g_fxBooted = 1;
    if (!fx_gl_load()) { g_fxUsable = 0; return 0; }

    /* ONCE PER PROCESS, not once per mission: fx_shutdown says why. */
    if (!g_fxBuilt) {
        g_fxPLight = fx_light_variant(0, 0);
        /* The same program with FX_GTAO defined (see the GTAO note in FX_FS_LIGHT).
           Optional, like the GTAO pass itself, and not built at all where the fragment
           stage has no unit FX_GTAO_UNIT to read the result from: the hemisphere
           occlusion then stays in use. */
        GLint fxUnits = 0;
        glGetIntegerv(0x8872 /* GL_MAX_TEXTURE_IMAGE_UNITS */, &fxUnits);
        if (fxUnits > FX_GTAO_UNIT) g_fxPLightGtao = fx_light_variant(1, 0);
        g_fxPBright  = fx_program(FX_FS_BRIGHT,  "bright");
        g_fxPBlur    = fx_program(FX_FS_BLUR,    "blur");
        g_fxPResolve = fx_program(FX_FS_RESOLVE, "resolve");
        g_fxPCrt     = fx_program(FX_FS_CRT,     "crt");
        g_fxPCopy    = fx_program(FX_FS_COPY,    "copy");
        const size_t fogN=strlen(FX_COMMON)+strlen(FX_FS_FOG_BODY)+32;
        char* fog=(char*)malloc(fogN);
        if(fog){strcpy(fog,"#version 120\n");strcat(fog,FX_COMMON);strcat(fog,FX_FS_FOG_BODY);
            g_fxPFog=fx_program(fog,"fog-world");free(fog);}
        /* GTAO: optional. Either program failing leaves the hemisphere occlusion in use
           and the rest of the chain untouched, so it is not part of g_fxUsable. */
        {
            const size_t gN = strlen(FX_COMMON) + strlen(FX_FS_GTAO_BODY) + 32;
            char* g = (char*)malloc(gN);
            if (g) {
                strcpy(g, "#version 120\n"); strcat(g, FX_COMMON); strcat(g, FX_FS_GTAO_BODY);
                g_fxPGtao = fx_program(g, "gtao");
                free(g);
            }
            g_fxPGtaoBlur = fx_program(FX_FS_GTAO_BLUR, "gtao-blur");
            printf("FX|gtao|pass=%d|blur=%d|light=%d|units=%d\n", g_fxPGtao ? 1 : 0,
                   g_fxPGtaoBlur ? 1 : 0, g_fxPLightGtao ? 1 : 0, (int)fxUnits);
        }

        g_fxBuilt = 1;
    }

    g_fxUsable = (g_fxPLight && g_fxPBright && g_fxPBlur &&
                  g_fxPResolve && g_fxPCrt && g_fxPCopy && g_fxPFog) ? 1 : 0;
    /* After the programs, and only if they built: an unusable chain has no reader for
       the mask, and generating a quarter of a megabyte of noise for nobody is a boot
       cost paid on exactly the machines least able to afford it. */
    if (g_fxUsable) fx_cloud_boot();
    if (!g_fxUsable)
        fprintf(stderr, "FX|unavailable|a program failed to build; the chain stays off\n");
    else
        fprintf(stderr, "FX|ready|shaders and framebuffer objects present\n");
    /* AND ON STDOUT, WHERE A GATE CAN READ IT. One shader that fails to compile takes
       the whole chain down, and a chain that is off still draws a complete picture --
       the Classic one. So the failure looks exactly like "the new feature changed
       nothing", which is the most expensive way a renderer can lie. This line lets a
       gate assert that the thing it is measuring was switched on at all. Found the hard
       way: one variable referenced from the wrong scope in the light program made four
       separate features appear to do nothing, in the same run, with no failure in
       sight. */
    printf("FX|chain|usable=%d|light=%d|bright=%d|blur=%d|resolve=%d|crt=%d|copy=%d\n",
           g_fxUsable, g_fxPLight ? 1 : 0, g_fxPBright ? 1 : 0, g_fxPBlur ? 1 : 0,
           g_fxPResolve ? 1 : 0, g_fxPCrt ? 1 : 0, g_fxPCopy ? 1 : 0);
    fflush(stdout);
    return g_fxUsable;
}

void fx_shutdown(void)
{
    if (!g_fxBooted) return;
    atmosphere_shutdown();
    fx_ssr_shutdown();
    fx_rt_free(&g_fxScene);   fx_rt_free(&g_fxLit);
    fx_rt_free(&g_fxFogMask); g_fxFogReady=0;
    seen_shutdown();
    gtao_fast_shutdown();
    if(g_fxFogGrid)glDeleteTextures(1,&g_fxFogGrid);
    g_fxFogGrid=0;g_fxFogGridW=g_fxFogGridH=0;g_fxFogGridGen=0;
    fx_rt_free(&g_fxBake);
    fx_rt_free(&g_fxGtaoA);   fx_rt_free(&g_fxGtaoB);
    fx_rt_free(&g_fxVehicleMask);
    fx_rt_free(&g_fxCloakMaskRT); fx_rt_free(&g_fxCloakOut);
    fx_rt_free(&g_fxSpec);
    fx_rt_free(&g_fxBloomA);  fx_rt_free(&g_fxBloomB);
    fx_rt_free(&g_fxExplosion);
    fx_rt_free(&g_fxNativeA); fx_rt_free(&g_fxNativeB);
    fx_rt_free(&g_fxShadow);
    fx_rt_free(&g_fxTerrainShadow);
    g_fxTerrainShadowSerial++;
    g_fxTerrainShadowLive = 0;
    fx_rt_free(&g_fxInfShadow);
    fx_taa_free();
    /* THE PROGRAMS OUTLIVE THE MISSION, these six and the atmosphere's two, as the
       authored models and the Unity explosion already do: the process has one GL
       context, and they are built from constant source. They used to be deleted here and
       compiled again by the next mission, and on macOS's Metal-backed OpenGL that cost
       memory for good: each rebuilt program's first draws compiled render pipeline state
       inside the driver (under glEnd in fx_fullscreen_quad) that glDeleteProgram never
       gave back. Measured with malloc stack logging: about 620 KiB of live heap a mission,
       every mission, all of it under these passes (some 475 KiB the chain's, 145 KiB the
       atmosphere's), which put the app round trip's sixteen-mission trend at +11347 KiB
       against its 6000 KiB limit. Carrying a program into the next mission changes
       nothing it draws: every uniform these programs read is set on every frame that
       draws with them, which is already what lets one mission's frames follow each
       other. */
    if (g_fxCloudTex) { glDeleteTextures(1, &g_fxCloudTex); g_fxCloudTex = 0; }
    g_fxBooted = 0; g_fxUsable = 0; g_fxActive = 0;
}

void fx_capture_camera(void)
{
    float mv[16], pr[16];
    glGetFloatv(GL_MODELVIEW_MATRIX, mv);
    glGetFloatv(GL_PROJECTION_MATRIX, pr);
    fx_mat_mul(pr, mv, g_fxVP);
    if (!fx_mat_invert(g_fxVP, g_fxInvVP))
        memset(g_fxInvVP, 0, sizeof g_fxInvVP);
    float imv[16];
    if (fx_mat_invert(mv, imv)) {
        g_fxCamPos[0] = imv[12]; g_fxCamPos[1] = imv[13]; g_fxCamPos[2] = imv[14];
    }
    fx_taa_capture(g_fxVP);   /* TAA: the same matrix without its jitter */
}

int g_fxLinLive = 0;

void fx_sun_dir(void)
{
    const float DEG = 3.14159265358979f / 180.0f;
    const float az = g_fx.sun_az * DEG, el = g_fx.sun_el * DEG;
    float d[3];
    d[0] =  sinf(az) * cosf(el);
    d[1] = -sinf(el);
    d[2] = -cosf(az) * cosf(el);
    float dl = sqrtf(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]);
    d[0] /= dl; d[1] /= dl; d[2] /= dl;
    g_fxSunDir[0] = d[0]; g_fxSunDir[1] = d[1]; g_fxSunDir[2] = d[2];
    if(fx_second_sun_on()) {
        const float a2=g_fx.second_sun_az*DEG;
        float x=sinf(a2)*cosf(el), y=-sinf(el), z=-cosf(a2)*cosf(el);
        const float len=sqrtf(x*x+y*y+z*z);
        g_fxSecondSunDir[0]=x/len;g_fxSecondSunDir[1]=y/len;g_fxSecondSunDir[2]=z/len;
    }
}

void fx_sun_matrix(float* out)
{
    fx_sun_dir();
    float d[3];
    d[0] = g_fxSunDir[0]; d[1] = g_fxSunDir[1]; d[2] = g_fxSunDir[2];

    /* The box is fitted to what the camera can see, so the texel density follows the
       zoom instead of being a constant that is too coarse close in and wasted far out. */
    const float cx = (g_fxViewX0 + g_fxViewX1) * 0.5f + g_fx.shadow_ox;
    const float cz = (g_fxViewZ0 + g_fxViewZ1) * 0.5f + g_fx.shadow_oz;
    float ext = (g_fxViewX1 - g_fxViewX0);
    const float extz = (g_fxViewZ1 - g_fxViewZ0);
    if (extz > ext) ext = extz;
    if (ext < 4.0f) ext = 4.0f;
    /* 0.71 = half of the rectangle, times root two, so a box rotated to any bearing
       still covers the corners of the view rather than clipping them. */
    /* Keep the entire original receiver box when the user offsets its centre.
       At close zoom, fixed offsets can exceed its radius and the map's validity
       boundary cuts a diagonal through visible terrain. Expand coverage instead
       of changing saved tuning or blending missing shadows into the picture. */
    const float receiverSpan = std::max(1.0f, g_fx.shadow_span);
    float R = ext * 0.71f * receiverSpan
        + sqrtf(g_fx.shadow_ox*g_fx.shadow_ox + g_fx.shadow_oz*g_fx.shadow_oz);
    R += std::max(0.0f, g_fx.shadow_pen);
    // Leave room for the complete PCF kernel and the receiver normal offset.
    const float filterTexels = std::max(g_fx.shadow_soft, 1.0f) + g_fx.shadow_noff + 2.0f;
    R /= 1.0f - std::min(0.25f, 0.002f + 2.0f*filterTexels/std::max(g_fx.shadow_res, 64.0f));

    const float eye[3] = { cx - d[0]*R*3.0f, -d[1]*R*3.0f, cz - d[2]*R*3.0f };

    /* Basis: forward is the light direction, up is world up unless the sun is nearly
       overhead, in which case anything perpendicular will do. */
    float up[3] = { 0.0f, 1.0f, 0.0f };
    if (fabsf(d[1]) > 0.995f) { up[0] = 0.0f; up[1] = 0.0f; up[2] = -1.0f; }
    float s[3] = { d[1]*up[2] - d[2]*up[1], d[2]*up[0] - d[0]*up[2], d[0]*up[1] - d[1]*up[0] };
    float sl = sqrtf(s[0]*s[0] + s[1]*s[1] + s[2]*s[2]);
    s[0] /= sl; s[1] /= sl; s[2] /= sl;
    float u[3] = { s[1]*d[2] - s[2]*d[1], s[2]*d[0] - s[0]*d[2], s[0]*d[1] - s[1]*d[0] };

    /* view = rows (s, u, -d) with the eye translated out */
    float V[16];
    V[0]=s[0]; V[4]=s[1]; V[8] =s[2];  V[12] = -(s[0]*eye[0] + s[1]*eye[1] + s[2]*eye[2]);
    V[1]=u[0]; V[5]=u[1]; V[9] =u[2];  V[13] = -(u[0]*eye[0] + u[1]*eye[1] + u[2]*eye[2]);
    V[2]=-d[0];V[6]=-d[1];V[10]=-d[2]; V[14] =  (d[0]*eye[0] + d[1]*eye[1] + d[2]*eye[2]);
    V[3]=0;    V[7]=0;    V[11]=0;     V[15] = 1.0f;

    /* Fitted to the box rather than left generous. The eye sits 3R back along the
       light and the scene lies within about 1.42R of the centre, so everything worth
       drawing falls between 1.5R and 4.5R; a decade of slack either side buys nothing
       and costs depth precision, which is the whole currency of a shadow map. */
    const float nearp = R * 0.5f, farp = R * 5.5f;
    g_fxSunSpan = farp - nearp;
    g_fxSunR = R;
    /* the same box, kept as numbers for the host's caster cull */
    g_fxSunEye[0] = eye[0]; g_fxSunEye[1] = eye[1]; g_fxSunEye[2] = eye[2];
    g_fxSunS[0] = s[0]; g_fxSunS[1] = s[1]; g_fxSunS[2] = s[2];
    g_fxSunU[0] = u[0]; g_fxSunU[1] = u[1]; g_fxSunU[2] = u[2];
    g_fxSunNear = nearp; g_fxSunFar = farp;
    float P[16];
    memset(P, 0, sizeof P);
    P[0]  =  1.0f / R;
    P[5]  =  1.0f / R;
    P[10] = -2.0f / (farp - nearp);
    P[14] = -(farp + nearp) / (farp - nearp);
    P[15] =  1.0f;

    fx_mat_mul(P, V, out);
}

FxRecvWin g_fxRecvSun, g_fxRecvInf;
const FxRecvWin* g_fxRecvArmed = 0;
float g_fxRecvFloor = 0.0f;
int   g_fxRecvFloorOk = 0;
unsigned long g_fxRecvObjTested = 0, g_fxRecvObjCulled = 0;
unsigned long g_fxRecvChunkTested = 0, g_fxRecvChunkCulled = 0;
unsigned long g_fxRecvPieceCulled = 0;

/* OPENCNC3D_SUN_RECV_VERIFY=1: read the scene's depth back in the light pass and count
   every pixel whose reach falls outside a window it was culled against, and every pixel
   below the floor (fx_recv_verify). Nothing it does changes a pixel; it costs a full
   depth readback a frame, so it is for gates only. */
bool fx_recv_verify_on(void)
{
    static int on = -1;
    if (on < 0) { const char* v = getenv("OPENCNC3D_SUN_RECV_VERIFY"); on = (v && *v && strcmp(v, "0")) ? 1 : 0; }
    return on == 1;
}

/* vp: the map's own matrix. kernel, noff: the light pass's tap radius and normal offset
   for this map, both in its texels (the light pass: uSSoft/uSPen, uSNormOff; uInfRad,
   uInfNOff). tap: the farthest tap's share of that radius. res: the map's resolution. */
void fx_recv_window(const float* vp, double kernel, double tap, double noff, double res,
                           FxRecvWin* w)
{
    w->on = 0; w->n = 0; w->nh = 0; w->area = 1.0;
    if (!fx_recv_on() || !g_fxRecvFloorOk || res < 1.0) return;
    /* the reach of one read: the kernel's farthest tap, the normal offset at most its
       full length in either axis, and half a texel for the nearest texel the sample
       lands in; NDC is twice texture space */
    w->need = (2.0 * tap * fabs(kernel) + 2.0 * fabs(noff) + 1.0) / res;
    w->m    = (2.0 * fabs(kernel) + 2.0 * fabs(noff) + 4.0) / res;
    const double F = (double)g_fxRecvFloor;
    double C[8][3];
    for (int i = 0; i < 8; i++) {
        const double c[4] = { (i & 1) ? 1.0 : -1.0, (i & 2) ? 1.0 : -1.0, (i & 4) ? 1.0 : -1.0, 1.0 };
        double h[4];
        for (int r = 0; r < 4; r++) {
            h[r] = 0.0;
            for (int k = 0; k < 4; k++) h[r] += (double)g_fxInvVP[k * 4 + r] * c[k];
        }
        if (!std::isfinite(h[3]) || fabs(h[3]) < 1e-12) return;
        for (int k = 0; k < 3; k++) {
            C[i][k] = h[k] / h[3];
            if (!std::isfinite(C[i][k])) return;
        }
    }
    /* THE FRUSTUM ABOVE THE FLOOR, exactly: the corners on or above it, and every one of
       the twelve edges' crossings of it. Corner i takes x from bit 0, y from bit 1 and
       depth from bit 2, so two corners share an edge exactly when they differ in one bit. */
    double px[20], py[20];
    int np = 0;
    for (int i = 0; i < 8; i++)
        if (C[i][1] >= F) {
            const double* p = C[i];
            px[np] = (double)vp[0] * p[0] + (double)vp[4] * p[1] + (double)vp[8] * p[2] + (double)vp[12];
            py[np] = (double)vp[1] * p[0] + (double)vp[5] * p[1] + (double)vp[9] * p[2] + (double)vp[13];
            np++;
        }
    for (int i = 0; i < 8; i++)
        for (int bit = 1; bit <= 4; bit <<= 1) {
            const int j = i ^ bit;
            if (j < i) continue;
            const double di = C[i][1] - F, dj = C[j][1] - F;
            if (!((di < 0.0 && dj > 0.0) || (di > 0.0 && dj < 0.0))) continue;
            const double t = di / (di - dj);
            double p[3];
            for (int k = 0; k < 3; k++) p[k] = C[i][k] + t * (C[j][k] - C[i][k]);
            px[np] = (double)vp[0] * p[0] + (double)vp[4] * p[1] + (double)vp[8] * p[2] + (double)vp[12];
            py[np] = (double)vp[1] * p[0] + (double)vp[5] * p[1] + (double)vp[9] * p[2] + (double)vp[13];
            np++;
        }
    /* the map is orthographic, so its w is one and NDC is clip space */
    if (fabs((double)vp[3]) + fabs((double)vp[7]) + fabs((double)vp[11]) > 1e-9
        || fabs((double)vp[15] - 1.0) > 1e-6) return;
    if (np < 3) return;
    for (int i = 0; i < np; i++) if (!std::isfinite(px[i]) || !std::isfinite(py[i])) return;
    /* the convex hull, monotone chain, counter-clockwise */
    int ord[20];
    for (int i = 0; i < np; i++) ord[i] = i;
    for (int i = 1; i < np; i++)
        for (int j = i; j > 0; j--) {
            const int a = ord[j - 1], b = ord[j];
            if (px[a] < px[b] || (px[a] == px[b] && py[a] <= py[b])) break;
            ord[j - 1] = b; ord[j] = a;
        }
    int H[42], nh = 0;
    for (int pass = 0; pass < 2; pass++) {
        const int base = nh;
        for (int s = 0; s < np; s++) {
            const int i = pass ? ord[np - 1 - s] : ord[s];
            while (nh >= base + 2) {
                const int o = H[nh - 2], a = H[nh - 1];
                const double cr = (px[a] - px[o]) * (py[i] - py[o]) - (py[a] - py[o]) * (px[i] - px[o]);
                if (cr > 0.0) break;
                nh--;
            }
            H[nh++] = i;
        }
        nh--;                       /* each half's last point is the other's first */
    }
    if (nh < 3 || nh > 20) return;
    double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
    for (int k = 0; k < nh; k++) {
        const int i = H[k];
        w->hx[k] = px[i]; w->hy[k] = py[i];
        if (px[i] < x0) x0 = px[i];
        if (px[i] > x1) x1 = px[i];
        if (py[i] < y0) y0 = py[i];
        if (py[i] > y1) y1 = py[i];
    }
    w->nh = nh;
    /* THE PAD IS A SQUARE, a Minkowski sum: each edge moves out by m times the sum of its
       normal's two components, and the square's own four edges join them. */
    const double m = w->m;
    int n = 0;
    for (int k = 0; k < nh; k++) {
        const double ax = w->hx[k], ay = w->hy[k];
        const double bx = w->hx[(k + 1) % nh], by = w->hy[(k + 1) % nh];
        double nx = by - ay, ny = -(bx - ax);          /* outward, for counter-clockwise */
        const double l = sqrt(nx * nx + ny * ny);
        if (!(l > 1e-12)) continue;
        nx /= l; ny /= l;
        w->a[n] = nx; w->b[n] = ny; w->c[n] = nx * ax + ny * ay + m * (fabs(nx) + fabs(ny));
        n++;
    }
    w->a[n] =  1.0; w->b[n] =  0.0; w->c[n] =  x1 + m; n++;
    w->a[n] = -1.0; w->b[n] =  0.0; w->c[n] = -(x0 - m); n++;
    w->a[n] =  0.0; w->b[n] =  1.0; w->c[n] =  y1 + m; n++;
    w->a[n] =  0.0; w->b[n] = -1.0; w->c[n] = -(y0 - m); n++;
    w->n = n;
    const double cx0 = x0 - m < -1.0 ? -1.0 : x0 - m, cx1 = x1 + m > 1.0 ? 1.0 : x1 + m;
    const double cy0 = y0 - m < -1.0 ? -1.0 : y0 - m, cy1 = y1 + m > 1.0 ? 1.0 : y1 + m;
    w->area = (cx1 > cx0 && cy1 > cy0) ? (cx1 - cx0) * (cy1 - cy0) * 0.25 : 0.0;
    /* a window that holds all four corners of the map holds all of it: nothing to gain */
    bool covers = true;
    for (int k = 0; k < 4 && covers; k++) {
        const double qx = (k & 1) ? 1.0 : -1.0, qy = (k & 2) ? 1.0 : -1.0;
        for (int p = 0; p < n; p++)
            if (w->a[p] * qx + w->b[p] * qy > w->c[p]) { covers = false; break; }
    }
    w->on = covers ? 0 : 1;
}

/* Is a box, given in the space of the CURRENT matrices (clip = projection x modelview,
   column-major, gls_clip), wholly outside the armed window? Each edge becomes a plane in
   clip space (a*x + b*y - c*w), so a world box and a box under a pushed model matrix are
   asked the same way. Only ever true while a window is armed. Non-finite answers never
   reject. */
bool fx_recv_box_outside(const float lo[3], const float hi[3], const float* clip)
{
    const FxRecvWin* w = g_fxRecvArmed;
    if (!w || !w->on) return false;
    for (int p = 0; p < w->n; p++) {
        double row[4];
        double scale = 0.0;
        for (int k = 0; k < 4; k++) {
            row[k] = w->a[p] * (double)clip[k * 4 + 0] + w->b[p] * (double)clip[k * 4 + 1]
                     - w->c[p] * (double)clip[k * 4 + 3];
            scale += fabs(row[k]);
        }
        /* the box's corner deepest inside this edge */
        double d = row[3];
        for (int k = 0; k < 3; k++) d += row[k] * (row[k] >= 0.0 ? (double)lo[k] : (double)hi[k]);
        if (std::isfinite(d) && d > 1e-4 + scale * 1e-6) return true;
    }
    return false;
}

/* THE PROOF, run on the frame it guards (OPENCNC3D_SUN_RECV_VERIFY=1). Every pixel the
   light pass will light is rebuilt from the scene's own depth, as the shader does, and
   asked two things: is it on or above the floor, and does its whole reach (fx_recv_window's
   `need`) lie inside every edge of each window that culled this frame. A count above
   nought on either is a pixel that could have read a texel the culling changed. */
void fx_recv_verify(void)
{
    if (!fx_recv_verify_on() || !g_fxScene.depth || g_fxScene.w <= 0 || g_fxScene.h <= 0) return;
    const int W = g_fxScene.w, Hh = g_fxScene.h;
    std::vector<float> depth((size_t)W * Hh);
    GLint active = GL_TEXTURE0, bound = 0, align = 4;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    glGetIntegerv(GL_PACK_ALIGNMENT, &align);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glBindTexture(GL_TEXTURE_2D, g_fxScene.depth);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, GL_FLOAT, depth.data());
    glBindTexture(GL_TEXTURE_2D, (GLuint)bound);
    glPixelStorei(GL_PACK_ALIGNMENT, align);
    glActiveTexture((GLenum)active);
    const FxRecvWin* wins[2] = { &g_fxRecvSun, g_fxInfLive ? &g_fxRecvInf : 0 };
    const float* vps[2] = { g_fxSunVP, g_fxInfSunVP };
    long pixels = 0, below = 0, out[2] = { 0, 0 };
    double minY = 1e300, slack[2] = { 1e300, 1e300 };
    for (int j = 0; j < Hh; j++)
        for (int i = 0; i < W; i++) {
            double d = depth[(size_t)j * W + i];
            if (d >= 0.99999) continue;
            if (d > 0.999989) d = 0.999989;
            const double c[4] = { (i + 0.5) / W * 2.0 - 1.0, (j + 0.5) / Hh * 2.0 - 1.0, d * 2.0 - 1.0, 1.0 };
            double h[4];
            for (int r = 0; r < 4; r++) {
                h[r] = 0.0;
                for (int k = 0; k < 4; k++) h[r] += (double)g_fxInvVP[k * 4 + r] * c[k];
            }
            const double P[3] = { h[0] / h[3], h[1] / h[3], h[2] / h[3] };
            pixels++;
            if (P[1] < minY) minY = P[1];
            if (P[1] < (double)g_fxRecvFloor) below++;
            for (int m = 0; m < 2; m++) {
                const FxRecvWin* w = wins[m];
                if (!w || !w->on) continue;
                const float* vp = vps[m];
                const double qx = vp[0] * P[0] + vp[4] * P[1] + vp[8] * P[2] + vp[12];
                const double qy = vp[1] * P[0] + vp[5] * P[1] + vp[9] * P[2] + vp[13];
                double worst = -1e300;
                for (int p = 0; p < w->n; p++) {
                    const double s = w->a[p] * qx + w->b[p] * qy
                                     + w->need * (fabs(w->a[p]) + fabs(w->b[p])) - w->c[p];
                    if (s > worst) worst = s;
                }
                if (worst > 0.0) out[m]++;
                if (-worst < slack[m]) slack[m] = -worst;
            }
        }
    printf("SUNRECV|verify|pixels=%ld|floor=%.4f|min_y=%.4f|below_floor=%ld"
           "|sun=%s|sun_violations=%ld|sun_min_slack_texels=%.2f"
           "|inf=%s|inf_violations=%ld|inf_min_slack_texels=%.2f\n",
           pixels, g_fxRecvFloor, minY, below,
           g_fxRecvSun.on ? "on" : "off", out[0], g_fxRecvSun.on ? slack[0] * g_fxShadow.w * 0.5 : 0.0,
           (wins[1] && g_fxRecvInf.on) ? "on" : "off", out[1],
           (wins[1] && g_fxRecvInf.on) ? slack[1] * g_fxInfShadow.w * 0.5 : 0.0);
}

void fx_recv_log(void)
{
    static int on = -1;
    if (on < 0) { const char* v = getenv("OPENCNC3D_SUN_RECV_LOG"); on = ((v && *v && strcmp(v, "0")) || fx_recv_verify_on()) ? 1 : 0; }
    if (on != 1) return;
    printf("SUNRECV|floor=%.4f|floor_ok=%d|sun=%s|sun_area=%.3f|inf=%s|inf_area=%.3f"
           "|objects=%lu/%lu|chunks=%lu/%lu|pieces_culled=%lu\n",
           g_fxRecvFloor, g_fxRecvFloorOk, g_fxRecvSun.on ? "on" : "off", g_fxRecvSun.area,
           g_fxRecvInf.on ? "on" : "off", g_fxRecvInf.area,
           g_fxRecvObjCulled, g_fxRecvObjTested, g_fxRecvChunkCulled, g_fxRecvChunkTested,
           g_fxRecvPieceCulled);
}

void fx_render_shadow_map(void)
{
    const int res = (int)(g_fx.shadow_res + 0.5f);
    if (!fx_rt_init(&g_fxShadow, res, res, 2, GL_NEAREST)) return;
    if (!g_fxCasters) return;

    /* Neutral retains the original combined map with no second target or fetch.
       At other strengths draw ground into its own target and objects into the
       original one. Both use the same sun matrix, bias and PCF taps. */
    if (g_fx.shadow_terrain && fx_terrain_shadow_strength() > 0.0f
        && fx_terrain_shadow_strength() != 1.0f) {
        /* fx_rt_init keeps a target already at this size and format, and makes it anew
           otherwise */
        if (!(g_fxTerrainShadow.fbo && g_fxTerrainShadow.w == res && g_fxTerrainShadow.h == res
              && g_fxTerrainShadow.hdr == 0))
            g_fxTerrainShadowSerial++;
        g_fxTerrainShadowLive = fx_rt_init(&g_fxTerrainShadow, res, res, FX_RT_DEPTH, GL_NEAREST);
    }
    fx_sun_matrix(g_fxSunVP);
    {
        /* the shared map's reach (the light pass): twelve taps on a disc whose radius is
           the larger of the texel softness and the penumbra in texels, the farthest tap
           at 0.9924 of it (pd[11]); the normal offset is shadow_noff texels */
        const double cpt = 2.0 * (double)g_fxSunR / (double)res;
        const double pen = cpt > 0.0 ? fabs((double)g_fx.shadow_pen) / cpt : 0.0;
        const double soft = fabs((double)g_fx.shadow_soft);
        fx_recv_window(g_fxSunVP, soft > pen ? soft : pen, 0.9924, g_fx.shadow_noff,
                       (double)g_fxShadow.w, &g_fxRecvSun);
    }

    /* The draw and read buffers were set to GL_NONE when this FBO was created and
       that state belongs to the OBJECT, so it does not have to be set again here --
       and must not be undone on the way out either, which is why nothing below
       touches them. Calling glDrawBuffer(GL_BACK) while a framebuffer object is bound
       is an error, not a tidy-up. */
    fx_glBindFramebuffer(GL_FRAMEBUFFER, g_fxShadow.fbo);
    glViewport(0, 0, res, res);
    glClear(GL_DEPTH_BUFFER_BIT);

    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);  glPushMatrix(); glLoadMatrixf(g_fxSunVP);
    /* The whole sun transform is loaded on the MODELVIEW stack with an identity
       projection. It is one matrix either way, and keeping it on one stack means the
       caster draw cannot accidentally be given half of it. */

    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    /* Slope-scaled offset in ADDITION to the shader's bias. The two answer different
       halves of the same problem: this one moves the stored depth, the shader's moves
       the comparison, and a ground plane lit at a grazing angle needs both. */
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.0f, 4.0f);

    g_fxCasterPass = FXCAST_SUN;
    g_fxCasters();

    glDisable(GL_POLYGON_OFFSET_FILL);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW);  glPopMatrix();
}

/* THE SOLDIERS' BOX: the same sun and the same basis as fx_sun_matrix, centred on the
   view with no offset and sized to cover it once. The shared box is the view's extent
   times the span dial and carries an offset, because a wood or a cliff off screen
   casts into the frame; a soldier off screen casts at most his own shadow's length,
   which is the margin added here (the tallest of them is 0.55 of a cell, and his
   shadow reaches that over the tangent of the sun's height). */
void fx_inf_sun_matrix(float* out)
{
    fx_sun_dir();
    const float d[3] = { g_fxSunDir[0], g_fxSunDir[1], g_fxSunDir[2] };
    const float cx = (g_fxViewX0 + g_fxViewX1) * 0.5f;
    const float cz = (g_fxViewZ0 + g_fxViewZ1) * 0.5f;
    float ext = (g_fxViewX1 - g_fxViewX0);
    const float extz = (g_fxViewZ1 - g_fxViewZ0);
    if (extz > ext) ext = extz;
    if (ext < 4.0f) ext = 4.0f;
    const float el = (g_fx.sun_el > 8.0f ? g_fx.sun_el : 8.0f) * 3.14159265f / 180.0f;
    const float reach = 0.6f / tanf(el);
    const float R = ext * 0.71f + reach;
    const float eye[3] = { cx - d[0]*R*3.0f, -d[1]*R*3.0f, cz - d[2]*R*3.0f };
    float up[3] = { 0.0f, 1.0f, 0.0f };
    if (fabsf(d[1]) > 0.995f) { up[0] = 0.0f; up[1] = 0.0f; up[2] = -1.0f; }
    float s[3] = { d[1]*up[2] - d[2]*up[1], d[2]*up[0] - d[0]*up[2], d[0]*up[1] - d[1]*up[0] };
    const float sl = sqrtf(s[0]*s[0] + s[1]*s[1] + s[2]*s[2]);
    s[0] /= sl; s[1] /= sl; s[2] /= sl;
    const float u[3] = { s[1]*d[2] - s[2]*d[1], s[2]*d[0] - s[0]*d[2], s[0]*d[1] - s[1]*d[0] };
    float V[16];
    V[0]=s[0]; V[4]=s[1]; V[8] =s[2];  V[12] = -(s[0]*eye[0] + s[1]*eye[1] + s[2]*eye[2]);
    V[1]=u[0]; V[5]=u[1]; V[9] =u[2];  V[13] = -(u[0]*eye[0] + u[1]*eye[1] + u[2]*eye[2]);
    V[2]=-d[0];V[6]=-d[1];V[10]=-d[2]; V[14] =  (d[0]*eye[0] + d[1]*eye[1] + d[2]*eye[2]);
    V[3]=0;    V[7]=0;    V[11]=0;     V[15] = 1.0f;
    const float nearp = R * 0.5f, farp = R * 5.5f;
    g_fxInfR = R;
    g_fxInfSpan = farp - nearp;
    float P[16];
    memset(P, 0, sizeof P);
    P[0]  =  1.0f / R;
    P[5]  =  1.0f / R;
    P[10] = -2.0f / (farp - nearp);
    P[14] = -(farp + nearp) / (farp - nearp);
    P[15] =  1.0f;
    fx_mat_mul(P, V, out);
}

/* Drawn BEFORE the shared map, so the shared caster pass can already see that the
   soldiers have a map of their own and leave them out of it: one soldier in both would
   put a smudge around the sharp shadow. Same state as the shared map, same host. */
void fx_render_inf_shadow_map(void)
{
    g_fxInfLive = 0;
    if (!g_fxInfWant || !g_fxInfCasters) return;
    const int res = (int)(g_fx.shadow_res + 0.5f);
    if (!fx_rt_init(&g_fxInfShadow, res, res, 2, GL_NEAREST)) return;

    fx_inf_sun_matrix(g_fxInfSunVP);
    /* the soldiers' reach: eight taps out to the full radius, max(shadow_soft, 1) texels */
    fx_recv_window(g_fxInfSunVP, fabs((double)g_fx.shadow_soft) > 1.0 ? fabs((double)g_fx.shadow_soft) : 1.0,
                   1.0, g_fx.shadow_noff, (double)g_fxInfShadow.w, &g_fxRecvInf);
    fx_glBindFramebuffer(GL_FRAMEBUFFER, g_fxInfShadow.fbo);
    glViewport(0, 0, res, res);
    glClear(GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);  glPushMatrix(); glLoadMatrixf(g_fxInfSunVP);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.0f, 4.0f);

    g_fxCasterPass = FXCAST_SUN;
    g_fxInfCasters();

    glDisable(GL_POLYGON_OFFSET_FILL);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW);  glPopMatrix();
    g_fxInfLive = 1;
}

const char* g_fxShadowDump = 0;

void fx_dump_shadow_map(void)
{
    if (!g_fxShadowDump || !g_fxShadow.depth) return;
    const int w = g_fxShadow.w, h = g_fxShadow.h;
    float* d = (float*)malloc((size_t)w * h * sizeof(float));
    if (!d) return;
    glBindTexture(GL_TEXTURE_2D, g_fxShadow.depth);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, GL_FLOAT, d);
    glBindTexture(GL_TEXTURE_2D, 0);
    float lo = 1.0f, hi = 0.0f;
    long written = 0;
    for (long i = 0; i < (long)w * h; i++) {
        if (d[i] < lo) lo = d[i];
        if (d[i] > hi) hi = d[i];
        if (d[i] < 0.9999f) written++;
    }
    FILE* f = fopen(g_fxShadowDump, "wb");
    if (f) {
        fprintf(f, "P5\n%d %d\n255\n", w, h);
        for (long i = 0; i < (long)w * h; i++) {
            const float t = (hi > lo) ? (d[i] - lo) / (hi - lo) : 0.0f;
            const unsigned char v = (unsigned char)(t * 255.0f + 0.5f);
            fwrite(&v, 1, 1, f);
        }
        fclose(f);
    }
    fprintf(stderr, "FX|shadowmap|%dx%d|written=%ld of %ld texels|depth %.6f..%.6f|%s\n",
            w, h, written, (long)w * h, lo, hi, g_fxShadowDump);
    free(d);
    g_fxShadowDump = 0;                 /* one dump per request, not one per frame */
}

/* Called from inside draw_frame, AFTER the camera is set and the view rectangle is
   known, so the sun's box is fitted to the ground the player can actually see this
   frame rather than to last frame's. Renders the map, then puts the world's own
   target and state back exactly as it found them. */
void fx_shadow_stage(void)
{
    g_fxInfLive = 0;
    g_fxTerrainShadowLive = 0;
    g_fxRecvSun.on = g_fxRecvInf.on = 0;
    g_fxRecvArmed = 0;
    if (!g_fxActive || !g_fx.shadow_on) return;
    g_fxRecvObjTested = g_fxRecvObjCulled = g_fxRecvChunkTested = g_fxRecvChunkCulled = 0;
    g_fxRecvPieceCulled = 0;
    fx_render_inf_shadow_map();
    fx_render_shadow_map();
    g_fxRecvArmed = 0;
    fx_recv_log();
    fx_dump_shadow_map();
    fx_rt_bind(&g_fxScene);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glShadeModel(GL_SMOOTH);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

/* Returns the size the world should be drawn at. When the chain is off that is the
   window, unchanged, and nothing has been bound. */
void fx_world_begin(int fbw, int fbh, int* outW, int* outH)
{
    *outW = fbw; *outH = fbh;
    g_fxActive = 0;
    g_fxOvDepthOk = 0;     /* this frame's overlays have not been drawn yet */
    g_fxW = fbw; g_fxH = fbh;

    if (!g_fx.enabled) return;
    if (!fx_boot())    return;

    float s = fx_clampf(g_fx.ss_scale, 1.0f, 4.0f);
    int rw = (int)(fbw * s + 0.5f), rh = (int)(fbh * s + 0.5f);
    /* A cap, because a 4x buffer on a 5K window is 100 megapixels and the honest
       failure there is "the slider does less than it says", not a stall. */
    /* HALVED WHILE THE CHAIN IS IN HIGH RANGE (linear light), because the full size
       targets after the scene double: the lit buffer, the mist and dust result and the
       explosion isolation become sixteen bit float, and so does the bloom ping-pong.
       The scene target itself stays eight bit. Counted per pixel at full size that is
       about 36 bytes against about 22, so the cap falls to about the same total, in a
       THIRTY TWO BIT process whose driver may keep a system-memory copy of each. The
       failure this avoids is an allocation that comes back incomplete and switches the
       whole chain off, which would hand the player the Classic picture -- a far larger
       change than losing a step of supersampling. The comment above still holds: the
       slider does less than it says, and says so, once per change, in the log. */
    const long MAXPX = (fx_hdr_want() ? 20L : 40L) * 1000L * 1000L;
    while ((long)rw * rh > MAXPX && s > 1.0f) {
        s -= 0.25f;
        rw = (int)(fbw * s + 0.5f); rh = (int)(fbh * s + 0.5f);
    }
    {
        static int saidW = -1, saidH = -1;
        const float asked = fx_clampf(g_fx.ss_scale, 1.0f, 4.0f);
        if (s < asked && (rw != saidW || rh != saidH)) {
            printf("FX|ss_cap|asked=%.2f|drawn=%.2f|%dx%d|the render scale was lowered to "
                   "stay under %ld megapixels%s\n", asked, s, rw, rh, MAXPX / 1000000L,
                   fx_hdr_want() ? ", halved because linear light makes the targets float" : "");
            fflush(stdout);
            saidW = rw; saidH = rh;
        }
    }

    /* THE SCENE TARGET IS EIGHT BIT WHETHER OR NOT THE LIGHT IS LINEAR: it holds the
       gamma encoded picture the world pass drew, and high range, when it is on, begins
       at the lit target the light pass writes (fx_hdr_want says why, and fx_world_end
       reports what the driver gave). */
    if (!fx_rt_init(&g_fxScene, rw, rh, FX_RT_COLOUR | FX_RT_DEPTH, GL_LINEAR)) return;

    fx_rt_bind(&g_fxScene);
    g_fxActive = 1;
    *outW = rw; *outH = rh;
}

void (*g_fxAfterResolve)(void) = NULL;

/* THE LEVEL THE LIGHT PASS MAY REACH BEFORE THE COLOUR GRADE CLIPS IT TO WHITE. The grade
   (FX_FS_RESOLVE) is exposure, the temperature and tint channel gains, gain and lift, then
   contrast about one half; this inverts that for an output of 1 on whichever channel gets
   there first. Saturation, bloom and the rolloff are left out: on pale ground they move
   the answer by little. 1 with the grade off, since the eight bit buffer stops there. */
float fx_grade_white_in(void)
{
    if (!g_fx.grade_on || g_fx.contrast < 0.05f) return 1.0f;
    const float top = 0.5f / g_fx.contrast + 0.5f - g_fx.lift;
    const float e = exp2f(g_fx.exposure) * g_fx.gain;
    const float ch[3] = { 1.0f + 0.30f * g_fx.temperature - 0.10f * g_fx.tint,
                          1.0f + 0.20f * g_fx.tint,
                          1.0f - 0.30f * g_fx.temperature - 0.10f * g_fx.tint };
    float w = 1.0f;
    for (int i = 0; i < 3; i++)
        if (e * ch[i] > 1e-4f && top / (e * ch[i]) < w) w = top / (e * ch[i]);
    return w < 0.2f ? 0.2f : w;
}

/* Seed coverage from the existing world shroud geometry. Transparent water does
   not write scene depth; its native-height coverage must survive the solid pass. */
int fx_fog_mask_begin(void) {
    g_fxFogReady=0;
    if(!g_fxActive || fx_mode_of(&g_fx)!=FX_MODE_ENHANCED ||
       (g_fx.fow_final<=0 && g_fx.fow_noise<=0) || !g_fxScene.depth)return 0;
    if(!fx_rt_init(&g_fxFogMask,g_fxScene.w,g_fxScene.h,FX_RT_COLOUR,GL_LINEAR)) {
        fx_rt_bind(&g_fxScene);return 0;
    }
    fx_rt_bind(&g_fxFogMask);
    fx_glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,g_fxScene.depth,0);
    if(fx_glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) {
        fx_glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,0,0);
        fx_rt_bind(&g_fxScene);return 0;
    }
    glGetFloatv(GL_COLOR_CLEAR_VALUE,g_fxFogClear);
    glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT);
    return 1;
}

/* Solid surfaces overwrite the seeded mask from read-only scene depth. Pixels
   without depth keep the native geometry coverage; no scene depth is changed. */
/* gen names the field's contents (the shroud field generation): a texture already
   holding gen at this size is not sent again. 0 sends it every time. */
void fx_fog_mask_render(const float* field,int w,int h,int soft,float maxa,float opaque,
                               unsigned gen) {
    g_fxFogReady=0;
    if(!field || !g_fxActive || fx_mode_of(&g_fx)!=FX_MODE_ENHANCED || !g_fxPFog ||
       (g_fx.fow_final<=0 && g_fx.fow_noise<=0) || !g_fxScene.depth)return;
    if(!fx_rt_init(&g_fxFogMask,g_fxScene.w,g_fxScene.h,FX_RT_COLOUR,GL_LINEAR)){fx_rt_bind(&g_fxScene);return;}
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glActiveTexture(GL_TEXTURE1);
    if(!g_fxFogGrid)glGenTextures(1,&g_fxFogGrid);
    glBindTexture(GL_TEXTURE_2D,g_fxFogGrid);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    if(w!=g_fxFogGridW || h!=g_fxFogGridH) {
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA16,w,h,0,GL_RGBA,GL_FLOAT,field);
        g_fxFogGridW=w;g_fxFogGridH=h;g_fxFogGridGen=gen;g_fxFogGridSent++;
    }else if(!gen || gen!=g_fxFogGridGen) {
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,GL_RGBA,GL_FLOAT,field);
        g_fxFogGridGen=gen;g_fxFogGridSent++;
    }else g_fxFogGridKept++;
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,g_fxScene.depth);
    fx_rt_bind(&g_fxFogMask);
    glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);glDisable(GL_SCISSOR_TEST);glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    fx_glUseProgram(g_fxPFog);
    fx_set1i(g_fxPFog,"uDepth",0);fx_set1i(g_fxPFog,"uField",1);
    fx_setmat(g_fxPFog,"uInvVP",g_fxInvVP);
    fx_set2f(g_fxPFog,"uGridSize",(float)w,(float)h);
    fx_set2f(g_fxPFog,"uClamp",maxa,opaque);
    fx_set1i(g_fxPFog,"uSoft",soft);fx_set1i(g_fxPFog,"uSmooth",g_fx.fow_smooth);
    fx_set1f(g_fxPFog,"uFalloff",g_fx.fow_falloff);
    fx_fullscreen_quad();fx_glUseProgram(0);
    fx_rt_bind(&g_fxScene);glPopAttrib();glActiveTexture(GL_TEXTURE0);
    g_fxFogReady=1;
}

/* A HOLE IN THE MASK, for the pointer. The mask is built above from the depth behind
   each pixel and the resolve multiplies the finished picture by it, so anything drawn
   into the scene afterwards takes the fog of whatever lies behind it. The 3D pointer is
   drawn after the mask: over fogged ground it went dark, and over the shroud it went
   black with the ground. Between these two calls every fragment that
   survives its own alpha and depth tests writes ZERO into the mask, whatever its colour
   or texture, so the caller redraws exactly the pixels that must stay clear. The scene's
   depth is attached, read-only, so a depth-tested draw is cut where it was cut in the
   scene; the viewport is the scene pass's own, so the redraw lands on the same pixels.
   Returns 0, drawing nothing, whenever the resolve is not going to read the mask. */
int fx_fog_mask_hole_begin(void) {
    if(!g_fxFogReady || !g_fxFogMask.fbo || !g_fxScene.depth)return 0;
    glPushAttrib(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_ENABLE_BIT|GL_CURRENT_BIT
                 |GL_VIEWPORT_BIT);
    GLint vp[4];glGetIntegerv(GL_VIEWPORT,vp);
    fx_rt_bind(&g_fxFogMask);
    glViewport(vp[0],vp[1],vp[2],vp[3]);
    fx_glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,g_fxScene.depth,0);
    if(fx_glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
        fx_glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,0,0);
    glDepthMask(GL_FALSE);
    glDisable(GL_ALPHA_TEST);   /* as the body's opaque pass meets it after the shadow */
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glEnable(GL_BLEND);glBlendFunc(GL_ZERO,GL_ZERO);
    return 1;
}

GLuint g_fxPCloakShimmer = 0;
int g_fxCloakShimmerTried = 0;

const FxRT* fx_cloak_shimmer_apply(const FxRT* src, int rw, int rh)
{
    g_fxCloakShimmered = 0;
    /* OPENCNC3D_CLOAK_SHIMMER=0 leaves the pass out, to see a cloaking vehicle without it */
    static const int off = [](){ const char* e = getenv("OPENCNC3D_CLOAK_SHIMMER");
                                 return e && !strcmp(e, "0") ? 1 : 0; }();
    if (off || !g_fxCloakMask || !src || !src->tex || !g_fxScene.depth
        || g_fxCloakMask(NULL, NULL, 0) <= 0) return src;
    if (!g_fxCloakShimmerTried) {
        g_fxCloakShimmerTried = 1;
        g_fxPCloakShimmer = fx_program(
            "#version 120\n"
            "varying vec2 uv;\n"
            "uniform sampler2D uTex;\n"
            "uniform sampler2D uMask;\n"
            "uniform vec2 uSize;\n"
            "uniform float uPix;\n"
            "uniform float uStep;\n"
            "float cloakStep(float i){\n"
            "    if(i<0.5)return 1.0; if(i<1.5)return 3.0; if(i<2.5)return 2.0;\n"
            "    if(i<3.5)return 5.0; if(i<4.5)return 2.0; if(i<5.5)return 3.0;\n"
            "    if(i<6.5)return 4.0; return 1.0;\n"
            "}\n"
            "uniform float uLin;\n"
            "uniform sampler2D uMaskDepth;\n"
            "uniform sampler2D uSceneDepth;\n"
            "uniform sampler2D uOvDepth;\n"
            "uniform int uOvOn;\n"
            "uniform sampler2D uScene;\n"
            "uniform sampler2D uOvColour;\n"
            "uniform int uOvColOn;\n"
            "bool overlay(vec2 t){\n"
            "    if(uOvColOn==0)return false;\n"
            "    vec3 d=abs(texture2D(uScene,t).rgb-texture2D(uOvColour,t).rgb);\n"
            "    return max(d.r,max(d.g,d.b))>0.004;\n"
            "}\n"
            "uniform float uTime;\n"
            "float cloakShade(float b){return uLin>0.5?pow(b,2.2):b;}\n"
            "vec4 cloakMask(vec2 t){\n"
            "    vec4 m=texture2D(uMask,t);\n"
            "    if(texture2D(uMaskDepth,t).r>texture2D(uSceneDepth,t).r+0.00002)return vec4(1.0);\n"
            "    return m;\n"
            "}\n"
            "void main(){\n"
            "    vec4 m=cloakMask(uv);\n"
            "    vec4 c=texture2D(uTex,uv);\n"
            "    float w=1.0-m.r;\n"
            "    if((w<=0.002&&m.b>=0.998)||overlay(uv)){gl_FragColor=c;return;}\n"
            "    bool left=m.g<0.5;\n"
            "    vec2 p=floor(gl_FragCoord.xy/uPix);\n"
            "    float i=mod(p.x+3.0*p.y+(left?-uStep:uStep),8.0);\n"
            "    float s=floor(cloakStep(i)*uPix+0.5);\n"
            "    float r=floor(uPix+0.5);\n"
            "    vec2 q=gl_FragCoord.xy+(left?vec2(-s,-r):vec2(s,0.0));\n"
            "    if(q.x<0.0||q.y<0.0||q.x>=uSize.x||q.y>=uSize.y)q=gl_FragCoord.xy;\n"
            /* never a colour from a health bar, a pip row or a wrench: where one of
               them drew (its depth is nearer than the world's), the pixel keeps its own */
            "    if(uOvOn==1&&texture2D(uSceneDepth,q/uSize).r<texture2D(uOvDepth,q/uSize).r)\n"
            "        q=gl_FragCoord.xy;\n"
            "    if(overlay(q/uSize))q=gl_FragCoord.xy;\n"
            "    vec4 d=texture2D(uTex,q/uSize);\n"
            "    float dq=cloakMask(q/uSize).b;\n"
            "    vec3 here=c.rgb*cloakShade(m.b),there=d.rgb*cloakShade(dq);\n"
            "    vec3 o=mix(here,there,w);\n"
            /* THE PLAYER'S OWN CLOAKED VEHICLE WEARS A FLICKERING PALE RIM, so it can always
               be found on the map. Only the player's own ghost darkens its ground, which is
               the mask's blue below one; an enemy's leaves blue at one and never gets a rim,
               so a cloaked enemy stays as hidden as before. A pixel of the ghost with a
               neighbour about two thirds of a 1995 pixel away that is outside every vehicle
               is its edge; the rim's light is tied to the brightness under it, so it reads
               on snow and on dark ground alike, and flickers with the engine's frames. */
            "    if(m.b<0.998){\n"
            "        float e=max(1.0,floor(uPix*0.7+0.5));bool rim=false;\n"
            "        for(int k=0;k<4;k++){vec2 dd=k==0?vec2(e,0.0):k==1?vec2(-e,0.0):k==2?vec2(0.0,e):vec2(0.0,-e);\n"
            "            vec4 n=cloakMask((gl_FragCoord.xy+dd)/uSize);if(n.r>=0.998&&n.b>=0.998)rim=true;}\n"
            "        if(rim){float fl=0.55+0.45*sin(uTime*1.3+gl_FragCoord.y*0.07);\n"
            "            o=mix(o,vec3(0.62,0.86,1.0)*max(0.5,dot(c.rgb,vec3(0.3,0.59,0.11))*2.2),0.55*fl);}\n"
            "    }\n"
            "    gl_FragColor=vec4(o,c.a);\n"
            "}\n", "cloak shimmer");
        if (!g_fxPCloakShimmer)
            fprintf(stderr, "cloak: the shimmer's program did not build; a cloaking vehicle "
                            "fades without it\n");
    }
    if (!g_fxPCloakShimmer
        || !fx_rt_init(&g_fxCloakMaskRT, rw, rh, FX_RT_COLOUR | FX_RT_DEPTH, GL_NEAREST))
        return src;

    float clearc[4];
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clearc);
    fx_rt_bind(&g_fxCloakMaskRT);
    glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);  glPushMatrix(); glLoadMatrixf(g_fxVP);
    glEnable(GL_DEPTH_TEST);
    /* (pulled a hair toward the viewer, as the targets above are, for the rounding between
       this matrix and the fixed pipeline's that drew the scene's depth) */
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -2.0f);
    float pix = 1.0f;
    int step = 0;
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    g_fxCloakMask(&pix, &step, 0);
    /* the colour pass a hair nearer again, passing only where it is nearer than what is
       stored, and storing itself: the nearest surface passes, and then nothing at that
       depth passes after it, a second coplanar piece included */
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glPolygonOffset(-1.0f, -4.0f);
    const int drawn = g_fxCloakMask(&pix, &step, 1);
    glDisable(GL_POLYGON_OFFSET_FILL);
    /* OPENCNC3D_CLOAK_MASK_DUMP=FILE writes the mask as drawn, as a binary PPM, every frame
       that draws one (the last one wins): what the shimmer reads, to be looked at */
    static const char* dump = getenv("OPENCNC3D_CLOAK_MASK_DUMP");
    if (dump && *dump && drawn > 0) {
        std::vector<unsigned char> px((size_t)rw * rh * 3);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, rw, rh, GL_RGB, GL_UNSIGNED_BYTE, px.data());
        if (FILE* f = fopen(dump, "wb")) {
            fprintf(f, "P6\n%d %d\n255\n", rw, rh);
            for (int y = rh - 1; y >= 0; y--) fwrite(&px[(size_t)y * rw * 3], 1, (size_t)rw * 3, f);
            fclose(f);
        }
    }
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LEQUAL);   /* as the targets above leave it */
    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW);  glPopMatrix();
    glClearColor(clearc[0], clearc[1], clearc[2], clearc[3]);
    if (drawn <= 0
        || !fx_rt_init(&g_fxCloakOut, rw, rh, FX_RT_COLOUR | (src->hdr ? FX_RT_FLOAT : 0),
                       GL_LINEAR)) {
        fx_glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return src;
    }

    fx_glUseProgram(g_fxPCloakShimmer);
    fx_set1i(g_fxPCloakShimmer, "uTex", 0);
    fx_set1i(g_fxPCloakShimmer, "uMask", 1);
    fx_set2f(g_fxPCloakShimmer, "uSize", (float)rw, (float)rh);
    fx_set1f(g_fxPCloakShimmer, "uPix", pix < 1.0f ? 1.0f : pix);
    fx_set1f(g_fxPCloakShimmer, "uStep", (float)(step & 7));
    fx_set1f(g_fxPCloakShimmer, "uLin", src->hdr && g_fxLinLive ? 1.0f : 0.0f);
    fx_set1i(g_fxPCloakShimmer, "uMaskDepth", 2);
    fx_set1i(g_fxPCloakShimmer, "uSceneDepth", 3);
    fx_set1i(g_fxPCloakShimmer, "uOvDepth", 4);
    fx_set1i(g_fxPCloakShimmer, "uOvOn", g_fxOvDepthOk ? 1 : 0);
    fx_set1f(g_fxPCloakShimmer, "uTime", (float)step);
    fx_set1i(g_fxPCloakShimmer, "uScene", 5);
    fx_set1i(g_fxPCloakShimmer, "uOvColour", 6);
    fx_set1i(g_fxPCloakShimmer, "uOvColOn", g_fxOvColourOk ? 1 : 0);
    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_2D, g_fxOvColourOk ? g_fxOvColour : 0);
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, g_fxOvColourOk ? g_fxScene.tex : 0);
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, g_fxOvDepthOk ? g_fxOvDepth : 0);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, g_fxScene.depth);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, g_fxCloakMaskRT.depth);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, g_fxCloakMaskRT.tex);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, src->tex);
    fx_rt_bind(&g_fxCloakOut);
    fx_fullscreen_quad();
    for (int u = 6; u >= 0; u--) {
        glActiveTexture(GL_TEXTURE0 + u);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    fx_glUseProgram(0);
    g_fxCloakShimmered = drawn;
    return &g_fxCloakOut;
}

void fx_world_end(void)
{
    g_fxStructOn = 0;
    g_fxVehicleOn = 0;
    if (!g_fxActive) return;

    const int rw = g_fxScene.w, rh = g_fxScene.h;

    fx_sun_dir();      /* the sun exists whether or not it casts this frame */

    /* ---- 0. the ground's normal ----
       The host draws the terrain once more, untextured, with the console's per-corner
       normal as the colour, depth-tested (writes off) against the scene it just
       finished through the scene's own depth texture attached here for the duration.
       The camera is the captured VP loaded as one matrix, the way the sun's is; a hair
       of polygon offset toward the viewer covers the last-bit difference between that
       and the fixed pipe's frustum+modelview, or half the ground would fail its own
       depth by a rounding. */
    int gnOn = 0;
    const bool snow=fx_snow_terrain();
    const bool desert=fx_desert_terrain();
    const float terrainBrightness=g_fx.terrain_brightness*(snow?g_fx.snow_brightness:desert?g_fx.sand_brightness:1.0f);
    const float terrainContrast=g_fx.terrain_contrast*(snow?g_fx.snow_contrast:desert?g_fx.sand_contrast:1.0f);
    const float terrainSaturation=snow?g_fx.snow_saturation:1.0f;
    float terrainBalance[3];fx_terrain_colour_balance(terrainBalance);
    const int terrainGrade = terrainBrightness!=1.0f || terrainContrast!=1.0f || terrainSaturation!=1.0f
        || terrainBalance[0]!=1.0f || terrainBalance[1]!=1.0f || terrainBalance[2]!=1.0f;
    const int terrainArtShade = !fx_unified_lighting() && fx_texset_get() == FX_TEX_ENH && fx_terrain_shadow_strength() != 1.0f;
    if ((g_fx.terrain_normals || terrainGrade || terrainArtShade || fx_unified_lighting()) && g_fxGroundNormals && g_fxScene.depth
        && fx_rt_init(&g_fxGNorm, rw, rh, 1, GL_LINEAR)) {
        float clearc[4];
        glGetFloatv(GL_COLOR_CLEAR_VALUE, clearc);
        fx_rt_bind(&g_fxGNorm);
        fx_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                                  g_fxScene.depth, 0);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
        glMatrixMode(GL_MODELVIEW);  glPushMatrix(); glLoadMatrixf(g_fxVP);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_FALSE);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(-1.0f, -2.0f);
        g_fxInGroundNormals = 1;
        g_fxGroundNormals();
        g_fxInGroundNormals = 0;
        glDisable(GL_POLYGON_OFFSET_FILL);
        glDepthMask(GL_TRUE);
        glMatrixMode(GL_PROJECTION); glPopMatrix();
        glMatrixMode(GL_MODELVIEW);  glPopMatrix();
        fx_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
        /* (the health bars and the other per-object overlays marked, fx_overlay_stamp) */
        fx_overlay_stamp();
        glClearColor(clearc[0], clearc[1], clearc[2], clearc[3]);
        gnOn = 1;
    }
    fprof_mark("post: ground normals");

    int vhCardsOn = 0;
    if (g_fxVehicleCards && fx_vehicle_active(&g_fx) && g_fxScene.depth
        && fx_rt_init(&g_fxVehicleMask, rw, rh, FX_RT_COLOUR, GL_NEAREST)) {
        float clearc[4];
        glGetFloatv(GL_COLOR_CLEAR_VALUE, clearc);
        fx_rt_bind(&g_fxVehicleMask);
        fx_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                                  g_fxScene.depth, 0);
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
        glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadMatrixf(g_fxVP);
        glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE);
        g_fxVehicleCards();
        glDepthMask(GL_TRUE);
        glMatrixMode(GL_PROJECTION); glPopMatrix();
        glMatrixMode(GL_MODELVIEW); glPopMatrix();
        fx_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
        glClearColor(clearc[0], clearc[1], clearc[2], clearc[3]);
        vhCardsOn = 1;
    }


    /* ---- THE BAKE TARGET: the console's own lighting, on its own ------------------
       The same arrangement as the normals above and for the same reasons: the scene's
       depth borrowed with LEQUAL and writes off, so only surfaces that actually won the
       frame contribute, and a hair of polygon offset to cover the rounding between this
       matrix and the fixed pipeline's. Cleared to zero, which is the class saying "no
       mesh here" for every pixel the pass does not reach.
       Eight bit on purpose: it holds a shade the console stored in eight bits. */
    int bakeOn = 0;
    if ((g_fx.relight_on || fx_unified_lighting()) && g_fxMeshBake && g_fxScene.depth
        && fx_rt_init(&g_fxBake, rw, rh, FX_RT_COLOUR, GL_LINEAR)) {
        float clearb[4];
        glGetFloatv(GL_COLOR_CLEAR_VALUE, clearb);
        fx_rt_bind(&g_fxBake);
        fx_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                                  g_fxScene.depth, 0);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
        glMatrixMode(GL_MODELVIEW);  glPushMatrix(); glLoadMatrixf(g_fxVP);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_FALSE);
        glDisable(GL_BLEND);
        glDisable(GL_ALPHA_TEST);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(-1.0f, -2.0f);
        g_fxMeshBake();
        glDisable(GL_POLYGON_OFFSET_FILL);
        glDepthMask(GL_TRUE);
        glMatrixMode(GL_PROJECTION); glPopMatrix();
        glMatrixMode(GL_MODELVIEW);  glPopMatrix();
        fx_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
        glClearColor(clearb[0], clearb[1], clearb[2], clearb[3]);
        bakeOn = 1;
    }

    /* ---- THE SPECULAR TARGET: the vehicles' specular maps, the same arrangement ---- */
    int specOn = 0;
    if (gnOn && g_fxSpecDraw && g_fxSpecWant && g_fxSpecWant() && g_fxScene.depth
        && fx_rt_init(&g_fxSpec, rw, rh, FX_RT_COLOUR, GL_NEAREST)) {
        float clears[4];
        glGetFloatv(GL_COLOR_CLEAR_VALUE, clears);
        fx_rt_bind(&g_fxSpec);
        fx_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                                  g_fxScene.depth, 0);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
        glMatrixMode(GL_MODELVIEW);  glPushMatrix(); glLoadMatrixf(g_fxVP);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_FALSE);
        glDisable(GL_BLEND);
        glDisable(GL_ALPHA_TEST);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(-1.0f, -2.0f);
        g_fxSpecDraw();
        glDisable(GL_POLYGON_OFFSET_FILL);
        glDepthMask(GL_TRUE);
        glMatrixMode(GL_PROJECTION); glPopMatrix();
        glMatrixMode(GL_MODELVIEW);  glPopMatrix();
        fx_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
        glClearColor(clears[0], clears[1], clears[2], clears[3]);
        specOn = 1;
    }
    fprof_mark("post: specular");

    seen_build(rw, rh, g_fxFogReady && g_fx.fow_final >= 1.0f && g_fxFogMask.w == rw && g_fxFogMask.h == rh, g_fxFogMask.tex);

    /* ---- GTAO: the occlusion pass and its blur (FX_FS_GTAO_BODY) -------------------
       Only with occlusion on, ao_mode 1 and both programs built; otherwise gtaoOn stays
       0 and the light pass runs its own hemisphere occlusion exactly as before. Reads the
       scene's depth and, where one was drawn, the normal and class target; writes A, blurs
       A into B along x and B back into A along y. Every state it touches is put back. */
    int gtaoOn = 0;
    if (g_fx.ssao_on && g_fx.ao_mode >= 0.5f && g_fxPGtao && g_fxPGtaoBlur && g_fxPLightGtao
        && g_fxScene.depth
        && fx_rt_init(&g_fxGtaoA, rw, rh, FX_RT_COLOUR, GL_NEAREST)
        && fx_rt_init(&g_fxGtaoB, rw, rh, FX_RT_COLOUR, GL_NEAREST)) {
        /* (gtao_fast.h: the same search in fewer steps, where the camera allows it) */
        const GLuint pGtao = gtao_fast_program(g_fxPGtao, rw, rh, g_fxInvVP, g_fxCamPos);
        fx_glUseProgram(pGtao);
        fx_set1i(pGtao, "uDepth", 0);
        fx_set1i(pGtao, "uGNorm", 1);
        fx_set1i(pGtao, "uGNormOn", gnOn ? 1 : 0);
        fx_setmat(pGtao, "uVP", g_fxVP);
        fx_setmat(pGtao, "uInvVP", g_fxInvVP);
        fx_set3f(pGtao, "uCamPos", g_fxCamPos[0], g_fxCamPos[1], g_fxCamPos[2]);
        fx_set2f(pGtao, "uSize", (float)rw, (float)rh);
        fx_set1f(pGtao, "uRadius", g_fx.gtao_radius);
        fx_set1f(pGtao, "uFalloff", g_fx.gtao_falloff);
        fx_set1f(pGtao, "uSkyOnly", g_fx.gtao_sky);
        /* Under temporal anti-aliasing the noise pattern turns with the blend's own frame
           count, so the history averages it out; a frame count, not a clock, so two runs
           of one script are still one picture. Without the blend it stands still. */
        fx_set1f(pGtao, "uFrame", (float)((fx_taa_live() ? (int)(g_fxTaaFrame % 64u) : g_fxGtaoFrame) % 64));
        fx_set1f(pGtao, "uRange", FX_GTAO_RANGE);
        fx_set1i(pGtao, "uSlices", (int)(g_fx.gtao_slices + 0.5f));
        fx_set1i(pGtao, "uSteps", (int)(g_fx.gtao_steps + 0.5f));
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, gnOn ? g_fxGNorm.tex : 0);
        glActiveTexture(GL_TEXTURE0);
        /* the world's depth without the health bars and the other per-object overlays
           (fx_overlay_depth_keep), so none of them darkens the ground round it */
        glBindTexture(GL_TEXTURE_2D, g_fxOvDepthOk ? g_fxOvDepth : g_fxScene.depth);
        fx_rt_bind(&g_fxGtaoA);
        seen_begin(&g_fxGtaoA, 1.0f);
        fx_fullscreen_quad();
        seen_end();
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);

        fx_glUseProgram(g_fxPGtaoBlur);
        fx_set1i(g_fxPGtaoBlur, "uTex", 0);
        fx_set2f(g_fxPGtaoBlur, "uSize", (float)rw, (float)rh);
        fx_set1f(g_fxPGtaoBlur, "uSigma", g_fx.gtao_blur);
        fx_set1f(g_fxPGtaoBlur, "uRange", FX_GTAO_RANGE);
        fx_set1i(g_fxPGtaoBlur, "uVhMask", 1);
        fx_set1i(g_fxPGtaoBlur, "uVhPack", 0);
        glBindTexture(GL_TEXTURE_2D, g_fxGtaoA.tex);
        fx_set2f(g_fxPGtaoBlur, "uDir", 1.0f, 0.0f);
        fx_rt_bind(&g_fxGtaoB);
        seen_begin(&g_fxGtaoB, 1.0f);
        fx_fullscreen_quad();
        seen_end();
        /* The second axis also copies the vehicle cards' mask into the result's alpha. */
        fx_set1i(g_fxPGtaoBlur, "uVhPack", vhCardsOn ? 1 : 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, vhCardsOn ? g_fxVehicleMask.tex : 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g_fxGtaoB.tex);
        fx_set2f(g_fxPGtaoBlur, "uDir", 0.0f, 1.0f);
        fx_rt_bind(&g_fxGtaoA);
        seen_begin(&g_fxGtaoA, 1.0f);
        fx_fullscreen_quad();
        seen_end();
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, 0);
        fx_glUseProgram(0);
        gtaoOn = 1;
    }
    fprof_mark("post: gtao");

    /* ---- 1. shadow, occlusion and light ---- */
    if (g_fx.shadow_on && g_fxShadow.depth) fx_recv_verify();
    const FxRT* litSrc = &g_fxScene;
    /* GTAO: on a frame where its pass ran, this pass draws with the FX_GTAO build of the
       light program. Swapped in for the pass and put back after it, so every uniform
       below reaches whichever build is drawing. */
    const GLuint fxLightBase = g_fxPLight;
    if (gtaoOn) g_fxPLight = g_fxPLightGtao;
    g_fxLinLive = 0;
    if (fx_rt_init(&g_fxLit, rw, rh, FX_RT_COLOUR | fx_hdr_want(), GL_LINEAR)) {
        /* WHAT THE DRIVER ACTUALLY GAVE, SAID OUT LOUD, ONCE PER CHANGE. A float colour
           attachment is a request, and a driver that refuses it would leave linear light
           in eight bits; the chain then stays in gamma for the frame instead (g_fxLinLive)
           and says so here, rather than drawing a picture that looks like a shader bug.
           Printed on the transition rather than per frame, so a log carries it without
           drowning in it. */
        if (g_fxLit.hdr != g_fxHdrLive || !g_fxHdrSaid) {
            printf("FX|hdr|asked=%d|live=%d|%s\n",
                   fx_hdr_want() ? 1 : 0, g_fxLit.hdr,
                   g_fxLit.hdr  ? "float colour attachment granted: the light is linear"
                   : !fx_hdr_want() ? "high range switched off: the scene buffer is the eight "
                                      "bit one it has always been"
                   : "driver refused a float colour attachment: the light stays gamma "
                     "encoded and eight bit");
            fflush(stdout);
            g_fxHdrSaid = 1;
        }
        g_fxHdrLive = g_fxLit.hdr;
        g_fxLinLive = (g_fx.linear_on && g_fxLit.hdr) ? 1 : 0;
        bounce_light_select(gtaoOn);   /* GROUND BOUNCE: the build with it compiled in */
        fx_glUseProgram(g_fxPLight);
        fx_set1i(g_fxPLight, "uLinOn", g_fxLinLive);
        fx_set1f(g_fxPLight, "uLinK", g_fx.linear_light_k);
        fx_set1f(g_fxPLight, "uLampCore", g_fx.lamp_core);
        fx_set1i(g_fxPLight, "uColor", 0);
        fx_set1i(g_fxPLight, "uDepth", 1);
        fx_set1i(g_fxPLight, "uShadow", 2);
        fx_set1i(g_fxPLight, "uTerrainShadow", 8);
        fx_set1i(g_fxPLight, "uTerrainShadowOn", g_fxTerrainShadowLive);
        fx_set1f(g_fxPLight, "uTerrainStrength", fx_terrain_shadow_strength());
        fx_set1i(g_fxPLight, "uTerrainArtShadeOn", 0);
        const int terrainMaskOn = gnOn && (terrainGrade || terrainArtShade || fx_unified_lighting()) && terrain_visibility_bind(g_fxPLight);
        const int terrainGradeOn = terrainMaskOn && terrainGrade;
        fx_set1i(g_fxPLight, "uTerrainGradeOn", terrainGradeOn);
        fx_set2f(g_fxPLight, "uTerrainGrade", terrainBrightness, terrainContrast);
        fx_set1f(g_fxPLight,"uTerrainSaturation",terrainSaturation);
        fx_set3f(g_fxPLight,"uTerrainBalance",terrainBalance[0],terrainBalance[1],terrainBalance[2]);
        fx_setmat(g_fxPLight, "uVP", g_fxVP);
        fx_setmat(g_fxPLight, "uInvVP", g_fxInvVP);
        fx_set2f(g_fxPLight, "uDepthSize", (float)g_fxScene.w, (float)g_fxScene.h);
        fx_setmat(g_fxPLight, "uSunVP", g_fxSunVP);
        fx_set3f(g_fxPLight, "uCamPos", g_fxCamPos[0], g_fxCamPos[1], g_fxCamPos[2]);
        fx_set3f(g_fxPLight, "uSunDir", g_fxSunDir[0], g_fxSunDir[1], g_fxSunDir[2]);
        fx_set3f(g_fxPLight,"uSecondSunDir",g_fxSecondSunDir[0],g_fxSecondSunDir[1],g_fxSecondSunDir[2]);
        fx_set1f(g_fxPLight,"uSecondSunOn",fx_second_sun_on()?1.0f:0.0f);
        fx_set1f(g_fxPLight,"uSecondSunEnergy",fx_second_sun_energy());
        fx_set2f(g_fxPLight,"uSecondSunPower",fx_second_sun_power(&g_fx,0),fx_second_sun_power(&g_fx,1));
        const int shOn = (g_fx.shadow_on && g_fxShadow.depth) ? 1 : 0;
        fx_set1i(g_fxPLight, "uShadowOn", shOn);
        fx_set1i(g_fxPLight, "uUnified", fx_unified_lighting()?1:0);
        fx_set1f(g_fxPLight, "uSunEnergy", fx_sun_energy());
        fx_set1f(g_fxPLight, "uSkyEnergy", fx_sky_energy());
        fx_set1f(g_fxPLight, "uTerrainAmbient", g_fx.terrain_ambient);
        fx_set1f(g_fxPLight, "uSStrength", g_fx.shadow_strength);
        fx_set1f(g_fxPLight, "uSSoft", g_fx.shadow_soft);
        /* Cells on the panel, normalised depth in the shader. */
        fx_set1f(g_fxPLight, "uSBias",
                 g_fx.shadow_bias / (g_fxSunSpan > 0.001f ? g_fxSunSpan : 1.0f));
        fx_set1f(g_fxPLight, "uSTexel", g_fxShadow.w ? 1.0f / (float)g_fxShadow.w : 0.0f);
        fx_set3f(g_fxPLight, "uSTint", g_fx.shadow_r, g_fx.shadow_g, g_fx.shadow_b);
        /* The smooth ground, the normal offset (texels on the panel, world cells in the
           shader: one shadow texel is 2R/res cells) and the penumbra (cells on the
           panel, texels in the shader, the same ratio the other way). */
        {
            const float res = g_fxShadow.w > 0 ? (float)g_fxShadow.w : 1.0f;
            const float cellsPerTexel = 2.0f * g_fxSunR / res;
            fx_set1i(g_fxPLight, "uGNorm", 4);
            fx_set1i(g_fxPLight, "uBake", 5);
            fx_set1i(g_fxPLight, "uBakeOn", bakeOn);
            fx_set1i(g_fxPLight, "uSpecMap", 14);
            fx_set1i(g_fxPLight, "uSpecOn", specOn);
            fx_set1f(g_fxPLight, "uSpecSun", g_fx.vspec_sun);
            fx_set1f(g_fxPLight, "uSpecSky", g_fx.vspec_sky);
            fx_set1f(g_fxPLight, "uSpecGloss", g_fx.vspec_gloss);
            fx_set1f(g_fxPLight, "uReRough", g_fx.relight_rough);
            fx_set1f(g_fxPLight, "uReSun",   g_fx.relight_sun);
            fx_set1f(g_fxPLight, "uReSpec",  g_fx.relight_spec);
            fx_set1f(g_fxPLight, "uReClamp", g_fx.relight_clamp);
            fx_set1f(g_fxPLight, "uReAmb",   g_fx.relight_amb);
            fx_set1f(g_fxPLight, "uReFloor", g_fx.relight_floor);
            fx_set1i(g_fxPLight, "uGNormOn", gnOn && (g_fx.terrain_normals || fx_unified_lighting()));
            fx_set1i(g_fxPLight, "uTerrainSmooth", g_fx.terrain_normals);
            /* SCREEN-SPACE OCCLUSION MEANS LESS ON A CANOPY THAN ON A CREASE. Its
               hemisphere is built from the same reconstructed normal, and with the
               radius against cards packed a cell across nearly every tap lands on
               another leaf. The trees carry occlusion baked from the model that still
               had a million leaves in it, so this one only has to stay out of the way. */
            fx_set1f(g_fxPLight, "uAoFoliage", g_fx.ssao_foliage);
            fx_set1f(g_fxPLight, "uTreeShadowFill", g_fx.etree_shadow_fill);
            fx_set1f(g_fxPLight, "uObjectShadowFill", g_fx.object_shadow_fill);
            fx_set1f(g_fxPLight, "uAoObject",  g_fx.ssao_object);
            fx_set1f(g_fxPLight, "uSNormOff", g_fx.shadow_noff * cellsPerTexel);
            fx_set1f(g_fxPLight, "uSunFloor", g_fx.sun_floor);
            fx_set1f(g_fxPLight, "uSPen", cellsPerTexel > 0.0f ? g_fx.shadow_pen / cellsPerTexel : 0.0f);
            fx_set1f(g_fxPLight, "uAoGround", g_fx.ssao_ground);
            fx_set1i(g_fxPLight, "uSunLambert", (g_fx.sun_lambert && gnOn) ? 1 : 0);
            /* Red Alert's ground only, under the highlight rolloff dial and its knee: its
               heightmapped snow is the pale ground that slopes. Tiberian Dawn's ground is
               not reached, so its pictures stay as they were. */
            fx_set1f(g_fxPLight, "uSlopeWhite",
                     (ra3d_own_ground() && g_fx.tonemap >= 0.5f) ? fx_grade_white_in() : 0.0f);
            fx_set1f(g_fxPLight, "uSlopeKnee", g_fx.tone_knee);
            /* THE STRUCTURES GROUP. Its pixels are known by their class in the normal
               target, so with no target there is nothing to tell them by and the group
               stands down rather than reaching everything. Gamma is passed as it is and
               inverted in the shader; its floor keeps the inversion finite. */
            const int stOn = (gnOn && g_fx.terrain_normals && fx_struct_active(&g_fx)) ? 1 : 0;
            fx_set1i(g_fxPLight, "uStOn", stOn);
            const float stGrade[4] = { fx_struct_dial(g_fx.st_gamma > 0.05f ? g_fx.st_gamma
                                                                         : 0.05f),
                                       fx_struct_dial(g_fx.st_bright),
                                       fx_struct_dial(g_fx.st_contrast),
                                       fx_struct_dial(g_fx.st_sat) };
            const float stLight[4] = { fx_struct_dial(g_fx.st_shade),
                                       fx_struct_dial(g_fx.st_sun),
                                       fx_struct_dial(g_fx.st_glow),
                                       fx_struct_dial(g_fx.st_ao) };
            fx_set4fv(g_fxPLight, "uStGrade", 1, stGrade);
            fx_set4fv(g_fxPLight, "uStLight", 1, stLight);
            g_fxStructOn = stOn;
            /* Vehicle classes share the same normal target, with independent dials. */
            const int vhOn = ((gnOn && g_fx.terrain_normals) || vhCardsOn)
                && fx_vehicle_active(&g_fx) ? 1 : 0;
            fx_set1i(g_fxPLight, "uVhOn", vhOn);
            fx_set1i(g_fxPLight, "uVhCards", 13);
            fx_set1i(g_fxPLight, "uVhCardsOn", vhCardsOn);
            const float vhGrade[4] = { fx_struct_dial(g_fx.vh_gamma > 0.05f ? g_fx.vh_gamma
                                                                         : 0.05f),
                                       fx_struct_dial(g_fx.vh_bright),
                                       fx_struct_dial(g_fx.vh_contrast),
                                       fx_struct_dial(g_fx.vh_sat) };
            const float vhLight[4] = { fx_struct_dial(g_fx.vh_shade),
                                       fx_struct_dial(g_fx.vh_sun),
                                       fx_struct_dial(g_fx.vh_glow),
                                       fx_struct_dial(g_fx.vh_ao) };
            fx_set4fv(g_fxPLight, "uVhGrade", 1, vhGrade);
            fx_set4fv(g_fxPLight, "uVhLight", 1, vhLight);
            /* Red Alert's vehicles and buildings are relit for their reflections and glints
               only, not under the shade and sun dials (vhRelit and stRelit in the shader). The occlusion
               and glow dials and the colour grade still reach them, as they did before. */
            fx_set1i(g_fxPLight, "uVhRelitPlain", ra3d_own_ground() ? 1 : 0);
            g_fxVehicleOn = vhOn;
        }
        /* The soldiers' map, in the same units as the shared one: bias in cells over
           its own depth span, normal offset in its own texels, and a kernel that is
           its texel softness with a one texel floor. */
        {
            const int infOn = (shOn && g_fxInfLive && g_fxInfShadow.depth) ? 1 : 0;
            const float ires = g_fxInfShadow.w > 0 ? (float)g_fxInfShadow.w : 1.0f;
            const float icpt = 2.0f * g_fxInfR / ires;
            fx_set1i(g_fxPLight, "uInfShadow", 6);
            fx_set1i(g_fxPLight, "uInfShOn", infOn);
            /* The contact march's soldier test, off whenever no 3D soldier can be on
               screen, so every other look draws exactly the picture it drew before. */
            fx_set1i(g_fxPLight, "uCtSkipInf", g_fxInfSoldiers ? 1 : 0);
            fx_set2f(g_fxPLight, "uGNormSize", (float)(g_fxGNorm.w > 0 ? g_fxGNorm.w : 1),
                     (float)(g_fxGNorm.h > 0 ? g_fxGNorm.h : 1));
            fx_setmat(g_fxPLight, "uInfSunVP", g_fxInfSunVP);
            fx_set1f(g_fxPLight, "uInfBias",
                     g_fx.shadow_bias / (g_fxInfSpan > 0.001f ? g_fxInfSpan : 1.0f));
            fx_set1f(g_fxPLight, "uInfNOff", g_fx.shadow_noff * icpt);
            fx_set1f(g_fxPLight, "uInfRad",
                     (g_fx.shadow_soft > 1.0f ? g_fx.shadow_soft : 1.0f) / ires);
            glActiveTexture(GL_TEXTURE6);
            glBindTexture(GL_TEXTURE_2D, infOn ? g_fxInfShadow.depth : 0);
            glActiveTexture(GL_TEXTURE0);
        }

        /* ---- the weather ----
           Every one of these is a panel dial turned into the form the shader wants,
           and the arithmetic is here rather than in the shader so it happens once a
           frame instead of once a pixel. */
        const int clOn = (g_fx.cloud_on && g_fxCloudTex) ? 1 : 0;
        fx_set1i(g_fxPLight, "uCloudTex", 3);
        fx_set1i(g_fxPLight, "uCloudOn", clOn);
        fx_set1f(g_fxPLight, "uCStrength", g_fx.cloud_strength);
        /* COVERAGE IS A THRESHOLD, and it can be one because the mask is histogram
           equalised: the fraction of it above t is exactly 1-t. So the dial reads as
           the fraction of ground in shadow and stays true when the edge width moves. */
        fx_set1f(g_fxPLight, "uCEdge", 1.0f - fx_clampf(g_fx.cloud_cover, 0.0f, 1.0f));
        /* Half-width of the ramp. Never zero: smoothstep is undefined when its two
           edges meet, and the sharp end of the dial is one texel-ish, not a step. */
        fx_set1f(g_fxPLight, "uCWidth",
                 0.40f - 0.39f * fx_clampf(g_fx.cloud_sharp, 0.0f, 1.0f));
        const float clScale = g_fx.cloud_scale > 1.0f ? g_fx.cloud_scale : 1.0f;
        fx_set1f(g_fxPLight, "uCInvScale", 1.0f / clScale);
        fx_set1f(g_fxPLight, "uCHeight", g_fx.cloud_height);
        /* The bearing, read the same way sun_az is: a compass angle, and the deck
           travels along it. The mask is turned with the wind rather than drifting
           across a fixed pattern, so a change of bearing looks like the weather
           turning rather than like the ground rotating under it. */
        const float clRad = g_fx.cloud_rot * (3.14159265358979f / 180.0f);
        fx_set2f(g_fxPLight, "uCDir", sinf(clRad), -cosf(clRad));
        /* THE FOLD IS LOAD BEARING, not tidiness. The phase is in tile periods and the
           mask repeats every 1.0 of them, so fmodf into [0,1) is exact -- it removes
           nothing the shader could have seen. Without it the phase grows without bound
           and a long session hands the sampler a float whose spacing has coarsened past
           a texel, at which point the clouds stop drifting and start stepping. */
        fx_set1f(g_fxPLight, "uCDrift",
                 fmodf(g_fx.cloud_speed * g_fxTime / clScale, 1.0f));

        fx_set1i(g_fxPLight, "uAoOn", g_fx.ssao_on ? 1 : 0);
        fx_set1i(g_fxPLight, "uAoSamples", (int)(g_fx.ssao_samples + 0.5f));
        fx_set1f(g_fxPLight, "uAoRadius", g_fx.ssao_radius);
        fx_set1f(g_fxPLight, "uAoIntensity", g_fx.ssao_intensity);
        fx_set1f(g_fxPLight, "uAoBias", g_fx.ssao_bias);
        fx_set1f(g_fxPLight, "uAoPower", g_fx.ssao_power);
        /* GTAO: the result the pass above left in A, on its own unit (read only by the
           FX_GTAO build of this program, which is the one bound when gtaoOn is 1). */
        fx_set1i(g_fxPLight, "uGtaoTex", FX_GTAO_UNIT);
        fx_set1f(g_fxPLight, "uGtaoStrength", g_fx.gtao_strength);
        fx_set1f(g_fxPLight, "uGtaoBounce", g_fx.gtao_bounce);
        {
            const float gtaoClass[4] = { g_fx.gtao_vehicle, g_fx.gtao_structure, g_fx.gtao_foliage,
                                         g_fx.gtao_props };
            fx_set4fv(g_fxPLight, "uGtaoClass", 1, gtaoClass);
        }
        fx_set1f(g_fxPLight, "uGtaoDirect", g_fx.gtao_direct);
            fx_set1i(g_fxPLight, "uCtOn", g_fx.contact_on ? 1 : 0);
            fx_set1i(g_fxPLight, "uCtSteps", (int)(g_fx.contact_steps + 0.5f));
            fx_set1f(g_fxPLight, "uCtLen", g_fx.contact_len);
            fx_set1f(g_fxPLight, "uCtThick", g_fx.contact_thick);
            fx_set1f(g_fxPLight, "uCtBias", g_fx.contact_bias);
            fx_set1f(g_fxPLight, "uCtStrength", g_fx.contact_strength);

        int nl = g_fx.lights_on ? g_fxNLight : 0;
        if (nl > FX_MAX_LIGHTS) nl = FX_MAX_LIGHTS;
        float lp[FX_MAX_LIGHTS * 4], lc[FX_MAX_LIGHTS * 4];
        for (int i = 0; i < nl; i++) {
            lp[i*4+0] = g_fxLight[i].x;  lp[i*4+1] = g_fxLight[i].y;
            lp[i*4+2] = g_fxLight[i].z;  lp[i*4+3] = g_fxLight[i].radius;
            lc[i*4+0] = g_fxLight[i].r;  lc[i*4+1] = g_fxLight[i].g;
            lc[i*4+2] = g_fxLight[i].b;  lc[i*4+3] = g_fxLight[i].power;
        }
        fx_set1i(g_fxPLight, "uNLights", nl);
        LtLists reach = { nl, lp, lc, g_glintPos, 0, 0, 0, 0, 0.0f, 0.0f };   /* light_tiles.h */
        if (nl > 0) {
            fx_set4fv(g_fxPLight, "uLightPos", nl, lp);
            fx_set4fv(g_fxPLight, "uLightCol", nl, lc);
        }
        fx_set1f(g_fxPLight, "uLightFalloff", g_fx.light_falloff);
        glint_light_uniforms(g_fxPLight, nl, g_fxLinLive);   /* flash glints and blast shadows */
        {
            /* the vehicles' lamps (FxSpot); their own slots */
            const int ns = g_fxNSpot > FX_MAX_SPOTS ? FX_MAX_SPOTS : g_fxNSpot;
            static float sa[FX_MAX_SPOTS * 4], sb[FX_MAX_SPOTS * 4], sc[FX_MAX_SPOTS * 4];
            reach.ns = ns; reach.sa = sa; reach.sb = sb; reach.sc = sc;
            for (int i = 0; i < ns; i++) {
                const FxSpot& S = g_fxSpot[i];
                sa[i*4+0] = S.x; sa[i*4+1] = S.y; sa[i*4+2] = S.z;
                sa[i*4+3] = S.shadows ? -S.range : S.range;
                sb[i*4+0] = S.dx; sb[i*4+1] = S.dy; sb[i*4+2] = S.dz; sb[i*4+3] = S.cosOuter;
                sc[i*4+0] = S.r; sc[i*4+1] = S.g; sc[i*4+2] = S.b; sc[i*4+3] = S.cosInner;
            }
            fx_set1i(g_fxPLight, "uNSpots", ns);
            if (ns > 0) {
                fx_set4fv(g_fxPLight, "uSpotA", ns, sa);
                fx_set4fv(g_fxPLight, "uSpotB", ns, sb);
                fx_set4fv(g_fxPLight, "uSpotC", ns, sc);
            }
            fx_set1i(g_fxPLight, "uSpotSteps", (int)(g_fxSpotSteps + 0.5f));
            /* THE MARCH STOPS A THIRD OF A CELL SHORT OF THE LAMP, and counts as a blocker
               only what is less than a third of a cell in front of a step. Nearer the lamp,
               its own vehicle (between the camera and the beam in most views) covers the
               step on screen and every lit pixel came out speckled by a shadow that is not
               there; a hull's thickness behind a step took the same vehicle for a blocker
               further out. Measured on a Medium Tank lighting the Weapons Factory: at 0.12
               and 0.6 half the lit wall was speckled, at a third of a cell clean, and a
               tree's or a soldier's shadow a cell out still drawn. */
            fx_set1f(g_fxPLight, "uSpotNear", 0.35f);
            fx_set1f(g_fxPLight, "uSpotThick", 0.35f);
            fx_set1f(g_fxPLight, "uSpotStart", 0.08f);
        }
        rain_light_uniforms(g_fxPLight);
        distfog_light_uniforms(g_fxPLight);
        tibglow_light_uniforms(g_fxPLight);
        pbr_light_uniforms(g_fxPLight, bakeOn);
        ground_material_uniforms(g_fxPLight, terrainMaskOn);
        rain_light_bind(g_fxPLight);          /* unit 12: the sea's field, or nothing */
        bounce_light_uniforms(g_fxPLight);
        tibglow_light_bind();                 /* unit 7: the tiberium's field         */
        pbr_light_bind();                     /* unit 15: the sky cube, or nothing    */
        bounce_light_bind();                  /* unit 11: the ground bounce map        */

        /* Unit 13: GTAO's result, which also carries the vehicle cards' mask in its
           alpha, on a frame the FX_GTAO build draws; otherwise the mask itself. */
        glActiveTexture(GL_TEXTURE0 + FX_GTAO_UNIT);
        glBindTexture(GL_TEXTURE_2D, gtaoOn ? g_fxGtaoA.tex : vhCardsOn ? g_fxVehicleMask.tex : 0);
        glActiveTexture(GL_TEXTURE0 + 8);
        glBindTexture(GL_TEXTURE_2D, g_fxTerrainShadowLive ? g_fxTerrainShadow.depth : 0);
        glActiveTexture(GL_TEXTURE0 + 14);
        glBindTexture(GL_TEXTURE_2D, specOn ? g_fxSpec.tex : 0);
        glActiveTexture(GL_TEXTURE4);
        glEnable(GL_TEXTURE_2D);
        glActiveTexture(GL_TEXTURE5);
        glBindTexture(GL_TEXTURE_2D, bakeOn ? g_fxBake.tex : 0);
        glActiveTexture(GL_TEXTURE4);
        glBindTexture(GL_TEXTURE_2D, gnOn ? g_fxGNorm.tex : 0);
        glActiveTexture(GL_TEXTURE3);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, g_fxCloudTex);
        glActiveTexture(GL_TEXTURE2);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, g_fxShadow.depth);
        glActiveTexture(GL_TEXTURE1);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, g_fxScene.depth);
        glActiveTexture(GL_TEXTURE0);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, g_fxScene.tex);

        fx_ssr_attach(&g_fxLit);
        /* Allocating optional MRTs touches texture unit zero on its first frame. */
        glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,g_fxScene.tex);
        fx_rt_bind(&g_fxLit);
        fx_light_units_audit_draw(g_fxPLight);
        tibglow_reach(&reach.tibLight, &reach.tibFog);
        seen_begin(&g_fxLit, 0.0f);
        light_tiles_draw(g_fxPLight, rw, rh, g_fxVP, g_fxInvVP, g_fxCamPos, reach);
        seen_end();
        fx_ssr_detach();
        fx_glUseProgram(0);

        /* The unbind is not optional: the HUD is drawn with fixed-function state right
           after this and a live unit 3 would modulate it. */
        rain_light_unbind();
        tibglow_light_unbind();
        pbr_light_unbind();
        bounce_light_unbind();
        glActiveTexture(GL_TEXTURE0 + 15); glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0 + 14); glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0 + 13); glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0 + 11); glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0 + 10); glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0 + 9); glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0 + 8); glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, 0); glDisable(GL_TEXTURE_2D);
        glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, 0); glDisable(GL_TEXTURE_2D);
        glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, 0); glDisable(GL_TEXTURE_2D);
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, 0); glDisable(GL_TEXTURE_2D);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, 0); glDisable(GL_TEXTURE_2D);
        glActiveTexture(GL_TEXTURE0);
        litSrc = &g_fxLit;
    }
    g_fxPLight = fxLightBase;

    fprof_mark("post: light");
    litSrc=fx_ssr_apply(litSrc,g_fxScene.depth,g_fxVP,g_fxInvVP,g_fxCamPos,g_fxLinLive);
    fprof_mark("post: reflections");
    litSrc = atmosphere_apply(litSrc, rw, rh);
    fprof_mark("post: atmosphere");
    /* (the ground wobbling through a cloaking vehicle, on frames that have one) */
    litSrc = fx_cloak_shimmer_apply(litSrc, rw, rh);
    fprof_mark("post: cloak shimmer");

    // Render only explosion particles to an isolation target. This is a pure redraw;
    // no tick, emission, RNG, particle pose or ordinary scene pixel changes.
    /* LINEAR LIGHT: the same isolation also carries the particles' heat (emissive_hdr),
       so with linear light on it is drawn whenever that dial is up, bloom or not, and
       into a float target, where overlapping additive particles keep adding instead of
       stopping at one: a dense fireball's core is hotter than its rim. */
    int explosionOn = 0;
    const int emissiveOn = g_fxLinLive && g_fx.emissive_hdr > 0.0f;
    if (((g_fx.bloom_on && (g_fx.explosion_bloom != 1.0f || g_fx.muzzle_bloom != 1.0f)) || emissiveOn)
        && g_fxExplosionWant
        && g_fxExplosionWant() && g_fxExplosionDraw && g_fxScene.depth
        && fx_rt_init(&g_fxExplosion,rw,rh,FX_RT_COLOUR | (g_fxLinLive ? FX_RT_FLOAT : 0),GL_LINEAR)) {
        float clearc[4];glGetFloatv(GL_COLOR_CLEAR_VALUE,clearc);
        fx_rt_bind(&g_fxExplosion);
        fx_glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,g_fxScene.depth,0);
        glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();
        glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadMatrixf(g_fxVP);
        glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDepthMask(GL_FALSE);
        glDisable(GL_ALPHA_TEST);glDisable(GL_CULL_FACE);glActiveTexture(GL_TEXTURE0);
        glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
        g_fxExplosionDraw();
        glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);glPopMatrix();
        fx_glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,0,0);
        glClearColor(clearc[0],clearc[1],clearc[2],clearc[3]);explosionOn=1;
    }
    /* ---- 2. bloom ---- */
    int bloomReady = 0;
    if (g_fx.bloom_on) {
        const int bw = rw / 2 > 1 ? rw / 2 : 1, bh = rh / 2 > 1 ? rh / 2 : 1;
        /* The bloom ping-pong is scene referred too: the bright pass subtracts a
           threshold and keeps the remainder, and in eight bits that remainder was
           whatever survived the clip at white, which is why bloom measured nothing at
           all on a lit hull. */
        if (fx_rt_init(&g_fxBloomA, bw, bh, FX_RT_COLOUR | fx_hdr_want(), GL_LINEAR) &&
            fx_rt_init(&g_fxBloomB, bw, bh, FX_RT_COLOUR | fx_hdr_want(), GL_LINEAR)) {
            glBindTexture(GL_TEXTURE_2D, litSrc->tex);
            fx_glUseProgram(g_fxPBright);
            fx_set1i(g_fxPBright, "uTex", 0);
            fx_set1f(g_fxPBright, "uThreshold", g_fx.bloom_threshold);
            fx_set1f(g_fxPBright, "uKnee", g_fx.bloom_knee);
            fx_set1f(g_fxPBright, "uClampIn", g_fx.bloom_clamp);
            /* LINEAR LIGHT: the bright pass encodes before its threshold, so the tuned
               threshold and knee keep their meaning; only the ceiling is radiance. */
            fx_set1i(g_fxPBright, "uLinOn", g_fxLinLive);
            fx_set1f(g_fxPBright, "uLinExposure", exp2f(g_fx.linear_exposure));
            fx_set1f(g_fxPBright, "uHotCeil", powf(g_fx.bloom_hot_ceiling > 0.0f ? g_fx.bloom_hot_ceiling : 0.0f, 2.2f));
            fx_set1f(g_fxPBright, "uEmissive", emissiveOn ? g_fx.emissive_hdr : 0.0f);
            fx_set1f(g_fxPBright, "uEmisFloor", g_fx.emissive_floor);
            fx_set1i(g_fxPBright,"uExplosionOn",explosionOn);
            fx_set1i(g_fxPBright,"uExplosion",1);
            fx_set1f(g_fxPBright,"uExplosionGain",g_fx.explosion_bloom);
            fx_set1f(g_fxPBright,"uMuzzleGain",g_fx.muzzle_bloom);
            glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,explosionOn?g_fxExplosion.tex:0);
            glActiveTexture(GL_TEXTURE0);
            fx_rt_bind(&g_fxBloomA);
            fx_fullscreen_quad();

            glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,0);glActiveTexture(GL_TEXTURE0);
            const int passes = (int)(g_fx.bloom_passes + 0.5f);
            fx_glUseProgram(g_fxPBlur);
            fx_set1i(g_fxPBlur, "uTex", 0);
            for (int p = 0; p < passes; p++) {
                const float step = g_fx.bloom_radius * (float)(1 << (p > 3 ? 3 : p));
                glBindTexture(GL_TEXTURE_2D, g_fxBloomA.tex);
                fx_set2f(g_fxPBlur, "uDir", step / (float)bw, 0.0f);
                fx_rt_bind(&g_fxBloomB);
                fx_fullscreen_quad();

                glBindTexture(GL_TEXTURE_2D, g_fxBloomB.tex);
                fx_set2f(g_fxPBlur, "uDir", 0.0f, step / (float)bh);
                fx_rt_bind(&g_fxBloomA);
                fx_fullscreen_quad();
            }
            fx_glUseProgram(0);
            bloomReady = 1;
        }
    }

    /* ---- 3. resolve to native ---- */
    /* 1 | 2 = COLOUR AND DEPTH, and the depth half is load-bearing rather than tidy.
       The HUD is drawn INTO this target (fx_rt_bind just below the resolve), and the
       enhanced sidebar's 3D faction emblem is the one thing under that seam that depth
       tests. With colour only there is no depth buffer to test against, so per the GL
       spec the test always passes, the model's six batches paint in array order, and
       its LAST batch -- an untextured, flat, full-radius disc -- covers the emblem.
       That is the flat grey ellipse the project owner recorded.

       It hid from every gate because the app turns this chain on unconditionally
       (game_visuals_default_enhanced sets g_fx.enabled = 1, called on every non-classic
       start) while a bare `cnc_eyes --script` run never calls it and therefore draws the
       sidebar into the real back buffer, which HAS depth. Same binary, two framebuffers,
       and only the one nobody tested was broken. Reproduces headlessly with --gfx.

       Everything else below the seam is indifferent: begin_overlay disables the depth
       test and depth writes for every 2D HUD pass, so attaching depth only makes the
       chain-ON path behave like the known-good chain-OFF one. */
    if (!fx_rt_init(&g_fxNativeA, g_fxW, g_fxH, 1 | 2, GL_LINEAR)) { g_fxActive = 0; return; }

    fx_glUseProgram(g_fxPResolve);
    fx_set1i(g_fxPResolve, "uTex", 0);
    fx_set1i(g_fxPResolve, "uBloom", 1);
    fx_set2f(g_fxPResolve, "uDstTexel", 1.0f / (float)g_fxW, 1.0f / (float)g_fxH);
    {
        int tap = (int)(g_fx.ss_scale + 0.999f);
        if ((float)rw <= (float)g_fxW * 1.001f) tap = 1;
        if (tap < 1) tap = 1; if (tap > 4) tap = 4;
        fx_set1i(g_fxPResolve, "uTapN", tap);
    }
    fx_set1i(g_fxPResolve, "uBloomOn", bloomReady);
    fx_set1f(g_fxPResolve, "uBloomI", g_fx.bloom_intensity);
    fx_set1i(g_fxPResolve, "uGradeOn", g_fx.grade_on ? 1 : 0);
    /* THE CURVE RUNS ONLY WHERE THERE IS A RANGE TO MAP. With the switch off, or on a
       driver that would not give a float target, the buffer was clipped at white long
       before this pass and a tonemap on top of it would only crush what survived. */
    fx_set1i(g_fxPResolve, "uToneOn",
             (g_fxHdrLive && (int)(g_fx.tonemap + 0.5f) == 1) ? 1 : 0);
    fx_set1f(g_fxPResolve, "uToneKnee", g_fx.tone_knee);
    /* LINEAR LIGHT: the curve, the exposure trim and the particles' heat (FX_FS_RESOLVE
       says in what order). The isolation target sits on unit 3 while this pass runs. */
    fx_set1i(g_fxPResolve, "uLinOn", g_fxLinLive);
    fx_set1i(g_fxPResolve, "uToneCurve", (int)(g_fx.tone_curve + 0.5f));
    fx_set1f(g_fxPResolve, "uLinExposure", exp2f(g_fx.linear_exposure));
    fx_set1f(g_fxPResolve, "uNeutralToe", g_fx.neutral_toe);
    fx_set1f(g_fxPResolve, "uToneHue", g_fx.tone_hue);
    fx_set1i(g_fxPResolve, "uExplosion", 3);
    fx_set1i(g_fxPResolve, "uExplosionOn", (g_fxLinLive && emissiveOn && explosionOn) ? 1 : 0);
    fx_set1f(g_fxPResolve, "uEmissive", emissiveOn ? g_fx.emissive_hdr : 0.0f);
    fx_set1f(g_fxPResolve, "uEmisFloor", g_fx.emissive_floor);
    fx_set1f(g_fxPResolve, "uToneStart", fx_clampf(g_fx.tone_start, 0.5f, 0.98f));
    if (g_fxLinLive && emissiveOn && explosionOn) {
        glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, g_fxExplosion.tex);
        glActiveTexture(GL_TEXTURE0);
    }
    fx_set1f(g_fxPResolve, "uExposure", g_fx.exposure);
    fx_set1f(g_fxPResolve, "uShadowBlackLimit", fx_unified_lighting() ? g_fx.shadow_black_limit*fx_sky_energy() : 0.0f);
    fx_set1f(g_fxPResolve, "uContrast", g_fx.contrast);
    fx_set1f(g_fxPResolve, "uSaturation", g_fx.saturation);
    fx_set1f(g_fxPResolve, "uTemperature", g_fx.temperature);
    fx_set1f(g_fxPResolve, "uTint", g_fx.tint);
    fx_set1f(g_fxPResolve, "uLift", g_fx.lift);
    fx_set1f(g_fxPResolve, "uGain", g_fx.gain);
    fx_set1i(g_fxPResolve, "uGammaOn", g_fx.gamma_on ? 1 : 0);
    fx_set1f(g_fxPResolve, "uGamma", g_fx.gamma);
    fx_set1i(g_fxPResolve, "uDither", g_fxDither);
    fx_set1i(g_fxPResolve,"uFogMask",2);
    fx_set1f(g_fxPResolve,"uFogFinal",g_fxFogReady?g_fx.fow_final:0.0f);
    fx_set1f(g_fxPResolve,"uFogNoise",g_fxFogReady?g_fx.fow_noise:0.0f);
    if(g_fxFogReady) {
        glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,g_fxFogMask.tex);
        glActiveTexture(GL_TEXTURE0);
    }

    if (bloomReady) {
        glActiveTexture(GL_TEXTURE1);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, g_fxBloomA.tex);
        glActiveTexture(GL_TEXTURE0);
    }
    glBindTexture(GL_TEXTURE_2D, litSrc->tex);
    fx_set1f(g_fxPResolve, "uHdrPeak", 0.0f);
    fx_rt_bind(&g_fxNativeA);
    fx_fullscreen_quad();
    g_fxHdrReady = hdr_headroom() > 1.0f && g_fxLinLive && !g_fx.crt_on
        && fx_rt_init(&g_fxHdrGain, g_fxW, g_fxH, FX_RT_COLOUR | FX_RT_FLOAT, GL_LINEAR);
    if (g_fxHdrReady) {
        glBindTexture(GL_TEXTURE_2D, litSrc->tex);
        fx_set1f(g_fxPResolve, "uHdrPeak", hdr_headroom());
        fx_rt_bind(&g_fxHdrGain);
        fx_fullscreen_quad();
    }
    fx_glUseProgram(0);
    if(g_fxFogReady) {
        glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,0);
        glActiveTexture(GL_TEXTURE0);
    }
    if (g_fxLinLive && emissiveOn && explosionOn) {
        glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
    }
    if (bloomReady) {
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, 0);
        glDisable(GL_TEXTURE_2D); glActiveTexture(GL_TEXTURE0);
    }

    /* ---- 3b. a layer the host lays over the finished view ----
       The Unity explosion (unityvfx_mod.h): after the grade and the gamma, because it
       brings its own tonemap and must not be graded twice, and before the CRT and the
       sidebar. It may replace g_fxNativeA with a target of the same size and format. */
    if (g_fxAfterResolve) g_fxAfterResolve();

    /* ---- 3c. temporal anti-aliasing, on the finished view (see the TAA block) ---- */
    fx_taa_apply();

    /* ---- 4. the CRT, if it is NOT covering the sidebar ---- */
    g_fxHudRT = 0;
    if (g_fx.crt_on && !g_fx.crt_hud &&
        /* B needs depth for the same reason A does: g_fxHudRT selects THIS target
           whenever the CRT is on without covering the sidebar, so fixing only A would
           leave the bug live for anyone playing with the CRT. */
        fx_rt_init(&g_fxNativeB, g_fxW, g_fxH, 1 | 2, GL_LINEAR)) {
        fx_glUseProgram(g_fxPCrt);
        fx_set1i(g_fxPCrt, "uTex", 0);
        fx_set2f(g_fxPCrt, "uSize", (float)g_fxW, (float)g_fxH);
        fx_set1f(g_fxPCrt, "uScan", g_fx.crt_scanline);
        fx_set1f(g_fxPCrt, "uMask", g_fx.crt_mask);
        fx_set1f(g_fxPCrt, "uCurve", g_fx.crt_curve);
        fx_set1f(g_fxPCrt, "uBleed", g_fx.crt_bleed);
        fx_set1f(g_fxPCrt, "uVig", g_fx.crt_vignette);
        glBindTexture(GL_TEXTURE_2D, g_fxNativeA.tex);
        fx_rt_bind(&g_fxNativeB);
        fx_fullscreen_quad();
        fx_glUseProgram(0);
        g_fxHudRT = 1;
    }

    /* The sidebar and everything after it draws HERE, at 1:1, into a plain RGBA8
       target. Restoring the depth test and the viewport is not optional: the HUD is
       drawn by code that expects the state draw_frame left, not the state a
       fullscreen quad left. */
    if (g_fxHdrReady && fx_rt_init(&g_fxHdrSnap, g_fxW, g_fxH, FX_RT_COLOUR, GL_NEAREST)) {
        fx_rt_bind(&g_fxNativeA);
        glBindTexture(GL_TEXTURE_2D, g_fxHdrSnap.tex);
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, g_fxW, g_fxH);
        glBindTexture(GL_TEXTURE_2D, 0);
        hdr_battlefield(g_fxHdrSnap.tex, g_fxHdrGain.tex, g_fxW, g_fxH);
    }
    fx_rt_bind(g_fxHudRT ? &g_fxNativeB : &g_fxNativeA);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_BLEND);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
}

/* The last thing draw_frame does. Puts the finished picture on the real framebuffer. */
void fx_present(void)
{
    if (!g_fxActive) return;
    const FxRT* src = g_fxHudRT ? &g_fxNativeB : &g_fxNativeA;

    fx_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    /* Framebuffer zero IS the screen, so this pass goes through the screen-viewport
       seam: during an in-editor playtest the composite lands in the editor's map
       viewport, not over the panel. */
    cnc_screen_viewport(g_fxW, g_fxH);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, src->tex);

    if (g_fx.crt_on && g_fx.crt_hud) {
        fx_glUseProgram(g_fxPCrt);
        fx_set1i(g_fxPCrt, "uTex", 0);
        fx_set2f(g_fxPCrt, "uSize", (float)g_fxW, (float)g_fxH);
        fx_set1f(g_fxPCrt, "uScan", g_fx.crt_scanline);
        fx_set1f(g_fxPCrt, "uMask", g_fx.crt_mask);
        fx_set1f(g_fxPCrt, "uCurve", g_fx.crt_curve);
        fx_set1f(g_fxPCrt, "uBleed", g_fx.crt_bleed);
        fx_set1f(g_fxPCrt, "uVig", g_fx.crt_vignette);
    } else {
        fx_glUseProgram(g_fxPCopy);
        fx_set1i(g_fxPCopy, "uTex", 0);
    }
    fx_fullscreen_quad();
    fx_glUseProgram(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    g_fxActive = 0;
}
