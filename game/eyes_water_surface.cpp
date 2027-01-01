/* eyes_water_surface.cpp -- the water surface, its bed and its caches.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- gl_readback.h ---------- */

/* OPENCNC3D_READBACK_INJECT: true on the armed call of `kind` ("incomplete", "error",
   "alpha"), once. */
bool gl_readback_inject(const char* kind)
{
    struct Site { char kind[16]; long long at, seen; };
    static std::vector<Site> sites;
    static bool parsed = false;
    if (!parsed) {
        parsed = true;
        const char* p = getenv("OPENCNC3D_READBACK_INJECT");
        while (p && *p) {
            const char* comma = strchr(p, ',');
            const size_t n = comma ? (size_t)(comma - p) : strlen(p);
            Site s;
            size_t k = 0;
            while (k < n && p[k] != ':' && k + 1 < sizeof s.kind) { s.kind[k] = p[k]; k++; }
            s.kind[k] = 0;
            const char* colon = (const char*)memchr(p, ':', n);
            s.at = colon ? atoll(colon + 1) : 1;
            if (s.at < 1) s.at = 1;
            s.seen = 0;
            if (s.kind[0]) {
                sites.push_back(s);
                printf("READBACK|inject-armed|kind=%s|call=%lld\n", s.kind, s.at);
                fflush(stdout);
            }
            p = comma ? comma + 1 : p + n;
        }
    }
    for (size_t i = 0; i < sites.size(); i++) {
        if (strcmp(sites[i].kind, kind)) continue;
        if (++sites[i].seen != sites[i].at) continue;
        printf("READBACK|inject|kind=%s|call=%lld\n", kind, sites[i].at);
        fflush(stdout);
        return true;
    }
    return false;
}

/* bytes a texel takes in a read of `format` as GL_UNSIGNED_BYTE */
int gl_readback_texel_bytes(GLenum format)
{
    switch (format) {
    case GL_ALPHA: case GL_LUMINANCE: case GL_RED: return 1;
    case GL_LUMINANCE_ALPHA: return 2;
    case GL_RGB: return 3;
    default: return 4;
    }
}

GLuint g_glReadbackFbo = 0;
SDL_GLContext g_glReadbackContext = NULL;

/* The whole of level 0 of `tex` (w x h texels) as `format`, read `rows` rows at a time
   into out (w * h * texel bytes, tightly packed). */
void gl_read_tex_rows(GLuint tex, int w, int h, GLenum format, unsigned char* out, int rows)
{
    GlBandReader r;
    if (!r.begin(tex, w, h, format)) return;
    if (rows < 1) rows = 1;
    const size_t stride = (size_t)w * r.bpp;
    for (int y = 0; y < h; y += rows)
        r.rows(y, std::min(rows, h - y), out + (size_t)y * stride);
    r.end();
}

/* ---------- water_plane.h ---------- */

void water_plane_forget(void)
{
    WaterPlaneState& P = g_waterPlane;
    P.ready = false;
    P.body.clear(); P.shoreBody.clear(); P.shoreDistance.clear(); P.level.clear();
    P.wet.clear(); P.open.clear(); P.surf.clear(); P.floor.clear(); P.wetW = P.wetH = P.wetRes = 0;
    P.emittedMin.clear(); P.emittedMax.clear(); P.emittedCount.clear();
    ++P.epoch;
}

/* FALLS1/2 are authored drops, not still water.  Keep their original triangles and
   do not use them to join the upper and lower body into a single elevation. */
void water_plane_falls(std::vector<unsigned char>& falls)
{
    if (water_src_ra()) return;
    int count = 0;
    const TtSlot* table = tt_table(g_pack.theater, &count);
    std::map<int, bool> slots;
    for (int i = 0; i < count; ++i)
        if (table[i].tmpl == 163 || table[i].tmpl == 164) slots[table[i].slot] = true;
    if (slots.empty()) return;
    const std::vector<PackCell>& cells = water_cells();
    for (size_t i = 0; i < cells.size(); ++i) {
        const PackCell& c = cells[i];
        if (c.x < 0 || c.y < 0 || c.x >= g_gridW || c.y >= g_gridH) continue;
        if (slots.find(ts_slot_of_cell(c, count)) != slots.end())
            falls[(size_t)c.y * g_gridW + c.x] = 1;
    }
}

/* The opaque road deck hides the water cut under a TD bridge; that is an
   occluder, not a dam. Join existing wet bodies touching one connected native
   bridge footprint. Dry deck cells never become water cells or gain support Y.
   A neighbouring FALLS stamp prevents a shortcut across an authored drop. */
int water_plane_bridge_hydrology(std::vector<int>& parent,
                                       const std::vector<unsigned char>& falls,
                                       std::vector<int>& bridge)
{
    bridge.assign(parent.size(), 0);
    if (water_src_ra()) return 0;
    int count = 0;
    const TtSlot* table = tt_table(g_pack.theater, &count);
    std::map<int, int> slots;
    for (int i = 0; i < count; ++i)
        if (table[i].tmpl >= 165 && table[i].tmpl <= 172) slots[table[i].slot] = table[i].tmpl;
    if (slots.empty()) return 0;
    const std::vector<PackCell>& cells = water_cells();
    for (size_t i = 0; i < cells.size(); ++i) {
        const PackCell& c = cells[i];
        if (c.x < 0 || c.y < 0 || c.x >= g_gridW || c.y >= g_gridH) continue;
        const auto found = slots.find(ts_slot_of_cell(c, count));
        if (found != slots.end()) bridge[(size_t)c.y * g_gridW + c.x] = found->second;
    }
    std::vector<unsigned char> seen(parent.size(), 0);
    std::vector<int> stack, water;
    int links = 0;
    for (size_t seed = 0; seed < bridge.size(); ++seed) {
        if (!bridge[seed] || seen[seed]) continue;
        const int type = bridge[seed]; bool hasFalls = false;
        stack.clear(); water.clear(); stack.push_back((int)seed); seen[seed] = 1;
        while (!stack.empty()) {
            const int c = stack.back(); stack.pop_back();
            if (parent[c] >= 0) water.push_back(c);
            const int x = c % g_gridW, z = c / g_gridW;
            const int nb[4] = {x > 0 ? c - 1 : -1, x + 1 < g_gridW ? c + 1 : -1,
                               z > 0 ? c - g_gridW : -1, z + 1 < g_gridH ? c + g_gridW : -1};
            for (int k = 0; k < 4; ++k) {
                const int n = nb[k]; if (n < 0) continue;
                if (falls[n]) { hasFalls = true; continue; }
                if (bridge[n] == type) {
                    if (!seen[n]) { seen[n] = 1; stack.push_back(n); }
                } else if (parent[n] >= 0) water.push_back(n);
            }
        }
        if (hasFalls || water.empty()) continue;
        for (size_t i = 1; i < water.size(); ++i)
            if (water_plane_root(parent, water[0]) != water_plane_root(parent, water[i])) {
                water_plane_join(parent, water[0], water[i]); ++links;
            }
    }
    return links;
}

/* Match the native water's shared corners and triangle diagonal. The old modal
   body elevation lowered many shores and needed dense closure meshes. Native
   contact heights close those edges themselves; depth is now only a shader
   illusion. Open water retains the source's flat areas, without changing the
   authored falls or bridging disconnected wet regions. */
int water_plane_lay_heights(void)
{
    WaterPlaneState& P = g_waterPlane;
    const int W=g_gridW,H=g_gridH,CW=W+1;
    P.surf.assign((size_t)W*H*4,0.0f);
    P.floor.assign((size_t)CW*(H+1),1.0e9f);
    for(int z=0;z<=H;z++)for(int x=0;x<=W;x++) {
        const float native=terrain_corner_y(x,z);
        for(int dz=-1;dz<=0;dz++)for(int dx=-1;dx<=0;dx++) {
            const int cx=x+dx,cz=z+dz;
            if(cx<0||cz<0||cx>=W||cz>=H)continue;
            const size_t cell=(size_t)cz*W+cx;
            if(P.shoreBody[cell]<0)continue;
            P.surf[cell*4+(-dx)+2*(-dz)]=native;
            P.floor[(size_t)z*CW+x]=native-WATER_PLANE_BED_GAP;
        }
    }
    return 0;
}

/* Build from precisely the same wet mask the shared shore field uses.  A cell's
   water is rendered by one quad, so all wet fragments in that cell share its body;
   neighbouring cells join only where wet texels actually touch across their edge.
   This avoids joining two lakes merely because their shore tiles are adjacent. */
