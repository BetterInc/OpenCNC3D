/* eyes_globals.cpp -- every shared variable that is set up by code when the program starts, in the one order that has always been used.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- gl_state_cache.h ---------- */

std::vector<GlsMatLevel> g_glsMatStack[2];
std::unordered_map<std::string, std::vector<GLfloat> > g_glsMatAnswer[2];
std::unordered_map<uint64_t, GLint> g_glsWrap;
std::vector<GlsSelectorSave> g_glsServerStack,g_glsClientStack;
GlsServerSnap g_glsServerSnap[GLS_SERVER_SNAPS];
std::vector<GlsClientCaps> g_glsClientCaps;
std::unordered_map<GLuint, GlsFboInfo> g_glsFbo;
std::unordered_map<GLuint, unsigned> g_glsTexGen;
std::unordered_map<std::string, GLenum> g_glsFboStatus;
std::vector<const char*> g_glsForeignSeen;

/* ---------- fx_gl.h ---------- */

std::map<GLuint, std::map<std::string, GLint> > g_fxUniformLoc;

/* ---------- gpu_profile.h ---------- */

std::map<std::string,double> g_gpSum;

/* ---------- effects_mod.h ---------- */

std::vector<EfxAnim>   g_efxAnims;
std::vector<EfxBullet> g_efxBullets;
std::vector<EfxFire> g_efxFiresNow;
std::map<std::string, int> g_efxHostDrawn;
std::map<int, std::pair<int, int> > g_efxFootBlast;
std::map<std::string, int> g_efxBulletMiss;
std::map<std::string, int>           g_efxSpawns;
std::map<std::string, std::set<int> > g_efxLivePrev, g_efxLiveNow;
std::set<int> g_efxDeathIds;
std::vector<EfxDying> g_efxDying;
std::map<std::string, int> g_efxUnknown;
std::map<int, std::pair<int, int> > g_efxFbPlot;
std::vector<EfxSeq> g_efxSeqs;
std::vector<EfxSeq> g_efxSeqsEnh;
EfxPart g_efxPart[EFX_MAX_PART];
EfxPart g_efxChunk[EFX_MAX_CHUNK];
std::map<std::string, long> g_efxRecipeParts, g_efxRecipeChunks;
std::map<std::string, std::string> g_efxRecipeName;
std::map<std::string, int>  g_efxEmpty;
std::map<std::string, int>  g_efxNoRecipe;
std::map<int, EfxLiveAnim> g_efxAnimLive;
std::map<std::pair<int, int>, EfxGhost> g_efxGhost;
std::set<std::pair<int, int> > g_efxNukeSaid;
std::set<std::pair<int, int> > g_efxIonSaid;
std::map<int, std::pair<int, int> > g_efxFxGen;
std::vector<EfxLinger> g_efxLinger;
std::set<std::pair<unsigned, int> > g_efxLingerArmed;
std::map<std::string, std::string> g_efxArtUsed;

/* ---------- dostib_mod.h ---------- */

std::vector<GLuint>     g_dostibTex;
std::vector<DostibSlot> g_dostibSlot;

/* ---------- tib3d_mod.h ---------- */

std::vector<Tib3dClump> g_tib3dClump;
std::vector<int> g_tib3dVariants[4];
std::vector<unsigned char> g_tib3dSheetPx, g_tib3dGroundPx;

/* ---------- smudge_mod.h ---------- */

std::vector<SmudgeSet> g_smSet;

/* ---------- bibenh_mod.h ---------- */

std::vector<BibEnhTheater> g_beTh;

/* ---------- decalenh_mod.h ---------- */

std::vector<DecalEnhTheater> g_deTh;

/* ---------- cnc_eyes.cpp ---------- */

std::vector<CarryoverObjectStruct> g_raCarryover;

/* ---------- lang_mod.h ---------- */

