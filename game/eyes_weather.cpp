/* eyes_weather.cpp -- rain, snow, fog, sky and bounced light.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- rain_mod.h ---------- */

GLuint g_rainProg = 0;
int    g_rainProgTried = 0;
int    g_rainLogged = -1;

/* THE VERTEX SHADER PLACES THE RAIN. gl_Vertex carries three seeds in [0,1) and a
   fourth in w; gl_MultiTexCoord0 is the corner: x across the streak (-1 or 1), y along
   it (0 at the drop, 1 at the tail). uFall is the unit direction a drop travels,
   already carrying the wind's slant, and uRight is the camera's own right vector so the
   quad faces the viewer across its width. The drop's ground point sits on the lattice;
   its height is a phase of the fall that the clock advances, so it falls, lands and is
   back at the top with the same seed. */
const char* RAIN_VS =
    "#version 120\n"
    "uniform vec3 uRight; uniform vec3 uFall; uniform vec2 uCentre; uniform float uPeriod;\n"
    "uniform float uHeight; uniform float uTime; uniform float uSpeed; uniform float uLen; uniform float uWidth;\n"
    "uniform vec3 uCamPos; uniform float uNear; uniform vec4 uRect;\n"
    "varying vec2 vUV; varying float vFade;\n"
    "void main() {\n"
    "    vec4 s = gl_Vertex;\n"
    "    vec2 c = gl_MultiTexCoord0.xy;\n"
    /* the copy of this streak nearest the view's centre: floor(...+0.5) is a round */
    "    vec2 base = s.xz * uPeriod;\n"
    "    vec2 gp = base + floor((uCentre - base) / uPeriod + 0.5) * uPeriod;\n"
    /* THE MAP'S EDGE. Beyond the play rectangle there is no ground, only the clear
       colour, and the outermost ring of cells is shroud that nothing lifts: rain
       drawn out there hangs over a black void. So the rain fades out over the last
       cell and a half inside the rectangle, the way every object stops at its edge. */
    "    float edge = min(min(gp.x - uRect.x, uRect.z - gp.x), min(gp.y - uRect.y, uRect.w - gp.y));\n"
    "    float inMap = smoothstep(0.0, 1.5, edge);\n"
    /* one of four speeds, so the sheet does not march and the clock can fold */
    "    float sp = uSpeed * (0.8 + 0.2 * floor(s.w * 4.0));\n"
    "    float ph = fract(s.y + uTime * sp / uHeight);\n"
    "    float y = uHeight * (1.0 - ph);\n"
    /* back up the fall line from the ground point to that height */
    "    vec3 head = vec3(gp.x, 0.0, gp.y) - uFall * (y / max(-uFall.y, 0.2));\n"
    "    vec3 pos = head - uFall * (c.y * uLen) + uRight * (c.x * uWidth);\n"
    "    vUV = c;\n"
    /* fade in over the top of the volume (the respawn) and out close to the eye, where
       one quad would otherwise cross half the screen */
    "    float d = length(head - uCamPos);\n"
    "    vFade = smoothstep(0.0, 0.10, ph) * smoothstep(uNear, uNear * 2.5, d) * inMap;\n"
    "    gl_Position = gl_ModelViewProjectionMatrix * vec4(pos, 1.0);\n"
    "}\n";

const char* RAIN_FS =
    "#version 120\n"
    "varying vec2 vUV; varying float vFade; uniform vec4 uColor;\n"
    "void main() {\n"
    "    float w = 1.0 - vUV.x * vUV.x;\n"
    "    float l = 1.0 - vUV.y;\n"
    "    gl_FragColor = vec4(uColor.rgb, uColor.a * w * w * l * vFade);\n"
    "}\n";

GLuint rain_link(const char* vs_src, const char* fs_src, const char* label)
{
    if (!fx_gl_ready) return 0;
    GLuint vs = fx_compile(GL_VERTEX_SHADER, vs_src, label);
    if (!vs) return 0;
    GLuint fs = fx_compile(GL_FRAGMENT_SHADER, fs_src, label);
    if (!fs) { fx_glDeleteShader(vs); return 0; }
    GLuint p = fx_glCreateProgram();
    fx_glAttachShader(p, vs);
    fx_glAttachShader(p, fs);
    fx_glLinkProgram(p);
    GLint ok = 0;
    fx_glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048]; GLsizei n = 0;
        if (fx_glGetProgramInfoLog) fx_glGetProgramInfoLog(p, (GLsizei)sizeof log, &n, log);
        log[n < (GLsizei)sizeof log ? n : (GLsizei)sizeof log - 1] = 0;
        fprintf(stderr, "RAIN|program|%s FAILED TO LINK\n%s\n", label, log);
        fx_glDeleteProgram(p);
        p = 0;
    }
    fx_glDeleteShader(vs);
    fx_glDeleteShader(fs);
    return p;
}

/* The lattice, built once. A fixed LCG rather than rand(): the seeds must be the same
   on every machine and every run, and rand() promises neither. */
void rain_boot(void)
{
    if (!g_rainVerts.empty()) return;
    g_rainVerts.resize((size_t)RAIN_MAX_STREAKS * 4 * 4);
    g_rainCorners.resize((size_t)RAIN_MAX_STREAKS * 4 * 2);
    unsigned lcg = 0x2545F491u;
    static const float cx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
    static const float cy[4] = {  0.0f, 0.0f, 1.0f,  1.0f };
    for (int i = 0; i < RAIN_MAX_STREAKS; i++) {
        float s[4];
        for (int k = 0; k < 4; k++) {
            lcg = lcg * 1664525u + 1013904223u;
            s[k] = (float)(lcg >> 8) * (1.0f / 16777216.0f);
        }
        for (int v = 0; v < 4; v++) {
            float* p = &g_rainVerts[((size_t)i * 4 + v) * 4];
            p[0] = s[0]; p[1] = s[1]; p[2] = s[2]; p[3] = s[3];
            float* c = &g_rainCorners[((size_t)i * 4 + v) * 2];
            c[0] = cx[v]; c[1] = cy[v];
        }
    }
}

/* Called from draw_frame after the combat effects and before the shroud blanket, in
   the world's own projection. Draws nothing unless the rain is live. */
void rain_streaks_draw(void)
{
    const int live = rain_live() && g_fx.rain_streaks > 0.0f;
    if (g_rainLogged != live) {
        g_rainLogged = live;
        fprintf(stderr, "RAIN|%s|amount=%.2f|streaks=%.2f|wet=%.2f\n",
                live ? "on" : "off", g_fx.rain_amount, g_fx.rain_streaks, rain_wetness());
    }
    if (!live) return;
    if (!g_rainProg && !g_rainProgTried) {
        g_rainProgTried = 1;
        g_rainProg = rain_link(RAIN_VS, RAIN_FS, "rain");
    }
    if (!g_rainProg) return;
    rain_boot();

    /* how many of the lattice: the amount times the streak dial, on a square law so
       the bottom of the dial is a drizzle rather than a thin downpour */
    float dens = g_fx.rain_amount * g_fx.rain_streaks;
    if (dens > 1.0f) dens = 1.0f;
    int n = (int)((float)RAIN_MAX_STREAKS * dens * dens + 0.5f);
    if (n < 1) return;
    if (n > RAIN_MAX_STREAKS) n = RAIN_MAX_STREAKS;

    /* the volume: the visible ground rectangle plus the slant's reach, and never so
       small that the lattice period shows */
    const float vw = g_viewX1 - g_viewX0, vh = g_viewZ1 - g_viewZ0;
    const float height = g_fx.rain_height > 0.5f ? g_fx.rain_height : 0.5f;
    const float slant = g_fx.rain_slant;
    float period = (vw > vh ? vw : vh) * 1.30f + 2.0f * height * slant + 2.0f;
    if (period < 8.0f) period = 8.0f;
    const float cx = 0.5f * (g_viewX0 + g_viewX1), cz = 0.5f * (g_viewZ0 + g_viewZ1);
    /* the wind: a compass bearing, read the same way the clouds and the current are */
    const float rad = g_fx.rain_wind * (3.14159265358979f / 180.0f);
    float fx_ = sinf(rad) * slant, fy = -1.0f, fz = -cosf(rad) * slant;
    const float fl = sqrtf(fx_ * fx_ + fy * fy + fz * fz);
    fx_ /= fl; fy /= fl; fz /= fl;

    fx_glUseProgram(g_rainProg);
    fx_set3f(g_rainProg, "uRight", g_bbRight[0], g_bbRight[1], g_bbRight[2]);
    fx_set3f(g_rainProg, "uFall", fx_, fy, fz);
    fx_set2f(g_rainProg, "uCentre", cx, cz);
    fx_set1f(g_rainProg, "uPeriod", period);
    fx_set1f(g_rainProg, "uHeight", height);
    fx_set1f(g_rainProg, "uTime", rain_time_streaks());
    fx_set1f(g_rainProg, "uSpeed", g_fx.rain_speed);
    fx_set1f(g_rainProg, "uLen", g_fx.rain_len);
    fx_set1f(g_rainProg, "uWidth", g_fx.rain_width);
    fx_set3f(g_rainProg, "uCamPos", g_fxCamPos[0], g_fxCamPos[1], g_fxCamPos[2]);
    fx_set1f(g_rainProg, "uNear", 1.5f);
    {
        /* the play rectangle inset by its rim ring, which is always shroud */
        GLint l = fx_glGetUniformLocation(g_rainProg, "uRect");
        if (l >= 0) fx_glUniform4f(l, (float)(g_mapX + 1), (float)(g_mapY + 1),
                                   (float)(g_mapX + g_mapW - 1), (float)(g_mapY + g_mapH - 1));
    }
    {
        /* a cool, pale grey: rain against this camera's ground reads as light, not
           white; the alpha is the streak dial's, capped so a heavy fall thickens by
           count rather than by paint */
        float a = 0.30f * g_fx.rain_streaks;
        if (a > 0.45f) a = 0.45f;
        GLint l = fx_glGetUniformLocation(g_rainProg, "uColor");
        if (l >= 0) fx_glUniform4f(l, 0.78f, 0.83f, 0.92f, a);
    }

    glDisable(GL_TEXTURE_2D);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glVertexPointer(4, GL_FLOAT, 0, &g_rainVerts[0]);
    glTexCoordPointer(2, GL_FLOAT, 0, &g_rainCorners[0]);
    glDrawArrays(GL_QUADS, 0, n * 4);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);

    fx_glUseProgram(0);
    /* exactly the state the effects pass left: depth writes on, blend off, white */
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

GLuint g_rainSplashProg = 0;
int    g_rainSplashTried = 0;
int    g_rainSplashVTex = -1;

const char* SPLASH_VS_BODY =
    "uniform vec3 uRight; uniform vec3 uUp; uniform sampler2D uCloud;\n"
    "uniform float uPuddleInv; uniform float uPuddle; uniform float uPuddleEdge;\n"
    "uniform float uPuddleIn;\n"
    "uniform sampler2D uWater; uniform int uWaterOn; uniform vec2 uWaterScale;\n"
    "uniform float uTime; uniform float uRate; uniform float uSize;\n"
    "uniform vec3 uCamPos; uniform float uNear;\n"
    "varying vec2 vUV; varying float vFade;\n"
    "void main() {\n"
    "    vec3 base = gl_Vertex.xyz;\n"
    "    vec2 c = gl_MultiTexCoord0.xy;\n"
    "    vUV = c;\n"
    /* THE OPEN SEA IS NOT A PUDDLE. The slope test passes over water, because the seabed
       under it is flat, and the noise does not care what it lies over: the first cut
       stood crowns all across the bay. The sea has its own rain, drops pressed into the
       wave field and rings on the surface, so a land crown out there is the same weather
       drawn twice. The field that says where the water is is the one the light pass
       masks the wet term with, asked here at the same point. */
    "    if (uWaterOn == 1 &&\n"
    "        texture2DLod(uWater, base.xz * uWaterScale, 0.0).a > 0.35)\n"
    "        { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); vFade = 0.0; return; }\n"
    /* the shared rule, at level 0 because a vertex fetch has no derivative to pick one */
    "    float n1 = texture2DLod(uCloud, rn_puddle_uv1(base.xz, uPuddleInv), 0.0).r;\n"
    "    float n2 = texture2DLod(uCloud, rn_puddle_uv2(base.xz, uPuddleInv), 0.0).r;\n"
    /* A CROWN GOES WELL INSIDE A PUDDLE, NOT ON ITS RIM. The light pass draws water
       wherever the mask clears its threshold, and that threshold is nearly a step, so a
       crown keyed on the same number stands as often on the rim as in the middle, and a
       rim pixel is half dry ground. Asking for a coverage a margin STRICTER than the
       shading uses keeps the crowns in water the eye can see. The rule itself is still
       the shared one; only the threshold handed to it moves. */
    "    float cover = rn_puddle_cover(rn_puddle_mask(n1, n2),\n"
    "                                  max(uPuddle - uPuddleIn, 0.0), uPuddleEdge);\n"
    /* the crown rises fast and settles back: a square root in, linear out */
    "    float ph = fract(gl_Vertex.w + uTime * uRate);\n"
    "    float d = length(base - uCamPos);\n"
    "    vFade = (1.0 - ph) * smoothstep(0.45, 0.90, cover) * smoothstep(uNear, uNear * 2.0, d);\n"
    "    if (vFade <= 0.002) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }\n"
    "    float s = uSize * sqrt(ph);\n"
    "    vec3 pos = base + uRight * (c.x * s * 0.62) + uUp * (c.y * s);\n"
    "    gl_Position = gl_ModelViewProjectionMatrix * vec4(pos, 1.0);\n"
    "}\n";

/* The crown itself: a wall that leans outward as it rises, and a bright bead where it
   meets the water. The first cut drew both as hairlines and read as nothing at all at
   this camera, so both are wider than the physics wants. */
const char* SPLASH_FS =
    "#version 120\n"
    "varying vec2 vUV; varying float vFade; uniform vec4 uColor;\n"
    "void main() {\n"
    "    float x = abs(vUV.x), y = clamp(vUV.y, 0.0, 1.0);\n"
    "    float w = (x - y * 0.85) * 3.2;\n"
    "    float arm = exp(-w * w) * (1.0 - y * 0.70);\n"
    "    float bead = exp(-x * x * 6.0) * (1.0 - smoothstep(0.0, 0.42, y));\n"
    "    float a = clamp(arm * 0.85 + bead, 0.0, 1.0) * vFade;\n"
    "    gl_FragColor = vec4(uColor.rgb, uColor.a * a);\n"
    "}\n";

void rain_splash_boot(void)
{
    if (!g_rainSplashC.empty()) return;
    g_rainSplashC.resize((size_t)RAIN_MAX_SPLASH * 4 * 2);
    g_rainSplashV.resize((size_t)RAIN_MAX_SPLASH * 4 * 4);
    static const float cx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
    static const float cy[4] = {  0.0f, 0.0f, 1.0f,  1.0f };
    for (int i = 0; i < RAIN_MAX_SPLASH; i++)
        for (int v = 0; v < 4; v++) {
            float* c = &g_rainSplashC[((size_t)i * 4 + v) * 2];
            c[0] = cx[v]; c[1] = cy[v];
        }
}