void water_plane_build(const std::vector<unsigned char>& wet, int w, int h, int res)
{
    water_plane_forget();
    if (res <= 0 || w != g_gridW * res || h != g_gridH * res
        || wet.size() != (size_t)w * h || g_gridW <= 0 || g_gridH <= 0) return;
    WaterPlaneState& P = g_waterPlane;
    const size_t cells = (size_t)g_gridW * g_gridH;
    std::vector<unsigned char> falls(cells, 0);
    water_plane_falls(falls);
    std::vector<int> parent(cells, -1), wetCount(cells, 0);
    int fallsN = 0;
    for (int z = 0; z < g_gridH; ++z) for (int x = 0; x < g_gridW; ++x) {
        const int c = z * g_gridW + x;
        if (falls[c]) { ++fallsN; continue; }
        int n = 0;
        for (int j = 0; j < res; ++j) for (int k = 0; k < res; ++k)
            n += wet[(size_t)(z * res + j) * w + x * res + k] != 0;
        if (n) { parent[c] = c; wetCount[c] = n; }
    }
    for (int z = 0; z < g_gridH; ++z) for (int x = 0; x < g_gridW; ++x) {
        const int c = z * g_gridW + x;
        if (parent[c] < 0) continue;
        if (x + 1 < g_gridW && parent[c + 1] >= 0) {
            for (int j = 0; j < res; ++j) {
                const size_t a = (size_t)(z * res + j) * w + (x + 1) * res - 1;
                if (wet[a] && (wet[a + 1] || (j > 0 && wet[a + 1 - w])
                    || (j + 1 < res && wet[a + 1 + w]))) {
                    water_plane_join(parent, c, c + 1); break;
                }
            }
        }
        if (z + 1 < g_gridH && parent[c + g_gridW] >= 0) {
            for (int k = 0; k < res; ++k) {
                const size_t a = (size_t)((z + 1) * res - 1) * w + x * res + k;
                if (wet[a] && (wet[a + w] || (k > 0 && wet[a + w - 1])
                    || (k + 1 < res && wet[a + w + 1]))) {
                    water_plane_join(parent, c, c + g_gridW); break;
                }
            }
        }
        /* Eight-connected wet texels also meet at a cell corner.  An authored
           falls cell on either orthogonal side remains a barrier, so this cannot
           bypass the drop by joining the upper/lower body around its corner. */
        if (z + 1 < g_gridH) for (int dx = -1; dx <= 1; dx += 2) {
            const int nx = x + dx, next = (z + 1) * g_gridW + nx;
            if (nx < 0 || nx >= g_gridW || parent[next] < 0
                || falls[(size_t)z * g_gridW + nx] || falls[(size_t)(z + 1) * g_gridW + x]) continue;
            const int ax = dx > 0 ? (x + 1) * res - 1 : x * res;
            const int bx = dx > 0 ? nx * res : (nx + 1) * res - 1;
            if (wet[(size_t)((z + 1) * res - 1) * w + ax]
                && wet[(size_t)((z + 1) * res) * w + bx]) water_plane_join(parent, c, next);
        }
    }
    std::vector<int> bridge;
    const int bridgeLinks = water_plane_bridge_hydrology(parent, falls, bridge);
    P.body.assign(cells, -1);
    std::map<int, int> bodyOf;
    for (size_t i = 0; i < cells; ++i) if (parent[i] >= 0) {
        const int root = water_plane_root(parent, (int)i);
        std::map<int, int>::iterator found = bodyOf.find(root);
        if (found == bodyOf.end()) found = bodyOf.insert(std::make_pair(root, (int)bodyOf.size())).first;
        P.body[i] = found->second;
    }
    typedef std::map<int, size_t> Histogram;
    std::vector<Histogram> pure(bodyOf.size()), fallback(bodyOf.size()), bridgeFallback(bodyOf.size());
    int pureN = 0;
    /* A native corner votes only if water touches it from every in-map quadrant.
       No pad heights and no physical rock relief enter the elevation authority.
       Native bridge paint can reveal new water without changing the river level;
       corners touching its footprint are deck/approach evidence, not water height.
       Count each unique corner once, rather than overweighting interior quads. */
    for (int z = 0; z <= g_gridH; ++z) for (int x = 0; x <= g_gridW; ++x) {
        if (x < g_mapX || z < g_mapY || x > g_mapX + g_mapW || z > g_mapY + g_mapH) continue;
        int id = -1; bool allWater = true;
        for (int dz = -1; dz <= 0 && allWater; ++dz) for (int dx = -1; dx <= 0; ++dx) {
            const int cx = x + dx, cz = z + dz;
            if (cx < 0 || cz < 0 || cx >= g_gridW || cz >= g_gridH) continue;
            const size_t at = (size_t)cz * g_gridW + cx;
            if (bridge[at]) { allWater = false; break; }
            const int body = P.body[at];
            const int tx = x * res + (dx < 0 ? -1 : 0), tz = z * res + (dz < 0 ? -1 : 0);
            if (body < 0 || !wet[(size_t)tz * w + tx] || (id >= 0 && id != body)) {
                allWater = false; break;
            }
            id = body;
        }
        if (allWater && id >= 0) { ++pure[id][water_plane_raw_corner(x, z)]; ++pureN; }
    }
    /* A very narrow channel may contain no pure-water corner.  Its connected body
       then takes the modal lower native corner of its cells, weighted by water
       area. Natural wet cells take priority over native bridge paint. A body
       wholly within a bridge keeps bridge-only evidence as a final fallback.
       The result is still one shared plane, never per-cell low plates. */
    for (int z = 0; z < g_gridH; ++z) for (int x = 0; x < g_gridW; ++x) {
        if (x < g_mapX || z < g_mapY || x >= g_mapX + g_mapW || z >= g_mapY + g_mapH) continue;
        const int c = z * g_gridW + x, id = P.body[c];
        if (id < 0 || !pure[id].empty()) continue;
        const int lo = std::min(std::min(water_plane_raw_corner(x, z), water_plane_raw_corner(x + 1, z)),
                                std::min(water_plane_raw_corner(x, z + 1), water_plane_raw_corner(x + 1, z + 1)));
        (bridge[c] ? bridgeFallback[id] : fallback[id])[lo] += (size_t)wetCount[c];
    }
    const bool flat = g_pack.corner.empty() || ra3d_flat_ground();
    P.level.assign(bodyOf.size(), 0.0f);
    int fallbackN = 0, unsupportedN = 0, levelN = 0;
    float minLevel = 0.0f, maxLevel = 0.0f;
    for (size_t i = 0; i < P.level.size(); ++i) {
        const Histogram& votes = !pure[i].empty() ? pure[i]
            : !fallback[i].empty() ? fallback[i] : bridgeFallback[i];
        if (votes.empty()) { ++unsupportedN; continue; }
        fallbackN += pure[i].empty();
        int mode = 0; size_t most = 0;
        for (Histogram::const_iterator it = votes.begin(); it != votes.end(); ++it)
            if (it->second > most) { mode = it->first; most = it->second; }
        P.level[i] = flat ? 0.0f : (float)mode * (1.0f / 64.0f) - g_terrainBase;
        if (!levelN || P.level[i] < minLevel) minLevel = P.level[i];
        if (!levelN || P.level[i] > maxLevel) maxLevel = P.level[i];
        ++levelN;
    }
    /* Border heights are not elevation evidence. A body connected to playable
       water carries that body's authority through the border; a wholly outside
       body with no playable evidence retains its native geometry. */
    for (size_t i = 0; i < P.body.size(); ++i) if (P.body[i] >= 0
        && pure[P.body[i]].empty() && fallback[P.body[i]].empty()
        && bridgeFallback[P.body[i]].empty()) P.body[i] = -1;
    /* The shore overlay visits dry cells as well.  Extend the elevation authority
       to their nearest body, without extending the rendered water mask.  Eight
       neighbours retain diagonal beach coverage; four cells exceed the shader's
       3.10-cell land band.  Falls remain a native-height barrier. */
    P.shoreBody = P.body;
    P.shoreDistance.assign(cells, 1.0e9f);
    typedef std::pair<float, int> ShoreStep;
    std::priority_queue<ShoreStep, std::vector<ShoreStep>, std::greater<ShoreStep> > todo;
    for (size_t i = 0; i < cells; ++i) if (P.body[i] >= 0) {
        P.shoreDistance[i] = 0.0f; todo.push(ShoreStep(0.0f, (int)i));
    }
    while (!todo.empty()) {
        const ShoreStep at = todo.top(); todo.pop();
        if (at.first != P.shoreDistance[at.second] || at.first >= 4.0f) continue;
        const int x = at.second % g_gridW, z = at.second / g_gridW;
        for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) {
            if (!dx && !dz) continue;
            const int nx = x + dx, nz = z + dz;
            if (nx < 0 || nz < 0 || nx >= g_gridW || nz >= g_gridH) continue;
            const int next = nz * g_gridW + nx;
            const float dist = at.first + (dx && dz ? 1.41421356237f : 1.0f);
            if (falls[next] || dist > 4.0f || dist >= P.shoreDistance[next]) continue;
            P.shoreDistance[next] = dist; P.shoreBody[next] = P.shoreBody[at.second];
            todo.push(ShoreStep(dist, next));
        }
    }
    P.ra = water_src_ra(); P.groundGen = g_groundGen; P.holesGen = g_cellHolesGen;
    P.gridW = g_gridW; P.gridH = g_gridH; P.base = g_terrainBase; P.scene = g_pack.scen;
    P.rect[0] = g_mapX; P.rect[1] = g_mapY; P.rect[2] = g_mapW; P.rect[3] = g_mapH;
    P.wet = wet; P.wetW = w; P.wetH = h; P.wetRes = res;
    P.open.assign(cells, 0);
    for (size_t i = 0; i < cells; ++i) P.open[i] = wetCount[i] == res * res;
    P.ready = true;
    P.audit = getenv("OPENCNC3D_WATER_PLANE_AUDIT") != NULL; P.auditReported = false;
    const char* flatBed = getenv("OPENCNC3D_WATER_FLAT_BED");
    P.flatBed = !flatBed || !*flatBed || strcmp(flatBed, "0");
    water_plane_lay_heights();
    if (P.audit) {
        P.emittedMin.assign(P.level.size(), 1.0e9f); P.emittedMax.assign(P.level.size(), -1.0e9f);
        P.emittedCount.assign(P.level.size(), 0); P.emittedLowered = 0; P.emittedNativeError=0;
    }
    fprintf(stderr, "WATER|plane|scen=%s|bodies=%lu|pure_corners=%d|fallback_bodies=%d|native_border_bodies=%d|bridge_links=%d|y=%.4f..%.4f|native_falls_cells=%d|bed_gap=%.3f|height=native-contact|virtual-bed=shader\n",
            g_pack.scen, (unsigned long)P.level.size(), pureN, fallbackN, unsupportedN, bridgeLinks, minLevel, maxLevel, fallsN, WATER_PLANE_BED_GAP);
}