std::vector<LangFile> g_langFiles;
std::vector<LangPack> g_langPacks;
std::map<std::string, std::vector<std::pair<std::string, long long> > > g_langMirrors;
std::vector<char> g_langTxtBuf;
std::string g_langTxtFor;
std::string g_langJob;

/* ---------- cnc_sidebar.h ---------- */

std::vector<SbTex> g_sbCameo;
SbState g_sbState;
std::vector<unsigned char> g_sbPlaceProx, g_sbPlaceClear;
std::vector<unsigned char> g_sbBuf;
std::deque<SbQItem> g_sbQ[SB_QCATS];
SbActiveRun g_sbActiveRun[SB_QCATS];
SbOpenStart g_sbOpen[SB_QCATS];
std::vector<EH_Display> g_ehItems;
std::map<GLuint*,H6UploadMirror> g_h6UploadMirror;

/* ---------- cnc_sidebar_enhanced.h ---------- */

std::map<std::string,EH_Progress> g_ehProgress;
std::vector<EHQ_Card> g_ehqCards;
std::string g_ehqLine;
HudSurface g_ehBarSurf,g_ehqSurf,g_ehHeadSurf[4];
HudKey g_ehKey,g_ehqKey,g_ehHeadKey;

/* ---------- cnc_sidebar_ra_enhanced.h ---------- */

std::map<std::string,std::vector<unsigned char> > g_rahCameos;
std::set<std::string> g_rahCameoNone;
HudSurface g_rahBarSurf,g_rahWingSurf,g_rahHeadSurf[5];
HudKey g_rahKey,g_rahCellKey[RAH_ROWS*2],g_rahWingKey,g_rahHeadKey;
std::vector<unsigned char> g_rahCellShown[RAH_ROWS*2];

/* ---------- shroud_mod.h ---------- */

std::vector<float> g_shroudFireNext;
std::vector<int> g_shroudFireRows;
std::vector<int> g_shroudFireFading;
std::vector<float> g_shroudOpac;
ShroudSoftCells g_shroudSoftCells;

/* ---------- dosinf_mod.h ---------- */

std::vector<DosStrip> g_dosStrips;
std::map<std::string, DosInfType> g_dosInfTypes;
std::vector< std::vector<unsigned char> > g_dosIdx;

/* ---------- n64inf_mod.h ---------- */

std::vector<N64InfStrip> g_n64Strips;
std::map<std::string, N64InfType> g_n64InfTypes;

/* ---------- dosmake_mod.h ---------- */

std::vector<DosMakeStrip> g_dosMakeStrips;
std::map<std::string, DosMakeType> g_dosMakeTypes;

/* ---------- cnc_eyes.cpp ---------- */

std::string g_gunSavePath;
Pack g_pack;
Pack g_packDebug;
std::map<int, int> g_debugMeshOf;
FoundationGrid g_foundations;
std::vector<unsigned> g_groundRev;
std::vector<SimObject> g_objects;
std::map<std::string, int> g_traceFired;
std::map<std::string, int> g_traceEnhFired;
std::vector<SimObject> g_riders;
std::vector<CargoLink> g_cargoLinks;
std::vector<TibCell> g_tib;
std::vector<CrateCell> g_crates;
std::vector<FieldCell> g_fields;
std::vector<SmudgeCell> g_smudges;
std::vector<WallCell> g_walls;
std::map<int, SmoothPos> g_smoothPos;
std::map<int, TreadPhase> g_treadPhase;
std::map<int, StageSmooth> g_stageSmooth;
std::map<int, AnimState> g_anim;
std::map<int, UnitAim> g_unitAim;

/* ---------- world_snapshot_buffer.h ---------- */

std::vector<char> g_worldSnapshot;

/* ---------- cnc_eyes.cpp ---------- */

