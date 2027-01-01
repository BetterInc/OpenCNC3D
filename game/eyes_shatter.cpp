/* eyes_shatter.cpp -- wrecks, tracks and buildings that fall apart.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- treadmark_mod.h ---------- */

int    g_tmNoteFrame = -1;
GLuint g_tmTex = 0;
GLuint g_tmTexA = 0;
int    g_tmRedSegs = 0, g_tmBloodHits = 0;
int    g_tmDrawnSegs = 0;

void treadmark_note_tick(void)
{
    /* Switched off, the trails go. A feature that is switched on again then starts from
       the tick after rather than drawing a minute of history the player did not watch
       being laid, which is the same promise the crush field makes. */
    if (!treadmark_live()) {
        if (!g_tmTrail.empty()) g_tmTrail.clear();
        return;
    }

    /* SELF-DEDUPLICATED ON THE FRAME NUMBER. refresh_objects is called more than once
       for some ticks: the shot path re-dumps and the interactive loop re-dumps on a
       pause. A second record for one tick would lay two points at one position and age
       the trail twice for it. */
    if (g_engineFrame == g_tmNoteFrame)
        return;
    g_tmNoteFrame = g_engineFrame;

    const float life = g_fx.tmark_life > 0.1f ? g_fx.tmark_life : 0.1f;
    /* In TICKS, because that is what a point's birth is stored in. */
    const float lifeTicks = life * 15.0f;

    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        /* Every exclusion here is a mark that would otherwise be drawn and should not
           be. K_UNIT only: an Orca is in the air (o.alt is in leptons) and would grind
           a trench along its flight path. Not a boat: BOAT and LST are on water. Not
           limboed: a harvester docking at a refinery stays in the dump for the whole
           599-tick dock, and without this it lays a point at the refinery door on every
           one of them. id >= 0 or smooth_key means nothing. */
        if (o.kind != K_UNIT || o.id < 0 || o.limbo) continue;
        if (water_is_boat(o) || (g_raModule && ant3d::type(o.type))) continue;

        const int key = smooth_key(o);
        /* A VEHICLE THE PLAYER CANNOT SEE PRINTS NOTHING (shover_unseen, foliage3d_mod.h):
           an enemy's cloaked Stealth Tank drew its own way across the map. What it printed
           before it cloaked stays on the ground and fades as any track does, under a key no
           vehicle has, so that where it shows itself again is not joined to it. */
        if (shover_unseen(o)) {
            std::map<int, TMarkTrail>::iterator seen = g_tmTrail.find(key);
            if (seen != g_tmTrail.end()) {
                if (!seen->second.pts.empty()) {
                    static int g_tmLeft = 0;
                    g_tmTrail[-1000000000 - (g_tmLeft++ % 1000000)] = seen->second;
                }
                g_tmTrail.erase(seen);
            }
            continue;
        }
        TMarkTrail& tr = g_tmTrail[key];

        /* THROUGH A BODY OR ITS BLOOD: from now its tracks are laid red (tmark_blood) */
        if (g_fx.tmark_blood > 0.0f && !tr.pts.empty()) {
            const float beam = tr.beam > 0.1f ? tr.beam : 0.4f;
            if (infdeath_blood_at(o.ex, o.ez, beam * 0.5f)) {
                if (!(tr.bloodAt > 0 && tr.bloodAt - 1 == g_engineFrame - 1)) g_tmBloodHits++;
                tr.bloodAt = g_engineFrame + 1;
            }
        }

        /* POSITION IS ENGINE TRUTH. o.wx is assigned from o.ex in the parse and only
           the DRAW overwrites it with the smoothed value, so at this point the two are
           the same number and the record carries no sub-tick phase. */
        const float x = o.ex, z = o.ez;

        if (tr.pts.empty()) {
            tr.beam = crush_hull_for_mesh(mesh_for(o)).beam;
            tr.run  = 0.0f;
        } else {
            const TMarkPoint& last = tr.pts.back();
            const float dx = x - last.x, dz = z - last.z;
            const float d  = sqrtf(dx * dx + dz * dz);
            /* THE SAME THRESHOLD THE MOVEMENT FILTER AND THE RUNNING TRACK USE. A step
               of more than a cell in one tick is not driving: it is a recycled heap
               slot, a reinforcement arriving, or a unit coming back out of a transport.
               The trail is dropped rather than bridged, because bridging it is the line
               across the map this guard exists to prevent. */
            if (d > SMOOTH_JUMP_CELLS) {
                tr.pts.clear();
                tr.bloodAt = 0;
                tr.beam = crush_hull_for_mesh(mesh_for(o)).beam;
                tr.run  = 0.0f;
            } else if (d < TMARK_STEP) {
                continue;               /* it has not travelled far enough to mark */
            } else {
                tr.run += d;
            }
        }

        TMarkPoint p;
        p.x = x; p.z = z; p.run = tr.run; p.frame = g_engineFrame;
        p.red = 0.0f;
        if (tr.bloodAt > 0 && g_fx.tmark_blood > 0.0f) {
            /* full red for the first half of tmark_blood, fading back over the second */
            const float t = (float)(g_engineFrame - (tr.bloodAt - 1)) / (g_fx.tmark_blood * 15.0f);
            p.red = t < 0.5f ? 1.0f : (t < 1.0f ? (1.0f - t) * 2.0f : 0.0f);
        }
        tr.pts.push_back(p);
        tr.lastFrame = g_engineFrame;
        /* The oldest point goes when the trail is full. It is also the faintest, since
           it is both the oldest in time and the furthest behind. */
        if ((int)tr.pts.size() > TMARK_MAX_POINTS)
            tr.pts.erase(tr.pts.begin());
    }

    /* ---- THE SWEEP: drop what has finished fading, and cap the book.
       A trail whose NEWEST point is past its life has nothing left to draw, whether its
       vehicle is still alive and parked or died a minute ago. */
    for (std::map<int, TMarkTrail>::iterator it = g_tmTrail.begin(); it != g_tmTrail.end(); ) {
        if (it->second.pts.empty()
            || (float)(g_engineFrame - it->second.pts.back().frame) > lifeTicks) {
            std::map<int, TMarkTrail>::iterator dead = it++;
            g_tmTrail.erase(dead);
        } else {
            ++it;
        }
    }
    while ((int)g_tmTrail.size() > TMARK_MAX_TRAILS) {
        std::map<int, TMarkTrail>::iterator oldest = g_tmTrail.begin();
        for (std::map<int, TMarkTrail>::iterator it = g_tmTrail.begin();
             it != g_tmTrail.end(); ++it)
            if (it->second.lastFrame < oldest->second.lastFrame) oldest = it;
        g_tmTrail.erase(oldest);
    }
}

/* ---- the cleat pattern, built once ------------------------------------------------
   S runs ACROSS one band, T runs ALONG it. ONE CHANNEL, and it is stored INVERTED: 255
   is ground the track does not touch and 0 is the middle of a cleat print. That is what
   the combiner below wants, and the account of why is there.

   BOTH AXES REPEAT, and the across axis is authored to survive it: the alpha falls to
   zero at both edges, so the texel at S=0 and the texel at S=1 are both nothing and the
   filter has nothing to carry across the seam. That is deliberate. GL_CLAMP_TO_EDGE is
   post-1.1 and every use of it in this tree is already on the Win98 debt list; a
   pattern that does not need clamping does not add to it. */
