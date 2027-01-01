/* ====================================================================================
 *  fx_gl.h -- the shader and framebuffer plumbing for the TIER 2 post chain.
 *
 *  TIER 2 ONLY. docs/tier1-gap.md's opening line is the authority: "Tier 2 is the
 *  modern desktop build and may use shaders freely." Nothing in this file, or in any
 *  file that includes it, may ever be reached on the Win98 / Voodoo 2 path. Every
 *  feature built on it carries a row in that file with its Tier 1 fallback, and the
 *  fallback is always the same one: the chain does not run, and the picture is exactly
 *  the picture this project has been shipping since the renderer was written.
 *
 *  WHY THIS EXISTS AT ALL, given the renderer is 12,000 lines of glBegin.
 *
 *  It does not touch them. The post chain renders the EXISTING immediate-mode world
 *  into an offscreen buffer and then works on the RESULT. Not one draw call in
 *  cnc_eyes.cpp changes shape, which is the only reason a feature this size can be
 *  added to a renderer this carefully measured without putting every gate at risk.
 *
 *  TWO PLATFORMS, ONE SPELLING. macOS hands us a 2.1 legacy context where the shader
 *  entry points are in the framework and the framebuffer ones are EXT; mingw hands us
 *  a frozen 1.1 header where NOTHING past 1.1 is exported and everything must come
 *  from the driver at runtime. compat/win/OpenGL/gl.h already solved that for the two
 *  multitexture calls, and this file solves it the same way for the forty-odd calls
 *  the chain needs: SDL_GL_GetProcAddress, core name first and then the ARB or EXT
 *  spelling, because a driver is entitled to export only one of them.
 *
 *  If ANY entry point is missing, fx_gl_load() returns 0 and the whole chain stays
 *  off. That is deliberate and it is the trap this project keeps naming: a post pass
 *  that half-loads and silently draws nothing looks exactly like a rendering bug.
 *
 *  The two info-log queries are the ONLY exception, and they are marked as such where
 *  they are resolved: they are diagnostics that only run after a shader has already
 *  failed, they are tested for NULL at both of their call sites, and losing the text
 *  of a compile error is not a reason to switch a working chain off. Everything else
 *  is required, including the entry points that only run on the teardown path, because
 *  a call through a null teardown pointer ends the process just as thoroughly as a
 *  call through a null draw pointer.
 *
 *  That promise used to be made by a hand-written expression listing 18 of the 26
 *  pointers this file resolves. Eight were absent from it, and five of those eight are
 *  called with no null guard: glGetShaderiv and glGetProgramiv the moment the first
 *  shader is compiled, glDeleteShader, glDeleteProgram and glDeleteFramebuffers on the
 *  teardown paths. A driver missing any of the five gave a jump through zero rather
 *  than the clean fallback promised here. The required/optional decision now lives on
 *  the resolve line itself and the test is built from it, so a pointer added later
 *  cannot be forgotten by a list somewhere else in the file.
 * ==================================================================================== */
