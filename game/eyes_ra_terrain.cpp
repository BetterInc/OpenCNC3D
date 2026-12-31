/* eyes_ra_terrain.cpp -- Red Alert ground in 3D.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- ra3d_terrain.h ---------- */

bool g_ra3dSeamsTried = false;
unsigned g_ra3dSheetGen = 0;

int ra3d_name_id(const char* name)
{
    std::unordered_map<std::string, int>::const_iterator it = g_ra3d.nameOf.find(name);
    if (it != g_ra3d.nameOf.end()) return it->second;
    const int id = (int)g_ra3d.names.size();
    g_ra3d.names.push_back(name);
    g_ra3d.nameOf[name] = id;
    return id;
}

/* A pack beside the module, in the repository's art folder for a repository run, or
   named outright by an environment variable ("off" turns it off). */
const char* ra3d_pack_path(const char* env, const char* stem, char th,
                                  char* buf, size_t n)
{
    const char* e = getenv(env);
    if (e && (!strcmp(e, "off") || !strcmp(e, "none"))) return NULL;
    if (e && *e) return e;
    const char* TH = ra3d_theater_name(th);
    for (int w = 0; w < 3; w++) {
        if (w == 0) snprintf(buf, n, "ra3d/%s_RA_%s.pack", stem, TH);
        else snprintf(buf, n, "%sart/remaster/textures/RA_%s/%s_RA_%s.pack",
                      w == 2 ? "../" : "", TH, stem, TH);
        if (rt_override_exists(buf)) return buf;
    }
    return NULL;
}

std::vector<unsigned char> ra3d_read_file(const char* path)
{
    std::vector<unsigned char> d;
    FILE* f = fopen(path, "rb");
    if (!f) return d;
    if (fseek(f, 0, SEEK_END) == 0) {
        const long n = ftell(f);
        if (n > 0 && n < 400L * 1024 * 1024 && fseek(f, 0, SEEK_SET) == 0) {
            d.resize((size_t)n);
            if (fread(&d[0], 1, d.size(), f) != d.size()) d.clear();
        }
    }
    fclose(f);
    return d;
}

/* One slot's RGB and alpha into the RGBA sheet, its gutter replicated outward
   (rt_place's layout, and the slot's column out of this sheet's own width). A NULL alpha
   is solid ground. */
void ra3d_place(std::vector<unsigned char>& sheet, int slot, const unsigned char* rgb,
                       const unsigned char* alpha)
{
    const Ra3dGround& G = g_ra3d;
    const int x0 = (slot % G.cols) * G.pitch + G.gutter, y0 = (slot / G.cols) * G.pitch + G.gutter;
    const int ts = G.ts, g = G.gutter;
    for (int y = -g; y < ts + g; y++) {
        const int sy = y < 0 ? 0 : y >= ts ? ts - 1 : y;
        unsigned char* d = &sheet[((size_t)(y0 + y) * G.w + x0 - g) * 4];
        for (int x = -g; x < ts + g; x++) {
            const int sx = x < 0 ? 0 : x >= ts ? ts - 1 : x;
            memcpy(d, rgb + ((size_t)sy * ts + sx) * 3, 3);
            d[3] = alpha ? alpha[(size_t)sy * ts + sx] : 255;
            d += 4;
        }
    }
}

/* The 1995 tile for a template cell, RGB at 24 texels, or false. */
bool ra3d_tile_rgb(char th, const char* name, int icon, unsigned char out[24 * 24 * 3])
{
    char exported[40];
    snprintf(exported, sizeof exported, "%s_i%d.tga", name, icon);
    const RaClassicTile* t = ra2d_find_tile(th, exported, icon);
    if (!t) return false;
    const unsigned char* pal = g_raTilePal[th == 'S' ? 0 : th == 'I' ? 2 : 1];
    for (int i = 0; i < 24 * 24; i++) memcpy(out + i * 3, pal + t->pixels[i] * 3, 3);
    return true;
}

/* A 3x3 majority (the tile's edge replicated outward): what the shore art dithers into
   the sand and the sea flecks into the surf goes to whichever side surrounds it. */
void ra3d_cut_majority(unsigned char m[576])
{
    unsigned char o[576];
    for (int y = 0; y < 24; y++)
        for (int x = 0; x < 24; x++) {
            int n = 0;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) {
                    const int yy = y + dy < 0 ? 0 : y + dy > 23 ? 23 : y + dy;
                    const int xx = x + dx < 0 ? 0 : x + dx > 23 ? 23 : x + dx;
                    n += m[yy * 24 + xx];
                }
            o[y * 24 + x] = n >= 5 ? 1 : 0;
        }
    memcpy(m, o, 576);
}

/* Islands of `val` smaller than eight texels that do not reach the tile's edge become
   the other side: a speck of sea in the snow, a fleck of foam out at sea. One that
   reaches the edge may continue into the next cell, so it stays. */
void ra3d_cut_specks(unsigned char m[576], unsigned char val)
{
    unsigned char seen[576];
    memset(seen, 0, sizeof seen);
    int stack[576], comp[576];
    for (int s0 = 0; s0 < 576; s0++) {
        if (m[s0] != val || seen[s0]) continue;
        int sp = 0, nc = 0;
        bool edge = false;
        stack[sp++] = s0; seen[s0] = 1;
        while (sp) {
            const int c = stack[--sp];
            comp[nc++] = c;
            const int x = c % 24, y = c / 24;
            if (x == 0 || y == 0 || x == 23 || y == 23) edge = true;
            const int nb[4] = { x > 0 ? c - 1 : -1, x < 23 ? c + 1 : -1,
                                y > 0 ? c - 24 : -1, y < 23 ? c + 24 : -1 };
            for (int k = 0; k < 4; k++)
                if (nb[k] >= 0 && !seen[nb[k]] && m[nb[k]] == val) { seen[nb[k]] = 1; stack[sp++] = nb[k]; }
        }
        if (!edge && nc < 8)
            for (int k = 0; k < nc; k++) m[comp[k]] = val ? 0 : 1;
    }
}

/* The water in one template cell's 1995 tile: 1 water, 0 land; the count of water texels. */
int ra3d_water_cut(char th, const char* name, int icon, unsigned char out[576])
{
    memset(out, 0, 576);
    if (th == 'I' || !ra3d_water_family(name)) return 0;
    char exported[40];
    snprintf(exported, sizeof exported, "%s_i%d.tga", name, icon);
    const RaClassicTile* t = ra2d_find_tile(th, exported, icon);
    if (!t) return 0;
    for (int i = 0; i < 576; i++) out[i] = ra3d_water_index(t->pixels[i]) ? 1 : 0;
    ra3d_cut_majority(out);
    ra3d_cut_majority(out);
    ra3d_cut_specks(out, 1);
    ra3d_cut_specks(out, 0);
    int n = 0;
    for (int i = 0; i < 576; i++) n += out[i];
    return n;
}

/* A slot's alpha at the sheet's cell size: the cut bilinear up to it (rt_alpha_up's
   sampling), thresholded at the half, and ramped from that line out over the water by
   WATER_SOFT_RADIUS texels of the 1995 cell, scaled to this one: the width of Tiberian
   Dawn's soft coast, laid on the water side, where Red Alert's texels are its painted
   water (water_soft_ramp says why). */
void ra3d_water_alpha(const unsigned char cut[576], int ts, unsigned char* alpha)
{
    std::vector<unsigned char> solid((size_t)ts * ts), hole((size_t)ts * ts);
    for (int y = 0; y < ts; y++) {
        const float fy = ((float)y + 0.5f) * 24.0f / (float)ts - 0.5f;
        const int y0 = (int)(fy < 0 ? 0 : fy), y1 = y0 + 1 < 24 ? y0 + 1 : 23;
        const float wy = fy - (float)y0 < 0 ? 0.0f : fy - (float)y0;
        for (int x = 0; x < ts; x++) {
            const float fx = ((float)x + 0.5f) * 24.0f / (float)ts - 0.5f;
            const int x0 = (int)(fx < 0 ? 0 : fx), x1 = x0 + 1 < 24 ? x0 + 1 : 23;
            const float wx = fx - (float)x0 < 0 ? 0.0f : fx - (float)x0;
            const float a00 = cut[y0 * 24 + x0] ? 0.0f : 255.0f, a01 = cut[y0 * 24 + x1] ? 0.0f : 255.0f;
            const float a10 = cut[y1 * 24 + x0] ? 0.0f : 255.0f, a11 = cut[y1 * 24 + x1] ? 0.0f : 255.0f;
            const float top = a00 + (a01 - a00) * wx, bot = a10 + (a11 - a10) * wx;
            const unsigned char a = (unsigned char)(top + (bot - top) * wy + 0.5f);
            solid[(size_t)y * ts + x] = a >= 128 ? 1 : 0;
            hole[(size_t)y * ts + x] = a >= 128 ? 0 : 1;
        }
    }
    water_soft_ramp(&solid[0], &hole[0], ts, ts, WATER_SOFT_RADIUS * (float)ts / 24.0f,
                    alpha, (size_t)ts, 1, true);
}

/* Snow's 144px shore paintings move the water edge relative to the 24px native
   cut. Keep that original cut authoritative, then remove only painted blue/foam
   connected to its water. Work across the complete template, including icon
   boundaries, so a cell edge cannot terminate a mask or its feather. The saved
   Snow rock matte is deliberately NOT a land mask: it includes painted water. */
void ra3d_snow_coast_alpha(const Ra3dGround& G,
        const std::vector<const unsigned char*>& pixels,
        const std::vector<unsigned char>& used,
        std::vector<std::vector<unsigned char> >& result,
        std::vector<std::vector<unsigned char> >* featherRGB)
{
    std::map<std::string,std::vector<int> > groups;
    for(size_t s=0;s<G.slot.size();s++) {
        const Ra3dSlot& sl=G.slot[s];const char* name=G.names[sl.name].c_str();
        if(pixels[s] && ra3d_water_family(name))groups[std::string(name)+"/"+std::to_string(sl.var)].push_back((int)s);
    }
    long extra=0,nativeCount=0,extendedRGB=0;int authored=0;
    for(const auto& group:groups) {
        bool needed=false;int cw=1,ch=1;
        for(int s:group.second){needed|=used[s]!=0;cw=std::max(cw,G.slot[s].w);ch=std::max(ch,G.slot[s].h);}
        if(!needed || cw>16 || ch>16)continue;
        const int w=cw*G.ts,h=ch*G.ts;const size_t size=(size_t)w*h;
        std::vector<unsigned char> candidate(size,0),wet(size,0),solid(size,1),alpha(size,255),occupied(size,0);
        std::vector<int> queue;queue.reserve(size/2);
        for(int slot:group.second) {
            const Ra3dSlot& sl=G.slot[slot];if(sl.icon<0 || sl.icon>=cw*ch)continue;
            unsigned char cut[576];ra3d_water_cut('S',G.names[sl.name].c_str(),sl.icon,cut);
            const int x0=(sl.icon%cw)*G.ts,y0=(sl.icon/cw)*G.ts;
            for(int y=0;y<G.ts;y++)for(int x=0;x<G.ts;x++) {
                const size_t at=(size_t)(y0+y)*w+x0+x,src=((size_t)y*G.ts+x)*3;
                occupied[at]=1;
                const unsigned char* rgb=pixels[slot]+src;
                const bool native=cut[(y*24/G.ts)*24+x*24/G.ts]!=0;
                // The template/native seed owns topology; chroma only extends a
                // connected water component, never classifies arbitrary ground.
                const int r=rgb[0],g=rgb[1],b=rgb[2];
                const bool blue=b-r>=8 && b-g>=-6;
                const bool foam=b-r>=2 && b-g>=0 && r+g+b>=540;
                candidate[at]=(native || blue || foam)?1:0;
                if(native){wet[at]=1;queue.push_back((int)at);nativeCount++;}
            }
        }
        for(size_t q=0;q<queue.size();q++) {
            const int at=queue[q],x=at%w,y=at/w;
            const int nb[4]={x?at-1:-1,x+1<w?at+1:-1,y?at-w:-1,y+1<h?at+w:-1};
            for(int k=0;k<4;k++)if(nb[k]>=0 && candidate[nb[k]] && !wet[nb[k]]){
                wet[nb[k]]=1;queue.push_back(nb[k]);extra++;
            }
        }
        // Missing native icons are open continuation, not an invented solid wall
        // at the edge of a used water icon. Apply after the connected colour flood.
        for(size_t j=0;j<size;j++){if(!occupied[j])wet[j]=1;solid[j]=wet[j]?0:1;}
        water_soft_ramp(solid.data(),wet.data(),w,h,WATER_SOFT_RADIUS*(float)G.ts/24.0f,
                        alpha.data(),(size_t)w,1,true);
        /* The wet-side colour feather is terrain showing through translucent
           alpha. Its RGB must extend the adjacent land, not a static blue water
           painting on the bank's raised geometry. Work across the same complete
           template as the alpha, preserving opaque land and fully clear water
           pixels (the latter remain the original painted sea floor). */
        std::vector<int> nearLand, slotForIcon;
        if (featherRGB) {
            bool hasLand=false;for(size_t j=0;j<size;j++)hasLand|=solid[j]&&occupied[j];
            if (hasLand) {
                std::vector<float> distance(size);nearLand.resize(size);
                water_edt_2d(solid.data(),distance.data(),nearLand.data(),w,h);
                slotForIcon.assign((size_t)cw*ch,-1);
                for(int slot:group.second)if(G.slot[slot].icon>=0&&G.slot[slot].icon<cw*ch)
                    slotForIcon[G.slot[slot].icon]=slot;
            }
        }
        for(int slot:group.second)if(used[slot]) {
            const Ra3dSlot& sl=G.slot[slot];if(sl.icon<0 || sl.icon>=cw*ch)continue;
            const int x0=(sl.icon%cw)*G.ts,y0=(sl.icon/cw)*G.ts;
            result[slot].resize((size_t)G.ts*G.ts);
            for(int y=0;y<G.ts;y++)memcpy(result[slot].data()+(size_t)y*G.ts,
                alpha.data()+(size_t)(y0+y)*w+x0,G.ts);
            if(featherRGB && !nearLand.empty())for(int y=0;y<G.ts;y++)for(int x=0;x<G.ts;x++) {
                const size_t at=(size_t)(y0+y)*w+x0+x;
                if(!alpha[at] || alpha[at]>=128)continue;
                const int nearest=nearLand[at];if(nearest<0)continue;
                const int lx=nearest%w,ly=nearest/w,landSlot=slotForIcon[(ly/G.ts)*cw+lx/G.ts];
                if(landSlot<0)continue;
                std::vector<unsigned char>& rgb=(*featherRGB)[slot];
                if(rgb.empty())rgb.assign(pixels[slot],pixels[slot]+(size_t)G.ts*G.ts*3);
                memcpy(rgb.data()+((size_t)y*G.ts+x)*3,
                       pixels[landSlot]+((size_t)(ly%G.ts)*G.ts+lx%G.ts)*3,3);
                extendedRGB++;
            }
            authored++;
        }
    }
    fprintf(stderr,"RA3D|snow-coast|native-water=%ld|connected-painted-water=%ld|cells=%d|whole-template=1|feather-rgb-pixels=%ld\n",nativeCount,extra,authored,extendedRGB);
}

/* ---------- ra3d_cliff_material.h ---------- */

/* Remove the static surf drawn inside cliff albedo. Native coast coverage is
   immutable; only RGB in a narrow authored-water neighbourhood is repaired.
   The caller assembles the whole template before invoking this operation. */
size_t ra3d_cliff_dry_material(std::vector<unsigned char>& rgb,
        const std::vector<unsigned char>& wet,int w,int h,int scale,
        std::vector<unsigned char>* repaired)
{
    const size_t size=(size_t)w*h;if(rgb.size()!=size*3||wet.size()!=size)return 0;
    bool hasWater=false;for(unsigned char v:wet)hasWater|=v!=0;if(!hasWater)return 0;
    std::vector<float> distance(size);std::vector<int> nearest(size);
    water_edt_2d(wet.data(),distance.data(),nearest.data(),w,h);
    std::vector<unsigned char> mask(size,0),white(size,0),land(size,0);
    const float radius=(float)(4*scale);
    std::vector<int> queue;
    for(size_t i=0;i<size;i++) {
        if(distance[i]>radius)continue;
        const int r=rgb[i*3],g=rgb[i*3+1],b=rgb[i*3+2];
        if(b-r>=7 && b-g>=-7){mask[i]=1;queue.push_back((int)i);}
        white[i]=r+g+b>=510 && std::max(r,std::max(g,b))-std::min(r,std::min(g,b))<75 && b-r>=-12;
    }
    // Foam is a thin fringe attached to blue paint, never a white Snow region.
    size_t first=0,last=queue.size();
    for(int ring=0;ring<std::max(2,scale);ring++) {
        for(size_t q=first;q<last;q++) {
            const int i=queue[q],x=i%w,y=i/w,nb[4]={x?i-1:-1,x+1<w?i+1:-1,y?i-w:-1,y+1<h?i+w:-1};
            for(int j:nb)if(j>=0&&!mask[j]&&white[j]){mask[j]=1;queue.push_back(j);}
        }
        first=last;last=queue.size();
    }
    if(queue.empty())return 0;
    bool hasLand=false;for(size_t i=0;i<size;i++){land[i]=!wet[i]&&!mask[i];hasLand|=land[i]!=0;}if(!hasLand)return 0;
    water_edt_2d(land.data(),distance.data(),nearest.data(),w,h);
    std::vector<unsigned char> fill(rgb);
    for(int i:queue)if(nearest[i]>=0)memcpy(&fill[(size_t)i*3],&rgb[(size_t)nearest[i]*3],3);
    // Harmonic continuation removes nearest-donor streaks. Fixed boundary values
    // come only from actual dry material; painted water cannot bleed back in.
    for(int pass=0;pass<24;pass++)for(size_t q=0;q<queue.size();q++) {
        const int i=queue[pass&1?queue.size()-1-q:q],x=i%w,y=i/w,nb[4]={x?i-1:-1,x+1<w?i+1:-1,y?i-w:-1,y+1<h?i+w:-1};
        int sum[3]={0,0,0},n=0;
        for(int j:nb)if(j>=0&&(land[j]||mask[j])){for(int c=0;c<3;c++)sum[c]+=fill[(size_t)j*3+c];n++;}
        if(n)for(int c=0;c<3;c++)fill[(size_t)i*3+c]=(unsigned char)((sum[c]+n/2)/n);
    }
    for(int i:queue)memcpy(&rgb[(size_t)i*3],&fill[(size_t)i*3],3);
    if(repaired)*repaired=mask;
    return queue.size();
}

/* A join must not paint the removed surf back over the neighbouring cell.
   Recolour only surf-coloured strip pixels whose corresponding source edge was
   repaired. The authored blend alpha and every other strip pixel stay exact. */
