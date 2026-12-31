/* ---------------------------------------------------------------------------------- *
 *  THE CELL-DECORATION WRECK: the one structural model in the cartridge that no pack
 *  baked and nothing drew.
 *
 *  WHAT IT IS. Model-table slot 205, display list dl_012DBC8, scene-graph node
 *  RAM 0x801B8518: 74 vertices and 60 triangles of grey faceted airframe lying broken
 *  on the ground. THE CARTRIDGE NEVER NAMES IT, and the shape of that fact was written
 *  down wrong before, so it is stated here as measured, with the measurement itself
 *  committed as tools/bakery/name_catalogue.py rather than left to be re-derived.
 *
 *  The model-name catalogue is a word array of RAM pointers at ROM 0x1DE8FC indexed by
 *  model-table slot, and ITS ENTRY FOR SLOT 205 IS ZERO. It was described in this tree as
 *  "100 names at ROM 0x1B70F8" covering "slots 10..161 only", and that sentence has to be
 *  taken apart rather than simply replaced. 0x1B70F8 is the address of nothing: the name
 *  blob starts at ROM 0x1B7000 and 14 named slots (142, 143, 144 and 151..161) point
 *  BELOW 0x1B70F8. "100 names" is not the count: over slots 10..161 the array points at
 *  83 distinct strings, and over the whole array to slot 512, 115. And "slots 10..161" is
 *  true of the LOOKUP but false of the ARRAY: the model-name lookup at RAM 0x801D19B4
 *  really does stop at 152 entries, which is exactly 10..161 and is recorded elsewhere in
 *  cnc_eyes.cpp, while the array itself keeps naming slots at 249..264, 277..279,
 *  308..314, 319 and 332..334, which are the front end's BRF_* scene roots. Reading the
 *  lookup's bound as the array's extent is what put slot 205 "past the end" rather than
 *  where it is, which is at a zero entry inside the array. Whichever way the tail is
 *  counted, slot 205 stays nameless, which is the point. Reproduce the whole scan with
 *  tools/bakery/name_catalogue.py. So the mesh is baked and referred to here under the
 *  name of the PC TEMPLATE it stands in for, "P04", and the full evidence sits in its
 *  entry in tools/bakery/support/unit_models.json.
 *
 *  WHY IT DRAWS FROM THE TERRAIN AND NOT FROM AN OBJECT. The cartridge keeps one
 *  cell-decoration draw table at RAM 0x8020FF58, 39 records of {mode, descriptor}.
 *  Entry 38 is {195, -1}, and 195 + 10 is model slot 205, the same +10 bias the walls
 *  and terrain use. No OverlayType and no SmudgeType registers draw index 38: the
 *  loader at RAM 0x801E5190 finds the N64 tile slot whose PC (template, icon) pair is
 *  (70, 0), and the draw loop at RAM 0x801FB044 forces index 38 on any cell carrying
 *  that tile. PC template 70 is TEMPLATE_PATCH4, declared in EA's GPL source as
 *  Patch4(TEMPLATE_PATCH4, THEATERF_TEMPERATE | THEATERF_DESERT, "P04", ...), a 1x1
 *  rock patch. So on the PC the cell is a flat grey rock patch and on the console it
 *  is a three-dimensional wreck standing on it.
 *
 *  HOW THIS SIDE FINDS THOSE CELLS. GAME_STATE_STATIC_MAP hands back one
 *  CNCStaticCellStruct per cell with TemplateTypeName built as "<IniName>_i<icon>.tga"
 *  (dllinterface.cpp), which is exactly "P04_i0.tga" here, and IconNumber beside it.
 *  CellClass::Get_Template_Info always returns true, so the array is DENSE and
 *  row-major over the exported rect: index i is cell
 *  (MapCellX + i % MapCellWidth, MapCellY + i / MapCellWidth). Measured against the
 *  shipped brain: SCG10EA yields exactly two, at (18,32) and (38,44), which is what
 *  that map's own baked terrain data says, and SCB33EA yields fourteen.
 *
 *  AND THE READ IS CHECKED BEFORE IT IS BELIEVED. StaticCells is the only field of
 *  CNCMapDataStruct that sits AFTER ScenarioName, and ScenarioName is declared
 *  char[_MAX_FNAME + _MAX_EXT] -- macros the brain takes from its own wwstd.h and this
 *  host has to state for itself, because the brain's public header does not carry
 *  them. Get them wrong and every field before ScenarioName still reads correctly
 *  while this one is skewed by the difference and returns nothing but garbage, with no
 *  crash and no complaint. wreck_layout_ok() therefore locates the array the brain
 *  ACTUALLY wrote, compares it with the offset this build compiled, prints both, and
 *  refuses to scan if they differ. It is a check, not a correction: a hardcoded offset
 *  would paper over a header disagreement that would go on to bite the next field
 *  anybody adds past ScenarioName. Neither this file nor the gate names the number that
 *  offset comes out to, because the number is platform dependent by construction
 *  (255 + 8 off Windows, 256 + 256 on it) and a build that legitimately computes a
 *  different one is still correct. AGREEMENT is the assertion, not a value.
 * ---------------------------------------------------------------------------------- */

/* The cells this scenario places one on, in absolute cell coordinates, the same frame
   g_walls and the shroud use. Filled once at scenario start; the terrain does not
   change under it. */
struct WreckCell { int x, y; };
extern std::vector<WreckCell> g_wrecks;

/* Off switches, in the shape the other passes use: one for the feature and one for the
   mesh lookup's one-time cache. */
extern bool g_wreckDraw;
extern int  g_wreckMesh;      /* -2 not looked up yet, -1 looked up and absent */

/* THE PACK CODE. The bake names this mesh after the PC template, for the reason at the
   top of this file: the cartridge has no name of its own to use. */
#define WRECK_TYPE_CODE "P04"

/* HOW FAR ABOVE THE GROUND THE MODEL SITS: not at all, and it is a named constant so
   that the number the pass uses and the number the dump prints cannot drift apart.
   draw_mesh already stands a model on terrain_y under its anchor and adds this on top,
   in WORLD CELLS, so anything but zero floats the airframe. That is not hypothetical:
   a sibling gate once reported green with a crate lifted half a cell into the air,
   because it asserted only that a mesh had been drawn. The gate below asserts where the
   pixels landed relative to the ground point printed here. */
static const float WRECK_YLIFT = 0.0f;

size_t wreck_brain_cells_offset(const CNCMapDataStruct& md);

bool wreck_layout_ok(const CNCMapDataStruct& md);

bool wreck_is_our_cell(const CNCStaticCellStruct& c);

void wreck_scan(const CNCMapDataStruct& md);

int wreck_mesh(void);

/* The one predicate this pass applies, written once so that the draw and the dump can
   never answer differently about the same cell. */
static bool wreck_cell_visible(const WreckCell& c, int mi)
{
    return g_wreckDraw && mi >= 0 && cell_shown(c.x, c.y)
           && !shroud_cell_hidden(c.x, c.y);
}

void wreck_draw(void);

void wreck_dump(int fbw, int fbh);
