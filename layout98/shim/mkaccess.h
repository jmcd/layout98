#ifndef shim_mkaccess_h
#define shim_mkaccess_h
/* The part of lib/libnet/mkaccess.h that scripts use. */
#include "net.h"
extern char *NET_GetCookie(MWContext *context, char *address);
extern void NET_SetCookieString(MWContext *context, char *url, char *cookie);
#endif