size_t ra3d_cliff_strip_material(unsigned char* rgba,int cell,int margin,int side,
        const std::vector<unsigned char>& edge,const std::vector<unsigned char>& mask)
{
    size_t changed=0;
    for(int y=0;y<(side?margin:cell);y++)for(int x=0;x<(side?cell:margin);x++) {
        const int j=side?x:y;if(!mask[j])continue;
        unsigned char* q=rgba+((size_t)y*(side?cell:margin)+x)*4;
        const int r=q[0],g=q[1],b=q[2];
        const bool blue=b-r>=7&&b-g>=-7;
        const bool white=r+g+b>=510&&std::max(r,std::max(g,b))-std::min(r,std::min(g,b))<75&&b-r>=-12;
        if(blue||white){memcpy(q,&edge[(size_t)j*3],3);changed++;}
    }
    return changed;
}

/* ---------- ra3d_terrain.h ---------- */

/* Repair each complete shore-cliff template, including cell/variant boundaries.
   The original sheet remains available for water-FX-off and Classic rendering. */
void ra3d_cliff_material_sheet(Ra3dGround& G,std::vector<unsigned char>& sheet)
{
    std::map<std::string,std::vector<int> > groups;
    for(size_t i=0;i<G.slot.size();i++){const auto& sl=G.slot[i];const char* n=G.names[sl.name].c_str();
        if(!strncmp(n,"WC",2)||!strncmp(n,"RC",2))groups[std::string(n)+"/"+std::to_string(sl.var)].push_back((int)i);}
    size_t changed=0;int repairedTemplates=0;
    for(const auto& g:groups){int cw=1,ch=1;for(int slot:g.second){cw=std::max(cw,G.slot[slot].w);ch=std::max(ch,G.slot[slot].h);}if(cw>16||ch>16)continue;
        const int w=cw*G.ts,h=ch*G.ts;std::vector<unsigned char> rgb((size_t)w*h*3,0),wet((size_t)w*h,1);
        for(int slot:g.second){const auto& sl=G.slot[slot];if(sl.icon<0||sl.icon>=cw*ch)continue;unsigned char cut[576];ra3d_water_cut(G.theater,G.names[sl.name].c_str(),sl.icon,cut);
            const int sx=(slot%G.cols)*G.pitch+G.gutter,sy=(slot/G.cols)*G.pitch+G.gutter,ox=(sl.icon%cw)*G.ts,oy=(sl.icon/cw)*G.ts;
            for(int y=0;y<G.ts;y++)for(int x=0;x<G.ts;x++){const size_t at=(size_t)(oy+y)*w+ox+x;memcpy(&rgb[at*3],&sheet[((size_t)(sy+y)*G.w+sx+x)*4],3);wet[at]=cut[(y*24/G.ts)*24+x*24/G.ts];}}
        std::vector<unsigned char> mask;const size_t n=ra3d_cliff_dry_material(rgb,wet,w,h,G.ts/24,&mask);if(!n)continue;changed+=n;repairedTemplates++;
        for(int slot:g.second){const auto& sl=G.slot[slot];if(sl.icon<0||sl.icon>=cw*ch)continue;
            const int sx=(slot%G.cols)*G.pitch+G.gutter,sy=(slot/G.cols)*G.pitch+G.gutter,ox=(sl.icon%cw)*G.ts,oy=(sl.icon/cw)*G.ts;
            std::vector<unsigned char>& repaired=G.cliffRepair[slot];repaired.resize((size_t)G.ts*G.ts);
            for(int y=0;y<G.ts;y++)for(int x=0;x<G.ts;x++)repaired[(size_t)y*G.ts+x]=mask[(size_t)(oy+y)*w+ox+x];
            for(int y=-G.gutter;y<G.ts+G.gutter;y++)for(int x=-G.gutter;x<G.ts+G.gutter;x++){const int px=std::max(0,std::min(G.ts-1,x)),py=std::max(0,std::min(G.ts-1,y));
                memcpy(&sheet[((size_t)(sy+y)*G.w+sx+x)*4],&rgb[((size_t)(oy+py)*w+ox+px)*3],3);}}
    }
    fprintf(stderr,"RA3D|cliff-material|theater=%c|templates=%d|repaired-rgb=%zu|alpha-unchanged=1|whole-template=1\n",G.theater,repairedTemplates,changed);
}

/* Extend actual opaque bank material through the complete native colour feather.
   Unused slots deliberately have no prepared coast alpha, so their painted water
   must not masquerade as an opaque donor. Their missing logical icons stay absent;
   available icons on either side of a cell join still share one template solve. */
void ra3d_coast_feather_sheet(const Ra3dGround& G,
        const std::vector<unsigned char>& used,std::vector<unsigned char>& sheet)
{
    std::map<std::string,std::vector<int> > groups;
    for(size_t s=0;s<G.slot.size();++s) {
        const Ra3dSlot& sl=G.slot[s];
        if(used[s] && ra3d_water_family(G.names[sl.name].c_str()))
            groups[std::to_string(sl.name)+"/"+std::to_string(sl.var)].push_back((int)s);
    }
    size_t changed=0,targets=0;int templates=0;
    for(const auto& group:groups) {
        int cw=1,ch=1;
        for(int s:group.second){cw=std::max(cw,G.slot[s].w);ch=std::max(ch,G.slot[s].h);}
        if(cw>16 || ch>16)continue;
        std::vector<WaterCoastFeatherRegion> regions;
        for(int s:group.second) {
            const Ra3dSlot& sl=G.slot[s];if(sl.icon<0 || sl.icon>=cw*ch)continue;
            const int x=(s%G.cols)*G.pitch+G.gutter,y=(s/G.cols)*G.pitch+G.gutter;
            unsigned char* px=&sheet[((size_t)y*G.w+x)*4];
            regions.push_back({px,px+3,(size_t)G.w*4,(size_t)G.w*4,4,4,
                               (sl.icon%cw)*G.ts,(sl.icon/cw)*G.ts,G.ts,G.ts});
            for(int yy=0;yy<G.ts;++yy)for(int xx=0;xx<G.ts;++xx) {
                const unsigned char a=px[((size_t)yy*G.w+xx)*4+3];targets+=a>0&&a<255;
            }
        }
        const size_t count=water_coast_feather_template(regions,cw*G.ts,ch*G.ts);
        if(!count)continue;
        changed+=count;++templates;
        for(int s:group.second)water_coast_gutter(sheet,G.w,G.h,
            (s%G.cols)*G.pitch+G.gutter,(s/G.cols)*G.pitch+G.gutter,G.ts,G.ts);
    }
    fprintf(stderr,"RA3D|coast-feather|theater=%c|templates=%d|rgb-pixels=%zu|unresolved=%zu|whole-template=1|alpha-and-opaque-unchanged=1\n",
            G.theater,templates,changed,targets-changed);
}

void ra3d_free(void)
{
    ra3d_cache_free();
    ra3d_tex_delete(&g_ra3d.tex);
    ra3d_tex_delete(&g_ra3d.dryTex);
    ra3d_tex_delete(&g_ra3d.drySeamL);
    ra3d_tex_delete(&g_ra3d.drySeamT);
    g_ra3d = Ra3dGround();
    /* the sea's source goes with the sheet; its one white texel is kept for the next */
    if (g_waterRa.base) glDeleteTextures(1, &g_waterRa.base);
    const GLuint white = g_waterRa.white;
    g_waterRa = WaterRaSource();
    g_waterRa.white = white;
    ra3d_tex_delete(&g_ra3dSeams.texL);
    ra3d_tex_delete(&g_ra3dSeams.texT);
    g_ra3dSeams = TerrainSeams();
    g_ra3dSeamsTried = false;
}

/* THE SEA'S BASE: the open water Red Alert's ground paints, as one repeating texture.
   W2 is the 2x2 sea (icons 0..3 left to right, top to bottom), so its four paintings
   make one 2-cell tile; a set without it takes W1, one cell. Each painting is the set's
   own (the pack's at its size, else the 1995 tile enlarged), as the ground draws it. */
bool ra3d_water_base(const std::vector<const unsigned char*>& pixels,
                            std::vector<unsigned char>& out, int* side, const char** what)
{
    const Ra3dGround& G = g_ra3d;
    const int ts = G.ts;
    std::vector<unsigned char> tile(24 * 24 * 3), rgb((size_t)ts * ts * 3);
    auto painting = [&](const char* name, int icon, int* fromPack) -> bool {
        std::unordered_map<std::string, int>::const_iterator it = G.slotOf.find(ra3d_key(name, icon, 0));
        if (it != G.slotOf.end() && pixels[it->second]) {
            memcpy(&rgb[0], pixels[it->second], rgb.size());
            (*fromPack)++;
            return true;
        }
        if (!ra3d_tile_rgb(G.theater, name, icon, &tile[0])) return false;
        if (ts == 24) memcpy(&rgb[0], &tile[0], tile.size());
        else rt_bilinear_rgb(&tile[0], 24, 24, 24 * 3, &rgb[0], ts, ts);
        return true;
    };
    int fromPack = 0;
    out.assign((size_t)4 * ts * ts * 3, 0);
    bool w2 = true;
    for (int i = 0; i < 4 && w2; i++) {
        if (!painting("W2", i, &fromPack)) { w2 = false; break; }
        const int ox = (i & 1) * ts, oy = (i >> 1) * ts;
        for (int y = 0; y < ts; y++)
            memcpy(&out[((size_t)(oy + y) * 2 * ts + ox) * 3], &rgb[(size_t)y * ts * 3], (size_t)ts * 3);
    }
    if (w2) {
        *side = 2 * ts;
        *what = fromPack == 4 ? "W2 painted" : "W2 1995";
        return true;
    }
    fromPack = 0;
    if (!painting("W1", 0, &fromPack)) return false;
    out.assign(rgb.begin(), rgb.end());
    *side = ts;
    *what = fromPack ? "W1 painted" : "W1 1995";
    return true;
}

/* HOW MUCH OF THE THEATER CAN HOLD WATER: every template and icon of its 1995 set run
   through the cut, once per theater (the gate's and the log reader's count). */
void ra3d_water_census(char th)
{
    static std::string done;
    if (done.find(th) != std::string::npos) return;
    done += th;
    std::set<std::string> names;
    int icons = 0, total = 0;
    unsigned char cut[576];
    for (size_t i = 0; i < g_raTiles.size(); i++) {
        const RaClassicTile& t = g_raTiles[i];
        if (t.theater != th) continue;
        total++;
        if (ra3d_water_cut(th, t.name, t.icon, cut) > 0) { icons++; names.insert(t.name); }
    }
    fprintf(stderr, "WATER|ra|cut|theater=%s|templates=%d|icons=%d|of=%d\n",
            ra3d_theater_name(th), (int)names.size(), icons, total);
}

/* THE SEA'S SOURCE (water_mod.h's g_waterRa), filled from the sheet just built: the
   map's cells with their rectangles and holes, the sheet, the base and its grain. The
   cut atlas was laid with the sheet. No sea on Interior, on a map with no water, or on a
   mission drawn flat on the placeholder pack (its grid is not this map's). */
void ra3d_water_source(const Ra3dWaterBase& wb)
{
    const Ra3dGround& G = g_ra3d;
    WaterRaSource& WR = g_waterRa;
    WR.ok = false;
    ra3d_water_census(G.theater);
    if (G.theater == 'I') { fprintf(stderr, "WATER|ra|none|theater=INTERIOR\n"); return; }
    if (ra3d_flat_ground()) { fprintf(stderr, "WATER|ra|none|no scene of its own\n"); return; }
    const int W = g_raStaticMap.MapCellWidth, H = g_raStaticMap.MapCellHeight;
    WR.cell.clear();WR.grassMasks.clear();WR.swashRivers.clear();WR.bedCliffs.clear();WR.bedMasks.clear();
    WR.cell.reserve((size_t)W * H);
    WR.wetCells = 0;
    for (int i = 0; i < W * H; i++) {
        const int cx = g_raStaticMap.MapCellX + i % W, cy = g_raStaticMap.MapCellY + i / W;
        const int base = G.cellBase[i];
        if (base < 0 || cx < 0 || cy < 0 || cx >= g_gridW || cy >= g_gridH) continue;
        PackCell c;
        memset(&c, 0, sizeof c);
        c.x = (short)cx; c.y = (short)cy;
        c.holes = G.wet[base];
        ra3d_slot_uv(ra3d_cell_slot(i, cx, cy), &c.u0, &c.v0, &c.u1, &c.v1);
        WR.cell.push_back(c);
        const int picked=ra3d_cell_slot(i,cx,cy);int grassMask=-1;
        if(picked>=0 && G.theater=='T' && G.set==FX_TEX_ENH) {
            const Ra3dSlot& sl=G.slot[picked];const char* name=G.names[sl.name].c_str();
            grassMask=!strcmp(name,"CLEAR1")?0:terrain_grass_mask_ra(name,sl.icon,sl.var);
        }
        WR.grassMasks.push_back(grassMask);
        const char* waterName=picked>=0?G.names[G.slot[picked].name].c_str():"";
        WR.swashRivers.push_back(!strncmp(waterName,"RV",2) || !strncmp(waterName,"FORD",4) ||
                                !strncmp(waterName,"FALLS",5) || !strncmp(waterName,"BRIDGE",6) ||
                                !strncmp(waterName,"BR1",3) || !strncmp(waterName,"BR2",3) || !strncmp(waterName,"BR3",3));
        WR.bedCliffs.push_back(!strncmp(waterName,"WC",2) || !strncmp(waterName,"RC",2) ||
                               (waterName[0]=='S' && waterName[1]>='0' && waterName[1]<='9'));
        WR.bedMasks.push_back(picked>=0 && WR.bedCliffs.back()?terrain_grass_mask_ra(waterName,G.slot[picked].icon,G.slot[picked].var):-1);
        WR.wetCells += c.holes;
    }
    if (!WR.wetCells) { fprintf(stderr, "WATER|ra|none|%s has no water\n", g_raStaticScene.c_str()); return; }
    if (!wb.ok) {
        fprintf(stderr, "WATER|ra|none|no open-water painting in this set\n");
        return;
    }
    const std::vector<unsigned char>& base = wb.rgb;
    const int side = wb.side;
    const char* what = wb.what;
    /* its luminance's mean and spread, as water_grain_measure reads WATER1's */
    double sum = 0.0, sum2 = 0.0;
    const size_t np = (size_t)side * side;
    for (size_t i = 0; i < np; i++) {
        const unsigned char* q = &base[i * 3];
        const double l = (0.299 * q[0] + 0.587 * q[1] + 0.114 * q[2]) / 255.0;
        sum += l; sum2 += l * l;
    }
    const double mean = sum / (double)np, var = sum2 / (double)np - mean * mean;
    const double sd = var > 1.0e-6 ? sqrt(var) : 0.001;
    WR.grainMean = (float)mean;
    WR.grainInv = (float)(1.0 / (2.5 * sd));
    WR.baseRepeats = (float)G.ts / (float)side;     /* a painting is a cell */
    if (WR.base) glDeleteTextures(1, &WR.base);
    glGenTextures(1, &WR.base);
    glBindTexture(GL_TEXTURE_2D, WR.base);
    /* MIPMAPPED: a cell is a few dozen pixels on screen and the painting 144 texels, so
       the slide would shimmer through a plain linear filter */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, RA3D_GENERATE_MIPMAP, GL_TRUE);
    /* a level sharper than the footprint asks for: the painting's ripples are what the
       sea is made of, and the plain choice blurred them to a wash */
    glTexParameterf(GL_TEXTURE_2D, RA3D_TEXTURE_LOD_BIAS, -1.0f);
    GLint align = 4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &align);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, side, side, 0, GL_RGB, GL_UNSIGNED_BYTE, &base[0]);
    glPixelStorei(GL_UNPACK_ALIGNMENT, align);
    if (!WR.white) {
        const unsigned char px[4] = { 255, 255, 255, 255 };
        glGenTextures(1, &WR.white);
        glBindTexture(GL_TEXTURE_2D, WR.white);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    WR.sheet = PackTex();
    WR.sheet.w = WR.sheet.uw = G.w;
    WR.sheet.h = WR.sheet.uh = G.h;
    WR.sheet.gl = G.dryTex?G.dryTex:G.tex;
    WR.sheetKey = 1000 + G.set;
    WR.ok = true;
    fprintf(stderr, "WATER|ra|source|%s|%s|%s|wet_slots=%d|wet_cells=%d|base=%s|%dx%d|repeats=%.2f|"
                    "mean=%.3f|spread=%.3f\n",
            g_raStaticScene.c_str(), ra3d_theater_name(G.theater),
            G.set == FX_TEX_ENH ? "enhanced" : "1995", G.wetSlots, WR.wetCells, what, side, side,
            (double)WR.baseRepeats, mean, sd);
}

Ra3dKeep g_ra3dKeep;

/* Delete what a rebuild kept and did not take back, flushed. */
void ra3d_keep_drop(void)
{
    Ra3dKeep& K = g_ra3dKeep;
    GLuint names[6] = { K.tex, K.dry, K.seamL, K.drySeamL, K.seamT, K.drySeamT };
    bool any = false;
    for (int i = 0; i < 6; i++)
        if (names[i]) { ra3d_tex_delete(&names[i]); any = true; }
    K = Ra3dKeep();
    if (any) glFlush();
}

/* A kept texture for a sheet of w x h: its name to fill in place when it is that size,
   else 0 (it is deleted and flushed first). The keep gives it up either way. */
GLuint ra3d_keep_take(GLuint* kept, int keptW, int keptH, int w, int h)
{
    GLuint name = *kept;
    *kept = 0;
    if (!name) return 0;
    if (keptW == w && keptH == h) return name;
    ra3d_tex_delete(&name);
    glFlush();
    return 0;
}

/* A strip sheet (terrain_seam.h ts_sheet), into the kept texture `*kept` when that is the
   size these strips are laid out at. */
GLuint ra3d_seam_sheet(const std::vector<const unsigned char*>& strips, int sw, int sh,
                              int* outW, int* outH, int* cols, GLuint* kept, int keptW, int keptH)
{
    int w = 0, h = 0, c = 0;
    ts_sheet_dims(strips.size(), sw, sh, &w, &h, &c);
    GLuint into = ra3d_keep_take(kept, keptW, keptH, w, h);
    try {
        /* the strip sheet's pixels, ts_sheet's one large allocation (a failure injection
           site: ground_mem.h, memledger.h) */
        memfail_point("ra3d_seams");
        const GLuint t = ts_sheet(strips, sw, sh, outW, outH, cols, into);
        if (into) memledger_add("ra_seams_inplace", 1, MEMLEDGER_COUNT);
        return t;
    } catch (...) {
        /* the kept texture taken above is neither kept nor the strips' any more */
        ra3d_tex_delete(&into);
        throw;
    }
}