/* Called from draw_frame straight after the streaks, in the world's own projection. */
void rain_splash_draw(void)
{
    if (!rain_live() || g_fx.rain_splash <= 0.0f || g_fx.rain_puddle <= 0.0f) return;
    if (!g_fxCloudTex) return;               /* the puddle noise IS the cloud deck's   */
    if (g_rainSplashVTex < 0) {
        GLint u = 0;
        glGetIntegerv(GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS, &u);
        g_rainSplashVTex = (int)u;
        if (g_rainSplashVTex <= 0)
            fprintf(stderr, "RAIN|splash|this GL has no vertex texture units; no splashes\n");
    }
    if (g_rainSplashVTex <= 0) return;
    if (!g_rainSplashProg && !g_rainSplashTried) {
        g_rainSplashTried = 1;
        char* vs = rain_glsl_source(SPLASH_VS_BODY);
        if (vs) { g_rainSplashProg = rain_link(vs, SPLASH_FS, "splash"); free(vs); }
    }
    if (!g_rainSplashProg) return;
    rain_splash_boot();

    float dens = g_fx.rain_amount * g_fx.rain_splash;
    if (dens > 1.0f) dens = 1.0f;
    int want = (int)((float)RAIN_MAX_SPLASH * dens * dens + 0.5f);
    if (want < 1) return;
    if (want > RAIN_MAX_SPLASH) want = RAIN_MAX_SPLASH;

    /* the same lattice the streaks stand on, so the two agree about where the rain is */
    const float vw = g_viewX1 - g_viewX0, vh = g_viewZ1 - g_viewZ0;
    float period = (vw > vh ? vw : vh) * 1.20f + 2.0f;
    if (period < 8.0f) period = 8.0f;
    const float ccx = 0.5f * (g_viewX0 + g_viewX1), ccz = 0.5f * (g_viewZ0 + g_viewZ1);
    const float rx0 = (float)(g_mapX + 1), rz0 = (float)(g_mapY + 1);
    const float rx1 = (float)(g_mapX + g_mapW - 1), rz1 = (float)(g_mapY + g_mapH - 1);
    const float flat = g_fx.rain_puddle_flat < 0.998f ? g_fx.rain_puddle_flat : 0.998f;

    int n = 0;
    for (int i = 0; i < want; i++) {
        const float bx = rain_splash_hash((unsigned)i, 1u) * period;
        const float bz = rain_splash_hash((unsigned)i, 2u) * period;
        const float gx = bx + floorf((ccx - bx) / period + 0.5f) * period;
        const float gz = bz + floorf((ccz - bz) / period + 0.5f) * period;
        if (gx < rx0 || gx > rx1 || gz < rz0 || gz > rz1) continue;
        /* THE SAME NORMAL THE LIGHT PASS SEES, not a plausible one. A central difference
           of terrain_y was tried and straddles cell boundaries, so it answered a
           different question from the one the shader asks. terrain_corner_normal is what
           the ground-normal target rasterises, the target is Gouraud, so the four corners
           are blended the same way and the result normalised the same way. */
        const int   cx = (int)gx, cz = (int)gz;
        const float fx = gx - (float)cx, fz = gz - (float)cz;
        float n00[3], n10[3], n01[3], n11[3], nn[3];
        terrain_corner_normal(cx,     cz,     n00);
        terrain_corner_normal(cx + 1, cz,     n10);
        terrain_corner_normal(cx,     cz + 1, n01);
        terrain_corner_normal(cx + 1, cz + 1, n11);
        for (int k = 0; k < 3; k++)
            nn[k] = (n00[k] * (1.0f - fx) + n10[k] * fx) * (1.0f - fz)
                  + (n01[k] * (1.0f - fx) + n11[k] * fx) * fz;
        const float nl = sqrtf(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]);
        if (nl < 1e-4f || nn[1] / nl < flat) continue;
        const float y = terrain_y(gx, gz);
        const float seed = rain_splash_hash((unsigned)i, 3u);
        for (int v = 0; v < 4; v++) {
            float* p = &g_rainSplashV[((size_t)n * 4 + v) * 4];
            p[0] = gx; p[1] = y; p[2] = gz; p[3] = seed;
        }
        n++;
    }
    if (n < 1) return;

    fx_glUseProgram(g_rainSplashProg);
    fx_set3f(g_rainSplashProg, "uRight", g_bbRight[0], g_bbRight[1], g_bbRight[2]);
    fx_set3f(g_rainSplashProg, "uUp", g_bbUp[0], g_bbUp[1], g_bbUp[2]);
    fx_set3f(g_rainSplashProg, "uCamPos", g_fxCamPos[0], g_fxCamPos[1], g_fxCamPos[2]);
    fx_set1f(g_rainSplashProg, "uNear", 1.5f);
    fx_set1f(g_rainSplashProg, "uTime", rain_time_splash());
    fx_set1f(g_rainSplashProg, "uRate", g_fx.rain_splash_rate);
    fx_set1f(g_rainSplashProg, "uSize", g_fx.rain_splash_size);
    /* the same clamps the light pass puts on the same dials, so the two cannot part
       company at the bottom of a slider */
    fx_set1f(g_rainSplashProg, "uPuddleInv",
             1.0f / (g_fx.rain_puddle_size > 1.0f ? g_fx.rain_puddle_size : 1.0f));
    fx_set1f(g_rainSplashProg, "uPuddle", g_fx.rain_puddle);
    fx_set1f(g_rainSplashProg, "uPuddleEdge",
             g_fx.rain_puddle_edge > 0.002f ? g_fx.rain_puddle_edge : 0.002f);
    fx_set1f(g_rainSplashProg, "uPuddleIn", 0.10f);
    fx_set1i(g_rainSplashProg, "uCloud", 0);
    {
        const int wOn = (g_waterFieldTex && g_gridW > 0 && g_gridH > 0 && water_fx_wanted()
                         && !strcmp(g_waterFieldScen, g_pack.scen)) ? 1 : 0;
        fx_set1i(g_rainSplashProg, "uWater", 1);
        fx_set1i(g_rainSplashProg, "uWaterOn", wOn);
        fx_set2f(g_rainSplashProg, "uWaterScale", g_gridW > 0 ? 1.0f / (float)g_gridW : 0.0f,
                                                  g_gridH > 0 ? 1.0f / (float)g_gridH : 0.0f);
        glActiveTexture(GL_TEXTURE1);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, wOn ? g_waterFieldTex : 0);
        glActiveTexture(GL_TEXTURE0);
    }
    {
        /* the streaks' pale cool grey, brighter: a crown catches more of the sky than a
           falling drop does, and it has to read at a quarter of a cell across */
        float a = 0.85f * g_fx.rain_splash;
        if (a > 0.95f) a = 0.95f;
        GLint l = fx_glGetUniformLocation(g_rainSplashProg, "uColor");
        if (l >= 0) fx_glUniform4f(l, 0.86f, 0.90f, 0.96f, a);
    }

    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_fxCloudTex);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glVertexPointer(4, GL_FLOAT, 0, &g_rainSplashV[0]);
    glTexCoordPointer(2, GL_FLOAT, 0, &g_rainSplashC[0]);
    glDrawArrays(GL_QUADS, 0, n * 4);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);

    fx_glUseProgram(0);
    /* EXACTLY THE STATE THIS FOUND, and texturing is part of the state. The streaks run
       immediately before and leave unit 0 with GL_TEXTURE_2D DISABLED; this pass enables
       it to read the puddle noise and has to put it back, or every untextured draw after
       it -- the shroud, the bar, the HUD plates -- samples whatever is bound instead of
       taking its vertex colour. Leaving an enable behind is the kind of fault that shows
       up somewhere else entirely and gets blamed on whatever drew there. */
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, 0); glDisable(GL_TEXTURE_2D);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, 0); glDisable(GL_TEXTURE_2D);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

/* ---- the wet look: what the light pass is told --------------------------------------
   Forward-declared in fx_post.h and called with the light program bound, after its own
   uniforms. Zero everywhere when the rain is off, so the shader's rain block is a
   uniform branch that costs nothing. */
void rain_light_uniforms(GLuint prog)
{
    const float wet = rain_wetness();
    fx_set1f(prog, "uRainWet", wet);
    fx_set1f(prog, "uRainDark", wet > 0.0f ? g_fx.rain_dark : 0.0f);
    fx_set1f(prog, "uRainGloss", g_fx.rain_gloss > 1.0f ? g_fx.rain_gloss : 1.0f);
    fx_set1f(prog, "uRainSpec", wet > 0.0f ? g_fx.rain_spec : 0.0f);
    fx_set1f(prog, "uRainRipple", wet > 0.0f ? g_fx.rain_ripple : 0.0f);
    fx_set1f(prog, "uRainRippleScale", g_fx.rain_ripple_scale > 0.5f ? g_fx.rain_ripple_scale : 0.5f);
    fx_set1f(prog, "uRainRippleRate", g_fx.rain_ripple_rate);
    /* the puddle mask reads the cloud deck's noise; no deck, no puddles */
    fx_set1f(prog, "uRainPuddle", (wet > 0.0f && g_fxCloudTex) ? g_fx.rain_puddle * wet : 0.0f);
    fx_set1f(prog, "uRainHaze", rain_live() ? g_fx.rain_haze * g_fx.rain_amount : 0.0f);
    {
        /* THE HAZE STARTS AT THE GROUND THE CAMERA LOOKS AT. A fog from the eye out
           washed the whole frame one even grey, because from this rig the nearest
           ground and the farthest are within a few cells of each other; measured
           from a little short of the look-at point it is clear in the middle of the
           view and greys toward the far edge, which is what distance looks like. */
        const float ty = terrain_y(g_camX, g_camZ);
        const float dx = g_fxCamPos[0] - g_camX, dy = g_fxCamPos[1] - ty, dz = g_fxCamPos[2] - g_camZ;
        fx_set1f(prog, "uRainHazeNear", 0.85f * sqrtf(dx * dx + dy * dy + dz * dz));
    }
    fx_set1f(prog, "uRainOvercast", rain_overcast());
    fx_set1f(prog, "uRainTime", rain_time_ripple());
    /* the sky a wet surface mirrors: an overcast grey-blue, not the clear sky's cobalt */
    fx_set3f(prog, "uRainSky", 0.62f, 0.66f, 0.72f);
    /* the rings' count and contrast, the sheen, and the puddles' pattern scale */
    fx_set1f(prog, "uRainRippleDensity", g_fx.rain_ripple_density);
    fx_set1f(prog, "uRainRippleShade", g_fx.rain_ripple_shade);
    fx_set1f(prog, "uRainSheen", wet > 0.0f ? g_fx.rain_sheen : 0.0f);
    fx_set1f(prog, "uRainPuddleInv", 1.0f / (g_fx.rain_puddle_size > 1.0f ? g_fx.rain_puddle_size : 1.0f));
    /* THE DERIVED RELIEF. There is no normal map anywhere in this game's data, so the
       light pass reads the art's own painted shading back as a height field; these two
       say how hard, on the ground and on everything standing on it. */
    fx_set1f(prog, "uRainRelief", wet > 0.0f ? g_fx.rain_relief : 0.0f);
    fx_set1f(prog, "uRainReliefBody", wet > 0.0f ? g_fx.rain_relief_body : 0.0f);
    fx_set1f(prog, "uRainPuddleMirror", g_fx.rain_puddle_mirror);
    fx_set1f(prog, "uRainPuddleEdge", g_fx.rain_puddle_edge > 0.002f ? g_fx.rain_puddle_edge : 0.002f);
    fx_set1f(prog, "uRainPuddleFlat", g_fx.rain_puddle_flat < 0.998f ? g_fx.rain_puddle_flat : 0.998f);
    /* the reflection march runs only where there is a puddle to put it in */
    fx_set1f(prog, "uRainPuddleSSR", (wet > 0.0f && g_fx.rain_puddle > 0.0f) ? g_fx.rain_puddle_ssr : 0.0f);
    /* THE GROUND FOG. An eight-step march through the cloud deck's own noise, read as
       a two-octave field drifting on the wind. Each octave's drift is a phase in tile
       periods folded to [0,1) host-side, the cloud drift's own fold, so a long session
       cannot coarsen it; the shader slides the pattern along the wind frame's x axis,
       where a whole period is exactly one repeat of the mask. The fog has its base at
       the map's mainland level (the terrain's zero) and thins upward, so hills stand
       out of it and the sea sits deeper in it. */
    {
        const int live = rain_live();
        const float fog = live ? g_fx.rain_fog * g_fx.rain_amount : 0.0f;
        const float scale = g_fx.rain_fog_scale > 1.0f ? g_fx.rain_fog_scale : 1.0f;
        const float rad = g_fx.rain_wind * (3.14159265358979f / 180.0f);
        fx_set1f(prog, "uRainFog", fog);
        fx_set1f(prog, "uRainFogHeight", g_fx.rain_fog_height > 0.1f ? g_fx.rain_fog_height : 0.1f);
        fx_set1f(prog, "uRainFogBase", 0.0f);
        fx_set1f(prog, "uRainFogInvScale", 1.0f / scale);
        fx_set1f(prog, "uRainFogDetail", g_fx.rain_fog_detail);
        fx_set2f(prog, "uRainFogDir", sinf(rad), -cosf(rad));
        fx_set1f(prog, "uRainFogDrift1", fmodf(g_fx.rain_fog_speed * g_fxTime / scale, 1.0f));
        fx_set1f(prog, "uRainFogDrift2", fmodf(g_fx.rain_fog_speed * 1.6f * 2.7f * g_fxTime / scale, 1.0f));
    }
}

void rain_light_bind(GLuint prog)
{
    /* AND IT MUST BE THIS MAP'S FIELD. Nothing rebuilds or frees the shore field
       except the sea's own draw, which does not run when the Water Shader row is off
       or when the pack carries no water tiles, so the texture left standing is the
       previous mission's coastline. Bound unchecked it stamps that coastline across
       the new map, switching the wet term off along a shore that is not there. */
    const int on = (rain_wetness() > 0.0f && g_waterFieldTex && g_gridW > 0 && g_gridH > 0
                    && water_fx_wanted()
                    && !strcmp(g_waterFieldScen, g_pack.scen)) ? 1 : 0;
    fx_set1i(prog, "uRainWater", RAIN_WATER_UNIT);
    fx_set1i(prog, "uRainWaterOn", on);
    fx_set2f(prog, "uRainWaterScale", g_gridW > 0 ? 1.0f / (float)g_gridW : 0.0f,
                                       g_gridH > 0 ? 1.0f / (float)g_gridH : 0.0f);
    glActiveTexture(GL_TEXTURE0 + RAIN_WATER_UNIT);
    glBindTexture(GL_TEXTURE_2D, on ? g_waterFieldTex : 0);
    glActiveTexture(GL_TEXTURE0);
}

/* ---- the water: what the wave field and the surface are told ------------------------
   Forward-declared in water_mod.h. The step counter is the seed: a different scatter
   of drops every step, the same scatter on every run. */
void rain_wave_uniforms(GLuint prog, int step)
{
    const int live = rain_live();
    /* per-texel probability a drop lands this step; the field is 12 texels a cell */
    const float p = live ? g_fx.rain_drops * g_fx.rain_amount * 0.004f : 0.0f;
    fx_set1f(prog, "uRainP", p);
    fx_set1f(prog, "uRainF", live ? g_fx.rain_drop_force : 0.0f);
    fx_set1f(prog, "uRainSeed", (float)(step % 4096));
}

void rain_water_uniforms(GLuint prog)
{
    const int live = rain_live();
    const float amount = live ? g_fx.rain_amount : 0.0f;
    fx_set1f(prog, "uRainRipple", live ? g_fx.rain_ripple * amount * g_fx.rain_water_ripple : 0.0f);
    fx_set1f(prog, "uRainRippleScale", g_fx.rain_ripple_scale > 0.5f ? g_fx.rain_ripple_scale : 0.5f);
    fx_set1f(prog, "uRainRippleRate", g_fx.rain_ripple_rate);
    fx_set1f(prog, "uRainRippleDensity", g_fx.rain_ripple_density);
    fx_set1f(prog, "uRainTime", rain_time_ripple());
    /* the wave field's amplitude window: a drop's ring is far smaller than a hull's
       trough, so under rain the window opens (1 is the dry window, 0.3 lets rings in) */
    fx_set1f(prog, "uRainLive", live && g_fx.rain_drops > 0.0f ? 1.0f - 0.5f * amount : 1.0f);
    fx_set1f(prog, "uRainOvercast", rain_overcast());
    fx_set1f(prog, "uRainSea", live ? g_fx.rain_sea : 0.0f);
    fx_set3f(prog, "uRainSky", 0.62f, 0.66f, 0.72f);
}

/* ---------- atmosphere_mod.h ---------- */

GLuint g_airProgram = 0, g_airComposite = 0, g_airVisibility = 0;
int g_airTried = 0, g_airVisW = 0, g_airVisH = 0;
GLuint g_shaftProgram = 0, g_shaftComposite = 0;
int g_shaftTried = 0;
FxRT g_airVolume, g_airResult;

void atmosphere_shutdown(void)
{
    fx_rt_free(&g_airVolume); fx_rt_free(&g_airResult);
    /* The two programs are kept for the life of the process, and so is g_airTried:
       rebuilt every mission they leaked in the driver like the chain's (fx_shutdown). */
    if (g_airVisibility) glDeleteTextures(1, &g_airVisibility);
    g_airVisibility = 0;
    g_airVisW = g_airVisH = 0;
}