#ifndef OPENCNC3D_FX_GL_H
#define OPENCNC3D_FX_GL_H

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- Tokens ---------------------------------------------------------------------
   Guarded one by one rather than pulled from a glext, because the two platforms
   disagree about which header already carries which. A token is a number; getting it
   from here or from the system header is the same number either way. */
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER                0x8B30
#endif
#ifndef GL_VERTEX_SHADER
#define GL_VERTEX_SHADER                  0x8B31
#endif
#ifndef GL_COMPILE_STATUS
#define GL_COMPILE_STATUS                 0x8B81
#endif
#ifndef GL_LINK_STATUS
#define GL_LINK_STATUS                    0x8B82
#endif
#ifndef GL_INFO_LOG_LENGTH
#define GL_INFO_LOG_LENGTH                0x8B84
#endif
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER                    0x8D40
#endif
#ifndef GL_RENDERBUFFER
#define GL_RENDERBUFFER                   0x8D41
#endif
#ifndef GL_COLOR_ATTACHMENT0
#define GL_COLOR_ATTACHMENT0              0x8CE0
#endif
#ifndef GL_DEPTH_ATTACHMENT
#define GL_DEPTH_ATTACHMENT               0x8D00
#endif
#ifndef GL_FRAMEBUFFER_COMPLETE
#define GL_FRAMEBUFFER_COMPLETE           0x8CD5
#endif
#ifndef GL_DEPTH_COMPONENT24
#define GL_DEPTH_COMPONENT24              0x81A6
#endif
#ifndef GL_TEXTURE_COMPARE_MODE
#define GL_TEXTURE_COMPARE_MODE           0x884C
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE                  0x812F
#endif
#ifndef GL_CLAMP_TO_BORDER
#define GL_CLAMP_TO_BORDER                0x812D
#endif
#ifndef GL_TEXTURE_BORDER_COLOR
#define GL_TEXTURE_BORDER_COLOR           0x1004
#endif
/* THE ONE TOKEN IN THIS FILE THAT IS NEWER THAN BOTH SYSTEM HEADERS AGREE ON, and the
   one that proved the paragraph above is not hypothetical. GL_RGBA16F is OpenGL 3.0. On
   Windows it arrives through the <GL/glext.h> the compat header includes, so the first
   build of the high-range target compiled there and looked finished. A compatibility
   profile Mac is served the 2.1 header, which carries this extension under its ARB
   spelling and nothing else, so the same line failed there with an undeclared
   identifier. Same number, 0x881A, either way. Whether the DRIVER will accept the format
   is a separate question and is asked separately, at the glTexImage2D that uses this. */
#ifndef GL_RGBA16F
#define GL_RGBA16F                        0x881A
#endif

typedef char           FxGLchar;
typedef ptrdiff_t      FxGLsizeiptr;

/* ---- Entry points ----------------------------------------------------------------
   Own typedefs with an FX prefix: glext.h on the Windows side already declares the
   PFNGL* names, and a second definition of those would be a redefinition rather than
   a convenience. */
#ifndef APIENTRY
#define APIENTRY
#endif

typedef GLuint   (APIENTRY *FXPFNCREATESHADER)(GLenum);
typedef void     (APIENTRY *FXPFNDELETESHADER)(GLuint);
typedef void     (APIENTRY *FXPFNSHADERSOURCE)(GLuint, GLsizei, const FxGLchar* const*, const GLint*);
typedef void     (APIENTRY *FXPFNCOMPILESHADER)(GLuint);
typedef void     (APIENTRY *FXPFNGETSHADERIV)(GLuint, GLenum, GLint*);
typedef void     (APIENTRY *FXPFNGETSHADERINFOLOG)(GLuint, GLsizei, GLsizei*, FxGLchar*);
typedef GLuint   (APIENTRY *FXPFNCREATEPROGRAM)(void);
typedef void     (APIENTRY *FXPFNDELETEPROGRAM)(GLuint);
typedef void     (APIENTRY *FXPFNATTACHSHADER)(GLuint, GLuint);
typedef void     (APIENTRY *FXPFNLINKPROGRAM)(GLuint);
typedef void     (APIENTRY *FXPFNGETPROGRAMIV)(GLuint, GLenum, GLint*);
typedef void     (APIENTRY *FXPFNGETPROGRAMINFOLOG)(GLuint, GLsizei, GLsizei*, FxGLchar*);
typedef void     (APIENTRY *FXPFNUSEPROGRAM)(GLuint);
typedef GLint    (APIENTRY *FXPFNGETUNIFORMLOCATION)(GLuint, const FxGLchar*);
typedef void     (APIENTRY *FXPFNUNIFORM1I)(GLint, GLint);
typedef void     (APIENTRY *FXPFNUNIFORM1F)(GLint, GLfloat);
typedef void     (APIENTRY *FXPFNUNIFORM2F)(GLint, GLfloat, GLfloat);
typedef void     (APIENTRY *FXPFNUNIFORM3F)(GLint, GLfloat, GLfloat, GLfloat);
typedef void     (APIENTRY *FXPFNUNIFORM4F)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
typedef void     (APIENTRY *FXPFNUNIFORM4FV)(GLint, GLsizei, const GLfloat*);
typedef void     (APIENTRY *FXPFNUNIFORMMATRIX4FV)(GLint, GLsizei, GLboolean, const GLfloat*);
typedef void     (APIENTRY *FXPFNGENFRAMEBUFFERS)(GLsizei, GLuint*);
typedef void     (APIENTRY *FXPFNDELETEFRAMEBUFFERS)(GLsizei, const GLuint*);
typedef void     (APIENTRY *FXPFNBINDFRAMEBUFFER)(GLenum, GLuint);
typedef void     (APIENTRY *FXPFNFRAMEBUFFERTEXTURE2D)(GLenum, GLenum, GLenum, GLuint, GLint);
typedef GLenum   (APIENTRY *FXPFNCHECKFRAMEBUFFERSTATUS)(GLenum);
typedef void     (APIENTRY *FXPFNGETACTIVEUNIFORM)(GLuint, GLuint, GLsizei, GLsizei*, GLint*, GLenum*, FxGLchar*);
typedef void     (APIENTRY *FXPFNGETUNIFORMIV)(GLuint, GLint, GLint*);

