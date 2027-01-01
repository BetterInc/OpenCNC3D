/* eyes_input.cpp -- scrolling, keys and the pick test.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* THE POINTER PUSHED PAST THE WINDOW IS STILL ASKING TO SCROLL, and until this existed
   it was the one thing the edge could not hear.

   WHAT WAS MEASURED. Drive the real OS pointer across a windowed 1600x960 game the way a
   hand does, in twenty steps, ending past the window: the camera does not move at all,
   because the run of motion events ends, SDL_WINDOWEVENT_LEAVE fires, and the handler
   sets the tracked position to -1,-1 so edge_scroll returns on its own first line. Park
   the pointer instead on the DESKTOP's right edge, which is where a hand pushed hard to
   the right actually ends up, and the same thing happens. Stop the identical sweep one
   point earlier, exactly on the window's last column, and it pans east 10.3 cells. The
   feature worked only for a pointer that stopped dead inside a twelve point target, and
   a thrown pointer does not.

   SO A POINTER OUTSIDE THE WINDOW IS READ AS PRESSED AGAINST THE EDGE IT LEFT BY, and
   its column is taken as the window's own outermost one. Three conditions keep that from
   turning into a camera that wanders off while nobody is playing:

     THE WINDOW MUST STILL HOLD KEYBOARD FOCUS. The caller tests it, as it already did.
     Click anything else and the scrolling stops.

     THE POINTER MUST BE ON THE SAME DISPLAY AS THE WINDOW. On a two display desk a hard
     shove sends the pointer onto the neighbouring screen, and a pointer over there is a
     player who has left, not a player pushing.

     THE POINTER MUST BE LEVEL WITH THE WINDOW, inside its own rows. Off a corner it is
     reaching for something, not pushing.

   HORIZONTAL ONLY IN TIBERIAN DAWN, DELIBERATELY. The same treatment on the top and
   bottom edges would pan the map every time the pointer went up to the menu bar or down
   to the dock, which both live ON the display edges this would be reading. There is no
   such furniture at the left and right edges of a desktop, the reported gesture is
   horizontal, and the right edge is the one the sidebar covers. The vertical strips keep
   the window as their only reference and a thrown pointer still overshoots them; that is
   a known limit and not an oversight.

   The Red Alert module also accepts a pointer just above the content rectangle, inside
   the native title bar, because its original sidebar reaches the window top. Reaching the
   menu bar at the display edge does not scroll. The bottom edge stays inside the game
   because the dock can own the area below it.

   MOUSE FOCUS, NOT KEYBOARD FOCUS, is what says the pointer is elsewhere. It is also
   what protects the case of another window lying on top of this one: the pointer is then
   inside this window's rectangle, so the relative position is not outside anything and
   nothing scrolls here. The one exception, the bottom strip under a task bar or Dock
   that has come up over the game, is edge_push_covered's. */
bool edge_push_from_outside(SDL_Window* win, int dw, int dh,
                                   float mscaleY, int* outC, int* outR)
{
    if (!win || dw <= 0 || dh <= 0) return false;
    if (SDL_GetWindowFlags(win) & SDL_WINDOW_MOUSE_FOCUS) return false;
    int wx = 0, wy = 0, ww = 0, wh = 0;
    SDL_GetWindowPosition(win, &wx, &wy);
    SDL_GetWindowSize(win, &ww, &wh);
    if (ww <= 0 || wh <= 0) return false;
    int gx = 0, gy = 0;
    SDL_GetGlobalMouseState(&gx, &gy);
    /* Which display the pointer is over, worked out from the bounds rather than asked
       for by name, so this needs nothing newer than the rest of the file already does. */
    const int nd = SDL_GetNumVideoDisplays();
    const int wd = SDL_GetWindowDisplayIndex(win);
    int pd = -1;
    for (int i = 0; i < nd; i++) {
        SDL_Rect b;
        if (SDL_GetDisplayBounds(i, &b) != 0) continue;
        if (gx >= b.x && gx < b.x + b.w && gy >= b.y && gy < b.y + b.h) { pd = i; break; }
    }
    if (pd < 0 || pd != wd) return false;
    const int rx = gx - wx, ry = gy - wy;
    if (g_raModule && rx >= 0 && rx < ww && ry < 0 && ry >= -32) {
#ifdef __APPLE__
        SDL_Rect bounds;
        if (SDL_GetDisplayBounds(wd, &bounds) != 0 || gy < bounds.y + 24)
            return false; /* macOS menu bar */
#endif
        *outC = (int)((float)rx * (dw > 0 && ww > 0 ? (float)dw / ww : 1.0f));
        if (*outC >= dw) *outC = dw - 1;
        *outR = 0;
        return true;
    }
    if (ry < 0 || ry >= wh) return false;        /* off a corner, not pushing */
    if (rx >= 0 && rx < ww) return false;        /* still inside, the strips have it */
    *outC = (rx < 0) ? 0 : dw - 1;
    int r = (int)((float)ry * (mscaleY > 0.0f ? mscaleY : 1.0f));
    if (r < 0) r = 0;
    if (r >= dh) r = dh - 1;
    *outR = r;
    return true;
}

/* THE BOTTOM STRIP UNDER A TASK BAR OR A DOCK THAT HAS COME UP OVER THE GAME.

   In fullscreen and borderless play the window's bottom rows are the display's bottom
   rows, and that is exactly where an auto-hiding task bar, a task bar the system keeps on
   top, or the macOS Dock slides up when the pointer is pushed down. The pointer is then
   over that bar and not over the game: SDL reports the mouse as gone, the live loop drops
   its tracked position and the strip falls silent, while the top, left and right edges,
   which no bar covers, go on scrolling. That is the reported shape of the bottom-edge
   fault, and it is not a windowed-only one.

   So a pointer that SDL says has left, but which still stands inside the window's own
   rectangle, in its bottom strip, is read as pressing the bottom edge. Only the bottom
   strip: higher up the same bar is being reached for, not pushed against, and the rows
   below the window (a windowed game above its task bar) stay the bar's, for the reason
   given above edge_push_from_outside. The caller still requires keyboard focus, which an
   ordinary window laid over the game takes when it is clicked and a task bar or Dock
   that merely appears does not; that is what keeps the other-window case quiet.

   Pure arithmetic on the pointer's position relative to the window (points), the window's
   size (points) and the drawable's size (pixels), so the `edgecover` verb can ask it. */