float water_plane_cell_y(const PackCell& c, int cx, int cz)
{
    const int body = water_plane_render_body(c.x, c.y);
    if (body < 0) return terrain_corner_y(cx, cz);
    WaterPlaneState& P = g_waterPlane;
    const int k = (cx - c.x) + 2 * (cz - c.y);
    const float y = k >= 0 && k < 4 ? P.surf[((size_t)c.y * g_gridW + c.x) * 4 + k] : P.level[body];
    if (P.audit && !P.auditReported) {
        P.emittedNativeError=std::max(P.emittedNativeError,fabsf(y-terrain_corner_y(cx,cz)));
        P.emittedMin[body]=std::min(P.emittedMin[body],y);
        P.emittedMax[body]=std::max(P.emittedMax[body],y);
        ++P.emittedCount[body];
    }
    return y;
}

/* Report submitted geometry, including the independent native-height error.
   Source contact heights may vary within a body; they must agree exactly with
   native corners and neighbouring cells, rather than with a modal flat level. */
void water_plane_audit_report(void)
{
    WaterPlaneState& P = g_waterPlane;
    if (!P.audit || P.auditReported || !water_plane_on()) return;
    size_t vertices = 0, bodies = 0; float maxSpan = 0.0f;
    for (size_t i = 0; i < P.emittedCount.size(); ++i) if (P.emittedCount[i]) {
        ++bodies; vertices += P.emittedCount[i];
        maxSpan = std::max(maxSpan, P.emittedMax[i] - P.emittedMin[i]);
    }
    fprintf(stderr, "WATER|plane-audit|scen=%s|emitted_bodies=%lu|vertices=%lu|max_body_y_span=%.9f|native_height_max_error=%.9f|generated_bank_vertices=0\n",
            g_pack.scen, (unsigned long)bodies, (unsigned long)vertices, maxSpan, P.emittedNativeError);
    P.auditReported = true;
}

/* The visible film lies on the surface over water, the exact plane wherever the bank is
   not below it, even where native base heights were raised by the scene's autoheight.
   Dry bank samples and authored falls keep their ground height, independently of the
   under-bank draw extent. */
float water_plane_surface_height(float wx, float wz, float fallback)
{
    if (wx < 0.0f || wz < 0.0f || wx >= g_gridW || wz >= g_gridH) return fallback;
    const int cx = (int)wx, cz = (int)wz;
    const int body = water_plane_body(cx, cz);
    if (body < 0) return fallback;
    const WaterPlaneState& P = g_waterPlane;
    const int tx = (int)(wx * P.wetRes), tz = (int)(wz * P.wetRes);
    if (tx < 0 || tz < 0 || tx >= P.wetW || tz >= P.wetH || !P.wet[(size_t)tz * P.wetW + tx]) return fallback;
    return water_plane_surface_at(cx, cz, wx, wz);
}

/* ---------- water_shore_cache.h ---------- */

/* Only an exact native two-triangle surface with constant scope can lose its
   subdivisions. Relief and river mouths keep their full shared lattice. */
bool water_shore_flat_film(const WaterShoreCellNodes& cell)
{
    const float a=cell[0].y,b=cell[8].y,c=cell[72].y,d=cell[80].y;
    const float la=cell[0].contactLift,lb=cell[8].contactLift,lc=cell[72].contactLift,ld=cell[80].contactLift;
    for(int z=0;z<=8;z++)for(int x=0;x<=8;x++) {
        const auto& n=cell[z*9+x];const float fx=x*.125f,fz=z*.125f;
        const float y=fx+fz<=1?a+(b-a)*fx+(c-a)*fz:d+(c-d)*(1-fx)+(b-d)*(1-fz);
        const float lift=fx+fz<=1?la+(lb-la)*fx+(lc-la)*fz:ld+(lc-ld)*(1-fx)+(lb-ld)*(1-fz);
        if(fabsf(n.contactLift-lift)>1e-6f || n.lift!=0 || n.coast!=cell[0].coast || fabsf(n.y-y)>1e-6f)return false;
    }
    return true;
}

bool g_waterShoreCacheValid = false;
WaterShoreCellNodes* g_waterShoreLastCell = NULL;
int g_waterShoreLastX = 0, g_waterShoreLastZ = 0;
size_t g_waterShoreFilmBytes=0;
unsigned long long g_waterShoreFilmOffers=0,g_waterShoreFilmHits=0;
unsigned long long g_waterShoreFilmVerified=0,g_waterShoreFilmBad=0,g_waterShoreFilmFallbacks=0;

int water_shore_film_mode()
{
    static const int mode=[](){
        const char* p=getenv("OPENCNC3D_SHORE_FILM_CACHE");
        if(p)return !strcmp(p,"0")?0:!strcmp(p,"verify")?2:1;
#ifdef _WIN32
        return 1; /* Native CPU-bound gain; Mac keeps its measured path. */
#else
        return 0;
#endif
    }();
    return mode;
}

/* Once before a shore draw, after terrain_surface_prepare_scene. The surface
   accessor returns zero when relief is off or unavailable, so a mode toggle
   cannot reuse raised nodes for the native ground (or the reverse). */
void water_shore_cache_prepare(void)
{
    WaterShoreCacheKey key;
    key.ground = g_groundGen;
    key.pad = g_padEpoch;
    key.surface = terrain_surface_generation();
    key.water = water_plane_epoch();
    key.width = g_gridW;
    key.height = g_gridH;
    key.base = g_terrainBase;
    key.flatGround = ra3d_flat_ground();
    key.scene = g_pack.scen;
    if (g_waterShoreCacheValid && key == g_waterShoreCacheKey) return;
    water_shore_cache_forget();
    g_waterShoreCacheKey = key;
    g_waterShoreCacheValid = true;
}

/* nx and nz are lattice indices in [0,8]. References remain valid until the
   next prepare call that observes a changed geometry key. The last-cell path
   avoids a map lookup for every emitted triangle vertex. */
const WaterShoreNode& water_shore_node(int cx, int cz, int nx, int nz)
{
    assert(nx >= 0 && nx <= 8 && nz >= 0 && nz <= 8);
    if (!g_waterShoreCacheValid) water_shore_cache_prepare();
    if (!g_waterShoreLastCell || cx != g_waterShoreLastX || cz != g_waterShoreLastZ) {
        const std::pair<int, int> key(cx, cz);
        auto found = g_waterShoreNodes.find(key);
        if (found == g_waterShoreNodes.end()) {
            found = g_waterShoreNodes.insert(std::make_pair(key, WaterShoreCellNodes())).first;
            for (int z = 0; z <= 8; ++z) for (int x = 0; x <= 8; ++x) {
                WaterShoreNode& node = found->second[z * 9 + x];
                node.wx = (float)cx + (float)x * 0.125f;
                node.wz = (float)cz + (float)z * 0.125f;
                node.coast = water_swash_coast_at(node.wx, node.wz);
                node.lift = terrain_surface_height(node.wx, node.wz);
                const float base=terrain_y_base(node.wx,node.wz);
                node.y = base + node.lift;
                node.contactLift=std::max(0.0f,node.y-water_plane_height(node.wx,node.wz,base));
            }
            found->second.coarse=water_shore_flat_film(found->second);
        }
        g_waterShoreLastCell = &found->second;
        g_waterShoreLastX = cx;
        g_waterShoreLastZ = cz;
    }
    return (*g_waterShoreLastCell)[nz * 9 + nx];
}

/* ---------- water_coast_feather.h ---------- */

