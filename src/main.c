#include "krnl_usbd.h"
#include "bt360_log.h"
#include "bt360_remap.h"
#include "bt360_xinput.h"
#include "bt360_audio.h"
#include "bt360_host.h"
#include "hci_transport_xb360.h"
#include "btstack_port_xb360.h"

#define BT360_VERSION_STR "3.0.0-custom-offline"

static volatile BOOL g_workerRunning    = FALSE;
static volatile BOOL g_workerEventReady = FALSE;
__declspec(align(16)) static BYTE g_workerWakeEvent[32];

VOID BtWorker_Wake(VOID) {
    if (g_workerEventReady) {
        KeSetEvent(g_workerWakeEvent, 0, FALSE);
    }
}

static VOID BtWorkerThread(PVOID Param) {
    LARGE_INTEGER_K waitFallback;
    DWORD           lastLogFlushTick = 0;
    BOOL            wasStreaming     = FALSE;
    (void)Param;

    /* Auto-reset SynchronizationEvent (Type = 1) -> sub-0.2 ms event-driven wakeup from USB/MEC/IPC! */
    memset(g_workerWakeEvent, 0, sizeof(g_workerWakeEvent));
    KeInitializeEvent(g_workerWakeEvent, 1u, FALSE);
    g_workerEventReady = TRUE;

    /* 10 ms fallback timeout when idle; instant (<0.2 ms) wakeup via BtWorker_Wake() on any packet/audio frame */
    waitFallback.QuadPart = -100000LL;

    BtLog_Init();
    BtLog_Printf("============================================================");
    BtLog_Printf("BT360 System Plugin v%s iniciado", BT360_VERSION_STR);
    if (XboxKrnlVersion != NULL) {
        BtLog_Printf("Kernel Xbox 360: %u.%u.%u.%u",
                     (unsigned)XboxKrnlVersion->Major,
                     (unsigned)XboxKrnlVersion->Minor,
                     (unsigned)XboxKrnlVersion->Build,
                     (unsigned)XboxKrnlVersion->Qfe);
    }
    BtLog_Printf("Arquitectura: BTstack event-driven (Classic HID + BLE HOGP + BAS + A2DP/AVRCP) | Cero CRT en DISPATCH_LEVEL.");

    /* Apply UsbdSecPatch & register USB driver immediately (before bootWait) without resetting USB/Wi-Fi */
    BtRemap_Init();
    BtUsb_RegisterDriver();

    /* Wait briefly for XAM to finish boot initialization before installing XInput/XAM hooks */
    {
        LARGE_INTEGER_K bootWait;
        bootWait.QuadPart = -15000000LL; /* 1.5 s */
        KeDelayExecutionThread(0, FALSE, &bootWait);
    }

    BtXInput_Init();
    BtHost_Init();
    BtLog_FlushToDisk();

    while (g_workerRunning) {
        DWORD now = GetTickCount();
        BOOL  streaming;

        BtUsb_PollPassive();
        BtPort_RunLoopTick();
        BtHost_TickPassive();

        /*
         * NEVER flush bt360.log to SATA HDD while actively streaming A2DP audio (avoids 300ms stalls!).
         * Flush cleanly when idle/connecting (every 1500 ms) and immediately when streaming stops.
         */
        streaming = (BtAudio_GetState() == BT360_AUDIO_STATE_STREAMING) ? TRUE : FALSE;
        if (!streaming) {
            if (wasStreaming || (now - lastLogFlushTick) >= 1500u) {
                lastLogFlushTick = now;
                BtLog_FlushToDisk();
            }
        }
        wasStreaming = streaming;

        KeWaitForSingleObject(g_workerWakeEvent, 0u, 0u, FALSE, &waitFallback);
    }
}

BOOL APIENTRY DllMain(HANDLE hModule, DWORD dwReason, LPVOID lpReserved) {
    HANDLE   hThread = NULL;
    ULONG    tid     = 0;
    NTSTATUS st;

    (void)hModule;
    (void)lpReserved;

    if (dwReason == DLL_PROCESS_ATTACH) {
        g_workerRunning = TRUE;

        /*
         * Persistent system thread (survives title switches) pinned to Core 2 (HW Thread 4),
         * keeping Core 0 completely free for games and emulators. 48 KB stack for BTstack.
         */
        st = ExCreateThread(
            &hThread,
            0xC000u, /* 48 KB stack */
            &tid,
            XapiThreadStartup,
            BtWorkerThread,
            NULL,
            EX_CREATE_FLAG_SUSPENDED | EX_CREATE_FLAG_SYSTEM
        );

        if (NT_SUCCESS(st) && hThread != NULL) {
            XSetThreadProcessor(hThread, 4);
            SetThreadPriority(hThread, THREAD_PRIORITY_HIGHEST);
            ResumeThread(hThread);
            NtClose(hThread);
        } else {
            g_workerRunning = FALSE;
            return FALSE;
        }
    }

    return TRUE;
}
