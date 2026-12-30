#ifndef shim_mkcache_h
#define shim_mkcache_h
/* The real one brings in the cache's database.  There is no cache. */
#include "net.h"
extern int NET_FindURLInCache(URL_Struct *url, MWContext *cx);
#endif
