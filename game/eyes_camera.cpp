/* eyes_camera.cpp -- the camera, screen shake and screen to world.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

int   g_shakeFrame = -10000;
float g_shakeAmp   = 0.0f;

void shake_note(float amp)
{
    if (amp <= 0.0f) return;
    /* a stronger blast overrides a weaker one; an equal one only restarts an expired shake */
    if (amp >= g_shakeAmp || g_engineFrame - g_shakeFrame >= SHAKE_TICKS) {
        g_shakeAmp   = amp;
        g_shakeFrame = g_engineFrame;
    }
}

void shake_offset(float* sx, float* sz)
{
    *sx = 0.0f; *sz = 0.0f;
    if (!g_fx.shake_on) return;
    /* AND A RISING STRUCTURE'S RUMBLE (ebld_place.h), Enhanced only and the player's own
       buildings only, on top of whatever jolt is playing: zero everywhere else, so a frame
       without one is the frame it always was */
    {
        float rx = 0.0f, rz = 0.0f;
        eplc_rumble(&rx, &rz);
        if (rx != 0.0f || rz != 0.0f) {
            *sx = rx * g_fx.shake_amount;
            *sz = rz * g_fx.shake_amount;
        }
    }
    if (g_shakeAmp <= 0.0f) return;
    const float t = (float)(g_engineFrame - g_shakeFrame) + g_tickAlpha;
    if (t < 0.0f || t >= (float)SHAKE_TICKS) return;
    /* quadratic decay: a hard jolt that is gone rather than a wobble that outstays it */
    const float d = 1.0f - t / (float)SHAKE_TICKS;
    const float a = g_shakeAmp * d * d * g_fx.shake_amount;
    /* two incommensurate frequencies, so it does not read as a single axis vibration */
    *sx += sinf(t * 2.70f) * a;
    *sz += sinf(t * 3.90f + 1.10f) * a;
}

float g_camFarBoost = 0.0f;
int g_viewW = 1280, g_viewH = 800;

