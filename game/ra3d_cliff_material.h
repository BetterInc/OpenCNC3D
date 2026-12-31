#ifndef OPENCNC3D_RA3D_CLIFF_MATERIAL_H
#define OPENCNC3D_RA3D_CLIFF_MATERIAL_H
size_t ra3d_cliff_dry_material(std::vector<unsigned char>& rgb,
        const std::vector<unsigned char>& wet,int w,int h,int scale,
        std::vector<unsigned char>* repaired=NULL);
size_t ra3d_cliff_strip_material(unsigned char* rgba,int cell,int margin,int side,
        const std::vector<unsigned char>& edge,const std::vector<unsigned char>& mask);
#endif