extern FXPFNCREATESHADER            fx_glCreateShader;
extern FXPFNDELETESHADER            fx_glDeleteShader;
extern FXPFNSHADERSOURCE            fx_glShaderSource;
extern FXPFNCOMPILESHADER           fx_glCompileShader;
extern FXPFNGETSHADERIV             fx_glGetShaderiv;
extern FXPFNGETSHADERINFOLOG        fx_glGetShaderInfoLog;
extern FXPFNCREATEPROGRAM           fx_glCreateProgram;
extern FXPFNDELETEPROGRAM           fx_glDeleteProgram;
extern FXPFNATTACHSHADER            fx_glAttachShader;
extern FXPFNLINKPROGRAM             fx_glLinkProgram;
extern FXPFNGETPROGRAMIV            fx_glGetProgramiv;
extern FXPFNGETPROGRAMINFOLOG       fx_glGetProgramInfoLog;
extern FXPFNUSEPROGRAM              fx_glUseProgram;
extern FXPFNGETUNIFORMLOCATION      fx_glGetUniformLocation;
extern FXPFNUNIFORM1I               fx_glUniform1i;
extern FXPFNUNIFORM1F               fx_glUniform1f;
extern FXPFNUNIFORM2F               fx_glUniform2f;
extern FXPFNUNIFORM3F               fx_glUniform3f;
extern FXPFNUNIFORM4F               fx_glUniform4f;
extern FXPFNUNIFORM4FV              fx_glUniform4fv;
extern FXPFNUNIFORMMATRIX4FV        fx_glUniformMatrix4fv;
extern FXPFNGENFRAMEBUFFERS         fx_glGenFramebuffers;
extern FXPFNDELETEFRAMEBUFFERS      fx_glDeleteFramebuffers;
extern FXPFNBINDFRAMEBUFFER         fx_glBindFramebuffer;
extern FXPFNFRAMEBUFFERTEXTURE2D    fx_glFramebufferTexture2D;
extern FXPFNCHECKFRAMEBUFFERSTATUS  fx_glCheckFramebufferStatus;
/* Optional, read only by the light pass's texture-unit audit (fx_post.h); a driver
   without them skips the audit and draws as before. */
extern FXPFNGETACTIVEUNIFORM        fx_glGetActiveUniform;
extern FXPFNGETUNIFORMIV            fx_glGetUniformiv;