bool edge_cover_decide(int rx, int ry, int ww, int wh, int dw, int dh,
                              int* outC, int* outR)
{
    if (ww <= 0 || wh <= 0 || dw <= 0 || dh <= 0) return false;
    if (rx < 0 || rx >= ww || ry < 0 || ry >= wh) return false;   /* not over the window */
    const float sy = (float)dh / (float)wh, sx = (float)dw / (float)ww;
    const int r = (int)((float)ry * sy);
    if (r < dh - edge_px()) return false;                          /* above the strip */
    int c = (int)((float)rx * sx);
    if (c < 0) c = 0;
    if (c >= dw) c = dw - 1;
    *outC = c;
    *outR = dh - 1;
    return true;
}

bool edge_push_covered(SDL_Window* win, int dw, int dh, int* outC, int* outR)
{
    if (!win || dw <= 0 || dh <= 0) return false;
    if (SDL_GetWindowFlags(win) & SDL_WINDOW_MOUSE_FOCUS) return false;
    int wx = 0, wy = 0, ww = 0, wh = 0, gx = 0, gy = 0;
    SDL_GetWindowPosition(win, &wx, &wy);
    SDL_GetWindowSize(win, &ww, &wh);
    SDL_GetGlobalMouseState(&gx, &gy);
    return edge_cover_decide(gx - wx, gy - wy, ww, wh, dw, dh, outC, outR);
}

/* THE SAME QUESTION INSIDE THE EDITOR'S PLAYTEST, where the game's screen is a
   RECTANGLE IN THE MIDDLE OF THE WINDOW and is not the window.

   WHAT IS DIFFERENT. Playing a map out of the editor keeps the whole editor on screen
   and renders the mission into the map viewport between the rail, the panel, the title
   bar and the view bar. The game is told its screen is that rectangle, so its four
   scroll strips are measured against the VIEWPORT's edges. That is right and is not
   what this is for: the picture is the thing the hand aims at. What the strips cannot
   answer is the same thing they could not answer in the game, a THROWN pointer. It
   crosses the twelve point strip inside one motion report, carries on over the panel,
   and stops at the WINDOW's own wall, where the containment path drops every event, so
   the game never hears it.

   WORSE THAN NOT HEARING IT, before this existed. The last position the game was handed
   kept standing, so if that report happened to land inside a strip the map panned east
   for as long as the pointer sat on the panel, and whether it did depended on nothing
   but how fast the hand crossed the seam.

   SO A PLAYTEST HAS TWO TRIGGERS PER EDGE, exactly as the game has two on its right:
   the viewport's own strip for aim, and the WINDOW's own wall for the throw. Between
   them, in the body of the rail and the panel, nothing scrolls. That middle ground is
   the whole reason this is not simply "outside the viewport is pressed against it":
   the editor's own controls live out there, and a map that panned while the pointer
   crossed the panel would pan on the way out of every playtest.

   ALL FOUR EDGES, unlike the game's version, and for a stated reason. The game refuses
   the pushed pointer treatment vertically because a desktop keeps its menu bar and its
   dock on those two display edges, so reading them as a push would pan the map every
   time the hand went up to a menu. A window's own top and bottom edges are the editor's
   title bar and view bar, furniture this program drew, and both are inert for as long
   as a playtest is running. There is nothing there to protect.

   AN AXIS THAT HAS LEFT THE VIEWPORT MUST BE AT THE WALL OR THE WHOLE PUSH IS REFUSED.
   Without that, a pointer resting at the bottom of the panel, nowhere near the right
   wall, would be clamped into the viewport's last column on its way to answering the
   bottom edge, and would scroll south EAST.

   vpX and vpY are the viewport's origin in WINDOW POINTS, the same integer the poll
   shifts events by, so this and the containment test cannot disagree about where the
   picture starts. */
bool playtest_edge_push(SDL_Window* win, int vpX, int vpY, int dw, int dh,
                               float mscaleX, float mscaleY, int* outC, int* outR)
{
    if (!win || dw <= 0 || dh <= 0) return false;
    int ww = 0, wh = 0;
    SDL_GetWindowSize(win, &ww, &wh);
    if (ww <= 0 || wh <= 0) return false;
    const float sx = mscaleX > 0.0f ? mscaleX : 1.0f;
    const float sy = mscaleY > 0.0f ? mscaleY : 1.0f;
    /* PAST THE WINDOW ALTOGETHER is a case the game's own rule already answers, with the
       two refusals that keep it from wandering: the pointer must be on the window's own
       display and level with it. Keyboard focus stays the caller's test, as it already
       is for the game. Only the ROW needs correcting, because that rule counts rows from
       the WINDOW's top and the game's screen now begins vpY points below it; its columns
       need nothing, since it answers 0 or dw-1 and dw is the viewport's width here. A
       pointer past the wall at title bar height therefore lands on the viewport's top
       corner and scrolls the diagonal, which is where it is actually pointing. */
    if (!(SDL_GetWindowFlags(win) & SDL_WINDOW_MOUSE_FOCUS)) {
        int c = 0, r = 0;
        if (!edge_push_from_outside(win, dw, dh, mscaleY, &c, &r)) return false;
        r -= (int)((float)vpY * sy);
        if (r < 0) r = 0;
        if (r >= dh) r = dh - 1;
        *outC = c;
        *outR = r;
        return true;
    }
    int px = 0, py = 0;
    SDL_GetMouseState(&px, &py);
    /* The viewport's extent in points, as a FLOAT and not a rounded count, because the
       poll's own containment test uses the float and a rounded one disagrees with it by
       a point at every size where the viewport's pixel width is odd. */
    const float vwP = (float)dw / sx, vhP = (float)dh / sy;
    int dirx = 0, diry = 0;
    if (px < vpX)                    { if (px >= EDGE_PT)     return false; dirx = -1; }
    else if ((float)px >= (float)vpX + vwP)
                                     { if (px < ww - EDGE_PT) return false; dirx =  1; }
    if (py < vpY)                    { if (py >= EDGE_PT)     return false; diry = -1; }
    else if ((float)py >= (float)vpY + vhP)
                                     { if (py < wh - EDGE_PT) return false; diry =  1; }
    if (dirx == 0 && diry == 0) return false;   /* inside: the strips have it */
    int c = dirx < 0 ? 0 : dirx > 0 ? dw - 1 : (int)((float)(px - vpX) * sx);
    int r = diry < 0 ? 0 : diry > 0 ? dh - 1 : (int)((float)(py - vpY) * sy);
    if (c < 0) c = 0;
    if (c >= dw) c = dw - 1;
    if (r < 0) r = 0;
    if (r >= dh) r = dh - 1;
    *outC = c;
    *outR = r;
    return true;
}

