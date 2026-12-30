/*
 * Real but minimal versions of what layout asks of the network, history,
 * internationalisation and thread libraries.  Text is Latin-1 throughout.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/time.h>
#include "xp.h"
#include "net.h"
#include "libevent.h"
#include "libimg.h"
#include "il_icons.h"
#include "glhist.h"
#include "libi18n.h"
#include "intl_csi.h"
#include "csid.h"
#include "prmon.h"
#include "prthread.h"
#include "host.h"

URL_Struct *NET_CreateURLStruct(const char *url, NET_ReloadMethod reload)
{
    URL_Struct *u = calloc(1, sizeof *u);

    u->address = strdup(url ? url : "");
    u->force_reload = reload;
    u->ref_count = 1;
    return u;
}
URL_Struct *NET_HoldURLStruct(URL_Struct *u) { u->ref_count++; return u; }
void NET_FreeURLStruct(URL_Struct *u)
{
    if (!u || --u->ref_count > 0) return;
    free(u->address); free(u->referer); free(u->window_target);
    free(u->post_data); free(u->post_headers); free(u->content_type);
    free(u);
}

NET_StreamClass *NET_NewStream(char *name, MKStreamWriteFunc process,
    MKStreamCompleteFunc complete, MKStreamAbortFunc abort,
    MKStreamWriteReadyFunc ready, void *data, MWContext *cx)
{
    NET_StreamClass *s = calloc(1, sizeof *s);

    s->name = name;
    s->window_id = cx;
    s->data_object = data;
    s->put_block = process;
    s->complete = complete;
    s->abort = abort;
    s->is_write_ready = ready;
    return s;
}

/* The type of a file being sent.  None is known, so none is claimed. */
NET_cinfo *NET_cinfo_find_type(char *uri)
{
    static NET_cinfo unknown;
    unknown.is_default = TRUE;
    return &unknown;
}

/*
 * Offer an event to the page's scripts.  There are none yet, so nobody objects
 * and whatever was waiting on the answer goes ahead.
 */
JSBool ET_SendEvent(MWContext *cx, LO_Element *e, JSEvent *event, ETClosureFunc fn, void *data)
{
    int32 type = event->type;

    free(event);
    if (fn) fn(cx, e, type, data, EVENT_OK);
    return JS_TRUE;
}

/* -1: never visited. */
int GH_CheckGlobalHistory(char *url) { return -1; }

/*
 * Images: answer as if automatic loading were switched off, so that layout
 * makes room for, and draws, its icon and ALT text.
 */
IL_ImageReq *IL_GetImage(const char *url, IL_GroupContext *cx, XP_ObserverList observers,
    IL_IRGB *background, uint32 width, uint32 height, uint32 flags, IL_NetContext *net)
{
    IL_MessageData data;
    int w, h;

    memset(&data, 0, sizeof data);
    IL_GetIconDimensions(cx, IL_IMAGE_DELAYED, &w, &h);
    data.icon_number = IL_IMAGE_DELAYED;
    data.icon_width = w;
    data.icon_height = h;
    XP_NotifyObservers(observers, IL_NOT_IN_CACHE, &data);
    return NULL;
}

/* ---- characters: one byte each ---- */
int INTL_CharLen(int cs, unsigned char *s) { return *s ? 1 : 0; }
char *INTL_NextChar(int cs, char *s) { return s + 1; }
int INTL_NextCharIdx(int16 cs, unsigned char *s, int pos) { return pos + 1; }
int INTL_PrevCharIdx(int16 cs, unsigned char *s, int pos) { return pos > 0 ? pos - 1 : 0; }
int INTL_NextCharIdxInText(int16 cs, unsigned char *s, int pos) { return pos + 1; }
int INTL_PrevCharIdxInText(int16 cs, unsigned char *s, int pos) { return pos > 0 ? pos - 1 : 0; }
int INTL_NthByteOfChar(int cs, char *s, int pos) { return 0; }
int INTL_IsLeadByte(int cs, unsigned char c) { return 0; }
int INTL_ColumnWidth(int cs, unsigned char *s) { return 1; }
int INTL_CharClass(int cs, unsigned char *s) { return 0; }
int INTL_KinsokuClass(int16 cs, unsigned char *s) { return 0; }
const char *INTL_NonBreakingSpace(uint16 cs) { return "\240"; }
XP_Bool INTL_MatchOneChar(int16 cs, unsigned char *a, unsigned char *b, int *len)
{ *len = 1; return *a == *b; }
XP_Bool INTL_MatchOneCaseChar(int16 cs, unsigned char *a, unsigned char *b, int *len)
{ *len = 1; return tolower(*a) == tolower(*b); }
int16 INTL_DefaultDocCharSetID(iDocumentContext cx) { return CS_LATIN1; }
int16 INTL_DefaultTextAttributeCharSetID(iDocumentContext cx) { return CS_LATIN1; }
INTL_CharSetInfo LO_GetDocumentCharacterSetInfo(iDocumentContext cx)
{ return ((MWContext *)cx)->INTL_CSIInfo; }
int16 INTL_GetCSIWinCSID(INTL_CharSetInfo c) { return CS_LATIN1; }
int16 INTL_GetCSIDocCSID(INTL_CharSetInfo c) { return CS_LATIN1; }