void tmark_build_tex(void)
{
    if (g_tmTex) return;

    unsigned char lvl[TMARK_TEX * TMARK_TEX];
    for (int t = 0; t < TMARK_TEX; t++) {
        const float v = ((float)t + 0.5f) / (float)TMARK_TEX;
        for (int s = 0; s < TMARK_TEX; s++) {
            const float u = ((float)s + 0.5f) / (float)TMARK_TEX;
            /* Across the band: full in the middle, ramped to nothing over the outer
               third. A hard edge on a band five pixels wide crawls, and there is no
               multisampling in this context to resolve it. */
            const float d = fabsf(u - 0.5f) * 2.0f;
            float across = (1.0f - d) / 0.35f;
            if (across > 1.0f) across = 1.0f; else if (across < 0.0f) across = 0.0f;
            /* Along it: four cleats a tile, each one a shallow chevron pointing the way
               the vehicle is going, which is what a cleat print looks like from above.
               The phase is skewed by the distance from the centre line to bend the bar.  */
            float ph = v * 4.0f - fabsf(u - 0.5f) * 0.55f;
            ph -= floorf(ph);
            float cleat = ph / 0.08f;
            const float tail = (0.46f - ph) / 0.08f;
            if (tail < cleat) cleat = tail;
            if (cleat > 1.0f) cleat = 1.0f; else if (cleat < 0.0f) cleat = 0.0f;
            /* The ground between two cleats is pressed too, just less: a track is a
               continuous band of disturbed earth with the cleats stamped into it, and
               cleats alone read as a row of unconnected dashes. */
            const float a = across * (0.30f + 0.70f * cleat);
            lvl[t * TMARK_TEX + s] = (unsigned char)((1.0f - a) * 255.0f + 0.5f);
        }
    }

    for (int pass = 1; pass >= 0; pass--) {
    /* pass 1 the coverage (alpha, 255 the middle of a cleat), pass 0 the multiply */
    unsigned char inv[TMARK_TEX * TMARK_TEX];
    for (int i = 0; i < TMARK_TEX * TMARK_TEX; i++) inv[i] = (unsigned char)(255 - lvl[i]);
    const GLenum fmt = pass ? GL_ALPHA : GL_LUMINANCE;
    unsigned char* lv0 = pass ? inv : lvl;
    glGenTextures(1, pass ? &g_tmTexA : &g_tmTex);
    glBindTexture(GL_TEXTURE_2D, pass ? g_tmTexA : g_tmTex);
    glTexImage2D(GL_TEXTURE_2D, 0, fmt, TMARK_TEX, TMARK_TEX, 0,
                 fmt, GL_UNSIGNED_BYTE, lv0);
    /* THE MIP CHAIN IS BOX FILTERED HERE rather than asked of the driver, because the
       two ways of asking for it are both post-1.1 (GL_GENERATE_MIPMAP is 1.4, and the
       glu builder is a second library this tree does not otherwise need). Seven levels,
       64 down to 1. */
    {
        unsigned char src[TMARK_TEX * TMARK_TEX];
        memcpy(src, lv0, sizeof lvl);
        int w = TMARK_TEX, level = 0;
        while (w > 1) {
            const int hw = w / 2;
            unsigned char dst[TMARK_TEX * TMARK_TEX];
            for (int t = 0; t < hw; t++)
                for (int s = 0; s < hw; s++) {
                    const int a = src[(t * 2)     * w + (s * 2)];
                    const int b = src[(t * 2)     * w + (s * 2 + 1)];
                    const int e = src[(t * 2 + 1) * w + (s * 2)];
                    const int f = src[(t * 2 + 1) * w + (s * 2 + 1)];
                    dst[t * hw + s] = (unsigned char)((a + b + e + f + 2) / 4);
                }
            level++;
            w = hw;
            glTexImage2D(GL_TEXTURE_2D, level, fmt, w, w, 0,
                         fmt, GL_UNSIGNED_BYTE, dst);
            memcpy(src, dst, (size_t)w * w);
        }
    }
    /* DELIBERATELY LINEAR, AND DELIBERATELY NOT IN THE BILINEAR REGISTER. The switch
       that register serves exists so that switching bilinear filtering OFF gives the
       shipped picture back texel for texel, and the shipped picture of authored pixel
       art is point sampled. This is not art, it is a generated gradient with no texel
       grid to preserve, and it is in the same class as the infantry shadow blob and the
       particle sprites, which are linear whatever the switch says. Point sampling it
       would buy nothing and cost the mip chain. */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
}

void treadmark_draw(void)
{
    g_tmDrawnSegs = 0;
    if (!treadmark_live() || g_tmTrail.empty() || g_pack.corner.empty())
        return;

    tmark_build_tex();
    if (!g_tmTex) return;

    const float life   = g_fx.tmark_life > 0.1f ? g_fx.tmark_life : 0.1f;
    /* The dial cannot ask for more ground than the trail is allowed to hold, and a dial
       that silently means something else is worse than a shorter one. */
    const float maxRun = (float)(TMARK_MAX_POINTS - 1) * TMARK_STEP;
    float dist = g_fx.tmark_dist > 0.5f ? g_fx.tmark_dist : 0.5f;
    if (dist > maxRun) dist = maxRun;
    const float tail   = dist * 0.40f;            /* the ramp at the far end        */
    const float cleat  = g_fx.tmark_cleat > 0.02f ? g_fx.tmark_cleat : 0.02f;
    const float now    = engine_time();           /* ticks, with the sub-tick phase */

    /* A TRACK MULTIPLIES THE GROUND, IT DOES NOT PAINT OVER IT, and this is the one
       decision in the file that a picture settles rather than an argument. Painting a
       fixed dark brown at an alpha is what a decal normally does, and on the sand of a
       desert map it looks right; on the dark grass of a temperate one the paint is no
       darker than the ground already is, and a measured 4529 pixels of track read as a
       faint smudge that could be a texture seam. A multiply is proportional: whatever
       the ground's colour, the track is a fraction of it, so it is exactly as legible
       on grass as on sand and it cannot be brighter than the ground it lies on.
 
       HOW ONE FIXED-FUNCTION PASS DOES IT, because the arithmetic is not obvious.
       GL_BLEND as the texture env computes  C = Cf*(1-Lt) + Cc*Lt  from the primary
       colour Cf, the env colour Cc and the one-channel texture Lt. With the env colour
       WHITE that is a mix from Cf to 1 by Lt, so a texel of 1 leaves the ground alone
       and a texel of 0 stamps the primary colour whole -- which is why the pattern is
       stored inverted. The frame buffer then takes dst*src through (GL_ZERO,
       GL_SRC_COLOR). The per-vertex fade rides in Cf, which each vertex sets to
       1 - fade*(1 - tint): at fade 0 that is white and the multiply is the identity, so
       a mark that has faded out costs a blend and changes not one bit.
 
       THE GROUND'S OWN LIGHT IS NOT APPLIED HERE, and the scorch marks DO apply it. The
       difference is the blend, not an inconsistency: a scorch adds its own paint and has
       to be dimmed to belong to a dark cell, while a multiply is already a fraction of
       whatever the ground drew, shade, shroud, terrain tint and all. Multiplying by the
       shade a second time would darken a track on a shaded slope twice over. */
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_tmTex);
    {
        const GLfloat white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_BLEND);
        glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, white);
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_ZERO, GL_SRC_COLOR);
    /* A DECAL, NOT A LIFT, and the same offset the scorch marks take. The track shares
       the ground's own depth and lets the hardware resolve the tie; depth writes are
       off, so the crystals and the hulls drawn afterwards test against the ground they
       are standing on rather than against a film floating over it. */
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -1.0f);
    glDepthMask(GL_FALSE);

    /* the red laid over the blooded stretches, gathered here and painted after */
    static std::vector<float> red;
    red.clear();
    g_tmRedSegs = 0;
    glBegin(GL_TRIANGLES);
    for (std::map<int, TMarkTrail>::const_iterator it = g_tmTrail.begin();
         it != g_tmTrail.end(); ++it) {
        const TMarkTrail& tr = it->second;
        const int n = (int)tr.pts.size();
        if (n < 2) continue;

        /* THE HULL DECIDES THE GAUGE, so a Recon Bike does not lay Mammoth tracks. beam
           is the measured width of this type's own mesh; the two dials are fractions of
           it rather than absolute widths for exactly that reason. */
        const float halfGauge = tr.beam * g_fx.tmark_gauge * 0.5f;
        const float halfBand  = tr.beam * g_fx.tmark_band  * 0.5f;
        if (halfBand <= 0.0f) continue;

        /* The mitre at every point, from its neighbours. Computed for the whole trail
           first because a segment needs both of its ends. */
        float nx[TMARK_MAX_POINTS], nz[TMARK_MAX_POINTS], mi[TMARK_MAX_POINTS];
        for (int i = 0; i < n; i++) {
            float ax = 0.0f, az = 0.0f;       /* the direction arriving at this point */
            float bx = 0.0f, bz = 0.0f;       /* and the one leaving it               */
            if (i > 0) {
                ax = tr.pts[i].x - tr.pts[i - 1].x;
                az = tr.pts[i].z - tr.pts[i - 1].z;
                const float l = sqrtf(ax * ax + az * az);
                if (l > 1e-6f) { ax /= l; az /= l; } else { ax = az = 0.0f; }
            }
            if (i < n - 1) {
                bx = tr.pts[i + 1].x - tr.pts[i].x;
                bz = tr.pts[i + 1].z - tr.pts[i].z;
                const float l = sqrtf(bx * bx + bz * bz);
                if (l > 1e-6f) { bx /= l; bz /= l; } else { bx = bz = 0.0f; }
            }
            if (i == 0)      { ax = bx; az = bz; }
            if (i == n - 1)  { bx = ax; bz = az; }
            float mx = ax + bx, mz = az + bz;
            const float ml = sqrtf(mx * mx + mz * mz);
            if (ml > 1e-6f) { mx /= ml; mz /= ml; } else { mx = 0.0f; mz = 1.0f; }
            /* The across vector is the mitre turned a quarter turn in the ground plane.
               Its length is 1/cos(half the turn), CAPPED: a vehicle reversing on the
               spot sends that to infinity and would throw a band across the map. */
            nx[i] =  mz; nz[i] = -mx;
            float dot = mx * bx + mz * bz;
            if (dot < 0.40f) dot = 0.40f;
            mi[i] = 1.0f / dot;
        }

        for (int i = 0; i < n - 1; i++) {
            const TMarkPoint& p0 = tr.pts[i];
            const TMarkPoint& p1 = tr.pts[i + 1];

            /* THE TWO FADES, per end, so the trail thins along its length instead of in
               steps. Age is in ticks of simulated time; the distance is how far behind
               the vehicle's current position this end of the segment sits. */
            const float a0age = 1.0f - (now - (float)p0.frame) / (life * 15.0f);
            const float a1age = 1.0f - (now - (float)p1.frame) / (life * 15.0f);
            float a0dst = (dist - (tr.run - p0.run)) / tail;
            float a1dst = (dist - (tr.run - p1.run)) / tail;
            if (a0dst > 1.0f) a0dst = 1.0f;
            if (a1dst > 1.0f) a1dst = 1.0f;
            float a0 = a0age < a0dst ? a0age : a0dst;
            float a1 = a1age < a1dst ? a1age : a1dst;
            if (a0 < 0.0f) a0 = 0.0f;
            if (a1 < 0.0f) a1 = 0.0f;
            if (a0 <= 0.0f && a1 <= 0.0f) continue;
            a0 *= g_fx.tmark_dark;
            a1 *= g_fx.tmark_dark;
            /* The fade, turned into the colour the ground is multiplied by. Fade 0 is
               white, which is the identity. */
            const float r0 = 1.0f - a0 * (1.0f - g_fx.tmark_r);
            const float g0 = 1.0f - a0 * (1.0f - g_fx.tmark_g);
            const float b0 = 1.0f - a0 * (1.0f - g_fx.tmark_b);
            const float r1 = 1.0f - a1 * (1.0f - g_fx.tmark_r);
            const float g1 = 1.0f - a1 * (1.0f - g_fx.tmark_g);
            const float b1 = 1.0f - a1 * (1.0f - g_fx.tmark_b);

            /* Off the glass, under the black, or over the sea. Tested per segment
               rather than per vertex: a segment is a third of a cell and the answer
               cannot differ meaningfully across one. */
            if (!tmark_cell_ok(p0.x, p0.z) || !tmark_cell_ok(p1.x, p1.z))
                continue;
            if (g_viewValid) {
                const float lo_x = p0.x < p1.x ? p0.x : p1.x;
                const float hi_x = p0.x > p1.x ? p0.x : p1.x;
                const float lo_z = p0.z < p1.z ? p0.z : p1.z;
                const float hi_z = p0.z > p1.z ? p0.z : p1.z;
                if (hi_x < g_viewX0 - 1.0f || lo_x > g_viewX1 + 1.0f ||
                    hi_z < g_viewZ0 - 1.0f || lo_z > g_viewZ1 + 1.0f)
                    continue;
            }

            const float v0 = p0.run / cleat;
            const float v1 = p1.run / cleat;

            /* Two bands, left and right of the centre line. */
            for (int b = -1; b <= 1; b += 2) {
                const float c0 = (float)b * halfGauge * mi[i];
                const float c1 = (float)b * halfGauge * mi[i + 1];
                const float w0 = halfBand * mi[i];
                const float w1 = halfBand * mi[i + 1];
                const float x0a = p0.x + nx[i]     * (c0 - w0);
                const float z0a = p0.z + nz[i]     * (c0 - w0);
                const float x0b = p0.x + nx[i]     * (c0 + w0);
                const float z0b = p0.z + nz[i]     * (c0 + w0);
                const float x1a = p1.x + nx[i + 1] * (c1 - w1);
                const float z1a = p1.z + nz[i + 1] * (c1 - w1);
                const float x1b = p1.x + nx[i + 1] * (c1 + w1);
                const float z1b = p1.z + nz[i + 1] * (c1 + w1);
                const float y0a = terrain_y(x0a, z0a), y0b = terrain_y(x0b, z0b);
                const float y1a = terrain_y(x1a, z1a), y1b = terrain_y(x1b, z1b);

                glColor3f(r0, g0, b0); glTexCoord2f(0.0f, v0); glVertex3f(x0a, y0a, z0a);
                glColor3f(r0, g0, b0); glTexCoord2f(1.0f, v0); glVertex3f(x0b, y0b, z0b);
                glColor3f(r1, g1, b1); glTexCoord2f(1.0f, v1); glVertex3f(x1b, y1b, z1b);

                glColor3f(r0, g0, b0); glTexCoord2f(0.0f, v0); glVertex3f(x0a, y0a, z0a);
                glColor3f(r1, g1, b1); glTexCoord2f(1.0f, v1); glVertex3f(x1b, y1b, z1b);
                glColor3f(r1, g1, b1); glTexCoord2f(0.0f, v1); glVertex3f(x1a, y1a, z1a);
                g_tmDrawnSegs++;
                if (p0.red > 0.0f || p1.red > 0.0f) {
                    const float q0 = p0.red * a0, q1 = p1.red * a1;
                    const float V[6][6] = {
                        { x0a, y0a, z0a, 0.0f, v0, q0 }, { x0b, y0b, z0b, 1.0f, v0, q0 }, { x1b, y1b, z1b, 1.0f, v1, q1 },
                        { x0a, y0a, z0a, 0.0f, v0, q0 }, { x1b, y1b, z1b, 1.0f, v1, q1 }, { x1a, y1a, z1a, 0.0f, v1, q1 } };
                    red.insert(red.end(), &V[0][0], &V[0][0] + 36);
                    g_tmRedSegs++;
                }
            }
        }
    }
    glEnd();

    /* THE BLOOD, painted over the pressed track through the same pattern as coverage,
       with the ground's own light on it as the blood under the bodies takes it. */
    if (!red.empty() && g_tmTexA) {
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glBindTexture(GL_TEXTURE_2D, g_tmTexA);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glBegin(GL_TRIANGLES);
        for (size_t i = 0; i + 6 <= red.size(); i += 6) {
            const float* v = &red[i];
            const float sh = terrain_shade((int)floorf(v[0] + 0.5f), (int)floorf(v[2] + 0.5f))
                           * (g_objShroud ? 1.0f - shroud_env_at(v[0], v[2]) : 1.0f);
            glColor4f(0.46f * sh, 0.035f * sh, 0.03f * sh, v[5] * 0.9f);
            glTexCoord2f(v[3], v[4]);
            glVertex3f(v[0], v[1], v[2]);
        }
        glEnd();
    }

    /* THE ENV MODE GOES BACK TO MODULATE. Every other pass in this renderer assumes it
       and sets it only when it happens to care; leaving GL_BLEND bound here would paint
       the next pass that does not say otherwise with this file's env colour. */
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glDepthMask(GL_TRUE);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
}

/* What the pass did this frame, for the gate and for a bug report: how many trails are
   on the book, how many band quads were drawn, and the two dials that decide it.

   AND WHERE THE MAP STOPS, which is not a constant and must never be assumed by anything
   reading this line. The sidebar magnifies by whole numbers, so its width follows the UI
   scale dial: the same window width puts the bar's left edge at 960 under one setting and
   1120 under the next, and the 160 columns between them are ordinary ground. A test that
   nothing in this pass reached the sidebar, written against a hard-coded column, therefore
   measures ground as chrome wherever the dial is not the one it was written under, and
   calls a correct build broken. Reported here so the measurement asks the renderer. */
void treadmark_dump(int fbw, int fbh)
{
    int pts = 0;
    for (std::map<int, TMarkTrail>::const_iterator it = g_tmTrail.begin();
         it != g_tmTrail.end(); ++it)
        pts += (int)it->second.pts.size();
    int redPts = 0;
    for (std::map<int, TMarkTrail>::const_iterator it = g_tmTrail.begin();
         it != g_tmTrail.end(); ++it)
        for (size_t i = 0; i < it->second.pts.size(); i++)
            redPts += it->second.pts[i].red > 0.0f;
    printf("TMARK|on=%d|trails=%d|points=%d|quads=%d|life=%.1f|dist=%.1f|dark=%.2f"
           "|tacright=%d\n",
           treadmark_live() ? 1 : 0, (int)g_tmTrail.size(), pts, g_tmDrawnSegs,
           g_fx.tmark_life, g_fx.tmark_dist, g_fx.tmark_dark,
           (int)sb_tactical_right(fbw, fbh));
    printf("TMARKBLOOD|hits=%d|redpoints=%d|redquads=%d|secs=%.1f\n",
           g_tmBloodHits, redPts, g_tmRedSegs, g_fx.tmark_blood);
}

/* ---------- building_destruction_budget.h ---------- */

std::uint64_t g_destructionSlots[2]={0,0},g_destructionNext=0;
unsigned g_destructionAdmitted=0,g_destructionEffectsOnly=0,g_destructionReleased=0,g_destructionHigh=0;

/* ---------- vehicle_destruction_budget.h ---------- */

std::uint64_t g_vehicleDestructionSlots[2]={0,0},g_vehicleDestructionNext=0;
unsigned g_vehicleDestructionAdmitted=0,g_vehicleDestructionEffectsOnly=0,g_vehicleDestructionReleased=0,g_vehicleDestructionHigh=0;

/* ---------- shatter_mod.h ---------- */

bool g_shatter      = true;
int  g_shatLastTick = -1;
int  g_shatDropped  = 0;
int  g_shatSerial   = 0;