/* PROGRAM BINDS GO THROUGH THE STATE CACHE (gl_state_cache.h, the bound program). The
   macros below are function-like, so the loader's assignments and the pointers' own
   names are untouched; every call in this file reaches the wrapper, and the wrapper calls
   the real entry point through the parenthesised name. Linking and deleting (below) bump
   the cache's program epoch. */
static inline void gls_use_program(GLuint p)
{
    if (gls_program_shadow() && g_glsProgramKnown && g_glsProgram == p) {
        if (gls_program_verify()) gls_program_check("bind");
        if (gls_query_verify()) gls_verify_skip_i("skip program bind", GL_CURRENT_PROGRAM, (GLint)p);
        g_glsProgramBindsSkipped++;
        return;
    }
    (fx_glUseProgram)(p);
    g_glsProgram = p; g_glsProgramKnown = true;
}
#define fx_glUseProgram(p)    gls_use_program(p)

/* UNIFORM SETS ASK THE STATE CACHE FIRST (gl_state_cache.h, uniform values), which
   answers only inside the ground-normal and bake passes and there skips a set of the
   value the bound program already holds. The same function-like arrangement as the
   program bind: the parenthesised name inside each wrapper is the real entry point. */
static inline void gls_uniform1i(GLint l, GLint v)
{ if (!gls_uniform_held(l, 1, &v, sizeof v)) (fx_glUniform1i)(l, v); }
static inline void gls_uniform1f(GLint l, GLfloat v)
{ if (!gls_uniform_held(l, 2, &v, sizeof v)) (fx_glUniform1f)(l, v); }
static inline void gls_uniform2f(GLint l, GLfloat a, GLfloat b)
{ const GLfloat v[2] = { a, b }; if (!gls_uniform_held(l, 3, v, sizeof v)) (fx_glUniform2f)(l, a, b); }
static inline void gls_uniform3f(GLint l, GLfloat a, GLfloat b, GLfloat c)
{ const GLfloat v[3] = { a, b, c }; if (!gls_uniform_held(l, 4, v, sizeof v)) (fx_glUniform3f)(l, a, b, c); }
static inline void gls_uniform4f(GLint l, GLfloat a, GLfloat b, GLfloat c, GLfloat d)
{ const GLfloat v[4] = { a, b, c, d }; if (!gls_uniform_held(l, 5, v, sizeof v)) (fx_glUniform4f)(l, a, b, c, d); }
/* An array set, or a transposed matrix, is not remembered; it forgets only the locations
   it writes (gls_uniforms_forget_range). */
static inline void gls_uniform4fv(GLint l, GLsizei n, const GLfloat* v)
{
    if (n == 1 && v) { if (gls_uniform_held(l, 6, v, 4 * sizeof(GLfloat))) return; }
    else gls_uniforms_forget_range(l, n);
    (fx_glUniform4fv)(l, n, v);
}
static inline void gls_uniform_matrix4fv(GLint l, GLsizei n, GLboolean t, const GLfloat* v)
{
    if (n == 1 && t == GL_FALSE && v) { if (gls_uniform_held(l, 7, v, 16 * sizeof(GLfloat))) return; }
    else gls_uniforms_forget_range(l, n);
    (fx_glUniformMatrix4fv)(l, n, t, v);
}
#define fx_glUniform1i(l, v)                gls_uniform1i(l, v)
#define fx_glUniform1f(l, v)                gls_uniform1f(l, v)
#define fx_glUniform2f(l, a, b)             gls_uniform2f(l, a, b)
#define fx_glUniform3f(l, a, b, c)          gls_uniform3f(l, a, b, c)
#define fx_glUniform4f(l, a, b, c, d)       gls_uniform4f(l, a, b, c, d)
#define fx_glUniform4fv(l, n, v)            gls_uniform4fv(l, n, v)
#define fx_glUniformMatrix4fv(l, n, t, v)   gls_uniform_matrix4fv(l, n, t, v)