int unproject_test_mode(int fbw, int fbh, int mode)
{
    /* iso and the four after it are the Perspective row's dials; the rows without them
       leave them zero, which is "off". G1 runs without --gfx, so a dial case switches
       the chain on itself and the run restores what it found. */
    struct Case { float camX, camZ, zoom, dist; float yaw, pitch; const char* what;
                  int iso; float isoYaw, isoPitch, isoFov, isoDist; };
    const Case cases[] = {
        { (float)g_mapX + g_mapW * 0.5f, (float)g_mapY + g_mapH * 0.5f,
          g_zoom, N64_DIST_DEF, 0.0f, -1.0f, "centre, default zoom" },
        { (float)g_mapX + 1.5f, (float)g_mapY + 1.5f,
          ZOOM_MIN, DIST_MAX_OURS, 0.0f, -1.0f, "NW corner, our furthest" },
        { (float)(g_mapX + g_mapW) - 1.5f, (float)(g_mapY + g_mapH) - 1.5f,
          ZOOM_MAX, N64_DIST_MIN, 0.0f, -1.0f, "SE corner, closest" },
        { (float)g_mapX + g_mapW * 0.25f, (float)g_mapY + g_mapH * 0.75f,
          31.7f, 2733.0f, 0.0f, -1.0f, "off-grid cam, odd zoom" },
        { 37.125f, 21.875f, 23.333f, 3417.5f, 0.0f, -1.0f, "fractional cam and zoom" },
        /* THE EDITOR'S FREE CAMERA. Yaw and a pitch of its own are new inputs to the
           projection AND to its hand-written inverse, and nothing else in the tree
           exercises them. Four headings around the compass plus two odd ones, and
           pitches from nearly level to steeply overhead -- level itself is excluded
           because a ray that never descends has no ground intersection to round-trip. */
        { 49.0f, 50.5f, 0.0f, N64_DIST_DEF, -0.7854f, -1.0f, "yaw -45 (Isometric)" },
        { 49.0f, 50.5f, 0.0f, N64_DIST_DEF,  0.7854f, -1.0f, "yaw 45" },
        { 49.0f, 50.5f, 0.0f, N64_DIST_DEF,  1.5708f, -1.0f, "yaw 90" },
        { 49.0f, 50.5f, 0.0f, N64_DIST_DEF,  3.1416f, -1.0f, "yaw 180" },
        { 49.0f, 50.5f, 0.0f, N64_DIST_DEF, -2.3562f, -1.0f, "yaw -135" },
        { 42.5f, 33.25f, 0.0f, 2733.0f,      0.3491f, -1.0f, "yaw 20, odd dist" },
        { 49.0f, 50.5f, 0.0f, N64_DIST_DEF,  0.0f,     0.3491f, "pitch 20" },
        { 49.0f, 50.5f, 0.0f, N64_DIST_DEF,  0.0f,     1.4835f, "pitch 85" },
        { 49.0f, 50.5f, 0.0f, N64_DIST_DEF,  0.9163f,  0.5236f, "yaw 52 pitch 30" },
        { 37.125f, 21.875f, 0.0f, 3417.5f,  -1.2217f,  1.1345f, "yaw -70 pitch 65" },
        /* THE PERSPECTIVE ROW'S DIALS. The field of view and the distance scale are
           new inputs to the projection AND to the inverse; the tilt goes through
           n64_pitch like the editor's. The defaults row is the shipped look. */
        { 49.0f, 50.5f, 0.0f, N64_DIST_DEF,  0.0f, -1.0f, "iso defaults",          1,  16.0f, 53.0f, 48.0f, 1.10f },
        { 49.0f, 50.5f, 0.0f, N64_DIST_DEF,  0.0f, -1.0f, "iso fov 35",            1, -45.0f,  0.0f, 35.0f, 1.00f },
        { 49.0f, 50.5f, 0.0f, N64_DIST_DEF,  0.0f, -1.0f, "iso fov 70",            1, -45.0f,  0.0f, 70.0f, 1.00f },
        { 49.0f, 50.5f, 0.0f, N64_DIST_DEF,  0.0f, -1.0f, "iso pitch 30, yaw 0",   1,   0.0f, 30.0f, 50.0f, 1.00f },
        { 49.0f, 50.5f, 0.0f, N64_DIST_DEF,  0.0f, -1.0f, "iso pitch 75",          1, -45.0f, 75.0f, 50.0f, 1.00f },
        { 49.0f, 50.5f, 0.0f, N64_DIST_DEF,  0.0f, -1.0f, "iso dist 0.6",          1, -45.0f,  0.0f, 50.0f, 0.60f },
        { 49.0f, 50.5f, 0.0f, DIST_MAX_OURS, 0.0f, -1.0f, "iso dist 1.8 furthest", 1, -45.0f,  0.0f, 50.0f, 1.80f },
        { 42.5f, 33.25f, 0.0f, 2733.0f,      0.0f, -1.0f, "iso combined odd",      1, -30.0f, 55.0f, 62.5f, 1.35f },
        /* iso 2: Enhanced on with the cartridge's own perspective, at the closer near
           limit only Enhanced allows (DIST_MIN_ENH). */
        { (float)(g_mapX + g_mapW) - 1.5f, (float)(g_mapY + g_mapH) - 1.5f,
          0.0f, DIST_MIN_ENH, 0.0f, -1.0f, "Enhanced closest",       2,   0.0f,  0.0f, 50.0f, 1.00f },
    };
    const int   saveMode = g_camMode;
    const float saveX = g_camX, saveZ = g_camZ, saveZoom = g_zoom, saveDist = g_dist;
    const float saveYaw = g_camYaw, savePitch = g_camPitchFree;
    const FxState saveFx = g_fx;
    double worstPos = 0.0, worstPix = 0.0;
    long badCells = 0, nCells = 0, nPix = 0, behind = 0, sky = 0;
    int failed = 0;

    set_cam_mode(mode);
    printf("UNPROJ| ==== camera %s: framebuffer %dx%d, %d cases ====\n",
           cam_mode_name(), fbw, fbh, (int)(sizeof(cases)/sizeof(cases[0])));
    for (size_t ci = 0; ci < sizeof(cases) / sizeof(cases[0]); ci++) {
        g_camX = cases[ci].camX; g_camZ = cases[ci].camZ;
        g_zoom = cases[ci].zoom; set_dist(cases[ci].dist);
        /* The free camera is an N64-camera feature; under CAM_ORTHO these cases would
           just repeat the first five, so they are skipped rather than double-counted. */
        if (mode != CAM_N64 && (cases[ci].yaw != 0.0f || cases[ci].pitch >= 0.0f || cases[ci].iso))
            continue;
        g_fx = saveFx;
        if (cases[ci].iso == 2) {
            g_fx.enabled = 1; g_fx.perspective = (float)FX_PERSP_CLASSIC;
            g_camYaw = 0.0f; g_camPitchFree = -1.0f;
            set_dist(cases[ci].dist);        /* again, now that Enhanced allows it */
        } else if (cases[ci].iso) {
            g_fx.enabled = 1; g_fx.perspective = (float)FX_PERSP_ISO;
            g_fx.iso_yaw = cases[ci].isoYaw; g_fx.iso_pitch = cases[ci].isoPitch;
            g_fx.iso_fov = cases[ci].isoFov; g_fx.iso_dist = cases[ci].isoDist;
            g_camPitchFree = -1.0f;
            cam_apply_option();              /* the dials own the yaw and the basis */
        } else {
            g_camYaw = cases[ci].yaw; g_camPitchFree = cases[ci].pitch;
        }
        double cworstPos = 0.0, cworstPix = 0.0;
        long cbad = 0, cbehind = 0, csky = 0;

        /* (a) every cell of the world grid, at its centre and at three interior points */
        const float off[4][2] = { {0.5f,0.5f}, {0.02f,0.02f}, {0.98f,0.02f}, {0.37f,0.81f} };
        for (int cy = 0; cy < g_gridH; cy++) {
            for (int cx = 0; cx < g_gridW; cx++) {
                for (int k = 0; k < 4; k++) {
                    const float wx = (float)cx + off[k][0], wz = (float)cy + off[k][1];
                    const float wy = terrain_y(wx, wz);   /* the ground IS the field */
                    float col, row, bx, bz;
                    if (!project_point(wx, wy, wz, fbw, fbh, &col, &row)) {
                        cbehind++; behind++;
                        continue;                    /* not on screen at all: no answer */
                    }
                    screen_to_world(col, row, fbw, fbh, &bx, &bz);
                    /* With real heights a sample can be HIDDEN behind a nearer
                       plateau (the unproject answers the visible surface -- the
                       correct pick), or sit exactly on a silhouette edge whose
                       pixel legitimately belongs to the other surface of the
                       cliff. Both cases answer from a DIFFERENT height level;
                       a genuinely wrong inverse answers from the SAME level at
                       the wrong spot and is still counted. The pixel half below
                       proves the inverse itself to 1e-2 px with no skips. */
                    if (fabsf(terrain_y(bx, bz) - wy) > 1.0e-3f &&
                        (fabsf(bx - wx) > 1.0e-3f || fabsf(bz - wz) > 1.0e-3f)) {
                        cbehind++; behind++;
                        continue;
                    }
                    const double e = fabs(bx - wx) > fabs(bz - wz) ? fabs(bx - wx) : fabs(bz - wz);
                    if (e > cworstPos) cworstPos = e;
                    if ((int)floorf(bx) != cx || (int)floorf(bz) != cy) { cbad++; badCells++; }
                    nCells++;
                }
            }
        }
        /* (b) a pixel grid over the window, out through world and back */
        for (int row = 0; row <= fbh; row += 7) {
            for (int col = 0; col <= fbw; col += 7) {
                float wx, wz, bc, br;
                /* A pixel ABOVE THE HORIZON has no ground behind it, so there is
                   nothing to round-trip. Counted and skipped, exactly as cells behind
                   the camera already are -- the console's pitches never produced one,
                   the editor's free camera does. */
                if (!screen_to_world((float)col, (float)row, fbw, fbh, &wx, &wz)) {
                    csky++;
                    continue;
                }
                world_to_screen(wx, terrain_y(wx, wz), wz, fbw, fbh, &bc, &br);
                const double e = fabs(bc - col) > fabs(br - row) ? fabs(bc - col) : fabs(br - row);
                if (e > cworstPix) cworstPix = e;
                nPix++;
            }
        }
        if (mode == CAM_N64)
            printf("UNPROJ| %-24s cam=%.3f,%.3f dist=%.0f yaw=%.1f pitch=%.1fdeg fov=%.1f cells=%.2f : worst pos %.3e "
                   "cells, worst pixel %.3e px, mismatches %ld, behind %ld, sky %ld\n",
                   cases[ci].what, cases[ci].camX, cases[ci].camZ, g_dist,
                   g_camYaw * 180.0 / M_PI, n64_pitch() * 180.0 / M_PI,
                   cam_fovy_deg(), n64_dist_cells(),
                   cworstPos, cworstPix, cbad, cbehind, csky);
        else
            printf("UNPROJ| %-24s cam=%.3f,%.3f zoom=%.3f : worst pos %.3e cells, "
                   "worst pixel %.3e px, cell mismatches %ld/16384\n",
                   cases[ci].what, cases[ci].camX, cases[ci].camZ, cases[ci].zoom,
                   cworstPos, cworstPix, cbad);
        sky += csky;
        if (cworstPos > worstPos) worstPos = cworstPos;
        if (cworstPix > worstPix) worstPix = cworstPix;
    }
    /* A cell mismatch is only tolerable if the point was on a cell boundary to begin
       with; our sample points are all strictly interior, so any mismatch is a failure. */
    if (badCells != 0) failed = 1;
    if (worstPos > 1.0e-3) failed = 1;
    if (worstPix > 1.0e-2) failed = 1;
    if (nCells == 0) failed = 1;                 /* a mode that projects nothing is broken */
    printf("UNPROJ| %s: %ld cell samples (%ld behind the camera, skipped), %ld pixel "
           "samples (%ld above the horizon, skipped): worst position error %.3e cells, "
           "worst pixel error %.3e px, "
           "%ld cell mismatches -> %s\n",
           cam_mode_name(), nCells, behind, nPix, sky, worstPos, worstPix, badCells,
           failed ? "FAIL" : "PASS");

    /* Mode first, position second: set_cam_mode restores that mode's remembered target,
       and the caller's position has to win over it. */
    set_cam_mode(saveMode);
    g_camX = saveX; g_camZ = saveZ; g_zoom = saveZoom;
    g_fx = saveFx;
    g_camYaw = saveYaw; g_camPitchFree = savePitch;
    set_dist(saveDist);
    return failed;
}