void INTL_UnicodeToStr(INTL_Encoding_ID enc, INTL_Unicode *u, uint32 n,
    unsigned char *out, uint32 size)
{
    if (!size) return;
    while (n-- && --size) { *out++ = *u < 256 ? *u : '?'; u++; }
    *out = 0;
}

/* Submitting a form gives up without one, though INTL_GetCharCodeConverter then
   says that there is nothing to convert. */
CCCDataObject INTL_CreateCharCodeConverter(void) { static char none; return (CCCDataObject)&none; }

char *XP_GetString(int id)
{
    static char buf[32];
    sprintf(buf, "[message %d]", id);
    return buf;
}

MWContext *XP_GetNonGridContext(MWContext *cx)
{
    while (cx && cx->is_grid_cell) cx = cx->grid_parent;
    return cx;
}

void XP_Trace(const char *fmt, ...)
{
    va_list ap;
    if (!host_trace) return;
    va_start(ap, fmt); vfprintf(stderr, fmt, ap); va_end(ap);
    fputc('\n', stderr);
}

PRTime PR_Now(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (PRTime)tv.tv_sec * 1000000 + tv.tv_usec;
}

/* One thread, so monitors have nothing to guard. */
PRMonitor *PR_NewNamedMonitor(const char *name) { static char m; return (PRMonitor *)&m; }
PRThread *PR_GetCurrentThread(void) { static char t; return (PRThread *)&t; }

/* ---- preferences: 1998 defaults for the ones layout reads ---- */
int PREF_GetBoolPref(const char *name, XP_Bool *val)
{
    if (!strcmp(name, "browser.enable_style_sheets") ||
	!strcmp(name, "browser.underline_anchors") ||
	!strcmp(name, "general.always_load_images"))
	*val = TRUE;
    else
	*val = FALSE;
    return 0;
}
int PREF_GetIntPref(const char *name, int32 *val)
{
    if (!strcmp(name, "browser.use_document_fonts")) { *val = 1; return 0; }
    return -1;
}
int PREF_GetCharPref(const char *name, char *buf, int *len) { return -1; }

/* ---- things that are data, not functions ---- */
void *WF_fbu;				/* no downloadable fonts */
char js_content_type[] = "application/x-javascript";
char js_language_name[] = "JavaScript";

/* Error and message numbers, normally made from allxpstr.h. */
int MK_OUT_OF_MEMORY = -207;
int LAY_PAGEINFO_NOINFO, LAY_PAGEINFO_ACTIONURL, LAY_PAGEINFO_BACKGROUND_IMAGE,
    LAY_PAGEINFO_EMBED, LAY_PAGEINFO_ENCODING, LAY_PAGEINFO_FRAME,
    LAY_PAGEINFO_IMAGE, LAY_PAGEINFO_LAYER, LAY_PAGEINFO_METHOD;

/* ---- the parts of libnet that mkparse.c itself leans on ---- */
int NET_URL_Type(const char *url)
{
    static const struct { const char *prefix; int type; } t[] = {
	{ "http:", HTTP_TYPE_URL }, { "https:", SECURE_HTTP_TYPE_URL },
	{ "file:", FILE_TYPE_URL }, { "ftp:", FTP_TYPE_URL },
	{ "gopher:", GOPHER_TYPE_URL }, { "mailto:", MAILTO_TYPE_URL },
	{ "news:", NEWS_TYPE_URL }, { "about:", ABOUT_TYPE_URL },
	{ "javascript:", MOCHA_TYPE_URL }, { "mocha:", MOCHA_TYPE_URL },
	{ "view-source:", VIEW_SOURCE_TYPE_URL } };
    size_t i;

    for (i = 0; url && i < sizeof t / sizeof *t; i++)
	if (!strncasecmp(url, t[i].prefix, strlen(t[i].prefix)))
	    return t[i].type;
    return 0;
}
XP_Bool NET_IsURLSecure(char *url) { return NET_URL_Type(url) == SECURE_HTTP_TYPE_URL; }
char *NET_EscapeHTML(const char *s) { return strdup(s); }
void _MK_TraceMsg(char *fmt, ...) { }

/* <KEYGEN>: no key sizes on offer.  Layout walks the list without a check. */
char **SECNAV_GetKeyChoiceList(char *type, char *params) { static char *none[1]; return none; }
