/* eyes_pick.cpp -- what is under the pointer.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- pick_projection.h ---------- */

const PickProjectionFrame* g_pickProjection=NULL;
unsigned long long g_pickProjectionScopes=0,g_pickProjectionReused=0,
    g_pickProjectionPoints=0,g_pickProjectionChecks=0,g_pickProjectionBad=0;

bool pick_projection_point(const PickProjectionFrame& F,float wx,float wy,float wz,float* col,float* row) {
    const double ax0=(double)wx-F.x,ay=(double)wy-F.y,az0=(double)wz-F.z;
    const double xe=ax0*F.cy+az0*F.sy,az=-ax0*F.sy+az0*F.cy;
    const double ye=ay*F.cp-az*F.sp;
    double depth=F.distance-ay*F.sp-az*F.cp;
    const bool front=depth>1.0e-3;if(!front)depth=1.0e-3;
    *col=(float)((double)F.width*0.5*(1.0+xe*F.f/(F.aspect*depth)));
    *row=(float)((double)F.height*0.5*(1.0-ye*F.f/depth));return front;
}

bool project_point(float wx,float wy,float wz,int fbw,int fbh,float* col,float* row) {
    const PickProjectionFrame* F=g_pickProjection;
    if(!F||g_fx.dos_classic||g_camMode!=CAM_N64||F->width!=fbw||F->height!=fbh)
        return project_point_original(wx,wy,wz,fbw,fbh,col,row);
    ++g_pickProjectionPoints;
    if(pick_projection_mode()==1)return pick_projection_point(*F,wx,wy,wz,col,row);
    float c,r,oldc,oldr;const bool now=pick_projection_point(*F,wx,wy,wz,&c,&r);
    const bool old=project_point_original(wx,wy,wz,fbw,fbh,&oldc,&oldr);
    ++g_pickProjectionChecks;
    if(old!=now||memcmp(&c,&oldc,sizeof c)||memcmp(&r,&oldr,sizeof r)) {
        ++g_pickProjectionBad;
        if(g_pickProjectionBad<8)fprintf(stderr,"PICKPROJECTION|mismatch|world=%.9g,%.9g,%.9g|old=%.9g,%.9g|new=%.9g,%.9g\n",wx,wy,wz,oldc,oldr,c,r);
    }
    *col=oldc;*row=oldr;return old;
}

/* ---------- cnc_eyes.cpp ---------- */

float cloak_alpha(const SimObject& o)
{
    if (o.cloak == 0)                       /* UNCLOAKED, the overwhelming majority */
        return 1.0f;
    const float d = cloak_depth(o);
    /* Ours: solid to the ghost's share and back, never below it. */
    if (cloak_ours(o))
        return 1.0f - d * (1.0f - (cloak_rally_ghost(o) ? CLOAK_RALLY_ALPHA : CLOAK_OURS_ALPHA));
    /* Anybody else's: the ladder, and not drawn at all once cloaked. */
    return o.cloak == 2 ? CLOAK_HIDDEN : 1.0f - d;
}

/* A CLOAKING VEHICLE'S LAMPS CLOAK WITH IT. The lamps of a remastered vehicle (evhc_mod.h)
   are drawn by passes of their own: the light each casts on the ground and on its
   neighbours, the glowing disc over each lens, and the lens marked self-lit for the light
   pass. Left at full strength they stayed on a cloaked vehicle: a fully cloaked jeep of
   the player's was a dark ghost with two white headlamps and a pair of bright pools in
   front of it, and the shimmer broke the lamps into white blocks. So each channel of a
   lamp is scaled by what the body shows: its share (cloak_alpha), times the darkening the
   player's own ghost wears (cloak_tint, toward the ghost's colour), times the constant
   share a Rally's own cloaked racer is blended at (rly_draw_ghosts). An enemy's fully
   cloaked vehicle is not visible, so its lamps are never gathered. Writes 1 for a
   vehicle that is not cloaking, and answers whether any channel is below it. */
bool cloak_light_share(const SimObject& o, float w[3])
{
    w[0] = w[1] = w[2] = 1.0f;
    if (o.cloak == 0) return false;
    float a = cloak_alpha(o);
    if (a < 0.0f) a = 0.0f;
    if (cloak_rally_ghost(o)) a *= 0.40f;
    const float t = cloak_tint(o);
    float gr, gg, gb;
    cloak_tint_toward(o, &gr, &gg, &gb);
    w[0] = a * (1.0f + (gr / 255.0f - 1.0f) * t);
    w[1] = a * (1.0f + (gg / 255.0f - 1.0f) * t);
    w[2] = a * (1.0f + (gb / 255.0f - 1.0f) * t);
    return w[0] < 0.999f || w[1] < 0.999f || w[2] < 0.999f;
}

int g_cloakGhosts = 0;
int g_cloakScreenDepth = 0;
bool g_vShowBuildings = true, g_vShowUnits = true, g_vShowInfantry = true;
bool g_vShowTerrainObj = true;

bool visible(const SimObject& o)
{
    /* All four default to ON and only the editor's view bar ever clears one, so this
       costs the game nothing and needs no g_editOn test -- which matters, because
       g_editOn is declared in edit_mod.h and that is included far below this. */
    switch (o.kind) {
        case K_BUILDING: if (!g_vShowBuildings)  return false; break;
        case K_UNIT:
        case K_VESSEL:
        case K_AIRCRAFT: if (!g_vShowUnits)      return false; break;
        case K_INFANTRY: if (!g_vShowInfantry)   return false; break;
        case K_TERRAIN:  if (!g_vShowTerrainObj) return false; break;
        default: break;
    }
    /* A fully cloaked unit that is not ours is not on screen, and not on the radar either,
       because the blip loop asks this same question. */
    if (cloak_alpha(o) == CLOAK_HIDDEN)
        return false;
    /* A GUN GAME STEALTH OR SMOKE: an enemy the engine says this viewer may not see is
       not drawn, not on the radar and not picked or named, because all three ask here.
       The owner still sees his own, drawn as a ghost (GunAbilityLook), and an enemy in the
       same smoke as this viewer's combatant is seen, as the engine sees it. */
    if (o.gahide)
        return false;
    /* IN LIMBO MEANS OFF THE MAP. ObjectClass::Limbo (object.cpp:1141) takes the object
       out of its display layer, unselects it and marks its cells up; the 1995 game draws
       nothing for such an object, so neither may we. It is still in the heap, so the
       dump still carries it -- a transport's passenger, a unit still inside a factory --
       and a reinforcement passenger's Coord is the constructor's 0xFFFFFFFF sentinel,
       cell 127,127. This test is also what stops a man who boards an APC from leaving a
       ghost standing at the cell he boarded from, which the map-rect clip below never
       caught because that cell is inside the map. Riders draw from g_riders instead,
       with limbo cleared on the copy. */
    if (o.limbo)
        return false;
    /* Unexplored means unseen -- but the console's test is the CONTINUOUS sampler, not
       a whole-cell flag. Shroud_Vis_At is bilinear over the corner field and the object
       dispatcher discards the node only when it returns EXACTLY zero (ROM 0x4CDE8); its
       neighbour probe deliberately returns 1 rather than 0 for a cell that merely
       touches something visible, so an object on the first row of deep shroud still
       draws, very dark, instead of popping out of existence at a cell boundary. With
       the per-vertex darkening in draw_mesh that is what makes a tree on the boundary
       read half-lit rather than blinking.
       --noobjshroud restores the old whole-cell cull for an A/B. */
    if (g_objShroud) {
        /* Test the RAW visibility, not the env term: env is clamped at SHROUD_SOFT_MAXA
           (the console's own 0xC8 ceiling), so it can never reach 1 and a cull written
           against it would never fire. */
        if (shroud_vis_at(o.ex, o.ez) <= 0.0f)
            return false;
    } else if (shroud_cell_hidden((int)o.ex, (int)o.ez)) {
        return false;
    }
    if (!g_clip_to_map)
        return true;
    return !(o.cx < g_mapX || o.cx >= g_mapX + g_mapW ||
             o.cy < g_mapY || o.cy >= g_mapY + g_mapH);
}