/* One RGBA sheet of the ground's size on the card: into `into` when that is a kept
   texture of this size (filled in place), else a new texture. The parameters are the
   ones a new sheet is given either way. True when it was specified anew. */
bool ra3d_sheet_upload(GLuint* name, GLuint into, const unsigned char* px)
{
    const Ra3dGround& G = g_ra3d;
    if (into) *name = into;
    else glGenTextures(1, name);
    glBindTexture(GL_TEXTURE_2D, *name);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fx_filter_mode(GL_NEAREST));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fx_filter_mode(GL_NEAREST));
    fx_filter_note(*name, GL_NEAREST);   /* the bilinear toggle has to reach it too */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (into) glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, G.w, G.h, GL_RGBA, GL_UNSIGNED_BYTE, px);
    else glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, G.w, G.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glBindTexture(GL_TEXTURE_2D, 0);
    return !into;
}

/* The build itself, for ra3d_ground_ensure, which decides what is kept and catches a
   build that runs out of memory. */
bool ra3d_ground_build(char th, int set, bool swap, const std::string& key,
                              const std::string& shape)
{
    const Uint64 t0 = SDL_GetPerformanceCounter();
    const bool legacy = ra3d_sheet_legacy();
    g_ra3dSheetGen++;
    Ra3dGround& G = g_ra3d;
    G.theater = th;
    G.set = set;
    G.clearName = ra3d_name_id("CLEAR1");

    /* the pack's keys, each a slot */
    std::vector<unsigned char> pack;
    int cell = 24;
    size_t count = 0;
    const char* packPath = NULL;
    char pbuf[256];
    if (set == FX_TEX_ENH) {
        packPath = ra3d_pack_path("OPENCNC3D_RATERRAINENH", "terrainenh", th, pbuf, sizeof pbuf);
        if (packPath) pack = ra3d_read_file(packPath);
        ground_mem_note();
        bool good = pack.size() >= 20 && !memcmp(&pack[0], RA3D_ENH_MAGIC, 8)
                    && rt_le32(&pack[8]) == 1;
        if (good) {
            cell = (int)rt_le32(&pack[12]);
            count = rt_le32(&pack[16]);
            good = cell % 24 == 0 && cell >= 24 && cell <= 24 * RT_ENH_KMAX
                   && pack.size() == 20 + count * 20 + count * (size_t)cell * cell * 3;
        }
        if (!good) {
            fprintf(stderr, "RA3D|enh|%s is not a version 1 Red Alert terrain pack; the 1995 tiles draw\n",
                    packPath ? packPath : "(no pack)");
            pack.clear(); count = 0; cell = 24; G.set = FX_TEX_DOS;
        }
    }
    const int k = cell / 24;
    G.ts = cell; G.gutter = k; G.pitch = cell + 2 * k;
    std::vector<const unsigned char*> pixels;       /* per slot: the pack's RGB, or NULL */
    for (size_t i = 0; i < count; i++) {
        const unsigned char* e = &pack[20 + i * 20];
        char name[17];
        memcpy(name, e, 16); name[16] = 0;
        const int icon = e[16] | (e[17] << 8), var = e[18], sz = e[19];
        if (var >= TS_VARS) continue;
        const std::string kk = ra3d_key(name, icon, var);
        if (G.slotOf.count(kk)) continue;
        Ra3dSlot s;
        s.name = ra3d_name_id(name); s.icon = icon; s.var = var;
        s.w = (sz & 15) + 1; s.h = ((sz >> 4) & 15) + 1;
        G.slotOf[kk] = (int)G.slot.size();
        G.slot.push_back(s);
        pixels.push_back(&pack[20 + count * 20 + i * (size_t)cell * cell * 3]);
        if (var) G.variants++;
    }
    /* the map's cells: each to its first painting's slot, a 1995 tile where the pack has none */
    const int W = g_raStaticMap.MapCellWidth, H = g_raStaticMap.MapCellHeight;
    G.cellBase.assign((size_t)W * H, -1);
    int swapped = 0, shadowLeft = 0;
    for (int i = 0; i < W * H; i++) {
        const CNCStaticCellStruct& c = g_raStaticMap.StaticCells[i];
        char name[17];
        ra3d_template_name(c.TemplateTypeName, name);
        int icon = c.IconNumber;
        /* an indoor mission whose walls stand in 3D draws its shadow floors plain */
        if (swap) {
            char was[17];
            memcpy(was, name, sizeof was);
            ra3d_interior_floor_swap(name, &icon, g_raStaticMap.MapCellX + i % W,
                                     g_raStaticMap.MapCellY + i / W);
            swapped += strcmp(was, name) != 0 || icon != c.IconNumber;
        }
        if (th == 'I' && (!strncmp(name, "FLOR000", 7) || !strncmp(name, "GFLR000", 7)) && name[7] != '1')
            shadowLeft++;
        const std::string kk = ra3d_key(name, icon, 0);
        std::unordered_map<std::string, int>::const_iterator it = G.slotOf.find(kk);
        if (it == G.slotOf.end()) {
            Ra3dSlot s;
            s.name = ra3d_name_id(name); s.icon = icon; s.var = 0; s.w = s.h = 1;
            G.slotOf[kk] = (int)G.slot.size();
            it = G.slotOf.find(kk);
            G.slot.push_back(s);
            pixels.push_back(NULL);
        }
        G.cellBase[i] = it->second;
        /* OPENCNC3D_RA3DDUMP=1: every cell's template and icon, for checking a picture
           against the map the engine exported */
        if (getenv("OPENCNC3D_RA3DDUMP"))
            fprintf(stderr, "RA3D|cell|%d,%d|%s|%d|%s\n", g_raStaticMap.MapCellX + i % W,
                    g_raStaticMap.MapCellY + i / W, name, icon,
                    pixels[it->second] ? "pack" : "tile");
    }
    /* an indoor mission: how many floor cells the walls' swap drew plain, and how many shadow
       floor pieces are left (none while the walls stand in 3D) */
    if (th == 'I')
        fprintf(stderr, "RA3D|interior|floors|scene=%s|swap=%d|swapped=%d|shadow_left=%d\n",
                g_raStaticScene.c_str(), swap ? 1 : 0, swapped, shadowLeft);
    /* each first painting's variants */
    const int n = (int)G.slot.size();
    G.varHas.assign((size_t)n, 0);
    G.varSlot.assign((size_t)n * TS_VARS, -1);
    for (int s = 0; s < n; s++) {
        if (!G.slot[s].var) continue;
        const std::string base = ra3d_key(G.names[G.slot[s].name].c_str(), G.slot[s].icon, 0);
        std::unordered_map<std::string, int>::const_iterator it = G.slotOf.find(base);
        if (it == G.slotOf.end()) continue;
        G.varHas[it->second] |= (unsigned char)(1 << G.slot[s].var);
        G.varSlot[(size_t)it->second * TS_VARS + G.slot[s].var] = s;
    }

    GLint maxTex = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTex);
    G.cols = (int)ceil(sqrt((double)n));
    if (G.cols < 1) G.cols = 1;
    G.w = G.cols * G.pitch;
    G.h = ((n + G.cols - 1) / G.cols) * G.pitch;
    /* A rebuild's kept sheets of another size go now, before the new ones are made. */
    Ra3dKeep& K = g_ra3dKeep;
    if ((K.tex || K.dry) && (K.w != G.w || K.h != G.h)) {
        ra3d_keep_take(&K.tex, K.w, K.h, -1, -1);
        ra3d_keep_take(&K.dry, K.w, K.h, -1, -1);
    }
    if (maxTex > 0 && (G.w > maxTex || G.h > maxTex)) {
        fprintf(stderr, "RA3D|enh|a %dx%d sheet is over this GL's %d limit; nothing drawn\n",
                G.w, G.h, (int)maxTex);
        ra3d_keep_drop();
        G.built = true;
        G.key = key;
        G.shape = shape;
        return false;
    }
    /* The build's largest single allocation, the one a process under a memory cap was
       measured failing on (a failure injection site: ground_mem.h, memledger.h). */
    memfail_point("ra3d_ground");
    std::vector<unsigned char> sheet((size_t)G.w * G.h * 4, 0);
    ground_mem_note();
    std::vector<unsigned char> rgb((size_t)G.ts * G.ts * 3), tile(24 * 24 * 3);
    std::vector<unsigned char> alpha((size_t)G.ts * G.ts);
    G.avg.assign((size_t)n * 3, 0);
    G.wet.assign((size_t)n, 0);
    /* THE SLOTS THIS MAP DRAWS: every cell's first painting and that painting's variants.
       Only these are given the sea's soft coast in their alpha: the ramp (two distance
       transforms a slot) on every wet slot of the pack was most of the sheet's time, which
       is part of a mission's first frame, and the alpha of a slot no cell draws is never
       read. Every slot still gets its painting: the coast's shader reads the sheet's
       colour a screen pixel either side of the point it shades, and far from the camera
       a pixel spans more than a slot's gutter, so the neighbouring slot's colour reaches
       the picture there. Every slot's cut is still read, for the sea's atlas and counts. */
    std::vector<unsigned char> used((size_t)n, 0);
    for (size_t i = 0; i < G.cellBase.size(); i++) {
        const int b = G.cellBase[i];
        if (b < 0) continue;
        used[b] = 1;
        for (int v = 1; v < TS_VARS; v++) {
            const int vs = G.varSlot[(size_t)b * TS_VARS + v];
            if (vs >= 0) used[vs] = 1;
        }
    }
    /* THE CUT ATLAS for the sea's field (water_mod.h): every slot's 1995 cut at 24 texels,
       in the sheet's own layout at 1/k of its size, 255 land and 0 water */
    WaterRaSource& WR = g_waterRa;
    WR.cutW = G.w / k; WR.cutH = G.h / k;
    WR.cut.assign((size_t)WR.cutW * WR.cutH, 255);
    unsigned char cut[576];
    std::vector<std::vector<unsigned char> > snowAlpha((size_t)n),snowFeatherRGB((size_t)n);
    if(th=='S' && G.set==FX_TEX_ENH)ra3d_snow_coast_alpha(G,pixels,used,snowAlpha,&snowFeatherRGB);
    ground_mem_note();
    for (int s = 0; s < n; s++) {
        const Ra3dSlot& sl = G.slot[s];
        const char* name = G.names[sl.name].c_str();
        const unsigned char* a = NULL;
        if (ra3d_water_cut(th, name, sl.icon, cut) > 0) {
            G.wet[s] = 1;
            G.wetSlots++;
            if (used[s]) {
                ra3d_water_alpha(cut, G.ts, &alpha[0]);
                a = &alpha[0];
                G.coast++;
            }
            const int cx0 = (s % G.cols) * (G.pitch / k) + 1, cy0 = (s / G.cols) * (G.pitch / k) + 1;
            for (int y = -1; y <= 24; y++)
                for (int x = -1; x <= 24; x++) {
                    const int sy = y < 0 ? 0 : y > 23 ? 23 : y, sx = x < 0 ? 0 : x > 23 ? 23 : x;
                    WR.cut[(size_t)(cy0 + y) * WR.cutW + cx0 + x] = cut[sy * 24 + sx] ? 0 : 255;
                }
        }
        if(!snowAlpha[s].empty()) {
            memcpy(alpha.data(),snowAlpha[s].data(),alpha.size());a=alpha.data();
            bool wet=false;for(unsigned char v:alpha)if(v<128){wet=true;break;}
            if(wet && !G.wet[s]){G.wet[s]=1;G.wetSlots++;G.coast++;}
            const int cx0=(s%G.cols)*(G.pitch/k)+1,cy0=(s/G.cols)*(G.pitch/k)+1;
            for(int y=-1;y<=24;y++)for(int x=-1;x<=24;x++) {
                const int sx=std::min(G.ts-1,std::max(0,x)*k+k/2),sy=std::min(G.ts-1,std::max(0,y)*k+k/2);
                WR.cut[(size_t)(cy0+y)*WR.cutW+cx0+x]=alpha[(size_t)sy*G.ts+sx];
            }
        }
        if(pixels[s] && G.set==FX_TEX_ENH && th=='T' && ra3d_water_family(name))G.wet[s]=1;
        if (pixels[s]) {
            if(used[s] && G.wet[s] && G.set==FX_TEX_ENH && th=='T') {
                std::vector<unsigned char> coast((size_t)G.ts*G.ts*4);
                for(size_t j=0;j<(size_t)G.ts*G.ts;j++) {
                    memcpy(&coast[j*4],pixels[s]+j*3,3);coast[j*4+3]=a?a[j]:255;
                }
                coast_mask_apply(&coast[0],G.ts,G.ts,(size_t)G.ts*4,0,name,sl.icon,sl.var);
                for(size_t j=0;j<(size_t)G.ts*G.ts;j++) {
                    memcpy(&rgb[j*3],&coast[j*4],3);alpha[j]=coast[j*4+3];
                }
                const int cx0=(s%G.cols)*(G.pitch/k)+1,cy0=(s/G.cols)*(G.pitch/k)+1;
                for(int y=-1;y<=24;y++)for(int x=-1;x<=24;x++) {
                    const int sx=std::min(G.ts-1,std::max(0,x)*k+k/2),sy=std::min(G.ts-1,std::max(0,y)*k+k/2);
                    WR.cut[(size_t)(cy0+y)*WR.cutW+cx0+x]=alpha[(size_t)sy*G.ts+sx];
                }
                ra3d_place(sheet,s,pixels[s],&alpha[0]); // preserve raw painted RGB for water-FX-off and the floor
            }else ra3d_place(sheet, s, snowFeatherRGB[s].empty()?pixels[s]:snowFeatherRGB[s].data(), a);
            ra3d_mean(pixels[s], G.ts, &G.avg[(size_t)s * 3]);
            G.fromPack++;
            continue;
        }
        if (!ra3d_tile_rgb(th, name, sl.icon, &tile[0])
            && !ra3d_tile_rgb(th, "CLEAR1", 0, &tile[0])) {   /* Classic's own stand-in */
            G.missing++;
            continue;
        }
        if (G.ts == 24) memcpy(&rgb[0], &tile[0], tile.size());
        else rt_bilinear_rgb(&tile[0], 24, 24, 24 * 3, &rgb[0], G.ts, G.ts);
        ra3d_place(sheet, s, &rgb[0], a);
        ra3d_mean(&rgb[0], G.ts, &G.avg[(size_t)s * 3]);
        G.fromTiles++;
    }
    /* the snow coast's per-slot alpha and feathered colour are in the sheet now */
    if (!legacy) {
        std::vector<std::vector<unsigned char> >().swap(snowAlpha);
        std::vector<std::vector<unsigned char> >().swap(snowFeatherRGB);
    }
    /* The sea's base is the last thing read off the pack's paintings (the still water
       below and the sea's source both take it from here), so the pack goes now. */
    Ra3dWaterBase wb;
    wb.ok = ra3d_water_base(pixels, wb.rgb, &wb.side, &wb.what);
    if (!legacy) { pixels.clear(); std::vector<unsigned char>().swap(pack); }
    /* RGBA: the alpha is the water cut, solid everywhere but the sea's slots. Drawn
       without the sea the alpha is never read and the picture is the RGB it always was. */
    int specs = ra3d_sheet_upload(&G.tex, ra3d_keep_take(&K.tex, K.w, K.h, G.w, G.h), &sheet[0]) ? 1 : 0;
    const bool inPlace = specs == 0;
    std::vector<unsigned char> drySheet;
    if(G.set==FX_TEX_ENH) {
        ra3d_cliff_material_sheet(G,sheet);
        ground_mem_note();
        /* the dry copy, the build's second sheet-sized allocation, made after the main
           sheet is on the card (a failure injection site: ground_mem.h, memledger.h) */
        memfail_point("ra3d_dry");
        drySheet=sheet;
        ground_mem_note();
        ra3d_coast_feather_sheet(G,used,drySheet);
        ground_mem_note();
        ra3d_sheet_upload(&G.dryTex, ra3d_keep_take(&K.dry, K.w, K.h, G.w, G.h), drySheet.data());
    }
    if(G.set==FX_TEX_ENH && th!='I') {
        if(wb.ok) {
            const auto tile=water_static_tile(wb.rgb,wb.side,G.ts);int painted=0;
            ground_mem_note();
            for(int slot=0;slot<n;slot++)if(used[slot]&&G.wet[slot]) {
                const int x=(slot%G.cols)*G.pitch+G.gutter,y=(slot/G.cols)*G.pitch+G.gutter;
                unsigned char* rgba=&sheet[((size_t)y*G.w+x)*4];
                water_static_composite(rgba,G.ts,(size_t)G.w*4,tile,rgba+3,(size_t)G.w*4,4);
                water_coast_gutter(sheet,G.w,G.h,x,y,G.ts,G.ts);painted++;
            }
            // The live effect retains the dry source uploaded above. Only the
            // effects-off atlas receives the coherent, opaque water painting. The
            // texture is the size and format it was given above, so its texels are
            // replaced in place (OPENCNC3D_RA_SHEET_LEGACY=1 specifies it again).
            glBindTexture(GL_TEXTURE_2D,G.tex);
            if(legacy){glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,G.w,G.h,0,GL_RGBA,GL_UNSIGNED_BYTE,sheet.data());specs++;}
            else glTexSubImage2D(GL_TEXTURE_2D,0,0,0,G.w,G.h,GL_RGBA,GL_UNSIGNED_BYTE,sheet.data());
            glBindTexture(GL_TEXTURE_2D,0);
            fprintf(stderr,"WATER|static-material|ra|theater=%c|cells=%d|same-bank=1|land-alpha-unchanged=1\n",th,painted);
        }
    }
    /* The sheet's last upload is done: nothing after reads its CPU copy (the sea's source
       takes the base read above, the strips the dry copy). */
    if (!legacy) std::vector<unsigned char>().swap(sheet);
    G.ok = true;
    ra3d_water_source(wb);
    /* coast= the wet slots the map draws, the ones given the soft coast (of wet_slots in
       the sea's source line) */
    fprintf(stderr, "RA3D|enh|sheet|%s|%s|%s|%dx%d|cell=%d|slots=%d|pack=%d|variants=%d|"
                    "tiles=%d|missing=%d|coast=%d|%.0f ms\n",
            g_raStaticScene.c_str(), ra3d_theater_name(th),
            G.set == FX_TEX_ENH ? "enhanced" : "1995", G.w, G.h, G.ts, n, G.fromPack,
            G.variants, G.fromTiles, G.missing, G.coast,
            (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency());
    if (G.set == FX_TEX_ENH) ra3d_seams_load(&drySheet);
    ra3d_keep_drop();
    G.built = true;
    G.key = key;
    G.shape = shape;
    /* how many times this build specified the main sheet (glTexImage2D), and whether a
       rebuild refilled the kept sheets */
    memledger_count("ra_sheet_specs", specs);
    if (inPlace) memledger_add("ra_sheet_inplace", 1, MEMLEDGER_COUNT);
    return true;
}