/* A UNIFORM'S LOCATION IS FIXED WHEN ITS PROGRAM LINKS, so it is asked for once per
   program and name and then remembered. The fx_set* helpers below look a uniform up by
   name every time they set it, about 300 lookups a frame under Enhanced, and on a driver
   with its own worker thread each lookup can wait for that thread to drain. Relinking or
   deleting a program forgets its names, so a reused program id never inherits them. */
extern std::map<GLuint, std::map<std::string, GLint> > g_fxUniformLoc;
GLint fx_uniform_location(GLuint p, const FxGLchar* n);
static void fx_link_program(GLuint p)   { g_fxUniformLoc.erase(p); (fx_glLinkProgram)(p); g_glsProgramEpoch++; }
static void fx_delete_program(GLuint p)
{
    g_fxUniformLoc.erase(p); (fx_glDeleteProgram)(p); g_glsProgramEpoch++;
    if (p == g_glsProgram) g_glsProgramKnown = false;
}
#define fx_glGetUniformLocation(p, n) fx_uniform_location((p), (n))
/* FRAMEBUFFERS GO THROUGH THE STATE CACHE TOO (gl_state_cache.h): the binding, each
   framebuffer's attachments and draw and read buffers from its creation, and the
   completeness the driver last reported for exactly that arrangement. A completeness
   check is a question to the driver, so a framebuffer checked again in the same
   arrangement is answered from what the driver said before. */
static inline void gls_bind_framebuffer(GLenum target, GLuint fb)
{
    (fx_glBindFramebuffer)(target, fb);
    g_glsFramebuffer.known = target == GL_FRAMEBUFFER;
    g_glsFramebuffer.i[0] = (GLint)fb;
}
static inline void gls_gen_framebuffers(GLsizei n, GLuint* ids)
{
    (fx_glGenFramebuffers)(n, ids);
    gls_fbo_context();
    for (GLsizei i = 0; i < n; i++) {
        GlsFboInfo& f = g_glsFbo[ids[i]];
        f.known = true; f.att.clear(); f.draw = f.read = GL_COLOR_ATTACHMENT0;
    }
}
static inline void gls_delete_framebuffers(GLsizei n, const GLuint* ids)
{
    (fx_glDeleteFramebuffers)(n, ids);
    for (GLsizei i = 0; i < n; i++) {
        g_glsFbo.erase(ids[i]);
        if (g_glsFramebuffer.known && (GLuint)g_glsFramebuffer.i[0] == ids[i]) g_glsFramebuffer.i[0] = 0;
    }
}
static inline void gls_framebuffer_texture2d(GLenum target, GLenum att, GLenum textarget, GLuint tex, GLint level)
{
    (fx_glFramebufferTexture2D)(target, att, textarget, tex, level);
    if (target != GL_FRAMEBUFFER || !g_glsFramebuffer.known) { gls_fbo_forget_all(); return; }
    GlsFboInfo* f = gls_fbo_bound_info();
    if (!f) return;
    for (size_t i = 0; i + 3 < f->att.size(); i += 4)
        if (f->att[i] == att) { f->att.erase(f->att.begin() + i, f->att.begin() + i + 4); break; }
    if (tex) { f->att.push_back(att); f->att.push_back(textarget); f->att.push_back(tex); f->att.push_back((GLuint)level); }
}
GLenum gls_check_framebuffer_status(GLenum target, const char* file, int line);
#define fx_glBindFramebuffer(t, f)          gls_bind_framebuffer(t, f)
#define fx_glGenFramebuffers(n, i)          gls_gen_framebuffers(n, i)
#define fx_glDeleteFramebuffers(n, i)       gls_delete_framebuffers(n, i)
#define fx_glFramebufferTexture2D(t, a, x, o, l) gls_framebuffer_texture2d(t, a, x, o, l)
#define fx_glCheckFramebufferStatus(t)      gls_check_framebuffer_status(t, __FILE__, __LINE__)
#define fx_glLinkProgram(p)           fx_link_program(p)
#define fx_glDeleteProgram(p)         fx_delete_program(p)