int cart_dimw_for_mesh(int mi)
{
    if (mi < 0 || mi >= (int)g_pack.mesh.size())
        return 0;
    std::map<int, int>::const_iterator it = g_cartDimw.find(mi);
    if (it != g_cartDimw.end())
        return it->second;
    float xs = 0.0f, zs = 0.0f;
    const std::vector<PackTri>& tris = g_pack.mesh[mi].tris;
    for (size_t i = 0; i < tris.size(); i++) {
        if (tris[i].mode == MODE_SHADOW)
            continue;
        for (int k = 0; k < 3; k++) {
            const float ax = fabsf(tris[i].v[k].x), az = fabsf(tris[i].v[k].z);
            if (ax > xs) xs = ax;
            if (az > zs) zs = az;
        }
    }
    const int a = (int)xs * 48 / 1000;
    const int b = (int)zs * 48 / 1000;
    int w = a > b ? a : b;
    if (w < 8) w = 8;
    g_cartDimw[mi] = w;
    return w;
}

float cart_zoff_for_mesh(int mi)
{
    if (mi < 0 || mi >= (int)g_pack.mesh.size())
        return 0.0f;
    std::map<int, float>::const_iterator it = g_cartZoff.find(mi);
    if (it != g_cartZoff.end())
        return it->second;
    float zs = 0.0f;
    const std::vector<PackTri>& tris = g_pack.mesh[mi].tris;
    for (size_t i = 0; i < tris.size(); i++) {
        if (tris[i].mode == MODE_SHADOW)
            continue;                      /* the same exclusion cart_dimw_for_mesh makes */
        for (int k = 0; k < 3; k++) {
            const float az = fabsf(tris[i].v[k].z);
            if (az > zs) zs = az;
        }
    }
    const float off = zs * MODEL_SCALE / 8.0f;
    g_cartZoff[mi] = off;
    return off;
}

WorldBox mesh_world_box_uncached(int mi, float cx, float cz, int face)
{
    WorldBox b;
    b.ok = false;
    b.x0 = b.z0 = b.y0 = 1e9f;
    b.x1 = b.z1 = b.y1 = -1e9f;
    if (mi < 0 || mi >= (int)g_pack.mesh.size())
        return b;
    float rs, rc;
    facing_rot(face, &rs, &rc);
    const float ground = terrain_y(cx, cz);   /* the drawn mesh lifts; so must the box */
    const std::vector<PackTri>& tris = g_pack.mesh[mi].tris;
    for (size_t i = 0; i < tris.size(); i++) {
        if (tris[i].mode == MODE_SHADOW)      /* the shadow blob is not the object */
            continue;
        for (int k = 0; k < 3; k++) {
            const PackVert& v = tris[i].v[k];
            const float x = cx + (v.x * rc + v.z * rs) * MODEL_SCALE;
            const float z = cz + (-v.x * rs + v.z * rc) * MODEL_SCALE;
            const float y = v.y * MODEL_SCALE + ground;
            if (x < b.x0) b.x0 = x;
            if (x > b.x1) b.x1 = x;
            if (z < b.z0) b.z0 = z;
            if (z > b.z1) b.z1 = z;
            if (y < b.y0) b.y0 = y;
            if (y > b.y1) b.y1 = y;
            b.ok = true;
        }
    }
    return b;
}

MeshPickBoundsEntry g_meshPickBoundsCache[4096];
int g_meshPickBoundsActive = -1;
unsigned g_meshPickBoundsGeneration = 0;
unsigned long long g_meshPickBoundsHits = 0, g_meshPickBoundsMisses = 0,
                          g_meshPickBoundsOff = 0, g_meshPickBoundsChecks = 0,
                          g_meshPickBoundsBad = 0;

size_t mesh_pick_bounds_slot(const MeshPickBoundsKey& key)
{
    uint64_t hash = 1469598103934665603ull;
    for (uint64_t value : key.value) hash = (hash ^ value) * 1099511628211ull;
    /* Mix upper float/pointer bits before selecting a power-of-two table slot. */
    hash ^= hash >> 33; hash *= 0xff51afd7ed558ccdull;
    hash ^= hash >> 33; hash *= 0xc4ceb9fe1a85ec53ull;
    hash ^= hash >> 33;
    return (size_t)(hash & 4095u);
}

bool mesh_pick_bounds_equal(const WorldBox& a, const WorldBox& b)
{
    return a.ok == b.ok
        && mesh_pick_bounds_float(a.x0) == mesh_pick_bounds_float(b.x0)
        && mesh_pick_bounds_float(a.x1) == mesh_pick_bounds_float(b.x1)
        && mesh_pick_bounds_float(a.z0) == mesh_pick_bounds_float(b.z0)
        && mesh_pick_bounds_float(a.z1) == mesh_pick_bounds_float(b.z1)
        && mesh_pick_bounds_float(a.y0) == mesh_pick_bounds_float(b.y0)
        && mesh_pick_bounds_float(a.y1) == mesh_pick_bounds_float(b.y1);
}

unsigned long long g_meshPickExtremaBuilds=0,g_meshPickExtremaHits=0,
    g_meshPickExtremaChecks=0,g_meshPickExtremaBad=0,g_meshPickExtremaFallbacks=0;

WorldBox mesh_world_box_extrema(int mi,float cx,float cz,int face) {
    const int mode=mesh_pick_extrema_mode();
    if(!mode)return mesh_world_box_uncached(mi,cx,cz,face);
    const auto fallback=[&](){++g_meshPickExtremaFallbacks;return mesh_world_box_uncached(mi,cx,cz,face);};
    if(mi<0||mi>=(int)g_pack.mesh.size()||!(MODEL_SCALE>0)||!std::isfinite(MODEL_SCALE)
       ||!std::isfinite(cx)||!std::isfinite(cz))return fallback();
    const PackMesh& mesh=g_pack.mesh[(size_t)mi];
    float rs,rc;facing_rot(face,&rs,&rc);
    const uint64_t key[8]={(uint64_t)(unsigned)mi,(uint64_t)(uintptr_t)mesh.tris.data(),
        (uint64_t)mesh.tris.size(),mesh.gpuPoseRevision,g_groundGen,
        mesh_pick_bounds_float(rs),mesh_pick_bounds_float(rc),mesh_pick_bounds_float(MODEL_SCALE)};
    uint64_t hash=1469598103934665603ull;
    for(uint64_t v:key)hash=(hash^v)*1099511628211ull;
    hash^=hash>>33;hash*=0xff51afd7ed558ccdull;hash^=hash>>33;
    MeshPickExtrema& e=g_meshPickExtrema[(size_t)hash&4095u];
    if(!e.valid||memcmp(e.key,key,sizeof key)) {
        memcpy(e.key,key,sizeof key);e.valid=true;e.supported=false;
        float lo[3]={},hi[3]={};bool first=true,bad=false;
        for(const PackTri& t:mesh.tris)if(t.mode!=MODE_SHADOW)for(const PackVert& v:t.v) {
            const float a[3]={v.x*rc+v.z*rs,v.y,-v.x*rs+v.z*rc};
            if(!std::isfinite(a[0])||!std::isfinite(a[1])||!std::isfinite(a[2]))bad=true;
            for(int k=0;k<3;++k) {
                if(first||a[k]<lo[k]){lo[k]=a[k];e.vertex[k*2]=v;}
                if(first||a[k]>hi[k]){hi[k]=a[k];e.vertex[k*2+1]=v;}
            }
            first=false;
        }
        e.supported=!first&&!bad;++g_meshPickExtremaBuilds;
    } else ++g_meshPickExtremaHits;
    if(!e.supported)return fallback();
    const float ground=terrain_y(cx,cz);
    WorldBox b; b.ok=true;
    b.x0=cx+(e.vertex[0].x*rc+e.vertex[0].z*rs)*MODEL_SCALE;
    b.x1=cx+(e.vertex[1].x*rc+e.vertex[1].z*rs)*MODEL_SCALE;
    b.y0=e.vertex[2].y*MODEL_SCALE+ground;
    b.y1=e.vertex[3].y*MODEL_SCALE+ground;
    b.z0=cz+(-e.vertex[4].x*rs+e.vertex[4].z*rc)*MODEL_SCALE;
    b.z1=cz+(-e.vertex[5].x*rs+e.vertex[5].z*rc)*MODEL_SCALE;
    const float values[]={b.x0,b.x1,b.y0,b.y1,b.z0,b.z1};
    for(float v:values)if(!std::isfinite(v)||v==0||fabsf(v)>=1e9f)return fallback();
    if(mode==2) {
        const WorldBox original=mesh_world_box_uncached(mi,cx,cz,face);
        ++g_meshPickExtremaChecks;
        if(!mesh_pick_bounds_equal(b,original)) {
            ++g_meshPickExtremaBad;
            fprintf(stderr,"MESHPICKEXTREMA|mismatch|mesh=%d|face=%d\n",mi,face);
            return original;
        }
    }
    return b;
}