const char* kind_name(ObjKind k)
{
    switch (k) {
    case K_INFANTRY: return "INFANTRY";
    case K_UNIT:     return "UNIT";
    case K_BUILDING: return "BUILDING";
    case K_TERRAIN:  return "TERRAIN";
    case K_AIRCRAFT: return "AIRCRAFT";
    default:         return "OTHER";
    }
}

void print_pick(float col, float row, const PickInfo& p)
{
    if (p.index < 0) {
        printf("PICK|at=%.1f,%.1f|cell=%d,%d|world=%.3f,%.3f|hit=none%s\n",
               col, row, p.cellX, p.cellY, p.wx, p.wz, p.onMap ? "" : "|OFFMAP");
        return;
    }
    const SimObject& o = g_objects[p.index];
    /* OFFMAP is reported on this branch too. The ground ray and the silhouette pick
       disagree exactly when something tall is picked near an edge of the cell grid, and
       that disagreement used to be invisible here because only the "nothing picked"
       branch above printed the marker -- so the one state worth seeing was the one state
       this line hid. Appended last so nothing already reading the fixed fields moves. */
    printf("PICK|at=%.1f,%.1f|cell=%d,%d|world=%.3f,%.3f|hit=%s|type=%s|house=%s|id=%d|"
           "objcell=%d,%d|fp=%dx%d%s\n",
           col, row, p.cellX, p.cellY, p.wx, p.wz, kind_name(o.kind), o.type, o.house,
           o.id, o.cx, o.cy, o.fw, o.fh, p.onMap ? "" : "|OFFMAP");
}