std::map<int, float> g_wallRise;
std::set<int> g_wallPrevCells;
std::map<int, float> g_handDoor;
std::set<int> g_handPrevInf;
std::map<int, HandExit> g_handExit;
std::map<std::string, HouseStore> g_houseStore;
std::vector<VanishedUnit> g_vanished;
std::map<int, int> g_deathFirstFrame;
std::map<int, std::pair<float, float> > g_unitPrevPos;
std::map<int, signed char> g_unitPrevHouse;
std::map<int, UnitSnap> g_unitPrev;
std::map<int, EfxAirShot> g_efxAirShots;
std::map<std::string, int> g_liveryOf;
std::map<std::string, unsigned> g_liveryFactionOf;

/* ---------- stone_materials.h ---------- */

std::vector<unsigned char> g_stoneMapsBytes;
std::map<unsigned long long,StoneMapRecord> g_stoneMaps;

/* ---------- cnc_eyes.cpp ---------- */

std::map<std::string, int> g_gunSeatOfHouse;
std::vector<LiveryPre> g_liveryPre;
std::map<std::string, int> g_fallbackTypes;
std::vector<int> g_reliefCellAt;
std::vector<float>    g_reliefPosCache;
std::vector<int>      g_reliefPosSlot;
std::vector<unsigned> g_reliefPosStamp;

/* ---------- ground_mem.h ---------- */

std::string g_ra3dRefusedScene;

/* ---------- terrain_seam.h ---------- */

TerrainSeams g_seams;
std::vector<ImmVert> g_tsBatch;

/* ---------- clear_blend.h ---------- */

ClearBlendState g_clearBlend;

/* ---------- terrain_grass_mask.h ---------- */

TerrainGrassMasks g_terrainGrassMasks;

/* ---------- cnc_eyes.cpp ---------- */

std::vector<int> g_tsGrid;
std::vector<int> g_tsSlotTmpl;

/* ---------- water_mod.h ---------- */

WaterRaSource g_waterRa;

/* ---------- water_plane.h ---------- */

WaterPlaneState g_waterPlane;

/* ---------- water_mod.h ---------- */

std::vector<unsigned char> g_waterCoastCell;

/* ---------- water_shore_cache.h ---------- */

std::map<std::pair<int, int>, WaterShoreCellNodes> g_waterShoreNodes;
WaterShoreCacheKey g_waterShoreCacheKey;

/* ---------- water_mod.h ---------- */

std::vector<unsigned char> g_waterAudioClass;
std::vector<WaterAudioSource> g_waterAudioSources;
std::vector<unsigned char> g_wfWet, g_wfRiver, g_wfSwashRiver;
std::vector<int>           g_wfNearLand, g_wfNearWater;
std::vector<float>         g_wfDDry;

/* ---------- coast_mask.h ---------- */

CoastMasks g_coastMasks;

/* ---------- water_mod.h ---------- */

std::vector<WaveBoat> g_waveBoats;
std::vector<float> g_waterArray;

/* ---------- water_shore_frame_cache.h ---------- */

std::vector<ShoreFrameInput> g_shoreFrameInputs;
WaterShoreCacheKey g_shoreFrameGeometry;

/* ---------- rain_mod.h ---------- */

std::vector<float> g_rainVerts;
std::vector<float> g_rainCorners;
std::vector<float> g_rainSplashV;
std::vector<float> g_rainSplashC;

/* ---------- grass_bake.h ---------- */

std::vector<GrassTile>     g_grassTile;
std::vector<unsigned char> g_grassMask;
std::vector<unsigned char> g_grassCellCov;
std::vector<unsigned char> g_grassBlock;
std::vector<unsigned char> g_grassNearBlock;

/* ---------- snow_mod.h ---------- */

std::vector<float> g_snowVerts;
std::vector<unsigned short> g_snowGroundPx;

/* ---------- grass_field.h ---------- */

std::vector<CrushVeh>  g_crushVeh;
std::vector<CrushRect> g_crushRect;
std::vector<CrushTick> g_crushTick;
std::vector<CrushRect> g_crushRectExtra;
std::vector<SmudgeCell> g_crushApronRa;
std::vector<CrushRing> g_crushRing;
std::map<int, CrushBld> g_crushBld;
std::map<int, CrushPrev> g_crushPrev;
std::map<int, CrushHull> g_crushHullCache;