GLuint atmosphere_program(const char* head, const char* body, const char* name,
                                 const char* extra)
{
    const size_t n = strlen(head) + strlen(FX_COMMON) + strlen(extra) + strlen(body) + 1;
    char* src = (char*)malloc(n);
    if (!src) return 0;
    strcpy(src, head); strcat(src, FX_COMMON); strcat(src, extra); strcat(src, body);
    GLuint p = fx_program(src, name);
    free(src);
    return p;
}

ShaftHaze shafts_theater_haze(void)
{
    const char* t = g_pack.theater;
    if (strstr(t, "DESERT") || strstr(t, "SAND")) { ShaftHaze h = { 0.050f, 1.2f }; return h; }
    if (strstr(t, "SNOW"))                        { ShaftHaze h = { 0.080f, 1.2f }; return h; }
    if (strstr(t, "WINTER"))                      { ShaftHaze h = { 0.050f, 1.2f }; return h; }
    ShaftHaze h = { 0.050f, 1.2f };
    return h;
}

void shafts_uniforms(GLuint prog, const ShaftHaze& haze)
{
    fx_set1i(prog, "uShaftShadow", 4);
    fx_set1i(prog, "uShaftTerrainShadow", 5);
    fx_set1i(prog, "uShaftCloud", 6);
    fx_setmat(prog, "uShaftSunVP", g_fxSunVP);
    fx_set3f(prog, "uShaftSunDir", g_fxSunDir[0], g_fxSunDir[1], g_fxSunDir[2]);
    fx_set1i(prog, "uShaftShadowOn", 1);
    fx_set1i(prog, "uShaftTerrainOn", g_fxTerrainShadowLive);
    fx_set1f(prog, "uShaftTerrainStrength", fx_terrain_shadow_strength());
    /* The surfaces' bias, cells over the map's depth span, and no slope term: a point
       in the air has no face to be edge-on with. */
    fx_set1f(prog, "uShaftBias", g_fx.shadow_bias / (g_fxSunSpan > 0.001f ? g_fxSunSpan : 1.0f));
    fx_set1f(prog, "uShaftStrength", fx_clampf(g_fx.shafts_strength, 0.0f, 1.0f));
    /* The lobe's normaliser: the value of numerator that makes the lobe average 1 over
       a 5x5 grid of rays across the view, each unprojected from the near to the far
       plane through the same inverse the shader's fx_world uses (column major). With
       it the dial moves where the air's shadows are deeper, not how deep they are on
       average. */
    const float g = fx_clampf(g_fx.shafts_phase, 0.0f, 0.9f);
    const float* M = g_fxInvVP;
    double lobe = 0.0; int rays = 0;
    for (int gy = 0; gy < 5; gy++) for (int gx = 0; gx < 5; gx++) {
        const float x = -0.8f + 0.4f*(float)gx, y = -0.8f + 0.4f*(float)gy;
        float ends[2][3];
        for (int e = 0; e < 2; e++) {
            const float z = e ? 1.0f : -1.0f;
            const float w = M[3]*x + M[7]*y + M[11]*z + M[15];
            for (int i = 0; i < 3; i++)
                ends[e][i] = (M[i]*x + M[i+4]*y + M[i+8]*z + M[i+12]) / (fabsf(w) > 1e-8f ? w : 1e-8f);
        }
        const float rd[3] = { ends[1][0]-ends[0][0], ends[1][1]-ends[0][1], ends[1][2]-ends[0][2] };
        const float rl = sqrtf(rd[0]*rd[0] + rd[1]*rd[1] + rd[2]*rd[2]);
        if (rl <= 1e-6f) continue;
        const float c = -(g_fxSunDir[0]*rd[0] + g_fxSunDir[1]*rd[1] + g_fxSunDir[2]*rd[2]) / rl;
        lobe += pow(fmax(1.0 + g*g - 2.0*g*c, 1e-4), -1.5);
        rays++;
    }
    const float phase0 = rays ? (float)pow(lobe / rays, -1.0/1.5) : 1.0f;
    fx_set1f(prog, "uShaftG", g);
    fx_set1f(prog, "uShaftPhase0", phase0);
    /* The cloud deck, in the form the light pass hands it to the surfaces, with its
       strength scaled by shafts_clouds: the deck darkens the air over whole screens
       at once, offset from its ground shadow by the air's height, which reads as
       patchy dimming long before it reads as a shadow. */
    const int clOn = (g_fx.cloud_on && g_fxCloudTex && g_fx.shafts_clouds > 0.0f) ? 1 : 0;
    const float clScale = g_fx.cloud_scale > 1.0f ? g_fx.cloud_scale : 1.0f;
    const float clRad = g_fx.cloud_rot * (3.14159265358979f / 180.0f);
    fx_set1i(prog, "uShaftCloudOn", clOn);
    fx_set1f(prog, "uShaftCStrength", g_fx.cloud_strength * fx_clampf(g_fx.shafts_clouds, 0.0f, 1.0f));
    fx_set1f(prog, "uShaftCEdge", 1.0f - fx_clampf(g_fx.cloud_cover, 0.0f, 1.0f));
    fx_set1f(prog, "uShaftCWidth", 0.40f - 0.39f * fx_clampf(g_fx.cloud_sharp, 0.0f, 1.0f));
    fx_set1f(prog, "uShaftCInvScale", 1.0f / clScale);
    fx_set1f(prog, "uShaftCHeight", g_fx.cloud_height);
    fx_set2f(prog, "uShaftCDir", sinf(clRad), -cosf(clRad));
    fx_set1f(prog, "uShaftCDrift", fmodf(g_fx.cloud_speed * g_fxTime / clScale, 1.0f));
    fx_set1f(prog, "uShaftHaze", haze.density * fmaxf(0.0f, g_fx.shafts_haze));
    fx_set1f(prog, "uShaftHazeHeight", fmaxf(0.1f, haze.height));

    /* The mask is read inside the march, after per-pixel early returns, where the
       implicit derivative that picks a mip level is undefined. Its base level is
       never minified there (512 texels over 20 cells or more against a half
       resolution volume), so for this pass it is read from the base level alone and
       its mip filter is put back in shafts_unbind. */
    glActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, clOn ? g_fxCloudTex : 0);
    if (clOn) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, g_fxTerrainShadowLive ? g_fxTerrainShadow.depth : 0);
    glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, g_fxShadow.depth);
    glActiveTexture(GL_TEXTURE0);
}

void shafts_unbind(void)
{
    glActiveTexture(GL_TEXTURE6);
    if (g_fxCloudTex) {
        glBindTexture(GL_TEXTURE_2D, g_fxCloudTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    }
    for (int unit = 6; unit >= 4; unit--) {
        glActiveTexture(GL_TEXTURE0+unit); glBindTexture(GL_TEXTURE_2D, 0);
    }
    glActiveTexture(GL_TEXTURE0);
}

/* Shared smooth visibility for the air volume and ground-only colour controls.
   The caller selects a texture unit; this upload never touches framebuffer state. */
GLuint atmosphere_visibility_update(void)
{
    /* Weather follows the continuous corner field used by the soft shroud.
       Mapped-but-unseen darkness remains zero; clear edges fade instead of stepping
       at each cell. Texel centres sit exactly on world corners. */
    const int mw = g_shroudCornW-1, mh = g_shroudCornH-1;
    if (mw < 1 || mh < 1) return 0;
    const int tw = mw+1, th = mh+1;
    /* ONCE A FRAME, AND SENT ONLY WHEN IT CHANGED. Two or three passes ask for this every
       frame, and the shroud it reads cannot move inside a frame. Rewriting a texture the
       GPU is still reading from an earlier pass makes the driver either wait for that
       pass or copy the texture, and the field is usually identical to the last one sent:
       it changes only when the shroud does. */
    static unsigned s_frame = ~0u;
    static std::vector<unsigned char> s_vis, s_sent, s_check;
    /* AND WORKED OUT ONLY WHEN THE SHROUD CHANGED. The values are shroud_vis_at's, which
       reads the corner field and the switches and dials in the key below and nothing
       else, so a frame whose key matches the last build reuses it
       (OPENCNC3D_SHROUD_CACHE, shroud_mod.h). Under =0 it is worked out once a frame. */
    static std::vector<unsigned> s_key, key;
    const int cache = shroud_cache_mode();
    if (cache) {
        shroud_corners_sync();
        key.clear();
        key.push_back(g_shroudFieldGen);
        key.push_back(shroud_key_bits(SHROUD_DARK_ALPHA));
        key.push_back((unsigned)shroud_fow_enhanced());
        key.push_back(g_fx.fow_smooth ? 1u : 0u);
        key.push_back(shroud_key_bits(g_fx.fow_falloff));
        key.push_back((unsigned)g_shroudEditorOff);
        key.push_back((unsigned)g_shroudRimOn);
        key.push_back((unsigned)g_shroudOn);
        key.push_back((unsigned)g_shroudValid);
        key.push_back((unsigned)g_shroudRevealed);
        key.push_back((unsigned)tw);
        key.push_back((unsigned)th);
    }
    const auto build = [&](std::vector<unsigned char>& out) {
        out.resize((size_t)tw*th);
        for (int z = 0; z < th; z++) for (int x = 0; x < tw; x++) {
            const float v = (shroud_vis_at((float)x,(float)z)-(1.0f-SHROUD_DARK_ALPHA))/SHROUD_DARK_ALPHA;
            out[(size_t)z*tw+x] = (unsigned char)(255.0f*std::max(0.0f,std::min(1.0f,v))+0.5f);
        }
    };
    if (g_airVisibility && tw == g_airVisW && th == g_airVisH
        && (cache ? key == s_key : s_frame == g_drawFrameSerial)) {
        if (s_frame != g_drawFrameSerial) {
            g_shroudCache.visKept++;
            if (cache == 2) {               /* verify: worked out again, once a frame */
                build(s_check);
                g_shroudCache.checks++;
                if (s_check != s_vis || s_check != s_sent)
                    shroud_cache_mismatch("air visibility", (long)s_check.size());
            }
        }
        s_frame = g_drawFrameSerial;
        glBindTexture(GL_TEXTURE_2D, g_airVisibility);
        return g_airVisibility;
    }
    s_frame = g_drawFrameSerial;
    s_key = key;
    g_shroudCache.visBuilt++;
    build(s_vis);
    if (!g_airVisibility) glGenTextures(1, &g_airVisibility);
    glBindTexture(GL_TEXTURE_2D, g_airVisibility);
    if (tw != g_airVisW || th != g_airVisH) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, tw, th, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, s_vis.data());
        g_airVisW = tw; g_airVisH = th;
        s_sent = s_vis;
    } else if (s_vis != s_sent) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, tw, th, GL_LUMINANCE, GL_UNSIGNED_BYTE, s_vis.data());
        s_sent = s_vis;
    }
    return g_airVisibility;
}

/* Painted terrain shade uses one response on every Enhanced surface in both
   games and every theater. Restricting it to whole cliff cells also lightened
   their ground, leaving a bright border beside unchanged ordinary cells. The
   normal/class buffer excludes objects; shroud and the shore field protect fog
   and water. No template names or artwork-derived colour masks gate this dial. */
int terrain_visibility_bind(GLuint prog)
{
    glActiveTexture(GL_TEXTURE0 + 9);
    const GLuint tex = atmosphere_visibility_update();
    glBindTexture(GL_TEXTURE_2D, tex);
    fx_set1i(prog, "uTerrainVisibility", 9);
    fx_set2f(prog, "uTerrainVisSize", (float)g_airVisW, (float)g_airVisH);
    fx_set1i(prog, "uTerrainArtShadeOn", tex && !fx_unified_lighting() && fx_texset_get() == FX_TEX_ENH
        && fx_terrain_shadow_strength() != 1.0f && g_gridW > 0 && g_gridH > 0);
    /* Water is translucent and retains the ground's depth. Its shore field keeps
       terrain colour controls off both the surface and its inland foam wash. */
    glActiveTexture(GL_TEXTURE0 + 10);
    const int water = water_field_sync() && g_waterFieldTex;
    glBindTexture(GL_TEXTURE_2D, water ? g_waterFieldTex : 0);
    fx_set1i(prog, "uTerrainWater", 10);
    fx_set1i(prog, "uTerrainWaterOn", water);
    fx_set2f(prog, "uTerrainWaterScale", g_gridW > 0 ? 1.0f/g_gridW : 0.0f,
                                      g_gridH > 0 ? 1.0f/g_gridH : 0.0f);
    const float dryEdge = 0.5f-(g_fx.water_foam_cross+0.25f)/(2.0f*WATER_FIELD_RANGE);
    fx_set1f(prog, "uTerrainDryEdge", dryEdge);
    /* Every exterior biome shares one continuous grade-to-wash transition. A
       hard distance contour drew a brown/pale ring, made worse by colour tint. */
    fx_set2f(prog, "uTerrainDryFade", dryEdge-0.5f/(2.0f*WATER_FIELD_RANGE),
                                          dryEdge+0.25f/(2.0f*WATER_FIELD_RANGE));
    glActiveTexture(GL_TEXTURE0);
    return tex != 0;
}