/* BUILD THE SHEET for the mission's theater and the set asked for. Once per mission and
   set: a theater's Enhanced pack is about 95 MB, read and laid out in well under a
   second.
   A BUILD THAT RUNS OUT OF MEMORY (a std::bad_alloc anywhere inside it) frees what it
   made, says so (MEM|caught|ra3d_ground), and the mission draws the 1995 tiles from then
   on; the refusal is kept (g_ra3dRefusedScene, ground_mem.h) so the Enhanced build is not
   tried again every frame. Where the build fits, nothing here changes what it builds. */
bool ra3d_ground_ensure(void)
{
    if (!ra2d_load_terrain() || !ra2d_fetch_map()) return false;
    const char th = ra3d_theater();
    int set = ra3d_set_wanted();
    /* (and whether the indoor walls stand in 3D: their floor swap is the sheet's) */
    const bool swap = th == 'I' && ra3d_interior_swapping();
    std::string shape = std::string(1, th) + "/" + std::to_string(set) + "/" + g_raStaticScene;
    std::string key = shape + "/" + std::to_string(g_raMapRev) + (swap ? "/walls" : "");
    if (g_ra3d.built && g_ra3d.key == key) return g_ra3d.ok;
    shape += swap ? "/walls" : "";
    memledger_add("ground_build_attempts", 1, MEMLEDGER_COUNT);
    GroundMemPeak peak("ground_cpu_peak");
    /* A REBUILD OF THE SAME SHAPE (only the map revision moved) keeps the sheets' and the
       strips' textures to fill them in place (Ra3dKeep above). */
    const bool rebuild = g_ra3d.built;
    Ra3dKeep& K = g_ra3dKeep;
    ra3d_keep_drop();
    if (rebuild && g_ra3d.ok && g_ra3d.shape == shape && !ra3d_sheet_legacy()) {
        K.tex = g_ra3d.tex; K.dry = g_ra3d.dryTex; K.w = g_ra3d.w; K.h = g_ra3d.h;
        K.seamL = g_ra3dSeams.texL; K.wL = g_ra3dSeams.wL; K.hL = g_ra3dSeams.hL;
        K.seamT = g_ra3dSeams.texT; K.wT = g_ra3dSeams.wT; K.hT = g_ra3dSeams.hT;
        K.drySeamL = g_ra3d.drySeamL; K.drySeamT = g_ra3d.drySeamT;
        g_ra3d.tex = g_ra3d.dryTex = g_ra3d.drySeamL = g_ra3d.drySeamT = 0;
        g_ra3dSeams.texL = g_ra3dSeams.texT = 0;
    }
    ra3d_free();
    /* what a rebuild let go is returned before the new sheets are asked for */
    if (rebuild) glFlush();
    /* A REBUILD FOR A CHANGED MAP (g_raMapRev: a bridge blown, a load) changes which cells
       hold water, and the sea's plane and field are kept per scene, not per sheet: without
       this the broken span kept the old field's dry deck and drew its painted water as a
       dark, hard-edged patch. Forgetting them makes water_field_sync build both again from
       the cut this build makes. A first build, or one for a new set, leaves them be. */
    static unsigned builtRev = 0;
    if (builtRev != g_raMapRev) {
        builtRev = g_raMapRev;
        water_plane_forget();
        g_waterFieldNone.valid = false;
    }
    for (int attempt = 0;; attempt++) {
        try {
            return ra3d_ground_build(th, set, swap, key, shape);
        } catch (const std::bad_alloc&) {
            ra3d_free();
            ra3d_keep_drop();
            /* The relief surface (terrain_surface.h) is laid on the Enhanced sheet: its
               cells carry that sheet's coordinates and it samples that sheet's texture,
               and it is drawn wherever the Enhanced art is chosen, whatever set the
               ground holds. One built before this rebuild (a bridge blown, a save loaded,
               a switch to Enhanced) would cover the 1995 tiles with the old sheet's layout, so it goes, and the
               mission is left as one refused from its first frame, which never built it.
               The same holds for what was laid from the Enhanced sheet's water cut and
               grass masks: the sea's plane and field, and the grass blades. They are
               built again from the 1995 set's cut (an empty grass mask draws none). */
            terrain_surface_release_geometry();
            g_terrainSurfaceAtlas = 0;
            water_plane_forget();
            g_waterFieldNone.valid = false;
            grass_free();
            glFlush();
            const bool fallBack = set == FX_TEX_ENH && attempt == 0;
            if (set == FX_TEX_ENH) g_ra3dRefusedScene = g_raStaticScene;
            printf("MEM|caught|ra3d_ground|scene=%s|theater=%s|set=%s|then=%s\n",
                   g_raStaticScene.c_str(), ra3d_theater_name(th),
                   set == FX_TEX_ENH ? "enhanced" : "1995", fallBack ? "1995" : "nothing");
            fflush(stdout);
            if (!fallBack) {
                /* nothing to fall back to: the mission draws no ground of its own, and is
                   not asked again */
                g_ra3d.built = true;
                g_ra3d.key = key;
                g_ra3d.shape = shape;
                return false;
            }
            set = ra3d_set_wanted();
            shape = std::string(1, th) + "/" + std::to_string(set) + "/" + g_raStaticScene;
            key = shape + "/" + std::to_string(g_raMapRev) + (swap ? "/walls" : "");
            shape += swap ? "/walls" : "";
        }
    }
}

/* The painting map cell i draws: its first painting, or a variant by placement. */
int ra3d_cell_slot(int i, int x, int y)
{
    const int base = g_ra3d.cellBase[i];
    if (base < 0 || !g_ra3d.varHas[base] || enh_variants_off()) return base;
    const Ra3dSlot& s = g_ra3d.slot[base];
    const int v = enh_variant_pick(x, y, s.icon, s.w, s.h, g_ra3d.varHas[base]);
    const int vs = v ? g_ra3d.varSlot[(size_t)base * TS_VARS + v] : -1;
    return vs >= 0 ? vs : base;
}

/* THE JOIN BLEND'S STRIPS for the theater: the same arrangement terrain_seams_ensure
   makes for Tiberian Dawn, keyed by Red Alert slot (first painting) times TS_VARS plus
   the variant, and by template name for "is this a cliff". OPENCNC3D_TERRAINSEAM=off turns
   both games' strips off; OPENCNC3D_RATERRAINSEAM names Red Alert's pack outright. */
void ra3d_seams_load(const std::vector<unsigned char>* cleanSheet)
{
    const Ra3dGround& G=g_ra3d;
    g_ra3dSeamsTried = true;
    const char* td = getenv("OPENCNC3D_TERRAINSEAM");
    if (td && (!strcmp(td, "off") || !strcmp(td, "none"))) {
        fprintf(stderr, "RA3D|seams|off\n");
        return;
    }
    char buf[256];
    const char* path = ra3d_pack_path("OPENCNC3D_RATERRAINSEAM", "terrainseam", g_ra3d.theater, buf, sizeof buf);
    if (!path) { fprintf(stderr, "RA3D|seams|no pack for %s\n", ra3d_theater_name(g_ra3d.theater)); return; }
    std::vector<unsigned char> d = ra3d_read_file(path);
    ground_mem_note();
    if (d.size() < 24 || memcmp(&d[0], RA3D_SEAM_MAGIC, 8) != 0 || rt_le32(&d[8]) != 1) {
        fprintf(stderr, "RA3D|seams|%s is not a version 1 Red Alert seam pack\n", path);
        return;
    }
    const unsigned C = rt_le32(&d[12]), M = rt_le32(&d[16]), cnt = rt_le32(&d[20]);
    const size_t keys = 24, body = keys + (size_t)cnt * 24;
    if (!C || !M || M >= C || d.size() != body + (size_t)cnt * C * M * 4) {
        fprintf(stderr, "RA3D|seams|%s has the wrong size\n", path);
        return;
    }
    TerrainSeams& S = g_ra3dSeams;
    const size_t nv = g_ra3d.slot.size() * TS_VARS;
    S.slotL.assign(nv, -1); S.slotT.assign(nv, -1);
    S.featL.assign(nv, 0); S.featT.assign(nv, 0);
    S.cliffTmpl.assign(65536, 0);
    std::vector<const unsigned char*> L, T, dryL, dryT;
    std::vector<unsigned char> dry(d);size_t repairedRGB=0;
    ground_mem_note();
    int unused = 0;
    for (unsigned k = 0; k < cnt; k++) {
        const unsigned char* e = &d[keys + (size_t)k * 24];
        char name[17];
        memcpy(name, e, 16); name[16] = 0;
        const int icon = e[16] | (e[17] << 8), side = e[18], feat = e[19] == 1, var = e[20];
        const unsigned char* px = &d[body + (size_t)k * C * M * 4];
        if (!feat) {
            const int id = ra3d_name_id(name);
            if (id < 65536) S.cliffTmpl[id] = 1;
        }
        std::unordered_map<std::string, int>::const_iterator it = g_ra3d.slotOf.find(ra3d_key(name, icon, 0));
        if (it == g_ra3d.slotOf.end() || var >= TS_VARS) { unused++; continue; }
        const size_t slot = (size_t)it->second * TS_VARS + var;
        unsigned char* dryPx=&dry[body+(size_t)k*C*M*4];
        auto variant=g_ra3d.slotOf.find(ra3d_key(name,icon,var));
        if(cleanSheet && variant!=g_ra3d.slotOf.end()) {
            auto repair=g_ra3d.cliffRepair.find(variant->second);
            if(repair!=g_ra3d.cliffRepair.end()) {
                const int ts=g_ra3d.ts,sx=(variant->second%g_ra3d.cols)*g_ra3d.pitch+g_ra3d.gutter,sy=(variant->second/g_ra3d.cols)*g_ra3d.pitch+g_ra3d.gutter;
                std::vector<unsigned char> edge(C*3),mask(C);
                for(unsigned j=0;j<C;j++){const int a=(int)(j*ts/C),x=side?a:0,y=side?0:a;mask[j]=repair->second[(size_t)y*ts+x];memcpy(&edge[j*3],&(*cleanSheet)[((size_t)(sy+y)*g_ra3d.w+sx+x)*4],3);}
                repairedRGB+=ra3d_cliff_strip_material(dryPx,(int)C,(int)M,side,edge,mask);
            }
        }
        // Neither fallback strips nor live-coast strips may restore painted
        // water across a neighbour. The source sheet's alpha owns that edge.
        if(cleanSheet && G.set==FX_TEX_ENH && variant!=g_ra3d.slotOf.end() && G.wet[variant->second]) {
            const int source=variant->second,ts=G.ts,sx=(source%G.cols)*G.pitch+G.gutter,sy=(source/G.cols)*G.pitch+G.gutter;
            for(unsigned y=0;y<(side?M:C);y++)for(unsigned x=0;x<(side?C:M);x++) {
                const int ex=side?(int)(x*ts/C):0,ey=side?0:(int)(y*ts/C);
                const int coverage=(*cleanSheet)[((size_t)(sy+ey)*G.w+sx+ex)*4+3];const size_t at=((size_t)y*(side?C:M)+x)*4+3;
                d[body+(size_t)k*C*M*4+at]=(unsigned char)((d[body+(size_t)k*C*M*4+at]*coverage+127)/255);
                dryPx[at]=(unsigned char)((dryPx[at]*coverage+127)/255);
            }
        }
        if (side == 0) { S.slotL[slot] = (int)L.size(); S.featL[slot] = feat; L.push_back(px); dryL.push_back(dryPx); }
        else           { S.slotT[slot] = (int)T.size(); S.featT[slot] = feat; T.push_back(px); dryT.push_back(dryPx); }
    }
    S.cell = (int)C; S.margin = (int)M;
    Ra3dKeep& K = g_ra3dKeep;      /* a rebuild's kept strip sheets, filled in place */
    if (!L.empty()) S.texL = ra3d_seam_sheet(L, (int)M, (int)C, &S.wL, &S.hL, &S.colsL, &K.seamL, K.wL, K.hL);
    if (!T.empty()) S.texT = ra3d_seam_sheet(T, (int)C, (int)M, &S.wT, &S.hT, &S.colsT, &K.seamT, K.wT, K.hT);
    if(repairedRGB){int w,h,cols;
        if(!dryL.empty())g_ra3d.drySeamL=ra3d_seam_sheet(dryL,(int)M,(int)C,&w,&h,&cols,&K.drySeamL,K.wL,K.hL);
        if(!dryT.empty())g_ra3d.drySeamT=ra3d_seam_sheet(dryT,(int)C,(int)M,&w,&h,&cols,&K.drySeamT,K.wT,K.hT);
        fprintf(stderr,"RA3D|cliff-material|join-repaired-rgb=%zu|alpha-unchanged=1\n",repairedRGB);
    }
    S.ok = S.texL || S.texT;
    S.tried = true;
    fprintf(stderr, "RA3D|seams|%s|%zu left|%zu top|%d unmatched|margin %u at %u a cell\n",
            path, L.size(), T.size(), unused, M, C);
}

/* ---------- ra3d_road_join.h ---------- */

GLuint g_raRoadProgram=0;
bool g_raRoadTried=false;

bool ra3d_roads_ready()
{
    if(!g_fxActive || !g_fx.enabled || g_fx.dos_classic || g_ra3d.set!=FX_TEX_ENH || g_ra3d.theater=='I' || !fx_gl_ready)return false;
    const char* off=getenv("OPENCNC3D_ROADJOINS");
    if(off && (!strcmp(off,"off") || !strcmp(off,"none")))return false;
    if(g_raRoadTried)return g_raRoadProgram!=0;
    g_raRoadTried=true;
    const char* vs="#version 120\nvarying vec2 world; varying vec4 shade;\n"
        "void main(){world=gl_Vertex.xz;shade=gl_Color;gl_Position=ftransform();"
        "gl_ClipVertex=gl_ModelViewMatrix*gl_Vertex;}\n";
    const char* fs=R"RJGLSL(#version 120
uniform sampler2D atlas;
uniform sampler2D groundMasks;
uniform vec2 origin;
uniform vec4 tile[9],crop[9],maskTile[9];
uniform vec4 joins;
varying vec2 world;
varying vec4 shade;
void main(){
    vec2 p=world-origin;
    float zone=max(max(joins.x*(1.0-smoothstep(0.0,0.22,p.x)),
                       joins.y*smoothstep(0.78,1.0,p.x)),
                   max(joins.z*(1.0-smoothstep(0.0,0.22,p.y)),
                       joins.w*smoothstep(0.78,1.0,p.y)));
    // Colour may cross a placement seam, foreground coverage may not.
    if(maskTile[4].z>maskTile[4].x)zone*=1.0-texture2D(groundMasks,mix(maskTile[4].xy,maskTile[4].zw,clamp(p,vec2(0),vec2(1)))).r;
    if(zone<0.00001)discard;
    vec3 colour=vec3(0);float total=0.0;
    for(int k=0;k<9;k++){
        bool hasMask=maskTile[k].z>maskTile[k].x;
        // All world neighbours share one continuous colour field. Saved
        // foreground mattes give diagonal snow zero influence on the road.
        if(tile[k].z<=tile[k].x)continue;
        vec2 q=p-vec2(float(k-3*(k/3)-1),float(k/3-1));
        vec2 w=smoothstep(vec2(-0.16),vec2(0.16),q)
               *(1.0-smoothstep(vec2(0.84),vec2(1.16),q));
        float weight=w.x*w.y;
        if(weight<=0.000001)continue;
        vec2 st=1.0-abs(mod(q,2.0)-1.0);
        st+=crop[k].xz*(1.0-smoothstep(vec2(0),vec2(0.25),st))
                         -crop[k].yw*smoothstep(vec2(0.75),vec2(1),st);
        if(hasMask)weight*=1.0-texture2D(groundMasks,mix(maskTile[k].xy,maskTile[k].zw,st)).r;
        colour+=texture2D(atlas,mix(tile[k].xy,tile[k].zw,st)).rgb*weight;
        total+=weight;
    }
    if(total<=0.000001)discard;
    gl_FragColor=vec4(colour/total*shade.rgb,zone);
}
)RJGLSL";
    GLuint v=fx_compile(GL_VERTEX_SHADER,vs,"ra-road-join-vs");
    GLuint f=fx_compile(GL_FRAGMENT_SHADER,fs,"ra-road-join-fs");
    if(v && f){
        GLuint p=fx_glCreateProgram();fx_glAttachShader(p,v);fx_glAttachShader(p,f);fx_glLinkProgram(p);
        GLint ok=0;fx_glGetProgramiv(p,GL_LINK_STATUS,&ok);
        if(ok)g_raRoadProgram=p;else{char log[2048]={0};GLsizei n=0;fx_glGetProgramInfoLog(p,sizeof log-1,&n,log);fprintf(stderr,"RA3D|roadjoins|refused|%s\n",log);fx_glDeleteProgram(p);}
    }
    if(v)fx_glDeleteShader(v);if(f)fx_glDeleteShader(f);
    fprintf(stderr,"RA3D|roadjoins|%s\n",g_raRoadProgram?"ready":"unavailable");
    return g_raRoadProgram!=0;
}

