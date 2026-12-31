/* Private user-map effect gallery. Uses production animation recipes and the same
   pools, materials and post chain as battle effects; never mutates engine state. */
#pragma once
struct EffectsLabCell { int type; const char* name; float x,z; };
extern std::vector<EffectsLabCell> g_effectsLabCells;
extern int g_effectsLabOn,g_effectsLabStart;