extern int  fx_gl_ready;      /* 1 = every required entry point resolved */
extern int  fx_gl_tried;
extern int  fx_gl_missing;    /* a REQUIRED entry point came back NULL */
extern char fx_gl_why[256];       /* why not, for the panel and the log */

/* Third argument to fx_proc. FX_REQ means the chain cannot run without this pointer,
   which is every pointer here except the two info-log queries: see the exception at the
   top of the file. Putting the decision on the resolve line is what keeps the readiness
   test honest, because the test is now derived from these flags instead of from a
   separately maintained list that can fall behind the pointers it is meant to cover. */
#define FX_REQ 1
#define FX_OPT 0

void* fx_proc(const char* core, const char* alt, int required);

void fx_gl_extension_dump(void);

int fx_gl_load(void);

/* ---- Programs -------------------------------------------------------------------- */

/* The vertex half is the same for every pass in the chain: a screen-aligned quad that
   passes its texture coordinate through untouched. Written out rather than left to the
   fixed function pipeline because a GLSL program replaces BOTH stages, not one. */
extern const char* FX_VS;

GLuint fx_compile(GLenum kind, const char* src, const char* label);

GLuint fx_program(const char* fs_src, const char* label);

static inline void fx_set1i(GLuint p, const char* n, int v)
{ GLint l = fx_glGetUniformLocation(p, n); if (l >= 0) fx_glUniform1i(l, v); }
static inline void fx_set1f(GLuint p, const char* n, float v)
{ GLint l = fx_glGetUniformLocation(p, n); if (l >= 0) fx_glUniform1f(l, v); }
static inline void fx_set2f(GLuint p, const char* n, float a, float b)
{ GLint l = fx_glGetUniformLocation(p, n); if (l >= 0) fx_glUniform2f(l, a, b); }
static inline void fx_set3f(GLuint p, const char* n, float a, float b, float c)
{ GLint l = fx_glGetUniformLocation(p, n); if (l >= 0) fx_glUniform3f(l, a, b, c); }
static inline void fx_set4fv(GLuint p, const char* n, int count, const float* v)
{ GLint l = fx_glGetUniformLocation(p, n); if (l >= 0) fx_glUniform4fv(l, count, v); }
static inline void fx_setmat(GLuint p, const char* n, const float* m)
{ GLint l = fx_glGetUniformLocation(p, n); if (l >= 0) fx_glUniformMatrix4fv(l, 1, GL_FALSE, m); }

/* A CLOAKING VEHICLE'S SCREEN DOOR, IN THE SHADER (CloakScreen, cnc_eyes.cpp). Under the
   light pass a cloaking vehicle is drawn solid on its share of the screen's pixels: a 4x4
   ordered pattern, the cells whose threshold (turned by the frame's count) is under the
   share. It used to be the fixed-function polygon stipple. That is not a feature every
   driver has in hardware: Mesa's drivers, the VMware virtual GPU among them, emulate it
   by slipping a sampler of their own into whatever fragment program is bound, and after
   the first cloak every building, tree and vehicle drawn later came out black there.
   So the pattern is worked out here, from the pixel's window position, in the programs
   a cloaking vehicle is drawn with. uDoor.x is the number of the sixteen cells that
   show, plus one, and 0 (a uniform's default) turns the door off; uDoor.y is the turn.
   The threshold is the 4x4 Bayer matrix built from the 2x2 one ([0 2; 3 1]) on the low
   and the high bit of each coordinate. */