/* ---------- treadmark_mod.h ---------- */

std::map<int, TMarkTrail> g_tmTrail;

/* ---------- cnc_eyes.cpp ---------- */

std::vector<Tib3dInst> g_tib3dInst;
std::vector<Tib3dInst> g_tib3dWant;
std::vector<float>          g_tib3dPos, g_tib3dUV;
std::vector<unsigned char>  g_tib3dCol;
std::vector<unsigned char>  g_tib3dGlow;
std::vector<unsigned short> g_tib3dIdx;

/* ---------- mesh_batch.h ---------- */

std::unordered_map<MeshKey, MeshBatchEntry, MeshKeyHash> g_meshBatchCache;
std::list<MeshKey> g_meshBatchLRU;
std::vector<MeshFrameStore> g_meshFrameStores;
std::unordered_map<MeshKey,MeshBatchEntry,MeshKeyHash> g_meshFrameCache;
std::unordered_set<MeshKey, MeshKeyHash> g_meshPlacedPrev, g_meshPlacedNow;
std::map<GLuint, size_t> g_meshVerified;
std::vector<MeshBatchVertex> g_meshFragmentVertices;
std::vector<unsigned char> g_meshFragmentPacked;
std::vector<MeshFragmentCommand> g_meshFragmentCommands;
std::unordered_map<MeshKey,MeshFragmentStore,MeshKeyHash> g_meshFragmentStores;
std::vector<MeshFragmentInput> g_meshFragmentInputs;
MeshKey g_meshFragmentRestSlot;
std::deque<MeshGeometryPose> g_meshGeometryPool;
std::unordered_map<MeshKey, size_t, MeshKeyHash> g_meshGeometryKeys;
std::vector<float> g_meshGeometryUpload;
std::unordered_map<MeshKey,MeshSettledPose,MeshKeyHash> g_meshSettled;
std::list<MeshKey> g_meshSettledLRU;
std::vector<MeshBatchVertex> g_meshVertexScratch;
std::vector<MeshBatchAttributes> g_meshAttributeScratch;
std::unordered_map<MeshKey, MeshGlowEntry, MeshKeyHash> g_meshGlowCache;
MeshCullPlan g_meshCullPlans[256][4];
std::unordered_map<MeshKey,MeshPreparedEntry,MeshKeyHash> g_meshPrepared;
std::list<MeshKey> g_meshPreparedLRU;
MeshPreparedMemo g_meshPreparedMemo[2];

/* ---------- cnc_eyes.cpp ---------- */

std::vector<float> g_meshWindUniqueUpload;
MeshWindUniqueEntry g_meshWindUniqueCache[128];

/* ---------- mesh_wind_gpu.h ---------- */

std::unordered_map<MeshKey, MeshWindGpuSource, MeshKeyHash> g_meshWindGpuSources;

/* ---------- mesh_direct_glow.h ---------- */

std::unordered_map<MeshKey,MdgSource,MeshKeyHash> g_mdgSources;

/* ---------- shatter_mod.h ---------- */

std::map<int, ShatterMesh> g_shatMesh;
std::map<int, ShatterMesh> g_shatMeshUnit;
std::vector<ShatterLive> g_shatLive;

/* ---------- model3d_mod.h ---------- */

std::vector<M3Model> g_m3;
std::vector<M3PoseEnt> g_m3PoseEnt;
std::vector<int>       g_m3PoseTab;
std::vector<GLuint> g_m3PoseVbo;

/* ---------- m3_rest.h ---------- */

M3RestList g_m3Rest;
M3RestMap g_m3RestMap;

/* ---------- unityvfx_mod.h ---------- */