const FxRT* atmosphere_apply(const FxRT* source, int w, int h)
{
    const int desert = !strcmp(g_pack.theater, "DESERT") || !strcmp(g_pack.theater, "SAND");
    const int on = desert ? g_fx.sand_fx : g_fx.fog_fx;
    const float density = desert ? g_fx.sand_density : g_fx.fog_density;
    /* LIGHT SHAFTS: with them the pass also runs for the haze alone, where the
       theater's weather is switched off. */
    const int weather = on && density > 0.0f;
    const int shafts = g_fxActive && shafts_live();
    const ShaftHaze haze = shafts_theater_haze();
    const int hazeOn = shafts && haze.density * g_fx.shafts_haze > 0.0f;
    if (!g_fxActive || (!weather && !hazeOn) || !g_fxScene.depth) return source;
    if (shafts && !g_shaftTried) {
        g_shaftTried = 1;
        g_shaftProgram = atmosphere_program(ATMOSPHERE_FS_HEADER, ATMOSPHERE_FS_BODY, "air-volume-shafts",
                                            ATMOSPHERE_SHAFTS_FS);
        g_shaftComposite = atmosphere_program(ATMOSPHERE_COMPOSITE_HEADER, ATMOSPHERE_COMPOSITE_BODY,
                                              "air-composite-shafts", "#define AIR_SHAFTS 1\n");
        fprintf(stderr, "FX|shafts|%s\n", (g_shaftProgram && g_shaftComposite) ? "ready" : "unavailable");
    }
    const int useShafts = shafts && g_shaftProgram && g_shaftComposite;
    if (!useShafts && !weather) return source;
    if (!g_airTried) {
        g_airTried = 1;
        g_airProgram = atmosphere_program(ATMOSPHERE_FS_HEADER, ATMOSPHERE_FS_BODY, "air-volume");
        g_airComposite = atmosphere_program(ATMOSPHERE_COMPOSITE_HEADER, ATMOSPHERE_COMPOSITE_BODY, "air-composite");
        fprintf(stderr, "FX|atmosphere|%s\n", (g_airProgram && g_airComposite) ? "ready" : "unavailable");
    }
    if (!useShafts && (!g_airProgram || !g_airComposite)) return source;
    const GLuint volumeProg = useShafts ? g_shaftProgram : g_airProgram;
    const GLuint compositeProg = useShafts ? g_shaftComposite : g_airComposite;
    const int vw = (w+1)/2, vh = (h+1)/2;
    if (!fx_rt_init(&g_airVolume, vw, vh, FX_RT_COLOUR | fx_hdr_want(), GL_NEAREST) ||
        !fx_rt_init(&g_airResult, w, h, FX_RT_COLOUR | fx_hdr_want(), GL_LINEAR)) return source;

    glActiveTexture(GL_TEXTURE2);
    if (!atmosphere_visibility_update()) { glActiveTexture(GL_TEXTURE0); return source; }
    glBindTexture(GL_TEXTURE_2D, g_airVisibility);
    const int mw = g_airVisW-1, mh = g_airVisH-1;
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, g_fxScene.depth);
    glActiveTexture(GL_TEXTURE0);

    fx_glUseProgram(volumeProg);
    fx_set1i(volumeProg, "uDepth", 1); fx_set1i(volumeProg, "uVisibility", 2);
    fx_setmat(volumeProg, "uInvVP", g_fxInvVP);
    fx_set2f(volumeProg, "uMapSize", (float)mw, (float)mh);
    fx_set1f(volumeProg, "uDensity", weather ? density : 0.0f);
    fx_set1f(volumeProg, "uHeight", fmaxf(0.1f, desert ? g_fx.sand_height : g_fx.fog_height));
    const float scale = fmaxf(2.0f, desert ? g_fx.sand_scale : g_fx.fog_scale);
    const float speed = desert ? g_fx.sand_speed : g_fx.fog_speed;
    const float rad = (desert ? g_fx.sand_wind : g_fx.fog_wind) * (3.14159265358979f/180.0f);
    fx_set1f(volumeProg, "uScale", scale);
    fx_set2f(volumeProg, "uWind", sinf(rad), -cosf(rad));
    fx_set2f(volumeProg, "uDrift", (float)fmod((double)speed*g_fxTime/scale,64.0),
             (float)fmod((double)speed*1.6*2.7*g_fxTime/scale,64.0));
    fx_set1f(volumeProg, "uScatter", weather ? (desert ? g_fx.sand_light : g_fx.fog_light) : 0.0f);
    fx_set1f(volumeProg, "uFalloff", fmaxf(0.01f,g_fx.light_falloff));
    if (desert) fx_set3f(volumeProg, "uAirColour", 0.56f,0.40f,0.22f);
    else fx_set3f(volumeProg, "uAirColour", 0.55f,0.62f,0.67f);
    /* With no weather (the shafts' haze alone) nothing in the air scatters local or
       Tiberium light: that is the weather's, by the weather's own dial. */
    const int nl = (g_fx.lights_on && weather) ? std::min(g_fxNLight, FX_MAX_LIGHTS) : 0;
    float positions[FX_MAX_LIGHTS*4], colours[FX_MAX_LIGHTS*4];
    for (int i = 0; i < nl; i++) {
        const FxLight& light = g_fxLight[i];
        positions[i*4] = light.x; positions[i*4+1] = light.y;
        positions[i*4+2] = light.z; positions[i*4+3] = light.radius;
        colours[i*4] = light.r; colours[i*4+1] = light.g;
        colours[i*4+2] = light.b; colours[i*4+3] = light.power;
    }
    fx_set1i(volumeProg, "uNLights", nl);
    if (nl) {
        fx_set4fv(volumeProg, "uLightPos", nl, positions);
        fx_set4fv(volumeProg, "uLightCol", nl, colours);
    }
    tibglow_light_uniforms(volumeProg);
    tibglow_light_bind();
    if (useShafts) shafts_uniforms(volumeProg, haze);
    /* its lights and the tiberium's glow only where they reach (light_tiles.h) */
    LtLists reach = { nl, positions, colours, 0, 0, 0, 0, 0, 0.0f, 0.0f };
    float tibFog;
    tibglow_reach(&reach.tibLight, &tibFog);
    fx_rt_bind(&g_airVolume);
    seen_begin(&g_airVolume, 0.0f);
    light_tiles_draw(volumeProg, vw, vh, g_fxVP, g_fxInvVP, g_fxCamPos, reach);
    seen_end();
    tibglow_light_unbind();
    if (useShafts) shafts_unbind();

    fx_glUseProgram(compositeProg);
    fx_set1i(compositeProg, "uScene", 0); fx_set1i(compositeProg, "uVolume", 3);
    fx_set1i(compositeProg, "uLinOn", g_fxLinLive);
    fx_set1i(compositeProg, "uDepth", 1); fx_set1i(compositeProg, "uVisibility", 2);
    fx_setmat(compositeProg, "uInvVP", g_fxInvVP);
    fx_set2f(compositeProg, "uMapSize", (float)mw, (float)mh);
    fx_set2f(compositeProg, "uVolumeSize", (float)vw, (float)vh);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, g_airVolume.tex);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, source->tex);
    fx_rt_bind(&g_airResult);
    seen_begin(&g_airResult, 0.0f);
    fx_fullscreen_quad();
    seen_end();
    fx_glUseProgram(0);
    for (int unit = 3; unit >= 1; unit--) {
        glActiveTexture(GL_TEXTURE0+unit); glBindTexture(GL_TEXTURE_2D, 0); glDisable(GL_TEXTURE_2D);
    }
    glActiveTexture(GL_TEXTURE0);
    return &g_airResult;
}

/* ---------- distfog_mod.h ---------- */

int   g_dfogSaidOn = -1, g_dfogSaidTh = -99;
float g_dfogSaidNear = -1.0f, g_dfogSaidFar = -1.0f;

/* Where the top edge of the view meets the ground at height gy, as a distance from the
   eye; 0 when the top edge looks above the horizon and never meets it. A reading for
   the log only, so the dials can be read against what the screen actually spans. */
float distfog_top_edge_dist(float gy)
{
    float a[4], b[4];
    const float cn[4] = { 0.0f, 1.0f, -1.0f, 1.0f }, cf[4] = { 0.0f, 1.0f, 1.0f, 1.0f };
    for (int i = 0; i < 4; i++) {
        a[i] = b[i] = 0.0f;
        for (int j = 0; j < 4; j++) {
            a[i] += g_fxInvVP[j * 4 + i] * cn[j];
            b[i] += g_fxInvVP[j * 4 + i] * cf[j];
        }
    }
    if (fabsf(a[3]) < 1e-9f || fabsf(b[3]) < 1e-9f) return 0.0f;
    for (int i = 0; i < 3; i++) { a[i] /= a[3]; b[i] /= b[3]; }
    const float dy = b[1] - a[1];
    if (fabsf(dy) < 1e-6f) return 0.0f;
    const float t = (gy - a[1]) / dy;
    if (t <= 0.0f) return 0.0f;
    const float px = a[0] + (b[0] - a[0]) * t, pz = a[2] + (b[2] - a[2]) * t;
    const float ex = px - g_fxCamPos[0], ey = gy - g_fxCamPos[1], ez = pz - g_fxCamPos[2];
    return sqrtf(ex * ex + ey * ey + ez * ez);
}

/* Forward-declared in fx_post.h and called with the light program bound. Zero thickness
   whenever the fog is off, the mode is not Enhanced or the theater has no dials, so the
   shader's block is a uniform branch that costs nothing. */
void distfog_light_uniforms(GLuint prog)
{
    const int th = g_theater;
    /* RA's snow maps share the cool temperate dials. TD's winter remains unchanged. */
    const int haveTh = (th == DFOG_TH_TEMPERATE || th == DFOG_TH_DESERT
                        || (g_raModule && th == CNC_THEATER_WINTER));
    const int on = g_fx.dfog_on && haveTh && fx_mode_of(&g_fx) == FX_MODE_ENHANCED;
    const int des = (th == DFOG_TH_DESERT);

    const float amt   = des ? g_fx.dfog_d_amount : g_fx.dfog_t_amount;
    const float start = des ? g_fx.dfog_d_start  : g_fx.dfog_t_start;
    const float depth = des ? g_fx.dfog_d_depth  : g_fx.dfog_t_depth;

    const float ty = terrain_y(g_camX, g_camZ);
    const float dx = g_fxCamPos[0] - g_camX, dy = g_fxCamPos[1] - ty, dz = g_fxCamPos[2] - g_camZ;
    const float look = sqrtf(dx * dx + dy * dy + dz * dz);

    fx_set1f(prog, "uFogAmt", on ? amt : 0.0f);
    fx_set1f(prog, "uFogNear", look + start);
    fx_set1f(prog, "uFogInvDepth", 1.0f / (depth > 0.1f ? depth : 0.1f));
    if (des) fx_set3f(prog, "uFogCol", g_fx.dfog_d_r, g_fx.dfog_d_g, g_fx.dfog_d_b);
    else     fx_set3f(prog, "uFogCol", g_fx.dfog_t_r, g_fx.dfog_t_g, g_fx.dfog_t_b);

    /* THE LOG LINE: on or off, the theater, and the two distances that matter for
       reading the dials, both in cells past the look-at point: where the haze reaches
       its fullest, and where the top edge of the screen meets the ground. A haze whose
       fullest lies far beyond the top edge never shows at full thickness. */
    const float topDist = distfog_top_edge_dist(ty);
    const float topPast = topDist > 0.0f ? topDist - look : -1.0f;
    if (on != g_dfogSaidOn || th != g_dfogSaidTh
        || (on && (fabsf(look - g_dfogSaidNear) > 0.5f || fabsf(topPast - g_dfogSaidFar) > 0.5f))) {
        if (on)
            fprintf(stderr, "FX|distfog|on theater %d thickness %.2f starts %.1f full %.1f "
                    "cells past the look-at point; top edge %.1f past it (eye %.1f)\n",
                    th, amt, start, start + depth, topPast, look);
        else
            fprintf(stderr, "FX|distfog|off (theater %d%s)\n", th,
                    !g_fx.dfog_on ? "" : !haveTh ? ", no fog for this theater"
                                                 : ", not Enhanced");
        g_dfogSaidOn = on; g_dfogSaidTh = th;
        g_dfogSaidNear = look; g_dfogSaidFar = topPast;
    }
}

/* ---------- tibglow_mod.h ---------- */

float  g_tibcolNative = -1.0f;
float  g_tibcolDoneHue = -1.0f, g_tibcolDoneSat = -1.0f;
bool   g_tibcolDoneIdentity = true;
GLuint g_tibcolDoneTex = 0;

void tibcol_rgb2hsv(float r, float g, float b, float* h, float* s, float* v)
{
    const float mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    const float mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    const float d = mx - mn;
    *v = mx;
    *s = mx > 1e-6f ? d / mx : 0.0f;
    if (d < 1e-6f) { *h = 0.0f; return; }
    float hh;
    if (mx == r)      hh = (g - b) / d;
    else if (mx == g) hh = 2.0f + (b - r) / d;
    else              hh = 4.0f + (r - g) / d;
    hh *= 60.0f;
    if (hh < 0.0f) hh += 360.0f;
    *h = hh;
}

void tibcol_hsv2rgb(float h, float s, float v, float* r, float* g, float* b)
{
    h = fmodf(h, 360.0f);
    if (h < 0.0f) h += 360.0f;
    const float c = v * s, hp = h / 60.0f;
    const float x = c * (1.0f - fabsf(fmodf(hp, 2.0f) - 1.0f));
    float r1 = 0, g1 = 0, b1 = 0;
    if      (hp < 1.0f) { r1 = c; g1 = x; }
    else if (hp < 2.0f) { r1 = x; g1 = c; }
    else if (hp < 3.0f) { g1 = c; b1 = x; }
    else if (hp < 4.0f) { g1 = x; b1 = c; }
    else if (hp < 5.0f) { r1 = x; b1 = c; }
    else                { r1 = c; b1 = x; }
    const float m = v - c;
    *r = r1 + m; *g = g1 + m; *b = b1 + m;
}

/* The crystals' own hue, as the circular mean over the sheet's saturated texels that
   are green at all. Measured rather than written in, so a re-baked sheet carries its
   own answer. */
float tibcol_native(void)
{
    if (g_tibcolNative >= 0.0f) return g_tibcolNative;
    double sx = 0.0, sy = 0.0;
    const size_t n = (size_t)g_tib3dSheetW * g_tib3dSheetH;
    for (size_t i = 0; i < n && !g_tib3dSheetPx.empty(); i++) {
        const unsigned char* p = &g_tib3dSheetPx[i * 4];
        float h, s, v;
        tibcol_rgb2hsv(p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f, &h, &s, &v);
        if (s < 0.2f || v < 0.08f || h < 60.0f || h > 170.0f) continue;
        sx += cos(h * 0.0174532925) * s;
        sy += sin(h * 0.0174532925) * s;
    }
    float h = (sx == 0.0 && sy == 0.0) ? 105.0f : (float)(atan2(sy, sx) * 57.2957795);
    if (h < 0.0f) h += 360.0f;
    g_tibcolNative = h;
    return h;
}

/* One colour turned the way the crystals are, for the light and the fog. */
void tibcol_apply_rgb(float r, float g, float b, float* o)
{
    if (tibcol_is_identity()) { o[0] = r; o[1] = g; o[2] = b; return; }
    float h, s, v;
    tibcol_rgb2hsv(r, g, b, &h, &s, &v);
    s *= tibcol_sat();
    if (s > 1.0f) s = 1.0f;
    tibcol_hsv2rgb(h + tibcol_turn(), s, v, &o[0], &o[1], &o[2]);
}

/* Repaints n RGBA texels from src into dst. `band` keeps the turn to the texels whose
   hue is near the crystals' own (the sheet, which holds the pods' rock as well); the
   crack tile is all crystal light and turns whole. */
void tibcol_repaint(const unsigned char* src, unsigned char* dst, size_t n, bool band)
{
    const float turn = tibcol_turn(), sat = tibcol_sat(), nat = tibcol_native();
    for (size_t i = 0; i < n; i++) {
        const unsigned char* p = src + i * 4;
        unsigned char* q = dst + i * 4;
        q[3] = p[3];
        float h, s, v;
        tibcol_rgb2hsv(p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f, &h, &s, &v);
        float w = 1.0f;
        if (band) {
            float dh = fabsf(h - nat);
            if (dh > 180.0f) dh = 360.0f - dh;
            /* full inside 35 degrees of the crystals' hue, none past 55: the pods'
               browns sit 65 and more away */
            w = dh <= 35.0f ? 1.0f : dh >= 55.0f ? 0.0f : (55.0f - dh) / 20.0f;
            /* and a grey texel has no hue worth turning */
            w *= s <= 0.08f ? 0.0f : s >= 0.20f ? 1.0f : (s - 0.08f) / 0.12f;
        }
        if (w <= 0.0f) { q[0] = p[0]; q[1] = p[1]; q[2] = p[2]; continue; }
        float s2 = s * sat;
        if (s2 > 1.0f) s2 = 1.0f;
        float r, g, b;
        tibcol_hsv2rgb(h + turn, s2, v, &r, &g, &b);
        const float o[3] = { r, g, b };
        for (int k = 0; k < 3; k++) {
            float c = p[k] / 255.0f + (o[k] - p[k] / 255.0f) * w;
            if (c < 0.0f) c = 0.0f;
            if (c > 1.0f) c = 1.0f;
            q[k] = (unsigned char)(c * 255.0f + 0.5f);
        }
    }
}

/* Once a frame: if the dials moved since the sheets were last uploaded, upload them
   again. Each upload replaces the texture's contents in place, so the texture names
   tib3d_mod.h handed out stay valid. */
void tibcol_update(void)
{
    if (!g_tib3dHave || !g_tib3dTex || g_tib3dSheetPx.empty())
        return;
    if (g_tibcolDoneTex != g_tib3dTex) {      /* a fresh load holds the original art */
        g_tibcolDoneTex = g_tib3dTex;
        g_tibcolDoneIdentity = true;
        g_tibcolDoneHue = g_tibcolDoneSat = -1.0f;
    }
    const bool id = tibcol_is_identity();
    if (id && g_tibcolDoneIdentity)
        return;
    if (!id && !g_tibcolDoneIdentity &&
        tibcol_hue() == g_tibcolDoneHue && tibcol_sat() == g_tibcolDoneSat)
        return;
    g_tibcolDoneIdentity = id;
    g_tibcolDoneHue = tibcol_hue();
    g_tibcolDoneSat = tibcol_sat();

    std::vector<unsigned char> out(g_tib3dSheetPx.size());
    if (id) out = g_tib3dSheetPx;
    else    tibcol_repaint(&g_tib3dSheetPx[0], &out[0], out.size() / 4, true);
    glBindTexture(GL_TEXTURE_2D, g_tib3dTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)g_tib3dSheetW, (GLsizei)g_tib3dSheetH,
                 0, GL_RGBA, GL_UNSIGNED_BYTE, &out[0]);
    if (g_tib3dHaveGround && g_tib3dGround && !g_tib3dGroundPx.empty()) {
        std::vector<unsigned char> gout(g_tib3dGroundPx.size());
        if (id) gout = g_tib3dGroundPx;
        else    tibcol_repaint(&g_tib3dGroundPx[0], &gout[0], gout.size() / 4, false);
        glBindTexture(GL_TEXTURE_2D, g_tib3dGround);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)g_tib3dGroundSide,
                     (GLsizei)g_tib3dGroundSide, 0, GL_RGBA, GL_UNSIGNED_BYTE, &gout[0]);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    float c[3];
    tibcol_apply_rgb(TIBG_BASE_R, TIBG_BASE_G, TIBG_BASE_B, c);
    fprintf(stderr, "FX|tibcolour|hue %.1f (crystals' own %.1f, turned %.1f) saturation %.2f; "
                    "glow colour %.2f %.2f %.2f%s\n",
            tibcol_hue(), tibcol_native(), tibcol_turn(), tibcol_sat(), c[0], c[1], c[2],
            id ? " (the original art)" : "");
}