WorldBox mesh_world_box(int mi, float cx, float cz, int face)
{
    if (!mesh_pick_bounds_enabled() || mi < 0 || mi >= (int)g_pack.mesh.size()) {
        ++g_meshPickBoundsOff;
        return mesh_world_box_uncached(mi,cx,cz,face);
    }
    if (g_meshPickBoundsGeneration != g_groundGen) {
        for (auto& entry : g_meshPickBoundsCache) entry.valid = false;
        g_meshPickBoundsGeneration = g_groundGen;
    }
    const PackMesh& mesh = g_pack.mesh[(size_t)mi];
    const float ground = terrain_y(cx,cz);
    const MeshPickBoundsKey key = {{(uint64_t)(unsigned)mi,(uint64_t)(unsigned)face,
        (uint64_t)(uintptr_t)mesh.tris.data(),(uint64_t)mesh.tris.size(),mesh.gpuPoseRevision,
        mesh_pick_bounds_float(cx),mesh_pick_bounds_float(cz),mesh_pick_bounds_float(ground),
        mesh_pick_bounds_float(MODEL_SCALE),g_groundGen}};
    MeshPickBoundsEntry& entry = g_meshPickBoundsCache[mesh_pick_bounds_slot(key)];
    if (entry.valid && !memcmp(&entry.key,&key,sizeof key)) {
        ++g_meshPickBoundsHits;
        if (mesh_pick_bounds_verify_enabled()) {
            ++g_meshPickBoundsChecks;
            const WorldBox reference = mesh_world_box_uncached(mi,cx,cz,face);
            if (!mesh_pick_bounds_equal(entry.bounds,reference)) {
                ++g_meshPickBoundsBad;
                fprintf(stderr,"MESHPICKBOUNDS|mismatch|mesh=%d|face=%d|revision=%u\n",
                        mi,face,mesh.gpuPoseRevision);
                entry.bounds = reference;
            }
        }
        return entry.bounds;
    }
    ++g_meshPickBoundsMisses;
    entry.bounds = mesh_world_box_extrema(mi,cx,cz,face);
    entry.key = key;
    entry.valid = true;
    return entry.bounds;
}

void mesh_pick_bounds_dump()
{
    mesh_pick_extrema_dump();
    printf("MESHPICKBOUNDS|active=%d|verify=%d|hits=%llu|misses=%llu|off=%llu"
           "|checks=%llu|bad=%llu|slots=4096\n",mesh_pick_bounds_enabled() ? 1 : 0,
           mesh_pick_bounds_verify_enabled() ? 1 : 0,
           g_meshPickBoundsHits,g_meshPickBoundsMisses,g_meshPickBoundsOff,
           g_meshPickBoundsChecks,g_meshPickBoundsBad);
    fflush(stdout);
}

/* The mesh's area-weighted centroid, projected to the ground, in world cells. Fairer than
   the bbox centre for the handful of civilian models that are two separate lumps (V20 is a
   house plus a detached outbuilding), where the bbox centre lands in the gap between them. */
bool mesh_world_centroid(int mi, float cx, float cz, int face, float* ox, float* oz)
{
    if (mi < 0 || mi >= (int)g_pack.mesh.size())
        return false;
    float rs, rc;
    facing_rot(face, &rs, &rc);
    const std::vector<PackTri>& tris = g_pack.mesh[mi].tris;
    double A = 0.0, sx = 0.0, sz = 0.0;
    for (size_t i = 0; i < tris.size(); i++) {
        if (tris[i].mode == MODE_SHADOW)
            continue;
        float px[3], pz[3];
        for (int k = 0; k < 3; k++) {
            const PackVert& v = tris[i].v[k];
            px[k] = cx + (v.x * rc + v.z * rs) * MODEL_SCALE;
            pz[k] = cz + (-v.x * rs + v.z * rc) * MODEL_SCALE;
        }
        const double a = fabs((px[1] - px[0]) * (pz[2] - pz[0]) -
                              (px[2] - px[0]) * (pz[1] - pz[0])) * 0.5;
        A += a;
        sx += a * (px[0] + px[1] + px[2]) / 3.0;
        sz += a * (pz[0] + pz[1] + pz[2]) / 3.0;
    }
    if (A <= 0.0)
        return false;
    *ox = (float)(sx / A);
    *oz = (float)(sz / A);
    return true;
}

/* THE ROCKET LAUNCHER IS DRAWN AT ITS TURRET FACING IN THE 3D LOOKS, N64 AND ENHANCED.

   The GDI rocket launcher (INI stem MSAM; the Nod SSM's stem MLRS is listed with it
   for a pack that ever carries one) is the one turret-equipped unit type whose model
   has no turret part: the cartridge models it as a single rigid node with no clip
   (model slot 47), and its vehicle draw places the whole model at PrimaryFacing
   (Draw3D, RAM 0x80014078-0x80014084) exactly as it does for a tank hull. Its rockets
   do not leave that way. The DRAGON round is homing, a homing round launches along
   TurretClass::Fire_Direction, which is SecondaryFacing for a turret-equipped type
   (turret.cpp:538, RAM 0x80016A00), from Center_Coord (Fire_Coord has no launcher
   case), and the body is only ever turned in TarComClass::AI's FIRE_FACING arm
   (tarcom.cpp:130-135, RAM 0x800194E8-0x80019574). Can_Fire quarters the turret-to-
   target difference for a homing round (turret.cpp:326-333), so a target within 31
   DirType of the turret never produces FIRE_FACING at all, and while the launcher is
   rearming (techno.cpp:2196, FIRE_REARM, 83 ticks after a pair) the facing test is not
   even reached: the turret keeps tracking at ROT+1 per tick (tarcom.cpp:153-157) and
   a retarget inside that window puts it anywhere up to 180 degrees off the hull before
   the next volley leaves. Measured: face=63, tface=0, both rockets due north out of an
   east-lying body. The 1995 DOS picture hides this because the launcher sprite is
   drawn from the turret facing (unit.cpp:2214, BodyShape[tfacing] + 32); the console's
   picture shows it.

   In both 3D looks the whole launcher is turned to tface instead, so the pod points
   where the rockets go. That is a declared deviation from the console in the N64 look,
   made on purpose: a volley leaving out of the flank reads as a bug, and the 1995 art
   already shows the launcher facing its rockets. The flat Classic view is left alone:
   it draws the engine's own sprite, which is already picked by the turret facing, so
   nothing there reads draw_facing for the picture.

   No stillness latch: the type is IsLockTurret, the turret is locked to the hull
   whenever it drives (turret.cpp:197-199, drive.cpp:1042), so tface == face on the move
   and the drawn yaw is continuous through every stop, start and re-aim.
   Measured on a move order given with the turret 63 off the hull: the two facings close
   on each other at 5 and 6 per tick, meet after 7 ticks, turn together onto the heading,
   and the drawn yaw never moves more than 6 in a tick. The old latch would have snapped
   the hull by up to 24 when a launcher halted in range and its turret started turning.
   The body turning with the pod is the compromise a one-node model forces; a bake-time
   split of the pod into a ROLE_TURRET part with its own pivot would turn the pod alone
   through turret_delta unchanged, and is the better shape if the model is ever split.

   KEYED TO THE TYPE STEM, NOT TO "NO TURRET PART". tface is a frozen spawn value for
   every type that is not IsTurretEquipped (the harvester, the MCV, the APC, the
   transports: see draw_facing), and a test on the mesh alone would put the 45-degree
   snap back on all of them. These two stems are the renderer's copy of the only
   IsTurretEquipped entries in udata.cpp whose model lacks the part; every other turreted
   type (LTNK, MTNK, HTNK, JEEP, BGGY, BOAT) carries one and goes through turret_delta. */
bool launcher_follows_turret(const SimObject& o)
{
    if (o.kind != K_UNIT || g_fx.dos_classic || g_legacy || o.face < 0 || o.tface < 0)
        return false;
    if (strcmp(o.type, "MSAM") != 0 && strcmp(o.type, "MLRS") != 0)
        return false;
    const int mi = mesh_for(o);
    return mi >= 0 && !mesh_has_role(mi, ROLE_TURRET);
}