/* Build the piece list for a mesh. Cached: this runs once per model per session. */
const ShatterMesh& shatter_mesh(int mi)
{
    std::map<int, ShatterMesh>::iterator it = g_shatMesh.find(mi);
    if (it != g_shatMesh.end()) return it->second;
    ShatterMesh sm; sm.done = true; sm.diag = 1.0f;
    const PackMesh& mesh = g_pack.mesh[mi];
    const std::vector<PackTri>& tris = mesh.tris;
    const int ns = (int)mesh.sections.size();
    const int nt = (int)tris.size();
    if (ns < 1 || nt < 1) { g_shatMesh[mi] = sm; return g_shatMesh[mi]; }

    /* section k spans [sections[k], sections[k+1]), exactly build_tri_limit's arithmetic */
    std::vector<int> lo(ns), hi(ns);
    for (int k = 0; k < ns; k++) {
        lo[k] = mesh.sections[k];
        hi[k] = (k + 1 < ns) ? mesh.sections[k + 1] : nt;
        if (lo[k] < 0) lo[k] = 0;
        if (hi[k] > nt) hi[k] = nt;
    }
    /* (b) THE GROUND SHADOW PLATE IS NOT A PIECE. 19 of the 21 building meshes carry
       exactly one all-MODE_SHADOW section. Once the building is gone its shadow should
       simply not be drawn -- a flying shadow decal is the tell of a naive implementation. */
    std::vector<bool> drop(ns, false);
    for (int k = 0; k < ns; k++) {
        bool allShadow = (hi[k] > lo[k]);
        for (int i = lo[k]; i < hi[k]; i++)
            if (tris[i].mode != MODE_SHADOW) { allShadow = false; break; }
        if (allShadow || hi[k] <= lo[k]) drop[k] = true;
    }
    /* (c) union-find the survivors by shared vertex POSITION, rounded to 0.01 mesh units */
    std::vector<int> uf(ns);
    for (int k = 0; k < ns; k++) uf[k] = k;
    {
        std::map<long long, int> seen;
        for (int k = 0; k < ns; k++) {
            if (drop[k]) continue;
            for (int i = lo[k]; i < hi[k]; i++)
                for (int c = 0; c < 3; c++) {
                    const PackVert& v = tris[i].v[c];
                    const long long qx = (long long)floorf(v.x * 100.0f + 0.5f);
                    const long long qy = (long long)floorf(v.y * 100.0f + 0.5f);
                    const long long qz = (long long)floorf(v.z * 100.0f + 0.5f);
                    const long long key = (qx * 73856093LL) ^ (qy * 19349663LL) ^ (qz * 83492791LL);
                    std::map<long long, int>::iterator f = seen.find(key);
                    if (f == seen.end()) { seen[key] = k; continue; }
                    int a = f->second, b = k;
                    while (uf[a] != a) a = uf[a];
                    while (uf[b] != b) b = uf[b];
                    if (a != b) uf[a > b ? a : b] = (a < b ? a : b);
                }
        }
        for (int k = 0; k < ns; k++) { int a = k; while (uf[a] != a) a = uf[a]; uf[k] = a; }
    }
    /* (d) OURS: a welded group stays WHOLE only if it is contiguous in section index,
       watertight (every edge shared by exactly two triangles) and at most 35% of the
       mesh. Without this rule the Hand of Nod's ball is four separate shards; with it
       the ball is one body that falls and rolls, which is the whole point. Without the
       three qualifiers the rule overreaches and flies NUKE as a single lump (welding
       alone collapses it to 124 of its 134 triangles).
       HOW OFTEN IT ACTUALLY FIRES: ONCE, on HAND's ball (dl_0150630 k=10, sec 11..14,
       64 triangles), across every mesh in all 87 shipped scenario packs. An earlier
       version of this comment claimed six -- HAND's ball plus SAM's three tubes and
       FACT's two chimneys -- which was carried over from the design note and never
       checked against the binary. The renderer's own shatterdump says one. SAM and FACT
       have no welded piece at all. The rule is still worth its weight for the single
       case it serves, because that case is the one the owner asked for by name. */
    std::vector<bool> used(ns, false);
    for (int k = 0; k < ns; k++) {
        if (drop[k] || used[k]) continue;
        int g0 = k, g1 = k;
        for (int j = k + 1; j < ns; j++) {
            if (drop[j]) break;
            if (uf[j] != uf[k]) break;
            g1 = j;
        }
        bool weld = (g1 > g0);
        if (weld) {                       /* contiguity is implicit in the scan above */
            int tn = 0;
            for (int j = g0; j <= g1; j++) tn += hi[j] - lo[j];
            if ((float)tn > 0.35f * (float)nt) weld = false;
            if (weld) {                   /* watertight: every edge used exactly twice */
                std::map<long long, int> edge;
                for (int j = g0; j <= g1 && weld; j++)
                    for (int i = lo[j]; i < hi[j]; i++)
                        for (int c = 0; c < 3; c++) {
                            const PackVert& a = tris[i].v[c];
                            const PackVert& b = tris[i].v[(c + 1) % 3];
                            long long ka = ((long long)floorf(a.x*100.f+.5f)*73856093LL)
                                         ^ ((long long)floorf(a.y*100.f+.5f)*19349663LL)
                                         ^ ((long long)floorf(a.z*100.f+.5f)*83492791LL);
                            long long kb = ((long long)floorf(b.x*100.f+.5f)*73856093LL)
                                         ^ ((long long)floorf(b.y*100.f+.5f)*19349663LL)
                                         ^ ((long long)floorf(b.z*100.f+.5f)*83492791LL);
                            edge[(ka < kb ? ka : kb) * 31LL + (ka < kb ? kb : ka)]++;
                        }
                for (std::map<long long, int>::iterator e = edge.begin(); e != edge.end(); ++e)
                    if (e->second != 2) { weld = false; break; }
            }
        }
        const int end = weld ? g1 : g0;
        ShatterPiece pc;
        pc.sec0 = g0; pc.sec1 = end;
        pc.tri0 = lo[g0]; pc.tri1 = hi[end];
        for (int j = g0; j <= end; j++) used[j] = true;
        if (pc.tri1 <= pc.tri0) continue;
        /* (e) centroid, radius, bbox */
        double sx = 0, sy = 0, sz = 0; int n = 0;
        float x0=1e30f,y0=1e30f,z0=1e30f,x1=-1e30f,y1=-1e30f,z1=-1e30f;
        for (int i = pc.tri0; i < pc.tri1; i++)
            for (int c = 0; c < 3; c++) {
                const PackVert& v = tris[i].v[c];
                sx += v.x; sy += v.y; sz += v.z; n++;
                if (v.x<x0)x0=v.x; if (v.x>x1)x1=v.x;
                if (v.y<y0)y0=v.y; if (v.y>y1)y1=v.y;
                if (v.z<z0)z0=v.z; if (v.z>z1)z1=v.z;
            }
        if (!n) continue;
        pc.cx = (float)(sx/n); pc.cy = (float)(sy/n); pc.cz = (float)(sz/n);
        pc.r = 0.0f;
        for (int i = pc.tri0; i < pc.tri1; i++)
            for (int c = 0; c < 3; c++) {
                const PackVert& v = tris[i].v[c];
                const float dx=v.x-pc.cx, dy=v.y-pc.cy, dz=v.z-pc.cz;
                const float d = sqrtf(dx*dx+dy*dy+dz*dz);
                if (d > pc.r) pc.r = d;
            }
        /* HOW HIGH THE PIECE RESTS is its own underside, not its bounding sphere. A
           bounding-sphere contact test floats a wide flat panel a whole cell above the
           ground -- measured on the Power Plant, whose widest section has r = 1.48
           cells -- while for a genuinely round piece like the Hand of Nod's ball the
           two are the same number by definition. So this is right in both cases and
           the sphere radius is kept only for the ROLLING rate. */
        pc.low = pc.cy - y0;
        pc.high = y1 - pc.cy;
        const float ex=x1-x0, ey=y1-y0, ez=z1-z0;
        pc.diag = sqrtf(ex*ex+ey*ey+ez*ez);
        /* OURS: a nearly flat piece is a wall panel, not a marble. Data-driven off the
           bbox, so there is no per-model table to keep in step with the art. */
        pc.flat = (pc.diag > 0.0f && ey < 0.25f * pc.diag);
        pc.mass = 0.0f;                 /* filled below, once sm.diag is known */
        sm.pieces.push_back(pc);
    }
    /* whole-mesh diagonal, for the mass proxy */
    {
        float x0=1e30f,y0=1e30f,z0=1e30f,x1=-1e30f,y1=-1e30f,z1=-1e30f;
        for (int i = 0; i < nt; i++)
            for (int c = 0; c < 3; c++) {
                const PackVert& v = tris[i].v[c];
                if (v.x<x0)x0=v.x; if (v.x>x1)x1=v.x;
                if (v.y<y0)y0=v.y; if (v.y>y1)y1=v.y;
                if (v.z<z0)z0=v.z; if (v.z>z1)z1=v.z;
            }
        const float ex=x1-x0, ey=y1-y0, ez=z1-z0;
        sm.diag = sqrtf(ex*ex+ey*ey+ez*ez);
        if (sm.diag <= 0.0f) sm.diag = 1.0f;
    }
    for (size_t q = 0; q < sm.pieces.size(); q++) {
        float m = sm.pieces[q].diag / sm.diag;      /* the building proxy, unchanged */
        if (m < 0.0f) m = 0.0f;
        if (m > 1.0f) m = 1.0f;
        sm.pieces[q].mass = m;
    }
    g_shatMesh[mi] = sm;
    return g_shatMesh[mi];
}

void shat_axis(float x, float y, float z, float a, float* m)
{
    const float L = sqrtf(x*x+y*y+z*z);
    if (L <= 1e-6f) { m[0]=m[4]=m[8]=1.f; m[1]=m[2]=m[3]=m[5]=m[6]=m[7]=0.f; return; }
    x/=L; y/=L; z/=L;
    const float c=cosf(a), s=sinf(a), t=1.0f-c;
    m[0]=t*x*x+c;   m[1]=t*x*y-s*z; m[2]=t*x*z+s*y;
    m[3]=t*x*y+s*z; m[4]=t*y*y+c;   m[5]=t*y*z-s*x;
    m[6]=t*x*z-s*y; m[7]=t*y*z+s*x; m[8]=t*z*z+c;
}

/* ================================================================================
 * THE UNIT RULE. Vehicles, aircraft and boats.
 *
 * EVERY PART OF IT IS THE CARTRIDGE'S OWN DATA -- there is no spatial cut of ours
 * anywhere in it. Sections are the PK7 display-list seams; parts and their TURRET /
 * ROTOR roles are the PKD part table, which bake5.py derived from engine truth; and the
 * component split cuts only along the cartridge's own emission order, never across it.
 *
 * WHY IT IS NOT THE BUILDING RULE. Two measured reasons.
 *   The turret. A part whose role is ROLE_TURRET or ROLE_ROTOR is kept WHOLE, because a
 *   turret coming off a tank in one piece is the shot this feature exists for. That is
 *   legal because part boundaries land exactly on section starts on all 20 unit meshes
 *   (verified against the pack: HTNK parts (0,62,STATIC),(62,76,TURRET) against sections
 *   [0,16,31,46,62,78,94,110,124], and likewise MTNK, LTNK, JEEP, BGGY, BOAT, TRAN,
 *   HELI), so a role piece is always a contiguous triangle range and nothing downstream
 *   has to change.
 *   The weld does not run. Verified across every mesh in all 87 shipped scenario packs:
 *   the ONLY welded piece anywhere is the Hand of Nod's ball. On units it never fires,
 *   so carrying it here would be dead code pretending to be a rule.
 *
 * AND THE PREMISE THAT STARTED THIS WAS WRONG, which is worth recording so nobody
 * re-derives it. The claim was "many vehicles are a single display-list section, so they
 * would fly as one lump". They are not. Every one of the 20 unit and aircraft meshes
 * already yields 3 to 9 pieces under the BUILDING rule. The 78 one-piece meshes in the
 * pack are scenery. This rule is about the QUALITY of the cut -- an intact turret, an
 * even piece size, no slivers -- not about rescuing a lump that never existed.
 * ============================================================================== */