void ra3d_draw_road_joins()
{
    if(!ra3d_roads_ready())return;
    const Ra3dGround& G=g_ra3d;
    terrain_grass_masks_ensure();
    const int W=g_raStaticMap.MapCellWidth,H=g_raStaticMap.MapCellHeight;
    const int X=g_raStaticMap.MapCellX,Z=g_raStaticMap.MapCellY;
    auto at=[&](int x,int z){return x>=0 && z>=0 && x<W && z<H ? G.cellBase[z*W+x] : -1;};
    auto exits=[&](int x,int z,float* crop){
        const int s=at(x,z);static const int dx[4]={-1,1,0,0},dz[4]={0,0,-1,1};
        for(int e=0;e<4;e++){
            crop[e]=0;const int n=at(x+dx[e],z+dz[e]);if(!ra3d_road_slot(n))continue;
            const Ra3dSlot &a=G.slot[s],&b=G.slot[n];
            if(!ra_road_exits_connect(atoi(G.names[a.name].c_str()+1),a.icon,e,
                                     atoi(G.names[b.name].c_str()+1),b.icon))continue;
            const bool continuous=a.name==b.name && b.icon==a.icon+dx[e]+dz[e]*a.w
                && (dx[e]==0 || a.icon/a.w==b.icon/b.w);
            if(!continuous)crop[e]=0.10f;
        }
    };
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_POLYGON_BIT|GL_TEXTURE_BIT);
    GLint previous=0;glGetIntegerv(GL_CURRENT_PROGRAM,&previous);
    glDisable(GL_ALPHA_TEST);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(-1,-1);
    glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,g_terrainGrassMasks.texture);
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,G.tex);
    fx_glUseProgram(g_raRoadProgram);fx_set1i(g_raRoadProgram,"atlas",0);fx_set1i(g_raRoadProgram,"groundMasks",1);
    int drawn=0;
    for(int z=0;z<H;z++)for(int x=0;x<W;x++){
        if(!ra3d_road_slot(at(x,z)) || !cell_shown(X+x,Z+z) || !cell_in_view(X+x,Z+z))continue;
        float own[4];exits(x,z,own);if(own[0]+own[1]+own[2]+own[3]==0)continue;
        float tiles[36]={0},crops[36]={0},masks[36]={0};
        for(int k=0;k<9;k++){
            const int nx=x+k%3-1,nz=z+k/3-1,s=at(nx,nz);
            if(!ra3d_road_slot(s) || !cell_shown(X+nx,Z+nz))continue;
            const int drawnSlot=ra3d_cell_slot(nz*W+nx,X+nx,Z+nz);
            ra3d_slot_uv(drawnSlot,&tiles[k*4],&tiles[k*4+1],&tiles[k*4+2],&tiles[k*4+3]);
            exits(nx,nz,&crops[k*4]);
            const Ra3dSlot& material=G.slot[drawnSlot];
            const int mask=terrain_grass_mask_ra(G.names[material.name].c_str(),material.icon,material.var);
            if(mask>0){terrain_grass_mask_uv(mask,0,0,&masks[k*4]);terrain_grass_mask_uv(mask,1,1,&masks[k*4+2]);}
        }
        fx_set2f(g_raRoadProgram,"origin",(float)(X+x),(float)(Z+z));
        fx_set4fv(g_raRoadProgram,"tile[0]",9,tiles);fx_set4fv(g_raRoadProgram,"crop[0]",9,crops);fx_set4fv(g_raRoadProgram,"maskTile[0]",9,masks);
        const float joins[4]={own[0]>0?1.f:0.f,own[1]>0?1.f:0.f,own[2]>0?1.f:0.f,own[3]>0?1.f:0.f};
        fx_set4fv(g_raRoadProgram,"joins",1,joins);
        float light[4];ra3d_cell_light(X+x,Z+z,light);
        const int dx[6]={0,0,1,1,0,1},dz[6]={0,1,0,0,1,1},ci[6]={0,3,1,1,3,2};
        glBegin(GL_TRIANGLES);
        for(int j=0;j<6;j++){const float l=light[ci[j]];glColor4f(l,l,l,1);glVertex3f((float)(X+x+dx[j]),terrain_cell_corner_y(X+x,Z+z,X+x+dx[j],Z+z+dz[j]),(float)(Z+z+dz[j]));}
        glEnd();drawn++;
    }
    fx_glUseProgram((GLuint)previous);glPopAttrib();glColor4f(1,1,1,1);
    static std::string said;if(said!=G.key){said=G.key;fprintf(stderr,"RA3D|roadjoins|scene=%s|cells=%d\n",g_raStaticScene.c_str(),drawn);}
}

/* ---------- ra3d_terrain.h ---------- */

void ra3d_cache_free(void)
{
    Ra3dCache& C = g_ra3dc;
    tcache_stage_free(C.A);
    tcache_stage_free(C.B);
    if (C.nrmVbo && g_grassBufReady) gr_glDeleteBuffers(1, &C.nrmVbo);
    C.nrmVbo = 0;
    C.built = C.failed = C.nrmBuilt = false;
    C.nCells = C.nGround = 0;
    C.recCell.clear(); C.groundOf.clear(); C.floorOf.clear(); C.floorSrc.clear();
    for (int p = 0; p < 2; p++) {
        C.stripCell[p].clear(); C.stripBx[p].clear(); C.stripBy[p].clear(); C.stripOf[p].clear();
        C.stripK[p].clear();
    }
    C.fxz.clear(); C.idx.clear();
    C.light.clear(); C.lit.clear(); C.lightAt.clear();
    C.uploads = C.recoloured = 0;
}

/* One buffer sent and its size read back, as tcache_store does for Tiberian Dawn's: a
   driver short of memory may make an empty store and say nothing. */
bool ra3d_cache_store(GLuint* vbo, GLenum target, const void* data, size_t bytes, GLenum usage)
{
    if (!*vbo) gr_glGenBuffers(1, vbo);
    gr_glBindBuffer(target, *vbo);
    gr_glBufferData(target, (FxGLsizeiptr)bytes, bytes ? data : NULL, usage);
    GLint got = -1;
    gr_glGetBufferParameteriv(target, GL_BUFFER_SIZE, &got);
    gr_glBindBuffer(target, 0);
    if (bytes && (got < 0 || (size_t)got != bytes)) {
        fprintf(stderr, "GROUND|ra|cache refused|the driver made %ld B of a %lu B ground store; "
                        "Red Alert's ground draws per frame until the next mission\n",
                (long)got, (unsigned long)bytes);
        g_ra3dc.failed = true;
        return false;
    }
    return true;
}

void ra3d_cache_key_now(Ra3dCacheKey* k)
{
    memset(k, 0, sizeof *k);
    k->sheetGen = g_ra3dSheetGen;
    k->groundGen = g_groundGen; k->padEpoch = g_padEpoch;
    k->flat = ra3d_flat_ground() ? 1u : 0u;
    k->waterPlaneEpoch = water_plane_epoch();
    k->varOff = enh_variants_off() ? 1 : 0;
    k->gridW = g_gridW; k->gridH = g_gridH;
    k->mapX = g_raStaticMap.MapCellX; k->mapY = g_raStaticMap.MapCellY;
    k->mapW = g_raStaticMap.MapCellWidth; k->mapH = g_raStaticMap.MapCellHeight;
    k->base = g_terrainBase;
    k->floorCells = g_waterRa.cell.empty() ? NULL : &g_waterRa.cell[0];
    k->nFloor = g_waterRa.cell.size();
    const TerrainSeams& S = g_ra3dSeams;
    k->seamL = S.texL; k->seamT = S.texT; k->seamCell = S.cell; k->seamMargin = S.margin;
    k->seamSlots = S.slotL.size() + S.slotT.size();
}

/* A cell's six corners, NW SW NE NE SW SE (the console's diagonal), x y z u v. */
void ra3d_cache_put_cell(std::vector<float>& g, int cx, int cy, float u0, float v0, float u1, float v1,
                                const PackCell* floor)
{
    const float x = (float)cx, z = (float)cy;
    const float y00 = floor ? water_plane_floor_y(*floor, cx, cy) : terrain_cell_corner_y(cx,cy,cx, cy);
    const float y10 = floor ? water_plane_floor_y(*floor, cx + 1, cy) : terrain_cell_corner_y(cx,cy,cx + 1, cy);
    const float y11 = floor ? water_plane_floor_y(*floor, cx + 1, cy + 1) : terrain_cell_corner_y(cx,cy,cx + 1, cy + 1);
    const float y01 = floor ? water_plane_floor_y(*floor, cx, cy + 1) : terrain_cell_corner_y(cx,cy,cx, cy + 1);
    const float V[30] = { x,        y00, z,        u0, v0,
                          x,        y01, z + 1.0f, u0, v1,
                          x + 1.0f, y10, z,        u1, v0,
                          x + 1.0f, y10, z,        u1, v0,
                          x,        y01, z + 1.0f, u0, v1,
                          x + 1.0f, y11, z + 1.0f, u1, v1 };
    g.insert(g.end(), V, V + 30);
}

/* THE SHAPE: the ground's cells in map order, the floor's wet cells in the sea source's
   order, and both passes' strips in the order ra3d_draw_seams visits them, with every
   condition that cannot change during a mission already applied. */
