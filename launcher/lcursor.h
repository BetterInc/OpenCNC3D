/* lcursor.h -- the launcher's pointer, the game's own. Part of launcher.c. */
#ifndef LCURSOR_H
#define LCURSOR_H

/* The exact Enhanced menu CUR00 asset and camera from menu/enhanced_menu_cursor.h.
 * Live presentation uses the same GL triangles/blend modes as the game. The
 * CPU witness raster uses that mesh, UVs, texture and ordered blend operations. */
typedef struct { float x,y,u,v,c[4]; } L_CurVertex;
typedef struct {
    unsigned char *bytes;
    size_t size;
    const unsigned char *texture[256], *triangles;
    int width[256],height[256];
    unsigned ntex,ntri;
    GLuint gl[256];
    unsigned long crc;
} L_Cursor;
static L_Cursor l_cursor;
static unsigned l_cur_u32(const unsigned char *p)
{ return (unsigned)p[0]|(unsigned)p[1]<<8|(unsigned)p[2]<<16|(unsigned)p[3]<<24; }
static float l_cur_float(const unsigned char *p)
{ unsigned n=l_cur_u32(p);float f;memcpy(&f,&n,4);return f; }
static int l_cursor_load(const char *dir)
{
    char path[1200];FILE *f;long size;size_t pos;unsigned i,j,nmesh;
    snprintf(path,sizeof path,"%s/ecur/ecur.bin",dir);
    f=fopen(path,"rb");if(!f)return 0;
    if(fseek(f,0,SEEK_END)||((size=ftell(f))<16)||size>64*1024*1024||fseek(f,0,SEEK_SET)){fclose(f);return 0;}
    l_cursor.bytes=(unsigned char *)malloc((size_t)size);if(!l_cursor.bytes){fclose(f);return 0;}
    l_cursor.size=(size_t)size;
    if(fread(l_cursor.bytes,1,l_cursor.size,f)!=l_cursor.size){fclose(f);goto bad;}fclose(f);
    if(memcmp(l_cursor.bytes,"ECUR",4)||l_cur_u32(l_cursor.bytes+4)!=1)goto bad;
    l_cursor.ntex=l_cur_u32(l_cursor.bytes+8);nmesh=l_cur_u32(l_cursor.bytes+12);
    if(l_cursor.ntex>256||nmesh>256)goto bad;
    pos=16;
    for(i=0;i<l_cursor.ntex;i++){
        size_t bytes;int w,h;if(pos+4>l_cursor.size)goto bad;
        w=l_cursor.bytes[pos]|l_cursor.bytes[pos+1]<<8;h=l_cursor.bytes[pos+2]|l_cursor.bytes[pos+3]<<8;pos+=4;
        if(w<1||h<1||w>256||h>256)goto bad;
        bytes=(size_t)w*h*4;
        if(bytes>l_cursor.size-pos)goto bad;
        l_cursor.texture[i]=l_cursor.bytes+pos;l_cursor.width[i]=w;l_cursor.height[i]=h;pos+=bytes;
    }
    for(i=0;i<nmesh;i++){
        unsigned count;int wanted;if(pos+20>l_cursor.size)goto bad;
        wanted=!memcmp(l_cursor.bytes+pos,"CUR00\0",6);count=l_cur_u32(l_cursor.bytes+pos+16);pos+=20;
        if(count>100000||(size_t)count*76>l_cursor.size-pos)goto bad;
        if(wanted){l_cursor.triangles=l_cursor.bytes+pos;l_cursor.ntri=count;}
        for(j=0;j<count;j++){
            const unsigned char *t=l_cursor.bytes+pos+(size_t)j*76;int tex=(short)(t[0]|t[1]<<8),k;
            if(tex< -1||tex>=(int)l_cursor.ntex||(t[2]!=0&&t[2]!=3))goto bad;
            for(k=0;k<15;k++){float v=l_cur_float(t+4+(k/5)*24+(k%5)*4);if(!(v>-10000000.f&&v<10000000.f))goto bad;}
        }
        pos+=(size_t)count*76;
    }
    if(pos!=l_cursor.size||!l_cursor.ntri)goto bad;
    l_cursor.crc=crc32(0,l_cursor.bytes,(uInt)l_cursor.size);
    return 1;
bad:free(l_cursor.bytes);memset(&l_cursor,0,sizeof l_cursor);return 0;
}
static void l_cursor_vertices(const unsigned char *t,L_CurVertex p[3],float x,float y,float scale)
{
    const float unit=40.f*scale/(770.949f*.819152f);int k,c;
    for(k=0;k<3;k++){
        const unsigned char *a=t+4+k*24;
        p[k].x=x+(l_cur_float(a)-16.9984f)*unit;
        p[k].y=y+((l_cur_float(a+8)-7.00416f)*.819152f-(l_cur_float(a+4)-88.4019f)*.573576f)*unit;
        p[k].u=l_cur_float(a+12);p[k].v=l_cur_float(a+16);
        for(c=0;c<4;c++)p[k].c[c]=a[20+c]/255.f;
    }
}
static float l_cursor_edge(const L_CurVertex *a,const L_CurVertex *b,float x,float y)
{ return (b->x-a->x)*(y-a->y)-(b->y-a->y)*(x-a->x); }
static int l_cursor_top_left(const L_CurVertex *a,const L_CurVertex *b)
{ return b->y<a->y||(b->y==a->y&&b->x>a->x); }
static void l_cursor_cpu(float x,float y)
{
    unsigned i;unsigned char *rgba=ls_pixels();int w=ls_width(),h=ls_height();
    if(!l_cursor.ntri||x<0||y<0||x>=w||y>=h)return;
    for(i=0;i<l_cursor.ntri;i++){
        const unsigned char *t=l_cursor.triangles+(size_t)i*76;
        L_CurVertex p[3],swap;float area,minx,maxx,miny,maxy;int xx,yy,x0,x1,y0,y1,tex=(short)(t[0]|t[1]<<8),k;
        l_cursor_vertices(t,p,x,y,1.f);area=l_cursor_edge(p,p+1,p[2].x,p[2].y);if(area==0)continue;
        if(area<0){swap=p[1];p[1]=p[2];p[2]=swap;area=-area;}
        minx=maxx=p[0].x;miny=maxy=p[0].y;
        for(k=1;k<3;k++){if(p[k].x<minx)minx=p[k].x;if(p[k].x>maxx)maxx=p[k].x;if(p[k].y<miny)miny=p[k].y;if(p[k].y>maxy)maxy=p[k].y;}
        x0=(int)minx-1;x1=(int)maxx+1;y0=(int)miny-1;y1=(int)maxy+1;
        if(x0<0)x0=0;
        if(y0<0)y0=0;
        if(x1>=w)x1=w-1;
        if(y1>=h)y1=h-1;
        for(yy=y0;yy<=y1;yy++)for(xx=x0;xx<=x1;xx++){
            float e0=l_cursor_edge(p+1,p+2,xx+.5f,yy+.5f),e1=l_cursor_edge(p+2,p,xx+.5f,yy+.5f),e2=l_cursor_edge(p,p+1,xx+.5f,yy+.5f);
            float b[3],src[4];unsigned char *d;int c;
            if(e0<0||(e0==0&&!l_cursor_top_left(p+1,p+2))||e1<0||(e1==0&&!l_cursor_top_left(p+2,p))||e2<0||(e2==0&&!l_cursor_top_left(p,p+1)))continue;
            b[0]=e0/area;b[1]=e1/area;b[2]=e2/area;
            for(c=0;c<4;c++)src[c]=p[0].c[c]*b[0]+p[1].c[c]*b[1]+p[2].c[c]*b[2];
            if(tex>=0){
                float u=p[0].u*b[0]+p[1].u*b[1]+p[2].u*b[2],v=p[0].v*b[0]+p[1].v*b[1]+p[2].v*b[2];
                int tx=(int)(u*l_cursor.width[tex]),ty=(int)(v*l_cursor.height[tex]);const unsigned char *sample;
                if(tx<0)tx=0;
                if(ty<0)ty=0;
                if(tx>=l_cursor.width[tex])tx=l_cursor.width[tex]-1;
                if(ty>=l_cursor.height[tex])ty=l_cursor.height[tex]-1;
                sample=l_cursor.texture[tex]+((size_t)ty*l_cursor.width[tex]+tx)*4;
                for(c=0;c<4;c++)src[c]*=sample[c]/255.f;
            }
            d=rgba+((size_t)yy*w+xx)*4;
            for(c=0;c<3;c++){
                float out=t[2]==3?src[c]*255.f+d[c]:src[c]*src[3]*255.f+d[c]*(1.f-src[3]);
                int value=(int)(out+.5f);d[c]=(unsigned char)(value>255?255:value<0?0:value);
            }
        }
    }
}
static void l_cursor_gl(float x,float y,float scale)
{
    unsigned i;const float unit=40.f*scale/(770.949f*.819152f);
    if(!l_cursor.ntri)return;
    glEnable(GL_BLEND);glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_SCISSOR_TEST);glShadeModel(GL_SMOOTH);
    for(i=0;i<l_cursor.ntri;i++){
        const unsigned char *t=l_cursor.triangles+(size_t)i*76;int tex=(short)(t[0]|t[1]<<8),k;
        glBlendFunc(t[2]==3?GL_ONE:GL_SRC_ALPHA,t[2]==3?GL_ONE:GL_ONE_MINUS_SRC_ALPHA);
        if(tex>=0){
            if(!l_cursor.gl[tex]){
                glGenTextures(1,&l_cursor.gl[tex]);glBindTexture(GL_TEXTURE_2D,l_cursor.gl[tex]);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,l_cursor.width[tex],l_cursor.height[tex],0,GL_RGBA,GL_UNSIGNED_BYTE,l_cursor.texture[tex]);
            }
            glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,l_cursor.gl[tex]);
        }else glDisable(GL_TEXTURE_2D);
        glBegin(GL_TRIANGLES);
        for(k=0;k<3;k++){
            const unsigned char *p=t+4+k*24;
            glColor4ub(p[20],p[21],p[22],p[23]);glTexCoord2f(l_cur_float(p+12),l_cur_float(p+16));
            glVertex2f(x+(l_cur_float(p)-16.9984f)*unit,y+((l_cur_float(p+8)-7.00416f)*.819152f-(l_cur_float(p+4)-88.4019f)*.573576f)*unit);
        }glEnd();
    }
    glEnable(GL_TEXTURE_2D);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glColor4f(1,1,1,1);
}

#endif
