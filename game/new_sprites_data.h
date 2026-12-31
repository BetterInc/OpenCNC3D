/* Exact reviewed native pixels and action maps. No animation clock lives here. */
#ifndef OPENCNC3D_NEW_SPRITES_DATA_H
#define OPENCNC3D_NEW_SPRITES_DATA_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#include <zlib.h>
struct NsAction {
    unsigned count, facings, x0, y0, x1, y1;
    std::vector<unsigned short> frames;
};
struct NsPack {
    unsigned char palette[33][4], paint[33];
    std::vector<NsAction> actions;
    std::vector<unsigned char> pixels;
};
struct NsRead {
    const std::vector<unsigned char>& data; size_t at; bool good;
    unsigned u32() {
        if (at+4>data.size()) { good=false; return 0; }
        const unsigned char* p=&data[at];at+=4;
        return unsigned(p[0])|(unsigned(p[1])<<8)|(unsigned(p[2])<<16)|(unsigned(p[3])<<24);
    }
    unsigned u16() {
        if (at+2>data.size()) { good=false; return 0; }
        unsigned v=data[at]|(unsigned(data[at+1])<<8);at+=2;return v;
    }
};
bool ns_read_pack(const char* path, NsPack* result);
static int ns_frame(const NsAction& a,int facing,int stage,bool terminal)
{
    if(a.frames.empty())return -1;
    if(facing<0)facing=0;if((unsigned)facing>=a.facings)facing=(int)a.facings-1;
    if(stage<0)stage=0;
    stage=terminal?(stage>=(int)a.count?(int)a.count-1:stage):stage%(int)a.count;
    return a.frames[(size_t)facing*a.count+stage];
}
#endif