/* Include after water_edt_2d. A coast colour feather is the dry bank becoming
   transparent over live water, not the static water painting becoming opaque.
   Assemble the COMPLETE authored template before extending its material; atlas
   slots and their replicated gutters are not neighbours in that space.

   Only 0 < alpha < 255 RGB is changed. Opaque bank RGB, all alpha, fully clear
   sea/floor RGB and missing icons stay byte exact. Missing icons cannot donate.
   Nearest opaque material seeds the extension, then a short harmonic solve
   softens donor boundaries without ever sampling the static wet painting. */
size_t water_coast_feather_rgb(unsigned char* pixels, int w, int h,
        size_t row, int pixel, const unsigned char* alpha, size_t alphaRow,
        int alphaPixel, const unsigned char* occupied)
{
    if (!pixels || !alpha || w <= 0 || h <= 0 || pixel < 3 || alphaPixel < 1
        || row < (size_t)w * pixel || alphaRow < (size_t)w * alphaPixel) return 0;
    const size_t size = (size_t)w * h;
    std::vector<unsigned char> donor(size, 0), feather(size, 0);
    std::vector<int> targets;
    bool hasDonor = false;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const size_t i = (size_t)y * w + x;
        if (occupied && !occupied[i]) continue;
        const unsigned char a = alpha[(size_t)y * alphaRow + (size_t)x * alphaPixel];
        donor[i] = a == 255 ? 1 : 0;
        hasDonor |= donor[i] != 0;
        if (a > 0 && a < 255) { feather[i] = 1; targets.push_back((int)i); }
    }
    if (!hasDonor || targets.empty()) return 0;
    std::vector<float> distance(size), colour(size * 3, 0.0f);
    std::vector<int> nearest(size);
    water_edt_2d(donor.data(), distance.data(), nearest.data(), w, h);
    for (size_t i = 0; i < size; ++i) if (donor[i] || feather[i]) {
        const int src = donor[i] ? (int)i : nearest[i];
        if (src < 0) continue;
        const unsigned char* rgb = pixels + (size_t)(src / w) * row + (size_t)(src % w) * pixel;
        for (int c = 0; c < 3; ++c) colour[i * 3 + c] = rgb[c];
    }
    for (int pass = 0; pass < 24; ++pass) for (size_t q = 0; q < targets.size(); ++q) {
        const int i = targets[pass & 1 ? targets.size() - 1 - q : q], x = i % w, y = i / w;
        const int neighbours[4] = {x ? i - 1 : -1, x + 1 < w ? i + 1 : -1,
                                  y ? i - w : -1, y + 1 < h ? i + w : -1};
        float sum[3] = {0.0f, 0.0f, 0.0f}; int count = 0;
        for (int j : neighbours) if (j >= 0 && (donor[j] || feather[j])) {
            for (int c = 0; c < 3; ++c) sum[c] += colour[(size_t)j * 3 + c];
            ++count;
        }
        if (count) for (int c = 0; c < 3; ++c) colour[(size_t)i * 3 + c] = sum[c] / count;
    }
    for (int i : targets) {
        unsigned char* rgb = pixels + (size_t)(i / w) * row + (size_t)(i % w) * pixel;
        for (int c = 0; c < 3; ++c)
            rgb[c] = (unsigned char)std::max(0.0f, std::min(255.0f, colour[(size_t)i * 3 + c] + 0.5f));
    }
    return targets.size();
}

size_t water_coast_feather_template(const std::vector<WaterCoastFeatherRegion>& regions,
                                          int w, int h)
{
    if (w <= 0 || h <= 0 || regions.empty()) return 0;
    const size_t size = (size_t)w * h;
    std::vector<unsigned char> rgb(size * 3, 0), alpha(size, 0), occupied(size, 0);
    for (const auto& r : regions) {
        if (!r.pixels || !r.alpha || r.pixel < 3 || r.alphaPixel < 1 || r.w <= 0 || r.h <= 0
            || r.x < 0 || r.y < 0 || r.x + r.w > w || r.y + r.h > h
            || r.row < (size_t)r.w * r.pixel || r.alphaRow < (size_t)r.w * r.alphaPixel) return 0;
        for (int y = 0; y < r.h; ++y) for (int x = 0; x < r.w; ++x) {
            const size_t i = (size_t)(r.y + y) * w + r.x + x;
            occupied[i] = 1;
            alpha[i] = r.alpha[(size_t)y * r.alphaRow + (size_t)x * r.alphaPixel];
            memcpy(&rgb[i * 3], r.pixels + (size_t)y * r.row + (size_t)x * r.pixel, 3);
        }
    }
    const size_t count = water_coast_feather_rgb(rgb.data(), w, h, (size_t)w * 3, 3,
                                                alpha.data(), (size_t)w, 1, occupied.data());
    if (!count) return 0;
    for (const auto& r : regions) for (int y = 0; y < r.h; ++y) for (int x = 0; x < r.w; ++x) {
        const size_t i = (size_t)(r.y + y) * w + r.x + x;
        if (alpha[i] > 0 && alpha[i] < 255)
            memcpy(r.pixels + (size_t)y * r.row + (size_t)x * r.pixel, &rgb[i * 3], 3);
    }
    return count;
}

/* ---------- water_bed_material.h ---------- */

/* From the whole sheet in memory (four bytes a texel). */
void water_bed_material_make(const std::vector<unsigned char>& atlas,
                                    const PackTex& sheet,const std::vector<PackCell>& cells)
{
    g_waterBedPatternTex=0;
    if(!water_src_ra() || atlas.empty() || g_terrainGrassMasks.coverage.empty())return;
    const auto& masks=g_terrainGrassMasks.coverage;
    const auto px=[&](size_t i)->const unsigned char*{return &atlas[i*4];};
    int chosen=-1,bx=0,bz=0;float best=-1;
    for(size_t i=0;i<cells.size() && i<g_waterRa.bedMasks.size();i++) {
        const int slot=water_bed_slot(i);if(!slot)continue;
        float s=0;int x=0,z=0;
        if(water_bed_cell_best(px,masks,slot,cells[i],sheet,&s,&x,&z) && s>best){best=s;chosen=(int)i;bx=x;bz=z;}
    }
    if(chosen<0)return;
    water_bed_material_finish(px,sheet,cells,chosen,bx,bz);
}

/* THE SAME, FROM BANDS OF ROWS. Every square a cell can try lies inside the rows that
   cell's rectangle covers, so the candidate cells are grouped into windows of at least
   `rows` sheet rows, each window is read once and the cells wholly inside it are scored
   from it, and the best of all is taken in cell order exactly as above (the first of the
   highest score). The chosen square's pattern is then read from one more window around
   it. The sheet is never held whole: `rd` is the reader the caller opened on it, and
   `held` is told what this holds, for the memory ledger. */
