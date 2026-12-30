/*
 * Everything else that layout calls: each does nothing and returns 0.
 * WebAssembly stops the program if a call and its callee disagree, so each has
 * the signature in Netscape's header, which the compiler checks against this.
 */
#include "xp.h"
#include "libevent.h"
#include "fe_proto.h"
#include "fe_rgn.h"
#include "hk_funcs.h"
#include "htrdf.h"
#include "dummy_nc.h"
#include "libimg.h"
#include "libi18n.h"
#include "intl_csi.h"
#include "java.h"
#include "libmocha.h"
#include "mkfsort.h"
#include "net.h"
#include "np.h"
#include "pics.h"
#include "prmon.h"
#include "prefetch.h"
#include "prefapi.h"
#include "prnetdb.h"
#include "shist.h"
#include "xlate.h"
#include "proto.h"
#include "xp_time.h"
#include "secnav.h"

extern void host_note(const char *name);

#define STUB(returns, name, args) returns name args { host_note(#name); return (returns)0; }
#define STUB_VOID(name, args) void name args { host_note(#name); }

/* Declared in no header; layobj.c has its own prototype. */
extern void NPL_EmbedURLExit(URL_Struct *, int, MWContext *);

STUB_VOID(ET_DestroyLayer, (MWContext *pContext, JSObject *layer_obj))
STUB_VOID(ET_DocWriteAck, (MWContext *pContext, int status))
STUB_VOID(ET_EvaluateScript, (MWContext *context, char *buffer, ETEvalStuff *stuff,
    ETEvalAckFunc fn))
STUB_VOID(ET_ReflectFormElement, (MWContext *pContext, void *form,
    LO_FormElementStruct *form_element, PA_Tag *tag))
STUB_VOID(ET_ReflectObject, (MWContext *pContext, void *lo_ele, void *tag, int32 layer_id,
    uint index, ReflectedObject type))
STUB_VOID(ET_ReflectWindow, (MWContext *pContext, XP_Block onLoad, XP_Block onUnload,
    XP_Block onFocus, XP_Block onBlur, XP_Block onHelp, XP_Block onMouseOver,
    XP_Block onMouseOut, XP_Block onDragDrop, XP_Block onMove, XP_Block onResize, XP_Block id,
    char *all, Bool bDelete, int newline_count))
STUB_VOID(ET_ReleaseDocument, (MWContext *pContext, JSBool resize_reload))
STUB_VOID(ET_RestoreLayerState, (MWContext *context, int32 layer_id,
    LO_BlockInitializeStruct *param, ETRestoreAckFunc fn, void *data))
STUB(JSBool, ET_SendEvent, (MWContext *pContext, LO_Element *pElement, JSEvent *pEvent,
    ETClosureFunc fnClosure, void *whatever))
STUB_VOID(ET_SendImageEvent, (MWContext *pContext, LO_ImageStruct *image_data,
    LM_ImageEvent event))
STUB_VOID(ET_SendLoadEvent, (MWContext *pContext, int32 type, ETVoidPtrFunc fnClosure,
    NET_StreamClass *stream, int32 layer_id, Bool resize_reload))
STUB_VOID(ET_SetActiveForm, (MWContext *pContext, struct lo_FormData_struct *loElement))
STUB_VOID(ET_SetActiveLayer, (MWContext *pContext, int32 layer_id))
STUB_VOID(ET_SetDecoderStream, (MWContext *context, NET_StreamClass *stream,
    URL_Struct *url_struct, JSBool free_stream_on_close))
STUB_VOID(ET_SetNestingUrl, (MWContext *context, char *szUrl))
STUB_VOID(ET_SetVersion, (MWContext *context, JSVersion version))
STUB(void *, FE_FreeGridWindow, (MWContext *context, XP_Bool save_history))
STUB(int, FE_GetURL, (MWContext *context, URL_Struct *url))
STUB_VOID(FE_GetWindowOffset, (MWContext *pContext, int32 *sx, int32 *sy))
STUB(PRBool, FE_HandleEmbedEvent, (MWContext *context, LO_EmbedStruct *embed,
    CL_Event *event))
STUB(PRBool, FE_HandleLayerEvent, (MWContext *context, CL_Layer *layer, CL_Event *event))
STUB_VOID(FE_HighlightRegion, (void *context, FE_Region region, int how_much))
STUB_VOID(FE_LoadGridCellFromHistory, (MWContext *context, void *hist,
    NET_ReloadMethod force_reload))
STUB(MWContext *, FE_MakeNewWindow, (MWContext *old_context, URL_Struct *url,
    char *window_name, Chrome *chrome))