/* Which objects actually turn.

   Vehicles do: PrimaryFacing is their heading and the mesh is authored pointing south.
   Aircraft do too, from a DIFFERENT field; see the aircraft note inside.
   Buildings do NOT, even though the engine reports a facing for them: in C&C a structure's
   facing is meaningful only for the turreted ones (GUN, SAM, OBLI), whose model-table slots
   are still unsolved, and the N64's own Spawn_Model(modelIndex, x, y, z) takes no rotation
   at all, so a static model is drawn exactly as authored. Spinning a barracks by its INI
   facing would be inventing a mechanic the console did not have. Terrain likewise. */
int draw_facing(const SimObject& o)
{
    if (o.kind != K_UNIT && o.kind != K_AIRCRAFT)
        return -1;
    if (o.face < 0)
        return -1;
    /* AN AIRCRAFT'S BODY IS DRAWN FROM SecondaryFacing, NOT PrimaryFacing, and for a
       helicopter those are genuinely different directions. PrimaryFacing is what MOVES the
       aircraft: the physics step is driven from it. SecondaryFacing is the body, and the
       engine sets it explicitly to aim a helicopter at what it is attacking, so a strafing
       Orca legitimately flies sideways with its nose on the target. AircraftClass::Draw_It
       takes its frame from SecondaryFacing, which is the field `tface` carries for the
       Aircraft heap. Drawing from `face` instead would point every attack helicopter along
       its flight path.

       For the fixed-wing types (A10, C17) the engine assigns SecondaryFacing = PrimaryFacing
       on every tick, so the two are equal and the choice is invisible there.

       The `face` fallback covers a brain build that predates the export of tface.

       Before this branch existed, aircraft failed the kind test above and were handed -1,
       which facing_rot reads as "leave the model unrotated". Every aircraft mesh is
       authored nose-south, so the whole air force was drawn pointing south for ever,
       whatever heading it was actually flying. */
    if (o.kind == K_AIRCRAFT) {
        const int src   = (o.tface >= 0) ? o.tface : o.face;
        const int abias = g_nofacefix ? (((int)g_faceBias) & 255) : model_face_bias(o.type);
        return (src + abias) & 255;
    }
    /* THE HULL FOLLOWS PrimaryFacing, with one declared exception (the rocket launcher
       in the N64 and Enhanced looks, launcher_follows_turret below). A standing unit
       whose mesh has no turret part used to be turned to `tface` instead, on the theory
       that the art should point where the gun points. It cannot: for exactly the units
       that branch could still reach, tface IS A DEAD FIELD. The brain exports it for
       every RTTI_UNIT as SecondaryFacing.Current(), and SecondaryFacing is written ONCE, by
       TurretClass::Unlimbo (turret.cpp:496-503); every later write in TurretClass::AI is
       gated on Class->IsTurretEquipped (turret.cpp:196), which is false for the harvester,
       the MCV, the APC and the transports. So tface was a frozen snapshot of the spawn
       heading, and a harvester that had turned in place -- still "still", because the
       stillness latch counts lepton motion -- was drawn at that stale angle and then
       snapped to its real heading in one frame the moment it rolled. Measured with
       aimwatch on the shipped binary: HARV 161 samples, 2 ticks where the engine facing
       moved 0 and the drawn yaw moved 64 and 32; MCV 61 samples, 1 tick of 32 DirType,
       which is exactly the reported 45-degree snap. A Medium Tank scored 0 only because
       mesh_has_role(ROLE_TURRET) is true for its mesh and the branch never fired.
       Nothing is lost by dropping it: a turretless unit in Tiberian Dawn aims with
       PrimaryFacing (turret.cpp:313), so the hull heading already points at what it
       shoots. The honest input for any swap back is the engine's own IsTurretEquipped,
       never "the mesh has no turret part": the launcher exception below is keyed to the
       two type stems that ARE turret equipped in udata.cpp, and to nothing wider. */
    const int bias = g_nofacefix ? (((int)g_faceBias) & 255) : model_face_bias(o.type);
    if (launcher_follows_turret(o))
        return (o.tface + bias) & 255;
    return (o.face + bias) & 255;
}

/* The extra yaw draw_mesh applies to a TURRET part for this object, DirType units.
   Units: the turret tracks tface while the hull keeps face, so the offset is their
   difference. Buildings are drawn unrotated (face -1 to draw_mesh), so the turret's
   rest pose points the mesh's authored forward; the offset from THERE to the engine
   facing aims it. GUN and SAM are the only building types whose face the engine
   turns (bdata.cpp "rotating turret"), and SAM's launcher is baked static
   (retracted rest pose), so in practice this rotates GUN's barrel assembly. */
int turret_delta(const SimObject& o)
{
    const int mi = mesh_for(o);
    if (mi < 0 || !mesh_has_role(mi, ROLE_TURRET))
        return 0;
    if (o.kind == K_UNIT) {
        if (o.face < 0 || o.tface < 0 || g_legacy)
            return 0;
        return (o.tface - o.face) & 255;
    }
    if (o.kind == K_BUILDING && o.face >= 0 && !g_legacy)
        return (o.face - model_forward(o.type)) & 255;
    return 0;
}

/* Separate from draw_facing/turret_delta: diagnostics, picks, death records and
   simulation observations continue to read the engine's whole-tick orientation. */
float draw_heading(const SimObject& o)
{
    const int face = draw_facing(o);
    if (face < 0) return (float)face;
    const bool secondary = (o.kind == K_AIRCRAFT && o.tface >= 0)
        || launcher_follows_turret(o);
    const int raw = secondary ? o.tface : o.face;
    return heading_wrap((float)face + smooth_heading_of(o, secondary) - (float)raw);
}

/* The brain's RTTI, exported alongside attref as attkind, as an ObjKind. K_OTHER means a
   brain older than the export: match on the heap id alone, which is what the scan below
   did before the kind was available. */
ObjKind efx_att_objkind(int attkind)
{
    /* (Red Alert's brain numbers its RTTI its own way: redalert/defines.h) */
    if (g_raModule)
        switch (attkind) {
        case 13: return K_INFANTRY;
        case 28: return K_UNIT;
        case 1:  return K_AIRCRAFT;
        case 5:  return K_BUILDING;
        case 30: return K_VESSEL;
        default: return K_OTHER;
        }
    switch (attkind) {
    case 1:  return K_INFANTRY;      /* RTTI_INFANTRY */
    case 3:  return K_UNIT;          /* RTTI_UNIT */
    case 5:  return K_AIRCRAFT;      /* RTTI_AIRCRAFT */
    case 7:  return K_BUILDING;      /* RTTI_BUILDING */
    default: return K_OTHER;
    }
}

/* THE HOST'S ANSWER to effects_mod.h's g_efxMuzzleAt: where is this object's gun?

   attref is the anim's attachment reference, which is the firer's slot in the engine's
   own heap -- the same number SimObject::id carries -- so the lookup is a scan of the
   live object list rather than anything guessed from position.

   The muzzle is the turret part's furthest vertex from its mount pivot (muzzle_geom),
   placed by two DIFFERENT facings, which is the part worth getting right: the mount
   pivot sits on the HULL and turns with it, while the barrel points wherever the TURRET
   is aimed, and on a tank driving one way while firing another those are not the same
   angle. Height comes from the ground under the muzzle, not under the hull, so a tank
   on a slope keeps its flash at the barrel.

   INFANTRY ARE THE OTHER HALF OF THE QUESTION, and they get a different answer because
   they have no mesh to measure: a man is a billboard. His weapon's height comes off the
   ART instead (INF_MUZZLE_TEXELS above) and his position is his own, which is where the
   engine already put the anim. That is what stops a flamethrower's tongue coming out at
   ground level under his boots.

   Returns 0 and touches nothing for anything it cannot place -- a turretless vehicle, the
   gunboat's fixed guns, a structure -- and the caller keeps its old position. */