void water_bed_material_make_banded(GlBandReader& rd,const PackTex& sheet,const std::vector<PackCell>& cells,
                                           int rows,void (*held)(long long))
{
    g_waterBedPatternTex=0;
    if(!water_src_ra() || !rd.open || g_terrainGrassMasks.coverage.empty())return;
    const auto& masks=g_terrainGrassMasks.coverage;
    const long long W=sheet.w,H=sheet.h,last=W*H-1;
    if(W<=0 || H<=0)return;
    /* the first and last texel index a cell's squares can read, from the position
       arithmetic the score uses, with a row of margin either side */
    struct Cand { int cell, slot; long long lo, hi; bool done, any; float best; int bx, bz; };
    std::vector<Cand> cand;
    for(size_t i=0;i<cells.size() && i<g_waterRa.bedMasks.size();i++) {
        const int slot=water_bed_slot(i);if(!slot)continue;
        const PackCell& c=cells[i];
        int cx0=0x7fffffff,cx1=-0x7fffffff,cz0=0x7fffffff,cz1=-0x7fffffff;
        int ux0=0x7fffffff,ux1=-0x7fffffff,uz0=0x7fffffff,uz1=-0x7fffffff;
        for(int k=1;k<=22;k++) {
            const int ux=(int)((c.u0+(c.u1-c.u0)*(k+.5f)/24)*sheet.uw),uz=(int)((c.v0+(c.v1-c.v0)*(k+.5f)/24)*sheet.uh);
            const int tx=std::max(0,std::min(sheet.w-1,ux)),tz=std::max(0,std::min(sheet.h-1,uz));
            cx0=std::min(cx0,tx);cx1=std::max(cx1,tx);cz0=std::min(cz0,tz);cz1=std::max(cz1,tz);
            ux0=std::min(ux0,ux);ux1=std::max(ux1,ux);uz0=std::min(uz0,uz);uz1=std::max(uz1,uz);
        }
        long long lo=std::min((long long)cz0*W+cx0,(long long)uz0*W+ux0),hi=std::max((long long)cz1*W+cx1,(long long)uz1*W+ux1);
        lo=std::max(0LL,lo-W);hi=std::min(last,hi+W);
        Cand one={(int)i,slot,lo,hi,false,false,-1.0f,0,0};
        cand.push_back(one);
    }
    if(cand.empty())return;
    std::vector<int> order(cand.size());
    for(size_t k=0;k<order.size();k++)order[k]=(int)k;
    std::sort(order.begin(),order.end(),[&](int a,int b){return cand[a].lo<cand[b].lo || (cand[a].lo==cand[b].lo && a<b);});
    int span=rows;
    for(const Cand& c:cand)span=std::max(span,(int)(c.hi/W-c.lo/W+1));
    std::vector<unsigned char> win((size_t)W*span*4);
    long long book=(long long)win.size()+(long long)(cand.capacity()*sizeof(Cand)+order.size()*sizeof(int));
    held(book);
    long long winLo=0,winTexels=W*span,outside=0;
    /* every read lands in the window by construction; a position the arithmetic puts
       outside it is held to the window's edge and counted */
    const auto px=[&](size_t i)->const unsigned char*{
        long long at=(long long)i-winLo;
        if(at<0 || at>=winTexels){outside++;at=at<0?0:winTexels-1;}
        return &win[(size_t)at*4];
    };
    for(size_t k=0;k<order.size();k++) {
        if(cand[order[k]].done)continue;
        const int y0=(int)(cand[order[k]].lo/W);
        const int n=std::min(std::max(rows,(int)(cand[order[k]].hi/W)-y0+1),(int)H-y0);
        rd.rows(y0,n,&win[0]);
        winLo=(long long)y0*W;
        const long long winHi=(long long)(y0+n)*W-1;
        for(size_t j=k;j<order.size();j++) {
            Cand& c=cand[order[j]];
            if(c.lo>winHi)break;
            if(c.done || c.lo<winLo || c.hi>winHi)continue;
            c.any=water_bed_cell_best(px,masks,c.slot,cells[c.cell],sheet,&c.best,&c.bx,&c.bz);
            c.done=true;
        }
    }
    int chosen=-1,bx=0,bz=0;float best=-1;
    for(const Cand& c:cand)if(c.any && c.best>best){best=c.best;chosen=c.cell;bx=c.bx;bz=c.bz;}
    if(chosen>=0) {
        const PackCell& c=cells[chosen];
        long long lo=last,hi=0;
        for(int z=0;z<64;z++)for(int x=0;x<64;x++) {
            int tx=0,tz=0;water_bed_detail_at(c,sheet,bx,bz,x,z,&tx,&tz);
            const long long at=(long long)tz*W+tx;lo=std::min(lo,at);hi=std::max(hi,at);
        }
        lo=std::max(0LL,lo-W);hi=std::min(last,hi+W);
        const int y0=(int)(lo/W),n=(int)(hi/W)-y0+1;
        if(n>span){held((long long)W*(n-span)*4);book+=(long long)W*(n-span)*4;win.resize((size_t)W*n*4);winTexels=W*n;span=n;}
        rd.rows(y0,n,&win[0]);winLo=(long long)y0*W;
        water_bed_material_finish(px,sheet,cells,chosen,bx,bz);
    }
    if(outside)memledger_add("water_bed_outside",outside,MEMLEDGER_COUNT);
    held(-book);
}

/* ---------- water_bed.h ---------- */

/* Enhanced water supplies its own fogged virtual slope. There are no generated
   banks, node maps, material lookup textures, or extra normal/depth meshes.
   Only authored native falls retain their original two-triangle floor. */
bool water_bed_draw(bool normalPass)
{
    if(!water_fx_wanted() || !water_plane_on() || !water_prog_get())return false;
    if(normalPass)return true;
    const auto& cells=water_cells();
    const GLuint dirt=g_pack.seabedTex>=0 && g_pack.seabedTex<(int)g_pack.tex.size()?g_pack.tex[g_pack.seabedTex].gl:0;
    GLint prior=0;glGetIntegerv(GL_CURRENT_PROGRAM,&prior);
    glPushAttrib(GL_ENABLE_BIT|GL_TEXTURE_BIT|GL_DEPTH_BUFFER_BIT|GL_COLOR_BUFFER_BIT|GL_CURRENT_BIT|GL_POLYGON_BIT);
    glDisable(GL_ALPHA_TEST);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDepthMask(GL_TRUE);
    static const int dx[6]={0,0,1,1,0,1},dz[6]={0,1,0,0,1,1};
    if(const char* path=getenv("OPENCNC3D_WATER_PLANE_DUMP"))if(*path)if(FILE* f=fopen(path,"wb")) {
        const unsigned dims[2]={(unsigned)g_gridW,(unsigned)g_gridH};fwrite("C3DPLN1",1,8,f);fwrite(dims,4,2,f);
        fwrite(g_waterPlane.surf.data(),4,g_waterPlane.surf.size(),f);
        for(int z=0;z<g_gridH;z++)for(int x=0;x<g_gridW;x++){const int body=water_plane_render_body(x,z);fwrite(&body,4,1,f);}fclose(f);
    }
    if(const char* path=getenv("OPENCNC3D_WATER_BED_DUMP"))if(*path)if(FILE* f=fopen(path,"wb")) {
        const unsigned n=0;fwrite("C3DBED1",1,8,f);fwrite(&n,4,1,f);fclose(f);
    }
    if(!normalPass) {
        // Authored falls and unsupported border bodies retain native geometry.
        // Replacing the planar floor must not remove their original opaque bed.
        const bool ra=water_src_ra(),painted=!ra && (!strcmp(g_pack.theater,"WINTER") || !strcmp(g_pack.theater,"SNOW")) && water_painted_cut_td() && water_td_painting();
        const GLuint floor=ra?water_atlas(water_atlas_index()).gl:painted?g_waterTdPainting.base:dirt;
        if(floor) {
            fx_glUseProgram(0);
            for(int unit=4;unit>0;unit--){glActiveTexture(GL_TEXTURE0+unit);glDisable(GL_TEXTURE_2D);}
            glActiveTexture(GL_TEXTURE0);glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,floor);
            glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
            const float repeats=painted?water_base_repeats():1.0f;
            const bool oneSun=fx_unified_lighting() || (g_fxActive && g_fx.sun_lambert && g_fx.terrain_normals);
            // THE FLOOR IS A BACKGROUND, never a coplanar competitor to the ground drawn
            // over it. Under the geometric rock relief a falls cell's ground is the
            // subdivided surface, and wherever that surface's relief is zero it lies in
            // the very plane of these two triangles: a different tessellation of one
            // plane, so the depth test picked between them pixel by pixel and the pale
            // gravel showed on the falls' rock in striped patches that crawled as the
            // camera moved. Pushed back by the same bias the cartridge path's floor
            // takes against that surface (draw_seabed), it loses every tie, and still
            // shows wherever the ground is cut away to let it.
            const bool lowerBed=terrain_surface_bed_bias();
            if(lowerBed){glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(1.0f,2.0f);}
            glBegin(GL_TRIANGLES);
            for(const auto& c:cells)if(cell_shown(c.x,c.y) && cell_in_view(c.x,c.y) && !water_plane_covers(c) && water_cell_wet(c)) {
                for(int k=0;k<6;k++) {
                    const int x=c.x+dx[k],z=c.y+dz[k];
                    const float gain=(ra||painted)?(oneSun?160.0f/255.0f:terrain_shade(x,z)):1.0f;
                    const float light=gain*shroud_corner_vis(x,z);glColor3f(light,light,light);
                    glTexCoord2f(ra?c.u0+(c.u1-c.u0)*dx[k]:x*repeats,ra?c.v0+(c.v1-c.v0)*dz[k]:z*repeats);
                    glVertex3f((float)x,water_plane_floor_y(c,x,z),(float)z);
                }
            }
            glEnd();
        }
    }
    fx_glUseProgram((GLuint)prior);glPopAttrib();glActiveTexture(GL_TEXTURE0);return true;
}

/* ---------- water_shore_frame_cache.h ---------- */

bool g_shoreFrameValid=false;
unsigned long long g_shoreFrameOffers=0,g_shoreFrameHits=0,g_shoreFrameVerified=0,g_shoreFrameBad=0,g_shoreFrameFallbacks=0;

int shore_frame_mode()
{
    static const int mode=[](){const char* p=getenv("OPENCNC3D_SHORE_FRAME_CACHE");if(p)return !strcmp(p,"0")?0:!strcmp(p,"verify")?2:1;
#ifdef _WIN32
        return 1;
#else
        return 0;
#endif
}();
    return mode;
}

