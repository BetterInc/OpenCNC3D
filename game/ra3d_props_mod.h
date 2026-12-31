/* =====================================================================================
 *  ra3d_props_mod.h -- Red Alert's own props under Enhanced: the explosive barrels, the
 *  mines, the interior's crate stacks, the ice floes, the water crate, the flag location
 *  and the barbed-wire fence, each drawn as its remastered model (ra3d/ebld, baked by
 *  tools/ra3d/bake-props.py from the Red Alert lab's approved exports and staged with the
 *  structures by tools/ra3d/stage-structures.py).
 *
 *  Each goes the way its engine kind goes, so almost all of it is the remastered buildings'
 *  own machinery (ebld_mod.h):
 *
 *    - THE BARRELS (BARL, BRL3) are one-cell buildings with their stages: drawn by
 *      ebld_draw_object like any Red Alert structure, and at their death the file's burst
 *      (the drums' pieces thrown) and its explosion (the lab's FBALL1) in place of the
 *      engine's fireball, which stands down for it (ebld_anims_filter). The chain to the
 *      neighbouring barrels is the engine's own (the invisible fire bullets of
 *      BuildingClass::Take_Damage).
 *    - THE MINES (MINV, MINP) are one-cell buildings drawn whole. The 1996 engine never
 *      draws a mine another side laid (RULES.INI Invisible=yes: the layer export clears
 *      the player's bit of its VisibleFlags, which the 3D sprite pass never read), so a
 *      mine the player cannot see is neither its model nor its card (ra3d_mine_hidden,
 *      read off the layer export on every parse). A mine that goes off is deleted by the
 *      engine, which raises its own explosion anim; the model is simply gone.
 *    - THE CRATE STACKS (BOXES01..09, interior) and THE ICE FLOES (ICE01..05, snow) are
 *      terrain objects: drawn whole at the engine's Center_Coord, which is the export's
 *      CenterBase origin, as the reused trees are (ebld_ra_ready claims them through
 *      ra3d_prop_claims). A floe's z 0 is the sea's surface, the ground's height there, as
 *      the sea is laid on the terrain's corners.
 *    - THE WATER CRATE (WWCRATE) and THE FLAG LOCATION (FPLS) are cell overlays, no
 *      objects: on every parse the engine's map lists them (ra3d_cells_from_map), and each
 *      is drawn at its cell's middle as a stand-in terrain object of its type, so its idle
 *      clip plays (the crate's bob, the flag location's pulse, the 1996 frames' own),
 *      started a whole number of frames in from a hash of its cell (ra3d_prop_phase) so two
 *      of them do not move together. The crate's rings are not its model's: it presses on
 *      the sea's wave field as it bobs (ra3d_props_wave_sources, water_mod.h), so they are
 *      the sea's own ripples, as a ship's wake is.
 *    - THE FENCE (FENC) is Red Alert's sixth wall kind, drawn per cell by its connection
 *      nibble like the other walls (draw_walls), its strands cut out, worn at its second
 *      damage level, wrecked when the cell is cleared, and raised by its placement when a
 *      cell of the player's appears (eplc_wall_draw).
 *
 *  Classic never reaches any of it, nor Tiberian Dawn: every test below starts with the Red
 *  Alert module and Enhanced's rule, and the types exist only in Red Alert's files.
 * ===================================================================================== */
#pragma once

/* `raprops 0` draws the 1996 pictures again, for an A/B (set before the mission's first
   tick: a prop already in its stages keeps them) */
extern bool g_ra3dPropsOn;
static bool ra3d_props_on(void) { return g_ra3dPropsOn; }
struct Ra3dPropCell { char type[8]; int x, y; };
extern std::vector<Ra3dPropCell> g_ra3dPropCells;      /* the last parse's */
extern std::set<int> g_ra3dHiddenMines;                /* building ids, the last parse's */
extern int g_ra3dPropCellsDrawn, g_ra3dMinesHidden, g_ra3dMineCardsHidden;