GLuint   g_tibfTex = 0;
unsigned g_tibfSig = 0;
bool     g_tibfSigOk = false;
int      g_tibfCells = 0;
float    g_tibfHBase = 0.0f, g_tibfHRange = 1.0f;

/* A separable Gaussian over a TIBF_SIDE square, sigma in texels. Clamped at the map's
   edge: nothing glows past it. */
void tibf_blur(std::vector<float>& f, float sigma)
{
    if (sigma < 0.3f) return;
    int rad = (int)ceilf(sigma * 3.0f);
    if (rad > TIBF_SIDE / 2) rad = TIBF_SIDE / 2;
    std::vector<float> k((size_t)rad * 2 + 1);
    float sum = 0.0f;
    for (int i = -rad; i <= rad; i++) {
        k[(size_t)(i + rad)] = expf(-(float)(i * i) / (2.0f * sigma * sigma));
        sum += k[(size_t)(i + rad)];
    }
    for (size_t i = 0; i < k.size(); i++) k[i] /= sum;
    std::vector<float> t(f.size(), 0.0f);
    for (int y = 0; y < TIBF_SIDE; y++)
        for (int x = 0; x < TIBF_SIDE; x++) {
            float a = 0.0f;
            for (int i = -rad; i <= rad; i++) {
                const int xx = x + i;
                if (xx < 0 || xx >= TIBF_SIDE) continue;
                a += f[(size_t)y * TIBF_SIDE + xx] * k[(size_t)(i + rad)];
            }
            t[(size_t)y * TIBF_SIDE + x] = a;
        }
    for (int y = 0; y < TIBF_SIDE; y++)
        for (int x = 0; x < TIBF_SIDE; x++) {
            float a = 0.0f;
            for (int i = -rad; i <= rad; i++) {
                const int yy = y + i;
                if (yy < 0 || yy >= TIBF_SIDE) continue;
                a += t[(size_t)yy * TIBF_SIDE + x] * k[(size_t)(i + rad)];
            }
            f[(size_t)y * TIBF_SIDE + x] = a;
        }
}

/* Once a frame, before the world is drawn. Rebuilds the field only when what it is made
   of has changed: the cells and their growth, how much of each the shroud shows, the
   two spreads, and the ground's height range. */
void tibf_update(void)
{
    if (!tibf_wanted())
        return;
    unsigned sig = 2166136261u;
    #define TIBF_MIX(v) do { sig ^= (unsigned)(v); sig *= 16777619u; } while (0)
    int cells = 0;
    for (size_t i = 0; i < g_tib.size(); i++) {
        const TibCell& tc = g_tib[i];
        if (!cell_shown(tc.x, tc.y) || shroud_cell_hidden(tc.x, tc.y)) continue;
        const float vis = 0.25f * (shroud_corner_vis(tc.x,     tc.y) +
                                   shroud_corner_vis(tc.x + 1, tc.y) +
                                   shroud_corner_vis(tc.x,     tc.y + 1) +
                                   shroud_corner_vis(tc.x + 1, tc.y + 1));
        TIBF_MIX(tc.x); TIBF_MIX(tc.y); TIBF_MIX(tc.stage);
        TIBF_MIX((unsigned)(vis * 64.0f));
        cells++;
    }
    TIBF_MIX((unsigned)(g_fx.tib_light_spread * 100.0f));
    TIBF_MIX((unsigned)(g_fx.tibfog_spread * 100.0f));
    TIBF_MIX((unsigned)(int)(g_terrainHTop * 100.0f));
    TIBF_MIX((unsigned)(int)(g_terrainHBot * 100.0f));
    #undef TIBF_MIX
    if (g_tibfTex && g_tibfSigOk && sig == g_tibfSig)
        return;
    g_tibfSig = sig;
    g_tibfSigOk = true;
    g_tibfCells = cells;

    /* Each cell's weight: a thin cell glows a third as hard as a full one. The engine's
       stage is its density, 0..11, and it falls as the cell is harvested. */
    std::vector<float> src((size_t)TIBF_SIDE * TIBF_SIDE, 0.0f);
    for (size_t i = 0; i < g_tib.size(); i++) {
        const TibCell& tc = g_tib[i];
        if (tc.x < 0 || tc.y < 0 || tc.x >= TIBF_CELLS || tc.y >= TIBF_CELLS) continue;
        if (!cell_shown(tc.x, tc.y) || shroud_cell_hidden(tc.x, tc.y)) continue;
        const float vis = 0.25f * (shroud_corner_vis(tc.x,     tc.y) +
                                   shroud_corner_vis(tc.x + 1, tc.y) +
                                   shroud_corner_vis(tc.x,     tc.y + 1) +
                                   shroud_corner_vis(tc.x + 1, tc.y + 1));
        const float st = (float)(tc.stage > 11 ? 11 : tc.stage) / 11.0f;
        const float w = (0.35f + 0.65f * st) * vis;
        for (int dy = 0; dy < TIBF_RES; dy++)
            for (int dx = 0; dx < TIBF_RES; dx++)
                src[(size_t)(tc.y * TIBF_RES + dy) * TIBF_SIDE + tc.x * TIBF_RES + dx] = w;
    }
    std::vector<float> lit = src, fog = src;
    tibf_blur(lit, g_fx.tib_light_spread * (float)TIBF_RES * 0.5f);
    tibf_blur(fog, g_fx.tibfog_spread * (float)TIBF_RES * 0.5f);

    g_tibfHBase = g_terrainHBot;
    g_tibfHRange = g_terrainHTop - g_terrainHBot;
    if (g_tibfHRange < 0.01f) g_tibfHRange = 0.01f;

    std::vector<unsigned char> px((size_t)TIBF_SIDE * TIBF_SIDE * 4);
    for (int y = 0; y < TIBF_SIDE; y++)
        for (int x = 0; x < TIBF_SIDE; x++) {
            const size_t i = (size_t)y * TIBF_SIDE + x;
            /* the blur leaves a full interior at 1 and its edge at about a half; doubled
               then clamped, so a field's middle reads full and its edge is the soft half */
            float a = lit[i] * 1.6f, b = fog[i] * 1.6f;
            if (a > 1.0f) a = 1.0f;
            if (b > 1.0f) b = 1.0f;
            const float wx = ((float)x + 0.5f) / (float)TIBF_RES;
            const float wz = ((float)y + 0.5f) / (float)TIBF_RES;
            float h = (terrain_y(wx, wz) - g_tibfHBase) / g_tibfHRange;
            if (h < 0.0f) h = 0.0f;
            if (h > 1.0f) h = 1.0f;
            px[i * 4 + 0] = (unsigned char)(a * 255.0f + 0.5f);
            px[i * 4 + 1] = (unsigned char)(b * 255.0f + 0.5f);
            px[i * 4 + 2] = (unsigned char)(h * 255.0f + 0.5f);
            px[i * 4 + 3] = 255;
        }
    light_tiles_field(&px[0], TIBF_SIDE, g_terrainHBot, g_terrainHTop);
    if (!g_tibfTex) {
        glGenTextures(1, &g_tibfTex);
        glBindTexture(GL_TEXTURE_2D, g_tibfTex);
        /* CLAMP_TO_EDGE: this texture is read by the Tier 2 light pass only. A sample
           past the map takes the border texel, which is the map edge's own value. */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    } else {
        glBindTexture(GL_TEXTURE_2D, g_tibfTex);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, TIBF_SIDE, TIBF_SIDE, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
    glBindTexture(GL_TEXTURE_2D, 0);
    fprintf(stderr, "FX|tibglow|field rebuilt: %d cells shown, light spread %.2f, fog "
                    "spread %.2f cells\n", cells, g_fx.tib_light_spread, g_fx.tibfog_spread);
}

/* ---- the light pass's side ------------------------------------------------------------
   Forward-declared in fx_post.h and called with the light program bound. Both strengths
   are zero whenever the field is not wanted or not built, so the shader's two blocks are
   uniform branches that cost nothing. */
void tibglow_reach(float* light, float* fog)
{
    const bool have = tibf_wanted() && g_tibfTex && g_tibfCells > 0;
    *light = have && g_fx.lights_on && g_fx.light_tiberium ? g_fx.tib_light : 0.0f;
    *fog = have && g_fx.tibfog_on ? g_fx.tibfog_density : 0.0f;
}

void tibglow_light_uniforms(GLuint prog)
{
    float light, fog;
    tibglow_reach(&light, &fog);
    float c[3];
    tibcol_apply_rgb(TIBG_BASE_R, TIBG_BASE_G, TIBG_BASE_B, c);
    fx_set1i(prog, "uTibField", 7);
    fx_set1f(prog, "uTibLight", light);
    fx_set1f(prog, "uTibLightH", g_fx.tib_light_height > 0.05f ? g_fx.tib_light_height : 0.05f);
    fx_set1f(prog, "uTibFog", fog);
    fx_set1f(prog, "uTibFogH", g_fx.tibfog_height > 0.05f ? g_fx.tibfog_height : 0.05f);
    fx_set1f(prog, "uTibFogGlow", g_fx.tibfog_glow);
    fx_set1f(prog, "uTibFogAmb", g_fx.tibfog_ambient);
    fx_set1f(prog, "uTibFogWisp", g_fx.tibfog_wisps);
    fx_set1i(prog, "uTibFogSteps", (int)(g_fx.tibfog_steps + 0.5f));
    fx_set1f(prog, "uTibFogDrift", g_fxTime * g_fx.tibfog_drift);
    fx_set1f(prog, "uTibPulse", g_fx.tib3d_pulse);
    fx_set1f(prog, "uTibTime", g_fxTime);
    fx_set3f(prog, "uTibCol", c[0], c[1], c[2]);
    fx_set2f(prog, "uTibH", g_tibfHBase, g_tibfHRange);
    fx_set1f(prog, "uTibInv", 1.0f / (float)TIBF_CELLS);
    /* the fog's ceiling: the highest ground plus three of its own heights, past which
       its density has fallen to a twentieth */
    fx_set1f(prog, "uTibFogTop", g_tibfHBase + g_tibfHRange + 3.0f * g_fx.tibfog_height);
}

/* ---------- snow_mod.h ---------- */

GLuint g_snowProg = 0;
int    g_snowProgTried = 0;
GLuint g_snowBuf = 0;
int    g_snowBufTried = 0;
int    g_snowLogged = -1;
GLuint g_snowGroundTex = 0;
int    g_snowGroundW = 0, g_snowGroundH = 0;
int    g_snowGroundOk = 0;
unsigned g_snowGroundKey[12];
float  g_snowGroundUV[4];
float  g_snowGroundLo = 0.0f, g_snowGroundSpan = 1.0f;
int    g_snowVtu = -1;
unsigned g_snowGroundSeq = 0;
int    g_snowGroundLoose = 1;
unsigned g_snowWatchPad = 0, g_snowWatchSurf = 0;
float  g_snowSettle = 0.0f;
float  g_snowSettleLogged = -1.0f;
int    g_snowWaterLogged = -1;

/* The share of the drawn flakes that is in the air at any moment with a rest of `settle`
   seconds, over the four speeds (each a quarter of the lattice): the drawn count is
   divided by it, so the number FALLING is the number the amount dial gives with no
   rest at all. */
float snow_air_share(float settle)
{
    float a = 0.0f;
    for (int c = 0; c < 4; c++) {
        const float f = snow_fall_secs(c);
        a += f / (f + settle);
    }
    return 0.25f * a;
}

/* THE REST THE LATTICE CAN HOLD. `need` is the count in the air at the nearest zoom the
   rig allows, where the most of the lattice is drawn. Dividing it by the air share must
   leave it inside the lattice, or the draw is capped and the cap takes flakes out of the
   air as well as off the ground. So when the dial's rest would pass it, the rest is
   shortened to the longest that fits, found by halving (the air share falls as the rest
   grows). It is worked out at the nearest zoom, not the current one, so it depends only
   on the dials and the window's shape: a zoom never changes it, and so never moves a
   flake's phase. At the default amount and speed the whole dial fits; at amount 1 the
   rest holds up to about four seconds, and a faster fall holds less. */
float snow_settle_held(float need, float cap)
{
    const float dial = snow_settle_dial();
    if (need <= 0.0f || need <= cap * snow_air_share(dial)) return dial;
    if (need >= cap) return 0.0f;
    float lo = 0.0f, hi = dial;
    for (int i = 0; i < 24; i++) {
        const float mid = 0.5f * (lo + hi);
        if (need <= cap * snow_air_share(mid)) lo = mid; else hi = mid;
    }
    return lo;
}

/* THE VERTEX SHADER PLACES THE SNOW. gl_Vertex holds the seeds: x and z the landing
   point on the lattice, y the phase of the fall, and w the flake's index in the lattice
   plus a fourth seed below 1 (the speed class and brightness). gl_MultiTexCoord0 holds
   the corner (x, y in -1..1) and two more seeds: z the size and brightness, w the
   flutter. The sprite is built in clip space around the projected centre, so it is round
   on screen from any camera; its depth is the centre's, drawn up to a flake's width
   nearer the eye as it comes down, so the ground it rests on cannot cut it in half.
   SNOW_GROUND and SNOW_WATER, defined ahead of this text by snow_draw from the vertex
   texture units the GL has, leave out the reads it cannot do, so the program still links
   there (snow_link). */
const char* SNOW_VS_BODY =
    "uniform vec2 uCentre; uniform float uPeriod; uniform float uHeight;\n"
    "uniform float uCount;\n"
    "uniform vec4 uTimes; uniform vec4 uCycles; uniform vec4 uFalls;\n"
    "uniform float uSettle; uniform float uSettleWater; uniform float uEndFade;\n"
    "uniform vec2 uDrift; uniform float uSway;\n"
    "uniform float uFlutter; uniform float uSize; uniform float uMinPx; uniform float uMaxPx;\n"
    "uniform vec2 uHalfVP;\n"
    "uniform vec3 uUp; uniform vec3 uCamPos; uniform float uNear; uniform float uLook;\n"
    "uniform vec4 uRect;\n"
    "#if SNOW_GROUND\n"
    "uniform sampler2D uGround; uniform float uGroundOn; uniform vec4 uGroundUV; uniform vec2 uGroundRange;\n"
    "#endif\n"
    "#if SNOW_WATER\n"
    "uniform sampler2D uWater; uniform float uWaterOn; uniform vec2 uWaterScale;\n"
    "#endif\n"
    "varying vec2 vUV; varying float vFade; varying float vBright;\n"
    /* how far a ground point is inside the play rectangle, in cells */
    "float inside(vec2 q) {\n"
    "    return min(min(q.x - uRect.x, uRect.z - q.x), min(q.y - uRect.y, uRect.w - q.y));\n"
    "}\n"
    /* the ground's height under a point; without the texture, the terrain's zero */
    "float ground(vec2 q) {\n"
    "#if SNOW_GROUND\n"
    "    if (uGroundOn < 0.5) return 0.0;\n"
    "    return uGroundRange.x + uGroundRange.y\n"
    "         * texture2DLod(uGround, q * uGroundUV.xz + uGroundUV.yw, 0.0).r;\n"
    "#else\n"
    "    return 0.0;\n"
    "#endif\n"
    "}\n"
    /* 1 where the water field says open water, 0 elsewhere or without the field */
    "float wetAt(vec2 q) {\n"
    "#if SNOW_WATER\n"
    "    return uWaterOn > 0.5 ? step(0.35, texture2DLod(uWater, q * uWaterScale, 0.0).a) : 0.0;\n"
    "#else\n"
    "    return 0.0;\n"
    "#endif\n"
    "}\n"
    "void main() {\n"
    "    vec4 s = gl_Vertex;\n"
    "    vec4 t = gl_MultiTexCoord0;\n"
    "    vec2 c = t.xy;\n"
    "    float idx = floor(s.w);\n"
    "    float sw = s.w - idx;\n"
    /* the copy of this flake's landing point nearest the view's centre */
    "    vec2 base = s.xz * uPeriod;\n"
    "    vec2 gp = base + floor((uCentre - base) / uPeriod + 0.5) * uPeriod;\n"
    /* one of four speeds, so the snow does not fall as one sheet; each its own cycle of
       fall and rest, with the clock folded by that cycle. The fall runs against the
       unzoomed height, so a zoom cannot scrub it. ph is the fall's progress, held at 1
       once down; rest is the seconds it has lain there */
    "    vec4 pick = vec4(equal(vec4(floor(sw * 4.0)), vec4(0.0, 1.0, 2.0, 3.0)));\n"
    "    float cyc = dot(uCycles, pick);\n"
    "    float fall = dot(uFalls, pick);\n"
    "    float tc = fract(s.y + dot(uTimes, pick) / cyc) * cyc;\n"
    "    float ph = min(tc / fall, 1.0);\n"
    "    float rest = max(tc - fall, 0.0);\n"
    "    float y = uHeight * (1.0 - ph);\n"
    /* the wind: carried sideways by the height still to fall, so it lands on gp */
    "    vec2 p = gp - uDrift * y;\n"
    /* the flutter: a whole number of small turns per fall, each flake its own size,
       axis and starting point on the turn. Held at the end of its last turn while the
       flake rests, so it lies exactly where it landed */
    "    float k = max(floor(uFlutter * (2.0 + 4.0 * t.w) + 0.5), 1.0);\n"
    "    float th = 6.2831853 * (k * ph + t.w * 3.7);\n"
    "    float th1 = 6.2831853 * (k + t.w * 3.7);\n"
    "    float ax = 6.2831853 * fract(t.w * 5.3 + s.x * 2.1);\n"
    "    vec2 dir = vec2(cos(ax), sin(ax));\n"
    "    vec2 side = vec2(-dir.y, dir.x);\n"
    "    float amp = uSway * (0.5 + fract(t.z * 7.31 + s.y * 3.3));\n"
    "    p += amp * (dir * sin(th) + side * (0.45 * cos(th)));\n"
    /* WHERE IT COMES TO REST: the same expression at the end of the fall. The whole fall
       stands on the ground there, so it is the dial's length over a hill as over a
       valley, and it ends on the ground */
    "    vec2 land = gp + amp * (dir * sin(th1) + side * (0.45 * cos(th1)));\n"
    "    float gy = ground(land);\n"
    /* mostly small, a few large: the square of a seed */
    "    float size = uSize * (0.55 + 0.95 * t.z * t.z);\n"
    /* lifted by its own radius (half the size, see r below), so a resting flake sits on
       the ground rather than in it */
    "    vec3 centre = vec3(p.x, gy + 0.5 * size + y, p.y);\n"
    /* THE MAP'S EDGE. Beyond the play rectangle there is no ground, only the clear
       colour, so the snow fades out over the last cell and a half. What matters is the
       ground SEEN BEHIND the flake, not the ground under it: a flake a few cells up
       projects several cells further up the screen than its landing point, and near
       the far edge that is over the void. So the eye's ray through the flake is carried
       on to the ground plane, and the nearest of that point, the flake's own column and
       its landing point to the edge decides the fade. */
    "    float dy = max(uCamPos.y - centre.y, 0.05);\n"
    "    vec2 behind = centre.xz + (centre.xz - uCamPos.xz) * ((centre.y - gy) / dy);\n"
    "    float inMap = smoothstep(0.0, 1.5, min(inside(behind), min(inside(p), inside(gp))));\n"
    "    vec4 c0 = gl_ModelViewProjectionMatrix * vec4(centre, 1.0);\n"
    "    vec4 c1 = gl_ModelViewProjectionMatrix * vec4(centre + uUp * size, 1.0);\n"
    "    vec3 toEye = uCamPos - centre;\n"
    "    float d = length(toEye);\n"
    "    vec4 cb = gl_ModelViewProjectionMatrix * vec4(centre + toEye * (size / max(d, 0.001)), 1.0);\n"
    /* AT REST it fades out over the settle time, smoothly from full to nothing; open
       water does not hold a flake, so there it is gone within a third of a second. The
       field that says where the water is is the one the light pass masks the wet term
       with, asked at the resting point */
    "    float wet = wetAt(land);\n"
    "    float settle = max(mix(uSettle, uSettleWater, wet), 0.0001);\n"
    "    float lie = 1.0 - smoothstep(0.0, 1.0, rest / settle);\n"
    /* fade in at the top of the volume (the respawn), out as it settles, out close to
       the eye, a little fainter toward the far edge of the view, and in or out one by
       one at the end of the drawn range. With no rest at all (uEndFade 1) it fades over
       the last tenth of the fall instead, as it did before a flake could rest */
    "    vFade = smoothstep(0.0, 0.08, ph) * (1.0 - uEndFade * smoothstep(0.90, 1.0, ph)) * lie\n"
    "          * smoothstep(uNear, uNear * 2.5, d) * inMap\n"
    "          * (1.0 - 0.45 * smoothstep(0.85, 1.6, d / uLook))\n"
    "          * clamp((uCount - idx) / 64.0, 0.0, 1.0);\n"
    "    vBright = 0.82 + 0.18 * fract(t.z * 13.7 + sw * 5.1);\n"
    "    vUV = c;\n"
    "    if (c0.w <= 0.05 || c1.w <= 0.05 || cb.w <= 0.05 || vFade <= 0.002)\n"
    "        { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); vFade = 0.0; return; }\n"
    /* the radius in pixels, with its floor: alpha pays for what the floor added */
    "    float r = 0.5 * length((c1.xy / c1.w - c0.xy / c0.w) * uHalfVP);\n"
    "    if (r < uMinPx) { vFade *= (r * r) / (uMinPx * uMinPx); r = uMinPx; }\n"
    /* and a ceiling: a flake brushing the lens would otherwise fill a tenth of the
       screen with a grey disc */
    "    r = min(r, uMaxPx);\n"
    "    gl_Position = c0 + vec4(c * (r / uHalfVP) * c0.w, 0.0, 0.0);\n"
    /* the depth up to a flake's width nearer the eye: the sprite is flat across the view,
       and on a slope that rises toward the camera the ground in front of a resting
       flake's lower half would otherwise be nearer than the flake's centre. Only near
       the ground, easing in over the last two flake widths of the fall and whole at
       rest: a flake in the air keeps its own depth, so it does not draw in front of the
       edge of a unit or a building it is just behind */
    "    float pull = clamp(1.0 - y / (2.0 * size), 0.0, 1.0);\n"
    "    gl_Position.z = mix(c0.z / c0.w, cb.z / cb.w, pull) * c0.w;\n"
    "}\n";

const char* SNOW_FS =
    "#version 120\n"
    "varying vec2 vUV; varying float vFade; varying float vBright; uniform vec4 uColor;\n"
    "void main() {\n"
    "    float a = 1.0 - smoothstep(0.30, 1.0, length(vUV));\n"
    "    gl_FragColor = vec4(uColor.rgb * vBright, uColor.a * a * vFade);\n"
    "}\n";

/* The lattice, built once. A fixed LCG rather than rand(): the seeds must be the same
   on every machine and every run, and rand() promises neither. Every flake's seeds are
   independent, so the first n of the lattice are as evenly spread as all of it, which
   is what lets the drawn count change without moving a flake. */
void snow_boot(void)
{
    if (!g_snowVerts.empty() || g_snowBuf) return;
    g_snowVerts.resize((size_t)SNOW_LATTICE * 4 * 8);
    unsigned lcg = 0x5EED5A0Du;
    static const float cx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
    static const float cy[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
    for (int i = 0; i < SNOW_LATTICE; i++) {
        float s[6];
        for (int k = 0; k < 6; k++) {
            lcg = lcg * 1664525u + 1013904223u;
            s[k] = (float)(lcg >> 8) * (1.0f / 16777216.0f);
        }
        /* the index rides in w beside the fourth seed; a float holds both exactly
           while the index stays far below 2^24 */
        const float w = (float)i + s[3] * 0.99f;
        for (int v = 0; v < 4; v++) {
            float* p = &g_snowVerts[((size_t)i * 4 + v) * 8];
            p[0] = s[0]; p[1] = s[1]; p[2] = s[2]; p[3] = w;
            p[4] = cx[v]; p[5] = cy[v]; p[6] = s[4]; p[7] = s[5];
        }
    }
    /* Into a static buffer once, so no frame sends it again. A driver without buffer
       objects, or one that made a store of the wrong size, keeps the client array, which
       draws the same picture and sends the lattice each frame. */
    if (!g_snowBufTried) {
        g_snowBufTried = 1;
        if (grass_buf_load()) {
            const FxGLsizeiptr bytes = (FxGLsizeiptr)(g_snowVerts.size() * sizeof(float));
            GLint got = 0;
            gr_glGenBuffers(1, &g_snowBuf);
            gr_glBindBuffer(GL_ARRAY_BUFFER, g_snowBuf);
            gr_glBufferData(GL_ARRAY_BUFFER, bytes, &g_snowVerts[0], GL_STATIC_DRAW);
            gr_glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &got);
            gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
            if ((FxGLsizeiptr)got != bytes) {
                gr_glDeleteBuffers(1, &g_snowBuf);
                g_snowBuf = 0;
            } else {
                std::vector<float>().swap(g_snowVerts);
            }
        }
        fprintf(stderr, "SNOW|lattice|%d flakes|%s\n", SNOW_LATTICE,
                g_snowBuf ? "static buffer" : "client array");
    }
}

void snow_ground_send(int j0, int j1)
{
    const int w = g_snowGroundW;
    /* on unit 1, where the draw binds it, so unit 0's binding is left as it was */
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, g_snowGroundTex);
    GLint align = 4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &align);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, j0, w, j1 - j0 + 1, GL_LUMINANCE, GL_UNSIGNED_SHORT,
                    &g_snowGroundPx[(size_t)j0 * w]);
    glPixelStorei(GL_UNPACK_ALIGNMENT, align);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
}