const ShatterMesh& shatter_mesh_unit(int mi)
{
    std::map<int, ShatterMesh>::iterator it = g_shatMeshUnit.find(mi);
    if (it != g_shatMeshUnit.end()) return it->second;
    ShatterMesh sm; sm.done = true; sm.diag = 1.0f;
    const PackMesh& mesh = g_pack.mesh[mi];
    const std::vector<PackTri>& tris = mesh.tris;
    const int ns = (int)mesh.sections.size();
    const int nt = (int)tris.size();
    if (ns < 1 || nt < 1) { g_shatMeshUnit[mi] = sm; return g_shatMeshUnit[mi]; }

    std::vector<int> lo(ns), hi(ns);
    for (int k = 0; k < ns; k++) {
        lo[k] = mesh.sections[k];
        hi[k] = (k + 1 < ns) ? mesh.sections[k + 1] : nt;
        if (lo[k] < 0) lo[k] = 0;
        if (hi[k] > nt) hi[k] = nt;
    }
    /* (1) the ground shadow plate is not a piece. Fires once across the 20 unit meshes,
       on the SAM launcher's 2-triangle section. */
    std::vector<bool> drop(ns, false);
    for (int k = 0; k < ns; k++) {
        bool allShadow = (hi[k] > lo[k]);
        for (int i = lo[k]; i < hi[k]; i++)
            if (tris[i].mode != MODE_SHADOW) { allShadow = false; break; }
        if (allShadow || hi[k] <= lo[k]) drop[k] = true;
    }
    /* (2) a TURRET or ROTOR part is one whole piece. Marked by the section it starts at. */
    std::vector<int> roleEnd(ns, -1);          /* section -> last section of a role run */
    for (size_t pi = 0; pi < mesh.parts.size(); pi++) {
        const PackPart& pt = mesh.parts[pi];
        if (pt.role != ROLE_TURRET && pt.role != ROLE_ROTOR) continue;
        const int p0 = pt.tri0, p1 = pt.tri0 + pt.ntris;
        int s0 = -1, s1 = -1;
        for (int k = 0; k < ns; k++) {
            if (drop[k]) continue;
            if (lo[k] >= p0 && hi[k] <= p1) { if (s0 < 0) s0 = k; s1 = k; }
        }
        if (s0 >= 0) roleEnd[s0] = s1;
    }

    std::vector<std::pair<int,int> > runs;      /* the pieces, as [tri0, tri1) */
    for (int k = 0; k < ns; k++) {
        if (drop[k]) continue;
        if (roleEnd[k] >= k) {                  /* a role part: whole, and skip its run */
            runs.push_back(std::make_pair(lo[k], hi[roleEnd[k]]));
            k = roleEnd[k];
            continue;
        }
        /* (3) split into connected components, but ONLY if every component is already a
           CONTIGUOUS run of the display list. Cutting a non-contiguous component would
           mean reordering the cartridge's own triangles, which this renderer does not do
           anywhere and which draw_mesh's single-range walk could not express. Measured:
           279 of 391 in-section components are contiguous and are cut; the other 112
           sections are simply left whole. */
        std::vector<int> uf(hi[k] - lo[k]);
        for (size_t q = 0; q < uf.size(); q++) uf[q] = (int)q;
        {
            std::map<long long, int> seen;
            for (int i = lo[k]; i < hi[k]; i++)
                for (int c = 0; c < 3; c++) {
                    const PackVert& v = tris[i].v[c];
                    const long long q = ((long long)floorf(v.x*100.f+.5f)*73856093LL)
                                      ^ ((long long)floorf(v.y*100.f+.5f)*19349663LL)
                                      ^ ((long long)floorf(v.z*100.f+.5f)*83492791LL);
                    std::map<long long,int>::iterator f = seen.find(q);
                    if (f == seen.end()) { seen[q] = i - lo[k]; continue; }
                    int a = f->second, b = i - lo[k];
                    while (uf[a] != a) a = uf[a];
                    while (uf[b] != b) b = uf[b];
                    if (a != b) uf[a > b ? a : b] = (a < b ? a : b);
                }
            for (size_t q = 0; q < uf.size(); q++) { int a=(int)q; while (uf[a]!=a) a=uf[a]; uf[q]=a; }
        }
        bool contiguous = true;
        {
            std::map<int, std::pair<int,int> > span;   /* root -> [first,last] */
            for (size_t q = 0; q < uf.size(); q++) {
                std::map<int,std::pair<int,int> >::iterator f = span.find(uf[q]);
                if (f == span.end()) span[uf[q]] = std::make_pair((int)q,(int)q);
                else f->second.second = (int)q;
            }
            int covered = 0;
            for (std::map<int,std::pair<int,int> >::iterator f = span.begin(); f != span.end(); ++f)
                covered += f->second.second - f->second.first + 1;
            if (covered != (int)uf.size()) contiguous = false;
            for (size_t q = 0; q < uf.size() && contiguous; q++) {
                const std::pair<int,int>& sp = span[uf[q]];
                if ((int)q < sp.first || (int)q > sp.second) contiguous = false;
            }
        }
        if (!contiguous) { runs.push_back(std::make_pair(lo[k], hi[k])); continue; }
        /* (4) and merge any run under six triangles into the one before it, which keeps
           contiguity by construction and is what stops a wheel arch becoming confetti. */
        int start = 0;
        std::vector<std::pair<int,int> > sub;
        for (size_t q = 1; q <= uf.size(); q++) {
            if (q < uf.size() && uf[q] == uf[start]) continue;
            const int a = lo[k] + start, b = lo[k] + (int)q;
            if (!sub.empty() && (b - a) < 6) sub.back().second = b;
            else sub.push_back(std::make_pair(a, b));
            start = (int)q;
        }
        for (size_t q = 0; q < sub.size(); q++) runs.push_back(sub[q]);
    }
    /* (5) anything still under three triangles joins the piece it physically touches in
       the triangle list, so a two-triangle sliver never flies on its own. */
    for (size_t q = 0; q < runs.size(); ) {
        if (runs[q].second - runs[q].first >= 3 || runs.size() == 1) { q++; continue; }
        bool merged = false;
        if (q > 0 && runs[q-1].second == runs[q].first) {
            runs[q-1].second = runs[q].second; merged = true;
        } else if (q + 1 < runs.size() && runs[q].second == runs[q+1].first) {
            runs[q+1].first = runs[q].first; merged = true;
        }
        if (!merged) { q++; continue; }
        runs.erase(runs.begin() + q);
    }

    for (size_t q = 0; q < runs.size(); q++) {
        ShatterPiece pc;
        pc.tri0 = runs[q].first; pc.tri1 = runs[q].second;
        pc.sec0 = (int)q; pc.sec1 = (int)q;      /* the launch order is piece order here */
        if (pc.tri1 <= pc.tri0) continue;
        double sx=0, sy=0, sz=0; int n=0;
        float x0=1e30f,y0=1e30f,z0=1e30f,x1=-1e30f,y1=-1e30f,z1=-1e30f;
        for (int i = pc.tri0; i < pc.tri1; i++)
            for (int c = 0; c < 3; c++) {
                const PackVert& v = tris[i].v[c];
                sx+=v.x; sy+=v.y; sz+=v.z; n++;
                if (v.x<x0)x0=v.x; if (v.x>x1)x1=v.x;
                if (v.y<y0)y0=v.y; if (v.y>y1)y1=v.y;
                if (v.z<z0)z0=v.z; if (v.z>z1)z1=v.z;
            }
        if (!n) continue;
        pc.cx=(float)(sx/n); pc.cy=(float)(sy/n); pc.cz=(float)(sz/n);
        pc.r = 0.0f;
        for (int i = pc.tri0; i < pc.tri1; i++)
            for (int c = 0; c < 3; c++) {
                const PackVert& v = tris[i].v[c];
                const float dx=v.x-pc.cx, dy=v.y-pc.cy, dz=v.z-pc.cz;
                const float d = sqrtf(dx*dx+dy*dy+dz*dz);
                if (d > pc.r) pc.r = d;
            }
        pc.low = pc.cy - y0; pc.high = y1 - pc.cy;
        const float ex=x1-x0, ey=y1-y0, ez=z1-z0;
        pc.diag = sqrtf(ex*ex+ey*ey+ez*ez);
        pc.flat = (pc.diag > 0.0f && ey < 0.25f * pc.diag);
        pc.mass = (float)(pc.tri1 - pc.tri0) / (float)nt;   /* the TRIANGLE share */
        if (pc.mass > 1.0f) pc.mass = 1.0f;
        sm.pieces.push_back(pc);
    }
    {
        float x0=1e30f,y0=1e30f,z0=1e30f,x1=-1e30f,y1=-1e30f,z1=-1e30f;
        for (int i = 0; i < nt; i++)
            for (int c = 0; c < 3; c++) {
                const PackVert& v = tris[i].v[c];
                if (v.x<x0)x0=v.x; if (v.x>x1)x1=v.x;
                if (v.y<y0)y0=v.y; if (v.y>y1)y1=v.y;
                if (v.z<z0)z0=v.z; if (v.z>z1)z1=v.z;
            }
        const float ex=x1-x0, ey=y1-y0, ez=z1-z0;
        sm.diag = sqrtf(ex*ex+ey*ey+ez*ez);
        if (sm.diag <= 0.0f) sm.diag = 1.0f;
    }
    g_shatMeshUnit[mi] = sm;
    return g_shatMeshUnit[mi];
}

/* ================================================================================
 * SPAWN. Called from the ONE site that already observes a building's death and
 * already prints DEATHSHED| -- the per-tick parse, never a draw.
 * ============================================================================== */
/* Retire a whole building family once all its pieces leave the local camera.
   Vehicle debris never owns a building slot and is not touched here. */
void shatter_view_prune() {
    struct Bounds {float lo[3]={1e30f,1e30f,1e30f},hi[3]={-1e30f,-1e30f,-1e30f};};
    std::map<std::uint64_t,Bounds> bounds;
    for(const auto& piece:g_shatLive)if(piece.buildingTicket) {
        Bounds& box=bounds[piece.buildingTicket];
        const float p[3]={piece.px,piece.py,piece.pz},pp[3]={piece.ppx,piece.ppy,piece.ppz};
        for(int axis=0;axis<3;axis++) {box.lo[axis]=std::min(box.lo[axis],std::min(p[axis],pp[axis])-piece.r);box.hi[axis]=std::max(box.hi[axis],std::max(p[axis],pp[axis])+piece.r);}
    }
    std::set<std::uint64_t> retire;
    for(const auto& item:bounds)if(!local_viewport_box(item.second.lo,item.second.hi))retire.insert(item.first);
    if(retire.empty())return;
    g_shatLive.erase(std::remove_if(g_shatLive.begin(),g_shatLive.end(),[&](const ShatterLive& piece){return retire.count(piece.buildingTicket)!=0;}),g_shatLive.end());
    for(auto ticket:retire) {destruction_budget_end(ticket);printf("DESTRUCTIONCAP|viewport-retire|owner=shatter|ticket=%llu\n",(unsigned long long)ticket);}
}

/* Cartridge vehicles share the two slots with Enhanced vehicle wrecks. */
void shatter_vehicle_view_prune() {
    if(!vehicle_budget_enabled())return;
    struct Bounds {float lo[3]={1e30f,1e30f,1e30f},hi[3]={-1e30f,-1e30f,-1e30f};};
    std::map<std::uint64_t,Bounds> bounds;
    for(const auto& p:g_shatLive)if(p.vehicleTicket) {
        auto& b=bounds[p.vehicleTicket];const float now[3]={p.px,p.py,p.pz},old[3]={p.ppx,p.ppy,p.ppz};
        for(int a=0;a<3;++a){b.lo[a]=std::min(b.lo[a],std::min(now[a],old[a])-p.r);b.hi[a]=std::max(b.hi[a],std::max(now[a],old[a])+p.r);}
    }
    std::set<std::uint64_t> retire;
    for(const auto& b:bounds)if(!local_viewport_box(b.second.lo,b.second.hi))retire.insert(b.first);
    if(retire.empty())return;
    g_shatLive.erase(std::remove_if(g_shatLive.begin(),g_shatLive.end(),[&](const ShatterLive& p){return retire.count(p.vehicleTicket)!=0;}),g_shatLive.end());
    for(auto ticket:retire){vehicle_budget_end(ticket);printf("VEHICLEDESTRUCTIONCAP|viewport-retire|owner=shatter|ticket=%llu\n",(unsigned long long)ticket);}
}

