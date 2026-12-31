/* Approved RA v06 presentation. All gameplay state/orders remain in cnc_sidebar.h. */
extern std::map<std::string,std::vector<unsigned char> > g_rahCameos;
extern unsigned char g_rahBar[RAH_W*RAH_H*4],g_rahWing[RAH_WING_W*RAH_WING_H*4],g_rahHeader[RAH_W*17*4];
extern GLuint g_rahTex,g_rahWingTex,g_rahHeadTex[5];
/* The names no pack has a cameo for: rah_cameo_plain hands them a clear 64x48, which
   the build strip and the spy panel draw as nothing, and rah_cameo_art says there is
   no picture at all, so the unit card does not report one it cannot show. */
extern std::set<std::string> g_rahCameoNone;
const unsigned char *rah_cameo_plain(const char *name);
static const unsigned char *rah_cameo_art(const char *name){
 const unsigned char *px=rah_cameo_plain(name);return g_rahCameoNone.count(sb_art_name(name))?NULL:px;
}
static int rah_skin(SbHit hit,int index=-1,bool active=false,bool disabled=false){
 if(disabled)return 4;if(g_sbPress==hit&&(index<0||g_sbPressCol==index))return 2;
 if(g_sbHover==hit&&(index<0||g_sbHoverCol==index))return active?5:1;return active?3:0;
}
void rah_cameo(RAH_Surface dst,const EH_Display& d,int x,int y);
/* ---- COMPOSED ONLY ON CHANGE (hud_compose.h) ---------------------------------------
   The bar has three kinds of region. The radar opening (30,34) 156x151 is painted opaque
   black and then the radar or the emblem, and nothing drawn after it reaches into it: the
   body, the glass, the corner, the power bars and the tabs all start below row 205 or
   left of column 30. The build cells (RAH_GRID, pitch RAH_DX x RAH_DY, RAH_CW x RAH_CH
   each) do not overlap one another, and nothing drawn after them reaches into them: the
   readout well and the scroll arrows start at foot = height - 33, four rows under the
   last cell. So the bar is described by a frame key (everything else), one key per cell
   and a radar key. While the frame key holds, a cell or the radar that changed is drawn
   again on its own, by the same functions the whole compose uses: a cell over what lay
   under it before the cells were drawn (g_rahUnder), the radar over nothing, because its
   black fill is opaque. */
extern unsigned char g_rahUnder[RAH_W*RAH_H*4],g_rahVerify[RAH_W*RAH_H*4];
extern HudSurface g_rahBarSurf,g_rahWingSurf,g_rahHeadSurf[5];
extern HudKey g_rahKey,g_rahCellKey[RAH_ROWS*2],g_rahWingKey,g_rahHeadKey;
extern std::vector<unsigned char> g_rahCellShown[RAH_ROWS*2];
struct RAH_RadarShown {bool valid;int active,nod;unsigned char px[RAH_RADAR_W*RAH_RADAR_H*4];};
extern RAH_RadarShown g_rahRadarShown;
static bool rah_radar_shown_same(const H6_State& st){
 const int active=st.radar_active&&st.radar_rgba?1:0;
 if(!g_rahRadarShown.valid||g_rahRadarShown.active!=active)return false;
 if(!active)return g_rahRadarShown.nod==(g_sb.nod?1:0);
 return !memcmp(g_rahRadarShown.px,st.radar_rgba,sizeof g_rahRadarShown.px);
}
static void rah_radar_shown_note(const H6_State& st){
 g_rahRadarShown.valid=true;g_rahRadarShown.active=st.radar_active&&st.radar_rgba?1:0;g_rahRadarShown.nod=g_sb.nod?1:0;
 if(g_rahRadarShown.active)memcpy(g_rahRadarShown.px,st.radar_rgba,sizeof g_rahRadarShown.px);
}
static void rah_bar_radar(RAH_Surface s,const H6_State& st){
 rah_rect(s,30,34,156,151,0,0,0);if(st.radar_active&&st.radar_rgba)rah_raw(s,st.radar_rgba,156,151,30,34,156,151);else rah_art(s,g_sb.nod?"soviet":"allies",30,34,0,156,151);
}
static void rah_bar_cell(RAH_Surface s,int k){
 int at=g_ehTop[g_ehCategory]*2+k,x=RAH_GRID_X+(k%2)*RAH_DX,y=RAH_GRID_Y+(k/2)*RAH_DY;if(at<(int)g_ehItems.size()){EH_Display d=g_ehItems[at];rah_cameo(s,d,x,y);}else rah_rect(s,x,y,80,60,0,0,0,56);
}
/* The name of the item whose cell rah_cameo outlines this frame, or 0. */
static const char *rah_outlined_name(void){
 if(g_sbHoverCol>=0&&g_sbHoverSlot>=0){const EH_Display *h=eh_display(g_sbHoverCol,g_sbHoverSlot);if(h&&(g_sbHover==SBH_ITEM||g_sbHover==SBH_LOCKED))return h->name;}
 return 0;
}
void rah_cell_key(HudKey& key,int k,const char *outlined);
void rah_bar_compose(const H6_State& st,bool keepUnder);
void rah_tool_icon(RAH_Surface s,const char *name,int x,int y,bool lit);
void rah_wing_compose(void);
/* One header plate (k 0..3) or the mission timer (k 4) into g_rahHeader. */
static void rah_header_compose(const char *art,int w,int frame,const char *text,const char *font,int maxw){
 memset(g_rahHeader,0,sizeof g_rahHeader);RAH_Surface hs={g_rahHeader,w,17};rah_art(hs,art,0,0,frame);rah_text(hs,text,w/2,4,font,true,maxw);
}
void rah_header_plate(int k,const char *art,int w,int frame,const char *text,const char *font,int maxw);
void rah_draw_panel(const H6_State& st,int fbw,int fbh);
static void rah_free(void){hud_gen_bump();g_rahCameos.clear();g_rahCameoNone.clear();glDeleteTextures(1,&g_rahTex);glDeleteTextures(1,&g_rahWingTex);glDeleteTextures(5,g_rahHeadTex);g_rahTex=g_rahWingTex=0;memset(g_rahHeadTex,0,sizeof g_rahHeadTex);if(g_raHudPack)hud640_free(g_raHudPack);g_raHudPack=0;}