/* A KEY THE GAME KEEPS FOR ITSELF, and why, or NULL when it is free to bind. These are
   every key the handler answers outside the command table (and the arrow keys, which the
   camera reads held), so a binding can never shadow a fixed key or be shadowed by one. */
const char* kb_reserved(int code, int scancode)
{
    if (scancode >= SDL_SCANCODE_1 && scancode <= SDL_SCANCODE_0)
        return "the number keys are the control groups";
    switch (code) {
    case SDLK_UNKNOWN: return "that key has no name";
    case SDLK_LCTRL: case SDLK_RCTRL: case SDLK_LSHIFT: case SDLK_RSHIFT:
    case SDLK_LALT: case SDLK_RALT: case SDLK_LGUI: case SDLK_RGUI: case SDLK_CAPSLOCK:
        return "a modifier is not a key of its own";
    case SDLK_ESCAPE: return "Escape opens the menu";
    case SDLK_RETURN: case SDLK_KP_ENTER: return "Enter opens the chat line";
    case SDLK_TAB: case SDLK_BACKQUOTE: case SDLK_LEFTBRACKET: case SDLK_RIGHTBRACKET:
    case SDLK_SEMICOLON: case SDLK_QUOTE: case SDLK_BACKSLASH:
    case SDLK_ASTERISK: case SDLK_KP_MULTIPLY:
        return "that key is a fixed tool key";
    case SDLK_EQUALS: case SDLK_PLUS: case SDLK_KP_PLUS: case SDLK_MINUS: case SDLK_KP_MINUS:
        return "plus and minus zoom the camera";
    case SDLK_UP: case SDLK_DOWN: case SDLK_LEFT: case SDLK_RIGHT:
        return "the arrow keys scroll the map";
    case SDLK_F1: case SDLK_F2: case SDLK_F3: case SDLK_F4: case SDLK_F5:
    case SDLK_F6: case SDLK_F7: case SDLK_F8:
        return "F1 to F8 are fixed tool keys";
    default: return NULL;
    }
}

static bool kb_is_wasd(int scancode)
{
    return scancode == SDL_SCANCODE_W || scancode == SDL_SCANCODE_A
        || scancode == SDL_SCANCODE_S || scancode == SDL_SCANCODE_D;
}

int kb_effective(int cmd)
{
    const int own = g_fx.keybind[cmd];
    if (!g_fx.wasd_scroll || !kb_is_wasd((int)SDL_GetScancodeFromKey((SDL_Keycode)own))) return own;
    /* Handed out in a fixed order, each to the first key here that no command holds. */
    static const SDL_Scancode from[4] = { SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_W };
    static const SDL_Scancode spare[] = { SDL_SCANCODE_Q, SDL_SCANCODE_F, SDL_SCANCODE_R, SDL_SCANCODE_V,
        SDL_SCANCODE_E, SDL_SCANCODE_U, SDL_SCANCODE_I, SDL_SCANCODE_O, SDL_SCANCODE_J, SDL_SCANCODE_K,
        SDL_SCANCODE_L };
    size_t next = 0;
    for (int i = 0; i < 4; i++) {
        const int held = (int)SDL_GetKeyFromScancode(from[i]);
        bool used = false;
        for (int k = 0; k < FXK_COUNT; k++) used = used || g_fx.keybind[k] == held;
        if (!used) continue;
        for (; next < sizeof spare / sizeof spare[0]; next++) {
            const int code = (int)SDL_GetKeyFromScancode(spare[next]);
            bool taken = code == SDLK_UNKNOWN || kb_reserved(code, (int)spare[next]) != NULL;
            for (int k = 0; k < FXK_COUNT; k++) taken = taken || g_fx.keybind[k] == code;
            if (!taken) break;
        }
        if (next == sizeof spare / sizeof spare[0]) return own;
        if (held == own) return (int)SDL_GetKeyFromScancode(spare[next]);
        next++;
    }
    return own;
}

