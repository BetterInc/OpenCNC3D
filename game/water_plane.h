/* Enhanced water meets the native shoreline at the native shared corner heights.
   Submerged terrain is simulated by the surface shader.  This helper is included
   by water_mod.h after its source declarations; it does not own a draw pass. */
#ifndef OPENCNC3D_WATER_PLANE_H
#define OPENCNC3D_WATER_PLANE_H

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <queue>
#include <string>
#include <unordered_map>
#include <vector>

struct WaterPlaneState {
    bool ready = false, ra = false;
    unsigned groundGen = 0, holesGen = 0, epoch = 1;
    int gridW = 0, gridH = 0;
    int rect[4] = {0,0,0,0};
    float base = 0.0f, emittedNativeError = 0.0f;
    std::string scene;
    std::vector<int> body;             // world cell -> connected body, -1: native
    std::vector<int> shoreBody;        // nearest body for dry swash-band cells
    std::vector<float> shoreDistance;
    std::vector<float> level;          // source body mode (connectivity diagnostics only)
    std::vector<unsigned char> wet;    // exact wet texels; support never floods dry shore
    std::vector<unsigned char> open;   // world cell -> 1 when every texel of it is wet
    std::vector<float> surf;           // covered cell x 4 corners (NW NE SW SE): surface Y
    std::vector<float> floor;          // map corner -> the floor's Y, shared by its cells
    int wetW = 0, wetH = 0, wetRes = 0;
    bool audit = false, auditReported = false, flatBed = true;
    std::vector<float> emittedMin, emittedMax;
    std::vector<size_t> emittedCount;
    size_t emittedLowered = 0;
};
extern WaterPlaneState g_waterPlane;

/* Only the native fallback floor uses this gap. Enhanced water has no rendered
   seabed; the surface shader supplies its virtual submerged bank. */
static const float WATER_PLANE_BED_GAP = 0.04f;

void water_plane_forget(void);

static bool water_plane_valid(void)
{
    const WaterPlaneState& P = g_waterPlane;
    return P.ready && P.groundGen == g_groundGen && P.holesGen == g_cellHolesGen && P.ra == water_src_ra()
        && P.gridW == g_gridW && P.gridH == g_gridH && P.base == g_terrainBase
        && P.rect[0] == g_mapX && P.rect[1] == g_mapY && P.rect[2] == g_mapW && P.rect[3] == g_mapH
        && P.scene == g_pack.scen;
}

static bool water_plane_on(void)
{
    return g_fxActive && g_fx.water_fx && water_plane_valid();
}

/* Cache keys must include this value: changing water_fx must not leave a lowered
   floor cached when the native water pass is selected, or vice versa. */
static unsigned water_plane_epoch(void)
{
    return water_plane_on() ? g_waterPlane.epoch : 0;
}

static int water_plane_root(std::vector<int>& parent, int i)
{
    int root = i;
    while (parent[root] != root) root = parent[root];
    while (parent[i] != i) { const int next = parent[i]; parent[i] = root; i = next; }
    return root;
}

static void water_plane_join(std::vector<int>& parent, int a, int b)
{
    a = water_plane_root(parent, a); b = water_plane_root(parent, b);
    if (a != b) parent[std::max(a, b)] = std::min(a, b);
}

void water_plane_falls(std::vector<unsigned char>& falls);

static int water_plane_raw_corner(int x, int z)
{
    const size_t i = (size_t)z * (g_gridW + 1) + x;
    return i < g_pack.corner.size() ? g_pack.corner[i] : 0;
}

int water_plane_bridge_hydrology(std::vector<int>& parent,
                                       const std::vector<unsigned char>& falls,
                                       std::vector<int>& bridge);

int water_plane_lay_heights(void);

void water_plane_build(const std::vector<unsigned char>& wet, int w, int h, int res);

static int water_plane_body(int cx, int cz)
{
    if (!water_plane_on() || cx < 0 || cz < 0 || cx >= g_gridW || cz >= g_gridH) return -1;
    return g_waterPlane.body[(size_t)cz * g_gridW + cx];
}

/* The flat sheet must continue underneath the raised bank, otherwise the alpha
   cut's projected lip can expose clear colour behind a finite wet-cell quad.
   Ground still draws last and supplies coverage; this extension changes no wet
   mask, swash classification or visible support on dry land. */
static int water_plane_render_body(int cx, int cz)
{
    if (!water_plane_on() || cx < 0 || cz < 0 || cx >= g_gridW || cz >= g_gridH) return -1;
    return g_waterPlane.shoreBody[(size_t)cz * g_gridW + cx];
}

static bool water_plane_covers(const PackCell& c)
{
    return water_plane_render_body(c.x, c.y) >= 0;
}

float water_plane_cell_y(const PackCell& c, int cx, int cz);

void water_plane_audit_report(void);

static float water_plane_floor_y(const PackCell& c, int cx, int cz)
{
    if (water_plane_render_body(c.x, c.y) < 0 || cx < 0 || cz < 0 || cx > g_gridW || cz > g_gridH)
        return terrain_corner_y(cx, cz);
    return g_waterPlane.floor[(size_t)cz * (g_gridW + 1) + cx];
}

/* The surface's height inside a covered cell, on the two triangles it is drawn as
   (split NE to SW, as the ground is). */
static float water_plane_surface_at(int cx, int cz, float wx, float wz)
{
    const float* s = &g_waterPlane.surf[((size_t)cz * g_gridW + cx) * 4];
    const float fx = wx - (float)cx, fz = wz - (float)cz;
    if (fx + fz <= 1.0f) return s[0] + (s[1] - s[0]) * fx + (s[2] - s[0]) * fz;
    return s[3] + (s[2] - s[3]) * (1.0f - fx) + (s[1] - s[3]) * (1.0f - fz);
}

/* The shore's lift gate needs the nearest water's height even on the dry half of a
   coast cell.  This query changes no coverage; beyond the swash band and on the
   authored falls it retains the caller's native-height fallback. */
static float water_plane_height(float wx, float wz, float fallback)
{
    if (wx < 0.0f || wz < 0.0f || wx >= g_gridW || wz >= g_gridH) return fallback;
    if (!water_plane_on()) return fallback;
    const int cx = (int)wx, cz = (int)wz;
    if (g_waterPlane.shoreBody[(size_t)cz * g_gridW + cx] < 0) return fallback;
    return water_plane_surface_at(cx, cz, wx, wz);
}

float water_plane_surface_height(float wx, float wz, float fallback);

/* Objects and shroud follow the visible surface on actual wet texels. Native
   autoheight is not a second water elevation, even where it lies above the plane.
   Dry land, opaque bridge pixels and authored falls retain their fallback. */
static float water_plane_support_height(float wx, float wz, float fallback)
{
    return water_plane_surface_height(wx, wz, fallback);
}

#endif
