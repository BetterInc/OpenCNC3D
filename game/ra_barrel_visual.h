#ifndef OPENCNC3D_RA_BARREL_VISUAL_H
#define OPENCNC3D_RA_BARREL_VISUAL_H
#include <string.h>

/* User runtime size override, 25 October 2026: RA3D barrels "40% smaller".
   Runtime presentation only. Both committed barrel models (all three sets) have
   this native base height. Preserve that ground contact while making each dimension
   40 percent smaller, without moving the engine anchor or changing its occupied cell. */
static const float RA_BARREL_VISUAL_SCALE = 0.60f;
static const float RA_BARREL_VISUAL_BASE_Y = -8.192f;

bool ra_barrel_visual_matrix(bool redAlert, bool enhanced, bool classic,
                                   const char* meshName, bool shadowPlate,
                                   bool alreadyApplied, const float* before, float* after);
#endif
