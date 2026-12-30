/*
 * The contents of this file are subject to the Netscape Public License
 * Version 1.0 (the "License"); you may not use this file except in
 * compliance with the License. You may obtain a copy of the License at
 * http://www.mozilla.org/NPL/
 *
 * Software distributed under the License is distributed on an "AS IS"
 * basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the
 * License for the specific language governing rights and limitations
 * under the License.
 *
 * The Original Code is Mozilla Communicator client code, released March
 * 31, 1998.
 *
 * The Initial Developer of the Original Code is Netscape Communications
 * Corporation. Portions created by Netscape are Copyright (C) 1998
 * Netscape Communications Corporation. All Rights Reserved.
 *
 * Contributor(s): jmcd.
 */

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
URL_Struct *NET_HoldURLStruct(URL_Struct *u) { if (u) u->ref_count++; return u; }
void NET_FreeURLStruct(URL_Struct *u)
{
    if (!u || --u->ref_count > 0) return;
    free(u->address); free(u->referer); free(u->window_target);
    free(u->post_data); free(u->post_headers); free(u->content_type);
    free(u->wysiwyg_url); free(u->origin_url);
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

/* -1: never visited. */
int GH_CheckGlobalHistory(char *url) { return -1; }

/*
 * ---- characters: one byte each ----
 * What each byte stands for is a Charset.  The usual one is Windows' version of
 * Latin-1, which pages that said Latin-1 used; web_charset makes others.  A page in
 * a character set of more than one byte must be converted before it gets here.
 *
 * Frames can differ, and text goes between them, so a Charset has a number to put
 * where Netscape had its csid.  Those are numbers of character sets that have one
 * byte per character, and not Latin-1's, which scripts would get unconverted.
 */
#define ROW(n) n, n + 1, n + 2, n + 3, n + 4, n + 5, n + 6, n + 7
static Charset usual = { NULL, CS_CP_1250, {
    ROW(0x00), ROW(0x08), ROW(0x10), ROW(0x18), ROW(0x20), ROW(0x28), ROW(0x30), ROW(0x38),
    ROW(0x40), ROW(0x48), ROW(0x50), ROW(0x58), ROW(0x60), ROW(0x68), ROW(0x70), ROW(0x78),
    0x20AC, 0x81, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D, 0x017D, 0x8F,
    0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D, 0x017E, 0x0178,
    ROW(0xA0), ROW(0xA8), ROW(0xB0), ROW(0xB8), ROW(0xC0), ROW(0xC8), ROW(0xD0), ROW(0xD8),
    ROW(0xE0), ROW(0xE8), ROW(0xF0), ROW(0xF8)
} };

Charset *host_charset(const unsigned short *unicode)
{
    Charset *c, *last = NULL;

    if (!unicode) return &usual;
    for (c = &usual; c; c = c->next) {
	if (!memcmp(c->unicode, unicode, sizeof c->unicode)) return c;
	last = c;
    }
    if (last->id == CS_UNKNOWN - 1 || !(c = calloc(1, sizeof *c))) return &usual;
    c->id = last == &usual ? 128 : last->id + 1;
    memcpy(c->unicode, unicode, sizeof c->unicode);
    return last->next = c;
}

Charset *charset_by_id(int id)
{
    Charset *c;

    for (c = &usual; c && c->id != id; c = c->next) ;
    return c ? c : &usual;
}

static int byte_for(int id, INTL_Unicode u)
{
    const unsigned short *unicode = charset_by_id(id)->unicode;
    int c;

    if (u < 0x80 && unicode[u] == u) return u;
    for (c = 0; c < 256; c++) if (unicode[c] == u) return c;
    return u == 0xA0 ? ' ' : '?';
}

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
const char *INTL_NonBreakingSpace(uint16 cs) 
{
    static char s[2];
    s[0] = byte_for(cs, 0xA0);
    return s;
}
XP_Bool INTL_MatchOneChar(int16 cs, unsigned char *a, unsigned char *b, int *len)
{ *len = 1; return *a == *b; }
XP_Bool INTL_MatchOneCaseChar(int16 cs, unsigned char *a, unsigned char *b, int *len)
{ *len = 1; return tolower(*a) == tolower(*b); }
int16 INTL_DefaultDocCharSetID(iDocumentContext cx) { return CS_LATIN1; }
int16 INTL_DefaultTextAttributeCharSetID(iDocumentContext cx) { return PANE((MWContext *)cx)->charset->id; }
INTL_CharSetInfo LO_GetDocumentCharacterSetInfo(iDocumentContext cx)
{ return ((MWContext *)cx)->INTL_CSIInfo; }
int16 INTL_GetCSIWinCSID(INTL_CharSetInfo c) { return c ? ((Charset *)c)->id : usual.id; }
int16 INTL_GetCSIDocCSID(INTL_CharSetInfo c) { return CS_LATIN1; }

void INTL_UnicodeToStr(INTL_Encoding_ID enc, INTL_Unicode *u, uint32 n,
    unsigned char *out, uint32 size)
{
    if (!size) return;
    while (n-- && --size) { *out++ = byte_for(enc, *u++); }
    *out = 0;
}

/* Submitting a form gives up without one, though INTL_GetCharCodeConverter then
   says that there is nothing to convert. */
CCCDataObject INTL_CreateCharCodeConverter(void) { static char none; return (CCCDataObject)&none; }

/* Error and message numbers, normally made from allxpstr.h. */
int MK_OUT_OF_MEMORY = -207, MK_UNABLE_TO_LOCATE_FILE = -215,
    XP_MSG_IMAGE_PIXELS = 1, XP_MSG_IMAGE_NOT_FOUND, XP_MSG_COMPRESS_REMOVE,
    XP_MSG_JS_CLOSE_WINDOW, XP_MSG_JS_CLOSE_WINDOW_NAME;
int LAY_PAGEINFO_NOINFO, LAY_PAGEINFO_ACTIONURL, LAY_PAGEINFO_BACKGROUND_IMAGE,
    LAY_PAGEINFO_EMBED, LAY_PAGEINFO_ENCODING, LAY_PAGEINFO_FRAME,
    LAY_PAGEINFO_IMAGE, LAY_PAGEINFO_LAYER, LAY_PAGEINFO_METHOD;

char *XP_GetString(int id)
{
    static char buf[32];

    if (id == XP_MSG_IMAGE_PIXELS) return "%s image %dx%d pixels";
    sprintf(buf, "[message %d]", id);
    return buf;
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

/* ---- preferences: 1998 defaults for the ones layout reads ---- */
int PREF_GetBoolPref(const char *name, XP_Bool *val)
{
    if (!strcmp(name, "javascript.enabled") ||
	!strcmp(name, "browser.enable_style_sheets") ||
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

/* ---- the parts of libnet that mkparse.c itself leans on ---- */
int NET_URL_Type(const char *url)
{
    static const struct { const char *prefix; int type; } t[] = {
	{ "http:", HTTP_TYPE_URL }, { "https:", SECURE_HTTP_TYPE_URL },
	{ "file:", FILE_TYPE_URL }, { "ftp:", FTP_TYPE_URL },
	{ "gopher:", GOPHER_TYPE_URL }, { "mailto:", MAILTO_TYPE_URL },
	{ "news:", NEWS_TYPE_URL }, { "about:", ABOUT_TYPE_URL },
	{ "javascript:", MOCHA_TYPE_URL }, { "mocha:", MOCHA_TYPE_URL },
	{ "wysiwyg:", WYSIWYG_TYPE_URL },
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
