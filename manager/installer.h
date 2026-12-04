#ifndef BLUE360_INSTALLER_H
#define BLUE360_INSTALLER_H

#include <xtl.h>

/* Self-install: copy the plugin shipped next to the app (game:\bt360.xex) to Hdd1:\bt360.xex
 * and register it in DashLaunch's Hdd1:\launch.ini (backup in launch.ini.bak). */
typedef enum _INST_RESULT {
    INST_OK = 0,
    INST_NO_LAUNCHINI,   /* no DashLaunch launch.ini found */
    INST_NO_SLOT,        /* plugin1..plugin5 all taken */
    INST_WRITE_FAIL,     /* could not read the bundled plugin or write the HDD */
    INST_SELFTEST_FAIL   /* launch.ini editor failed its own check: nothing touched */
} INST_RESULT;

BOOL        Inst_PluginBundled(VOID);
BOOL        Inst_LaunchIniExists(VOID);
INST_RESULT Inst_Install(int* outDisabled); /* outDisabled: UsbdSecPatch/hiddriver360 lines turned off */
VOID        Inst_Reboot(VOID);              /* full console restart (files written by Inst_Install are already flushed) */

#endif /* BLUE360_INSTALLER_H */
