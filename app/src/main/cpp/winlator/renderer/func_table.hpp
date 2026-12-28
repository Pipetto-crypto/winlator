#pragma once

#include <dlfcn.h>

#include <android/choreographer.h>
#include <android/performance_hint.h>
#include <android/surface_control.h>
#include <android/hardware_buffer.h>
#include <android/rect.h>
#include <android/data_space.h>
#include <android/hdr_metadata.h>

using PFNASURFACETRANSACTIONSETPOSITION = void (*)(ASurfaceTransaction*, ASurfaceControl*, int32_t, int32_t);
using PFNASURFACETRANSACTIONSETBUFFER = void (*)(ASurfaceTransaction*, ASurfaceControl*, AHardwareBuffer*, int);
using PFNASURFACETRANSACTIONSETGEOMETRY = void (*)(ASurfaceTransaction*, ASurfaceControl*, const ARect&, const ARect&, int32_t);
using PFNASURFACETRANSACTIONSETZORDER = void (*)(ASurfaceTransaction*, ASurfaceControl*, int32_t);
using PFNASURFACETRANSACTIONSETVISIBILITY = void (*)(ASurfaceTransaction*, ASurfaceControl*, enum ASurfaceTransactionVisibility);
using PFNASURFACETRANSACTIONSETCROP = void (*)(ASurfaceTransaction*, ASurfaceControl*, const ARect&);
using PFNASURFACETRANSACTIONSETSCALE = void (*)(ASurfaceTransaction*, ASurfaceControl*, float, float);
using PFNASURFACETRANSACTIONSETBUFFERTRANSPARENCY = void (*)(ASurfaceTransaction*, ASurfaceControl*, enum ASurfaceTransactionTransparency);
using PFNASURFACETRANSACTIONSETBUFFERALPHA = void (*)(ASurfaceTransaction*, ASurfaceControl*, float);
using PFNASURFACETRANSACTIONSETBUFFERDATASPACE = void (*)(ASurfaceTransaction*, ASurfaceControl*, enum ADataSpace data_space);
using PFNASURFACETRANSACTIONSETHDRMETADATA_SMPTE2086 = void (*)(ASurfaceTransaction*, ASurfaceControl*, struct AHdrMetadata_smpte2086*);
using PFNASURFACETRANSACTIONSETHDRMETADATA_CTA861_3 = void (*)(ASurfaceTransaction*, ASurfaceControl*, struct AHdrMetadata_cta861_3*);
using PFNASURFACETRANSACTIONSTATSGETPRESENTFENCEFD = int (*)(ASurfaceTransactionStats*);
using PFNASURFACETRANSACTIONREPARENT = void (*)(ASurfaceTransaction*, ASurfaceControl*, ASurfaceControl*);
using PFNASURFACETRANSACTIONSETONCOMPLETE = void (*)(ASurfaceTransaction*, void*, ASurfaceTransaction_OnComplete);
using PFNASURFACETRANSACTIONSETONCOMMIT = void (*)(ASurfaceTransaction*, void*, ASurfaceTransaction_OnCommit);
using PFNASURFACETRANSACTIONSETENABLEBACKPRESSURE = void (*)(ASurfaceTransaction*, ASurfaceControl*, bool);
using PFNASURFACETRANSACTIONSETFRAMETIMELINE = void (*)(ASurfaceTransaction*, AVsyncId);
using PFNASURFACETRANSACTIONCREATE = ASurfaceTransaction* (*)();
using PFNASURFACETRANSACTIONDELETE = void (*)(ASurfaceTransaction*);
using PFNASURFACETRANSACTIONAPPLY = void (*)(ASurfaceTransaction*);
using PFNASURFACECONTROLACQUIRE = void (*)(ASurfaceControl*);
using PFNASURFACECONTROLRELEASE = void (*)(ASurfaceControl*);
using PFNASURFACECONTROLCREATE = ASurfaceControl* (*)(ASurfaceControl*, const char*);
using PFNASURFACECONTROLCREATEFROMWINDOW = ASurfaceControl* (*)(ANativeWindow*, const char*);
using PFNACHOREOGRAPHERGETINSTANCE = AChoreographer* (*)();
using PFNACHOREOGRAPHERPOSTFRAMECALLBACK64 = void (*)(AChoreographer*, AChoreographer_frameCallback64, void*);
using PFNACHOREOGRAPHERPOSTVSYNCCALLBACK = void (*)(AChoreographer*, AChoreographer_vsyncCallback, void*);
using PFNACHOREOGRAPHERGETFRAMETIMELINEVSYNCID = AVsyncId (*)(const AChoreographerFrameCallbackData*, size_t);
using PFNACHOREOGRAPHERGETPREFERREDTIMELINEINDEX = size_t (*)(const AChoreographerFrameCallbackData*);
using PFNAPERFORMANCEHINTGETMANAGER = APerformanceHintManager* (*)();
using PFNAPERFORMANCEHINTCREATESESSION = APerformanceHintSession* (*)(APerformanceHintManager*, const int32_t*, size_t, int64_t);
using PFNAPERFORMANCEHINTREPORTACTUALWORKDURATION = int (*)(APerformanceHintSession*, int64_t);
using PFNAPERFORMANCEHINTUPDATETARGETWORKDURATION = int (*)(APerformanceHintSession*, int64_t);
using PFNAPERFORMANCEHINTCLOSESESSION = void (*)(APerformanceHintSession*);

