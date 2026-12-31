/* =====================================================================================
 *  ra3d_interior_mod.h -- Red Alert's indoor missions under Enhanced: their walls in 3D.
 *
 *  Seven missions are set indoors (three on the 1996 discs, four on the expansion discs),
 *  drawn from INTERIOR.MIX's templates. The 1996 art draws their walls flat on the floor;
 *  under Enhanced each mission's walls stand as the remastered lab's approved kit, baked
 *  per mission by tools/ra3d/bake-interior.py into ra3d/interior/<SCEN>.einw (one atlas,
 *  ra3d/interior/walls_atlas.rgbz, for all of them), over the map the engine exports: the
 *  playable rectangle and the one-cell rim round it, which the engine keeps shrouded:
 *
 *    THE WALLS are a block on every cell the engine blocks, a cell thick and 1.15 cells
 *    high, bevelled and panelled on their room sides and broken on their void sides, made
 *    per cell from the cell's eight neighbours. The file lists each wall cell's own
 *    triangles, so a wall is drawn only once the player has revealed its cell: the walls
 *    come out of the shroud with the room, and nothing stands up out of the black over a
 *    room nobody has seen.
 *    THE FLOOR SWAP: where the walls stand in 3D the game casts their shadows, so a floor
 *    piece the 1996 art drew with a wall's shadow on it draws as the plain floor (the
 *    pieces share the plain floor's layout, icon for icon), and the floor icon beside a cut
 *    corner or under a wall console, which carried part of the wall's art, draws as a plain
 *    floor icon chosen by the cell (ra3d_interior_floor_swap, read by the ground's sheet).
 *
 *  Only with Red Alert's module, under Enhanced, on a mission whose file is there: Classic
 *  and Tiberian Dawn never reach any of it, and a mission without a file draws exactly as
 *  before. `rainterior 0` draws the 1996 art again (the walls flat, the shadow floors back)
 *  for an A/B; `rainterior` alone dumps what is loaded and drawn.
 * ===================================================================================== */
#pragma once

extern bool g_ra3dInteriorOn;

/* the walls are drawn and the floors swapped: Red Alert, Enhanced, the switch on (whether the
   mission has walls is the loader's: ra3d_interior_have) */
static bool ra3d_interior_wanted(void)
{
    return g_ra3dInteriorOn && g_fxActive && g_fx.enabled && !g_fx.dos_classic && ra3d_own_ground();
}

/* ---- THE WALLS ---------------------------------------------------------------------- */
#define RA3D_EINW_MAGIC  "RAINTW01"
#define RA3D_EINWA_MAGIC "RAINTA01"
/* the cells per mesh unit the remasters are built in (MODEL_SCALE, 1/1024 of a cell) */
#define RA3D_EINW_UNITS 1024.0f

struct Ra3dInteriorCell { int x, y; uint32_t first, count; int mesh; };
struct Ra3dInterior {
    std::string scene;                   /* the mission the file was read for            */
    bool tried = false, ok = false;      /* read (or found missing) for that mission      */
    std::vector<Ra3dInteriorCell> cells;
    std::vector<float> verts;            /* the file's vertices, 8 floats each            */
    std::vector<unsigned char> atlas;    /* RGBA, aw x ah                                 */
    int aw = 0, ah = 0;
    int tex = -1;                        /* the atlas's slot in g_pack.tex, once built    */
    GLuint gl = 0;
    size_t meshBase = (size_t)-1;        /* where the cells' meshes start in g_pack.mesh  */
    long triangles = 0;
    long drawn[3] = { 0, 0, 0 };         /* cells drawn last frame: colour, casters/bake, normals */
};
extern Ra3dInterior g_ra3dInt;

static const char* ra3d_interior_dir(void)
{
    const char* e = getenv("OPENCNC3D_RAINTERIOR");
    return e && *e ? e : "ra3d/interior";
}

bool ra3d_interior_read_atlas(Ra3dInterior& I);

bool ra3d_interior_have(void);

/* the floor swap is on: the walls stand in 3D on this mission */
static bool ra3d_interior_swapping(void)
{
    return ra3d_interior_wanted() && ra3d_interior_have();
}

bool ra3d_interior_meshes(void);

void ra3d_interior_dump(void);