int efx_muzzle_at(int attref, int attkind, float* wx, float* wy, float* wz)
{
    const ObjKind want = efx_att_objkind(attkind);
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.id != attref)
            continue;
        /* KEEP SCANNING on a kind mismatch rather than giving up here: attref is unique
           only within the object's own heap, so the first object carrying this id is not
           necessarily the one the anim is riding. */
        if (want != K_OTHER && o.kind != want)
            continue;
        if (o.kind == K_INFANTRY) {
            /* His feet are on the terrain and the sprite is drawn upward from there, so
               the gun's height is one division. ylift carries a rider standing on a
               transport's deck plate up with the deck, and is zero for everyone else. */
            *wx = o.wx;
            *wz = o.wz;
            *wy = terrain_y(o.wx, o.wz) + o.ylift
                  + INF_MUZZLE_TEXELS / inf_card_tpu(sprite_texels_per_unit());
            return 1;
        }
        const int mi = mesh_for(o);
        if (mi < 0)
            return 0;
        const MuzzleGeom* g = muzzle_geom(mi);
        if (!g || !g->have)
            return 0;
        const int hull = draw_facing(o);
        if (hull < 0)
            return 0;
        const int tur = (hull + turret_delta(o)) & 255;
        float hs, hc, ts, tc;
        facing_rot(hull, &hs, &hc);
        facing_rot(tur,  &ts, &tc);
        /* THE PIVOT RIDES THE HULL; THE BARREL RIDES THE TURRET, and both are placed
           with the SAME yaw transform draw_mesh puts the vertices through:

               world = (v.x * c + v.z * s,  -v.x * s + v.z * c)

           The mount pivot is that transform applied to (g->px, g->pz); the muzzle is it
           applied to (0, g->fwd), since g->fwd is an unsigned distance along the mesh's
           authored-south forward rather than a signed offset.

           Both lines used to be written the ordinary counter-clockwise way round,
           (x * c - z * s, x * s + z * c). That is the TRANSPOSE of the transform the
           mesh is actually drawn with, and a transposed yaw is a MIRROR about the
           north-south axis: north and south still land on the barrel, east and west
           land on the far side of the vehicle. Measured off the shipped pack, barrel
           tip to turret mount: MTNK 0.605 cells, HTNK 0.617, LTNK 0.483. So a tank
           firing due west put its cannon flash 1.2 cells EAST of its own muzzle, out
           behind the hull and pointing away from what it was shooting at.

           ONLY UNITS AND AIRCRAFT REACH THIS. draw_facing() answers -1 for a building
           and the guard above turns that into "no muzzle", so the Nod gun turret never
           arrives here -- which is as well, because GUN is the one turret in the pack
           whose barrel is authored pointing NORTH (g_meshForward gives it forward 0;
           its furthest turret vertex measures dz -457, 0.447 cells). (0, g->fwd) would
           put its flash out of the BACK of the tower. Every turret this code does reach
           measures dz POSITIVE in all 91 shipped packs -- MTNK +619, HTNK +618,
           LTNK +494, JEEP +96, BGGY +108 -- so the authored-south assumption holds for
           every one of them, and a later widening of the guard must not assume it holds
           for the one it would let in. */
        const float px = o.wx + ( g->px * hc + g->pz * hs);
        const float pz = o.wz + (-g->px * hs + g->pz * hc);
        const float mx = px + (g->fwd * ts);
        const float mz = pz + (g->fwd * tc);
        *wx = mx;
        *wz = mz;
        *wy = terrain_y(mx, mz) + g->up;
        return 1;
    }
    return 0;
}

/* The compass direction the renderer's chosen art actually depicts for this object, in
   world DirType units, plus a short description of what was chosen. -1 = no directional
   art (fallback box, static object, missing strip).
   For sprites this is computed from the PROVEN row table (see sprite_pick_facing); for
   meshes it is authored-forward (measured, meshaxis.py) plus the yaw draw_mesh applies.
   Both report the real draw path, fixed or --nofacefix. */
int object_render_dir(const SimObject& o, char* desc, size_t dn)
{
    if (o.kind == K_INFANTRY && inf_use_sprites()
        && g_dosInfTypes.find(o.type) != g_dosInfTypes.end()) {
        /* The DOS art stores all 8 facings CCW from north, no mirror: facenum f
           depicts world DirType (256 - 32f) & 255, minus the CAM_ORTHO screen
           bias, exactly parallel to sprite_row_world_dir for the N64 rows. */
        const int fn = dosinf_facenum(o.face + sprite_facing_bias());
        snprintf(desc, dn, "dosinf facenum=%d", fn);
        return ((256 - 32 * fn) - sprite_facing_bias()) & 255;
    }
    if (o.kind == K_INFANTRY) {
        std::map<std::string, PackInf>::iterator ti = g_pack.inf.find(o.type);
        if (ti == g_pack.inf.end()) ti = g_pack.inf.find("E1");
        if (ti == g_pack.inf.end()) { snprintf(desc, dn, "no-strip"); return -1; }
        const PackInf& pi = ti->second;
        bool walking = false;
        std::map<int, AnimState>::iterator ai = g_anim.find(o.id);
        if (o.id >= 0 && ai != g_anim.end())
            walking = ai->second.still <= WALK_COAST_TICKS;
        const int hs = sprite_house(o);
        int anim = walking ? SPR_RUN : SPR_STAND;
        if (pi.strip[hs][anim] < 0) anim = SPR_STAND;
        if (pi.strip[hs][anim] < 0) { snprintf(desc, dn, "no-strip"); return -1; }
        const PackSprite* sp = &g_pack.sprite[pi.strip[hs][anim]];
        const int nfac = sp->facings > 0 ? sp->facings : 1;
        int oct = 0, row = 0;
        bool mirror = false;
        sprite_pick_facing(nfac, o.face, &oct, &row, &mirror);
        snprintf(desc, dn, "strip=%s row=%d mir=%d", sp->name, row, mirror ? 1 : 0);
        return sprite_row_world_dir(row, mirror);
    }
    /* Aircraft share the vehicle arm: same mesh lookup, same draw_facing, same authored
       forward. Without them here the audit reports -1 for every aircraft and cannot say
       which way one is pointing, which is why an air force drawn permanently south got
       past a green suite. */
    if (o.kind == K_UNIT || o.kind == K_AIRCRAFT) {
        const int mi = mesh_for(o);
        if (mi < 0 || o.face < 0) { snprintf(desc, dn, "box"); return -1; }
        const int yaw = draw_facing(o);
        snprintf(desc, dn, "mesh=%s yaw=%d", g_pack.mesh[mi].name, yaw);
        return (model_forward(o.type) + yaw) & 255;
    }
    snprintf(desc, dn, "static");
    return -1;
}

void report_facing(void)
{
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.face < 0)
            continue;
        char desc[64];
        const int rd = object_render_dir(o, desc, sizeof(desc));
        /* Meshes with a real TURRET part report both barrels of the claim: the hull's
           drawn direction (renderdir, = face for a driving unit) AND the turret part's
           drawn direction (turretdir = renderdir + the extra part yaw, = tface). The
           new fields are appended so existing FACEDUMP parsers keep working. */
        const int mi = mesh_for(o);
        if (mi >= 0 && mesh_has_role(mi, ROLE_TURRET) && o.kind == K_UNIT && o.tface >= 0) {
            const int td = turret_delta(o);
            printf("FACEDUMP|%s|id=%d|cell=%d,%d|face=%d|renderdir=%d|%s|tface=%d|turretdir=%d\n",
                   o.type, o.id, o.cx, o.cy, o.face, rd, desc, o.tface,
                   rd < 0 ? -1 : ((rd + td) & 255));
        } else {
            printf("FACEDUMP|%s|id=%d|cell=%d,%d|face=%d|renderdir=%d|%s\n",
                   o.type, o.id, o.cx, o.cy, o.face, rd, desc);
        }
    }
}

bool g_dumpfacing = false;

void draw_diamonds(void)
{
    glDisable(GL_TEXTURE_2D);
    glDepthMask(GL_FALSE);
    glDisable(GL_DEPTH_TEST);
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (!visible(o))
            continue;
        float x0, z0, x1, z1;
        footprint_rect(o, &x0, &z0, &x1, &z1);

        /* the engine's footprint: cyan */
        glColor3f(0.20f, 0.95f, 0.95f);
        glBegin(GL_LINE_LOOP);
        glVertex3f(x0, 0.06f, z0); glVertex3f(x1, 0.06f, z0);
        glVertex3f(x1, 0.06f, z1); glVertex3f(x0, 0.06f, z1);
        glEnd();

        /* where the mesh actually landed: magenta */
        int mi = mesh_for(o);
        WorldBox b = mesh_world_box(mi, o.wx, o.wz, draw_facing(o));
        if (b.ok) {
            glColor3f(1.0f, 0.25f, 0.85f);
            glBegin(GL_LINE_LOOP);
            glVertex3f(b.x0, 0.07f, b.z0); glVertex3f(b.x1, 0.07f, b.z0);
            glVertex3f(b.x1, 0.07f, b.z1); glVertex3f(b.x0, 0.07f, b.z1);
            glEnd();
        }

        /* draw anchor: a small cross at the position handed to draw_mesh */
        glColor3f(1.0f, 1.0f, 0.15f);
        glBegin(GL_LINES);
        glVertex3f(o.wx - 0.12f, 0.08f, o.wz); glVertex3f(o.wx + 0.12f, 0.08f, o.wz);
        glVertex3f(o.wx, 0.08f, o.wz - 0.12f); glVertex3f(o.wx, 0.08f, o.wz + 0.12f);
        glEnd();
    }
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}

