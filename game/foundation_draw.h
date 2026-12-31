#ifndef OPENCNC3D_FOUNDATION_DRAW_H
#define OPENCNC3D_FOUNDATION_DRAW_H

bool ra3d_foundation_material(int x,int z,GLuint* texture,float uv[4]);
extern size_t g_foundationDrawn[3];

const std::vector<FoundationStep>& foundation_steps_now();

void foundation_steps_draw(int mode);

#endif