bool shore_frame_inputs(std::vector<ShoreFrameInput>& inputs,bool painted,bool ra,bool oneSun,bool forceFine)
{
    const size_t cap=2u*1024u*1024u;
    float ratio[2]={0,0};
    if(painted){const auto& at=water_atlas(water_atlas_index());ratio[0]=ra?1.f:(float)at.uw/at.w;ratio[1]=ra?1.f:(float)at.uh/at.h;}
    if(!mesh_perf_switch("OPENCNC3D_SHORE_FRAME_ALLOC_OK"))return false;
    try {
        inputs.reserve(std::min(water_cells().size(),cap/sizeof(ShoreFrameInput)));
        if(inputs.capacity()>cap/sizeof(ShoreFrameInput))return false;
        for(const auto& c:water_cells()) {
            if(c.x<0||c.y<0||c.x>=g_gridW||c.y>=g_gridH)continue;
            if(!g_waterCoastCell[(size_t)c.y*g_gridW+c.x]||!cell_shown(c.x,c.y)||!cell_in_view(c.x,c.y))continue;
            if(inputs.size()>=cap/sizeof(ShoreFrameInput))return false;
            ShoreFrameInput row={};row.x=c.x;row.z=c.y;row.painted=painted;
            row.uv[0]=c.u0;row.uv[1]=c.u1;row.uv[2]=c.v0;row.uv[3]=c.v1;
            row.ratio[0]=ratio[0];row.ratio[1]=ratio[1];
            const int cx[4]={c.x,c.x+1,c.x,c.x+1},cz[4]={c.y,c.y,c.y+1,c.y+1};float tint[3];
            for(int k=0;k<4;k++)water_terrain_corner(cx[k],cz[k],false,oneSun,&row.light[k],&row.visible[k],tint);
            water_shore_node(c.x,c.y,0,0);
            row.coarse=!forceFine&&g_waterShoreLastCell->coarse&&water_shore_linear_weights(row.light)&&water_shore_linear_weights(row.visible);
            inputs.push_back(row);
            if(inputs.capacity()>cap/sizeof(ShoreFrameInput))return false;
        }
        return true;
    }catch(const std::bad_alloc&){return false;}
}

void shore_frame_remember(std::vector<ShoreFrameInput>& inputs)
{
    const float* data=NULL;size_t count=0;GLuint vbo=0;
    if(!water_array_snapshot(0,data,count,vbo,false)||count!=g_waterArrayN
        ||(count&&memcmp(data,g_waterArray.data(),count*sizeof(float)))){g_shoreFrameFallbacks++;return;}
    try{g_shoreFrameGeometry=g_waterShoreCacheKey;g_shoreFrameInputs.swap(inputs);g_shoreFrameValid=true;}
    catch(const std::bad_alloc&){g_shoreFrameValid=false;g_shoreFrameFallbacks++;}
}

/* ---------- water_static_tile.h ---------- */

/* The Water checkbox disables surface effects, not material continuity. Its
   Enhanced fallback uses one bank's open-water painting in every wet icon.
   This is CPU atlas work at load time; no extra draw, geometry or frame cost. */
std::vector<unsigned char> water_static_tile(const std::vector<unsigned char>& rgb,int side,int cell)
{
    if(side<2||cell<4||rgb.size()!=(size_t)side*side*3)return {};
    std::vector<unsigned char> tile((size_t)cell*cell*3);
    for(int y=0;y<cell;y++)for(int x=0;x<cell;x++) {
        const int sx=std::min(side-1,(int)((x+.5f)*side/cell)),sy=std::min(side-1,(int)((y+.5f)*side/cell));
        memcpy(&tile[((size_t)y*cell+x)*3],&rgb[((size_t)sy*side+sx)*3],3);
    }
    // Opposite edge bands share RGB. A C2 weight retains source grain inside
    // the tile; every placement has the same scale and an identical shared edge.
    const int rim=std::max(2,cell/12);
    for(int y=0;y<cell;y++)for(int x=0;x<rim;x++)for(int c=0;c<3;c++) {
        const size_t a=((size_t)y*cell+x)*3+c,b=((size_t)y*cell+cell-1-x)*3+c;
        const float t=(float)x/(rim-1),k=1-t*t*t*(t*(t*6-15)+10),mean=.5f*(tile[a]+tile[b]);
        const unsigned char av=tile[a],bv=tile[b];tile[a]=(unsigned char)(av*(1-k)+mean*k+.5f);tile[b]=(unsigned char)(bv*(1-k)+mean*k+.5f);
    }
    for(int y=0;y<rim;y++)for(int x=0;x<cell;x++)for(int c=0;c<3;c++) {
        const size_t a=((size_t)y*cell+x)*3+c,b=((size_t)(cell-1-y)*cell+x)*3+c;
        const float t=(float)y/(rim-1),k=1-t*t*t*(t*(t*6-15)+10),mean=.5f*(tile[a]+tile[b]);
        const unsigned char av=tile[a],bv=tile[b];tile[a]=(unsigned char)(av*(1-k)+mean*k+.5f);tile[b]=(unsigned char)(bv*(1-k)+mean*k+.5f);
    }
    return tile;
}

void water_static_composite(unsigned char* rgba,int cell,size_t row,
        const std::vector<unsigned char>& tile,const unsigned char* land,size_t landRow,int landStep)
{
    if(tile.size()!=(size_t)cell*cell*3)return;
    for(int y=0;y<cell;y++)for(int x=0;x<cell;x++) {
        unsigned char* p=rgba+(size_t)y*row+x*4;const int a=land[(size_t)y*landRow+x*landStep];
        for(int c=0;c<3;c++)p[c]=(unsigned char)((p[c]*a+tile[((size_t)y*cell+x)*3+c]*(255-a)+127)/255);
    }
}

/* ---------- water_static_material.h ---------- */

std::vector<unsigned char> water_static_td_tile(int cell)
{
    const char* file=water_td_painting_file();if(!file)file="waterbase_RA_TEMPERAT.pack";
    const char* overridePath=getenv("OPENCNC3D_WATERBASE");
    if(overridePath && (!strcmp(overridePath,"off")||!strcmp(overridePath,"none")))return {};
    const char* roots[]={"","game/","../game/","../"};
    for(const char* root:roots) {
        const std::string path=overridePath&&*overridePath?overridePath:std::string(root)+file;FILE* f=fopen(path.c_str(),"rb");if(!f)continue;
        std::vector<unsigned char> d(16+288*288*3);const size_t n=fread(d.data(),1,d.size(),f);const bool exact=n==d.size()&&fgetc(f)==EOF;fclose(f);
        if(!exact||memcmp(d.data(),"C3DWATR\0",8)||rt_le32(d.data()+8)!=1||rt_le32(d.data()+12)!=288)return {};
        return water_static_tile(std::vector<unsigned char>(d.begin()+16,d.end()),288,cell);
    }
    return {};
}

void water_static_atlas_prepare(RtAtlas& a)
{
    const int cell=144,pitch=156,gutter=6;if(a.uw!=TT_COLS*pitch)return;const auto tile=water_static_td_tile(cell);if(tile.empty())return;
    int count=0;const TtSlot* table=tt_table(g_pack.theater,&count);size_t painted=0;
    auto paint=[&](int atlasSlot,int tid,int icon,int var) {
        const int x0=(atlasSlot%TT_COLS)*pitch+gutter,y0=(atlasSlot/TT_COLS)*pitch+gutter;
        if(x0+cell>a.w||y0+cell>a.h)return;
        if(!coast_mask_tile_wet(tid,icon,var))return;
        std::vector<unsigned char> mask((size_t)cell*cell*4,255);
        if(!coast_mask_apply(mask.data(),cell,cell,cell*4,tid,NULL,icon,var))return;
        water_static_composite(a.rgba+((size_t)y0*a.w+x0)*4,cell,(size_t)a.w*4,tile,mask.data()+3,cell*4,4);
        // Reproduce only this icon's edge, including its original alpha.
        for(int y=-gutter;y<cell+gutter;y++)for(int x=-gutter;x<cell+gutter;x++)if(x<0||y<0||x>=cell||y>=cell)
            memcpy(a.rgba+((size_t)(y0+y)*a.w+x0+x)*4,a.rgba+((size_t)(y0+std::max(0,std::min(cell-1,y)))*a.w+x0+std::max(0,std::min(cell-1,x)))*4,4);
        painted++;
    };
    for(int i=0;i<count;i++)paint(table[i].slot,table[i].tmpl,table[i].icon,0);
    for(int i=0;i<a.nvar;i++){const int* v=a.var+(size_t)i*RT_VAR_INTS;for(int j=0;j<count;j++)if(table[j].slot==v[0]){paint(v[4],table[j].tmpl,table[j].icon,v[1]);break;}}
    fprintf(stderr,"WATER|static-material|td|theater=%s|cells=%zu|same-bank=1|land-alpha-unchanged=1\n",g_pack.theater,painted);
}

void water_static_seam_alpha(int tid,int icon,int var,int side,unsigned char* rgba,int cell,int margin)
{
    if(!coast_mask_tile_wet(tid,icon,var))return;
    std::vector<unsigned char> mask((size_t)cell*cell*4,255);
    if(!coast_mask_apply(mask.data(),cell,cell,cell*4,tid,NULL,icon,var))return;
    for(int y=0;y<(side?margin:cell);y++)for(int x=0;x<(side?cell:margin);x++) {
        const int sx=side?x:0,sy=side?0:y;unsigned char& a=rgba[((size_t)y*(side?cell:margin)+x)*4+3];
        a=(unsigned char)((a*mask[((size_t)sy*cell+sx)*4+3]+127)/255);
    }
}

/* ---------- water_plane_render.h ---------- */

GLuint g_waterPlaneNormalProgram = 0;
bool g_waterPlaneNormalTried = false;
FxRT g_waterOpaqueLand;
WaterOpaqueLandKey g_waterOpaqueLandKey;
bool g_waterOpaqueLandKeyValid = false;