/* Per-type placement error, in cells, on stdout. This is the number the task is graded on:
   how far the drawn mesh's centre sits from the centre of the footprint the engine
   declared for that object. */
void report_placement(void)
{
    struct Acc { double bx, bz, cx, cz, sx, sz; int n, fw, fh; };
    std::map<std::string, Acc> acc;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        int mi = mesh_for(o);
        if (mi < 0 || !visible(o))
            continue;
        /* Engine truth, not the drawn position: this is a diagnostic a gate reads. */
        WorldBox b = mesh_world_box(mi, o.ex, o.ez, draw_facing(o));
        float gx = 0.0f, gz = 0.0f;
        if (!b.ok || !mesh_world_centroid(mi, o.ex, o.ez, draw_facing(o), &gx, &gz))
            continue;
        float fx0, fz0, fx1, fz1;
        footprint_rect(o, &fx0, &fz0, &fx1, &fz1);
        const double fcx = (fx0 + fx1) * 0.5, fcz = (fz0 + fz1) * 0.5;
        Acc& a = acc[o.type];
        a.bx += ((b.x0 + b.x1) * 0.5) - fcx;
        a.bz += ((b.z0 + b.z1) * 0.5) - fcz;
        a.cx += gx - fcx;
        a.cz += gz - fcz;
        a.sx += (b.x1 - b.x0);
        a.sz += (b.z1 - b.z0);
        a.fw = o.fw;
        a.fh = o.fh;
        a.n++;
    }
    printf("PLACE| type  n  fp | bbox-centre err | area-centroid err | drawn extent\n");
    double worstb = 0.0, worstc = 0.0;
    int nt = 0, over = 0;
    for (std::map<std::string, Acc>::iterator it = acc.begin(); it != acc.end(); ++it) {
        const Acc& a = it->second;
        double bx = a.bx / a.n, bz = a.bz / a.n, cx = a.cx / a.n, cz = a.cz / a.n;
        printf("PLACE| %-5s %2d %dx%d | %+7.3f %+7.3f | %+7.3f %+7.3f | %5.2f %5.2f%s\n",
               it->first.c_str(), a.n, a.fw, a.fh, bx, bz, cx, cz,
               a.sx / a.n, a.sz / a.n,
               (fabs(cx) > 0.25 || fabs(cz) > 0.25) ? "  OVER" : "");
        if (fabs(bx) > worstb) worstb = fabs(bx);
        if (fabs(bz) > worstb) worstb = fabs(bz);
        if (fabs(cx) > worstc) worstc = fabs(cx);
        if (fabs(cz) > worstc) worstc = fabs(cz);
        if (fabs(cx) > 0.25 || fabs(cz) > 0.25) over++;
        nt++;
    }
    printf("PLACE| %d types: worst bbox-centre %.3f cells, worst area-centroid %.3f cells, "
           "%d over the 0.25 target\n", nt, worstb, worstc, over);
}

const float DOPX[8] = { 1.0f,  0.70710678f,  0.0f, -0.70710678f,
                              -1.0f, -0.70710678f,  0.0f,  0.70710678f };
const float DOPY[8] = { 0.0f,  0.70710678f,  1.0f,  0.70710678f,
                               0.0f, -0.70710678f, -1.0f, -0.70710678f };

void dop_finish(ScreenPoly* s)
{
    if (!s->ok) return;
    s->c1 =  s->d[0]; s->c0 = -s->d[4];
    s->r1 =  s->d[2]; s->r0 = -s->d[6];
    /* Never let a silhouette collapse below two pixels, or a distant or flat object
       becomes literally unclickable. */
    if (s->c1 - s->c0 < 2.0f) { const float m = (s->c0 + s->c1) * 0.5f; s->c0 = m - 1.0f; s->c1 = m + 1.0f; }
    if (s->r1 - s->r0 < 2.0f) { const float m = (s->r0 + s->r1) * 0.5f; s->r0 = m - 1.0f; s->r1 = m + 1.0f; }
}

/* Stage one: the projected corners of a world-space box. Cheap, and always a superset
   of the geometry inside the box. */
ScreenPoly screen_poly_of_world_box(const WorldBox& b, int fbw, int fbh)
{
    ScreenPoly s;
    dop_reset(&s);
    if (!b.ok) return s;
    const float xs[2] = { b.x0, b.x1 };
    const float ys[2] = { b.y0, b.y1 };
    const float zs[2] = { b.z0, b.z1 };
    for (int i = 0; i < 8; i++)
        dop_add_world(&s, xs[i & 1], ys[(i >> 1) & 1], zs[(i >> 2) & 1], fbw, fbh);
    dop_finish(&s);
    return s;
}

/* Stage two: the mesh's own vertices, under the exact transform draw_mesh uses. Shadow
   triangles are excluded, for the same reason mesh_world_box excludes them: the blob on
   the ground is not the object. */
ScreenPoly screen_poly_of_mesh(int mi, float cx, float cz, int face,
                                      int fbw, int fbh, float lift)
{
    ScreenPoly s;
    dop_reset(&s);
    if (mi < 0 || mi >= (int)g_pack.mesh.size()) return s;
    float rs, rc;
    facing_rot(face, &rs, &rc);
    float ground = terrain_y(cx, cz);         /* the drawn mesh lifts; so must the poly */
    if (lift != 0.0f) ground += lift;         /* (and an aircraft drawn in the air) */
    const std::vector<PackTri>& tris = g_pack.mesh[mi].tris;
    for (size_t i = 0; i < tris.size(); i++) {
        if (tris[i].mode == MODE_SHADOW) continue;
        for (int k = 0; k < 3; k++) {
            const PackVert& v = tris[i].v[k];
            const float wx = cx + (v.x * rc + v.z * rs) * MODEL_SCALE;
            const float wz = cz + (-v.x * rs + v.z * rc) * MODEL_SCALE;
            dop_add_world(&s, wx, v.y * MODEL_SCALE + ground, wz, fbw, fbh);
        }
    }
    dop_finish(&s);
    return s;
}

/* A camera-facing quad of wid x hgt world units standing on (bx, bz).

   This used to read "screen position of the base, plus wid*zoom and hgt*zoom", which is
   only true when one world unit is one fixed number of pixels everywhere on screen.
   Under perspective it is not: the same man is bigger at the bottom of the window than
   at the top, so a fixed-pixel rectangle would sit around the wrong part of him and
   clicks would miss. It now projects the four corners draw_sprite actually emits, built
   from the same g_bbRight / g_bbUp basis, which is exact in BOTH modes and needs no
   special case. */
ScreenPoly screen_poly_of_billboard(float bx, float bz, float wid, float hgt,
                                           int fbw, int fbh)
{
    ScreenPoly s;
    dop_reset(&s);
    const float rx = g_bbRight[0] * wid * 0.5f;
    const float ry = g_bbRight[1] * wid * 0.5f;
    const float rz = g_bbRight[2] * wid * 0.5f;
    const float ux = g_bbUp[0] * hgt, uy = g_bbUp[1] * hgt, uz = g_bbUp[2] * hgt;
    const float by = terrain_y(bx, bz);       /* same lift as the drawn quad */
    dop_add_world(&s, bx - rx,      by - ry,      bz - rz,      fbw, fbh);
    dop_add_world(&s, bx + rx,      by + ry,      bz + rz,      fbw, fbh);
    dop_add_world(&s, bx + rx + ux, by + ry + uy, bz + rz + uz, fbw, fbh);
    dop_add_world(&s, bx - rx + ux, by - ry + uy, bz - rz + uz, fbw, fbh);
    dop_finish(&s);
    return s;
}

