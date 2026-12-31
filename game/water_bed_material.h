#ifndef OPENCNC3D_WATER_BED_MATERIAL_H
#define OPENCNC3D_WATER_BED_MATERIAL_H
/* Reuse detail from the current map's actual cliff albedo. The saved ground
   matte and land alpha select a solid mineral patch; RGB never classifies rock.
   Only luminance detail tiles vertically. The nearest cliff retains its own
   colour, without repeating a whole painted cliff silhouette below the water.

   The sheet's texels are reached through `px(index)`, which hands back the four bytes
   of texel `index` (row * sheet width + column) of level 0. Two routes supply them:
   the whole sheet read back into memory (water_bed_material_make), or bands of rows
   read as the cells need them (water_bed_material_make_banded). Both run the same
   arithmetic below, statement for statement, so they pick the same patch and build
   the same pattern. */

/* The score of the six-texel square at native (x, z) of cell c, whose ground matte is
   mask slot `slot`; -1 when the square is not all rock. */
template <class Px>
float water_bed_patch_score(const Px& px, const std::vector<unsigned char>& masks, int slot,
                                   const PackCell& c, const PackTex& sheet, int x, int z)
{
    bool rock=true;
    for(int dz=0;dz<6&&rock;dz++)for(int dx=0;dx<6;dx++) {
        if(masks[((size_t)slot*24+z+dz)*24+x+dx]>8){rock=false;break;}
        const int tx=std::max(0,std::min(sheet.w-1,(int)((c.u0+(c.u1-c.u0)*(x+dx+.5f)/24)*sheet.uw)));
        const int tz=std::max(0,std::min(sheet.h-1,(int)((c.v0+(c.v1-c.v0)*(z+dz+.5f)/24)*sheet.uh)));
        if(px((size_t)tz*sheet.w+tx)[3]<250){rock=false;break;}
    }
    if(!rock)return -1.0f;
    float sum=0,sq=0;
    for(int dz=0;dz<6;dz++)for(int dx=0;dx<6;dx++) {
        const int tx=(int)((c.u0+(c.u1-c.u0)*(x+dx+.5f)/24)*sheet.uw),tz=(int)((c.v0+(c.v1-c.v0)*(z+dz+.5f)/24)*sheet.uh);
        const unsigned char* p=px((size_t)tz*sheet.w+tx);const float l=(.299f*p[0]+.587f*p[1]+.114f*p[2])/255;
        sum+=l;sq+=l*l;
    }
    const float variance=sq/36-(sum/36)*(sum/36);
    return 1.0f/(.001f+fabsf(variance-.004f));
}

/* The best square of one cell, in the order the squares are tried: the first of the
   highest score, or false when no square of the cell is all rock. */
template <class Px>
bool water_bed_cell_best(const Px& px, const std::vector<unsigned char>& masks, int slot,
                                const PackCell& c, const PackTex& sheet, float* best, int* bx, int* bz)
{
    bool any=false;
    // A six-native-texel square is one quarter of a cell, large enough to
    // contain source cracks while excluding painted shore water and snow.
    for(int z=1;z<=17;z+=2)for(int x=1;x<=17;x+=2) {
        const float score=water_bed_patch_score(px,masks,slot,c,sheet,x,z);
        if(score<0)continue;
        if(!any || score>*best){*best=score;*bx=x;*bz=z;any=true;}
    }
    return any;
}

/* The ground-matte slot of cell i, or 0 when the cell is not a candidate. */
static int water_bed_slot(size_t i)
{
    const auto& masks=g_terrainGrassMasks.coverage;
    if(i>=g_waterRa.bedMasks.size())return 0;
    const int slot=g_waterRa.bedMasks[i];
    if(slot<=0 || (size_t)(slot+1)*576>masks.size())return 0;
    return slot;
}

/* Where the pattern below reads detail texel (x, z) of the chosen square. */
static void water_bed_detail_at(const PackCell& c,const PackTex& sheet,int bx,int bz,int x,int z,int* tx,int* tz)
{
    const int N=64;
    const float fx=(bx+(x+.5f)*6/N)/24,fz=(bz+(z+.5f)*6/N)/24;
    *tx=(int)((c.u0+(c.u1-c.u0)*fx)*sheet.uw);*tz=(int)((c.v0+(c.v1-c.v0)*fz)*sheet.uh);
}

/* The pattern from the chosen square of cell `chosen`, uploaded as g_waterBedPatternTex. */
template <class Px>
void water_bed_material_finish(const Px& px,const PackTex& sheet,const std::vector<PackCell>& cells,int chosen,int bx,int bz)
{
    const int N=64;std::vector<float> detail(N*N);double mean=0;
    const auto& c=cells[chosen];
    for(int z=0;z<N;z++)for(int x=0;x<N;x++) {
        int tx=0,tz=0;water_bed_detail_at(c,sheet,bx,bz,x,z,&tx,&tz);
        const unsigned char* p=px((size_t)tz*sheet.w+tx);detail[z*N+x]=(.299f*p[0]+.587f*p[1]+.114f*p[2])/255;mean+=detail[z*N+x];
    }
    mean/=N*N;
    // Mirrored quarters give matching values and tangents at all repeat edges.
    // Store source luminance relative to its mean, retaining the real crack
    // contrast rather than flattening the newly exposed vertical cliff sides.
    std::vector<unsigned char> pixels(N*N);
    for(int z=0;z<N;z++)for(int x=0;x<N;x++) {
        const int sx=x<N/2?x*2:(N-1-x)*2,sz=z<N/2?z*2:(N-1-z)*2;
        const float l=.5f*detail[sz*N+sx]/std::max(.02f,(float)mean);
        pixels[z*N+x]=(unsigned char)(std::max(.125f,std::min(1.0f,l))*255+.5f);
    }
    glGenTextures(1,&g_waterBedPatternTex);glBindTexture(GL_TEXTURE_2D,g_waterBedPatternTex);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D,0,GL_LUMINANCE,N,N,0,GL_LUMINANCE,GL_UNSIGNED_BYTE,pixels.data());glBindTexture(GL_TEXTURE_2D,0);
    fprintf(stderr,"WATER|bed-material|source-cell=%d,%d|native-patch=%d,%d,6,6|explicit-rock-matte|detail=64x64|colour=local-cliff\n",c.x,c.y,bx,bz);
}

void water_bed_material_make(const std::vector<unsigned char>& atlas,
                                    const PackTex& sheet,const std::vector<PackCell>& cells);

void water_bed_material_make_banded(GlBandReader& rd,const PackTex& sheet,const std::vector<PackCell>& cells,
                                           int rows,void (*held)(long long));
#endif