/* the cells a pad moved, or 0 when the whole texture has to be rebuilt */
int snow_ground_patch(const unsigned* key)
{
    for (int k = 0; k < 12; k++)
        if (k != 6 && k != 8 && key[k] != g_snowGroundKey[k]) return 0;
    if (key[6] == g_snowGroundKey[6] || g_snowGroundLoose || !g_snowGroundOk) return 0;
    if (!ground_rev_current() || g_groundWholeSeq > g_snowGroundSeq) return 0;
    const int R = SNOW_GROUND_RES, w = g_snowGroundW, h = g_snowGroundH;
    if (g_snowGroundPx.size() != (size_t)w * h || w != g_mapW * R + 1 || h != g_mapH * R + 1) return 0;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    const float lo = g_snowGroundLo, span = g_snowGroundSpan;
    int cells = 0, texels = 0, j0 = h, j1 = -1;
    /* a texel on a cell's edge is redone when either cell beside it was stamped, so the
       scan reaches one cell past the play rectangle on every side */
    for (int z = g_mapY - 1; z <= g_mapY + g_mapH; z++) {
        if (z < 0 || z >= g_gridH) continue;
        for (int x = g_mapX - 1; x <= g_mapX + g_mapW; x++) {
            if (x < 0 || x >= g_gridW) continue;
            if (g_groundRev[(size_t)z * g_gridW + x] <= g_snowGroundSeq) continue;
            cells++;
            const int i0 = (x - g_mapX) * R, k0 = (z - g_mapY) * R;
            for (int j = k0 < 0 ? 0 : k0; j <= k0 + R && j < h; j++)
                for (int i = i0 < 0 ? 0 : i0; i <= i0 + R && i < w; i++) {
                    const float v = terrain_y((float)g_mapX + (float)i / (float)R,
                                              (float)g_mapY + (float)j / (float)R);
                    const float q = (v - lo) / span * 65535.0f + 0.5f;
                    if (q < 0.0f || q > 65535.5f) return 0;   /* out of range: whole */
                    g_snowGroundPx[(size_t)j * w + i] = (unsigned short)(q > 65535.0f ? 65535.0f : q);
                    texels++;
                    if (j < j0) j0 = j;
                    if (j > j1) j1 = j;
                }
        }
    }
    if (j1 >= j0) snow_ground_send(j0, j1);
    g_snowGroundSeq = g_groundSeq;
    const double ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0
                    / (double)SDL_GetPerformanceFrequency();
    fprintf(stderr, "SNOW|ground|patched|cells=%d|texels=%d|rows=%d|ms=%.2f\n",
            cells, texels, j1 >= j0 ? j1 - j0 + 1 : 0, ms);
    if (ground_patch_verify()) {
        /* OPENCNC3D_GROUND_PATCH_VERIFY: every texel sampled again, so a cell the stamps
           missed shows as a texel that differs from what the patch left */
        int bad = 0, worst = 0;
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) {
                const float v = terrain_y((float)g_mapX + (float)i / (float)R,
                                          (float)g_mapY + (float)j / (float)R);
                float q = (v - lo) / span * 65535.0f + 0.5f;
                q = q < 0.0f ? 0.0f : (q > 65535.0f ? 65535.0f : q);
                const int d = abs((int)(unsigned short)q - (int)g_snowGroundPx[(size_t)j * w + i]);
                if (d > 0) bad++;
                if (d > worst) worst = d;
            }
        fprintf(stderr, "SNOW|ground|verify|texels=%d|differ=%d|worst=%d\n", w * h, bad, worst);
    }
    return 1;
}

/* Returns whether the texture can be used. */
int snow_ground_sync(void)
{
    if (g_snowVtu <= 0 || g_mapW < 1 || g_mapH < 1) return 0;
    unsigned key[12];
    const float tb = g_terrainBase;
    key[0] = (unsigned)g_gridW; key[1] = (unsigned)g_gridH;
    key[2] = (unsigned)g_mapX;  key[3] = (unsigned)g_mapY;
    key[4] = (unsigned)g_mapW;  key[5] = (unsigned)g_mapH;
    key[6] = g_padEpoch;        key[7] = g_groundGen;
    key[8] = terrain_surface_generation();
    key[9] = water_plane_epoch();
    memcpy(&key[10], &tb, sizeof key[10]);
    key[11] = ra3d_flat_ground() ? 1u : 0u;
    if (g_snowGroundTex && !memcmp(key, g_snowGroundKey, sizeof key)) return g_snowGroundOk;
    if (g_snowGroundTex && snow_ground_patch(key)) {
        memcpy(g_snowGroundKey, key, sizeof key);
        return g_snowGroundOk;
    }
    memcpy(g_snowGroundKey, key, sizeof key);

    const Uint64 t0 = SDL_GetPerformanceCounter();
    const int R = SNOW_GROUND_RES;
    const int w = g_mapW * R + 1, h = g_mapH * R + 1;
    std::vector<float> hv((size_t)w * h);
    float lo = 1e30f, hi = -1e30f;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            const float v = terrain_y((float)g_mapX + (float)i / (float)R,
                                      (float)g_mapY + (float)j / (float)R);
            hv[(size_t)j * w + i] = v;
            if (v < lo) lo = v;
            if (v > hi) hi = v;
        }
    float span = hi - lo;
    if (span < 0.01f) span = 0.01f;
    std::vector<unsigned short>& px = g_snowGroundPx;
    px.resize(hv.size());
    for (size_t i = 0; i < hv.size(); i++) {
        float q = (hv[i] - lo) / span * 65535.0f + 0.5f;
        px[i] = (unsigned short)(q < 0.0f ? 0.0f : (q > 65535.0f ? 65535.0f : q));
    }
    /* on unit 1, where the draw binds it, so unit 0's binding is left as it was */
    glActiveTexture(GL_TEXTURE1);
    if (!g_snowGroundTex) glGenTextures(1, &g_snowGroundTex);
    glBindTexture(GL_TEXTURE_2D, g_snowGroundTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    GLint align = 4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &align);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
    if (w == g_snowGroundW && h == g_snowGroundH)
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_LUMINANCE, GL_UNSIGNED_SHORT, &px[0]);
    else
        glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE16, w, h, 0, GL_LUMINANCE, GL_UNSIGNED_SHORT, &px[0]);
    glPixelStorei(GL_UNPACK_ALIGNMENT, align);
    GLint bits = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_LUMINANCE_SIZE, &bits);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    g_snowGroundW = w; g_snowGroundH = h;
    g_snowGroundSeq = g_groundSeq;
    g_snowGroundLoose = 0;
    /* u = (x - mapX) * R / w + 0.5 / w, the centre of the texel on the sample */
    g_snowGroundUV[0] = (float)R / (float)w;
    g_snowGroundUV[1] = (0.5f - (float)g_mapX * (float)R) / (float)w;
    g_snowGroundUV[2] = (float)R / (float)h;
    g_snowGroundUV[3] = (0.5f - (float)g_mapY * (float)R) / (float)h;
    g_snowGroundLo = lo;
    g_snowGroundSpan = span;
    /* eight bits would still place a flake to a hundredth or two of a cell over the
       few cells a map's heights span, so a driver that keeps fewer is used as it is */
    g_snowGroundOk = bits > 0 ? 1 : 0;
    const double ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0
                    / (double)SDL_GetPerformanceFrequency();
    fprintf(stderr, "SNOW|ground|%dx%d|res=%d|range=%.3f..%.3f|bits=%d|ms=%.2f\n",
            w, h, R, lo, lo + span, (int)bits, ms);
    return g_snowGroundOk;
}