static bool ra3d_prop_cell_type(const char* t)
{
    return t && (!strcmp(t, "WWCRATE") || !strcmp(t, "FPLS"));
}
static bool ra3d_prop_terrain_type(const char* t)
{
    if (!t) return false;
    if (!strncmp(t, "BOXES0", 6)) return t[6] >= '1' && t[6] <= '9' && !t[7];
    if (!strncmp(t, "ICE0", 4)) return t[4] >= '1' && t[4] <= '5' && !t[5];
    return false;
}
static bool ra3d_mine_type(const char* t)
{
    return t && (!strcmp(t, "MINV") || !strcmp(t, "MINP"));
}

/* The model of a prop drawn whole (a terrain object or a cell decoration), or -1: Red
   Alert, the remasters' rule, not Classic, and an intact-only file of the type staged. */
static int ra3d_prop_model(const char* t)
{
    if (!g_raModule || !g_ra3dPropsOn || g_fx.dos_classic || !ebld_rule_now()) return -1;
    const int m = ebld_model_of(t);
    return m >= 0 && g_ebld[(size_t)m].nset == 1 ? m : -1;
}

/* Whether a terrain object (or a cell decoration's stand-in) is drawn as its prop model. */
static bool ra3d_prop_claims(const SimObject& o)
{
    if (o.kind != K_TERRAIN || !(ra3d_prop_terrain_type(o.type) || ra3d_prop_cell_type(o.type)))
        return false;
    const int m = ra3d_prop_model(o.type);
    return m >= 0 && ebld_resident(g_ebld[(size_t)m]);
}

/* The idle clock's head start of a prop drawn without an entry of its own: a whole number of
   its loop's frames, from its cell, as ebld_step gives a terrain object with an entry. */
static float ra3d_prop_phase(const SimObject& o, const EbldClip& C)
{
    if (!g_raModule || !(ra3d_prop_terrain_type(o.type) || ra3d_prop_cell_type(o.type))
        || C.frames <= 0 || !(C.fps > 0.0f))
        return 0.0f;
    const unsigned h = efx_hash(0x4542494Cu, (unsigned)o.cx, (unsigned)o.cy, 0u);
    return (float)(h % (unsigned)C.frames) / C.fps;
}

/* Whether a mine is hidden from the player (its own side's and its allies' are shown). */
static bool ra3d_mine_hidden(const SimObject& o)
{
    return g_raModule && o.kind == K_BUILDING && ra3d_mine_type(o.type)
        && g_ra3dHiddenMines.count(o.id) != 0;
}

SimObject ra3d_prop_object(const Ra3dPropCell& c);

void ra3d_props_draw_cells(int pass);

/* THE WATER CRATE'S RINGS. The sea under Enhanced runs a wave field (water_mod.h, the
   ships' wakes), and a water crate drawn by its model presses on it where it floats, in
   step with its bob: hardest when its loop has it riding lowest (the loop's start), easing
   off and pulling back as it rises, so the field throws off one ring a bob and the rings
   travel, fade and bounce off the shore as the sea's own ripples. The press is the boat
   wake dial's (water_wake; 0 draws no rings, as it draws no wake) times WWCRATE_WAVE_PRESS,
   over a Gaussian as wide as the crate, and it never leaves the hull's white water. */
/* (by eye at the game camera on the shipped settings: at 0.28, the strength of a gunboat's
   press, the rings lie inside the water shader's amplitude window but under the sea's own
   ripple and do not read; at 1.5 they read as rings round the crate with their glints, and
   at 3.5 they glare) */
#define WWCRATE_WAVE_PRESS  1.5f    /* the press at its deepest, in water_wake's units */
#define WWCRATE_WAVE_RADIUS 0.17f   /* cells: the crate's half width */
extern int g_ra3dWaveSources;   /* the last call's count, for the dump */

float ra3d_wwcrate_press(const Ra3dPropCell& c, int frame);

/* Whether a 1996 overlay stands down for its prop model (ra3d_cell_model asks). */
static bool ra3d_prop_cell_model(const char* t)
{
    return ra3d_prop_cell_type(t) && ra3d_prop_model(t) >= 0;
}

void ra3d_props_dump(void);
