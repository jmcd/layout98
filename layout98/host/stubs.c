/*
 * Everything else that layout and scripts call: each does nothing and returns 0.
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
#include "mkcache.h"
#include "prlog.h"
#include "MIMGCB.h"
#include "lm.h"

extern void host_note(const char *name);

#define STUB(returns, name, args) returns name args { host_note(#name); return (returns)0; }
#define STUB_VOID(name, args) void name args { host_note(#name); }

/* Declared in no header; layobj.c has its own prototype. */
extern void NPL_EmbedURLExit(URL_Struct *, int, MWContext *);

STUB(XP_List *, cinfo_MasterListPointer, (void))
STUB_VOID(FE_DestroyWindow, (MWContext *context))
STUB(XP_Bool, FE_FindCommand, (MWContext *context, char *szName, XP_Bool bCaseSensitve,
    XP_Bool bBackwards, XP_Bool bWrap))
STUB(void *, FE_FreeGridWindow, (MWContext *context, XP_Bool save_history))
STUB_VOID(FE_GetWindowOffset, (MWContext *pContext, int32 *sx, int32 *sy))
STUB(PRBool, FE_HandleEmbedEvent, (MWContext *context, LO_EmbedStruct *embed,
    CL_Event *event))
STUB_VOID(FE_HighlightRegion, (void *context, FE_Region region, int how_much))
STUB_VOID(FE_HomeCommand, (MWContext *context))
STUB_VOID(FE_LoadGridCellFromHistory, (MWContext *context, void *hist,
    NET_ReloadMethod force_reload))
STUB_VOID(FE_MochaImageGroupObserver, (XP_Observable observable, XP_ObservableMsg message,
    void *message_data, void *closure))
STUB_VOID(FE_PrintCommand, (MWContext *context))
STUB_VOID(FE_ReleaseTextAttrFeData, (MWContext *context, LO_TextAttr *attr))
STUB_VOID(FE_RestructureGridWindow, (MWContext *context, int32 x, int32 y, int32 width,
    int32 height))
STUB_VOID(FE_SetWindowLoading, (MWContext *context, URL_Struct *url,
    Net_GetUrlExitFunc **exit_func))
STUB_VOID(FE_ShiftImage, (MWContext *context, LO_ImageStruct *lo_image))
STUB_VOID(FE_UpdateChrome, (MWContext *window, Chrome *chrome))
STUB_VOID(FE_UpdateStopState, (MWContext *context))
STUB(intn, HK_CallHook, (int32 hook_id, void *extra, int32 window_id, char *hook_str,
    char **hook_ret))
STUB(intn, HK_IsHook, (int32 hook_id, void *extra))
STUB_VOID(HT_AddRelatedLinksFor, (HT_Pane htPane, char *pUrl))
STUB_VOID(HT_AddSitemapFor, (HT_Pane htPane, char *pUrl, char *pSitemapUrl, char *name))
STUB_VOID(HT_ExitPage, (HT_Pane htPane, char *pUrl))
STUB(PRBool, IL_AddGroupObserver, (IL_GroupContext *img_cx, XP_ObserverProc observer,
    void *closure))
STUB_VOID(IL_DestroyDummyNetContext, (IL_NetContext *net_cx))
STUB_VOID(IL_DestroyGroupContext, (IL_GroupContext *image_context))
STUB_VOID(IL_DestroyImage, (IL_ImageReq *image_req))
STUB_VOID(IL_DestroyImageGroup, (IL_GroupContext *image_context))
STUB_VOID(IL_DisplaySubImage, (IL_ImageReq *image_req, int x, int y, int x_offset,
    int y_offset, int width, int height))
STUB_VOID(IL_GetNaturalDimensions, (IL_ImageReq *image_req, int *width, int *height))
STUB_VOID(IL_InterruptContext, (IL_GroupContext *image_context))
STUB(IL_NetContext *, IL_NewDummyNetContext, (MWContext *context,
    NET_ReloadMethod cache_reload_policy))
STUB(PRBool, IL_RemoveGroupObserver, (IL_GroupContext *img_cx, XP_ObserverProc observer,
    void *closure))
STUB_VOID(IL_SetDisplayMode, (IL_GroupContext *image_context, uint32 display_flags,
    IL_DisplayData *display_data))
STUB(IMGCB *, IMGCBFactory_Create, (JMCException **exception))
STUB(unsigned char *, INTL_CallCharCodeConverter, (CCCDataObject obj, const unsigned char *str,
    int32 len))
STUB_VOID(INTL_DestroyCharCodeConverter, (CCCDataObject obj))
STUB(int, INTL_GetCharCodeConverter, (int16 from_csid, int16 to_csid, CCCDataObject obj))
STUB(int16, INTL_GetCSIRelayoutFlag, (INTL_CharSetInfo obj))
STUB_VOID(INTL_Relayout, (MWContext *context))
STUB_VOID(INTL_SetCSIRelayoutFlag, (INTL_CharSetInfo obj, int16 relayout))
STUB_VOID(JMCException_Destroy, (struct JMCException *exception))
STUB_VOID(LJ_CreateApplet, (LO_JavaAppStruct *java, MWContext *cx,
    NET_ReloadMethod reloadMethod))
STUB_VOID(LJ_DeleteSessionData, (MWContext *cx, void *sdata))
STUB(JSObject *, lm_DefineComponents, (MochaDecoder *decoder))
STUB(JSBool, lm_DefineTriggers, (void))
STUB(JSObject *, lm_NewSoftupObject, (JSContext *cx, MochaDecoder *decoder,
    const char *jarargs))