WaterOpaqueLandKey water_opaque_land_key(void)
{
    WaterOpaqueLandKey key; memset(&key, 0, sizeof key);
    key.frame = g_drawFrameSerial; key.ground = g_groundGen;
    key.holes = g_cellHolesGen; key.pad = g_padEpoch;
    key.surface = terrain_surface_generation(); key.plane = water_plane_epoch();
    key.details = desert_detail_state();
    key.sceneFbo = g_fxScene.fbo; key.sceneTex = g_fxScene.tex; key.sceneDepth = g_fxScene.depth;
    key.sceneW = g_fxScene.w; key.sceneH = g_fxScene.h;
    key.maskFbo = g_waterOpaqueLand.fbo; key.maskTex = g_waterOpaqueLand.tex;
    key.maskW = g_waterOpaqueLand.w; key.maskH = g_waterOpaqueLand.h;
    key.terrainAtlas = g_terrainSurfaceAtlas;
    key.ra = water_src_ra() ? 1 : 0;
    if (key.ra) {
        key.sourceAtlas = g_waterRa.sheet.gl; key.sheetKey = g_waterRa.sheetKey;
        key.sheetW = g_waterRa.sheet.w; key.sheetH = g_waterRa.sheet.h;
        key.sheetUW = g_waterRa.sheet.uw; key.sheetUH = g_waterRa.sheet.uh;
    } else {
        const PackTex& atlas = g_pack.tex[terrain_atlas_index()];
        key.sourceAtlas = atlas.gl;
        key.sheetW = atlas.w; key.sheetH = atlas.h; key.sheetUW = atlas.uw; key.sheetUH = atlas.uh;
    }
    key.softAtlas = g_waterSoftTex;
    key.gridW = g_gridW; key.gridH = g_gridH;
    key.rect[0] = g_mapX; key.rect[1] = g_mapY; key.rect[2] = g_mapW; key.rect[3] = g_mapH;
    key.margin = g_terrainMargin; key.clip = g_clip_to_map ? 1 : 0;
    key.cullOn = g_cullOn ? 1 : 0; key.cullValid = g_cullValid ? 1 : 0;
    key.cull[0] = g_cullX0; key.cull[1] = g_cullX1; key.cull[2] = g_cullZ0; key.cull[3] = g_cullZ1;
    key.texset = fx_texset_get(); key.bilinear = g_fx.bilinear;
    key.active = g_fxActive; key.water = g_fx.water_fx; key.relief = g_fx.terrain_relief;
    key.experimentalRelief = g_fx.experimental_relief; key.experimentalTextures = g_fx.experimental_textures;
    key.unified = fx_unified_lighting() ? 1 : 0;
    key.base = g_terrainBase; key.reliefHeight = g_fx.terrain_relief_height;
    memcpy(key.scene, g_pack.scen, sizeof key.scene);
    memcpy(key.capturedVP, g_fxVP, sizeof key.capturedVP);
    GLfloat modelView[16], projection[16];
    glGetFloatv(GL_MODELVIEW_MATRIX, modelView); glGetFloatv(GL_PROJECTION_MATRIX, projection);
    fx_mat_mul(projection, modelView, key.currentVP);
    glGetIntegerv(GL_VIEWPORT, key.viewport);
    return key;
}

/* Read the actual stored GPU mask on both hits and rebuilds. Diagnostics retain
   their format and current output path without making a cache hit draw terrain. */
void water_opaque_land_dump(void)
{
    const char* path = getenv("OPENCNC3D_WATER_OPAQUE_DUMP");
    static bool seenFrame = false;
    static unsigned lastFrame = 0;
    const bool firstCall = !seenFrame || lastFrame != g_drawFrameSerial;
    seenFrame = true; lastFrame = g_drawFrameSerial;
    const char* earlyPath = firstCall ? getenv("OPENCNC3D_WATER_OPAQUE_DUMP_EARLY") : NULL;
    if ((!path && !earlyPath) || !g_waterOpaqueLand.tex) return;
    std::vector<unsigned char> pixels((size_t)g_waterOpaqueLand.w * g_waterOpaqueLand.h * 4);
    glPushAttrib(GL_TEXTURE_BIT); glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_waterOpaqueLand.tex);
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    glPixelStorei(GL_PACK_ALIGNMENT, 1); glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glPixelStorei(GL_PACK_SKIP_ROWS, 0); glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glPopClientAttrib(); glPopAttrib();
    const char* paths[2] = {path, earlyPath};
    for (int i = 0; i < 2; ++i) if (paths[i]) {
        FILE* file = fopen(paths[i], "wb");
        if (file) {
            const unsigned header[3] = {1u, (unsigned)g_waterOpaqueLand.w, (unsigned)g_waterOpaqueLand.h};
            fwrite("C3DOPAQ1", 1, 8, file); fwrite(header, sizeof(unsigned), 3, file);
            fwrite(pixels.data(), 1, pixels.size(), file); fclose(file);
        }
    }
}

/* A separate colour attachment records the production opaque-land prepass at
   the land's own projected height. The scene depth is borrowed, never sampled
   or written. Colour and normals share one mask only within the same rendered
   frame and exact camera/viewport/source/target identity. */
bool water_opaque_land_mask(void)
{
    if (!g_fxScene.depth || g_fxScene.w < 1 || g_fxScene.h < 1) {
        g_waterOpaqueLandKeyValid = false; return false;
    }
    const char* cacheSwitch = getenv("OPENCNC3D_WATER_OPAQUE_CACHE");
    const char* cacheDisable = getenv("OPENCNC3D_WATER_OPAQUE_CACHE_DISABLE");
    const bool cacheOn = !(cacheSwitch && !strcmp(cacheSwitch, "0"))
        && !(cacheDisable && !strcmp(cacheDisable, "1"));
    const WaterOpaqueLandKey key = water_opaque_land_key();
    if (water_opaque_land_can_reuse(key, cacheOn)) {
        water_opaque_land_dump();
        if (getenv("OPENCNC3D_WATER_OPAQUE_CACHE_AUDIT"))
            fprintf(stderr, "WATER|opaque-cache|frame=%u|reuse=1\n", key.frame);
        return true;
    }
    g_waterOpaqueLandKeyValid = false;
    GLint framebuffer = 0, program = 0, matrixMode = 0, viewport[4];
    glGetIntegerv(0x8CA6 /* GL_FRAMEBUFFER_BINDING */, &framebuffer);
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    glGetIntegerv(GL_MATRIX_MODE, &matrixMode);
    glGetIntegerv(GL_VIEWPORT, viewport);
    glPushAttrib(GL_ENABLE_BIT | GL_TEXTURE_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT
                 | GL_COLOR_BUFFER_BIT | GL_PIXEL_MODE_BIT | GL_VIEWPORT_BIT
                 | GL_SCISSOR_BIT | GL_POLYGON_BIT);
    glMatrixMode(GL_PROJECTION); glPushMatrix();
    glMatrixMode(GL_MODELVIEW); glPushMatrix();
    glActiveTexture(GL_TEXTURE0);
    if (g_waterOpaqueLand.w != g_fxScene.w || g_waterOpaqueLand.h != g_fxScene.h)
        fx_rt_free(&g_waterOpaqueLand);
    if (!g_waterOpaqueLand.fbo) {
        g_waterOpaqueLand.w = g_fxScene.w; g_waterOpaqueLand.h = g_fxScene.h;
        fx_glGenFramebuffers(1, &g_waterOpaqueLand.fbo);
        glGenTextures(1, &g_waterOpaqueLand.tex);
        glBindTexture(GL_TEXTURE_2D, g_waterOpaqueLand.tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, g_waterOpaqueLand.w,
                     g_waterOpaqueLand.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    }
    fx_glBindFramebuffer(GL_FRAMEBUFFER, g_waterOpaqueLand.fbo);
    fx_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                              g_waterOpaqueLand.tex, 0);
    fx_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                              g_fxScene.depth, 0);
    glDrawBuffer(GL_COLOR_ATTACHMENT0); glReadBuffer(GL_COLOR_ATTACHMENT0);
    const bool complete = fx_glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (complete) {
        /* Match the caller's viewport/matrices exactly, including editor offsets.
           Clearing colour only cannot disturb the borrowed scene depth. */
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
        glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE);
        glDisable(GL_BLEND); glDisable(GL_LIGHTING);
        /* Same small bias as the normal pass: exact visible terrain must survive
           the fixed-pipeline/VP rounding, without changing its stored depth. */
        glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-1.0f, -2.0f);
        fx_glUseProgram(0);
        water_opaque_land_draw();
    }
    /* Detach before sampling this colour texture from the normal framebuffer. */
    fx_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
    fx_glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)framebuffer);
    glMatrixMode(GL_MODELVIEW); glPopMatrix();
    glMatrixMode(GL_PROJECTION); glPopMatrix(); glMatrixMode((GLenum)matrixMode);
    fx_glUseProgram((GLuint)program);
    glPopAttrib();
    if (!complete) {
        fx_rt_free(&g_waterOpaqueLand);
        fprintf(stderr, "WATER|opaque-mask|incomplete; planar normals skipped\n");
    } else {
        /* Lazy terrain preparation may have advanced a source epoch while the
           mask was drawn. Commit the identity actually rendered, after all GL
           state is restored, including newly allocated target names. */
        g_waterOpaqueLandKey = water_opaque_land_key();
        g_waterOpaqueLandKeyValid = cacheOn;
        water_opaque_land_dump();
        if (getenv("OPENCNC3D_WATER_OPAQUE_CACHE_AUDIT"))
            fprintf(stderr, "WATER|opaque-cache|frame=%u|reuse=0\n", key.frame);
    }
    return complete;
}