void shatter_note_death(int id, int mi, int face, int house,
                               float wx, float wz, int fw, int fh, int frame,
                               const char* type,
                               bool isUnit, float invx, float invz, float lift)
{
    /* THE PULSE FIRES FIRST AND INDEPENDENTLY, and that ordering is a fix rather than a
       preference. It used to sit below the early-outs, which made the header's own claim
       that "the pulse ships on both tiers" untrue: with the shatter switched off -- which
       is every Win98 build and any Tier 2 player who unticks it -- the pulse was
       unreachable, because the return above it had already fired. It is one particle in
       the existing sprite pool and has nothing to do with the piece physics. */
    const int fwv = fw > 0 ? fw : 1, fhv = fh > 0 ? fh : 1;
    const float fcx = wx, fcz = wz;
    if (g_fx.shatter_pulse) {
        EfxSourceRec sh = EFX_SRC[29];
        const float fscale = (float)(fwv > fhv ? fwv : fhv);
        sh.size *= fscale; sh.sizeR *= fscale; sh.grow *= fscale;
        efx_emit(sh, fcx, efx_ground(fcx, fcz) + lift + 0.10f, fcz,
                 1, ((unsigned)id << 8) ^ 0x53484f43u, frame, 0, 0);
    }

    if (!g_shatter || !g_fx.shatter_on) return;   /* the F5 switch, and --noshatter */
    if (mi < 0 || mi >= (int)g_pack.mesh.size()) return;
    const ShatterMesh& sm = isUnit ? shatter_mesh_unit(mi) : shatter_mesh(mi);
    if (sm.pieces.empty()) return;
    const PackMesh& mesh = g_pack.mesh[mi];
    const int ns = (int)mesh.sections.size();
    if (ns < 1) return;
    if(!isUnit||vehicle_budget_enabled()) {
        destruction_view_refresh();
        float lo[3]={1e30f,1e30f,1e30f},hi[3]={-1e30f,-1e30f,-1e30f};
        float rs,rc;facing_rot(face,&rs,&rc);const float ground=terrain_y(wx,wz)+lift;
        for(const auto& piece:sm.pieces) {
            const float center[3]={wx+(piece.cx*rc+piece.cz*rs)*MODEL_SCALE,ground+piece.cy*MODEL_SCALE,wz+(-piece.cx*rs+piece.cz*rc)*MODEL_SCALE};
            for(int axis=0;axis<3;axis++){lo[axis]=std::min(lo[axis],center[axis]-piece.r*MODEL_SCALE);hi[axis]=std::max(hi[axis],center[axis]+piece.r*MODEL_SCALE);}
        }
        if(!local_viewport_box(lo,hi)){if(isUnit)vehicle_budget_effects_only(id,"shatter",frame,"offscreen");else destruction_budget_effects_only(id,"shatter",frame,"offscreen");return;}
    }
    const std::uint64_t ticket=isUnit?0:destruction_budget_begin(id,"shatter",frame);
    if(!isUnit && !ticket)return;  /* native explosion/scorch and the pulse remain */
    const std::uint64_t vehicleTicket=isUnit&&vehicle_budget_enabled()?vehicle_budget_begin(id,"shatter",frame):0;
    if(isUnit&&vehicle_budget_enabled()&&!vehicleTicket)return;

    /* The pulse itself is fired above, before the early-outs. OURS to fire; the
       cartridge's in every other respect. SOURCE_Shock is EFX_SRC[29], particle system 4,
       and a grep of all 66 entries of EFX_RECIPE shows nothing instantiates it: the
       console carries this emitter and its art and never fires it once. The pieces fly
       RADIALLY from its centre, so the blast and the debris are visibly one event, and
       the FOOTPRINT SCALING is ours too -- a 3x3 Construction Yard earns a ring three
       times the width of a 1x1 Guard Tower. */
    float rs, rc; facing_rot(face, &rs, &rc);
    const float ground = terrain_y(fcx, fcz);
    int made = 0, tris = 0;
    const int serial = ++g_shatSerial;
    /* DESCENDING, and that is a priority order rather than a style choice. Section index
       ascends with k, the shed drops the HIGHEST section first, so the highest k is the
       piece that launches FIRST and is on screen longest -- the Hand of Nod's ball is
       k=10 of 11. Walking ascending meant that when the pool filled, the survivors were
       the low sections (the floor slab, which barely moves) and the roof was dropped.
       This way a starved pool loses the least interesting pieces. */
    int liveTris = 0;
    for (size_t q = 0; q < g_shatLive.size(); q++)
        liveTris += g_shatLive[q].tri1 - g_shatLive[q].tri0;
    for (int k = (int)sm.pieces.size() - 1; k >= 0; k--) {
        const ShatterPiece& pc = sm.pieces[k];
        if ((int)g_shatLive.size() >= SHATTER_MAX_PIECES) { g_shatDropped++; continue; }
        /* AND THE TRIANGLE CEILING IS ACTUALLY CHECKED. It was declared with the comment
           "hard triangle ceiling, checked at launch" and then checked nowhere, so the real
           worst case ran over half again past the declared budget. */
        if (liveTris + (pc.tri1 - pc.tri0) > SHATTER_MAX_TRIS) { g_shatDropped++; continue; }
        liveTris += pc.tri1 - pc.tri0;
        ShatterLive L;
        L.mi = mi; L.tri0 = pc.tri0; L.tri1 = pc.tri1; L.house = house; L.face = face;
        L.id = id; L.k = k; L.serial = serial; L.unit = isUnit; L.buildingTicket=ticket;L.vehicleTicket=vehicleTicket;
        L.cmx = pc.cx; L.cmy = pc.cy; L.cmz = pc.cz;
        L.r = pc.r * MODEL_SCALE;
        L.low = pc.low * MODEL_SCALE;
        L.high = pc.high * MODEL_SCALE;
        L.flat = pc.flat;
        L.mass = pc.mass;      /* chosen by the rule that cut the piece; see ShatterPiece */

        /* THE PIECE STARTS EXACTLY WHERE IT STOOD. Its centroid goes through the same
           transform draw_mesh uses for the standing building -- facing rotation, then
           MODEL_SCALE, then the terrain height under the anchor -- so on the tick it
           launches it is in the whole building's own position and nothing jumps. */
        L.px = fcx + (pc.cx * rc + pc.cz * rs) * MODEL_SCALE;
        L.pz = fcz + (-pc.cx * rs + pc.cz * rc) * MODEL_SCALE;
        /* THE LIFT IS WHY AN ORCA'S WRECK DOES NOT SPAWN IN THE DIRT. Flight level is
           alt = 24, which alt_lift turns into 0.9375 cells -- nearly three times an
           Orca's own model height, so spawning on the ground would be wrong by three
           body heights. It is 0 for every ground vehicle and every landed aircraft, so
           it is one term rather than a branch. */
        L.py = ground + lift + pc.cy * MODEL_SCALE;
        L.ppx = L.px; L.ppy = L.py; L.ppz = L.pz;

        /* Launch order IS the shed order, so the two are one event and cannot disagree:
           section k departs at death phase 1 - k/ns, highest section first. On the Hand
           of Nod that makes the BALL -- sections 11..14, welded, the last 64 triangles of
           the display list -- the very first thing to leave the building. */
        /* A UNIT HAS NO DEATH WINDOW, so every piece leaves on the same tick. That is
           not a simplification, it is the measurement: a building sits in the heap for
           eight ticks with str <= 0 (CountDown = 8), and a vehicle goes from str=12/150
           in one dump straight to MISSING in the next -- str <= 0 is never observed at
           one-tick resolution. There is no window to stagger across. */
        if (isUnit) {
            L.launchTick = frame;
        } else {
            float d = 1.0f - (float)pc.sec1 / (float)ns;
            if (d < 0.0f) d = 0.0f; if (d > 1.0f) d = 1.0f;
            L.launchTick = frame + (int)(d * (float)(BUILDING_DEATH_TICKS - 1) + 0.5f);
        }

        /* THE IMPULSE, radial from the pulse centre. Never rand(), never a wallclock:
           the seed is the brain's own heap id and the tick strength hit zero, so the
           same input log gives the same debris field to the byte. */
        const unsigned key = ((unsigned)id << 8) ^ 0x53484154u;   /* 'SHAT' */
        const unsigned h1 = efx_hash(key, (unsigned)frame, (unsigned)k, 0u);
        const unsigned h2 = efx_hash(h1, 0x9E3779B9u, (unsigned)k, key);
        float dx = L.px - fcx, dz = L.pz - fcz;
        float dl = sqrtf(dx*dx + dz*dz);
        float az;
        if (dl < 1e-4f) az = efx_r8(h1) * 6.2831853f;      /* dead centre: pick one */
        else            az = atan2f(dz, dx);
        az += (efx_r8(h1 >> 8) - 0.5f) * 0.70f;            /* OURS: spread */
        const float el = 0.611f + (efx_r8(h1 >> 16) - 0.5f) * 0.52f;  /* OURS: 45 +- 15 deg */
        /* the CARTRIDGE'S speed law, SOURCE_Debris2's 20.0 + rand8/256 * 5.0 u/tick.
           Sanity, because a made-up speed is a bug with a nicer interface: at a = 2.0
           u/tick^2 and 45 degrees the range is s^2/a, so the mean 22.5 gives 253 units
           = 0.99 cells over 15.9 ticks = about a second at 15 Hz. Heavy pieces keep
           less of it, so FACT's floor slab barely leaves the ground. */
        const float sp = (20.0f + efx_r8(h1 >> 24) * 5.0f)
                       * (1.0f - 0.7f * L.mass) * g_fx.shatter_force * EFX_U;
        L.vx = cosf(az) * sp * cosf(el);
        L.vz = sinf(az) * sp * cosf(el);
        L.vy = sp * sinf(el);
        /* AND THE WRECK KEEPS GOING. Inheriting the victim's own motion is the difference
           between a tank that explodes and a tank that WAS MOVING and explodes, and for
           aircraft it is not a garnish: an Orca cruises at 0.15625 cells/tick, which is
           1.88x the strongest launch this feature can produce and 3.2x the mean, so
           without this an Orca's debris would stop dead in mid-air while the explosion
           carried on. No vertical term: the smoothing window carries x and z only, so a
           descending helicopter's sink rate is simply not recoverable. */
        L.vx += invx; L.vz += invz;
        /* the CARTRIDGE'S tumble law and its three-byte extraction */
        L.ex = L.ey = L.ez = 0.0f;
        L.pex = L.pey = L.pez = 0.0f;
        L.tx = 0.05f * ((float)((h2 >> 8) & 0xFF) - 127.0f) * g_fx.shatter_spin * 0.01745f;
        L.ty = 0.05f * ((float)((h2 >> 4) & 0xFF) - 127.0f) * g_fx.shatter_spin * 0.01745f;
        L.tz = 0.05f * ((float)( h2       & 0xFF) - 127.0f) * g_fx.shatter_spin * 0.01745f;
        L.rx = L.ry = L.rz = 0.0f;      /* no roll axis until the roll arm sets one */
        L.resting = false; L.launched = false; L.restTick = 0; L.bounces = 0; L.groundTick = 0; L.rolled = 0.0f;
        g_shatLive.push_back(L);
        made++; tris += pc.tri1 - pc.tri0;
        printf("SHATTER|piece|id=%d|k=%d|sec=%d..%d|tris=%d|r=%.3f|mass=%.3f|v=%.4f,%.4f,%.4f\n",
               id, k, pc.sec0, pc.sec1, pc.tri1 - pc.tri0, L.r, L.mass, L.vx, L.vy, L.vz);
    }
    if(!made){destruction_budget_end(ticket);vehicle_budget_end(vehicleTicket);}
    printf("SHATTER|%s|id=%d|pieces=%d|tris=%d|frame=%d\n",
           type, id, made, tris, frame);
    fflush(stdout);
}

/* ================================================================================
 * STEP. From the deduplicated tick edge beside efx_step, never from a draw.
 * ============================================================================== */