std::vector<UvfxTex>      g_uvTex;
std::map<std::string, int> g_uvTexIdx;
std::vector<UvfxPack>     g_uvPacks;
std::vector<UvfxRule>     g_uvRules;
std::vector<UvfxInst> g_uvInst;
std::map<int, UvfxClaimed> g_uvClaimed;
std::string g_uvRoot;
std::string g_uvBase;
std::vector<UvfxLight> g_uvLights;
std::vector<UvfxSockDef> g_uvSockDefs;
std::map<int, UvfxSockRec> g_uvSock;
std::vector<UvfxBurstQ> g_uvBursts;
std::vector<UvfxMuzzleRule> g_uvMuzzles;
std::vector<UvfxFireQ> g_uvFires;
std::map<int, int> g_uvTurn;
std::vector<UvfxLaunch> g_uvLaunch;
std::vector<UvfxNewRound> g_uvNewRounds;
std::vector<UvfxTrailRule> g_uvTrailRules;
std::vector<UvfxTrail> g_uvTrails;

/* ---------- mottle_mod.h ---------- */

std::vector<MottlePatch> g_mottle;
std::string g_mottlePath;
std::vector<unsigned char> g_mottleClear;

/* ---------- foliage3d_mod.h ---------- */

std::vector<Tree3dModel> g_folModel;
std::vector<Tree3dSet>   g_folSet;
std::vector<Tree3dCode>  g_folCode;
std::vector<int> g_folModelKind;
std::vector<RockModel> g_rockModels;
std::map<unsigned long long, int> g_folIdOf;
std::vector<float> g_folCrushT;
std::vector<float> g_folRootX, g_folRootZ;
std::vector<int>   g_folCrushed;
std::vector<std::vector<int> > g_folCellIds;
std::vector<unsigned char> g_folKindOf;
std::vector<int>   g_rockIdModel;
std::vector<float> g_rockIdSize, g_rockIdYaw;
std::vector<int>   g_rockDynOf;
std::vector<unsigned char> g_folCrushPix;
std::vector<FolChunk>      g_folChunks;
std::vector<FolInst>       g_folInst;
std::vector<std::vector<FolInst> > g_folChunkInst;
std::vector<unsigned char> g_folOk;
std::vector<unsigned char> g_folWhy;
std::vector<int>           g_folSlot;

/* ---------- desert_details.h ---------- */

std::map<unsigned,std::vector<DesertDetail> > g_desertDetails;
std::map<unsigned,unsigned> g_desertDetailNeeds;
std::vector<DesertDetailCell> g_desertDetailCells;

/* ---------- foliage3d_mod.h ---------- */

std::vector<float> g_rockFace;
std::vector<unsigned char> g_rockWater;
std::vector<RockDyn> g_rockDyn;
std::vector<RockPulse> g_rockPulses;
std::map<int, std::pair<float, float> > g_rockVehPrev;

/* ---------- cnc_eyes.cpp ---------- */

std::vector<CrateDraw> g_crateDrawn;
std::vector<FieldDraw> g_fieldDrawn;

/* ---------- cursor3d_mod.h ---------- */

std::vector<EcurTex>  g_ecurTex;
std::vector<EcurMesh> g_ecurFile;
std::vector<EcurTex>  g_ecurRaTex;
std::vector<EcurMesh> g_ecurRaFile;

/* ---------- wreck_mod.h ---------- */

std::vector<WreckCell> g_wrecks;

/* ---------- cnc_eyes.cpp ---------- */

std::map<int, MuzzleGeom> g_muzzleGeom;
std::vector<AnimPick> g_animPicks;
std::map<std::string, int> g_spriteMisses;

/* ---------- new_sprites_mod.h ---------- */

NsPack g_nsPack;
std::map<int,NsCachedStrip> g_nsStrips;

/* ---------- cnc_eyes.cpp ---------- */

std::map<std::string, DosInfType> g_rmInf;
std::map<std::string, RmInfRef> g_rmInfRef;
std::map<std::string, int> g_makeMisses;
std::map<int, int> g_makeLastFrame;
std::map<int, int> g_mcvRigLastFrame;
std::vector<M3Corpse> g_m3Corpses;