struct FuncTable {
    PFNASURFACETRANSACTIONSETPOSITION pfnASurfaceTransactionSetPosition;
    PFNASURFACETRANSACTIONSETBUFFER pfnASurfaceTransactionSetBuffer;
    PFNASURFACETRANSACTIONSETGEOMETRY pfnASurfaceTransactionSetGeometry;
    PFNASURFACETRANSACTIONSETZORDER pfnASurfaceTransactionSetZOrder;
    PFNASURFACETRANSACTIONSETVISIBILITY pfnASurfaceTransactionSetVisibility;
    PFNASURFACETRANSACTIONSETCROP pfnASurfaceTransactionSetCrop;
    PFNASURFACETRANSACTIONSETSCALE pfnASurfaceTransactionSetScale;
    PFNASURFACETRANSACTIONSETBUFFERALPHA pfnASurfaceTransactionSetBufferAlpha;
    PFNASURFACETRANSACTIONSETBUFFERDATASPACE pfnASurfaceTransactionSetBufferDataSpace;
    PFNASURFACETRANSACTIONSETHDRMETADATA_SMPTE2086 pfnASurfaceTransactionSetHdrMetadataSmpte2086;
    PFNASURFACETRANSACTIONSETHDRMETADATA_CTA861_3 pfnASurfaceTransactionSetHdrMetadataCta8613;
    PFNASURFACETRANSACTIONSETBUFFERTRANSPARENCY pfnASurfaceTransactionSetBufferTransparency;
    PFNASURFACETRANSACTIONREPARENT pfnASurfaceTransactionReparent;
    PFNASURFACETRANSACTIONSETONCOMPLETE pfnASurfaceTransactionSetOnComplete;
    PFNASURFACETRANSACTIONSETONCOMMIT pfnASurfaceTransactionSetOnCommit;
    PFNASURFACETRANSACTIONSETENABLEBACKPRESSURE pfnASurfaceTransactionSetEnableBackPressure;
    PFNASURFACETRANSACTIONSTATSGETPRESENTFENCEFD pfnASurfaceTransactionStatsGetPresentFenceFd;
    PFNASURFACETRANSACTIONSETFRAMETIMELINE pfnASurfaceTransactionSetFrameTimeline;
    PFNASURFACETRANSACTIONCREATE pfnASurfaceTransactionCreate;
    PFNASURFACETRANSACTIONDELETE pfnASurfaceTransactionDelete;
    PFNASURFACETRANSACTIONAPPLY pfnASurfaceTransactionApply;
    PFNASURFACECONTROLACQUIRE pfnASurfaceControlAcquire;
    PFNASURFACECONTROLRELEASE pfnASurfaceControlRelease;
    PFNASURFACECONTROLCREATE pfnASurfaceControlCreate;
    PFNASURFACECONTROLCREATEFROMWINDOW pfnASurfaceControlCreateFromWindow;