/* Bind a command to a key: refused for a reserved key, and a key another command already
   holds SWAPS with it, so no command is ever left without a key by surprise and no key
   ever answers two. Writes g_fx, which the settings sync then saves on the way out of the
   menu. The Key Bindings page and the `keybind` script verb both come here. */
int kb_assign(int cmd, int code, int scancode, char* msg, int msglen)
{
    char name[64];
    if (cmd < 0 || cmd >= FXK_COUNT) { if (msg) snprintf(msg, msglen, "no such command"); return 0; }
    snprintf(name, sizeof name, "%s", SDL_GetKeyName((SDL_Keycode)code));
    const char* why = kb_reserved(code, scancode);
    if (!why && g_fx.wasd_scroll && kb_is_wasd(scancode)) why = "W, A, S and D scroll the map";
    if (why) {
        if (msg) snprintf(msg, msglen, "%s not changed: %s", FX_KEYS[cmd].label, why);
        printf("KEYS|refused|cmd=%s|key=%s|%s\n", FX_KEYS[cmd].key, name, why);
        fflush(stdout);
        return 0;
    }
    const int old = kb_effective(cmd), other = kb_command_for(code);
    if (other == cmd) {
        if (msg) snprintf(msg, msglen, "%s is already %s", FX_KEYS[cmd].label, name);
        return 1;
    }
    if (other >= 0) g_fx.keybind[other] = old;
    g_fx.keybind[cmd] = code;
    if (other >= 0) {
        char was[64];
        snprintf(was, sizeof was, "%s", SDL_GetKeyName((SDL_Keycode)old));
        if (msg) snprintf(msg, msglen, "%s is now %s; %s takes %s", FX_KEYS[cmd].label, name,
                          FX_KEYS[other].label, was);
        printf("KEYS|assign|cmd=%s|key=%s|swapped=%s|now=%s\n", FX_KEYS[cmd].key, name,
               FX_KEYS[other].key, was);
    } else {
        if (msg) snprintf(msg, msglen, "%s is now %s", FX_KEYS[cmd].label, name);
        printf("KEYS|assign|cmd=%s|key=%s\n", FX_KEYS[cmd].key, name);
    }
    fflush(stdout);
    return 1;
}

/* THE KEY BINDINGS PAGE'S ANSWERS (EM_KeyHooks). */
const char* kb_hook_key(int cmd)
{
    static char name[64];
    if (cmd < 0 || cmd >= FXK_COUNT) return "";
    snprintf(name, sizeof name, "%s", SDL_GetKeyName((SDL_Keycode)kb_effective(cmd)));
    return name;
}

const EM_KeyHooks g_kbHooks = { kb_hook_key, kb_assign, kb_reset, kb_hook_grab,
                                       kb_hook_set_grab };

/* NEXT AND PREVIOUS UNIT, the engine's KeyNext and KeyPrevious (conquer.cpp:494-519 over
   DisplayClass::Next_Object / Prev_Object): the player's own selectable objects in the
   order the world lists them, the one after (or before) the first one selected, wrapping,
   selected alone and centred. Any modifier runs the other way, as the engine's does.
   The world's list is the renderer's mirror of the engine's objects in a stable order,
   which is not the engine's ground layer order: the cycle visits the same objects, but
   may visit them in a different order. */
void ui_next_object(int dir, int fbw, int fbh)
{
    if (!BrainSelect || !BrainClearSel) { printf("KEYS|next|NO INPUT EXPORTS\n"); return; }
    std::vector<size_t> own;
    int cur = -1;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.id < 0 || o.limbo || !is_players(o)) continue;
        if (o.kind != K_UNIT && o.kind != K_INFANTRY && o.kind != K_BUILDING
            && o.kind != K_AIRCRAFT && o.kind != K_VESSEL) continue;
        if (dll_type_of(o.kind) == UNKNOWN) continue;
        if (cur < 0 && is_selected(o)) cur = (int)own.size();
        own.push_back(i);
    }
    if (own.empty()) { printf("KEYS|%s|none|nothing of the player's own\n", dir > 0 ? "next" : "prev"); fflush(stdout); return; }
    const int n = (int)own.size();
    const int pick = cur < 0 ? (dir > 0 ? 0 : n - 1) : ((cur + dir) % n + n) % n;
    const SimObject& o = g_objects[own[pick]];
    BrainClearSel(0);
    BrainSelect(0, dll_type_of(o.kind), o.id);
    sync_selection_from_brain();
    g_camX = o.ex;
    g_camZ = o.ez;
    camera_centre_on_map(fbw, fbh);
    clamp_camera(fbw, fbh);
    printf("KEYS|%s|%s|id=%d|cell=%d,%d|of=%d|selection=%d|cam=%.2f,%.2f\n",
           dir > 0 ? "next" : "prev", o.type, o.id, o.cx, o.cy, n, g_selCount, g_camX, g_camZ);
    fflush(stdout);
}

/* CENTRE ON THE SELECTION, the engine's KeyHome (conquer.cpp:576-586): the middle of
   what is selected, and with nothing selected the go-to-base key's answer instead. */
void ui_centre_selection(int fbw, int fbh)
{
    double sx = 0.0, sz = 0.0; int n = 0;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.id < 0 || !is_selected(o)) continue;
        sx += o.ex; sz += o.ez; n++;
    }
    if (n == 0) { printf("KEYS|centre|nothing selected: the base\n"); ui_base_jump(fbw, fbh); return; }
    g_camX = (float)(sx / n);
    g_camZ = (float)(sz / n);
    camera_centre_on_map(fbw, fbh);
    clamp_camera(fbw, fbh);
    printf("KEYS|centre|n=%d|cam=%.2f,%.2f\n", n, g_camX, g_camZ);
    fflush(stdout);
}

bool  g_kbViewSet[4] = { false, false, false, false };
float g_kbViewX[4], g_kbViewZ[4];