/* ---------- infdeath_mod.h ---------- */

std::map<int, InfRig> g_irRig;
std::map<long long, InfRag> g_irBody;
std::set<long long> g_irViewBodies,g_irViewDrawn;
std::map<long long, std::pair<float, float> > g_irPrevPos;
std::map<std::pair<int,int>,std::vector<size_t> > g_irPushGrid;
std::map<long long,size_t> g_irPushIds;
std::map<int, IrSeen> g_irSeen;
std::map<long long, IrCrush> g_irCrushed;
std::vector<IrDrop> g_irDrops;
std::vector<IrSplat> g_irSplats;
std::vector<IrObjSplat> g_irObjSplats;
std::vector<M3Sub> g_irSubSave;
std::vector<IrCasing> g_irCasings;
std::map<int, int> g_irLastStage;

/* ---------- cnc_eyes.cpp ---------- */

std::set<std::string> g_ncSeen;
std::set<std::string> g_clumpWholeSeen;
std::set<std::string> g_terrainMissSeen;
std::map<int, FlightFloor> g_flightFloor;
std::set<std::string> g_fbSeen;
std::map<int, int> g_cartDimw;
std::map<int, float> g_cartZoff;
MeshPickExtrema g_meshPickExtrema[4096];
std::vector<float> g_marks;
std::vector<int> g_selected;
std::vector<GapRingRec> g_gapRingRecs;
std::vector<RangeRingRec> g_rangeRingRecs;
std::vector<OrderMark> g_orderMarks;
std::vector<unsigned char> g_gateShroudBuf;
std::map<int, QUnit> g_orderQ;

/* ---------- enhanced_mod.h ---------- */

std::vector<EnhRule> g_enh;
std::vector<EnhCounter> g_enhCounter;
std::vector<EnhFireLog> g_enhFired;

/* ---------- edit_mod.h ---------- */

std::vector<EditPrior> g_editPrior;
std::vector<int> g_terrList[TG_COUNT];
std::vector<EditTrigger> g_triggers;
std::vector<EditTeam> g_teams;
std::vector<CheckRow> g_check;
std::vector<MapEntry> g_mapList;
std::vector<EuiPopItem> g_popItems;
std::vector<EditSnap> g_undo, g_redo;
EditSnap g_editLoaded;
EditSnap g_elevStrokeBefore;
EditSnap      g_sbrBefore;
EditSnap g_strokeBefore;
std::vector<OverlayExtra> g_ovExtra;

/* ---------- terrain_cache.h ---------- */

TerrainCache g_tc;

/* ---------- water_array_cache.h ---------- */

WaterArrayCacheEntry g_waterArrayCache[2];

/* ---------- terrain_surface.h ---------- */

TerrainSurfaceState g_terrainSurface;
GroundRevSnapshot g_groundRevSnap;

/* ---------- cnc_eyes.cpp ---------- */

std::map<std::string, bool> g_enhFiredAtStart;

/* ---------- codex_mod.h ---------- */

std::map<int, CodexBounds> g_cxBounds;

/* ---------- vehicle_audio.h ---------- */

std::map<int, VehicleAudioEmitter> g_vehicleAudio;
std::vector<int> g_vehicleAudioTails;

/* ---------- infantry_audio.h ---------- */

std::map<int, InfantryAudioStep> g_infantrySteps;
std::vector<InfantryAudioVoice> g_infantryVoices;

/* ---------- gmwipe_mod.h ---------- */

std::vector<GmwTile> g_gmwTiles;

/* ---------- cnc_eyes.cpp ---------- */

std::vector<DOPT_Track> g_jbTracks;
std::unordered_map<uint32_t, int8_t> g_mtlOwner;
std::vector<ChatLine> g_chat;
std::vector<FeedLine> g_feed;
std::vector<char> g_feedGone;
std::vector<WrenchDraw> g_wrenchDrawn;