void set_camera(int fbw, int fbh)
{
    if (fbw > 0 && fbh > 0) { g_viewW = fbw; g_viewH = fbh; }
    float shx, shz;
    shake_offset(&shx, &shz);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    /* TAA: a fraction of a pixel's shift, applied ahead of either camera's own matrix
       and only while the post chain blends it back out (fx_post.h, the TAA block). */
    fx_taa_jitter_projection();

    if (g_camMode == CAM_N64) {
        const double Dc    = n64_dist_cells();
        const double zn    = 0.1 * Dc;                                  /* ROM: 0.1*dist  */
        double zf          = 2.0 * Dc + 2096.0 / LEPTONS_PER_CELL;      /* ROM: 2*dist+2096 */
        if (g_camFarBoost > 0.0f && zf < Dc + (double)g_camFarBoost)
            zf = Dc + (double)g_camFarBoost;
        const double top   = zn * tan(cam_fovy_deg() * 0.5 * M_PI / 180.0);
        const double right = top * cam_aspect(fbw, fbh);
        glFrustum(-right, right, -top, top, zn, zf);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glTranslatef(0.0f, 0.0f, -(float)Dc);
        glRotatef(n64_pitch() * 180.0f / (float)M_PI, 1.0f, 0.0f, 0.0f);
        /* Yaw AFTER pitch in the matrix, which means applied to the world FIRST: the
           camera turns about the world's vertical, not about its own tilted one, which
           is what stops the horizon rolling as you look around. */
        if (g_camYaw != 0.0f) glRotatef(g_camYaw * 180.0f / (float)M_PI, 0.0f, 1.0f, 0.0f);
        glTranslatef(-g_camX + shx, -cam_at_y(), -g_camZ + shz);
        return;
    }

    float halfW = (float)fbw * 0.5f / g_zoom;
    float halfH = (float)fbh * 0.5f / g_zoom;
    glOrtho(-halfW, halfW, -halfH, halfH, -4000.0, 4000.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glRotatef(PITCH_DEG, 1.0f, 0.0f, 0.0f);
    glRotatef(YAW_DEG, 0.0f, 1.0f, 0.0f);
    glTranslatef(-g_camX + shx, 0.0f, -g_camZ + shz);
}

/* World -> eye space under CAM_N64. depth is -ze: positive is in front of the camera. */
void n64_eye(double wx, double wy, double wz,
                    double* xe, double* ye, double* depth)
{
    const double p  = n64_pitch();
    const double sp = sin(p), cp = cos(p);
    const double sy = sin((double)g_camYaw), cy = cos((double)g_camYaw);
    const double ax0 = wx - g_camX;
    const double ay  = wy - cam_at_y();
    const double az0 = wz - g_camZ;
    /* glRotatef(yaw, 0,1,0) maps (x,z) -> (x cos + z sin, -x sin + z cos). Written out
       rather than called, because this function is the inverse's only definition of what
       the matrix does and the two must not drift. */
    const double ax = ax0 * cy + az0 * sy;
    const double az = -ax0 * sy + az0 * cy;
    *xe    = ax;
    *ye    = ay * cp - az * sp;
    *depth = n64_dist_cells() - ay * sp - az * cp;
}

/* CLASSIC'S MAP ORIGIN: the whole 1995 pixel the view starts on, and how far past it the
   camera is, in whole SCREEN pixels. The art is still drawn in whole 1995 pixels, each a
   block of `scale` screen pixels, so no single picture differs from the 1995 game's;
   what is finer is the step between pictures. Floored to whole 1995 pixels the view
   moved in steps of `scale` screen pixels, so at 60 frames a second a held scroll that
   wanted 13.3 screen pixels a frame drew 12, 15, 12, 15 at a scale of 3 and 12, 14, 14
   at a scale of 2: an uneven judder in a gesture whose speed never changed. Moving the
   whole map layer by the remaining screen pixels makes each step 13 or 14. A camera on a
   whole 1995 pixel, as every `cam X Z` on whole or half cells is, has no remainder and
   draws exactly as before. dos2d_scene, the projection and its inverse all read this. */
/* THE ZOOM OF CLASSIC'S LARGER VIEW: the whole number of screen pixels to a 1995 pixel
   that comes nearest to the size N64 and Enhanced give a cell at the middle of the screen,
   so all three show about as much map and the wheel zooms all three. Never closer than
   the 1995 view, which fits 200 rows in the window. */
int classic_fit_scale(int fbh)
{
    const double cell = cam_f() * (double)fbh * 0.5 / n64_dist_cells();
    const int s = (int)floor(cell / 24.0 + 0.5), most = fbh / 200 > 1 ? fbh / 200 : 1;
    return s < 1 ? 1 : (s > most ? most : s);
}

void classic_view_origin(int viewW, int viewH, int scale, int* vx, int* vy,
                                float* subX, float* subY)
{
    const float lx = g_camX * 24.0f - (float)viewW * 0.5f;
    const float ly = g_camZ * 24.0f - (float)viewH * 0.5f;
    *vx = (int)floorf(lx);
    *vy = (int)floorf(ly);
    *subX = floorf((lx - (float)*vx) * (float)scale);
    *subY = floorf((ly - (float)*vy) * (float)scale);
}

/* World (x, y, z) in cells -> screen pixel, x right and y DOWN from the top-left.
   Returns false when the point is BEHIND the camera, which orthographic never had to
   report and perspective does: everything that builds a screen bound from world points
   has to drop those rather than trust the number. The returned col/row is still finite
   in that case (the depth is clamped), so a careless caller gets a wild coordinate
   rather than an inf or a NaN. */
bool project_point_original(float wx, float wy, float wz, int fbw, int fbh,
                          float* col, float* row)
{
    if (g_fx.dos_classic) {
        sb_layout(fbw, fbh);
        const float scale = (float)classic_scale();
        const int viewW = classic_view_w();
        const int viewH = classic_view_h();
        int vx = 0, vy = 0;
        float subX = 0.0f, subY = 0.0f;
        classic_view_origin(viewW, viewH, (int)scale, &vx, &vy, &subX, &subY);
        const float ox = g_dbX0 - viewW * scale - subX;
        *col = ox + (wx*24.0f-vx)*scale;
        *row = g_dbY0 - subY + (wz*24.0f-vy)*scale;
        (void)wy;
        return true;
    }
    if (g_camMode != CAM_N64) {
        const float dx = wx - g_camX, dz = wz - g_camZ;
        const float xe = (dx + dz) * COS45;
        const float ye = wy * COS_PITCH + (dx - dz) * COS45 * SIN_PITCH;
        *col = (float)fbw * 0.5f + g_zoom * xe;
        *row = (float)fbh * 0.5f - g_zoom * ye;
        return true;
    }
    double xe, ye, depth;
    n64_eye(wx, wy, wz, &xe, &ye, &depth);
    const bool front = depth > 1.0e-3;
    if (!front) depth = 1.0e-3;
    const double asp = cam_aspect(fbw, fbh);
    const double f   = cam_f();
    *col = (float)((double)fbw * 0.5 * (1.0 + xe * f / (asp * depth)));
    *row = (float)((double)fbh * 0.5 * (1.0 - ye * f / depth));
    return front;
}

ScreenPlaneRay screen_plane_ray(float col, float row, int fbw, int fbh)
{
    const double pitch = n64_pitch();
    const double sinePitch = sin(pitch), cosinePitch = cos(pitch);
    const double distance = n64_dist_cells();
    const double aspect = cam_aspect(fbw, fbh);
    const double focal = cam_f();
    const double viewX = (2.0 * col / (double)fbw - 1.0) * aspect / focal;
    const double viewY = (1.0 - 2.0 * row / (double)fbh) / focal;
    /* The ray, in the YAW-ROTATED frame -- the same frame n64_eye works in. */
    const double rotatedX = viewX;
    const double directionY = viewY * cosinePitch - sinePitch;
    const double rotatedZ = -viewY * sinePitch - cosinePitch;
    /* Undo the yaw to get world directions. Inverse of (x cos + z sin, -x sin + z cos). */
    const double sineYaw = sin((double)g_camYaw), cosineYaw = cos((double)g_camYaw);
    ScreenPlaneRay ray;
    ray.directionX = rotatedX * cosineYaw - rotatedZ * sineYaw;
    ray.directionZ = rotatedX * sineYaw + rotatedZ * cosineYaw;
    /* The eye, in world. In the rotated frame it sits at (0, Dc*sp, Dc*cp) from the
       look-at point, so the same un-rotation applies to its offset. */
    ray.eyeY = cam_at_y() + distance * sinePitch;
    ray.offsetX = -(distance * cosinePitch) * sineYaw;
    ray.offsetZ =  (distance * cosinePitch) * cosineYaw;
    /* A ray that does not descend never reaches the plane. Answered rather than
       clamped: the point is still filled in (far along the ray) so a careless caller
       gets a finite number, but the return value is the truth. */
    ray.hit = (directionY < -1e-6);
    ray.vertical = ray.hit ? directionY : -1e-6;
    ray.cameraX = g_camX;
    ray.cameraZ = g_camZ;
    return ray;
}

bool screen_to_plane(float col, float row, float h, int fbw, int fbh,
                            float* wx, float* wz)
{
    if (g_camMode != CAM_N64) {
        const float u = (col - (float)fbw * 0.5f) / g_zoom + cam_u();
        const float v = ((float)fbh * 0.5f - row) / g_zoom + cam_v()
                        - h * COS_PITCH;             /* height rides the screen vertical */
        const float sum  = u / COS45;                        /* x + z */
        const float diff = v / (COS45 * SIN_PITCH);          /* x - z */
        *wx = (sum + diff) * 0.5f;
        *wz = (sum - diff) * 0.5f;
        return true;                 /* orthographic: every pixel meets every plane */
    }
    return screen_ray_plane(screen_plane_ray(col, row, fbw, fbh), h, wx, wz);
}

/* Screen pixel -> the point on the TERRAIN that projects there.

   The view ray's intersection with each horizontal plane y = h is closed-form
   (screen_to_plane), and along the ray h decreases monotonically, so the ground
   hit is bracketed between the terrain's highest and lowest level. March h from
   the top down until the ray point first dips under the heightfield -- that
   crossing is the VISIBLE surface (a plateau in front wins over the ground it
   hides, exactly like the depth buffer) -- then bisect the last step. Fixed
   step counts, no wall clock, no randomness: deterministic to the bit. A flat
   pack short-circuits to the old closed form. */
bool screen_to_world(float col, float row, int fbw, int fbh, float* wx, float* wz)
{
    if (g_fx.dos_classic) {
        sb_layout(fbw, fbh);
        const float scale = (float)classic_scale();
        const int viewW = classic_view_w();
        const int viewH = classic_view_h();
        const float ox = g_dbX0 - viewW * scale;
        int vx = 0, vy = 0;
        float subX = 0.0f, subY = 0.0f;
        classic_view_origin(viewW, viewH, (int)scale, &vx, &vy, &subX, &subY);
        *wx = (vx+(col-ox+subX)/scale)/24.0f;
        *wz = (vy+(row-g_dbY0+subY)/scale)/24.0f;
        return col >= ox && col < g_dbX0 && row >= g_dbY0 && row < g_dbY0+viewH*scale;
    }
    if (g_pack.corner.empty())
        return screen_to_plane(col, row, 0.0f, fbw, fbh, wx, wz);
    const bool prepared = g_camMode == CAM_N64 && mesh_perf_switch("OPENCNC3D_PREPARED_PICK_RAY");
    ScreenPlaneRay ray = {};
    if (prepared) ray = screen_plane_ray(col, row, fbw, fbh);
    const auto atHeight = [&](float height, float* worldX, float* worldZ) {
        return prepared ? screen_ray_plane(ray, height, worldX, worldZ)
                        : screen_to_plane(col, row, height, fbw, fbh, worldX, worldZ);
    };
    /* Above the horizon there is no ground under this pixel at any height, so the march
       below would test 48 planes and find nothing. Answer once. */
    if (!atHeight(g_terrainHBot - 0.01f, wx, wz))
        return false;
    const int   STEPS = 48, BISECT = 20;
    const float htop = g_terrainHTop + 0.01f, hbot = g_terrainHBot - 0.01f;
    float hHi = htop, hLo = hbot;
    float px, pz;
    bool found = false;
    for (int i = 1; i <= STEPS; i++) {
        const float h = htop + (hbot - htop) * (float)i / (float)STEPS;
        atHeight(h, &px, &pz);
        if (h <= terrain_y(px, pz)) {          /* first dip under the surface */
            hLo = h;
            hHi = htop + (hbot - htop) * (float)(i - 1) / (float)STEPS;
            found = true;
            break;
        }
    }
    if (!found) {                              /* ray never met land: lowest plane */
        atHeight(hbot, wx, wz);
        return true;
    }
    for (int i = 0; i < BISECT; i++) {
        const float h = 0.5f * (hHi + hLo);
        atHeight(h, &px, &pz);
        if (h <= terrain_y(px, pz)) hLo = h; else hHi = h;
    }
    atHeight(0.5f * (hHi + hLo), wx, wz);
    return true;
}

/* THE POINTER KEEPS ITS SIZE THROUGH THE ZOOM, under Enhanced.
 *
 *  The console's cursor is a world object, a mesh lying on the ground at the picked
 *  point, so perspective sizes it like everything else: measured at SCG01EA on a
 *  1280x720 window, the green pointer's box is 38x47 px at the default 3000 leptons,
 *  63x82 at Enhanced's nearest 1920 and 25x33 at the far 4200. A pointer that swells to
 *  two and a half times its size as the view closes in reads as a fault rather than as
 *  depth, so under Enhanced it is held at the size it has at the DEFAULT distance.
 *  Classic keeps the cartridge's behaviour: this returns 1 there and nothing moves.
 *
 *  The factor is the ratio of two depths for the SAME SCREEN ROW: the depth of the
 *  ground under that row now, over the depth of the ground under it with the camera at
 *  N64_DIST_DEF. Pixel size goes as 1/depth, so multiplying the model by it cancels the
 *  zoom and leaves the ordinary within-frame perspective alone (a pointer near the top
 *  of the screen is still smaller than one near the bottom, exactly as at the default
 *  distance). Asking by screen row rather than by the world point is the whole point:
 *  the pointer stays under the hand while the world slides beneath it, so the size it
 *  should have is the one the default camera gives at that place ON THE SCREEN.
 *
 *  For a flat ground at the look-at height, a row whose normalised eye slope is
 *  v = ye/depth meets the ground at depth D sin(p) / (sin(p) - v cos(p)), with D the
 *  rig distance and p the pitch; both vary with the zoom (the pitch follows the
 *  distance on the cartridge's range), and both are read through n64_dist_cells() and
 *  n64_pitch() with g_dist set to the default and put straight back, so the Isometric
 *  row's own distance dial and a fixed free-camera pitch are honoured without a second
 *  copy of either rule. The terrain's real height enters only through v, which is taken
 *  from the actual point: close enough, because both depths see the same row.
 *
 *  At the default distance the two evaluations are the same arithmetic on the same
 *  numbers, so the ratio is exactly 1.0f and the default picture does not move by a bit.
 *  Uniform scale: the width tracks exactly, the height to within the pitch's own change
 *  across the range. Fixed-function arithmetic on one float, nothing a Voodoo 2 cannot
 *  do. */
float cursor_zoom_factor(float wx, float wz)
{
    if (!g_fx.enabled || g_camMode != CAM_N64) return 1.0f;
    double xe, ye, depth;
    n64_eye(wx, terrain_y(wx, wz), wz, &xe, &ye, &depth);
    if (depth < 1.0e-3) return 1.0f;
    const double v = ye / depth;
    const float distNow = g_dist;
    const double Dn = n64_dist_cells(), pn = n64_pitch();
    g_dist = N64_DIST_DEF;
    const double Dd = n64_dist_cells(), pd = n64_pitch();
    g_dist = distNow;
    const double dn = sin(pn) - v * cos(pn);
    const double dd = sin(pd) - v * cos(pd);
    if (dn <= 1.0e-6 || dd <= 1.0e-6) return 1.0f;   /* the row sees no ground */
    const double groundNow = Dn * sin(pn) / dn;
    const double groundDef = Dd * sin(pd) / dd;
    return (float)(groundNow / groundDef);
}

/* Same, snapped to a map cell. Returns false when the point lands off the world grid. */
bool screen_to_cell(float col, float row, int fbw, int fbh, int* cx, int* cy)
{
    float wx, wz;
    if (!screen_to_world(col, row, fbw, fbh, &wx, &wz)) { *cx = *cy = -1; return false; }
    *cx = (int)floorf(wx);
    *cy = (int)floorf(wz);
    /* The temporary presentation pack is 64 cells wide, but original Red Alert
       missions occupy coordinates on a 128-cell engine map. Input in either mode must
       follow the mission rectangle reported by that engine. */
    if (g_raModule)
        return *cx >= g_mapX && *cx < g_mapX + g_mapW &&
               *cy >= g_mapY && *cy < g_mapY + g_mapH;
    return (*cx >= 0 && *cx < g_gridW && *cy >= 0 && *cy < g_gridH);
}

/* WHICH ORIGIN THE POINTER IS ASKING FOR while a building is pending. Classic: the cell
   under the pointer is the building's top-left, as 1995 behaves. Enhanced: the building
   is centred on the pointer and snaps to the nearest whole cell, the way a modern
   placement cursor follows the mouse. Both the hover and the click come through here, so
   the footprint drawn and the footprint placed can never disagree. */
bool place_origin_at(float col, float row, int fbw, int fbh, int* ox, int* oy)
{
    float wx, wz;
    if (!screen_to_world(col, row, fbw, fbh, &wx, &wz)) { *ox = *oy = -1; return false; }
    if (place_modern()) {
        int bw = 1, bh = 1;
        sb_place_dims(&bw, &bh);
        *ox = (int)floorf(wx - (float)bw * 0.5f + 0.5f);
        *oy = (int)floorf(wz - (float)bh * 0.5f + 0.5f);
    } else {
        *ox = (int)floorf(wx);
        *oy = (int)floorf(wz);
    }
    if (g_raModule)
        return *ox >= g_mapX && *ox < g_mapX + g_mapW &&
               *oy >= g_mapY && *oy < g_mapY + g_mapH;
    return (*ox >= 0 && *ox < g_gridW && *oy >= 0 && *oy < g_gridH);
}

/* The ground footprint of the whole window: the four screen corners unprojected onto
   y = 0, reduced to their bounding box in world x/z.

   Under CAM_ORTHO that box is the screen rectangle's diamond. Under CAM_N64 the visible
   ground is a TRAPEZOID, wider at the top of the screen than at the bottom, and this box
   is the smallest rectangle that contains it. A box rather than the trapezoid itself is
   deliberate: every user of it wants a conservative superset (draw at least this much,
   scroll no further than this), and being a superset is the side that cannot pop.

   Cheap enough to call per frame: four unprojections. It does not depend on where the
   camera is, only on how far and how steep, because both modes translate rigidly with
   the camera, but it is recomputed anyway rather than cached and invalidated. */
void view_ground_bounds(int fbw, int fbh,
                               float* x0, float* x1, float* z0, float* z1)
{
    const float sc[4] = { 0.0f, (float)fbw, (float)fbw, 0.0f };
    const float sr[4] = { 0.0f, 0.0f, (float)fbh, (float)fbh };
    *x0 = *z0 = 1e30f;
    *x1 = *z1 = -1e30f;
    for (int i = 0; i < 4; i++) {
        float wx, wz;
        screen_to_world(sc[i], sr[i], fbw, fbh, &wx, &wz);
        if (wx < *x0) *x0 = wx;
        if (wx > *x1) *x1 = wx;
        if (wz < *z0) *z0 = wz;
        if (wz > *z1) *z1 = wz;
    }
}

void audio_follow_camera(int fbw, int fbh)
{
    if (!g_au)
        return;
    float vx0, vx1, vz0, vz1;
    view_ground_bounds(fbw, fbh, &vx0, &vx1, &vz0, &vz1);
    const int cx = (int)(g_camX * TD_PIXELS_PER_CELL);
    const int cy = (int)(g_camZ * TD_PIXELS_PER_CELL);
    int vw = (int)((vx1 - vx0) * TD_PIXELS_PER_CELL);
    int vh = (int)((vz1 - vz0) * TD_PIXELS_PER_CELL);
    if (vw < TD_PIXELS_PER_CELL) vw = TD_PIXELS_PER_CELL;
    if (vh < TD_PIXELS_PER_CELL) vh = TD_PIXELS_PER_CELL;
    cnc_audio_set_listener(g_au, cx, cy, vw, vh);
}

void audio_pump(int fbw, int fbh, int ms, bool vehiclesRunning)
{
    if (!g_au)
        return;
    audio_apply_switches();
    audio_follow_camera(fbw, fbh);
    ambience_update(fbw, fbh);
    vehicle_audio_update(fbw, fbh, vehiclesRunning);
    infantry_audio_update(fbw, fbh, vehiclesRunning);
    cinematic_audio_update(fbw, fbh, vehiclesRunning);
    audio_frame(g_au, ms);
}

/* Move the camera by a screen-space offset in pixels. Everything that scrolls (arrows,
   screen edges, middle-drag) goes through here, so "right" always means right on the
   screen and never "east in world space", which is a different direction under a 45
   degree yaw.

   Under CAM_N64 a screen offset is not a fixed world offset any more: the same pixel
   count covers more ground at the top of the screen than at the bottom. The camera moves
   by the ground distance the offset covers AT THE SCREEN CENTRE, which is the only
   choice that makes a middle-drag feel like dragging the map. That is why this now needs
   the framebuffer size. */
void pan_screen_px(float dcol, float drow, int fbw, int fbh)
{
    if (g_camMode != CAM_N64) {
        const float du = dcol / g_zoom;
        const float dv = -drow / g_zoom;
        /* invert U/V back onto x/z */
        const float sum  = du / COS45;
        const float diff = dv / (COS45 * SIN_PITCH);
        g_camX += (sum + diff) * 0.5f;
        g_camZ += (sum - diff) * 0.5f;
        return;
    }
    /* MEASURED ON A LEVEL PLANE AT THE LOOK-AT HEIGHT, NOT ON THE TERRAIN. Asking the
       terrain made every step depend on the hills under two pixels: where the ground
       under the offset pixel stood higher or lower than the ground under the centre,
       the step came out longer or shorter and also slid the camera north or south. On
       Red Alert's relief a held west scroll drifted 0.65 cells south and back while the
       ground at the screen's corners lurched by up to 5 pixels from one frame to the
       next. A plane through the look-at point gives every frame the same ground
       distance for the same screen distance, and the centre of the screen still moves
       by exactly the pixels asked for. Classic keeps its own flat pixel mapping, which
       screen_to_world answers for it, so its speed is the one it always had. */
    const float cc = (float)fbw * 0.5f, cr = (float)fbh * 0.5f;
    float ax, az, bx, bz;
    if (g_fx.dos_classic) {
        screen_to_world(cc, cr, fbw, fbh, &ax, &az);
        screen_to_world(cc + dcol, cr + drow, fbw, fbh, &bx, &bz);
    } else {
        const float h = cam_at_y();
        screen_to_plane(cc, cr, h, fbw, fbh, &ax, &az);
        screen_to_plane(cc + dcol, cr + drow, h, fbw, fbh, &bx, &bz);
    }
    g_camX += bx - ax;
    g_camZ += bz - az;
}

void clamp_camera(int fbw, int fbh)
{
    /* Enhanced switched off while zoomed into its closer range: back to the console's. */
    if (g_camMode == CAM_N64 && g_dist < dist_min_now()) set_dist(g_dist);
    if (g_camMode != CAM_N64 && g_zoom > zoom_max_now()) set_zoom(g_zoom);
    const float mx0 = (float)g_mapX,            mz0 = (float)g_mapY;
    const float mx1 = (float)(g_mapX + g_mapW), mz1 = (float)(g_mapY + g_mapH);
    if (g_fx.dos_classic) {
        /* Classic's camera is the CENTRE of the visible map, not its top-left.
           Clamp the visible pixel rectangle to the mission rectangle. Working
           in source pixels matches the floor used by dos2d_scene exactly and
           avoids a one-pixel strip past the north or west border. */
        sb_layout(fbw, fbh);
        const int vw = classic_view_w();
        const int vh = classic_view_h();
        /* Red Alert's exported MapCell rectangle includes a one-cell sampling
           collar on each side. Terrain and shroud use it, but a player must
           never scroll the camera into that collar. OriginalMapCell is the
           mission's actual playable rectangle. */
        const int mapX = g_dos2dRa && g_playW > 0 ? g_playX : g_mapX;
        const int mapY = g_dos2dRa && g_playH > 0 ? g_playY : g_mapY;
        const int mapW = g_dos2dRa && g_playW > 0 ? g_playW : g_mapW;
        const int mapH = g_dos2dRa && g_playH > 0 ? g_playH : g_mapH;
        const int minX = mapX * 24, minY = mapY * 24;
        const int maxX = (mapX + mapW) * 24 - vw;
        const int maxY = (mapY + mapH) * 24 - vh;
        /* THE CLAMP KEEPS THE FRACTION, and it used to floor it away. The picture is
           still drawn in whole 1995 pixels, because dos2d_scene and the projection floor
           the camera for themselves; what must not be floored is the camera the next
           frame adds its step to. This runs every frame, so flooring here threw away the
           fraction of every step: a step of 4.4 pixels south or east came out as 4 and
           the same step north or west as 5, so the map scrolled faster one way than the
           other, and once the frame rate passed the scroll speed (266 frames a second at
           1280x720 and the default speed, a step under one pixel) south and east did not
           move at all. Clamping the unfloored edge to the same whole-pixel bounds gives
           the same picture and loses nothing. */
        float left = g_camX * 24.0f - vw * 0.5f;
        float top  = g_camZ * 24.0f - vh * 0.5f;
        /* a map smaller than the view stands in the middle of it */
        left = maxX < minX ? (float)((minX + maxX) / 2)
             : (left < (float)minX ? (float)minX : left > (float)maxX ? (float)maxX : left);
        top  = maxY < minY ? (float)((minY + maxY) / 2)
             : (top < (float)minY ? (float)minY : top > (float)maxY ? (float)maxY : top);
        g_camX = (left + vw * 0.5f) / 24.0f;
        g_camZ = (top + vh * 0.5f) / 24.0f;
        /* a float round trip must not land a hair under the north or west bound, where
           the floor would draw one pixel past it. Stepped up one float at a time rather
           than by a fixed amount, because a fixed nudge rounds away to nothing once the
           camera is far enough from the origin; a few steps always suffice. */
        for (int k = 0; k < 16 && maxX >= minX && floorf(g_camX * 24.0f - vw * 0.5f) < (float)minX; k++)
            g_camX = nextafterf(g_camX, 1e30f);
        for (int k = 0; k < 16 && maxY >= minY && floorf(g_camZ * 24.0f - vh * 0.5f) < (float)minY; k++)
            g_camZ = nextafterf(g_camZ, 1e30f);
        return;
    }

    if (g_camMode == CAM_N64) {
        /* CAM_N64 clamps the LOOK-AT TARGET into the tactical rectangle, not the whole
           visible ground box into it.

           Clamping the box was tried first and is unusable, for a reason worth writing
           down: the trapezoid's far corners reach 12.5 cells sideways and 12.6 cells up
           the map at the default zoom, so demanding that all of it stay inside a 39x26
           tactical rectangle leaves the camera a 14x8 cell pen in the middle and the
           north edge of the mission simply cannot be looked at. That is not a camera,
           it is a cage. The console scrolled by clamping its own scroll centre against
           the map bounds (ROM 0x19A74C), which is what this does.

           Second, weaker rule: do not scroll so far that the view runs off the 64x64
           cell grid the pack actually contains, since past that edge there is no terrain
           to draw and the frame would end in black.

           THE SECOND RULE MAY NEVER SHRINK THE FIRST. An earlier version applied it
           unconditionally and that was a real bug, not a cosmetic one: the visible ground
           BOX is as wide as the far edge of the trapezoid (16.7 cells either side at the
           default distance), so "keep the box inside the grid" capped the target at
           x = 64 - 16.7 = 47.3 on a map whose tactical rectangle runs to x = 59. Eleven
           columns of the mission, including the whole south east staging area of Nod 1,
           could not be centred at any zoom, so a radar click there scrolled as far as it
           was allowed and then quietly clicked a different cell. The grid rule is now
           applied only on the side where it still leaves the entire tactical rectangle
           reachable, which is the promise the player is owed. Where it cannot, the map
           edge shows past the grid and the frame ends in black up there, exactly as the
           console does when you scroll into the corner of a mission. */
        float vx0, vx1, vz0, vz1;
        view_ground_bounds(fbw, fbh, &vx0, &vx1, &vz0, &vz1);
        const float dl = vx0 - g_camX, dr = vx1 - g_camX;   /* box, relative to target */
        const float dt = vz0 - g_camZ, db = vz1 - g_camZ;
        /* Red Alert's world is its own 128-cell map, not the placeholder pack's grid */
        const float GRIDW = (float)(g_raModule ? C3D_MAP_MAX : g_gridW);
        const float GRIDH = (float)(g_raModule ? C3D_MAP_MAX : g_gridH);

        float lo = mx0, hi = mx1;
        const float glo = -dl, ghi = GRIDW - dr;
        if (glo <= mx0) lo = fmaxf(lo, glo);       /* grid rule, but only when it does */
        if (ghi >= mx1) hi = fminf(hi, ghi);       /* not cost us a tactical cell       */
        if (lo > hi) { lo = hi = (mx0 + mx1) * 0.5f; }
        g_camX = fminf(hi, fmaxf(lo, g_camX));

        lo = mz0; hi = mz1;
        const float glo2 = -dt, ghi2 = GRIDH - db;
        if (glo2 <= mz0) lo = fmaxf(lo, glo2);
        if (ghi2 >= mz1) hi = fminf(hi, ghi2);
        if (lo > hi) { lo = hi = (mz0 + mz1) * 0.5f; }
        g_camZ = fminf(hi, fmaxf(lo, g_camZ));
        return;
    }

    /* CAM_ORTHO: clamping in U/V is what makes this a two-line job. The map rectangle is
       axis-aligned in x/z but a diamond on screen, and its screen bounding box is simply
       the min/max of U and V over the four corners. */
    float uMin = 1e30f, uMax = -1e30f, vMin = 1e30f, vMax = -1e30f;
    const float cx[4] = { mx0, mx1, mx0, mx1 };
    const float cz[4] = { mz0, mz0, mz1, mz1 };
    for (int i = 0; i < 4; i++) {
        const float u = (cx[i] + cz[i]) * COS45;
        const float v = (cx[i] - cz[i]) * COS45 * SIN_PITCH;
        if (u < uMin) uMin = u;
        if (u > uMax) uMax = u;
        if (v < vMin) vMin = v;
        if (v > vMax) vMax = v;
    }
    const float halfW = (float)fbw * 0.5f / g_zoom;
    const float halfH = (float)fbh * 0.5f / g_zoom;

    float u = cam_u(), v = cam_v();
    if (uMax - uMin <= 2.0f * halfW) u = (uMin + uMax) * 0.5f;
    else                             u = fminf(uMax - halfW, fmaxf(uMin + halfW, u));
    if (vMax - vMin <= 2.0f * halfH) v = (vMin + vMax) * 0.5f;
    else                             v = fminf(vMax - halfH, fmaxf(vMin + halfH, v));

    const float sum  = u / COS45;
    const float diff = v / (COS45 * SIN_PITCH);
    g_camX = (sum + diff) * 0.5f;
    g_camZ = (sum - diff) * 0.5f;
}

/* A new mission starts at the existing far zoom, in either game. This also runs
   after a menu's Load Mission has restored its camera, so loading a close save does
   not undo the start view. Look-at position, visual rig dials and the save itself are
   untouched. The editor keeps its working camera, and live zoom remains unrestricted. */
void camera_startup_zoom(int fbw, int fbh, bool editing)
{
    if (!editing) {
        set_dist(g_startDistCLI ? g_startDist : DIST_MAX_OURS);
        g_zoom = g_startZoomCLI ? g_startZoom : 0.0f;
    }
    if (g_zoom <= 0.0f) {
        /* Even when N64 boots, C needs an orthographic overview of THIS map rather
           than the previous mission's zoom. Retain the existing auto-fit arithmetic. */
        const float span = (float)(g_mapW + g_mapH) * 0.70710678f;
        const float zx = (float)fbw / (span * 1.06f);
        const float zy = (float)fbh / (span * 0.4472136f * 1.20f);
        g_zoom = fminf(zx, zy);
        fprintf(stderr, "zoom: auto-fit -> %.1f px/cell\n", g_zoom);
    }
}

/* Each mode remembers where it was looking.

   This is not a nicety, it is what makes the toggle usable. The old camera's clamp
   CENTRES the map whenever the map fits in the window, which at its start-up overview
   zoom it always does, so flipping to it throws the view back to the middle of the
   mission. Without a memory, flipping back would land there too and the player would
   have lost the spot he was comparing. Now C returns each camera to its own last
   position, and A/B-ing the same corner of the same battle is one keypress each way. */
void set_cam_mode(int mode)
{
    const int want = (mode == CAM_N64) ? CAM_N64 : CAM_ORTHO;
    static float sx[2] = { 0.0f, 0.0f }, sz[2] = { 0.0f, 0.0f };
    static bool  have[2] = { false, false };
    if (want != g_camMode) {
        sx[g_camMode] = g_camX; sz[g_camMode] = g_camZ; have[g_camMode] = true;
        g_camMode = want;
        if (have[want]) { g_camX = sx[want]; g_camZ = sz[want]; }
    }
    compute_billboard_basis();
}

int g_nFallback = 0, g_nMesh = 0, g_nSprite = 0;

void draw_box(float cx, float cz, float half, float h, float r, float g, float b)
{
    const float x0 = cx - half, x1 = cx + half;
    const float z0 = cz - half, z1 = cz + half;
    const float y0 = 0.0f, y1 = h;
    struct Face { float v[4][3]; float shade; };
    const Face faces[5] = {
        {{{x0,y1,z0},{x1,y1,z0},{x1,y1,z1},{x0,y1,z1}}, 1.00f},
        {{{x0,y0,z0},{x0,y0,z1},{x0,y1,z1},{x0,y1,z0}}, 0.62f},
        {{{x1,y0,z1},{x1,y0,z0},{x1,y1,z0},{x1,y1,z1}}, 0.78f},
        {{{x1,y0,z0},{x0,y0,z0},{x0,y1,z0},{x1,y1,z0}}, 0.70f},
        {{{x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1}}, 0.86f},
    };
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_QUADS);
    for (int f = 0; f < 5; f++) {
        const Face& fa = faces[f];
        glColor3f(r * fa.shade, g * fa.shade, b * fa.shade);
        for (int v = 0; v < 4; v++)
            glVertex3f(fa.v[v][0], fa.v[v][1], fa.v[v][2]);
    }
    glEnd();
}