void ui_bookmark(int view, bool store, int fbw, int fbh)
{
    if (view < 0 || view > 3) return;
    if (store) {
        g_kbViewSet[view] = true; g_kbViewX[view] = g_camX; g_kbViewZ[view] = g_camZ;
        printf("KEYS|bookmark|store|%d|cam=%.2f,%.2f\n", view + 1, g_camX, g_camZ);
    } else if (g_kbViewSet[view]) {
        g_camX = g_kbViewX[view]; g_camZ = g_kbViewZ[view];
        clamp_camera(fbw, fbh);
        printf("KEYS|bookmark|recall|%d|cam=%.2f,%.2f\n", view + 1, g_camX, g_camZ);
    } else {
        printf("KEYS|bookmark|empty|%d\n", view + 1);
    }
    fflush(stdout);
}

void kb_run(int cmd, Uint16 mod, int fbw, int fbh, bool sim_over)
{
    switch (cmd) {
    case FXK_STOP:       ui_stop(); break;
    case FXK_SCATTER:    ui_scatter(); break;
    case FXK_GUARD:
    case FXK_GUARD2:     ui_guard(); break;
    case FXK_ATTACKMOVE: am_toggle(); break;
    case FXK_BASE:       ui_base_jump(fbw, fbh); break;
    case FXK_REBUILD:    ui_rebuild_last(); break;
    case FXK_RADAR:      sb_toggle_radar(); break;
    case FXK_CAMERA:
        set_cam_mode(g_camMode == CAM_N64 ? CAM_ORTHO : CAM_N64);
        clamp_camera(fbw, fbh);
        fprintf(stderr, "camera: %s\n", cam_mode_name());
        print_cam("key");
        break;
    case FXK_NEXTMODE:   if (g_gunGraphicsBeforeMatch < 0) gmw_request(); break;
    case FXK_NEXT:
    case FXK_PREV:
        if (!sim_over) {
            const bool flip = (mod & (KMOD_SHIFT | KMOD_CTRL | KMOD_ALT)) != 0;
            ui_next_object(((cmd == FXK_NEXT) != flip) ? 1 : -1, fbw, fbh);
        }
        break;
    case FXK_SELECTVIEW: if (!sim_over) ui_select_view(fbw, fbh); break;
    case FXK_REPAIR:     if (!sim_over) sb_toggle_repair(); break;
    case FXK_SELL:       if (!sim_over) sb_toggle_sell(); break;
    case FXK_CENTRE:     ui_centre_selection(fbw, fbh); break;
    case FXK_VIEW1: case FXK_VIEW2: case FXK_VIEW3: case FXK_VIEW4:
        ui_bookmark(cmd - FXK_VIEW1, (mod & (KMOD_SHIFT | KMOD_CTRL | KMOD_ALT)) != 0, fbw, fbh);
        break;
    default: break;
    }
}

bool kb_key(SDL_Keycode sym, Uint16 mod, bool repeat, int fbw, int fbh, bool sim_over)
{
    /* 2 first for the editor: its chords were always answered before a Gun Game's keys */
    if ((mod & (KMOD_CTRL | KMOD_GUI)) && (g_editOn || sym == SDLK_p)) return false;
    if (g_sb.GunPlayers) {
        switch (sym) {
        case SDLK_x:
            /* the Chrono Tank shifts to the cell under the pointer; a shift the engine
               refuses falls through to whatever X is bound to, scatter by default */
            if (!sim_over && !repeat && BrainGunChrono) {
                const PickInfo target = pick_at(g_mouseScrC, g_mouseScrR, fbw, fbh);
                if (target.onMap && BrainGunChrono(0, target.cellX, target.cellY)) return true;
            }
            break;
        case SDLK_c:
            if (mod & KMOD_SHIFT) break;   /* Shift+C is still the camera */
            if (!sim_over && !repeat) BrainGunDodge(0);
            return true;
        case SDLK_z:
            if (!sim_over && !repeat) BrainGunDodge(0);
            return true;
        case SDLK_e:
            if (g_editOn) break;
            if (!sim_over && !repeat) ga_try_open(fbw, fbh, SDL_GetTicks());
            return true;
        case SDLK_q:
            if (!sim_over && !repeat) gun_game_arm_crate();
            return true;
        default: break;
        }
    }
    const int cmd = kb_command_for((int)sym);
    if (cmd < 0) return false;
    if (g_editOn && !FX_KEYS[cmd].editor) return false;
    /* A HELD KEY toggles a mode once. The keyboard's own repeat would otherwise flicker
       repair and sell on and off for as long as the key is down. */
    if (repeat && (cmd == FXK_REPAIR || cmd == FXK_SELL)) return true;
    printf("KEYS|press|%s|cmd=%s\n", SDL_GetKeyName(sym), FX_KEYS[cmd].key);
    kb_run(cmd, mod, fbw, fbh, sim_over);
    fflush(stdout);
    return true;
}

int    g_grpLastSlot = -1;
Uint32 g_grpLastMs = 0;

void ui_group_key(int slot, int act, bool doubletap, Uint32 now, int fbw, int fbh,
                         bool repeat)
{
    if (repeat) {
        printf("GROUP|repeat|key=%d|not a tap\n", slot == 9 ? 0 : slot + 1);
        ui_group(slot, act, fbw, fbh);
        return;
    }
    if (act == 0 && doubletap && slot == g_grpLastSlot && now - g_grpLastMs <= GROUP_DOUBLE_MS) {
        printf("GROUP|doubletap|key=%d|gap=%u\n", slot == 9 ? 0 : slot + 1, (unsigned)(now - g_grpLastMs));
        g_grpLastSlot = -1;
        ui_group(slot, 3, fbw, fbh);
        return;
    }
    g_grpLastSlot = act == 0 ? slot : -1;
    g_grpLastMs = now;
    ui_group(slot, act, fbw, fbh);
}

int g_scriptFails = 0;
const GameOpts* g_scriptOpts = NULL;
bool g_markClicks = false;

/* Is an aim point actually ON the glass?

   visible() answers a different question -- limbo, shroud and the map rectangle -- and
   deliberately says nothing about the frustum. So the click verbs used to aim at whatever
   pixel object_screen_poly returned, including rows far above the top of the window and
   past its bottom, and pick_at answered there quite happily: measured on SCG01EB,
   `lclickobj NUKE 0` aimed at row -43.7 and still selected, and on SCG90EA a BOAT was
   "clicked" at row 1155.4 of a 720-tall window. The engine accepted the id, the selection
   assertion passed, and nothing on screen had been touched.

   That is the project's own trap -- an assertion that proves the ENGINE agreed rather
   than that a player could have done it -- so an off-screen aim is now a script failure.
   The test lives here rather than in visible() because visible() is the DRAW and SHROUD
   test and the two must not be conflated. */