bool ra3d_cache_build(const Ra3dCacheKey& k)
{
    Ra3dCache& C = g_ra3dc;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    const bool wasFailed = C.failed;
    ra3d_cache_free();
    C.failed = wasFailed;
    if (C.failed) return false;
    C.key = k;
    const Ra3dGround& G = g_ra3d;
    const int W = g_raStaticMap.MapCellWidth, H = g_raStaticMap.MapCellHeight;
    const int X0 = g_raStaticMap.MapCellX, Y0 = g_raStaticMap.MapCellY;
    C.nCells = W * H;
    C.groundOf.assign((size_t)C.nCells, -1);
    C.floorOf.assign((size_t)C.nCells, -1);
    std::vector<float>& g = C.A.geo;
    g.reserve((size_t)C.nCells * 30);
    for (int i = 0; i < C.nCells; i++) {
        const int cx = X0 + i % W, cy = Y0 + i / W;
        const int s = ra3d_cell_slot(i, cx, cy);
        if (s < 0) continue;
        float u0, v0, u1, v1;
        ra3d_slot_uv(s, &u0, &v0, &u1, &v1);
        C.groundOf[i] = (int)C.recCell.size();
        C.recCell.push_back(i);
        ra3d_cache_put_cell(g, cx, cy, u0, v0, u1, v1);
    }
    C.nGround = (int)C.recCell.size();
    const std::vector<PackCell>& wet = g_waterRa.cell;
    for (size_t f = 0; f < wet.size(); f++) {
        const PackCell& c = wet[f];
        if (!c.holes && !water_plane_covers(c)) continue;
        const int ax = c.x - X0, ay = c.y - Y0;
        if (ax < 0 || ay < 0 || ax >= W || ay >= H) continue;
        const int i = ay * W + ax;
        C.floorOf[i] = (int)C.recCell.size();
        C.recCell.push_back(i);
        C.floorSrc.push_back((int)f);
        ra3d_cache_put_cell(g, c.x, c.y, c.u0, c.v0, c.u1, c.v1, &c);
    }
    C.A.col.assign(C.recCell.size() * 6 * 4, 0.0f);

    /* the strips */
    const TerrainSeams& S = g_ra3dSeams;
    std::vector<float>& sg = C.B.geo;
    int nstrips = 0;
    for (int pass = 0; pass < 2; pass++) {
        C.stripOf[pass].assign((size_t)C.nCells, -1);
        C.stripFirst[pass] = (size_t)nstrips;
        TsPass P;
        if (!S.ok || G.set != FX_TEX_ENH || !ts_pass(S, pass, &P)) continue;
        for (int i = 0; i < C.nCells; i++) {
            const int ax = i % W, ay = i / W, cx = X0 + ax, cy = Y0 + ay;
            const int sa = G.cellBase[i];
            if (sa < 0 || G.slot[sa].name == G.clearName) continue;
            const int bx = ax + (pass ? 0 : 1), by = ay + (pass ? 1 : 0);
            if (bx >= W || by >= H) continue;
            const int bi = by * W + bx;
            const int sb = G.cellBase[bi];
            if (sb < 0 || G.slot[sb].name == G.clearName) continue;
            if (ra3d_road_slot(sa) && ra3d_road_slot(sb) && ra3d_roads_ready()) continue;
            const int drawn = ra3d_cell_slot(bi, X0 + bx, Y0 + by);
            const int sbv = sb * TS_VARS + (drawn == sb ? 0 : G.slot[drawn].var);
            const int kk = (*P.idx)[sbv];
            if (kk < 0) continue;
            if ((*P.feat)[sbv] && S.cliffTmpl[G.slot[sa].name & 0xFFFF]) continue;
            float u0, v0, u1, v1;
            ra3d_slot_uv(ra3d_cell_slot(i, cx, cy), &u0, &v0, &u1, &v1);
            C.stripOf[pass][i] = nstrips;
            C.stripCell[pass].push_back(i);
            C.stripBx[pass].push_back(X0 + bx);
            C.stripBy[pass].push_back(Y0 + by);
            C.stripK[pass].push_back(kk);
            const unsigned v0i = (unsigned)nstrips * TS_LAT;
            for (int ai = 0; ai <= TS_NA; ai++)
                for (int xi = 0; xi <= TS_NX; xi++) {
                    float fx, fz, out[7];
                    ts_corner_f(S, pass, ai, xi, &fx, &fz);
                    ts_corner_geo(S, pass, P, kk, cx, cy, u0, u1, v0, v1, 1.0f, 1.0f, fx, fz, out);
                    sg.insert(sg.end(), out, out + 7);
                    C.fxz.push_back(fx); C.fxz.push_back(fz);
                }
            for (int ia = 0; ia < TS_NA; ia++)
                for (int ix = 0; ix < TS_NX; ix++) {
                    int q[6];
                    ts_quad_corners(pass, ia, ix, q);
                    for (int j = 0; j < 6; j++) C.idx.push_back(v0i + (unsigned)q[j]);
                }
            nstrips++;
        }
    }
    C.B.col.assign((size_t)nstrips * TS_LAT * 4, 0.0f);

    if (!ra3d_cache_store(&C.A.geoVbo, GL_ARRAY_BUFFER, g.empty() ? NULL : &g[0], g.size() * sizeof(float), GL_STATIC_DRAW)
        || !ra3d_cache_store(&C.A.colVbo, GL_ARRAY_BUFFER, NULL, C.A.col.size() * sizeof(float), GL_DYNAMIC_DRAW))
        return false;
    if (nstrips
        && (!ra3d_cache_store(&C.B.geoVbo, GL_ARRAY_BUFFER, &sg[0], sg.size() * sizeof(float), GL_STATIC_DRAW)
            || !ra3d_cache_store(&C.B.colVbo, GL_ARRAY_BUFFER, NULL, C.B.col.size() * sizeof(float), GL_DYNAMIC_DRAW)
            || !ra3d_cache_store(&C.B.idxVbo, GL_ELEMENT_ARRAY_BUFFER, &C.idx[0],
                                 C.idx.size() * sizeof(unsigned), GL_STATIC_DRAW)))
        return false;
    C.A.dirtyLo = C.A.dirtyHi = 0;
    C.B.dirtyLo = C.B.dirtyHi = 0;
    C.light.assign((size_t)C.nCells * 4, 0.0f);
    C.lit.assign((size_t)C.nCells, 0);
    C.lightAt.assign((size_t)C.nCells, 0u);
    C.built = true;
    C.revSeq = ground_rev_current() ? g_groundSeq : 0;
    fprintf(stderr, "GROUND|ra|cache|%s|cells=%d|floor=%d|strips=%d+%d|%.1f MB|%.1f ms\n",
            g_raStaticScene.c_str(), C.nGround, (int)C.recCell.size() - C.nGround,
            (int)C.stripCell[0].size(), (int)C.stripCell[1].size(),
            (double)((g.size() + C.A.col.size() + sg.size() + C.B.col.size()) * sizeof(float)
                     + C.idx.size() * sizeof(unsigned)) / (1024.0 * 1024.0),
            (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency());
    return true;
}

/* A BUILDING MOVES A FEW CELLS, NOT THE MAP (terrain_cache.h, tcache_patch, for the same
   arrangement on Tiberian Dawn's ground). When the key differs in nothing but the pad
   epoch, the ground, floor and strip records of the cells stamped since the last refresh
   are laid again with the build's own functions and sent over their old bytes. The
   lights, colours and the normal pass's buffer read no height and stay. */
bool ra3d_cache_patch(const Ra3dCacheKey& k)
{
    Ra3dCache& C = g_ra3dc;
    if (!C.built || !ground_patch_on() || !ground_rev_current() || g_groundWholeSeq > C.revSeq) return false;
    Ra3dCacheKey a = k, b = C.key;
    a.padEpoch = b.padEpoch = 0;
    if (memcmp(&a, &b, sizeof a) != 0) return false;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    const unsigned since = C.revSeq;
    const int W = g_raStaticMap.MapCellWidth;
    const int X0 = g_raStaticMap.MapCellX, Y0 = g_raStaticMap.MapCellY;
    long cells = 0, strips = 0;
    size_t lo = 0, hi = 0;
    std::vector<float> fresh;
    for (size_t r = 0; r < C.recCell.size(); r++) {
        const int i = C.recCell[r];
        const int cx = X0 + i % W, cy = Y0 + i / W;
        if (!ground_rev_moved(since, cx, cy, cx, cy)) continue;
        fresh.clear();
        if ((int)r < C.nGround) {
            float u0, v0, u1, v1;
            ra3d_slot_uv(ra3d_cell_slot(i, cx, cy), &u0, &v0, &u1, &v1);
            ra3d_cache_put_cell(fresh, cx, cy, u0, v0, u1, v1);
        } else {
            const PackCell& c = g_waterRa.cell[C.floorSrc[r - C.nGround]];
            ra3d_cache_put_cell(fresh, c.x, c.y, c.u0, c.v0, c.u1, c.v1, &c);
        }
        ground_patch_record(C.A.geoVbo, C.A.geo, 5, 6, r, &fresh[0], lo, hi, cells);
    }
    ground_send_range(C.A.geoVbo, C.A.geo, 5, lo, hi);
    const TerrainSeams& S = g_ra3dSeams;
    lo = hi = 0;
    for (int pass = 0; pass < 2; pass++) {
        TsPass P;
        if (C.stripCell[pass].empty() || !ts_pass(S, pass, &P)) continue;
        for (size_t r = 0; r < C.stripCell[pass].size(); r++) {
            const int i = C.stripCell[pass][r];
            const int cx = X0 + i % W, cy = Y0 + i / W;
            const int bx = C.stripBx[pass][r], by = C.stripBy[pass][r];
            if (!ground_rev_moved(since, cx, cy, cx, cy) && !ground_rev_moved(since, bx, by, bx, by)) continue;
            float u0, v0, u1, v1;
            ra3d_slot_uv(ra3d_cell_slot(i, cx, cy), &u0, &v0, &u1, &v1);
            float out[TS_LAT * 7];
            int j = 0;
            for (int ai = 0; ai <= TS_NA; ai++)
                for (int xi = 0; xi <= TS_NX; xi++, j++) {
                    float fx, fz;
                    ts_corner_f(S, pass, ai, xi, &fx, &fz);
                    ts_corner_geo(S, pass, P, C.stripK[pass][r], cx, cy, u0, u1, v0, v1, 1.0f, 1.0f, fx, fz, &out[j * 7]);
                }
            ground_patch_record(C.B.geoVbo, C.B.geo, 7, TS_LAT, C.stripFirst[pass] + r, out, lo, hi, strips);
        }
    }
    ground_send_range(C.B.geoVbo, C.B.geo, 7, lo, hi);
    C.key = k;
    C.revSeq = g_groundSeq;
    const double ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
    if (ground_patch_verify()) {
        /* The GPU must hold the arrays and the arrays must be what a whole rebuild lays
           now; the rebuild is then kept, which is the old path. */
        std::vector<float> gpuA(C.A.geo.size()), gpuB(C.B.geo.size());
        const bool read = ground_read_buffer(GL_ARRAY_BUFFER, C.A.geoVbo, gpuA.size() * sizeof(float), gpuA.data())
            && (C.B.geo.empty() || ground_read_buffer(GL_ARRAY_BUFFER, C.B.geoVbo, gpuB.size() * sizeof(float), gpuB.data()));
        const bool gpuOk = !read || (gpuA == C.A.geo && gpuB == C.B.geo);
        const std::vector<float> wantA = C.A.geo, wantB = C.B.geo;
        const std::vector<int> recA = C.recCell, recB0 = C.stripCell[0], recB1 = C.stripCell[1];
        const bool ok = ra3d_cache_build(k);
        const bool same = ok && C.A.geo == wantA && C.B.geo == wantB && C.recCell == recA
            && C.stripCell[0] == recB0 && C.stripCell[1] == recB1;
        fprintf(stderr, "GROUNDPATCH|verify|ra cache|%s|gpu=%s|cells=%ld|strips=%ld\n",
                same && gpuOk ? "ok" : "MISMATCH", read ? (gpuOk ? "ok" : "MISMATCH") : "unread", cells, strips);
        return ok;
    }
    fprintf(stderr, "GROUNDPATCH|ra cache|cells=%ld|strips=%ld|%.2f ms\n", cells, strips, ms);
    return true;
}

/* Ready to draw from: the shape current (built now if not), or false when the loops run. */
bool ra3d_cache_ready(void)
{
    if (!g_ra3d.ok || !ra3d_cache_usable()) return false;
    Ra3dCacheKey k;
    ra3d_cache_key_now(&k);
    if (!g_ra3dc.built || memcmp(&k, &g_ra3dc.key, sizeof k) != 0) {
        const GLuint bound = gls_array_binding();
        const bool ok = ra3d_cache_patch(k) || ra3d_cache_build(k);
        gr_glBindBuffer(GL_ARRAY_BUFFER, bound);
        if (!ok) return false;
    }
    return true;
}

/* A new frame's worth of light: every cell is computed afresh the first time a pass after
   this asks for it. Each ground pass of a frame calls it once, before its first draw. */
void ra3d_cache_frame(void)
{
    Ra3dCache& C = g_ra3dc;
    if (++C.stamp == 0) {               /* wrapped: no cell may look computed */
        std::fill(C.lightAt.begin(), C.lightAt.end(), 0u);
        C.stamp = 1;
    }
    C.sig.clear();
}

/* WHAT A CELL'S LIGHT IS COMPUTED FROM, besides the shroud's corner field (which only the
   engine's refresh moves, between frames). The shade is built lazily by whichever pass
   asks first, and the sea's surface asks for it between the floor and the ground on a
   mission's first frame, so the light a frame remembered can go stale inside the frame;
   each pass compares this before it draws and starts the frame's light again if it moved. */
void ra3d_cache_pass(void)
{
    Ra3dCache& C = g_ra3dc;
    const int sig[11] = { g_shadeReady ? 1 : 0, (int)g_shadeGen, ra3d_flat_ground() ? 1 : 0,
                          g_shroudTerrainLight, g_shroudSoft, g_shroudRimOn, g_shroudOn,
                          g_shroudValid, g_shroudRevealed ? 1 : 0, g_shroudEditorOff ? 1 : 0,
                          ra3d_one_sun() ? 1 : 0 };
    if (C.sig.size() == 11 && !memcmp(&C.sig[0], sig, sizeof sig)) return;
    if (!C.sig.empty()) ra3d_cache_frame();     /* moved since the frame's first pass */
    C.sig.assign(sig, sig + 11);
}

void ra3d_cache_colour_rec(int rec, const float s[4])
{
    Ra3dCache& C = g_ra3dc;
    float* c = &C.A.col[(size_t)rec * 6 * 4];
    /* corners in drawing order: NW, SW, NE, NE, SW, SE = light index 0, 3, 1, 1, 3, 2 */
    static const int order[6] = { 0, 3, 1, 1, 3, 2 };
    for (int j = 0; j < 6; j++) {
        c[0] = c[1] = c[2] = s[order[j]];
        c[3] = 1.0f;                    /* glColor3f's alpha */
        c += 4;
    }
    tcache_dirty(C.A, (size_t)rec * 6, (size_t)rec * 6 + 6);
}

/* Map cell i's light this frame; when it is not the one remembered, its ground, its floor
   and the strips it lays are coloured again. */
void ra3d_cache_light(int i)
{
    Ra3dCache& C = g_ra3dc;
    if (C.stamp && C.lightAt[i] == C.stamp) return;
    C.lightAt[i] = C.stamp;
    const int W = g_raStaticMap.MapCellWidth;
    float s[4];
    ra3d_cell_light(g_raStaticMap.MapCellX + i % W, g_raStaticMap.MapCellY + i / W, s);
    float* was = &C.light[(size_t)i * 4];
    if (C.lit[i] && !memcmp(was, s, sizeof s)) return;
    memcpy(was, s, sizeof s);
    C.lit[i] = 1;
    C.recoloured++;
    if (C.groundOf[i] >= 0) ra3d_cache_colour_rec(C.groundOf[i], s);
    if (C.floorOf[i] >= 0) ra3d_cache_colour_rec(C.floorOf[i], s);
    static const unsigned char notint[4][3] = { {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0} };
    for (int p = 0; p < 2; p++) {
        const int k = C.stripOf[p].empty() ? -1 : C.stripOf[p][i];
        if (k < 0) continue;
        const size_t v0 = (size_t)k * TS_LAT;
        for (int j = 0; j < TS_LAT; j++)
            ts_corner_rgba(s, notint, false, C.fxz[(v0 + j) * 2], C.fxz[(v0 + j) * 2 + 1],
                           &C.B.col[(v0 + j) * 4]);
        tcache_dirty(C.B, v0, v0 + TS_LAT);
    }
}

Ra3dGetBufferSubData g_ra3dGetSub = NULL;
int  g_ra3dVerify = -1;
long g_ra3dVerRecs = 0, g_ra3dVerBad = 0;

bool ra3d_verify_on(void)
{
    if (g_ra3dVerify < 0) {
        const char* e = getenv("OPENCNC3D_RA3DCACHE_VERIFY");
        g_ra3dVerify = (e && strcmp(e, "0")) ? 1 : 0;
        if (g_ra3dVerify) {
            g_ra3dGetSub = (Ra3dGetBufferSubData)SDL_GL_GetProcAddress("glGetBufferSubData");
            if (!g_ra3dGetSub) g_ra3dGetSub = (Ra3dGetBufferSubData)SDL_GL_GetProcAddress("glGetBufferSubDataARB");
            if (!g_ra3dGetSub) {
                fprintf(stderr, "GROUND|ra|verify|unavailable|no glGetBufferSubData\n");
                g_ra3dVerify = 0;
            }
        }
    }
    return g_ra3dVerify == 1;
}

void ra3d_verify_read(GLenum target, GLuint vbo, size_t bytes, void* out)
{
    if (!bytes) return;
    const GLuint bound = gls_array_binding();
    gr_glBindBuffer(target, vbo);
    g_ra3dGetSub(target, 0, (FxGLsizeiptr)bytes, out);
    gr_glBindBuffer(target, 0);
    gr_glBindBuffer(GL_ARRAY_BUFFER, bound);
}

/* The ground's or the floor's records the pass just drew, or the normal pass's colours. */
void ra3d_verify_cells(const std::vector<GLint>& first, const std::vector<GLsizei>& count, bool nrm,
                              bool level)
{
    if (!ra3d_verify_on() || first.empty()) return;
    Ra3dCache& C = g_ra3dc;
    const int W = g_raStaticMap.MapCellWidth;
    std::vector<float> geo(C.A.geo.size()), col(nrm ? (size_t)C.nGround * 18 : C.A.col.size());
    ra3d_verify_read(GL_ARRAY_BUFFER, C.A.geoVbo, geo.size() * sizeof(float), geo.empty() ? NULL : &geo[0]);
    ra3d_verify_read(GL_ARRAY_BUFFER, nrm ? C.nrmVbo : C.A.colVbo, col.size() * sizeof(float),
                     col.empty() ? NULL : &col[0]);
    static const unsigned char up[3] = { 128, 255, 128 };
    static const int dx[6] = { 0, 0, 1, 1, 0, 1 }, dz[6] = { 0, 1, 0, 0, 1, 1 };
    static const int order[6] = { 0, 3, 1, 1, 3, 2 };
    for (size_t j = 0; j < first.size(); j++)
        for (int r = first[j] / 6; r < (first[j] + count[j]) / 6; r++) {
            g_ra3dVerRecs++;
            const int i = C.recCell[r];
            const int cx = g_raStaticMap.MapCellX + i % W, cy = g_raStaticMap.MapCellY + i / W;
            float u0, v0, u1, v1;
            if (r < C.nGround) ra3d_slot_uv(ra3d_cell_slot(i, cx, cy), &u0, &v0, &u1, &v1);
            else {
                const PackCell& c = g_waterRa.cell[C.floorSrc[r - C.nGround]];
                if (c.x != cx || c.y != cy) ra3d_verify_bad("floor cell", r);
                u0 = c.u0; v0 = c.v0; u1 = c.u1; v1 = c.v1;
            }
            std::vector<float> want;
            const PackCell* floor = r < C.nGround ? NULL : &g_waterRa.cell[C.floorSrc[r - C.nGround]];
            ra3d_cache_put_cell(want, cx, cy, u0, v0, u1, v1, floor);
            if (memcmp(&want[0], &geo[(size_t)r * 30], 30 * sizeof(float))) ra3d_verify_bad("corners", r);
            if (nrm) {
                bool bad = false;
                for (int k = 0; k < 6 && !bad; k++) {
                    int x = cx + dx[k], z = cy + dz[k];
                    x = x < 0 ? 0 : x > g_gridW ? g_gridW : x;
                    z = z < 0 ? 0 : z > g_gridH ? g_gridH : z;
                    const unsigned char* n = level ? up : terrain_cell_normal(cx,cy,x,z);
                    for (int q = 0; q < 3 && !bad; q++)
                        if ((float)n[q] * (1.0f / 255.0f) != col[((size_t)r * 6 + k) * 3 + q]) bad = true;
                }
                if (bad) ra3d_verify_bad("normal", r);
                continue;
            }
            float L[4];
            ra3d_cell_light(cx, cy, L);
            for (int k = 0; k < 6; k++) {
                const float* c = &col[((size_t)r * 6 + k) * 4];
                const float sv = L[order[k]];
                if (memcmp(&c[0], &sv, 4) || memcmp(&c[1], &sv, 4) || memcmp(&c[2], &sv, 4) || c[3] != 1.0f) {
                    ra3d_verify_bad("light", r);
                    break;
                }
            }
        }
}

/* The strips a pass just drew: their corners, coordinates, indices and light. */
void ra3d_verify_strips(int pass, const std::vector<size_t>& first, const std::vector<GLsizei>& count)
{
    if (!ra3d_verify_on() || first.empty()) return;
    Ra3dCache& C = g_ra3dc;
    const TerrainSeams& S = g_ra3dSeams;
    TsPass P;
    if (!ts_pass(S, pass, &P)) return;
    const int W = g_raStaticMap.MapCellWidth;
    std::vector<float> geo(C.B.geo.size()), col(C.B.col.size());
    std::vector<unsigned> idx(C.idx.size());
    ra3d_verify_read(GL_ARRAY_BUFFER, C.B.geoVbo, geo.size() * sizeof(float), &geo[0]);
    ra3d_verify_read(GL_ARRAY_BUFFER, C.B.colVbo, col.size() * sizeof(float), &col[0]);
    ra3d_verify_read(GL_ELEMENT_ARRAY_BUFFER, C.B.idxVbo, idx.size() * sizeof(unsigned), &idx[0]);
    static const unsigned char notint[4][3] = { {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0} };
    for (size_t j = 0; j < first.size(); j++)
        for (size_t f = first[j]; f < first[j] + (size_t)count[j]; f += TS_IDX) {
            g_ra3dVerRecs++;
            const int st = (int)(f / TS_IDX), r = st - (int)C.stripFirst[pass];
            const int i = C.stripCell[pass][r];
            const int cx = g_raStaticMap.MapCellX + i % W, cy = g_raStaticMap.MapCellY + i / W;
            float u0, v0, u1, v1, L[4];
            ra3d_slot_uv(ra3d_cell_slot(i, cx, cy), &u0, &v0, &u1, &v1);
            ra3d_cell_light(cx, cy, L);
            bool bad = false;
            for (int ai = 0; ai <= TS_NA && !bad; ai++)
                for (int xi = 0; xi <= TS_NX && !bad; xi++) {
                    const size_t v = (size_t)st * TS_LAT + ai * (TS_NX + 1) + xi;
                    float fx, fz, out[7], rgba[4];
                    ts_corner_f(S, pass, ai, xi, &fx, &fz);
                    ts_corner_geo(S, pass, P, C.stripK[pass][r], cx, cy, u0, u1, v0, v1, 1.0f, 1.0f, fx, fz, out);
                    ts_corner_rgba(L, notint, false, fx, fz, rgba);
                    if (memcmp(out, &geo[v * 7], sizeof out)) { ra3d_verify_bad("strip corners", st); bad = true; }
                    else if (memcmp(rgba, &col[v * 4], sizeof rgba)) { ra3d_verify_bad("strip light", st); bad = true; }
                }
            for (int ia = 0; ia < TS_NA && !bad; ia++)
                for (int ix = 0; ix < TS_NX && !bad; ix++) {
                    int q[6];
                    ts_quad_corners(pass, ia, ix, q);
                    for (int k = 0; k < 6; k++)
                        if (idx[f + (size_t)(ia * TS_NX + ix) * 6 + k] != (unsigned)st * TS_LAT + (unsigned)q[k]) {
                            ra3d_verify_bad("strip index", st);
                            bad = true;
                            break;
                        }
                }
        }
}

/* Records [first, first + 6 n) of the ground stage as triangles: the colour array the
   stage's, or with `nrm` the normal pass's and no texture coordinates. Then the
   current colour and coordinate the last corner left, as the per-corner calls did. */
void ra3d_cache_draw_runs(const std::vector<GLint>& first, const std::vector<GLsizei>& count, bool nrm)
{
    Ra3dCache& C = g_ra3dc;
    const GLuint bound = gls_array_binding();
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    tcache_arrays_begin(C.A, 5 * sizeof(float), false);
    if (nrm) {
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        gr_glBindBuffer(GL_ARRAY_BUFFER, C.nrmVbo);
        glColorPointer(3, GL_FLOAT, 3 * sizeof(float), (const void*)0);
    }
    for (size_t j = 0; j < first.size(); j++) glDrawArrays(GL_TRIANGLES, first[j], count[j]);
    glPopClientAttrib();
    gr_glBindBuffer(GL_ARRAY_BUFFER, bound);
    if (!nrm) {
        const size_t last = (size_t)(first.back() + count.back() - 1);
        const float* geo = &C.A.geo[last * 5];
        glTexCoord2f(geo[3], geo[4]);
    }
}

/* THE GROUND: one textured cell per map cell, two triangles split SW-NE as Tiberian
   Dawn's ground is, on the scene's heights, lit with the corner shade times the shroud.
   With `sea` the sea is drawn under it: the sheet's alpha (the water cut with its soft
   ramp) is blended over it, as Tiberian Dawn's terrain is over its sea; without, the
   alpha is not read and the ground is opaque. */
/* Optional three-material clear-ground finish. Eligibility comes from the engine's
   original template names, never a painted colour or a changed map template. Kept
   outside the ground cache: its existing geometry/light verification remains exact,
   and the same function below is called for the sea reflection as for the world. */
void ra3d_draw_clear_blend(void)
{
    const Ra3dGround& G = g_ra3d;
    if ((!g_fxActive && !g_clearBlendPrepareOnly) || !g_fx.enabled || g_fx.dos_classic || !ra3d_own_ground()
        || !G.ok || (G.theater != 'T' && G.theater != 'S') || G.set != FX_TEX_ENH
        || !clear_blend_requested()) return;
    const int W = g_raStaticMap.MapCellWidth, H = g_raStaticMap.MapCellHeight;
    const int X0 = g_raStaticMap.MapCellX, Y0 = g_raStaticMap.MapCellY;
    if (W <= 0 || H <= 0 || g_gridW <= 0 || g_gridH <= 0) return;

    static std::vector<unsigned char> eligible;
    static std::vector<int> grassMasks;
    static unsigned sheet = ~0u;
    static int width = 0, height = 0, count = 0;
    if (sheet != g_ra3dSheetGen || width != g_gridW || height != g_gridH) {
        eligible.assign((size_t)g_gridW * g_gridH, 0);
        grassMasks.assign(eligible.size(),-1);
        count = 0;
        for (int i = 0; i < W * H; i++) {
            const int x = X0 + i % W, z = Y0 + i / W;
            if (x < 0 || z < 0 || x >= g_gridW || z >= g_gridH) continue;
            char name[17];
            ra3d_template_name(g_raStaticMap.StaticCells[i].TemplateTypeName, name);
            int mask=0;
            if(strcmp(name,"CLEAR1")) {
                const int slot=ra3d_cell_slot(i,x,z);
                if(slot<0)continue;
                const Ra3dSlot& material=G.slot[slot];
                mask=terrain_grass_mask_ra(name,material.icon,material.var);
            }
            if(mask<0)continue;
            const size_t ci=(size_t)z*g_gridW+x;
            eligible[ci]=1;grassMasks[ci]=mask;count++;
        }
        sheet = g_ra3dSheetGen; width = g_gridW; height = g_gridH;
    }
    if (!count || !clear_blend_prepare(g_gridW, g_gridH, eligible,
                                       clear_blend_seed(g_raStaticScene.c_str()), G.theater == 'S' ? 1.0f : g_fx.clear_saturation)) return;
    if (g_clearBlendPrepareOnly) return;

    static std::vector<ClearBlendCell> visible;
    visible.clear();
    for (int i = 0; i < W * H; i++) {
        const int x = X0 + i % W, z = Y0 + i / W;
        if (x < 0 || z < 0 || x >= g_gridW || z >= g_gridH
            || !eligible[(size_t)z * g_gridW + x]
            || !cell_shown(x, z) || !cell_in_view(x, z)) continue;
        ClearBlendCell c;
        memset(&c, 0, sizeof c);
        c.x = x; c.z = z;c.grassMask=grassMasks[(size_t)z*g_gridW+x];
        if (G.theater == 'S' && c.grassMask > 0) {
            /* A continuing rock face keeps its authored matte. Only a neighbour's
               explicit exposed snow can soften the otherwise rectangular cell cut. */
            const int nx[4]={x-1,x+1,x,x},nz[4]={z,z,z-1,z+1};
            for(int e=0;e<4;e++) if(nx[e]>=0 && nz[e]>=0 && nx[e]<g_gridW && nz[e]<g_gridH)
                c.groundEdges[e]=(float)(grassMasks[(size_t)nz[e]*g_gridW+nx[e]]+1);
        }
        c.height[0] = terrain_cell_corner_y(x,z,x, z);
        c.height[1] = terrain_cell_corner_y(x,z,x + 1, z);
        c.height[2] = terrain_cell_corner_y(x,z,x + 1, z + 1);
        c.height[3] = terrain_cell_corner_y(x,z,x, z + 1);
        ra3d_cell_light(x, z, c.light);
        visible.push_back(c);
    }
    if (visible.empty()) return;
    clear_blend_draw(visible, false); /* Red Alert's ground has light, no TD vertex tint. */
    static std::string reported;
    if (reported != G.key) {
        fprintf(stderr, "CLEARBLEND|ra|scene=%s|theater=%s|original=CLEAR1+outlined-features|eligible=%d|visible=%lu\n",
                g_raStaticScene.c_str(), G.theater == 'S' ? "RA_SNOW" : "TEMPERAT", count, (unsigned long)visible.size());
        reported = G.key;
    }
}

bool ra3d_foundation_material(int x,int z,GLuint* texture,float uv[4])
{
    const int W=g_raStaticMap.MapCellWidth,H=g_raStaticMap.MapCellHeight;
    const int rx=x-g_raStaticMap.MapCellX,rz=z-g_raStaticMap.MapCellY;
    if(!g_ra3d.ok||rx<0||rz<0||rx>=W||rz>=H)return false;
    const int slot=ra3d_cell_slot(rz*W+rx,x,z);if(slot<0)return false;
    ra3d_slot_uv(slot,&uv[0],&uv[1],&uv[2],&uv[3]);
    *texture=g_ra3d.dryTex?g_ra3d.dryTex:g_ra3d.tex;
    return *texture!=0;
}

int g_ra3dCellsDrawn = 0;

void ra3d_draw_ground(bool sea, bool deferSnow, bool opaqueDepth,
                             bool writeDepth, bool depthPrepared)
{
    GLint priorDepthFunc = GL_LESS;
    if (sea) glGetIntegerv(GL_DEPTH_FUNC, &priorDepthFunc);
    /* A feathered terrain pixel is a colour mixture, not an opaque height owner.
       Writing its raised native/physical height into the scene depth made a
       translucent blue fringe become a solid plate in every later post pass.
       Own depth only with the opaque core, then blend the colour without writes.
       Road joins and clear-blend mattes never participate in this depth prepass. */
    if (sea && !opaqueDepth && !depthPrepared) {
        glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_CURRENT_BIT);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glDepthMask(GL_TRUE);
        ra3d_draw_ground(true, true, true);
        glPopAttrib();
    }
    g_ra3dCellsDrawn = 0;
    const Ra3dGround& G = g_ra3d;
    const int W = g_raStaticMap.MapCellWidth, H = g_raStaticMap.MapCellHeight;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,sea&&G.dryTex?G.dryTex:G.tex);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    if (sea) {
        glEnable(GL_ALPHA_TEST);
        /* A 0.999 GREATER reference rounds to 1 on NVIDIA, rejecting all
           opaque land. Use the exact endpoint for the opaque-only prepass. */
        glAlphaFunc(opaqueDepth ? GL_GEQUAL : GL_GREATER, opaqueDepth ? 1.0f : 0.02f);
        glDepthFunc(GL_LEQUAL); // colour must pass the opaque core's equal depth
        glDepthMask(opaqueDepth && writeDepth ? GL_TRUE : GL_FALSE);
        if (opaqueDepth) glDisable(GL_BLEND);
        else { glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); }
    } else {
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_BLEND);
    }
    if (ra3d_cache_ready()) {
        ra3d_cache_pass();
        Ra3dCache& C = g_ra3dc;
        static std::vector<GLint> first;
        static std::vector<GLsizei> count;
        first.clear(); count.clear();
        for (int r = 0; r < C.nGround; r++) {
            const int i = C.recCell[r];
            const int cx = g_raStaticMap.MapCellX + i % W, cy = g_raStaticMap.MapCellY + i / W;
            if (!cell_shown(cx, cy) || !cell_in_view(cx, cy) || terrain_surface_has_cell(cx,cy)) continue;
            ra3d_cache_light(i);
            g_ra3dCellsDrawn++;
            ra3d_run_add(first, count, r);
        }
        if (!first.empty()) {
            ra3d_cache_upload(C.A);
            ra3d_cache_draw_runs(first, count, false);
            ra3d_verify_cells(first, count, false, false);
        }
    } else {
    glBegin(GL_TRIANGLES);
    for (int i = 0; i < W * H; i++) {
        const int cx = g_raStaticMap.MapCellX + i % W, cy = g_raStaticMap.MapCellY + i / W;
        if (!cell_shown(cx, cy) || !cell_in_view(cx, cy) || terrain_surface_has_cell(cx,cy)) continue;
        const int s = ra3d_cell_slot(i, cx, cy);
        if (s < 0) continue;
        float u0, v0, u1, v1;
        ra3d_slot_uv(s, &u0, &v0, &u1, &v1);
        g_ra3dCellsDrawn++;
        const float x = (float)cx, z = (float)cy;
        float L[4];
        ra3d_cell_light(cx, cy, L);
        const float s00 = L[0], s10 = L[1], s11 = L[2], s01 = L[3];
        const float y00 = terrain_cell_corner_y(cx,cy,cx, cy), y10 = terrain_cell_corner_y(cx,cy,cx + 1, cy);
        const float y11 = terrain_cell_corner_y(cx,cy,cx + 1, cy + 1), y01 = terrain_cell_corner_y(cx,cy,cx, cy + 1);
        glColor3f(s00, s00, s00); glTexCoord2f(u0, v0); glVertex3f(x,        y00, z);
        glColor3f(s01, s01, s01); glTexCoord2f(u0, v1); glVertex3f(x,        y01, z + 1.0f);
        glColor3f(s10, s10, s10); glTexCoord2f(u1, v0); glVertex3f(x + 1.0f, y10, z);
        glColor3f(s10, s10, s10); glTexCoord2f(u1, v0); glVertex3f(x + 1.0f, y10, z);
        glColor3f(s01, s01, s01); glTexCoord2f(u0, v1); glVertex3f(x,        y01, z + 1.0f);
        glColor3f(s11, s11, s11); glTexCoord2f(u1, v1); glVertex3f(x + 1.0f, y11, z + 1.0f);
    }
    glEnd();
    }
    terrain_surface_draw(0,sea&&G.dryTex?G.dryTex:G.tex);
    if (!opaqueDepth && !deferSnow) ra3d_draw_road_joins();
    /* Reflections have no seam pass. In the main snow pass, apply the native
       ground matte after old strips so they cannot paint clipped cliff fragments back. */
    if (!opaqueDepth && (!deferSnow || G.theater != 'S')) ra3d_draw_clear_blend();
    if (sea) {
        glDisable(GL_BLEND);
        glDisable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.5f);
        glDepthMask(writeDepth ? GL_TRUE : GL_FALSE);
        glDepthFunc((GLenum)priorDepthFunc);
    }
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    foundation_steps_draw(0);
}