/* The infantry billboard's size, resolved exactly as draw_sprite resolves it. */
bool infantry_quad_size(const SimObject& o, float* wid, float* hgt)
{
    if(new_sprite_active(o)) {
        const NsAction& a=g_nsPack.actions[0];const float tpu=inf_card_tpu(48);
        *wid=(a.x1-a.x0)/tpu;*hgt=(40-a.y0)/tpu;return true;
    }
    /* Picking and health bars must measure the quad that is actually DRAWN, so this
       follows the same choice the draw does: on the cartridge setting the sprite strips
       are loaded but not drawn, and measuring them would put the hit box on art nobody
       can see.
       RED ALERT NEVER WEARS THE CARTRIDGE'S STRIPS: its soldiers are their 1996 cards or
       their remastered models whatever the infantry art row says, so the cartridge
       setting must not hand them the cartridge's taller frame either. */
    if (inf_use_sprites() || g_raModule) {
        std::map<std::string, DosInfType>::iterator di = g_dosInfTypes.find(o.type);
        if (di != g_dosInfTypes.end()) {
            const int hs = sprite_house(o);
            if (di->second.strip[hs][DA_STAND] >= 0) {
                const DosStrip& sp = g_dosStrips[di->second.strip[hs][DA_STAND]];
                const float tpu = inf_card_tpu(sprite_texels_per_unit());
                *wid = (float)sp.fw / tpu;
                *hgt = (float)sp.fh / tpu;
                return true;
            }
        }
    }
    std::map<std::string, PackInf>::iterator ti = g_pack.inf.find(o.type);
    if (ti == g_pack.inf.end()) ti = g_pack.inf.find("E1");
    if (ti == g_pack.inf.end()) return false;
    int anim = SPR_STAND;
    const int hs = sprite_house(o);
    if (ti->second.strip[hs][anim] < 0) return false;
    const PackSprite& sp = g_pack.sprite[ti->second.strip[hs][anim]];
    const float tpu = inf_card_tpu(sprite_texels_per_unit());
    *wid = (float)sp.fw / tpu;
    *hgt = (float)sp.fh / tpu;
    return true;
}

ScreenPoly object_screen_poly(const SimObject& o, int fbw, int fbh, bool coarse)
{
    PickProjectionScope projectionScope(fbw,fbh);
    if (g_fx.dos_classic && g_raModule)
        return dos2d_object_screen_poly(o, fbw, fbh);
    ScreenPoly s;
    dop_reset(&s);
    if(!g_fx.dos_classic && evhc_screen_poly(o,fbw,fbh,coarse,&s))return s;
    if (gun_ra_sprite_fallback(o) && gun_ra_screen_poly(o, fbw, fbh, &s)) return s;
    if (o.kind == K_INFANTRY) {
        float wid = 0.7f, hgt = 1.0f, south = 0.0f, side = 0.0f;
        /* A RED ALERT SOLDIER IN THE 3D MODES IS HIS 1996 CARD, unless a remastered model
           draws him, and the card does not stand where a Tiberian Dawn billboard does:
           ra3d_stand puts the frame's lowest drawn row on the ground south of his
           coordinate. Measured from a Tiberian Dawn strip at the coordinate, the box sat
           above his boots on every infantry setting, and on the cartridge setting it
           reached far above his head. The figure inside the 1996 frame is what is
           measured instead, where the card stands it. */
        if (!(g_raModule && !g_fx.dos_classic && m3inf_find(o.type) < 0
              && ra3d_infantry_figure(o.type, &south, &side, &wid, &hgt)))
            infantry_quad_size(o, &wid, &hgt);
        /* A man is a few pixels wide. Widen the hit rectangle to a floor of 12 screen
           pixels so he stays clickable, which is what the original game did too. Twelve
           pixels is a different number of world units at every depth under CAM_N64, so
           the conversion is asked for at HIS position, not taken from a global zoom. */
        const float minw = 12.0f / px_per_cell_at(o.ex, o.ez, fbw, fbh);
        if (wid < minw) wid = minw;
        return screen_poly_of_billboard(o.ex + g_bbRight[0] * side,
                                        o.ez + south + g_bbRight[2] * side,
                                        wid, hgt, fbw, fbh);
    }
    const int raMesh = g_raModule ? ebld_ra_pick_mesh(o) : -1;
    /* A RED ALERT UNIT OR AIRCRAFT DRAWN BY ITS REMASTERED MODEL is picked by that model,
       at the facing and the height it is drawn at (evhc_mod.h) */
    int raFace = 0;
    float raLift = 0.0f;
    const int raVehicle = (g_raModule && raMesh < 0) ? evhc_ra_pick(o, &raFace, &raLift) : -1;
    if (raVehicle >= 0) {
        if (!coarse)
            return screen_poly_of_mesh(raVehicle, o.ex, o.ez, raFace, fbw, fbh, raLift);
        WorldBox b = mesh_world_box(raVehicle, o.ex, o.ez, raFace);
        if (b.ok) {
            b.y0 += raLift; b.y1 += raLift;
            if (b.y0 > 0.0f) b.y0 = 0.0f;       /* always include the ground contact */
            return screen_poly_of_world_box(b, fbw, fbh);
        }
        return s;
    }
    const int mi = raMesh >= 0 ? raMesh : mesh_for(o);
    if (mi >= 0) {
        if (!coarse)
            return screen_poly_of_mesh(mi, o.ex, o.ez, draw_facing(o), fbw, fbh);
        WorldBox b = mesh_world_box(mi, o.ex, o.ez, draw_facing(o));
        if (b.ok) {
            if (b.y0 > 0.0f) b.y0 = 0.0f;       /* always include the ground contact */
            return screen_poly_of_world_box(b, fbw, fbh);
        }
        return s;
    }
    if (o.kind == K_TERRAIN) {
        /* No model (TC01..TC05). The hit test mirrors what is DRAWN: nothing by
           default (an invisible clump must not swallow clicks aimed at the grass),
           the box of the clump's own model where it is drawn whole, or the union box of
           the composed trees under --clumptrees. */
        const int whole = g_clumpTrees ? eterr_clump_mesh(o) : -1;
        if (whole >= 0) {
            WorldBox b = mesh_world_box(whole, o.ex, o.ez, -1);
            if (!b.ok) return s;
            if (b.y0 > 0.0f) b.y0 = 0.0f;
            return screen_poly_of_world_box(b, fbw, fbh);
        }
        const ClumpDef* cd = g_clumpTrees ? clump_def(o.type) : NULL;
        if (!cd)
            return s;                      /* degenerate: poly_contains says no */
        WorldBox u;
        u.ok = false;
        u.x0 = u.z0 = u.y0 = 1e9f;
        u.x1 = u.z1 = u.y1 = -1e9f;
        for (int c = 0; c < cd->n; c++) {
            const int px = o.cx + cd->at[c].dx, py = o.cy + cd->at[c].dy;
            const int tm = clump_tree_mesh(px, py);
            if (tm < 0)
                continue;
            WorldBox b = mesh_world_box(tm, (float)px + 0.5f, (float)py + 0.5f, -1);
            if (!b.ok)
                continue;
            if (b.x0 < u.x0) u.x0 = b.x0;
            if (b.x1 > u.x1) u.x1 = b.x1;
            if (b.z0 < u.z0) u.z0 = b.z0;
            if (b.z1 > u.z1) u.z1 = b.z1;
            if (b.y0 < u.y0) u.y0 = b.y0;
            if (b.y1 > u.y1) u.y1 = b.y1;
            u.ok = true;
        }
        if (!u.ok)
            return s;
        if (u.y0 > 0.0f) u.y0 = 0.0f;
        return screen_poly_of_world_box(u, fbw, fbh);
    }
    /* fallback box, mirroring draw_frame's constants */
    WorldBox b;
    const float half = (o.kind == K_BUILDING) ? 0.48f : 0.34f;
    const float h    = (o.kind == K_BUILDING) ? 1.00f : 0.55f;
    b.x0 = o.ex - half; b.x1 = o.ex + half;
    b.z0 = o.ez - half; b.z1 = o.ez + half;
    b.y0 = 0.0f;        b.y1 = h;
    b.ok = true;
    return screen_poly_of_world_box(b, fbw, fbh);
}