STUB_VOID(FE_ReleaseTextAttrFeData, (MWContext *context, LO_TextAttr *attr))
STUB_VOID(FE_RestructureGridWindow, (MWContext *context, int32 x, int32 y, int32 width,
    int32 height))
STUB_VOID(FE_SetWindowLoading, (MWContext *context, URL_Struct *url,
    Net_GetUrlExitFunc **exit_func))
STUB_VOID(FE_ShiftImage, (MWContext *context, LO_ImageStruct *lo_image))
STUB(intn, HK_CallHook, (int32 hook_id, void *extra, int32 window_id, char *hook_str,
    char **hook_ret))
STUB(intn, HK_IsHook, (int32 hook_id, void *extra))
STUB_VOID(HT_AddRelatedLinksFor, (HT_Pane htPane, char *pUrl))
STUB_VOID(HT_AddSitemapFor, (HT_Pane htPane, char *pUrl, char *pSitemapUrl, char *name))
STUB_VOID(HT_ExitPage, (HT_Pane htPane, char *pUrl))
STUB_VOID(IL_DestroyDummyNetContext, (IL_NetContext *net_cx))
STUB_VOID(IL_DestroyImage, (IL_ImageReq *image_req))
STUB_VOID(IL_DestroyImageGroup, (IL_GroupContext *image_context))
STUB_VOID(IL_DisplaySubImage, (IL_ImageReq *image_req, int x, int y, int x_offset,
    int y_offset, int width, int height))
STUB_VOID(IL_GetNaturalDimensions, (IL_ImageReq *image_req, int *width, int *height))
STUB(IL_NetContext *, IL_NewDummyNetContext, (MWContext *context,
    NET_ReloadMethod cache_reload_policy))
STUB(unsigned char *, INTL_CallCharCodeConverter, (CCCDataObject obj, const unsigned char *str,
    int32 len))
STUB(CCCDataObject, INTL_CreateCharCodeConverter, (void))
STUB_VOID(INTL_DestroyCharCodeConverter, (CCCDataObject obj))
STUB(int, INTL_GetCharCodeConverter, (int16 from_csid, int16 to_csid, CCCDataObject obj))
STUB(int16, INTL_GetCSIRelayoutFlag, (INTL_CharSetInfo obj))
STUB_VOID(INTL_Relayout, (MWContext *context))
STUB_VOID(INTL_SetCSIRelayoutFlag, (INTL_CharSetInfo obj, int16 relayout))
STUB_VOID(LJ_CreateApplet, (LO_JavaAppStruct *java, MWContext *cx,
    NET_ReloadMethod reloadMethod))
STUB_VOID(LJ_DeleteSessionData, (MWContext *cx, void *sdata))
STUB(JSBool, LM_AttemptLockJS, (JSLockReleaseFunc fn, void *data))
STUB(JSBool, LM_CanDoJS, (MWContext *context))
STUB_VOID(LM_DropSavedWindow, (MWContext *context, void *window))
STUB(char *, LM_EvaluateAttribute, (MWContext *context, char *expr, uint lineno))
STUB(JSBool, LM_GetMochaEnabled, (void))
STUB(JSPrincipals *, LM_NewJSPrincipals, (URL_Struct *archive, char *name,
    const char *codebase))
STUB(JSObject *, LM_ReflectForm, (MWContext *context, struct lo_FormData_struct *form_data,
    PA_Tag *tag, int32 layer_id, uint index))
STUB(JSObject *, LM_ReflectFormElement, (MWContext *context, int32 layer_id, int32 form_id,
    int32 element_id, PA_Tag *tag))
STUB(JSObject *, LM_ReflectImage, (MWContext *context, LO_ImageStruct *image_data, PA_Tag *tag,
    int32 layer_id, uint index))
STUB(JSObject *, LM_ReflectLayer, (MWContext *context, int32 layer_id, int32 parent_layer_id,
    PA_Tag *tag))
STUB(JSObject *, LM_ReflectLink, (MWContext *context, LO_AnchorData *anchor_data, PA_Tag *tag,
    int32 layer_id, uint index))
STUB(JSObject *, LM_ReflectNamedAnchor, (MWContext *context,
    struct lo_NameList_struct *name_rec, PA_Tag *tag, int32 layer_id, uint index))
STUB(JSBool, LM_SendOnLocate, (MWContext *context, struct lo_NameList_struct *name_rec))
STUB_VOID(LM_SetActiveLayer, (MWContext *context, int32 layer_id))
STUB(JSBool, LM_SetDecoderStream, (MWContext *context, NET_StreamClass *stream,
    URL_Struct *url_struct, JSBool free_stream_on_close))
