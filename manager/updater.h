#ifndef BLUE360_UPDATER_H
#define BLUE360_UPDATER_H

#include <xtl.h>

/* Installed version. tools/sign_release.py refuses to publish a version that is not greater. */
#define BLUE360_VERSION "3.2.1"

typedef enum _UPD_STATE {
    UPD_IDLE = 0,
    UPD_CHECKING,
    UPD_UP_TO_DATE,   /* or no internet: silent */
    UPD_AVAILABLE,    /* signed manifest verified, newer version */
    UPD_DOWNLOADING,
    UPD_DONE,         /* files replaced: console restart needed */
    UPD_FAILED,       /* install failed */
    UPD_CHECK_FAILED  /* could not reach GitHub or bad manifest: see Upd_Error() and Hdd1:\blue360_update.log */
} UPD_STATE;

VOID        Upd_StartCheck(VOID);      /* background: fetch + verify the signed manifest; restartable once finished */
VOID        Upd_StartInstall(VOID);    /* background: download, verify SHA-256, replace bt360.xex and default.xex */
UPD_STATE   Upd_GetState(VOID);
int         Upd_GetProgress(VOID);     /* 0..100 while downloading */
const char* Upd_NewVersion(VOID);
const char* Upd_Notes(VOID);           /* lines separated by '\n' */
const char* Upd_Error(VOID);           /* short technical reason when UPD_FAILED */

#endif /* BLUE360_UPDATER_H */