/* Painter order: bigger means nearer the viewer, i.e. drawn later and on top.

   CAM_ORTHO looks down the (+x, +z) diagonal, so the key is cx + cy. CAM_N64 in Classic has yaw 0
   and its eye sits at +Z from the target looking toward -Z, so screen depth is z alone
   and cx must not enter the key at all: with the diagonal key, two objects in the same
   row would sort by their x, and the shadows and cutout billboards (which are drawn with
   no depth write, so the ORDER is the only thing deciding what covers what) would
   composite in a diagonal sweep across a screen where nothing is diagonal. */
float paint_depth(const SimObject& o)
{
    if (g_camMode != CAM_N64) return (float)(o.cx + o.cy);
    if (g_camYaw == 0.0f) return (float)o.cy;
    /* Isometric: the depth along the turned view axis. set_camera applies Ry(yaw) to
       the world, whose third row is (-sin yaw, 0, cos yaw), and the eye sits at +Z of
       the turned frame, so bigger is nearer. At yaw 0 this would be o.cy exactly. */
    return (float)o.cy * cosf(g_camYaw) - (float)o.cx * sinf(g_camYaw);
}

int pick_class(const SimObject& o)
{
    /* AIRCRAFT JOIN THE MOBILE CLASS, and until v0.6.1 they did not: K_AIRCRAFT did not
       exist when this was written, so an aircraft fell into the default and was ranked
       BELOW buildings, as a last resort alongside terrain. The visible cost was that
       clicking an Orca parked on a helipad selected the HELIPAD, every time.

       Class 0 is right rather than convenient. The engine's own picker measures a
       non-building to its Center_Coord and a BUILDING only to its cell, rejecting the
       building outright past 192 leptons (MapClass::Close_Object, map.cpp:1899-1904), so
       1995 already prefers the mobile object standing on a structure. Aircraft are also
       drawn above everything they overlap, so the thing under the pointer IS the
       aircraft. */
    if (o.kind == K_INFANTRY || o.kind == K_UNIT || o.kind == K_AIRCRAFT
        || o.kind == K_VESSEL)                                           return 0;
    if (o.kind == K_BUILDING)                                            return 1;
    return 2;                                     /* terrain: last resort */
}

const WallCell* sellable_wall_at(int cx, int cy)
{
    const WallCell* w = wall_at(cx, cy);
    if (!w) return NULL;
    if (!g_playerHouse[0] || strcmp(w->owner, g_playerHouse) != 0) return NULL;
    /* OURS, and it changes nothing in practice: 1995 reads Map[cell] with no shroud gate
       because the blanket meant you could never aim there anyway, while draw_walls skips
       exactly these cells. Offering SELL over a wall we do not draw would be a lie. */
    if (!cell_shown(cx, cy) || shroud_cell_hidden(cx, cy)) return NULL;
    return w;
}

PickInfo pick_at(float col, float row, int fbw, int fbh)
{
    PickProjectionScope projectionScope(fbw,fbh);
    PickInfo p;
    p.index = -1;
    p.onMap = screen_to_cell(col, row, fbw, fbh, &p.cellX, &p.cellY);
    screen_to_world(col, row, fbw, fbh, &p.wx, &p.wz);
    if (g_fx.dos_classic) {
        if (!p.onMap) return p;
        if (!g_raModule) {
            /* Tiberian Dawn's Classic: the object whose footprint holds the point. */
            int bestClass = 99; float bestDistance = 1e30f;
            for (size_t i = 0; i < g_objects.size(); i++) {
                const SimObject& o = g_objects[i];
                if (!visible(o)) continue;
                const float dx = fabsf(p.wx-o.wx), dz = fabsf(p.wz-o.wz);
                const float halfW = o.kind == K_INFANTRY ? 0.30f :
                                    o.kind == K_BUILDING ? fmaxf(0.5f,o.fw*0.5f) : 0.50f;
                const float halfH = o.kind == K_INFANTRY ? 0.30f :
                                    o.kind == K_BUILDING ? fmaxf(0.5f,o.fh*0.5f) : 0.50f;
                if (g_sb.GunPlayers && (o.kind == K_UNIT || o.kind == K_AIRCRAFT) && o.alt > 0) {
                    if (!poly_contains(dos2d_object_screen_poly(o, fbw, fbh), col, row)) continue;
                } else if (dx > halfW || dz > halfH) continue;
                const int cls = pick_class(o);
                const float d = dx*dx+dz*dz;
                if (cls < bestClass || (cls == bestClass && d < bestDistance)) {
                    bestClass = cls; bestDistance = d; p.index = (int)i;
                }
            }
            return p;
        }
        /* Red Alert's Classic: the sprite on the screen, nearest the eye first. */
        int bestClass = 99;
        float bestDepth = -1e30f, bestDistance = 1e30f;
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (!visible(o)) continue;
            const ScreenPoly sprite = object_screen_poly(o, fbw, fbh, false);
            if (!poly_contains(sprite, col, row)) continue;
            const int cls = pick_class(o);
            const float depth = (float)o.cy;
            const float dx = col - (sprite.c0 + sprite.c1)*0.5f;
            const float dy = row - (sprite.r0 + sprite.r1)*0.5f;
            const float distance = dx*dx + dy*dy;
            if (cls < bestClass ||
                (cls == bestClass && (depth > bestDepth + 0.5f ||
                 (depth >= bestDepth - 0.5f && distance < bestDistance)))) {
                bestClass = cls; bestDepth = depth; bestDistance = distance;
                p.index = (int)i;
            }
        }
        return p;
    }

    int bestCls = 99;
    float bestDepth = -1e30f, bestArea = 1e30f;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (!visible(o)) continue;
        /* stage 1: cheap world-box reject */
        if (!poly_contains(object_screen_poly(o, fbw, fbh, true), col, row)) continue;
        /* stage 2: the real silhouette */
        ScreenPoly s = object_screen_poly(o, fbw, fbh, false);
        if (!poly_contains(s, col, row)) continue;
        const int cls = pick_class(o);
        const float depth = paint_depth(o);            /* painter order key */
        const float area = poly_area(s);
        bool better = false;
        if (cls < bestCls) better = true;
        else if (cls == bestCls) {
            if (depth > bestDepth + 0.5f) better = true;
            else if (depth > bestDepth - 0.5f && area < bestArea) better = true;
        }
        if (better) {
            bestCls = cls; bestDepth = depth; bestArea = area;
            p.index = (int)i;
        }
    }
    return p;
}

/* ---------- evhc_pick_frame.h ---------- */

EvhcPickFrame evhc_pick_frame(const SimObject& o) {
    EvhcPickFrame F;F.x=o.wx;F.z=o.wz;F.scale=MODEL_SCALE;
    facing_rot(evhc_draw_face(o),&F.rs,&F.rc);
    F.lift=alt_lift(o)+o.ylift;
    float wax=0,waz=0;mesh_wobble(wobble_of(o),o.wx,o.wz,&wax,&waz);
    F.wsx=sinf(wax);F.wcx=cosf(wax);F.wsz=sinf(waz);F.wcz=cosf(waz);
    F.ground=terrain_y(o.wx,o.wz);
    /* a racer's lift and anchor height, as draw_mesh takes them (rally_mod.h) */
    if(g_rlyDraw&&wobble_of(o)!=WOBBLE_NONE)rly_draw_at(o.wx,o.wz,&F.lift,&F.ground);
    return F;
}

void evhc_pick_frame_point(const EvhcPickFrame& F,const float* M,const float* v,float* out) {
    float l[3]={v[0],v[1],v[2]};
    if(M) {
        l[0]=M[0]*v[0]+M[1]*v[1]+M[2]*v[2]+M[3];
        l[1]=M[4]*v[0]+M[5]*v[1]+M[6]*v[2]+M[7];
        l[2]=M[8]*v[0]+M[9]*v[1]+M[10]*v[2]+M[11];
    }
    const float mx=l[0]*F.rc+l[2]*F.rs,mz=-l[0]*F.rs+l[2]*F.rc;
    const float lx=mx*F.scale,lz=mz*F.scale;
    const float ly=l[1]*F.scale+F.lift;
    const float y1=ly*F.wcx-lz*F.wsx,z1=ly*F.wsx+lz*F.wcx;
    const float x2=lx*F.wcz-y1*F.wsz,y2=lx*F.wsz+y1*F.wcz;
    out[0]=F.x+x2;out[1]=F.ground+y2;out[2]=F.z+z1;
}

unsigned long long g_evhcPickFrameObjects=0,g_evhcPickFramePoints=0,
    g_evhcPickFrameChecks=0,g_evhcPickFrameBad=0;