GLuint water_plane_normal_program(void)
{
    if (g_waterPlaneNormalTried) return g_waterPlaneNormalProgram;
    g_waterPlaneNormalTried = true;
    static const char* vs =
        "#version 120\n"
        "void main(){gl_Position=gl_ModelViewProjectionMatrix*gl_Vertex;}\n";
    static const char* fs =
        "#version 120\n"
        "uniform sampler2D uOpaqueLand; uniform vec2 uOpaqueInvSize;\n"
        "void main(){vec2 p=(floor(gl_FragCoord.xy)+0.5)*uOpaqueInvSize;"
        "if(texture2D(uOpaqueLand,p).a>0.5)discard;"
        "gl_FragColor=vec4(0.5,1.0,0.5,0.28);}\n";
    g_waterPlaneNormalProgram = water_link(vs, fs, "planar water normal");
    return g_waterPlaneNormalProgram;
}

/* Called after terrain/physical-bank normals and before object normals.  The
   caller owns the normal target and scene-depth attachment.  Use the exact
   plane coverage as the water colour pass, with actual screen-space opaque land
   ownership taking priority even when a dry cliff lies below a nearby plane.
   Partial-alpha projected bank feathers do not own depth and remain water.
   Object normals drawn afterward still take priority. */
void water_plane_draw_normals(void)
{
    if (!water_fx_wanted() || !water_plane_on()) return;
    const GLuint program = water_plane_normal_program();
    if (!program) return;
    if (!water_opaque_land_mask()) return;
    GLint oldProgram = 0; glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
    glPushAttrib(GL_ENABLE_BIT | GL_TEXTURE_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, g_waterOpaqueLand.tex);
    glDisable(GL_ALPHA_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glDisable(GL_LIGHTING);
    glDisable(GL_POLYGON_OFFSET_FILL);
    // The bed now lies at physical depth. Post lighting/fog must reconstruct
    // the visible water surface rather than that distant opaque floor.
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE);
    fx_glUseProgram(program);
    fx_set1i(program, "uOpaqueLand", 0);
    fx_set2f(program, "uOpaqueInvSize", 1.0f / g_waterOpaqueLand.w, 1.0f / g_waterOpaqueLand.h);
    const std::vector<PackCell>& cells = water_cells();
    static const int dx[6] = {0,0,1,1,0,1}, dz[6] = {0,1,0,0,1,1};
    /* THE WATER SURFACE IS WORLD, NOT AN OVERLAY. The light pass marks as an overlay
       every pixel whose depth came nearer after the copy taken before the health bars
       (fx_overlay_depth_keep, fx_overlay_stamp), and lights it from the depth's own
       slope with no class. This pass writes the water surface's depth after that copy,
       so every river and lake pixel was marked: the water lost its own flat lighting and
       was lit as the native corners slope. Where a narrow river's corners rise to its
       banks the surface is a V, and the sun lit its two faces differently along the
       crease, a hard straight line down the middle of the river (the river above the
       Temperate waterfalls showed it worst). The same triangles go into the copy too,
       with no colour, so the stamp sees no change there, while a health bar in front of
       the water is still nearer than both and is still marked. */
    const bool intoKept = g_fxInGroundNormals && g_fxOvDepthOk && g_fxOvDepth && g_fxScene.depth;
    for (int pass = 0; pass < (intoKept ? 2 : 1); ++pass) {
        if (pass == 1) {
            fx_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g_fxOvDepth, 0);
            glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        }
        glBegin(GL_TRIANGLES);
        for (size_t i = 0; i < cells.size(); ++i) {
            const PackCell& c = cells[i];
            /* on screen first: whether a cell is wet is a search of the tile table */
            if (!cell_shown(c.x, c.y) || !cell_in_view(c.x, c.y) || (!water_plane_covers(c) && !water_cell_wet(c))) continue;
            for (int k = 0; k < 6; ++k) {
                const int x = c.x + dx[k], z = c.y + dz[k];
                glVertex3f((float)x, water_plane_cell_y(c, x, z), (float)z);
            }
        }
        glEnd();
        if (pass == 1) {
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            fx_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g_fxScene.depth, 0);
        }
    }
    fx_glUseProgram((GLuint)oldProgram);
    glPopAttrib();
}

/* ---------- water_array_cache.h ---------- */

size_t g_waterArrayCacheBytes=0;
unsigned long long g_waterArrayCacheOffers=0,g_waterArrayCacheHits=0;
unsigned long long g_waterArrayCacheVerified=0,g_waterArrayCacheBad=0,g_waterArrayCacheFallbacks=0;

int water_array_cache_mode()
{
    static const int mode=[](){
        const char* p=getenv("OPENCNC3D_WATER_ARRAY_CACHE");
        if(p)return !strcmp(p,"0")?0:!strcmp(p,"verify")?2:1;
#ifdef _WIN32
        return 1; /* Native CPU-bound gain; Mac keeps its measured path. */
#else
        return 0;
#endif
    }();
    return mode;
}

GLuint water_array_cached_vbo(int slot,const float* data,size_t count)
{
    const int mode=water_array_cache_mode();
    if(!mode || g_editOn || slot<0 || slot>=2 || !count)return 0;
    g_waterArrayCacheOffers++;
    if(!mesh_perf_switch("OPENCNC3D_WATER_ARRAY_LOAD_OK")){g_waterArrayCacheFallbacks++;return 0;}
    auto& entry=g_waterArrayCache[slot];
    const size_t cap=mesh_perf_switch("OPENCNC3D_WATER_ARRAY_BUDGET_FULL")?16u*1024u*1024u:256u;
    const size_t oldBytes=entry.data.capacity()*sizeof(float);
    if(count>cap/sizeof(float) || g_waterArrayCacheBytes-oldBytes>cap-count*sizeof(float)) {
        g_waterArrayCacheFallbacks++;return 0;
    }
    if(entry.vbo && entry.data.size()==count && !memcmp(data,entry.data.data(),count*sizeof(float))) {
        if(mode==2) {
            try {
                std::vector<float> actual(count);
                g_waterArrayCacheVerified++;
                if(!mesh_buffer_read(entry.vbo,count*sizeof(float),actual.data())
                    || memcmp(data,actual.data(),count*sizeof(float)))g_waterArrayCacheBad++;
            } catch(const std::bad_alloc&) {g_waterArrayCacheBad++;}
            return 0; /* Diagnostic image retains the original client-array draw. */
        }
        g_waterArrayCacheHits++;return entry.vbo;
    }
    if(!mesh_perf_switch("OPENCNC3D_WATER_ARRAY_ALLOC_OK")){g_waterArrayCacheFallbacks++;return 0;}
    try {
        std::vector<float> next(data,data+count);
        const size_t bytes=next.capacity()*sizeof(float);
        if(bytes>cap || g_waterArrayCacheBytes-oldBytes>cap-bytes){g_waterArrayCacheFallbacks++;return 0;}
        const GLuint bound=gls_array_binding();
        if(entry.vbo && bound==entry.vbo){g_waterArrayCacheFallbacks++;return 0;}
        GLuint nextVbo=0;gr_glGenBuffers(1,&nextVbo);
        bool ready=nextVbo && mesh_perf_switch("OPENCNC3D_WATER_ARRAY_STORE_OK");
        if(ready) {
            /* A new name has no old store that an allocation failure could
               silently leave behind with the same size and stale contents. */
            gr_glBindBuffer(GL_ARRAY_BUFFER,nextVbo);
            gr_glBufferData(GL_ARRAY_BUFFER,(FxGLsizeiptr)(count*sizeof(float)),data,GL_STATIC_DRAW);
            GLint got=-1;gr_glGetBufferParameteriv(GL_ARRAY_BUFFER,GL_BUFFER_SIZE,&got);
            ready=got>=0 && (size_t)got==count*sizeof(float)
                && mesh_perf_switch("OPENCNC3D_WATER_ARRAY_CHECK_OK");
        }
        gr_glBindBuffer(GL_ARRAY_BUFFER,bound);
        if(!ready) {if(nextVbo)gr_glDeleteBuffers(1,&nextVbo);g_waterArrayCacheFallbacks++;return 0;}
        if(entry.vbo)gr_glDeleteBuffers(1,&entry.vbo);
        entry.vbo=nextVbo;
        entry.data.swap(next);g_waterArrayCacheBytes=g_waterArrayCacheBytes-oldBytes+bytes;
        return mode==2?0:entry.vbo;
    } catch(const std::bad_alloc&) {g_waterArrayCacheFallbacks++;return 0;}
}