/* ---------- spyinfo_mod.h ---------- */

std::vector<SpyRec> g_spyRecs;

/* ---------- effects_lab.h ---------- */

std::vector<EffectsLabCell> g_effectsLabCells;

/* ---------- cnc_eyes.cpp ---------- */

std::map<std::string, int> g_dmgCache;

/* ---------- n64fix_mod.h ---------- */

std::vector<N64FixModel> g_n64fix;
std::vector<int> g_n64fixOf;
std::vector<int> g_n64fixBookOf;

/* ---------- ebld_mod.h ---------- */

std::vector<EbldModel> g_ebld;
std::map<std::pair<long long, int>, EbldPoseSeen> g_ebldPoseSeen;
std::map<long long, EbldBld> g_ebldBld;
std::map<long long, EbldBld> g_ebldAway;
std::set<std::string> g_ebldAheadAsked;
std::vector<EfxBullet> g_ebldBulletsPrev;
std::vector<EbldFile> g_ebldFiles;
std::map<int, EbldGaugeSeen> g_ebldGaugeSeen;
std::unordered_map<uint64_t, EbldShared> g_ebldShare;
std::map<GLuint, int> g_ebldShareRefs;
std::vector<EbldLight> g_ebldLights;
std::set<int> g_etreeFire;
std::map<long long, EbldWallSeen> g_ebldWallPrev;
std::map<int, EbldAnimOff> g_ebldAnimOff;
std::map<int, std::pair<int, int> > g_ebldAnimFirst;
std::map<std::string, long> g_ebldAnimOffN[2];
EbldSmudgeHold g_ebldSmudgeHold, g_ebldSmudgeHoldRa;

/* ---------- ebld_prepare.h ---------- */

EbldPrepareState g_ebldPrepare;

/* ---------- evhc_mod.h ---------- */

std::vector<EvhcModel> g_evhc;
std::map<int, EvhcUnit> g_evhcUnit;
std::map<long long, EvhcWreck> g_evhcWreck;
EvhcPrepareState g_evhcPrepare;
std::map<int,ActorDepthSource> g_actorDepthSources;
std::vector<EvhcLamp> g_evhcLamp;
std::map<long long, float> g_evhcLampW;
std::vector<EvhcLaunch> g_evhcLaunch;
std::map<int, int> g_evhcLaunches;
std::vector<std::pair<int, int> > g_evhcV2Fires;
std::vector<EvhcFlight> g_evhcFlight;
std::map<int, EvhcSsmlFlight> g_evhcSSML;

/* ---------- vehicle_mg_fx.h ---------- */

std::vector<EfxFire> g_vehicleMgPending;

namespace ant3d {

/* ---------- ant3d_mod.h ---------- */

std::map<int,Actor> live;
std::map<int,Dead> dead;

}  /* namespace */

/* ---------- ebld_place.h ---------- */

std::vector<EplcModel> g_eplc;
std::map<long long, EplcBld> g_eplcBld;
std::map<int, std::vector<float> > g_eplcWallAcc, g_eplcWallNext;

/* ---------- cinematic_audio.h ---------- */

std::vector<CinematicEvent> g_cinematicEvents;
std::vector<CinematicVoice> g_cinematicVoices;

/* ---------- ebld_terr.h ---------- */

std::vector<EterrDraw> g_eterrDrawn;
std::vector<float> g_eterrReach;
std::vector<EterrRestBounds> g_eterrRestBounds;
std::vector<EterrRoots> g_eterrRoots;
std::vector<EterrStainSeen> g_eterrStainSeen;

/* ---------- laser_mod.h ---------- */

std::vector<LaserBeam> g_lasers;

/* ---------- cnc_eyes.cpp ---------- */

GroundVbo g_groundDepthVbo, g_groundNrmVbo;
std::string g_terrainShadowKey;
std::map<int, FxLightTrack> g_fxLightTrack;

/* ---------- dosclassic_mod.h ---------- */