    PFNACHOREOGRAPHERGETINSTANCE pfnAChoreographerGetInstance;
    PFNACHOREOGRAPHERPOSTFRAMECALLBACK64 pfnAChoreographerPostFrameCallback64;
    PFNACHOREOGRAPHERPOSTVSYNCCALLBACK pfnAChoreographerPostVsyncCallback;
    PFNACHOREOGRAPHERGETFRAMETIMELINEVSYNCID pfnAChoreographerGetFrameTimelineVsyncId;
    PFNACHOREOGRAPHERGETPREFERREDTIMELINEINDEX pfnAChoreographerGetPreferredTimelineIndex;

    PFNAPERFORMANCEHINTGETMANAGER pfnAPerformanceHintGetManager;
    PFNAPERFORMANCEHINTCREATESESSION pfnAPerformanceHintCreateSession;
    PFNAPERFORMANCEHINTREPORTACTUALWORKDURATION pfnAPerformanceHintReportActualWorkDuration;
    PFNAPERFORMANCEHINTUPDATETARGETWORKDURATION pfnAPerformanceHintUpdateTargetWorkDuration;
    PFNAPERFORMANCEHINTCLOSESESSION pfnAPerformanceHintCloseSession;
    
    FuncTable() {
        void* handle = dlopen("libandroid.so", RTLD_NOW);
    
        pfnASurfaceTransactionSetPosition = reinterpret_cast<PFNASURFACETRANSACTIONSETPOSITION>(dlsym(handle,"ASurfaceTransaction_setPosition"));
        pfnASurfaceTransactionSetBuffer = reinterpret_cast<PFNASURFACETRANSACTIONSETBUFFER>(dlsym(handle,"ASurfaceTransaction_setBuffer"));
        pfnASurfaceTransactionSetGeometry = reinterpret_cast<PFNASURFACETRANSACTIONSETGEOMETRY>(dlsym(handle,"ASurfaceTransaction_setGeometry"));
        pfnASurfaceTransactionSetZOrder = reinterpret_cast<PFNASURFACETRANSACTIONSETZORDER>(dlsym(handle,"ASurfaceTransaction_setZOrder"));
        pfnASurfaceTransactionSetVisibility = reinterpret_cast<PFNASURFACETRANSACTIONSETVISIBILITY>(dlsym(handle,"ASurfaceTransaction_setVisibility"));
        pfnASurfaceTransactionReparent = reinterpret_cast<PFNASURFACETRANSACTIONREPARENT>(dlsym(handle,"ASurfaceTransaction_reparent"));
        pfnASurfaceTransactionSetCrop = reinterpret_cast<PFNASURFACETRANSACTIONSETCROP>(dlsym(handle, "ASurfaceTransaction_setCrop"));
        pfnASurfaceTransactionSetScale = reinterpret_cast<PFNASURFACETRANSACTIONSETSCALE>(dlsym(handle, "ASurfaceTransaction_setScale"));
        pfnASurfaceTransactionSetOnComplete = reinterpret_cast<PFNASURFACETRANSACTIONSETONCOMPLETE>(dlsym(handle,"ASurfaceTransaction_setOnComplete"));
        pfnASurfaceTransactionSetOnCommit = reinterpret_cast<PFNASURFACETRANSACTIONSETONCOMMIT>(dlsym(handle,"ASurfaceTransaction_setOnCommit"));
        pfnASurfaceTransactionSetEnableBackPressure = reinterpret_cast<PFNASURFACETRANSACTIONSETENABLEBACKPRESSURE>(dlsym(handle,"ASurfaceTransaction_setEnableBackPressure"));
        pfnASurfaceTransactionSetBufferAlpha = reinterpret_cast<PFNASURFACETRANSACTIONSETBUFFERALPHA>(dlsym(handle, "ASurfaceTransaction_setBufferAlpha"));
        pfnASurfaceTransactionSetBufferDataSpace = reinterpret_cast<PFNASURFACETRANSACTIONSETBUFFERDATASPACE>(dlsym(handle, "ASurfaceTransaction_setBufferDataSpace"));
        pfnASurfaceTransactionSetHdrMetadataSmpte2086 = reinterpret_cast<PFNASURFACETRANSACTIONSETHDRMETADATA_SMPTE2086>(dlsym(handle, "ASurfaceTransaction_setHdrMetadata_smpte2086"));
        pfnASurfaceTransactionSetHdrMetadataCta8613 = reinterpret_cast<PFNASURFACETRANSACTIONSETHDRMETADATA_CTA861_3>(dlsym(handle, "ASurfaceTransaction_setHdrMetadata_cta861_3"));
        pfnASurfaceTransactionSetBufferTransparency = reinterpret_cast<PFNASURFACETRANSACTIONSETBUFFERTRANSPARENCY>(dlsym(handle, "ASurfaceTransaction_setBufferTransparency"));
        pfnASurfaceTransactionStatsGetPresentFenceFd = reinterpret_cast<PFNASURFACETRANSACTIONSTATSGETPRESENTFENCEFD>(dlsym(handle, "ASurfaceTransactionStats_getPresentFenceFd"));
        pfnASurfaceTransactionSetFrameTimeline = reinterpret_cast<PFNASURFACETRANSACTIONSETFRAMETIMELINE>(dlsym(handle, "ASurfaceTransaction_setFrameTimeline"));

        pfnASurfaceTransactionCreate = reinterpret_cast<PFNASURFACETRANSACTIONCREATE>(dlsym(handle,"ASurfaceTransaction_create"));
        pfnASurfaceTransactionDelete = reinterpret_cast<PFNASURFACETRANSACTIONDELETE>(dlsym(handle,"ASurfaceTransaction_delete"));
        pfnASurfaceTransactionApply = reinterpret_cast<PFNASURFACETRANSACTIONAPPLY>(dlsym(handle,"ASurfaceTransaction_apply"));

        pfnASurfaceControlAcquire = reinterpret_cast<PFNASURFACECONTROLACQUIRE>(dlsym(handle,"ASurfaceControl_acquire"));
        pfnASurfaceControlRelease = reinterpret_cast<PFNASURFACECONTROLRELEASE>(dlsym(handle,"ASurfaceControl_release"));
        pfnASurfaceControlCreate = reinterpret_cast<PFNASURFACECONTROLCREATE>(dlsym(handle,"ASurfaceControl_create"));
        pfnASurfaceControlCreateFromWindow = reinterpret_cast<PFNASURFACECONTROLCREATEFROMWINDOW>(dlsym(handle,"ASurfaceControl_createFromWindow"));

        pfnAChoreographerGetInstance = reinterpret_cast<PFNACHOREOGRAPHERGETINSTANCE>(dlsym(handle,"AChoreographer_getInstance"));
        pfnAChoreographerPostFrameCallback64 = reinterpret_cast<PFNACHOREOGRAPHERPOSTFRAMECALLBACK64>(dlsym(handle,"AChoreographer_postFrameCallback64"));
        pfnAChoreographerPostVsyncCallback = reinterpret_cast<PFNACHOREOGRAPHERPOSTVSYNCCALLBACK>(dlsym(handle, "AChoreographer_postVsyncCallback"));
        pfnAChoreographerGetFrameTimelineVsyncId = reinterpret_cast<PFNACHOREOGRAPHERGETFRAMETIMELINEVSYNCID>(dlsym(handle, "AChoreographerFrameCallbackData_getFrameTimelineVsyncId"));
        pfnAChoreographerGetPreferredTimelineIndex = reinterpret_cast<PFNACHOREOGRAPHERGETPREFERREDTIMELINEINDEX>(dlsym(handle, "AChoreographerFrameCallbackData_getPreferredFrameTimelineIndex"));
    
        pfnAPerformanceHintGetManager = reinterpret_cast<PFNAPERFORMANCEHINTGETMANAGER>(dlsym(handle, "APerformanceHint_getManager"));
        pfnAPerformanceHintCreateSession = reinterpret_cast<PFNAPERFORMANCEHINTCREATESESSION>(dlsym(handle, "APerformanceHint_createSession"));
        pfnAPerformanceHintReportActualWorkDuration = reinterpret_cast<PFNAPERFORMANCEHINTREPORTACTUALWORKDURATION>(dlsym(handle, "APerformanceHint_reportActualWorkDuration"));
        pfnAPerformanceHintUpdateTargetWorkDuration = reinterpret_cast<PFNAPERFORMANCEHINTUPDATETARGETWORKDURATION>(dlsym(handle, "APerformanceHint_updateTargetWorkDuration"));
        pfnAPerformanceHintCloseSession = reinterpret_cast<PFNAPERFORMANCEHINTCLOSESESSION>(dlsym(handle, "APerformanceHint_closeSession"));
        
        dlclose(handle);
    }
};
