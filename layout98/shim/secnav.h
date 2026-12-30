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