std::vector<Dos2DShape> g_dos2dShapes;
std::vector<Dos2DAirRec> g_dos2dAirRecs;
std::vector<Dos2DAnimRec> g_dos2dAnimRecs;
std::vector<Dos2DCloakRec> g_dos2dCloakRecs;
std::vector<Dos2DGroupRec> g_dos2dGroupRecs;
std::vector<RaClassicTile> g_raTiles;
std::unordered_map<std::string, size_t> g_raTileIndex;
std::string g_raStaticScene;
DosShapeIndex g_dosShapeIndex;

/* ---------- ra3d_props_mod.h ---------- */

std::vector<Ra3dPropCell> g_ra3dPropCells;
std::set<int> g_ra3dHiddenMines;

/* ---------- ra3d_sprites_mod.h ---------- */

std::vector<Ra3dVehicleMaskCard> g_ra3dVehicleMaskCards;
std::string g_ra3dAnimCardNames;
std::vector<Ra3dTerrainRec> g_ra3dTerrainRecs;
std::vector<Ra3dCardRec> g_ra3dCardRecs;
std::map<long long, Ra3dBodyCard> g_ra3dBodyCards;
std::vector<Ra3dCardVis> g_ra3dVis;
std::vector<Ra3dBolt> g_ra3dBolts;
std::vector<SmudgeCell> g_ra3dMarkCells;

/* ---------- gun_game_roster_render.h ---------- */

std::vector<CNCObjectStruct> g_gunRaLayers;

/* ---------- ra3d_ore_mod.h ---------- */

std::vector<Ra3dOreCell> g_ra3dOreCells;
Ra3dOreSet g_ra3dOreSet[2];
std::string g_ra3dOreDir;
std::map<int, Ra3dOreState> g_ra3dOreState;
std::string g_ra3dOreScen;
std::vector<Ra3dOreState*> g_ra3dOreView;

/* ---------- ra3d_efxm_mod.h ---------- */

Ra3dEfxm g_ra3dForm[sizeof RA3D_FORMS / sizeof RA3D_FORMS[0]];
std::vector<Ra3dFormInst> g_ra3dForms;

/* ---------- ra3d_atom_mod.h ---------- */

Ra3dEfxm g_atomFx;
std::vector<Ra3dAtomBlast> g_atomBlasts;

/* ---------- ra3d_terrain.h ---------- */

Ra3dGround g_ra3d;
TerrainSeams g_ra3dSeams;
Ra3dCache g_ra3dc;

/* ---------- ra3d_interior_mod.h ---------- */

Ra3dInterior g_ra3dInt;

/* ---------- bounce_mod.h ---------- */

std::vector<float> g_bounceAlb;

/* ---------- perf_trace.h ---------- */

PerfTraceState g_perfTrace;

/* ---------- harvester_fx_mod.h ---------- */

std::vector<HarvestFxShard> g_hfxShards;
std::vector<HarvestFxParticle> g_hfxParticles;
std::map<int, HarvestFxTrack> g_hfxTracks;

/* ---------- rally_mod.h ---------- */

RlyMatch g_rly;

/* ---------- gun_game_ability_hud.h ---------- */

std::map<long long, unsigned> g_gaFakeFlags;
std::vector<GunEffect> g_gaFakeFx;
std::vector<GunEffect> g_gaFx;
std::map<long long, int> g_gaSmoke;
GaGame g_gaTmpl;
GaHud g_ga;
GaWorld g_gaWorld;
std::vector<GaCameo> g_gaCameo;
std::map<int, int> g_gaAnnounceSeen;

/* ---------- cnc_eyes.cpp ---------- */

const bool s_kbHooksSet = (fx_keyname_hook = kb_cfg_name, fx_keycode_hook = kb_cfg_code, true);

/* ---------- ebld_ahead.h ---------- */

std::vector<EbldAhead> g_ebldAhead;
unsigned g_ebldAheadTaken = 0, g_ebldAheadUnused = 0;