/* Called from draw_frame with the rain, after the combat effects and before the shroud
   blanket, in the world's own projection. Draws nothing unless the snow is live. */
/* The program, linked once. Vertex texture units are asked first, and the reads this GL
   cannot do are left out of the shader (SNOW_GROUND needs one unit, SNOW_WATER a second),
   so a GL without them still draws the snow, ending at the terrain's zero. */
GLuint snow_link(void)
{
    GLint u = 0;
    glGetIntegerv(GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS, &u);
    g_snowVtu = (int)u;
    if (g_snowVtu < 2)
        fprintf(stderr, "SNOW|ground|this GL has %d vertex texture units: %s\n", g_snowVtu,
                g_snowVtu <= 0 ? "the snow ends at the terrain's zero" : "the ground but no water test");
    std::string vs = "#version 120\n";
    vs += g_snowVtu >= 1 ? "#define SNOW_GROUND 1\n" : "#define SNOW_GROUND 0\n";
    vs += g_snowVtu >= 2 ? "#define SNOW_WATER 1\n" : "#define SNOW_WATER 0\n";
    vs += SNOW_VS_BODY;
    return rain_link(vs.c_str(), SNOW_FS, "snow");
}

void snow_draw(void)
{
    /* every frame, drawn or not, so a relief move between pad changes is never missed */
    snow_ground_watch();
    const int live = snow_live();
    if (g_snowLogged != live) {
        g_snowLogged = live;
        fprintf(stderr, "SNOW|%s|theater=%s|amount=%.2f|size=%.3f|speed=%.2f\n",
                live ? "on" : "off", g_pack.theater, g_fx.snow_amount, g_fx.snow_size,
                g_fx.snow_speed);
    }
    if (!live) return;
    if (!g_snowProg && !g_snowProgTried) {
        g_snowProgTried = 1;
        g_snowProg = snow_link();
    }
    if (!g_snowProg) return;
    snow_boot();

    GLint vp[4] = { 0, 0, 0, 0 };
    glGetIntegerv(GL_VIEWPORT, vp);
    if (vp[2] < 1 || vp[3] < 1) return;

    /* THE ZOOM IS THE DISTANCE FROM THE EYE TO THE GROUND IT LOOKS AT. The camera rides
       the terrain, so the visible rectangle grows and shrinks by a cell or so as the view
       crosses a rise, while the eye-to-ground distance is the rig's own zoom and holds
       still under a pan. */
    const float ty = terrain_y(g_camX, g_camZ);
    const float lx = g_fxCamPos[0] - g_camX, ly = g_fxCamPos[1] - ty, lz = g_fxCamPos[2] - g_camZ;
    float look = sqrtf(lx * lx + ly * ly + lz * lz);
    if (look < 1.0f) look = 1.0f;
    const float zoom = snow_zoom(look);
    const float height = snow_height_at(look);

    float aspect = (float)vp[2] / (float)vp[3];
    if (aspect < 1.0f) aspect = 1.0f;
    const float drift = g_fx.snow_drift > 0.0f ? g_fx.snow_drift : 0.0f;
    const float sway = g_fx.snow_sway > 0.0f ? g_fx.snow_sway : 0.0f;
    /* THE PERIOD IS FIXED for every zoom the rig allows: the tight period of its
       farthest view, with a tenth more for the terrain under the camera. Only a camera
       pulled back beyond that (none the player drives) grows it again. */
    const float lookFar = 1.1f * DIST_MAX_OURS / 256.0f;
    const float period = snow_period_at(look > lookFar ? look : lookFar, aspect, drift, sway);
    /* HOW MANY: a square law of the dial in a tight lattice, so the bottom of the dial is
       a few flakes drifting rather than a thin storm, then as many more as the fixed
       period's extra area needs to hold that density over the view */
    float dens = g_fx.snow_amount;
    if (dens > 1.0f) dens = 1.0f;
    const float tight = snow_period_at(look, aspect, drift, sway);
    float count = (float)SNOW_DENSE * dens * dens * (period / tight) * (period / tight);
    {
        /* the rest the lattice can hold with this many in the air at the rig's nearest
           zoom (snow_settle_held); the rig's distance is in leptons, 256 a cell */
        const float lookNear = dist_min_now() / 256.0f;
        const float tightNear = snow_period_at(lookNear, aspect, drift, sway);
        const float need = (float)SNOW_DENSE * dens * dens * (period / tightNear) * (period / tightNear);
        g_snowSettle = snow_settle_held(need, (float)(SNOW_LATTICE - SNOW_COUNT_RAMP));
        if (g_snowSettle != g_snowSettleLogged) {
            g_snowSettleLogged = g_snowSettle;
            fprintf(stderr, "SNOW|settle|dial=%.2f|held=%.2f|nearest=%.0f of %d\n",
                    snow_settle_dial(), g_snowSettle, need / snow_air_share(g_snowSettle) + 0.5f * SNOW_COUNT_RAMP,
                    SNOW_LATTICE);
        }
    }
    /* and as many more as the flakes lying on the ground take out of the air */
    count /= snow_air_share(g_snowSettle);
    if (count < 0.5f) return;
    count += 0.5f * (float)SNOW_COUNT_RAMP;   /* the ramp's half below the count */
    if (count > (float)SNOW_LATTICE) count = (float)SNOW_LATTICE;
    int n = (int)ceilf(count);
    if (n > SNOW_LATTICE) n = SNOW_LATTICE;

    const float cx = 0.5f * (g_viewX0 + g_viewX1), cz = 0.5f * (g_viewZ0 + g_viewZ1);
    /* the wind: a compass bearing, read the same way the rain, the clouds and the
       current read theirs */
    const float rad = g_fx.snow_wind * (3.14159265358979f / 180.0f);
    /* THE FLOOR is a pixel and a half of the scene target, the grid the anti-aliasing
       jitters on. THE CEILING is a size on the display, so it counts window points:
       on a Retina backing a point is two pixels, and a ceiling in pixels would clip the
       nearest flakes to half their size. */
    float ss = (g_fxNativeA.h > 0 && g_fxScene.h > 0) ? (float)g_fxScene.h / (float)g_fxNativeA.h : 1.0f;
    if (ss < 1.0f) ss = 1.0f;
    const float pt = g_fxHidpi > 1 ? (float)g_fxHidpi : 1.0f;

    fx_glUseProgram(g_snowProg);
    fx_set2f(g_snowProg, "uCentre", cx, cz);
    fx_set1f(g_snowProg, "uPeriod", period);
    fx_set1f(g_snowProg, "uHeight", height);
    fx_set1f(g_snowProg, "uCount", count);
    {
        /* each speed's fall, its cycle of fall and rest, and the clock folded by it */
        GLint l = fx_glGetUniformLocation(g_snowProg, "uFalls");
        if (l >= 0) fx_glUniform4f(l, snow_fall_secs(0), snow_fall_secs(1), snow_fall_secs(2), snow_fall_secs(3));
        l = fx_glGetUniformLocation(g_snowProg, "uCycles");
        if (l >= 0) fx_glUniform4f(l, snow_cycle_secs(0), snow_cycle_secs(1), snow_cycle_secs(2), snow_cycle_secs(3));
        l = fx_glGetUniformLocation(g_snowProg, "uTimes");
        if (l >= 0) fx_glUniform4f(l, snow_time(0), snow_time(1), snow_time(2), snow_time(3));
    }
    {
        /* the rest: the dial on the ground, a third of a second at most on open water,
           and with no rest at all the old fade over the last tenth of the fall, reached
           smoothly as the dial goes below a quarter of a second */
        const float settle = g_snowSettle;
        float endFade = 1.0f - settle / 0.25f;
        if (endFade < 0.0f) endFade = 0.0f;
        fx_set1f(g_snowProg, "uSettle", settle);
        fx_set1f(g_snowProg, "uSettleWater", settle < 0.3f ? settle : 0.3f);
        fx_set1f(g_snowProg, "uEndFade", endFade);
    }
    /* the ground's height and the water field, read in the vertex shader (units 1 and 2;
       the snow uses no texture of its own on unit 0) */
    const int groundOn = snow_ground_sync();
    /* The field is the coastline of the map's water cells, built from the cut whichever
       sea draws it, and the light pass keeps it current with or without the Enhanced
       sea; so the test does not ask for the sea, only for this map's field. */
    const int waterOn = (g_snowVtu >= 2 && g_waterFieldTex && g_gridW > 0 && g_gridH > 0
                         && !strcmp(g_waterFieldScen, g_pack.scen)) ? 1 : 0;
    if (waterOn != g_snowWaterLogged) {
        g_snowWaterLogged = waterOn;
        fprintf(stderr, "SNOW|water|%s\n", waterOn ? "field" : "none");
    }
    fx_set1i(g_snowProg, "uGround", 1);
    fx_set1f(g_snowProg, "uGroundOn", groundOn ? 1.0f : 0.0f);
    fx_set2f(g_snowProg, "uGroundRange", g_snowGroundLo, g_snowGroundSpan);
    {
        GLint l = fx_glGetUniformLocation(g_snowProg, "uGroundUV");
        if (l >= 0) fx_glUniform4f(l, g_snowGroundUV[0], g_snowGroundUV[1], g_snowGroundUV[2], g_snowGroundUV[3]);
    }
    fx_set1i(g_snowProg, "uWater", 2);
    fx_set1f(g_snowProg, "uWaterOn", waterOn ? 1.0f : 0.0f);
    fx_set2f(g_snowProg, "uWaterScale", g_gridW > 0 ? 1.0f / (float)g_gridW : 0.0f,
                                        g_gridH > 0 ? 1.0f / (float)g_gridH : 0.0f);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, groundOn ? g_snowGroundTex : 0);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, waterOn ? g_waterFieldTex : 0);
    glActiveTexture(GL_TEXTURE0);
    fx_set2f(g_snowProg, "uDrift", sinf(rad) * drift, -cosf(rad) * drift);
    fx_set1f(g_snowProg, "uSway", sway);
    fx_set1f(g_snowProg, "uFlutter", g_fx.snow_flutter > 0.1f ? g_fx.snow_flutter : 0.1f);
    fx_set1f(g_snowProg, "uSize", g_fx.snow_size * zoom);
    fx_set1f(g_snowProg, "uMinPx", 0.75f * ss);
    fx_set1f(g_snowProg, "uMaxPx", 9.0f * ss * pt);
    fx_set2f(g_snowProg, "uHalfVP", 0.5f * (float)vp[2], 0.5f * (float)vp[3]);
    fx_set3f(g_snowProg, "uUp", g_bbUp[0], g_bbUp[1], g_bbUp[2]);
    fx_set3f(g_snowProg, "uCamPos", g_fxCamPos[0], g_fxCamPos[1], g_fxCamPos[2]);
    /* the near fade follows the zoom as well: a fixed cell and a half, right for the
       rain at the standard view, emptied the bottom of the screen zoomed in, where the
       ground nearest the camera is only a few cells from the eye */
    fx_set1f(g_snowProg, "uNear", 0.10f * look);
    fx_set1f(g_snowProg, "uLook", look);
    {
        /* the play rectangle inset by its rim ring, which is always shroud */
        GLint l = fx_glGetUniformLocation(g_snowProg, "uRect");
        if (l >= 0) fx_glUniform4f(l, (float)(g_mapX + 1), (float)(g_mapY + 1),
                                   (float)(g_mapX + g_mapW - 1), (float)(g_mapY + g_mapH - 1));
    }
    {
        /* white with the faintest cool cast, a little below 1 so the light pass's lift on
           a sunward slope takes a flake's core to white at most, not into the bloom */
        float a = g_fx.snow_opacity;
        if (a > 1.0f) a = 1.0f;
        GLint l = fx_glGetUniformLocation(g_snowProg, "uColor");
        if (l >= 0) fx_glUniform4f(l, 0.90f, 0.92f, 0.95f, a);
    }

    glDisable(GL_TEXTURE_2D);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    const GLsizei stride = 8 * (GLsizei)sizeof(float);
    const char* src = 0;
    if (g_snowBuf) gr_glBindBuffer(GL_ARRAY_BUFFER, g_snowBuf);
    else           src = (const char*)&g_snowVerts[0];
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glVertexPointer(4, GL_FLOAT, stride, src);
    glTexCoordPointer(4, GL_FLOAT, stride, src + 4 * sizeof(float));
    glDrawArrays(GL_QUADS, 0, n * 4);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    /* every other array in this renderer is a client array: nothing may find a buffer
       bound behind it */
    if (g_snowBuf) gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);

    fx_glUseProgram(0);
    /* exactly the state the effects pass left: depth writes on, blend off, white */
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

/* ---------- sky3d_mod.h ---------- */

GLuint g_sky3dTex   = 0;
int    g_sky3dMips  = 0;
int    g_sky3dFace  = 0;
float  g_sky3dSH[9][3];
bool   g_sky3dHave  = false;

void sky3d_load(const char* path)
{
    if (!path || !*path)
        return;
    FILE* f = fopen(path, "rb");
    if (!f) {
        /* Not an error and not worth a warning: a build without a sky pack draws the
           two-colour fill, which is a complete picture and was the only picture until
           recently. The observer line in the model dump is where its absence shows. */
        return;
    }
    char magic[8];
    unsigned h[8];
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, SKY3D_MAGIC, 8) != 0
        || fread(h, 4, 8, f) != 8) {
        fprintf(stderr, "sky: %s is not a sky pack\n", path);
        fclose(f);
        return;
    }
    if (h[0] != 1) {
        fprintf(stderr, "sky: %s is format %u and this build reads 1 -- re-run "
                        "game/bake_sky.py\n", path, h[0]);
        fclose(f);
        return;
    }
    const int face = (int)h[1], mips = (int)h[2], nsh = (int)h[3];
    if (face < 4 || mips < 1 || mips > 16 || nsh != 9) {
        fprintf(stderr, "sky: %s has %d mips of %d and %d harmonics, which is outside "
                        "what this reads\n", path, mips, face, nsh);
        fclose(f);
        return;
    }
    for (int i = 0; i < 9; i++) {
        float c[4];
        if (fread(c, 4, 4, f) != 4) { fclose(f); return; }
        g_sky3dSH[i][0] = c[0]; g_sky3dSH[i][1] = c[1]; g_sky3dSH[i][2] = c[2];
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_CUBE_MAP, tex);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    /* THE LEVEL RANGE IS DECLARED, not left to the driver to work out. The chain stops
       at four texels a side rather than at one, so without this a driver is entitled to
       call the texture incomplete and sample black -- which looks exactly like a sky
       that failed to load and is a miserable thing to debug. */
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_BASE_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL, mips - 1);

    /* THREE CHANNELS. A sky has no alpha and the baker does not write one; reading
       four here is what made a 1.5 MB pack look truncated at the first level. */
    std::vector<unsigned char> buf;
    bool ok = true;
    for (int m = 0; m < mips && ok; m++) {
        const int n = face >> m;
        buf.resize((size_t)n * n * 3);
        for (int fi = 0; fi < 6 && ok; fi++) {
            if (fread(&buf[0], 1, buf.size(), f) != buf.size()) { ok = false; break; }
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + fi, m, GL_RGB8, n, n, 0,
                         GL_RGB, GL_UNSIGNED_BYTE, &buf[0]);
        }
    }
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    fclose(f);

    if (!ok) {
        fprintf(stderr, "sky: %s ends early -- truncated, or the baker is still "
                        "writing it\n", path);
        glDeleteTextures(1, &tex);
        return;
    }
    g_sky3dTex  = tex;
    g_sky3dMips = mips;
    g_sky3dFace = face;
    g_sky3dHave = true;
    printf("SKY|%s|%d faces of %d|%d levels|ambient %.2f %.2f %.2f\n",
           path, 6, face, mips, g_sky3dSH[0][0], g_sky3dSH[0][1], g_sky3dSH[0][2]);
    fflush(stdout);
}