void shatter_step(int frame)
{
    if (frame == g_shatLastTick) return;
    if (frame < g_shatLastTick) {                /* new mission, or a restarted clock */
        for(const auto& piece:g_shatLive){destruction_budget_end(piece.buildingTicket);vehicle_budget_end(piece.vehicleTicket);}
        g_shatLive.clear(); g_shatDropped = 0;
    }
    g_shatLastTick = frame;
    const int linger = (int)(g_fx.shatter_linger * 15.0f + 0.5f);

    for (size_t i = 0; i < g_shatLive.size(); ) {
        ShatterLive& L = g_shatLive[i];
        if (frame < L.launchTick) { i++; continue; }   /* still standing in the building */
        L.launched = true;
        L.ppx = L.px; L.ppy = L.py; L.ppz = L.pz;
        L.pex = L.ex; L.pey = L.ey; L.pez = L.ez;

        if (L.resting) {
            if (frame - L.restTick > linger + SHATTER_FADE_TICKS) {
                const std::uint64_t ticket=L.buildingTicket,vehicleTicket=L.vehicleTicket;
                g_shatLive.erase(g_shatLive.begin() + i);
                bool remains=false;
                if(ticket)for(const auto& piece:g_shatLive)if(piece.buildingTicket==ticket){remains=true;break;}
                if(!remains)destruction_budget_end(ticket);
                bool vehicleRemains=false;
                if(vehicleTicket)for(const auto& p:g_shatLive)if(p.vehicleTicket==vehicleTicket){vehicleRemains=true;break;}
                if(!vehicleRemains)vehicle_budget_end(vehicleTicket);
                continue;
            }
            i++; continue;
        }
        /* integrate, same shape as efx_integrate_once */
        L.px += L.vx; L.py += L.vy; L.pz += L.vz;
        L.vy += EFX_CHUNK_YACC * EFX_U;

        /* CONTACT at the piece's own resting height, not its bare centre. The chunk
           pool tests its centre and gets away with it at 0.25 cells across; a building
           piece is up to 0.5 and would sink half-through the ground. The +r is OURS. */
        const float gy = efx_ground(L.px, L.pz) + L.low;
        if (L.py <= gy) {
            L.py = gy;
            /* THE CONTACT CLOCK STARTS AT THE FIRST TOUCH OF ANY KIND. A piece bouncing
               DOWN A SLOPE is not a decaying system: the ground recedes under it every
               tick, so each fall is taller than the last and the hillside feeds the
               bounce faster than elasticity drains it. Measured before this was written:
               a Power Plant panel was still bouncing 400 ticks later with the ground
               0.04 cells lower each cycle, so nothing rested, nothing faded, and the
               pool never emptied. */
            if (!L.groundTick) L.groundTick = frame;

            /* FRICTION ON EVERY CONTACT, and it is COULOMB rather than a per-tick
               multiplier. A multiplier only ASYMPTOTES to zero, so against any downhill
               pull it finds a terminal velocity and creeps for ever; subtracting a fixed
               amount actually stops. It is also the honest physics -- a piece rests on
               any slope shallower than its friction angle and slides down anything
               steeper. Applying it here rather than in the roll arm alone is what makes
               a bouncing piece lose its horizontal speed too. */
            {
                /* The friction ANGLE this implies is the number that matters: a piece
                   rests on any slope where mu exceeds the downhill pull, which here is
                   2.0 * EFX_U * gradient = 0.0078 * gradient. At 0.0040 that balanced at
                   a gradient of 0.51, about 27 degrees, and MEASURED on SCG90EA that let
                   two of the Power Plant's nine pieces creep downhill until the
                   four-second backstop caught them. Rubble does not do that. At 0.0055 the
                   balance moves to 0.70, about 35 degrees, which is where loose rubble
                   actually sits, and the pieces still roll a visible distance first. */
                const float mu = (L.flat ? 0.0075f : 0.0055f)
                               * (1.20f - 0.40f * g_fx.shatter_roll);
                const float sp = sqrtf(L.vx*L.vx + L.vz*L.vz);
                if (sp > 1e-6f) {
                    const float ns = sp - mu;
                    const float kk = (ns > 0.0f ? ns : 0.0f) / sp;
                    L.vx *= kk; L.vz *= kk;
                }
            }

            /* BOUNCE OR ROLL, and the test is on the REBOUND rather than the impact,
               measured against gravity. One tick of gravity is 0.0078 cells/tick, so a
               rebound under about three of those cannot leave the ground in any visible
               way and is a piece settling, not a piece bouncing. Testing the impact
               instead -- which is what this did first -- let a piece on a slope bounce
               its whole four-second window away and reach the roll arm literally never:
               every piece in the first working build rested on the timeout with
               rolled=0.000, so the rolling this feature exists for never once ran. */
            /* ELASTICITY IS OURS, AND IT IS NOT THE CHUNK POOL'S 0.7. That number was
               decoded for the cartridge's DEBRIS GRAVEL -- small, light, bouncy. A
               building piece is a slab of concrete or a steel panel weighing tons: it
               thuds, it does not bounce, and the heavier it is the less it bounces at
               all. Keeping 0.7 here was measured to be visibly wrong AND functionally
               wrong: on sloping ground every Power Plant piece bounced for its whole
               four-second window without once reaching the roll arm, because the
               hillside dropping away under it refilled the bounce each cycle. */
            const float el  = 0.35f * (1.0f - 0.5f * L.mass);
            const float reb = -L.vy * el;
            if (reb > 0.025f) {
                if (!L.bounces)
                    printf("SHATTER|land|id=%d|k=%d|frame=%d|at=%.3f,%.3f,%.3f|ground=%.3f\n",
                           L.id, L.k, frame, L.px, L.py, L.pz, gy - L.low);
                L.vy = reb;
                L.vx *= el; L.vz *= el;
                L.tx *= el; L.ty *= el; L.tz *= el;
                L.bounces++;
            } else {
                /* ROLL. OURS -- the cartridge's chunks do not have it, and it is the part
                   that makes a ball read as a ball. The terrain accelerates the piece
                   downhill using the gradient the heightfield gives for free. */
                L.vy = 0.0f;
                const float e = 0.25f;
                const float gx = (efx_ground(L.px+e, L.pz) - efx_ground(L.px-e, L.pz)) / (2*e);
                const float gz = (efx_ground(L.px, L.pz+e) - efx_ground(L.px, L.pz-e)) / (2*e);
                L.vx -= 2.0f * EFX_U * gx; L.vz -= 2.0f * EFX_U * gz;
                /* A FLAT PIECE LIES DOWN. OURS. A panel is only stable face-up or
                   face-down, so as it settles its pitch and roll ease to the nearest
                   multiple of pi -- either face -- while its yaw stays wherever the
                   tumble left it. Without this a wall panel comes to rest balanced on
                   its edge like a headstone, which was the single most obviously wrong
                   thing in the first working build: the Power Plant's biggest panel
                   stood upright in the crater for the whole linger. */
                if (L.flat) {
                    const float px2 = floorf(L.ex / 3.14159265f + 0.5f) * 3.14159265f;
                    const float pz2 = floorf(L.ez / 3.14159265f + 0.5f) * 3.14159265f;
                    L.ex += (px2 - L.ex) * 0.22f;
                    L.ez += (pz2 - L.ez) * 0.22f;
                }
                const float sped = sqrtf(L.vx*L.vx + L.vz*L.vz);
                if (!L.flat && L.r > 1e-4f && sped > 1e-5f) {
                    /* ROLLING, not sliding: one rotation about the horizontal axis
                       perpendicular to travel, advancing by |v|/r radians per tick. That
                       one line is the difference between the Hand of Nod's ball rolling
                       down a slope and skidding down it, and it is why the piece's
                       bounding-sphere radius is worth precomputing. */
                    L.rx = -L.vz / sped; L.ry = 0.0f; L.rz = L.vx / sped;
                    L.rolled += sped / L.r;
                }
                /* ON THE GROUND THE FREE TUMBLE ENDS, rolled or not: what turns the
                   piece from here is the roll, or nothing. That is the behaviour this
                   arm always had, because both of its branches used to overwrite the
                   tumble; it is now said once and on purpose. The ROLL AXIS is
                   deliberately NOT cleared here. Clearing it is what the shared triple
                   did, and since shat_axis falls back to identity on a zero axis while
                   rolled is still positive, a piece that had rolled snapped back to its
                   launch orientation on the very tick it settled -- friction subtracts a
                   fixed amount and so takes the horizontal speed to exactly zero, which
                   lands in this branch and rested on the same tick. */
                L.tx = L.ty = L.tz = 0.0f;
            }

            /* REST: the chunk pool's own 0.002 cells/tick threshold, or the backstop.
               THE BACKSTOP SITS ON THE CONTACT AND NOT INSIDE THE ROLL ARM, because the
               runaway case never reaches the roll arm -- a backstop parked there is
               unreachable exactly when it is needed. */
            if (L.vx*L.vx + L.vy*L.vy + L.vz*L.vz < 4.0e-6f || frame - L.groundTick > SHATTER_ROLL_MAX) {
                const int to = (frame - L.groundTick > 60) ? 1 : 0;
                L.resting = true; L.restTick = frame;
                L.vx = L.vy = L.vz = 0.0f;
                /* THE EULER GOES IN BEFORE to=, NEVER AFTER IT. The backstop leg of the
                   shatter gate anchors to=1 to the END of this line, so a field appended
                   past it stops matching in silence. It is printed at all because the
                   rotation is otherwise unobservable from outside the renderer, and
                   every existing leg of that gate reads positions: a piece whose
                   rotation has run away rests with euler terms in the tens of radians,
                   where flight alone can only put a few there. */
                printf("SHATTER|rest|id=%d|k=%d|frame=%d|at=%.3f,%.3f,%.3f|ground=%.3f|low=%.3f|bounces=%d|rolled=%.3f|euler=%.2f,%.2f,%.2f|to=%d\n",
                       L.id, L.k, frame, L.px, L.py, L.pz,
                       efx_ground(L.px, L.pz), L.low, L.bounces, L.rolled,
                       L.ex, L.ey, L.ez, to);
            }
        }
        if (!L.resting && L.vy != 0.0f) { L.ex += L.tx; L.ey += L.ty; L.ez += L.tz; }
        i++;
    }
    fflush(stdout);
}

/* Mission boundary and shutdown. The mesh cache is keyed by INDEX into g_pack, so it must
   not outlive the pack it was built from. */
void shatter_reset(void)
{
    for(const auto& p:g_shatLive)vehicle_budget_end(p.vehicleTicket);
    destruction_budget_reset();
    g_shatMesh.clear();
    g_shatMeshUnit.clear();
    g_shatLive.clear();
    g_shatLastTick = -1;
    g_shatDropped  = 0;
    g_shatSerial   = 0;
}

/* ================================================================================
 * DRAW. One draw_mesh per piece, through the SAME path everything else uses.
 * ============================================================================== */
void shatter_draw(int pass, bool fadingPass)
{
    if (g_shatLive.empty()) return;
    const int linger = (int)(g_fx.shatter_linger * 15.0f + 0.5f);
    const float a = g_tickAlpha;                 /* 0 under --shot and --script */
    for (size_t i = 0; i < g_shatLive.size(); i++) {
        const ShatterLive& L = g_shatLive[i];
        /* A PIECE THAT HAS NOT LAUNCHED IS STILL DRAWN, and that is the whole fix for the
           worst bug this feature had. The original design let the death SHED keep drawing
           the standing shell while the pool drew only the launched pieces, on the claim
           that "the shed keeps the LOW sections and the shatter launches the HIGH ones, so
           they never overlap". That claim was FALSE. The launch tick ROUNDS
           (1 - sec/ns) * 7 while build_tri_limit CEILS it on one path and FLOORS it on the
           other, and ceil >= round always, so a section was drawn TWICE -- a ghost welded
           in place while its own copy flew away -- on 3 of the 6 death ticks of a Power
           Plant. With smooth animations on, the player's default, the floor branch could
           also shed PAST a piece boundary and leave a HOLE of triangles drawn by nobody.
           Both were measured off instrumented draw ranges.
           Now the pool owns every triangle of a dying building from the tick it dies, and
           draw_object_mesh suppresses the building itself (see shatter_owns). An unlaunched
           piece sits at its spawn pose, which is exactly where it stood, so the handover is
           invisible -- and the two systems cannot disagree, because there is only one. */
        int alpha = 255;
        float sink = 0.0f;
        if (L.resting) {
            const int age = g_shatLastTick - L.restTick;
            if (age > linger) {
                const float t = (float)(age - linger) / (float)SHATTER_FADE_TICKS;
                const float tc = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
                alpha = (int)(255.0f * (1.0f - tc));
                /* IT SINKS, IT DOES NOT SHRINK. OURS, and a deliberate departure from the
                   cartridge, whose own disappearance law for this class of object is the
                   chunk pool's EFX_CHUNK_SHRINK = -0.005 scale/tick. A shrinking slab
                   reads as a slab being deleted; a settling one reads as rubble the
                   ground is taking back, and the terrain's own depth buffer does the
                   work -- the piece is progressively occluded by the hill it is lying
                   on rather than dissolving in mid-air. The requirement asked for this by name on
                   24 Aug 2026 after seeing the shrink.
                   The distance is the piece's own full height, so it is exactly buried
                   at the end whatever its size, plus a hair so nothing pokes through. */
                sink = tc * (L.low + L.high) * 1.05f;
                if (alpha < 1) continue;
            }
        }
        const bool fading = (alpha < 255);
        if (fading != fadingPass) continue;      /* opaque pieces never touch the blended pass */

        const float px = L.ppx + (L.px - L.ppx) * a;
        const float py = L.ppy + (L.py - L.ppy) * a - sink;
        const float pz = L.ppz + (L.pz - L.ppz) * a;
        const float ex = L.pex + (L.ex - L.pex) * a;
        const float ey = L.pey + (L.ey - L.pey) * a;
        const float ez = L.pez + (L.ez - L.pez) * a;

        float R[9], Rb[9], Rr[9];
        shat_euler(ex, ey, ez, Rb);
        if (L.rolled > 0.0f) { shat_axis(L.rx, L.ry, L.rz, L.rolled, Rr); shat_mul(Rr, Rb, R); }
        else                 { for (int j = 0; j < 9; j++) R[j] = Rb[j]; }

        /* The piece matrix, in MESH units: bring the centroid to the model origin, spin
           it, shrink it. draw_mesh then anchors it at (px,pz) and lifts it to py, so the
           centroid lands exactly on the physics position with no new arithmetic. */
        float M[12];
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 3; c++) M[r*4+c] = R[r*3+c];
            M[r*4+3] = -(R[r*3+0]*L.cmx + R[r*3+1]*L.cmy + R[r*3+2]*L.cmz);
        }
        g_meshAlphaScale = (unsigned char)alpha;
        draw_mesh(L.mi, px, pz, L.face, pass, 0, 0.0f, L.house, 1.0f,
                  py - terrain_y(px, pz), false, WOBBLE_NONE, -1.0f, M,
                  (size_t)L.tri0, (size_t)L.tri1);
        g_meshAlphaScale = 255;
    }
}

/* shatterdump -- the decomposition of every mesh the pack holds, plus the live pool.
   This is how the piece counts in gate_shatter.txt are checked against the PACK rather
   than against a screenshot: a bad weld rule, a shadow section leaking into the piece
   list, or a pack that lost its section tables all show up as a changed number here. */
void shatter_dump(void)
{
    for (size_t mi = 0; mi < g_pack.mesh.size(); mi++) {
        const PackMesh& m = g_pack.mesh[mi];
        const ShatterMesh& sm = shatter_mesh((int)mi);
        if (sm.pieces.empty()) continue;
        int tn = 0;
        for (size_t k = 0; k < sm.pieces.size(); k++) tn += sm.pieces[k].tri1 - sm.pieces[k].tri0;
        printf("SHATTERMESH|%s|mi=%d|pieces=%d|tris=%d|sections=%d\n",
               m.name, (int)mi, (int)sm.pieces.size(), tn, (int)m.sections.size());
        for (size_t k = 0; k < sm.pieces.size(); k++) {
            const ShatterPiece& pc = sm.pieces[k];
            int nsh=0,nop=0,ncu=0,nxl=0;
            for (int t=pc.tri0;t<pc.tri1;t++){int md=m.tris[t].mode;
                if(md==MODE_SHADOW)nsh++;else if(md==MODE_OPAQUE)nop++;
                else if(md==MODE_CUTOUT)ncu++;else nxl++;}
            printf("SHATTERMESH|%s|k=%d|sec=%d..%d|tris=%d|op=%d|cut=%d|xlu=%d|shadow=%d|r=%.1f|low=%.1f|diag=%.1f|flat=%d\n",
                   m.name, (int)k, pc.sec0, pc.sec1, pc.tri1 - pc.tri0,
                   nop,ncu,nxl,nsh, pc.r, pc.low, pc.diag, pc.flat ? 1 : 0);
        }
    }
    int lt = 0;
    for (size_t i = 0; i < g_shatLive.size(); i++)
        lt += g_shatLive[i].tri1 - g_shatLive[i].tri0;
    printf("SHATTERDUMP|live=%d|tris=%d|dropped=%d|pool=%d\n",
           (int)g_shatLive.size(), lt, g_shatDropped, SHATTER_MAX_PIECES);
    fflush(stdout);
}