int g_terrainMargin = 4;
float g_viewX0 = 0.0f, g_viewX1 = 0.0f, g_viewZ0 = 0.0f, g_viewZ1 = 0.0f;
bool  g_viewValid = false;
float g_cullX0 = 0.0f, g_cullX1 = 0.0f, g_cullZ0 = 0.0f, g_cullZ1 = 0.0f;
bool  g_cullValid = false;
bool  g_cullOn = true;

/* THE GROUND-XZ BOX THE CAMERA CAN SEE BETWEEN TWO HORIZONTAL PLANES, which is the
   arithmetic the cull box above is one use of. It is a function rather than the body of
   terrain_cull_bounds because a second pass wants the same rays at a DIFFERENT pair of
   heights: the water reflection draws the world mirrored about the sea plane, so what it
   shows is the camera's view of the slab BELOW that plane, and asking the terrain box
   about it would be asking the wrong question with the right numbers. Returns false, and
   leaves the box untouched, when a screen-corner ray never descends. */
bool view_plane_box(int fbw, int fbh, float hlo, float hhi,
                           float* x0, float* x1, float* z0, float* z1)
{
    const float sc[4] = { 0.0f, (float)fbw, (float)fbw, 0.0f };
    const float sr[4] = { 0.0f, 0.0f, (float)fbh, (float)fbh };
    const float hp[2] = { hhi, hlo };
    float bx0 = 1e30f, bz0 = 1e30f, bx1 = -1e30f, bz1 = -1e30f;
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < 2; k++) {
            float wx, wz;
            if (!screen_to_plane(sc[i], sr[i], hp[k], fbw, fbh, &wx, &wz))
                return false;                /* sky ray: no finite box this frame */
            if (wx < bx0) bx0 = wx;
            if (wx > bx1) bx1 = wx;
            if (wz < bz0) bz0 = wz;
            if (wz > bz1) bz1 = wz;
        }
    *x0 = bx0; *x1 = bx1; *z0 = bz0; *z1 = bz1;
    return true;
}

void terrain_cull_bounds(int fbw, int fbh)
{
    g_cullValid = view_plane_box(fbw, fbh, g_terrainHBot - 0.02f, g_terrainHTop + 0.02f,
                                 &g_cullX0, &g_cullX1, &g_cullZ0, &g_cullZ1);
    if (!g_cullValid) {
        g_cullX0 = g_cullZ0 = 1e30f;
        g_cullX1 = g_cullZ1 = -1e30f;
    }
}