bool aim_on_screen(const char* verb, const char* label, float c, float r,
                          int fbw, int fbh)
{
    if (c >= 0.0f && r >= 0.0f && c < (float)fbw && r < (float)fbh)
        return true;
    printf("%s|%s|OFFSCREEN aim=%.1f,%.1f (frame %dx%d)\n", verb, label, c, r, fbw, fbh);
    g_scriptFails++;
    return false;
}

void do_click(float col, float row, int fbw, int fbh, bool add)
{
    PickInfo p = pick_at(col, row, fbw, fbh);
    print_pick(col, row, p);
    if (g_markClicks) { g_marks.push_back(col); g_marks.push_back(row); }
    if (!add) g_selected.clear();
    if (p.index >= 0)
        select_add(g_objects[p.index]);
}

/* Find the n-th object of a type, in the order the brain dumped them. The spec may be
   "TYPE" or "TYPE:HOUSE": both sides own E1 riflemen, so a script that wants the enemy's
   has to be able to say so. */
/* Object spec: TYPE, TYPE:HOUSE, or either of those with a #ID suffix.
 *
 *   BGGY            the nth BGGY in dump order
 *   E1:GoodGuy      the nth GDI rifleman in dump order
 *   E1:GoodGuy#4    the GDI rifleman whose HEAP SLOT is 4, whatever order he is in
 *
 * The #ID form matters for anything that follows one object over time. Dump order is
 * not stable: when a unit dies every later index shifts, so "the 5th rifleman" silently
 * becomes a different man and a script can appear to prove that a corpse healed itself.
 * The heap id is the engine's own identity and only ever refers to one object.
 */
int find_object(const char* spec, int nth)
{
    char type[16] = {0}, house[16] = {0};
    char work[64];
    snprintf(work, sizeof(work), "%s", spec);
    int wantid = -1;
    char* hash = strchr(work, '#');
    if (hash) { *hash = 0; wantid = atoi(hash + 1); }
    const char* colon = strchr(work, ':');
    if (colon) {
        const size_t n = (size_t)(colon - work);
        snprintf(type, sizeof(type), "%.*s", (int)(n < 15 ? n : 15), work);
        snprintf(house, sizeof(house), "%s", colon + 1);
    } else {
        snprintf(type, sizeof(type), "%s", work);
    }
    /* "@me" is whichever house the LOCAL PLAYER owns, which a script cannot name any
       other way in a skirmish: the engine hands the player one of Multi1..Multi6 and
       which one is not the script's business. The brain marks it on the HOUSE line. */
    if (!strcmp(house, "@me"))
        snprintf(house, sizeof(house), "%s", g_playerHouse);

    int seen = 0;
    for (size_t i = 0; i < g_objects.size(); i++) {
        if (strcmp(g_objects[i].type, type) != 0) continue;
        if (house[0] && strcmp(g_objects[i].house, house) != 0) continue;
        if (wantid >= 0) { if (g_objects[i].id == wantid) return (int)i; continue; }
        if (seen++ == nth) return (int)i;
    }
    return -1;
}

/* How a spec is named in the log. "BGGY" plus nth 1 reads as BGGY#1; a spec that
   already carries its own #ID is printed as written, so nothing prints "E1#15#0". */
const char* objlab(const char* spec, int nth)
{
    static char buf[80];
    if (strchr(spec, '#')) snprintf(buf, sizeof(buf), "%s", spec);
    else                   snprintf(buf, sizeof(buf), "%s#%d", spec, nth);
    return buf;
}

int count_objects(const char* spec)
{
    /* A #ID spec names exactly one object and ignores nth, so counting it by walking nth
       would never terminate. It counts 0 or 1. */
    if (strchr(spec, '#')) return find_object(spec, 0) >= 0 ? 1 : 0;
    int n = 0;
    while (find_object(spec, n) >= 0) n++;
    return n;
}

/* What the sidebar's blocking verbs (ready, build, place) use to let time pass. Same
   two calls the "tick" verb makes, so scripted building and scripted camera work share
   one clock. */
void script_tick(int nticks)
{
    for (int i = 0; i < nticks; i++) {
        cheat_tick();   /* the switches act on every tick, on every path */
        if (edit_sim_frozen()) { /* the editor's world does not move */ } else
        if (!brain_advance(0)) {
            /* The DLL also returns false the instant a scenario is decided
               (dllinterface.cpp:1668 win, :1688 loss), immediately after firing
               the game-over event. That is a verdict, not a refusal, and a
               scripted gate that reaches it must be able to SEE it. */
            if (g_gameOver.valid)
                printf("TICK|gameover|%s|movie=%s|score=%d|minutes=%d\n",
                       g_gameOver.win ? "WIN" : "LOSE", g_gameOver.movie,
                       g_gameOver.score, g_gameOver.minutes);
            else if (nm_active() && nm_peer_left()) {
                /* The other side quit first, which a scripted joiner expects: its tick
                   count only has to outlast the host's. Not a failure, and said so. */
                printf("TICK|net peer left after %u turns\n", nm_turns_run());
            }
            else { printf("TICK|brain refused\n"); g_scriptFails++; }
            fflush(stdout);
            return;
        }
        g_simTicks++;
        refresh_objects();
        /* The sound clock is the SIM clock in a scripted run, not the wall clock:
           one engine tick is 1/15 s, so N ticks always render exactly the same
           number of samples and a recorded WAV is reproducible. */
        audio_apply_switches();
        ambience_update(g_fbW, g_fbH);
        vehicle_audio_update(g_fbW, g_fbH, true);
        infantry_audio_update(g_fbW, g_fbH, true);
        cinematic_audio_update(g_fbW, g_fbH, true);
        audio_frame(g_au, 1000 / 15);
    }
    /* Same heartbeat as the interactive loop: the engine owns the selection, so re-read
       it once time has passed or a dead unit keeps its bracket. */
    if (nticks > 0) sync_selection_from_brain();
    /* The ticks go in the frame profiler's row for them, the one the live loop closes
       before it draws, instead of in the first row of the next scripted frame. */
    if (g_fpOn > 0) fprof_mark("events + tick + refresh");
}