/* ---------- wreck_mod.h ---------- */

bool g_wreckDraw = true;
int  g_wreckMesh = -2;

/* WHERE THE BRAIN ACTUALLY PUT StaticCells, found rather than assumed: the first
   NUL-terminated string in the raw buffer that ends in ".tga", walked back to its
   start. Every exported cell name ends that way and nothing before StaticCells does,
   so the first hit IS the array. Returns (size_t)-1 when the buffer holds no cell name
   at all, which is a different failure and is reported as one. */
size_t wreck_brain_cells_offset(const CNCMapDataStruct& md)
{
    const unsigned char* raw = (const unsigned char*)&md;
    for (size_t k = 0; k + 8 < sizeof md; k++) {
        if (memcmp(raw + k, ".tga", 4) == 0) {
            size_t j = k;
            while (j > 0 && raw[j - 1] != 0) j--;
            return j;
        }
    }
    return (size_t)-1;
}

/* THE PRINTED ASSERTION. One line in every log, whichever way it goes, because a silent
   agreement is worth as much as a silent disagreement is dangerous. The machine-readable
   line carries a VERDICT WORD and the two offsets beside it; the gate reads the verdict
   and never the offsets, so a platform where the pair legitimately comes out elsewhere
   still passes. */
bool wreck_layout_ok(const CNCMapDataStruct& md)
{
    const size_t host  = (size_t)offsetof(CNCMapDataStruct, StaticCells);
    const size_t brain = wreck_brain_cells_offset(md);
    if (brain == (size_t)-1) {
        fprintf(stderr, "STATICCELLS|verdict=NOCELLS|host=%lu|brain=-1|skew=0|rec=%lu\n",
                (unsigned long)host, (unsigned long)sizeof(CNCStaticCellStruct));
        fprintf(stderr, "STATICCELLS: the brain returned a map buffer with no cell name "
                        "in it, so its layout cannot be checked and no terrain "
                        "decoration is read.\n");
        return false;
    }
    fprintf(stderr, "STATICCELLS|verdict=%s|host=%lu|brain=%lu|skew=%+ld|rec=%lu\n",
            (host == brain) ? "AGREE" : "DISAGREE",
            (unsigned long)host, (unsigned long)brain,
            (long)host - (long)brain,
            (unsigned long)sizeof(CNCStaticCellStruct));
    fprintf(stderr, "STATICCELLS: brain wrote the array at %lu, this build compiled it "
                    "at %lu (skew %+ld), cell record %lu bytes -- %s\n",
            (unsigned long)brain, (unsigned long)host,
            (long)host - (long)brain,
            (unsigned long)sizeof(CNCStaticCellStruct),
            (host == brain) ? "AGREE" : "DISAGREE");
    if (host != brain) {
        fprintf(stderr,
                "*** THE HOST AND THE BRAIN DISAGREE ABOUT CNCMapDataStruct.\n"
                "*** Only StaticCells is affected: it is the sole field after "
                "ScenarioName, which is char[_MAX_FNAME + _MAX_EXT], and those two "
                "macros are set in cnc_eyes.cpp from the brain's own wwstd.h. Every "
                "field before it (MapCellX..Theater, and ScenarioName's own start) is "
                "at the same offset either way and is still correct.\n"
                "*** Nothing is read through the skew and no terrain decoration is "
                "drawn. Rebuild both sides from one tree.\n");
        return false;
    }
    return true;
}

/* Is this exported cell name the template the wreck stands on? The exported string is
   "<IniName>_i<icon>.tga"; compare the stem case-insensitively and take the icon from
   the struct's own field rather than by re-parsing the string, because the cartridge
   selects on the (template, icon) PAIR and the pair is what has to match. */
bool wreck_is_our_cell(const CNCStaticCellStruct& c)
{
    if (c.IconNumber != 0)
        return false;
    const char* n = c.TemplateTypeName;
    const char* w = WRECK_TYPE_CODE;
    size_t i = 0;
    for (; w[i]; i++) {
        char a = n[i], b = w[i];
        if (a >= 'a' && a <= 'z') a = (char)(a - 'a' + 'A');
        if (b >= 'a' && b <= 'z') b = (char)(b - 'a' + 'A');
        if (a != b) return false;
    }
    return n[i] == '_' && n[i + 1] == 'i';
}

/* Read the scenario's terrain once. Safe to call on a brain that failed the layout
   check: it simply records nothing. */
void wreck_scan(const CNCMapDataStruct& md)
{
    g_wrecks.clear();
    g_wreckMesh = -2;
    if (!wreck_layout_ok(md))
        return;
    const int w = md.MapCellWidth, h = md.MapCellHeight;
    if (w <= 0 || h <= 0)
        return;
    long total = (long)w * (long)h;
    if (total > (long)MAX_EXPORT_CELLS)
        total = (long)MAX_EXPORT_CELLS;
    for (long i = 0; i < total; i++) {
        if (!wreck_is_our_cell(md.StaticCells[i]))
            continue;
        WreckCell c;
        c.x = md.MapCellX + (int)(i % w);
        c.y = md.MapCellY + (int)(i / w);
        g_wrecks.push_back(c);
    }
    fprintf(stderr, "wreck: %d cell%s carry N64 draw index 38 (PC template 70 "
                    "\"%s\", icon 0) on this map\n",
            (int)g_wrecks.size(), g_wrecks.size() == 1 ? "" : "s", WRECK_TYPE_CODE);
}

/* The mesh, looked up once. A pack baked before this mesh existed simply has no such
   type, and that is said once rather than silently drawing nothing forever. */
int wreck_mesh(void)
{
    if (g_wreckMesh != -2)
        return g_wreckMesh;
    std::map<std::string, PackType>::iterator it = g_pack.type.find(WRECK_TYPE_CODE);
    g_wreckMesh = (it == g_pack.type.end()) ? -1 : it->second.mesh;
    if (g_wreckMesh < 0 && !g_wrecks.empty())
        fprintf(stderr, "wreck: this pack carries no \"%s\" mesh, so %d cell%s that "
                        "should show one show bare ground. Re-bake the packs.\n",
                WRECK_TYPE_CODE, (int)g_wrecks.size(),
                g_wrecks.size() == 1 ? "" : "s");
    return g_wreckMesh;
}

/* Drawn with the walls' own two tests and the walls' own anchor. The cartridge's
   cell-decoration path passes yaw 0 and takes its piece offset from entry 0 of the
   connectivity table at RAM 0x802100D0, which is offset 0, so the model is UNROTATED on
   the cell centre; face -1 is how this renderer spells that. Per-vertex ground for the
   same reason the walls take it: the airframe is 0.81 x 0.67 cells and overhangs its
   own cell, so a single ground height under the anchor would float one end of it on
   any slope. */
void wreck_draw(void)
{
    if (!g_wreckDraw || g_wrecks.empty())
        return;
    const int mi = wreck_mesh();
    if (mi < 0)
        return;
    g_meshGroundPerVertex = true;
    for (size_t i = 0; i < g_wrecks.size(); i++) {
        const WreckCell& c = g_wrecks[i];
        if (!wreck_cell_visible(c, mi))
            continue;
        /* the remastered crashed Orca under Enhanced (ebld_terr.h), at the same anchor
           and with the same per-vertex ground */
        const int er = eterr_cell_draw(ETERR_WRECK, WRECK_TYPE_CODE, c.x, c.y, MODE_OPAQUE);
        if (er == ETERR_OFF)
            continue;
        if (er == ETERR_NONE)
            draw_mesh(mi, (float)c.x + 0.5f, (float)c.y + 0.5f, -1, MODE_OPAQUE,
                      0, 0.0f, 0, 1.0f, WRECK_YLIFT);
        g_nMesh++;
    }
    g_meshGroundPerVertex = false;
}

/* THE GATE'S OWN WINDOW ON THIS PASS, built like walldump's beside it and then carried
   one step further, because walldump's shape is exactly what let a sibling gate report
   green with a floating crate. A mesh index of -1 says the pack was not re-baked, and
   drawn=0 on a cell the camera is looking at says the cull is wrong rather than the art
   -- but neither says WHERE the model went. So this also prints, per cell, the anchor
   the pass hands draw_mesh, the terrain height under that anchor, the lift added on top
   of it, and the SCREEN POINT that ground position projects to under the camera as it
   stands. The gate holds that screen point against the pixels that actually changed,
   which is a claim about position that drawing in the wrong place cannot satisfy. */
void wreck_dump(int fbw, int fbh)
{
    const int mi = wreck_mesh();
    int drawn = 0;
    for (size_t i = 0; i < g_wrecks.size(); i++) {
        const WreckCell& c = g_wrecks[i];
        /* The SAME predicate the pass itself applies, evaluated here rather than read
           back off the last frame, so the dump answers even before a frame has been
           drawn, which is how walldump beside it behaves. */
        const int shown = wreck_cell_visible(c, mi) ? 1 : 0;
        drawn += shown;
        const float ax = (float)c.x + 0.5f, az = (float)c.y + 0.5f;
        const float gy = terrain_y(ax, az);
        /* THE GROUND POINT, NOT THE MODEL'S ORIGIN, and the difference is the whole
           value of this line. Projecting gy + WRECK_YLIFT would move this reference by
           exactly the amount any lift moves the pixels, and the gate comparing the two
           would agree with itself no matter how far off the ground the model floated.
           gy alone is a fact about the terrain that the draw cannot influence. */
        float col = -1.0f, row = -1.0f;
        world_to_screen(ax, gy, az, fbw, fbh, &col, &row);
        printf("WRECKDUMP|%d,%d|mesh=%d|drawn=%d|anchor=%.3f,%.3f|ground=%.3f|"
               "lift=%.3f|screen=%.1f,%.1f\n",
               c.x, c.y, mi, shown, ax, az, gy, WRECK_YLIFT, col, row);
    }
    printf("WRECKDUMP-END|cells=%d|drawn=%d|mesh=%d|code=%s|fb=%dx%d\n",
           (int)g_wrecks.size(), drawn, mi, WRECK_TYPE_CODE, fbw, fbh);
}

/* ---------- n64fix_mod.h ---------- */

bool g_n64fixLoaded = false;
bool g_n64fixOn = true;
bool g_n64fixLast = false;
int  g_n64fixDrawn = 0;

/* One file, read whole and checked before anything of it is kept. */
bool n64fix_read_one(const char* path, N64FixModel& m)
{
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    std::vector<unsigned char> b;
    {
        unsigned char chunk[65536];
        size_t n;
        while ((n = fread(chunk, 1, sizeof chunk, f)) > 0)
            b.insert(b.end(), chunk, chunk + n);
    }
    fclose(f);
    size_t o = 0;
    bool ok = true;
    #define N64X_NEED(n) do { if (o + (size_t)(n) > b.size()) { ok = false; goto done; } } while (0)
    {
        uint32_t ver = 0, np = 0, nt = 0, ng = 0, ntri = 0;
        char type[9];
        N64X_NEED(32);
        if (memcmp(&b[0], "N64X", 4) != 0) { ok = false; goto done; }
        memcpy(&ver, &b[4], 4);
        if (ver != 1 && ver != 2) {
            fprintf(stderr, "n64fix: %s is format version %u, this build reads 1 and 2 "
                            "-- skipped\n", path, ver);
            return false;
        }
        memcpy(type, &b[8], 8);
        type[8] = 0;
        memcpy(&np, &b[16], 4);
        memcpy(&nt, &b[20], 4);
        memcpy(&ng, &b[24], 4);
        memcpy(&ntri, &b[28], 4);
        o = 32;
        if (np == 0 || np > 256 || nt > 256 || ng > 4096 || ntri > 65536) { ok = false; goto done; }
        m.type = type;
        m.nparts = (int)np;
        m.tex.resize(nt);
        for (uint32_t t = 0; t < nt; t++) {
            uint16_t w = 0, h = 0;
            N64X_NEED(8);
            memcpy(&w, &b[o], 2);
            memcpy(&h, &b[o + 2], 2);
            const unsigned char flags = b[o + 4];
            o += 8;
            if (w == 0 || h == 0 || w > 256 || h > 256 || (w & (w - 1)) || (h & (h - 1))) {
                ok = false; goto done;
            }
            const size_t sz = (size_t)w * h * 4;
            N64X_NEED(sz);
            m.tex[t].w = w;
            m.tex[t].h = h;
            m.tex[t].base.assign(b.begin() + o, b.begin() + o + sz);
            o += sz;
            if (flags & 1) {
                N64X_NEED(sz);
                m.tex[t].gdi.assign(b.begin() + o, b.begin() + o + sz);
                o += sz;
            }
        }
        uint32_t seen = 0;
        int lastPart = -1;
        m.group.resize(ng);
        for (uint32_t g = 0; g < ng; g++) {
            N64FixGroup& G = m.group[g];
            int16_t part = 0, tex = 0;
            uint32_t n = 0;
            N64X_NEED(12);
            memcpy(&part, &b[o], 2);
            memcpy(&tex, &b[o + 2], 2);
            G.mode = b[o + 4];
            G.wrap = b[o + 5];
            memcpy(&n, &b[o + 8], 4);
            o += 12;
            G.part = part;
            G.tex = tex;
            /* ascending part order is what lets the attach lay the parts out as the
               contiguous runs draw_mesh walks */
            /* the wrap byte's top nibble is the running-track flipbook, which no
               building has */
            if (part < lastPart || part < 0 || part >= (int)np || tex < -1 || tex >= (int)nt
                || (G.mode != MODE_OPAQUE && G.mode != MODE_CUTOUT && G.mode != MODE_XLU)
                || (G.wrap & 0xF0)) {
                ok = false; goto done;
            }
            lastPart = part;
            N64X_NEED((size_t)n * 3 * 24);
            G.v.resize((size_t)n * 3);
            for (size_t k = 0; k < G.v.size(); k++) {
                PackVert& v = G.v[k];
                memcpy(&v.x, &b[o], 4);
                memcpy(&v.y, &b[o + 4], 4);
                memcpy(&v.z, &b[o + 8], 4);
                memcpy(&v.u, &b[o + 12], 4);
                memcpy(&v.v, &b[o + 16], 4);
                v.r = b[o + 20]; v.g = b[o + 21]; v.b = b[o + 22]; v.a = b[o + 23];
                o += 24;
            }
            seen += n;
        }
        /* Version 2: the texture books, as swaps of one texture for another per slot. */
        if (ver >= 2) {
            uint32_t nb = 0;
            N64X_NEED(4);
            memcpy(&nb, &b[o], 4);
            o += 4;
            if (nb > 4) { ok = false; goto done; }
            m.book.resize(nb);
            for (uint32_t k = 0; k < nb; k++) {
                N64FixBook& B = m.book[k];
                int16_t from = 0;
                uint32_t ns = 0;
                N64X_NEED(8);
                B.letter = (char)b[o];
                memcpy(&from, &b[o + 2], 2);
                memcpy(&ns, &b[o + 4], 4);
                o += 8;
                if (B.letter < 'T' || B.letter > 'W' || from < 0 || from >= (int)nt
                    || ns == 0 || ns > 400) {
                    ok = false; goto done;
                }
                B.from = from;
                N64X_NEED((size_t)ns * 2);
                B.slotTex.resize(ns);
                for (uint32_t q = 0; q < ns; q++) {
                    int16_t t = 0;
                    memcpy(&t, &b[o], 2);
                    o += 2;
                    if (t < 0 || t >= (int)nt) { ok = false; goto done; }
                    B.slotTex[q] = t;
                }
            }
        }
        if (seen != ntri || o != b.size()) ok = false;
    }
done:
    #undef N64X_NEED
    if (!ok)
        fprintf(stderr, "n64fix: %s is damaged or truncated -- skipped\n", path);
    return ok;
}