/* Called from game_shutdown, because game_boot loads the sky every mission and a second
   load would otherwise orphan the first cube map rather than replace it. */
void sky3d_free(void)
{
    if (g_sky3dTex)
        glDeleteTextures(1, &g_sky3dTex);
    g_sky3dTex  = 0;
    g_sky3dMips = 0;
    g_sky3dFace = 0;
    g_sky3dHave = false;
}

/* ---------- bounce_mod.h ---------- */

GLuint   g_bounceTex = 0;
unsigned g_bounceSig = 0;
bool     g_bounceSigOk = false;
int      g_bounceCellsW = 0, g_bounceCellsH = 0;
int      g_bounceW = 0, g_bounceH = 0, g_bounceRes = BOUNCE_RES;

/* THE LIGHT ON LEVEL GROUND OVER ITS SKY PART, exactly as the light pass lights level
   ground under unified daylight: the sky is terrain_ambient x sky fill, the sun is its
   energy times the sine of its height, the second sun likewise and unshadowed. */
void bounce_ground_light(float* sunR, float* sun2R)
{
    fx_sun_dir();
    float sky = g_fx.terrain_ambient * fx_sky_energy();
    if (sky < 0.05f) sky = 0.05f;
    const float up1 = g_fxSunDir[1] < 0.0f ? -g_fxSunDir[1] : 0.0f;
    const float up2 = g_fxSecondSunDir[1] < 0.0f ? -g_fxSecondSunDir[1] : 0.0f;
    *sunR = fx_sun_energy() * up1 / sky;
    *sun2R = fx_second_sun_energy() * up2 / sky;
}

/* A separable Gaussian over a w x h RGB float field, sigma in texels. Clamped at the
   map's edge by renormalising the kernel, so the border keeps its own colour rather
   than fading toward black. */
void bounce_blur(std::vector<float>& f, int w, int h, float sigma)
{
    if (sigma < 0.3f) return;
    int rad = (int)ceilf(sigma * 3.0f);
    if (rad > 32) rad = 32;
    std::vector<float> k((size_t)rad * 2 + 1);
    for (int i = -rad; i <= rad; i++)
        k[(size_t)(i + rad)] = expf(-(float)(i * i) / (2.0f * sigma * sigma));
    std::vector<float> t(f.size(), 0.0f);
    for (int pass = 0; pass < 2; pass++) {
        const std::vector<float>& src = pass ? t : f;
        std::vector<float>& dst = pass ? f : t;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                float a[3] = { 0.0f, 0.0f, 0.0f }, ws = 0.0f;
                for (int i = -rad; i <= rad; i++) {
                    const int xx = pass ? x : x + i, yy = pass ? y + i : y;
                    if (xx < 0 || xx >= w || yy < 0 || yy >= h) continue;
                    const float kw = k[(size_t)(i + rad)];
                    const float* s = &src[((size_t)yy * w + xx) * 3];
                    a[0] += s[0] * kw; a[1] += s[1] * kw; a[2] += s[2] * kw;
                    ws += kw;
                }
                float* d = &dst[((size_t)y * w + x) * 3];
                d[0] = a[0] / ws; d[1] = a[1] / ws; d[2] = a[2] / ws;
            }
    }
}

/* Once a frame, before the world is drawn. */
void bounce_frame(void)
{
    if (!bounce_wanted())
        return;
    const int CW = g_gridW > 0 ? g_gridW : 64, CH = g_gridH > 0 ? g_gridH : 64;
    /* Kept between frames: this runs every frame and only rarely finds a change. */
    static std::vector<unsigned char> cell, have;
    cell.assign((size_t)CW * CH * 3, 0);
    have.assign((size_t)CW * CH, 0);
    if (ra3d_radar_on()) {
        /* EVERY CELL OF THE MAP IS PAINTED, black ones included: an indoor mission's
           pits are cells whose painting is black, and black is what they throw back.
           Only the margin past the map's own rectangle is left to the fill below; a
           pit taken for the margin lit the walls over it as if a floor lay beneath. */
        const int n = ra3d_radar_count();
        for (int i = 0; i < n; i++) {
            int x, y; unsigned char rgb[3];
            ra3d_radar_cell(i, &x, &y, rgb);
            if (x < 0 || y < 0 || x >= CW || y >= CH) continue;
            const size_t c = (size_t)y * CW + x;
            memcpy(&cell[c * 3], rgb, 3);
            have[c] = 1;
        }
    } else {
        const int ts = terrain_texset_drawn();
        for (size_t i = 0; i < g_pack.cell.size(); i++) {
            const PackCell& pc = g_pack.cell[i];
            if (pc.x < 0 || pc.y < 0 || pc.x >= CW || pc.y >= CH) continue;
            const size_t c = (size_t)pc.y * CW + pc.x;
            const unsigned char* a = pc.avg[(ts >= 0 && ts < 4) ? ts : 0];
            /* A cell with any water in it is half sea, which reflects little: the radar
               paints such a cell as water outright, this only leans it that way. */
            static const unsigned char WATER[3] = { 28, 51, 74 };
            for (int k = 0; k < 3; k++)
                cell[c * 3 + k] = pc.holes ? (unsigned char)((a[k] + WATER[k] + 1) / 2) : a[k];
            have[c] = 1;
        }
    }

    const bool snow = fx_snow_terrain(), desert = fx_desert_terrain();
    const float bright = g_fx.terrain_brightness * (snow ? g_fx.snow_brightness : desert ? g_fx.sand_brightness : 1.0f);
    const float contrast = g_fx.terrain_contrast * (snow ? g_fx.snow_contrast : desert ? g_fx.sand_contrast : 1.0f);
    const float sat = snow ? g_fx.snow_saturation : 1.0f;
    float bal[3];
    fx_terrain_colour_balance(bal);

    unsigned sig = 2166136261u;
    #define BOUNCE_MIX(v) do { sig ^= (unsigned)(v); sig *= 16777619u; } while (0)
    BOUNCE_MIX(CW); BOUNCE_MIX(CH);
    for (size_t i = 0; i < cell.size(); i++) BOUNCE_MIX(cell[i]);
    for (size_t i = 0; i < have.size(); i++) BOUNCE_MIX(have[i]);
    BOUNCE_MIX((unsigned)(bright * 1000.0f)); BOUNCE_MIX((unsigned)(contrast * 1000.0f));
    BOUNCE_MIX((unsigned)(sat * 1000.0f));
    BOUNCE_MIX((unsigned)(bal[0] * 1000.0f)); BOUNCE_MIX((unsigned)(bal[1] * 1000.0f));
    BOUNCE_MIX((unsigned)(bal[2] * 1000.0f));
    BOUNCE_MIX((unsigned)(g_fx.bounce_spread * 100.0f));
    #undef BOUNCE_MIX
    if (g_bounceTex && g_bounceSigOk && sig == g_bounceSig)
        return;
    g_bounceSig = sig;
    g_bounceSigOk = true;

    /* Each cell's colour graded the way the light pass grades a terrain pixel, then
       decoded to linear light. A cell outside the map's rectangle (the margin, which
       nothing paints) takes the mean of the cells that are painted, so the edge does not
       darken toward nothing. */
    std::vector<float> lin((size_t)CW * CH * 3, 0.0f);
    double mean[3] = { 0.0, 0.0, 0.0 };
    long nHave = 0;
    for (size_t c = 0; c < have.size(); c++) {
        if (!have[c]) continue;
        float g[3] = { cell[c * 3] / 255.0f, cell[c * 3 + 1] / 255.0f, cell[c * 3 + 2] / 255.0f };
        if (sat != 1.0f) {
            const float l = 0.299f * g[0] + 0.587f * g[1] + 0.114f * g[2];
            for (int k = 0; k < 3; k++) g[k] = l + (g[k] - l) * sat;
        }
        for (int k = 0; k < 3; k++) {
            float v = g[k] * bright;
            v = (v - 0.5f) * contrast + 0.5f;
            v *= bal[k];
            if (v < 0.0f) v = 0.0f;
            if (v > 1.0f) v = 1.0f;
            lin[c * 3 + k] = bounce_srgb_to_linear(v);
            mean[k] += lin[c * 3 + k];
        }
        nHave++;
    }
    for (int k = 0; k < 3; k++) mean[k] = nHave ? mean[k] / (double)nHave : 0.1;
    for (size_t c = 0; c < have.size(); c++)
        if (!have[c])
            for (int k = 0; k < 3; k++) lin[c * 3 + k] = (float)mean[k];

    int res = BOUNCE_RES;
    while (res > 1 && (CW * res > BOUNCE_MAX_SIDE || CH * res > BOUNCE_MAX_SIDE)) res--;
    const int W = CW * res, H = CH * res;
    std::vector<float> f((size_t)W * H * 3);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            memcpy(&f[((size_t)y * W + x) * 3], &lin[((size_t)(y / res) * CW + x / res) * 3], 3 * sizeof(float));
    bounce_blur(f, W, H, g_fx.bounce_spread * (float)res);

    std::vector<unsigned char> px((size_t)W * H * 4);
    double meanS = 0.0;
    for (size_t i = 0; i < (size_t)W * H; i++) {
        for (int k = 0; k < 3; k++)
            px[i * 4 + k] = (unsigned char)(bounce_linear_to_srgb(f[i * 3 + k]) * 255.0f + 0.5f);
        px[i * 4 + 3] = 255;
        meanS += 0.2126 * px[i * 4] + 0.7152 * px[i * 4 + 1] + 0.0722 * px[i * 4 + 2];
    }
    meanS /= 255.0 * (double)((size_t)W * H);
    /* The CPU's copy holds what the card holds, quantised the same way, so a soldier and
       the hull beside him read the same ground. */
    g_bounceAlb.resize((size_t)W * H * 3);
    for (size_t i = 0; i < (size_t)W * H; i++)
        for (int k = 0; k < 3; k++) g_bounceAlb[i * 3 + k] = px[i * 4 + k] / 255.0f;
    g_bounceW = W; g_bounceH = H; g_bounceRes = res;
    g_bounceCellsW = CW; g_bounceCellsH = CH;

    if (!g_bounceTex) {
        glGenTextures(1, &g_bounceTex);
        glBindTexture(GL_TEXTURE_2D, g_bounceTex);
        /* CLAMP_TO_EDGE: a sample past the map takes the border texel, the map edge's
           own ground. */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    } else {
        glBindTexture(GL_TEXTURE_2D, g_bounceTex);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
    glBindTexture(GL_TEXTURE_2D, 0);
    /* With it, the daylight on level ground over the sky's share (cloud left out) and
       what the mean ground throws up against the reference's: T in the rule above. */
    float sunR, sun2R;
    bounce_ground_light(&sunR, &sun2R);
    fprintf(stderr, "FX|bounce|ground map rebuilt: %dx%d cells (%s), %ld painted, %dx%d texels, "
                    "spread %.2f cells, mean albedo %.3f %.3f %.3f linear, luminance %.3f sRGB, "
                    "daylight %.2f of the sky, T %.2f, strength %.2f\n",
            CW, CH, ra3d_radar_on() ? "Red Alert sheet" : "pack cells", nHave, W, H,
            g_fx.bounce_spread, mean[0], mean[1], mean[2], meanS, 1.0f + sunR + sun2R,
            meanS * (1.0f + sunR + sun2R) / BOUNCE_REF, g_fx.bounce_strength);
    /* OPENCNC3D_BOUNCE_DUMP=<file.png>: the map as it was built, sRGB again for viewing,
       north up as the radar draws it. A check that it lines up with the ground. */
    if (const char* dump = getenv("OPENCNC3D_BOUNCE_DUMP")) {
        std::vector<unsigned char> rgb((size_t)W * H * 3);
        for (size_t i = 0; i < (size_t)W * H; i++)
            for (int k = 0; k < 3; k++) rgb[i * 3 + k] = px[i * 4 + k];
        write_png(dump, W, H, &rgb[0]);
    }
}

/* The blurred sRGB albedo under a world position in cells, bilinear as the card
   filters it. */
void bounce_albedo_at(float wx, float wz, float out[3])
{
    out[0] = out[1] = out[2] = 0.0f;
    if (g_bounceAlb.empty() || g_bounceW <= 0 || g_bounceH <= 0) return;
    const float fx = wx * (float)g_bounceRes - 0.5f, fz = wz * (float)g_bounceRes - 0.5f;
    int x0 = (int)floorf(fx), z0 = (int)floorf(fz);
    const float tx = fx - (float)x0, tz = fz - (float)z0;
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            int x = x0 + i, z = z0 + j;
            if (x < 0) x = 0;
            if (x >= g_bounceW) x = g_bounceW - 1;
            if (z < 0) z = 0;
            if (z >= g_bounceH) z = g_bounceH - 1;
            const float w = (i ? tx : 1.0f - tx) * (j ? tz : 1.0f - tz);
            const float* s = &g_bounceAlb[((size_t)z * g_bounceW + x) * 3];
            out[0] += s[0] * w; out[1] += s[1] * w; out[2] += s[2] * w;
        }
}

void bounce_light_uniforms(GLuint prog)
{
    if (!bounce_light_active()) return;
    fx_set1i(prog, "uBounceMap", 11);
    fx_set2f(prog, "uBounceXf", 1.0f / (float)g_bounceCellsW, 1.0f / (float)g_bounceCellsH);
    float sunR, sun2R;
    bounce_ground_light(&sunR, &sun2R);
    const float e[4] = { sunR, sun2R, g_fx.bounce_strength * BOUNCE_OLD_GREY, 1.0f / BOUNCE_REF };
    fx_set4fv(prog, "uBounceE", 1, e);
    if (fx_light_variant_bounce(prog) == 2)
        fx_set2f(prog, "uBounceL", g_fx.bounce_strength,
                 BOUNCE_REF_LIN_ALBEDO * powf(BOUNCE_REF_DAYLIGHT, g_fx.linear_light_k));
}

/* ---- the foliage's side (TREE_FS), forward-declared in foliage3d_mod.h -------------
   The map on `unit`, its transform, and k for the shader's
       ground = uGndCol + k.x * (albedo * k.y - 1)
   which is the module's rule against the plants' own sky colour: k.x the strength times
   the old grey times that sky's grey, k.y the daylight ratio over the reference
   ground's. Returns false, and binds nothing, when off. */
bool bounce_foliage(int unit, const float skyCol[3], float xf[4], float k[3])
{
    if (!bounce_live()) return false;
    k[0] = g_fx.bounce_strength * BOUNCE_OLD_GREY * bounce_grey(skyCol);
    k[1] = bounce_mean_ratio() / BOUNCE_REF;
    k[2] = 0.0f;
    xf[0] = 1.0f / (float)g_bounceCellsW; xf[1] = 1.0f / (float)g_bounceCellsH; xf[2] = xf[3] = 0.0f;
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, g_bounceTex);
    glActiveTexture(GL_TEXTURE0);
    return true;
}

/* ---- the 3D soldiers' side (model3d_mod.h) ---------------------------------------
   The change to the lower half of a model's ambient at (wx, wz), in its own units:
   skyUp is what its ambient gives a face turned straight up. The shader adds it
   weighted by how far a face looks down. False when off. */
bool bounce_model_delta(float wx, float wz, const float skyUp[3], float out[3])
{
    out[0] = out[1] = out[2] = 0.0f;
    if (!bounce_live()) return false;
    float alb[3];
    bounce_albedo_at(wx, wz, alb);
    const float e = bounce_mean_ratio() / BOUNCE_REF;
    const float g = g_fx.bounce_strength * BOUNCE_OLD_GREY * bounce_grey(skyUp);
    for (int k = 0; k < 3; k++) out[k] = g * (alb[k] * e - 1.0f);
    return true;
}