STUB(JSBool, LM_SetUntransformedSource, (JSPrincipals *principals, char *original,
    char *transformed))
STUB_VOID(LM_UnlockJS, (void))
STUB(NET_FileEntryInfo *, NET_CreateFileEntryInfoStruct, (void))
STUB_VOID(NET_FreeEntryInfoStruct, (NET_FileEntryInfo *entry_info))
STUB(int, NET_GetURL, (URL_Struct *URL_s, FO_Present_Types output_format, MWContext *context,
    Net_GetUrlExitFunc *exit_routine))
STUB(Bool, NET_IsSafeForNewContext, (URL_Struct *URL_s))
STUB(Bool, NET_ParseMimeHeader, (FO_Present_Types outputFormat, MWContext *context,
    URL_Struct *URL_s, char *name, char *value, XP_Bool is_http))
STUB(int, NET_SetNewContext, (URL_Struct *URL_s, MWContext *new_context,
    Net_GetUrlExitFunc *exit_routine))
STUB(int, NET_SilentInterruptWindow, (MWContext *window_id))
STUB(NET_StreamClass *, NET_StreamBuilder, (FO_Present_Types format_out, URL_Struct *anchor,
    MWContext *window_id))
STUB_VOID(NPL_DeleteSessionData, (MWContext *, void *))
STUB_VOID(NPL_EmbedURLExit, (URL_Struct *url, int status, MWContext *context))
STUB(char *, NPL_FindPluginEnabledForType, (const char *typeToFind))
STUB_VOID(NPL_SameElement, (LO_EmbedStruct *embed))
STUB(XP_Bool, PICS_AreRatingsRequired, (void))
STUB(XP_Bool, PICS_CheckForValidTreeRating, (char *url_address))
STUB(PICS_PassFailReturnVal, PICS_CompareToUserSettings, (PICS_RatingsStruct *rs,
    char *cur_page_url))
STUB_VOID(PICS_FreeRatingsStruct, (PICS_RatingsStruct *rs))
STUB_VOID(PICS_Init, (MWContext *context))
STUB(XP_Bool, PICS_IsPICSEnabledByUser, (void))
STUB(PICS_RatingsStruct *, PICS_ParsePICSLable, (char *label))
STUB(char *, PICS_RStoURL, (PICS_RatingsStruct *rs, char *cur_page_url))
STUB_VOID(PR_DestroyMonitor, (PRMonitor *mon))
STUB_VOID(PRE_AddToList, (MWContext *context, char *url, double value))
STUB_VOID(PREF_RegisterCallback, (const char *domain, PrefChangedFunc callback,
    void *instance_data))
STUB_VOID(PR_EnterMonitor, (PRMonitor *mon))
STUB(PRStatus, PR_ExitMonitor, (PRMonitor *mon))
STUB(PRStatus, PR_GetHostByName, (const char *hostname, char *buf, PRIntn bufsize,
    PRHostEnt *hostentry))
STUB(PRStatus, PR_Notify, (PRMonitor *mon))
STUB(PRStatus, PR_Wait, (PRMonitor *mon, PRIntervalTime ticks))
STUB(PRBool, SECNAV_GenKeyFromChoice, (void *proto_win, LO_Element *form, char *choice,
    char *challenge, char *type, char *pqg, char **value, PRBool *done))
STUB(PRBool, SECNAV_SecurityDialog, (MWContext *context, int state))
STUB_VOID(SHIST_FreeHistoryEntry, (MWContext *ctxt, History_entry *entry))
STUB(History_entry *, SHIST_GetCurrent, (History *hist))
STUB(XP_List *, SHIST_GetList, (MWContext *ctxt))
STUB(History_entry *, SHIST_GetPrevious, (struct MWContext_ *ctxt))
STUB(History_entry *, SHIST_HoldEntry, (History_entry *entry))
STUB_VOID(SHIST_SetCurrentDocEmbedListData, (MWContext *context, void *embed_data))
STUB_VOID(SHIST_SetCurrentDocFormListData, (MWContext *context, void *form_data))
STUB_VOID(SHIST_SetCurrentDocGridData, (MWContext *context, void *grid_data))
STUB_VOID(XL_DisplayTextImage, (MWContext *cx, int iLocation, LO_ImageStruct *img))
STUB_VOID(XL_GetTextImage, (LO_ImageStruct *image))
STUB(MWContext *, XP_FindNamedContextInList, (MWContext *context, char *name))
STUB(time_t, XP_ParseTimeString, (const char *string, XP_Bool default_to_gmt))