/* Once per process, like the authored models: the files do not depend on the mission.
   SCANNED BY NAME rather than by listing the directory, over every structure the engine
   knows, so a newly approved type is installed by dropping its file in and nothing has
   to be registered. */
void n64fix_load(const char* dir)
{
    if (g_n64fixLoaded) return;
    g_n64fixLoaded = true;
    std::vector<std::string> types;
    static const char* const STRUCT_TYPES[] = {
        "AFLD", "ATWR", "BIO", "EYE", "FACT", "FIX", "GTWR", "GUN", "HAND", "HOSP",
        "HPAD", "HQ", "MISS", "NUK2", "NUKE", "OBLI", "PROC", "PYLE", "SAM", "SILO",
        "TMPL", "WEAP", "ARCO"
    };
    for (size_t i = 0; i < sizeof STRUCT_TYPES / sizeof STRUCT_TYPES[0]; i++)
        types.push_back(STRUCT_TYPES[i]);
    for (int k = 1; k <= 37; k++) {                     /* the civilian buildings */
        char v[8];
        snprintf(v, sizeof v, "V%02d", k);
        types.push_back(v);
    }
    std::string names;
    for (size_t i = 0; i < types.size(); i++) {
        char path[512];
        snprintf(path, sizeof path, "%sn64fix/%s.n64x", dir && *dir ? dir : "",
                 types[i].c_str());
        N64FixModel m;
        if (!n64fix_read_one(path, m))
            continue;
        if (m.type != types[i]) {
            fprintf(stderr, "n64fix: %s says it is %s -- skipped\n", path, m.type.c_str());
            continue;
        }
        names += (names.empty() ? "" : " ") + m.type;
        g_n64fix.push_back(m);
    }
    fprintf(stderr, "n64fix: %d fixed cartridge building%s for Enhanced%s%s\n",
            (int)g_n64fix.size(), g_n64fix.size() == 1 ? "" : "s",
            names.empty() ? "" : ": ", names.c_str());
}

GLuint n64fix_upload(const std::vector<unsigned char>& px, int w, int h, bool bled)
{
    /* The same bleed and the same texture state load_pack gives every pack texture, so
       the bilinear switch and the alpha test treat these exactly as they treat those. */
    std::vector<unsigned char> prepared;
    const unsigned char* pixels = px.data();
    if (!bled) {
        prepared = px;
        fx_bleed_rgba(prepared.data(), w, h, 4);
        pixels = prepared.data();
    }
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fx_filter_mode(GL_NEAREST));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fx_filter_mode(GL_NEAREST));
    fx_filter_note(id, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    return id;
}

/* After every load of the mission pack: append each fixed model the pack has a
   cartridge model for, and remember which cartridge mesh it stands in for. Before the
   liveries are built, so a skirmish seat's colour reaches these textures too: they
   keep both decodes exactly as a pack texture with a house variant does. pack_free
   deletes the textures with the rest of the pack, because they ARE pack textures. */
void n64fix_attach(void)
{
    const size_t ncart = g_pack.mesh.size();
    g_n64fixOf.assign(ncart, -1);
    g_n64fixBookOf.assign(ncart, -1);
    if (g_n64fix.empty()) return;
    int attached = 0;
    std::string refused;
    for (size_t k = 0; k < g_n64fix.size(); k++) {
        const N64FixModel& fm = g_n64fix[k];
        std::map<std::string, PackType>::const_iterator it = g_pack.type.find(fm.type);
        if (it == g_pack.type.end() || it->second.conf < 1) continue;
        const int cmi = it->second.mesh;
        if (cmi < 0 || cmi >= (int)ncart) continue;
        const PackMesh& cart = g_pack.mesh[cmi];
        if ((int)cart.parts.size() != fm.nparts) {
            char why[96];
            snprintf(why, sizeof why, " %s(parts %d, file %d)", fm.type.c_str(),
                     (int)cart.parts.size(), fm.nparts);
            refused += why;
            continue;
        }
        const int tex0 = (int)g_pack.tex.size();
        for (size_t t = 0; t < fm.tex.size(); t++) {
            const N64FixTex& ft = fm.tex[t];
            PackTex pt;
            pt.w = pt.uw = ft.w;
            pt.h = pt.uh = ft.h;
            pt.gl_gdi = 0;
            for (int e = 0; e < 7; e++) pt.gl_extra[e] = 0;
            pt.gl = n64fix_upload(ft.base, ft.w, ft.h);
            if (!ft.gdi.empty()) {
                pt.gl_gdi = n64fix_upload(ft.gdi, ft.w, ft.h);
                pt.nod = ft.base;          /* unbled, as load_pack keeps them */
                pt.gdi = ft.gdi;
            }
            g_pack.tex.push_back(pt);
        }
        PackMesh m;
        memset(m.name, 0, sizeof m.name);
        snprintf(m.name, sizeof m.name, "n64x:%s", fm.type.c_str());
        m.parts = cart.parts;
        m.animFrames = cart.animFrames;
        m.animTicksPerFrame = cart.animTicksPerFrame;
        m.clips = cart.clips;
        m.animMat = cart.animMat;
        m.animVis = cart.animVis;
        size_t gi = 0;
        for (int p = 0; p < fm.nparts; p++) {
            m.parts[p].tri0 = (int)m.tris.size();
            for (; gi < fm.group.size() && fm.group[gi].part == p; gi++) {
                const N64FixGroup& G = fm.group[gi];
                for (size_t v = 0; v + 2 < G.v.size(); v += 3) {
                    PackTri t;
                    t.tex = G.tex < 0 ? -1 : tex0 + G.tex;
                    t.mode = G.mode;
                    t.wrap = G.wrap;
                    t.v[0] = G.v[v]; t.v[1] = G.v[v + 1]; t.v[2] = G.v[v + 2];
                    m.tris.push_back(t);
                }
            }
            const PackPart& cp = cart.parts[p];
            for (int i = cp.tri0; i < cp.tri0 + cp.ntris && i < (int)cart.tris.size(); i++)
                if (cart.tris[i].mode == MODE_SHADOW)
                    m.tris.push_back(cart.tris[i]);
            m.parts[p].ntris = (int)m.tris.size() - m.parts[p].tri0;
        }
        const int fi = (int)g_pack.mesh.size();
        g_n64fixOf[cmi] = fi;
        g_pack.mesh.push_back(m);
        attached++;
        /* THE TEXTURE BOOKS, as meshes of the fixed model's own triangles. For each
           image a book shows, a copy of the fixed mesh's parts holding only the triangles
           textured `from`, retextured with that image. Drawn over the fixed base, they
           are the SAME triangles with the same pose, so they win the depth test exactly
           the way the cartridge's own copied books do, with no bias. One mesh per
           distinct image, not per slot: the Refinery's 100 slots show two images. */
        for (size_t bk = 0; bk < fm.book.size(); bk++) {
            const N64FixBook& B = fm.book[bk];
            std::map<int, int> meshOfTex;
            for (size_t k = 0; k < B.slotTex.size(); k++) {
                char code[24];
                snprintf(code, sizeof code, "%s%c%d", fm.type.c_str(), B.letter, (int)k);
                std::map<std::string, PackType>::const_iterator vt = g_pack.type.find(code);
                if (vt == g_pack.type.end() || vt->second.mesh < 0
                    || vt->second.mesh >= (int)ncart)
                    continue;
                const int st = B.slotTex[k];
                if (st == B.from) continue;            /* the base already shows it */
                std::map<int, int>::iterator mt = meshOfTex.find(st);
                if (mt == meshOfTex.end()) {
                    const PackMesh& base = g_pack.mesh[fi];
                    PackMesh bm;
                    memset(bm.name, 0, sizeof bm.name);
                    snprintf(bm.name, sizeof bm.name, "n64x:%s:%c", fm.type.c_str(),
                             B.letter);
                    bm.parts = base.parts;
                    bm.animFrames = base.animFrames;
                    bm.animTicksPerFrame = base.animTicksPerFrame;
                    bm.clips = base.clips;
                    bm.animMat = base.animMat;
                    bm.animVis = base.animVis;
                    for (size_t p = 0; p < base.parts.size(); p++) {
                        const PackPart& bp = base.parts[p];
                        bm.parts[p].tri0 = (int)bm.tris.size();
                        for (int i = bp.tri0; i < bp.tri0 + bp.ntris; i++)
                            if (base.tris[i].tex == tex0 + B.from) {
                                bm.tris.push_back(base.tris[i]);
                                bm.tris.back().tex = tex0 + st;
                            }
                        bm.parts[p].ntris = (int)bm.tris.size() - bm.parts[p].tri0;
                    }
                    meshOfTex[st] = (int)g_pack.mesh.size();
                    g_pack.mesh.push_back(bm);
                    mt = meshOfTex.find(st);
                }
                g_n64fixBookOf[vt->second.mesh] = mt->second;
            }
        }
    }
    fprintf(stderr, "n64fix: %d of %d fixed buildings attached to %s%s%s\n", attached,
            (int)g_n64fix.size(), g_pack.scen,
            refused.empty() ? "" : "; REFUSED, the cartridge model's parts differ:",
            refused.c_str());
}

/* THE ONE DECISION, asked by draw_object_mesh for the base model only (the texture
   books, doors, rigs and damage overlay are separate commands and keep their own
   meshes). Scene assembly: which mesh, not how it is drawn. */
int n64fix_mesh_for(int mi, const SimObject& o)
{
    if (!g_n64fixOn || !g_fx.enabled || o.kind != K_BUILDING)
        return mi;
    if (mi < 0 || mi >= (int)g_n64fixOf.size())
        return mi;
    const int fi = g_n64fixOf[mi];
    if (fi < 0 || fi >= (int)g_pack.mesh.size())
        return mi;
    /* going up, being sold, damaged, dying or in pieces: the cartridge's own orders
       (sections, overlay, shed, shatter) only exist for the cartridge's own mesh */
    if (building_constructing(o) || o.str <= 0 || cart_is_damaged(o)
        || construction_frac(o) < 1.0f || shatter_owns(o))
        return mi;
    /* the debug pack is a side by side of cartridge art; it wins where it applies */
    if (debug_meshes_on() && g_debugMeshOf.count(mi))
        return mi;
    return fi;
}

/* The Database tab's turntable (codex_mod.h): a type's model with no object behind it,
   so no build or damage state to ask. The fixed model under Enhanced, else `mi`. */
int n64fix_codex_mesh(int mi)
{
    if (!g_n64fixOn || !g_fx.enabled)
        return mi;
    if (mi < 0 || mi >= (int)g_n64fixOf.size())
        return mi;
    if (debug_meshes_on() && g_debugMeshOf.count(mi))
        return mi;
    const int fi = g_n64fixOf[mi];
    return (fi >= 0 && fi < (int)g_pack.mesh.size()) ? fi : mi;
}