STUB_VOID(lm_RegisterComponent, (const char *targetName, ETBoolPtrFunc active_callback,
    ETVoidPtrFunc startup_callback))
STUB_VOID(lm_RegisterComponentMethod, (const char *comp, const char *targetName,
    uint8 retType, ETCompMethodFunc method, int32 nargs))
STUB_VOID(lm_RegisterComponentProp, (const char *comp, const char *targetName,
    uint8 retType, ETCompPropSetterFunc setter, ETCompPropGetterFunc getter))
STUB(NET_StreamClass *, NET_CacheConverter, (FO_Present_Types format_out, void *converter_obj,
    URL_Struct *URL_s, MWContext *window_id))
STUB(Bool, NET_ChangeCacheFileLock, (URL_Struct *URL_s, Bool set))
STUB(NET_StreamClass *, NET_CloneWysiwygCacheFile, (MWContext *context, URL_Struct *URL_s,
    uint32 nbytes, const char *wysiwyg_url, const char *base_href))
STUB(NET_FileEntryInfo *, NET_CreateFileEntryInfoStruct, (void))
STUB(NET_StreamClass *, NET_CreateMochaConverter, (FO_Present_Types format_out,
    void *data_object, URL_Struct *URL_struct, MWContext *window_id))
STUB(int, NET_FindURLInCache, (URL_Struct *url, MWContext *cx))
STUB_VOID(NET_FreeEntryInfoStruct, (NET_FileEntryInfo *entry_info))
STUB(Bool, NET_IsSafeForNewContext, (URL_Struct *URL_s))
STUB(Bool, NET_ParseMimeHeader, (FO_Present_Types outputFormat, MWContext *context,
    URL_Struct *URL_s, char *name, char *value, XP_Bool is_http))
STUB_VOID(NET_RegisterContentTypeConverter, (char *format_in, FO_Present_Types format_out,
    void *data_obj, NET_Converter *converter_func))
STUB(Bool, NET_SetActiveEntryBusyStatus, (URL_Struct *nurl, Bool set_busy))
STUB(int, NET_SetNewContext, (URL_Struct *URL_s, MWContext *new_context,
    Net_GetUrlExitFunc *exit_routine))
STUB(int, NET_SilentInterruptWindow, (MWContext *window_id))
STUB_VOID(NPL_DeleteSessionData, (MWContext *, void *))
STUB_VOID(NPL_EmbedURLExit, (URL_Struct *url, int status, MWContext *context))
STUB(char *, NPL_FindPluginEnabledForType, (const char *typeToFind))
STUB(NPBool, NPL_IteratePluginFiles, (NPReference *ref, char **name, char **filename,
    char **description))
STUB(NPBool, NPL_IteratePluginTypes, (NPReference *ref, NPReference plugin, NPMIMEType *type,
    char ***extents, char **description, void **fileType))
STUB(NPError, NPL_RefreshPluginList, (XP_Bool reloadPages))
STUB_VOID(NPL_SameElement, (LO_EmbedStruct *embed))
STUB_VOID(NPL_SetPluginWindow, (void *data))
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
STUB_VOID(PR_EnterMonitor, (PRMonitor *mon))
STUB(PRStatus, PR_ExitMonitor, (PRMonitor *mon))
STUB(PRStatus, PR_GetHostByName, (const char *hostname, char *buf, PRIntn bufsize,
    PRHostEnt *hostentry))
STUB(PRLogModuleInfo *, PR_NewLogModule, (const char *name))
STUB(PRStatus, PR_Notify, (PRMonitor *mon))
STUB_VOID(PRE_AddToList, (MWContext *context, char *url, double value))
STUB(int, PREF_DeleteBranch, (const char *branch_name))
STUB(int, PREF_GetPrefType, (const char *pref_name))
STUB_VOID(PREF_RegisterCallback, (const char *domain, PrefChangedFunc callback,
    void *instance_data))
STUB(int, PREF_SavePrefFile, (void))
STUB(int, PREF_SetBoolPref, (const char *pref, XP_Bool value))
STUB(int, PREF_SetCharPref, (const char *pref, const char *value))
STUB(int, PREF_SetIntPref, (const char *pref, int32 value))
STUB(PRBool, SECNAV_GenKeyFromChoice, (void *proto_win, LO_Element *form, char *choice,
    char *challenge, char *type, char *pqg, char **value, PRBool *done))
STUB(char *, SECNAV_GetPolicyNameString, (void))
STUB(PRBool, SECNAV_SecurityDialog, (MWContext *context, int state))
STUB(XP_List *, SHIST_GetList, (MWContext *ctxt))
STUB(History_entry *, SHIST_GetNext, (struct MWContext_ *ctxt))
STUB(History_entry *, SHIST_GetPrevious, (struct MWContext_ *ctxt))
STUB_VOID(SHIST_SetCurrentDocEmbedListData, (MWContext *context, void *embed_data))
STUB_VOID(SHIST_SetCurrentDocFormListData, (MWContext *context, void *form_data))
STUB_VOID(SHIST_SetCurrentDocGridData, (MWContext *context, void *grid_data))
STUB_VOID(XL_DisplayTextImage, (MWContext *cx, int iLocation, LO_ImageStruct *img))
STUB_VOID(XL_GetTextImage, (LO_ImageStruct *image))
STUB(MWContext *, XP_FindNamedContextInList, (MWContext *context, char *name))
STUB(int, XP_GetSecurityStatus, (MWContext *pContext))
STUB_VOID(XP_InterruptContext, (MWContext *context))
STUB(Bool, XP_IsContextBusy, (MWContext *context))
STUB(time_t, XP_ParseTimeString, (const char *string, XP_Bool default_to_gmt))
