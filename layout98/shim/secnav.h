/* Security was stripped from the 1998 release; layout only needs these. */
#ifndef secnav_h
#define secnav_h
#include "prtypes.h"
#include "structs.h"
#include "lo_ele.h"
extern char **SECNAV_GetKeyChoiceList(char *type, char *params);
extern PRBool SECNAV_GenKeyFromChoice(void *proto_win, LO_Element *form, char *choice,
    char *challenge, char *type, char *pqg, char **value, PRBool *done);
extern PRBool SECNAV_SecurityDialog(MWContext *context, int state);
extern char *SECNAV_GetPolicyNameString(void);
#endif
