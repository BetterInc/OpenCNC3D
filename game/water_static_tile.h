#ifndef CNC3D_WATER_STATIC_TILE_H
#define CNC3D_WATER_STATIC_TILE_H
std::vector<unsigned char> water_static_tile(const std::vector<unsigned char>& rgb,int side,int cell);
void water_static_composite(unsigned char* rgba,int cell,size_t row,
        const std::vector<unsigned char>& tile,const unsigned char* land,size_t landRow,int landStep);
#endif