/* THE SEA FLOOR: the holed cells drawn opaque from the same sheet, before the sea, so
   what the surface lets through and bends is Red Alert's own painted water (and the
   painted shore under the shallows). Tiberian Dawn's floor is the cartridge's BOTTOM
   tile, a sandy bed that turned Red Alert's blue to a milky green under the wash. Same
   XY corners and diagonal as the ground.  Enhanced keeps the opaque floor below
   its body's shared water plane, so autoheight cannot poke blue plates through it. */
void ra3d_draw_floor(void)
{
    if (water_bed_draw()) return;
    const Ra3dGround& G = g_ra3d;
    const std::vector<PackCell>& cells = g_waterRa.cell;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, G.tex);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    if (ra3d_cache_ready()) {
        ra3d_cache_pass();
        Ra3dCache& C = g_ra3dc;
        const int W = g_raStaticMap.MapCellWidth;
        static std::vector<GLint> first;
        static std::vector<GLsizei> count;
        first.clear(); count.clear();
        const int n = (int)C.recCell.size();
        for (int r = C.nGround; r < n; r++) {
            const int i = C.recCell[r];
            const int cx = g_raStaticMap.MapCellX + i % W, cy = g_raStaticMap.MapCellY + i / W;
            if (!cell_shown(cx, cy) || !cell_in_view(cx, cy)) continue;
            ra3d_cache_light(i);
            ra3d_run_add(first, count, r);
        }
        if (!first.empty()) {
            ra3d_cache_upload(C.A);
            ra3d_cache_draw_runs(first, count, false);
            ra3d_verify_cells(first, count, false, false);
        }
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        return;
    }
    glBegin(GL_TRIANGLES);
    for (size_t i = 0; i < cells.size(); i++) {
        const PackCell& c = cells[i];
        if ((!c.holes && !water_plane_covers(c)) || !cell_shown(c.x, c.y) || !cell_in_view(c.x, c.y)) continue;
        const int cx = c.x, cy = c.y;
        const float x = (float)cx, z = (float)cy;
        float L[4];
        ra3d_cell_light(cx, cy, L);
        const float s00 = L[0], s10 = L[1], s11 = L[2], s01 = L[3];
        const float y00 = water_plane_floor_y(c, cx, cy), y10 = water_plane_floor_y(c, cx + 1, cy);
        const float y11 = water_plane_floor_y(c, cx + 1, cy + 1), y01 = water_plane_floor_y(c, cx, cy + 1);
        glColor3f(s00, s00, s00); glTexCoord2f(c.u0, c.v0); glVertex3f(x,        y00, z);
        glColor3f(s01, s01, s01); glTexCoord2f(c.u0, c.v1); glVertex3f(x,        y01, z + 1.0f);
        glColor3f(s10, s10, s10); glTexCoord2f(c.u1, c.v0); glVertex3f(x + 1.0f, y10, z);
        glColor3f(s10, s10, s10); glTexCoord2f(c.u1, c.v0); glVertex3f(x + 1.0f, y10, z);
        glColor3f(s01, s01, s01); glTexCoord2f(c.u0, c.v1); glVertex3f(x,        y01, z + 1.0f);
        glColor3f(s11, s11, s11); glTexCoord2f(c.u1, c.v1); glVertex3f(x + 1.0f, y11, z + 1.0f);
    }
    glEnd();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

int g_ra3dStripsDrawn = 0;

void ra3d_draw_seams(void)
{
    g_ra3dStripsDrawn = 0;
    const TerrainSeams& S = g_ra3dSeams;
    const Ra3dGround& G = g_ra3d;
    if (!S.ok || G.set != FX_TEX_ENH) return;
    const int W = g_raStaticMap.MapCellWidth, H = g_raStaticMap.MapCellHeight;
    const int X0 = g_raStaticMap.MapCellX, Y0 = g_raStaticMap.MapCellY;
    static const unsigned char notint[4][3] = { {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0} };
    if (ra3d_cache_ready()) {
        ra3d_cache_pass();
        /* both passes' light first: a strip of either pass is coloured from its cell's
           light, and the colours go down once, before the first strip is drawn */
        Ra3dCache& C = g_ra3dc;
        static std::vector<GLsizei> count[2];
        static std::vector<size_t> first[2];
        for (int pass = 0; pass < 2; pass++) {
            first[pass].clear(); count[pass].clear();
            const std::vector<int>& cellOf = C.stripCell[pass];
            const size_t base = C.stripFirst[pass];
            for (int r = 0; r < (int)cellOf.size(); r++) {
                const int i = cellOf[r];
                const int cx = X0 + i % W, cy = Y0 + i / W;
                if (!cell_shown(cx, cy) || !cell_in_view(cx, cy)) continue;
                if (!cell_shown(C.stripBx[pass][r], C.stripBy[pass][r])) continue;
                const int bi=(C.stripBy[pass][r]-Y0)*W+C.stripBx[pass][r]-X0;
                if(ra3d_unified_cliff_slot(G.cellBase[bi]))continue;
                ra3d_cache_light(i);
                g_ra3dStripsDrawn++;
                const size_t f = (base + (size_t)r) * TS_IDX;
                if (!count[pass].empty() && first[pass].back() + (size_t)count[pass].back() == f)
                    count[pass].back() += TS_IDX;
                else { first[pass].push_back(f); count[pass].push_back(TS_IDX); }
            }
        }
        ra3d_cache_upload(C.B);
        ts_strips_begin(false, G.tex);
        for (int pass = 0; pass < 2; pass++) {
            TsPass P;
            if (!ts_pass(S, pass, &P)) continue;
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D,water_fx_wanted()&&(pass?G.drySeamT:G.drySeamL)?(pass?G.drySeamT:G.drySeamL):P.tex);
            if (first[pass].empty()) continue;
            const GLuint bound = gls_array_binding();
            glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
            tcache_arrays_begin(C.B, 7 * sizeof(float), true);
            gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, C.B.idxVbo);
            for (size_t j = 0; j < first[pass].size(); j++)
                glDrawElements(GL_TRIANGLES, count[pass][j], GL_UNSIGNED_INT,
                               (const void*)(first[pass][j] * sizeof(unsigned)));
            gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
            glPopClientAttrib();
            gr_glBindBuffer(GL_ARRAY_BUFFER, bound);
            ra3d_verify_strips(pass, first[pass], count[pass]);
            /* the current colour and coordinates the last corner left, as the batch did */
            const size_t last = C.idx[first[pass].back() + (size_t)count[pass].back() - 1];
            const float* col = &C.B.col[last * 4];
            const float* geo = &C.B.geo[last * 7];
            glColor4f(col[0], col[1], col[2], col[3]);
            glTexCoord2f(geo[3], geo[4]);
            glMultiTexCoord2f(GL_TEXTURE1, geo[5], geo[6]);
        }
        ts_strips_end(false, false, 0, G.tex);
        glBindTexture(GL_TEXTURE_2D, 0);
        return;
    }
    ts_strips_begin(false, G.tex);
    for (int pass = 0; pass < 2; pass++) {
        TsPass P;
        if (!ts_pass(S, pass, &P)) continue;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,water_fx_wanted()&&(pass?G.drySeamT:G.drySeamL)?(pass?G.drySeamT:G.drySeamL):P.tex);
        g_tsBatch.clear();
        for (int i = 0; i < W * H; i++) {
            const int ax = i % W, ay = i / W, cx = X0 + ax, cy = Y0 + ay;
            if (!cell_shown(cx, cy) || !cell_in_view(cx, cy)) continue;
            const int sa = G.cellBase[i];
            if (sa < 0 || G.slot[sa].name == G.clearName) continue;          /* clear: nothing */
            const int bx = ax + (pass ? 0 : 1), by = ay + (pass ? 1 : 0);
            if (bx >= W || by >= H) continue;
            const int bi = by * W + bx;
            if (!cell_shown(X0 + bx, Y0 + by)) continue;
            const int sb = G.cellBase[bi];
            if (sb < 0 || G.slot[sb].name == G.clearName || ra3d_unified_cliff_slot(sb)) continue;
            if (ra3d_road_slot(sa) && ra3d_road_slot(sb) && ra3d_roads_ready()) continue;
            /* the strips of the painting that cell draws */
            const int drawn = ra3d_cell_slot(bi, X0 + bx, Y0 + by);
            const int sbv = sb * TS_VARS + (drawn == sb ? 0 : G.slot[drawn].var);
            const int k = (*P.idx)[sbv];
            if (k < 0) continue;
            if ((*P.feat)[sbv] && S.cliffTmpl[G.slot[sa].name & 0xFFFF]) continue;   /* never over a cliff */
            float s[4];
            ra3d_cell_light(cx, cy, s);
            float u0, v0, u1, v1;
            ra3d_slot_uv(ra3d_cell_slot(i, cx, cy), &u0, &v0, &u1, &v1);
            ts_strip_emit(S, pass, P, k, cx, cy, u0, u1, v0, v1, 1.0f, 1.0f, s, notint, false);
            g_ra3dStripsDrawn++;
        }
        imm_draw_triangles(g_tsBatch, true);
    }
    ts_strips_end(false, false, 0, G.tex);
    glBindTexture(GL_TEXTURE_2D, 0);
}

/* The normal pass's colours for the ground's corners: the scene's corner normal
   (g_normGrid, terrain_shade_build's encoding), straight up where the ground is flat.
   Static until the shade is rebuilt or the shape is. FLOATS, byte times 1/255, for the
   reason ground_normals_static gives: the immediate glColor3ubv they replace produced
   exactly that on macOS, where a byte array is converted as byte / 255 correctly rounded
   and differs in the last bit for some bytes. Three of them, so alpha is glColor3ub's 1. */
bool ra3d_cache_normals_ready(bool level)
{
    Ra3dCache& C = g_ra3dc;
    if (!ra3d_cache_ready() || C.nGround != C.nCells) return false;
    if (C.nrmBuilt && C.nrmLevel == (level ? 1 : 0) && C.nrmShade == g_shadeGen) return true;
    const int W = g_raStaticMap.MapCellWidth;
    std::vector<float> rgb((size_t)C.nGround * 6 * 3);
    static const int dx[6] = { 0, 0, 1, 1, 0, 1 }, dz[6] = { 0, 1, 0, 0, 1, 1 };
    static const unsigned char up[3] = { 128, 255, 128 };
    for (int r = 0; r < C.nGround; r++) {
        const int i = C.recCell[r];
        const int cx = g_raStaticMap.MapCellX + i % W, cy = g_raStaticMap.MapCellY + i / W;
        for (int j = 0; j < 6; j++) {
            const unsigned char* n = up;
            if (!level) {
                int x = cx + dx[j], z = cy + dz[j];
                x = x < 0 ? 0 : x > g_gridW ? g_gridW : x;
                z = z < 0 ? 0 : z > g_gridH ? g_gridH : z;
                n = terrain_cell_normal(cx,cy,x,z);
            }
            float* q = &rgb[((size_t)r * 6 + j) * 3];
            for (int k = 0; k < 3; k++) q[k] = (float)n[k] * (1.0f / 255.0f);
        }
    }
    const GLuint bound = gls_array_binding();
    const bool ok = ra3d_cache_store(&C.nrmVbo, GL_ARRAY_BUFFER, &rgb[0], rgb.size() * sizeof(float),
                                     GL_STATIC_DRAW);
    gr_glBindBuffer(GL_ARRAY_BUFFER, bound);
    if (!ok) return false;
    C.nrmBuilt = true;
    C.nrmLevel = level ? 1 : 0;
    C.nrmShade = g_shadeGen;
    return true;
}