#define CLOAK_DOOR_GLSL \
    "uniform vec2 uDoor;\n" \
    "float cloakDoorB2(vec2 b){return 2.0*b.x+3.0*b.y-4.0*b.x*b.y;}\n" \
    "bool cloakDoorShut(){\n" \
    "    if(uDoor.x<=0.0)return false;\n" \
    "    vec2 p=mod(floor(gl_FragCoord.xy),4.0);\n" \
    "    vec2 lo=mod(p,2.0),hi=floor(p*0.5);\n" \
    "    float t=4.0*cloakDoorB2(lo)+cloakDoorB2(hi);\n" \
    "    return mod(t+uDoor.y,16.0)>=uDoor.x-1.0;\n" \
    "}\n"

/* ---- Render targets --------------------------------------------------------------
   Colour is RGBA8, deliberately, not a float format. Bloom on an 8-bit buffer is what
   this game's palette wants (nothing in a 1995 sprite or an N64 texture is brighter
   than white) and it costs the chain one whole class of extension checks. If HDR is
   ever wanted, this is the struct that grows a format field. */
/* FX_RT_FLOAT asks for a SIXTEEN BIT FLOAT colour attachment instead of eight bit
   fixed. It is a request and not a demand: `hdr` below records what the driver actually
   gave, because a target that silently came back eight bit while the chain believes it
   is working in high range would clip every highlight and look like a shader bug. */
#define FX_RT_COLOUR 1
#define FX_RT_DEPTH  2
#define FX_RT_FLOAT  4

struct FxRT {
    GLuint fbo, tex, depth;
    int    w, h;
    int    hdr;      /* 1 if the colour attachment really is float */
};

static void fx_rt_free(FxRT* rt)
{
    if (rt->fbo)   { fx_glDeleteFramebuffers(1, &rt->fbo); rt->fbo = 0; }
    if (rt->tex)   { glDeleteTextures(1, &rt->tex); rt->tex = 0; }
    if (rt->depth) { glDeleteTextures(1, &rt->depth); rt->depth = 0; }
    rt->w = rt->h = 0;
    rt->hdr = 0;
}

/* want: bit 0 = a colour attachment, bit 1 = a sampleable depth attachment.
   Returns 0 and frees everything if the driver calls the combination incomplete. */
/* A DRIVER THAT REFUSED A FLOAT TARGET once is not asked again: every later request for
   one is taken as a request for eight bits. Without this a target asked for in float
   came back eight bit, failed the format test below on the next frame and was freed and
   rebuilt, every frame, for every float target the chain keeps, and the frame rate fell
   away with nothing on screen to say why. The chain is correct either way: linear light
   reads the lit target's format and falls back to the gamma pass on its own. */
extern int g_fxFloatRefused;

int fx_rt_init(FxRT* rt, int w, int h, int want, GLint filter);

static inline void fx_rt_bind(const FxRT* rt)
{
    fx_glBindFramebuffer(GL_FRAMEBUFFER, rt->fbo);
    glViewport(0, 0, rt->w, rt->h);
}

/* Set by seen_mask.h round a pass: the quad is drawn only where the target's borrowed depth
   buffer lies behind it. */
extern int g_fxQuadDepthTest;
void fx_fullscreen_quad(void);

/* ---- 4x4 matrix helpers ----------------------------------------------------------
   Column major, the way GL stores them, so a matrix read back with glGetFloatv can be
   handed straight to a uniform. The inverse is the general one (Cramer over the 4x4)
   rather than the fast affine shortcut: the projection matrix is not affine. */
static void fx_mat_mul(const float* a, const float* b, float* out)
{
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++)
            out[c * 4 + r] = a[0 * 4 + r] * b[c * 4 + 0] + a[1 * 4 + r] * b[c * 4 + 1] +
                             a[2 * 4 + r] * b[c * 4 + 2] + a[3 * 4 + r] * b[c * 4 + 3];
}

int fx_mat_invert(const float* m, float* inv);

#endif /* OPENCNC3D_FX_GL_H */