/* The ground's normal for the post chain's sun: the scene's corner normal (g_normGrid,
   terrain_shade_build's encoding), straight up where the ground is flat, over the same
   cells the ground draws. */
void ra3d_ground_normals(void)
{
    if (!g_ra3d.ok) return;
    const int W = g_raStaticMap.MapCellWidth, H = g_raStaticMap.MapCellHeight;
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    /* THE CORNER NORMALS ARE BUILT HERE, before the first frame's normal pass reads them,
       as Tiberian Dawn's branch of fx_draw_terrain_normals does. The grid is otherwise
       built lazily by the first caller of terrain_shade, and under one sun nothing on Red
       Alert's ground asks for the shade: the first caller was whatever drew a building's
       apron, often a few seconds into the mission. Until then this pass drew the ground
       straight up while the relief surface (terrain_surface.h) drew its own true slope,
       so every relief cell on a slope was lit as a hard-edged patch with a dark seam,
       and all of them changed at once on the frame the grid appeared. */
    const bool wasReady = g_shadeReady;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    if (!ra3d_flat_ground() && !g_pack.corner.empty() && !g_shadeReady) terrain_shade_build();
    const bool level = ra3d_flat_ground() || g_pack.corner.empty() || !g_shadeReady;
    /* Once a mission, what the first normal pass drew the ground with: its corner normals
       ("built" here, or "ready" from an earlier caller), or "level" on a flat ground. */
    static std::string said;
    if (said != g_ra3d.key) {
        fprintf(stderr, "RA3D|normals|first pass|scene=%s|grid=%s|engine_frame=%d|drawn=%u|%.2f ms\n",
                g_raStaticScene.c_str(), level ? "level" : wasReady ? "ready" : "built",
                g_engineFrame, g_drawFrameSerial,
                (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency());
        said = g_ra3d.key;
    }
    if (ra3d_cache_normals_ready(level)) {
        Ra3dCache& C = g_ra3dc;
        static std::vector<GLint> first;
        static std::vector<GLsizei> count;
        first.clear(); count.clear();
        for (int r = 0; r < C.nGround; r++) {
            const int i = C.recCell[r];
            const int cx = g_raStaticMap.MapCellX + i % W, cy = g_raStaticMap.MapCellY + i / W;
            if (!cell_shown(cx, cy) || !cell_in_view(cx, cy)) continue;
            ra3d_run_add(first, count, r);
        }
        if (!first.empty()) {
            ra3d_cache_draw_runs(first, count, true);
            ra3d_verify_cells(first, count, true, level);
        }
        terrain_surface_draw(1,0);foundation_steps_draw(1);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        return;
    }
    glColor3ub(128, 255, 128);
    auto corner = [&](int px,int pz,int cx,int cz) {
        if (!level) {
            const int x = cx < 0 ? 0 : cx > g_gridW ? g_gridW : cx;
            const int z = cz < 0 ? 0 : cz > g_gridH ? g_gridH : cz;
            glColor3ubv(terrain_cell_normal(px,pz,x,z));
        }
        glVertex3f((float)cx, terrain_cell_corner_y(px,pz,cx,cz), (float)cz);
    };
    glBegin(GL_TRIANGLES);
    for (int i = 0; i < W * H; i++) {
        const int cx = g_raStaticMap.MapCellX + i % W, cy = g_raStaticMap.MapCellY + i / W;
        if (!cell_shown(cx, cy) || !cell_in_view(cx, cy)) continue;
        corner(cx,cy,cx, cy);     corner(cx,cy,cx, cy + 1); corner(cx,cy,cx + 1, cy);
        corner(cx,cy,cx + 1, cy); corner(cx,cy,cx, cy + 1); corner(cx,cy,cx + 1, cy + 1);
    }
    glEnd();
    terrain_surface_draw(1,0);foundation_steps_draw(1);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

/* THE GROUND PASS, in draw_frame's place for the sea, the terrain and the coast: the
   sheet built (or found built), the cells, then the strips. Returns false with nothing
   drawn when the map or the 1995 tiles cannot be read. */
bool ra3d_world_ground(void)
{
    if (!ra3d_ground_ensure()) return false;
    /* The floor is submitted before water_fx_draw, which used to be the first
       field synchronizer.  Its cached geometry now needs the body's plane too,
       including when physical terrain relief is disabled. */
    if (water_fx_wanted()) water_field_sync();
    static std::string reported;
    if (reported != g_ra3d.key) {
        /* heights=scene: laid on the mission's own scene's heightmap; flat: at 0 */
        fprintf(stderr, "RA3D|scene|ground=red alert|theater=%s|rect=%d,%d %dx%d|set=%s|heights=%s\n",
                ra3d_theater_name(g_ra3d.theater), g_raStaticMap.MapCellX, g_raStaticMap.MapCellY,
                g_raStaticMap.MapCellWidth, g_raStaticMap.MapCellHeight,
                g_ra3d.set == FX_TEX_ENH ? "enhanced" : "1995",
                ra3d_flat_ground() ? "flat" : "scene");
        reported = g_ra3d.key;
    }
    /* THE SEA (water_mod.h, on this map's source): capture the painted floor, draw
       the ground and its colour feathers, then resolve the live surface before foam.
       If the surface cannot draw, the ground stays opaque and the painted water shows.
       The frame profile's sections are Tiberian Dawn's names: the floor is the seabed,
       the surface the water, and the ground, its strips and the coast the terrain. */
    ra3d_cache_frame();
    bool sea = false;
    if (water_fx_wanted()) {
        ra3d_draw_floor();
        fprof_mark("seabed");
        sea = water_fx_draw();
        fprof_mark("water");
    }
    const bool coastColourDeferred = g_waterSurfaceDeferred;
    if(coastColourDeferred) {
        glPushAttrib(GL_ENABLE_BIT|GL_DEPTH_BUFFER_BIT|GL_COLOR_BUFFER_BIT);
        glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
        ra3d_draw_ground(true,true,true);
        glPopAttrib();
        water_fx_draw_after_terrain();
    }
    ra3d_draw_ground(sea, true, false, true, coastColourDeferred);
    ra3d_draw_seams();
    if (g_ra3d.theater == 'S') ra3d_draw_clear_blend();
    // Strips and the Snow matte must finish before the shared road colour.
    // Otherwise an old contact cap can paint a straight line over the join.
    ra3d_draw_road_joins();
    if (sea) water_shore_draw();
    {
        static int lastSea = -1;
        if ((int)sea != lastSea) {
            fprintf(stderr, "WATER|ra|frame|%s|sea=%d|field=%d|wet_texels=%d\n",
                    g_raStaticScene.c_str(), (int)sea, g_waterFieldTex ? 1 : 0, g_waterFieldWet);
            lastSea = (int)sea;
        }
    }
    /* OPENCNC3D_RA3DFRAME=1: what the frame laid, each time that changes (the gate's evidence
       that the ground and the strips are drawn, not only loaded) */
    static int lastCells = -1, lastStrips = -1;
    if ((g_ra3dCellsDrawn != lastCells || g_ra3dStripsDrawn != lastStrips)
        && getenv("OPENCNC3D_RA3DFRAME")) {
        fprintf(stderr, "RA3D|frame|%s|cells=%d|strips=%d|cam=%.1f,%.1f\n",
                g_raStaticScene.c_str(), g_ra3dCellsDrawn, g_ra3dStripsDrawn, g_camX, g_camZ);
        lastCells = g_ra3dCellsDrawn; lastStrips = g_ra3dStripsDrawn;
    }
    /* OPENCNC3D_RA3DCACHE_VERIFY=1: every frame, what the instrument checked and found,
       and how much light the frame had to send again (cells recoloured, stores sent) */
    if (ra3d_verify_on()) {
        fprintf(stderr, "GROUND|ra|verify|%s|cache=%d|records=%ld|bad=%ld|recoloured=%ld|uploads=%ld\n",
                g_raStaticScene.c_str(), g_ra3dc.built ? 1 : 0, g_ra3dVerRecs, g_ra3dVerBad,
                g_ra3dc.recoloured, g_ra3dc.uploads);
        g_ra3dc.recoloured = g_ra3dc.uploads = 0;
    }
    return true;
}

void ra3d_radar_cell(int i, int* x, int* y, unsigned char rgb[3])
{
    const int W = g_raStaticMap.MapCellWidth > 0 ? g_raStaticMap.MapCellWidth : 1;
    *x = g_raStaticMap.MapCellX + i % W;
    *y = g_raStaticMap.MapCellY + i / W;
    const int s = g_ra3d.cellBase[i];
    if (s < 0) { rgb[0] = rgb[1] = rgb[2] = 0; return; }
    memcpy(rgb, &g_ra3d.avg[(size_t)s * 3], 3);
}

/* ---------- ra3d_interior_mod.h ---------- */

bool g_ra3dInteriorOn = true;

/* THE FLOOR SWAP (tools/art/remaster/ra/interior.py FLOOR_SWAP is the same table): the
   template and icon a cell's ground draws, given the exported ones and the cell */
void ra3d_interior_floor_swap(char name[17], int* icon, int x, int y)
{
    static const struct { const char* from; const char* to; bool cell1; } swap[] = {
        {"FLOR0002", "FLOR0001", false}, {"FLOR0003", "FLOR0001", false}, {"FLOR0004", "FLOR0001", false},
        {"FLOR0005", "FLOR0001", false}, {"FLOR0006", "FLOR0001", false}, {"FLOR0007", "FLOR0001", false},
        {"GFLR0002", "GFLR0001", false}, {"GFLR0003", "GFLR0001", false}, {"GFLR0004", "GFLR0001", false},
        {"GFLR0005", "GFLR0001", false},
        {"XTRA0002", "GFLR0001", true}, {"XTRA0004", "GFLR0001", true},
        {"XTRA0006", "FLOR0001", true}, {"XTRA0008", "FLOR0001", true},
        {"XTRA0012", "GFLR0001", true}, {"XTRA0013", "GFLR0001", true},
    };
    for (size_t k = 0; k < sizeof swap / sizeof swap[0]; k++) {
        if (strcmp(name, swap[k].from)) continue;
        if (swap[k].cell1) {
            /* only the template's second icon, its floor: one of the plain floor's twelve,
               by the cell's place on the map, so neighbours differ */
            if (*icon != 1) return;
            *icon = (x & 3) + 4 * (y % 3);
        }
        strcpy(name, swap[k].to);
        return;
    }
}

bool ra3d_interior_read_atlas(Ra3dInterior& I)
{
    char path[512];
    snprintf(path, sizeof path, "%s/walls_atlas.rgbz", ra3d_interior_dir());
    const std::vector<unsigned char> b = ra3d_read_file(path);
    if (b.size() < 16 || memcmp(&b[0], RA3D_EINWA_MAGIC, 8)) return false;
    I.aw = (int)rt_le32(&b[8]);
    I.ah = (int)rt_le32(&b[12]);
    if (I.aw <= 0 || I.ah <= 0 || I.aw > 4096 || I.ah > 4096) return false;
    uLongf n = (uLongf)I.aw * I.ah * 4;
    I.atlas.assign((size_t)n, 0);
    return uncompress(&I.atlas[0], &n, &b[16], (uLong)(b.size() - 16)) == Z_OK
        && n == (uLongf)I.aw * I.ah * 4;
}

/* The mission's walls file: read once a mission, the vertices kept to build meshes from.
   A mission with no file (every mission not set indoors) answers false and draws as before. */
bool ra3d_interior_have(void)
{
    const std::string scene = g_raStaticScene.empty() ? std::string(g_bootScen) : g_raStaticScene;
    Ra3dInterior& I = g_ra3dInt;
    if (I.tried && I.scene == scene) return I.ok;
    I = Ra3dInterior();
    I.tried = true;
    I.scene = scene;
    if (!g_raModule || scene.empty()) return false;
    char path[512];
    snprintf(path, sizeof path, "%s/%s.einw", ra3d_interior_dir(), scene.c_str());
    const std::vector<unsigned char> b = ra3d_read_file(path);
    if (b.empty()) return false;                 /* not an indoor mission */
    bool good = b.size() >= 16 && !memcmp(&b[0], RA3D_EINW_MAGIC, 8);
    const uint32_t nc = good ? rt_le32(&b[8]) : 0, nv = good ? rt_le32(&b[12]) : 0;
    good = good && b.size() == 16 + (size_t)nc * 12 + (size_t)nv * 32 && nc <= 128 * 128;
    for (uint32_t i = 0; good && i < nc; i++) {
        const unsigned char* e = &b[16 + (size_t)i * 12];
        Ra3dInteriorCell c;
        c.x = e[0] | (e[1] << 8); c.y = e[2] | (e[3] << 8);
        c.first = rt_le32(e + 4); c.count = rt_le32(e + 8); c.mesh = -1;
        good = c.x < 128 && c.y < 128 && c.count % 3 == 0 && (uint64_t)c.first + c.count <= nv;
        I.cells.push_back(c);
    }
    if (good) {
        I.verts.resize((size_t)nv * 8);
        memcpy(&I.verts[0], &b[16 + (size_t)nc * 12], (size_t)nv * 32);
        good = ra3d_interior_read_atlas(I);
    }
    I.ok = good;
    I.triangles = good ? (long)nv / 3 : 0;
    fprintf(stderr, "RA3D|interior|walls|scene=%s|%s|cells=%u|triangles=%ld|atlas=%dx%d\n", scene.c_str(),
            good ? "read" : "BAD FILE, the walls stay flat", nc, I.triangles, I.aw, I.ah);
    if (!good) I.cells.clear();
    return I.ok;
}

/* THE MESHES, one a wall cell, in the pack's mesh list (the remasters' own way into every
   pass, draw_mesh), and the atlas in its texture bank. Built at the first draw, and again
   whenever the pack has been loaded since: its lists are replaced then. */
bool ra3d_interior_meshes(void)
{
    Ra3dInterior& I = g_ra3dInt;
    if (!I.ok || I.cells.empty()) return false;
    if (I.meshBase != (size_t)-1 && I.meshBase + I.cells.size() <= g_pack.mesh.size() && I.tex >= 0
        && I.tex < (int)g_pack.tex.size() && g_pack.tex[I.tex].gl == I.gl) {
        char want[17];
        snprintf(want, sizeof want, "einw:%d,%d", I.cells[0].x, I.cells[0].y);
        if (!strncmp(g_pack.mesh[I.meshBase].name, want, sizeof want)) return true;
    }
    if (I.gl) { glDeleteTextures(1, &I.gl); I.gl = 0; }
    I.gl = ebld_upload_mips(I.atlas, I.aw, I.ah, false);
    PackTex pt;
    pt.w = pt.uw = I.aw;
    pt.h = pt.uh = I.ah;
    pt.gl = pt.gl_gdi = I.gl;
    for (int e = 0; e < 7; e++) pt.gl_extra[e] = 0;
    pt.mips = true;
    I.tex = (int)g_pack.tex.size();
    g_pack.tex.push_back(pt);
    I.meshBase = g_pack.mesh.size();
    for (Ra3dInteriorCell& c : I.cells) {
        PackMesh pm;
        memset(pm.name, 0, sizeof pm.name);
        snprintf(pm.name, sizeof pm.name, "einw:%d,%d", c.x, c.y);
        const float cx = (float)c.x + 0.5f, cz = (float)c.y + 0.5f;
        for (uint32_t t = 0; t < c.count / 3; t++) {
            PackTri tri;
            tri.tex = I.tex;
            tri.mode = MODE_OPAQUE;
            tri.wrap = 0;
            for (int k = 0; k < 3; k++) {
                const float* s = &I.verts[((size_t)c.first + t * 3 + k) * 8];
                PackVert& d = tri.v[k];
                /* the file: x east, y south, z up, in cells from the map's corner; the mesh:
                   x east, y up, z south, in mesh units from the cell's middle */
                d.x = (s[0] - cx) * RA3D_EINW_UNITS;
                d.y = s[2] * RA3D_EINW_UNITS;
                d.z = (s[1] - cz) * RA3D_EINW_UNITS;
                d.u = s[3]; d.v = s[4];
                d.r = d.g = d.b = d.a = 255;
                /* its normal for the normal target: the file's x east, y north, z up */
                pm.nrm.push_back(s[5]); pm.nrm.push_back(s[7]); pm.nrm.push_back(-s[6]);
            }
            pm.tfl.push_back(0);
            pm.tris.push_back(tri);
        }
        PackPart part;
        part.tri0 = 0; part.ntris = (int)pm.tris.size(); part.role = ROLE_STATIC;
        part.px = part.py = part.pz = 0.0f;
        pm.parts.assign(1, part);
        pm.modeMask = 1u << MODE_OPAQUE;
        c.mesh = (int)g_pack.mesh.size();
        g_pack.mesh.push_back(pm);
    }
    fprintf(stderr, "RA3D|interior|meshes|scene=%s|cells=%zu|triangles=%ld|tex=%d\n", I.scene.c_str(),
            I.cells.size(), I.triangles, I.tex);
    return true;
}

/* THE DRAW, in whatever pass the caller is in (the colour pass, the sun's casters and the
   relight bake, the normal target): every wall cell the player has revealed and the pass's
   box holds. slot: 0 colour, 1 casters or bake, 2 normals, for the counts. */
void ra3d_interior_draw(int pass, int slot)
{
    if (slot < 0 || slot > 2) return;
    g_ra3dInt.drawn[slot] = 0;
    if (!ra3d_interior_swapping() || !ra3d_interior_meshes()) return;
    long n = 0;
    for (const Ra3dInteriorCell& c : g_ra3dInt.cells) {
        if (!cell_shown(c.x, c.y) || shroud_cell_hidden(c.x, c.y) || !cell_in_view(c.x, c.y)) continue;
        draw_mesh(c.mesh, (float)c.x + 0.5f, (float)c.y + 0.5f, -1, pass, 0.0f, 0.0f, 0, 1.0f, 0.0f,
                  false, WOBBLE_NONE, -1.0f, NULL, 0, 0);
        n++;
    }
    g_ra3dInt.drawn[slot] = n;
}

void ra3d_interior_dump(void)
{
    const Ra3dInterior& I = g_ra3dInt;
    int hidden = 0;
    for (const Ra3dInteriorCell& c : I.cells) hidden += shroud_cell_hidden(c.x, c.y) ? 1 : 0;
    printf("RA3DINT|scene=%s|on=%d|file=%d|cells=%zu|triangles=%ld|hidden=%d|"
           "drawn=%ld|aux=%ld|normals=%ld|meshes=%d\n", I.scene.c_str(), g_ra3dInteriorOn ? 1 : 0,
           I.ok ? 1 : 0, I.cells.size(), I.triangles, hidden,
           I.drawn[0], I.drawn[1], I.drawn[2], I.meshBase == (size_t)-1 ? 0 : 1);
    fflush(stdout);
}
