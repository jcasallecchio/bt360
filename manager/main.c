#include <xtl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "ui_d3d9.h"
#include "ui_sfx.h"
#include "lang.h"
#include "updater.h"
#include "installer.h"
#include "../src/bt360_ipc.h"

/* Kernel dynamic resolver exports (xboxkrnl.lib) */
typedef long NTSTATUS_M;
#define NT_OK(s) (((NTSTATUS_M)(s)) >= 0)
extern NTSTATUS_M XexGetModuleHandle(const char* ModuleName, PHANDLE ModuleHandle);
extern NTSTATUS_M XexGetProcedureAddress(HANDLE ModuleHandle, ULONG Ordinal, PVOID* Address);

/* Dynamic IPC function pointer table (resolved at runtime from bt360.xex @1..@24) */
typedef BOOL  (*PFN_GET_STATUS)(BT360_IPC_STATUS*);
typedef BOOL  (*PFN_START_SCAN)(DWORD);
typedef BOOL  (*PFN_STOP_SCAN)(VOID);
typedef BOOL  (*PFN_GET_DEVICES)(BT360_IPC_DEVICE*, DWORD, DWORD*);
typedef BOOL  (*PFN_CONNECT_DEV)(const BYTE[6], BYTE);
typedef BOOL  (*PFN_DISCONNECT_DEV)(const BYTE[6]);
typedef BOOL  (*PFN_FORGET_DEV)(const BYTE[6]);
typedef DWORD (*PFN_GET_VOLUME)(VOID);
typedef BOOL  (*PFN_SET_VOLUME)(DWORD);
typedef BOOL  (*PFN_GET_PORTS)(BT360_IPC_PORT_INFO[4]);
typedef BOOL  (*PFN_TEST_RUMBLE)(DWORD, BYTE, BYTE, DWORD);
typedef BOOL  (*PFN_GET_REMAP)(const BYTE[6], BT360_REMAP_PROFILE*);
typedef BOOL  (*PFN_SET_REMAP)(const BT360_REMAP_PROFILE*);
typedef BOOL  (*PFN_RESET_REMAP)(const BYTE[6]);
typedef BOOL  (*PFN_APPLY_PRESET)(const BYTE[6], BYTE, DWORD);
typedef BOOL  (*PFN_SET_BYPASS)(BOOL);
typedef BOOL  (*PFN_GET_RAW_STATE)(DWORD, XINPUT_GAMEPAD*, XINPUT_GAMEPAD*);
typedef BOOL  (*PFN_GET_AUDIO_STATUS)(BT360_IPC_AUDIO_STATUS*);
typedef BOOL  (*PFN_CONNECT_AUDIO)(const BYTE[6]);
typedef BOOL  (*PFN_DISCONNECT_AUDIO)(VOID);
typedef BOOL  (*PFN_SET_MUTE)(BOOL);
typedef BOOL  (*PFN_SET_CAPTURE)(BOOL);
typedef BOOL  (*PFN_PLAY_TONE)(VOID);

typedef struct _BT360_IPC_API {
    BOOL                 loaded;
    PFN_GET_STATUS       GetStatus;
    PFN_START_SCAN       StartScan;
    PFN_STOP_SCAN        StopScan;
    PFN_GET_DEVICES      GetDiscovered;
    PFN_GET_DEVICES      GetPaired;
    PFN_CONNECT_DEV      ConnectDevice;
    PFN_DISCONNECT_DEV   DisconnectDevice;
    PFN_FORGET_DEV       ForgetDevice;
    PFN_GET_VOLUME       GetVolume;
    PFN_SET_VOLUME       SetVolume;
    PFN_GET_PORTS        GetActivePorts;
    PFN_TEST_RUMBLE      TestRumble;
    PFN_GET_REMAP        GetRemapProfile;
    PFN_SET_REMAP        SetRemapProfile;
    PFN_RESET_REMAP      ResetRemapProfile;
    PFN_APPLY_PRESET     ApplyRemapPreset;
    PFN_SET_BYPASS       SetRemapBypass;
    PFN_GET_RAW_STATE    GetRawPortState;
    PFN_GET_AUDIO_STATUS GetAudioStatus;
    PFN_CONNECT_AUDIO    ConnectAudio;
    PFN_DISCONNECT_AUDIO DisconnectAudio;
    PFN_SET_MUTE         SetMute;
    PFN_SET_CAPTURE      SetAudioCapture;
    PFN_PLAY_TONE        PlayTestTone;
} BT360_IPC_API;

static BT360_IPC_API g_ipc;

/*
 * Authentic Xbox 360 System Settings ("Configuración de Bluetooth") palette.
 * Matched 1:1 to retail Xbox 360 System Settings (Console Settings / Storage Devices / Clock):
 * 3-band silver-grey horizon backdrop, pure white->ivory left panel, matte slate-grey right
 * panel, Xbox Green gradient focus bar (#189900 -> #007600).
 */
typedef struct _X360_THEME {
    DWORD bgTop;
    DWORD bgMid;
    DWORD bgBot;
    DWORD headerText;
    DWORD headerSub;
    DWORD leftTop;
    DWORD leftBot;
    DWORD rightTop;
    DWORD rightBot;
    DWORD ruleCol;
    DWORD rowText;
    DWORD rowSub;
    DWORD focusTop;
    DWORD focusBot;
    DWORD focusText;
    DWORD rightText;
    DWORD rightSub;
    DWORD trackBg;
    DWORD badgeBg;
    DWORD modalBg;
    DWORD modalText;
    DWORD modalSub;
} X360_THEME;

static const X360_THEME g_theme = {
    0xFF484C50u, 0xFFA8ADB0u, 0xFF787D82u,
    0xFFFFFFFFu, 0xFFE6EAEEu,
    0xFFFFFFFFu, 0xFFE2E6E9u,
    0xFF92989Du, 0xFF6B7075u,
    0xFFC4CACDu, 0xFF24292Eu, 0xFF5A636Bu,
    0xFF189900u, 0xFF007600u, 0xFFFFFFFFu,
    0xFFFFFFFFu, 0xFFE8ECF0u,
    0xFF5A6066u, 0xFFDADFE3u,
    0xF8F4F6F8u, 0xFF24292Eu, 0xFF4E565Eu
};

static BOOL g_sfxEnabled = TRUE;
#define T (&g_theme)

#define XCOL_GREEN  0xFF008A00u
#define XCOL_LIME   0xFF5DC21Eu
#define XCOL_RED    0xFFD93838u
#define XCOL_BLUE   0xFF1F7AE0u
#define XCOL_AMBER  0xFFE5A00Du

/* Authentic Xbox 360 System Settings centered geometry on 1280x720 */
#define HEADER_X    110.0f
#define PANEL_X     180.0f
#define PANEL_Y     114.0f
#define PANEL_W     920.0f
#define PANEL_H     486.0f
#define LEFT_W      460.0f
#define RIGHT_X     (PANEL_X + LEFT_W)
#define RIGHT_W     (PANEL_W - LEFT_W)
#define ROW_H       48.0f
#define DEV_ROW_H   88.0f
#define DEV_VIS     5
#define LEGEND_Y    646.0f

typedef enum _BT360_SCREEN {
    SCREEN_ROOT = 0,
    SCREEN_DEVICES,
    SCREEN_AUDIO,
    SCREEN_PADS,
    SCREEN_REMAP,
    SCREEN_TESTER,
    SCREEN_OPTIONS
} BT360_SCREEN;

static VOID play_sfx(UI_SFX_ID id) {
    if (g_sfxEnabled) {
        UiSfx_Play(id);
    }
}

/* Language setting: 0 = automatic (console language), 1 = Español, 2 = English, 3 = Português */
static int g_langSetting = 0;

static VOID lang_apply(VOID) {
    int eff = g_langSetting;
    if (eff < 1 || eff > 3) {
        DWORD xl = XGetLanguage();
        /* XC_LANGUAGE_SPANISH = 5, XC_LANGUAGE_PORTUGUESE = 9; everything else falls back to English */
        eff = (xl == 5u) ? 1 : ((xl == 9u) ? 3 : 2);
    }
    g_lang = eff - 1;
}

/* Headset options (read by bt360.xex): auto-reconnect on/off and the headset tried first at power-on */
static BOOL g_audioAutoReconnect = TRUE;
static BYTE g_prefAudio[6];          /* all zero = automatic (last used) */

/* A title only sees its own game drive: map Hdd1: to the HDD partition so settings and screenshots can be saved. */
typedef struct _MGR_ANSI_STRING { USHORT Length; USHORT MaximumLength; PCHAR Buffer; } MGR_ANSI_STRING;
LONG __stdcall ObCreateSymbolicLink(MGR_ANSI_STRING* link, MGR_ANSI_STRING* device);

static VOID mount_drive(char* linkName, char* devName) {
    MGR_ANSI_STRING l, d;
    l.Buffer = linkName; l.Length = (USHORT)strlen(linkName); l.MaximumLength = (USHORT)(l.Length + 1u);
    d.Buffer = devName;  d.Length = (USHORT)strlen(devName);  d.MaximumLength = (USHORT)(d.Length + 1u);
    ObCreateSymbolicLink(&l, &d); /* already-mounted is fine */
}

static VOID mount_hdd1(VOID) {
    static char linkName[] = "\\??\\Hdd1:";
    static char devName[]  = "\\Device\\Harddisk0\\Partition1";
    mount_drive(linkName, devName);
}

/* Copies Hdd1:\bt360.log to the first USB drive so users can attach it to a GitHub issue.
 * shortcut: only the first USB stick (Mass0), add Mass1/Mass2 if users report a second port not working. */
static BOOL copy_log_to_usb(VOID) {
    static char linkName[] = "\\??\\Usb0:";
    static char devName[]  = "\\Device\\Mass0";
    static BYTE buf[16384];
    FILE*  in;
    FILE*  out;
    size_t n;
    BOOL   ok = TRUE;

    static const char* const files[3] = { "Hdd1:\\launch.ini", "Hdd1:\\bt360.log", "Hdd1:\\blue360_update.log" };
    int k;

    mount_drive(linkName, devName);
    out = fopen("Usb0:\\blue360_registro.txt", "wb");
    if (out == NULL) return FALSE;
    /* Diagnosis header: most "no log" reports are a plugin that never loaded, so say why */
    fprintf(out, "=== Blue360 v%s | plugin cargado: %s | Hdd1:\\bt360.xex: %s | app con plugin: %s\r\n",
            BLUE360_VERSION, g_ipc.loaded ? "SI" : "NO",
            (GetFileAttributesA("Hdd1:\\bt360.xex") != (DWORD)-1) ? "existe" : "NO existe",
            Inst_PluginBundled() ? "si" : "no");
    for (k = 0; k < 3; k++) {
        fprintf(out, "\r\n=== %s\r\n", files[k]);
        in = fopen(files[k], "rb");
        if (in == NULL) {
            fputs("(no existe)\r\n", out);
            continue;
        }
        /* only the newest 512 KB: older sessions make the copy slow and the report huge */
        if (fseek(in, 0, SEEK_END) == 0 && ftell(in) > 524288L) {
            fputs("(... solo los ultimos 512 KB ...)\r\n", out);
            fseek(in, -524288L, SEEK_END);
        } else {
            fseek(in, 0, SEEK_SET);
        }
        while ((n = fread(buf, 1, sizeof(buf), in)) > 0u) {
            if (fwrite(buf, 1, n, out) != n) { ok = FALSE; break; }
        }
        fclose(in);
    }
    if (fclose(out) != 0) ok = FALSE;
    return ok;
}

/* The copy runs on its own thread so the UI keeps drawing: 0 idle, 1 copying, 2 ok, 3 failed */
static volatile LONG g_logCopy = 0;

static DWORD WINAPI log_copy_thread(LPVOID unused) {
    (void)unused;
    InterlockedExchange(&g_logCopy, copy_log_to_usb() ? 2 : 3);
    return 0;
}

static VOID log_copy_start(VOID) {
    HANDLE h;
    if (InterlockedCompareExchange(&g_logCopy, 1, 0) != 0) return; /* already copying */
    h = CreateThread(NULL, 0, log_copy_thread, NULL, 0, NULL);
    if (h == NULL) InterlockedExchange(&g_logCopy, 3);
    else CloseHandle(h);
}

static VOID settings_load(VOID) {
    FILE* fp = fopen("Hdd1:\\bt360_theme.cfg", "rb");
    if (fp != NULL) {
        BYTE   cfg[10];
        size_t n;
        memset(cfg, 0, sizeof(cfg));
        n = fread(cfg, 1, sizeof(cfg), fp);
        fclose(fp);
        if (n >= 1u && cfg[0] <= 3u) g_langSetting = cfg[0];
        if (n >= 2u && cfg[1] <= 1u) g_sfxEnabled = (cfg[1] != 0u) ? TRUE : FALSE;
        /* Older 3-byte files: missing bytes stay zero = auto-reconnect on, automatic headset */
        g_audioAutoReconnect = (n >= 4u && cfg[3] == 1u) ? FALSE : TRUE;
        if (n >= 10u) memcpy(g_prefAudio, &cfg[4], 6u);
    }
}

/* Byte 0 = language setting, 1 = menu sounds, 2 = effective language, 3 = 1 if headset auto-reconnect is off,
 * 4..9 = preferred headset BD_ADDR (all zero = last used). Same layout parsed by src/bt360_lang.c. */
static VOID settings_save(VOID) {
    FILE* fp = fopen("Hdd1:\\bt360_theme.cfg", "wb");
    if (fp != NULL) {
        BYTE cfg[10];
        cfg[0] = (BYTE)g_langSetting;
        cfg[1] = (BYTE)(g_sfxEnabled ? 1 : 0);
        cfg[2] = (BYTE)(g_lang + 1);
        cfg[3] = (BYTE)(g_audioAutoReconnect ? 0 : 1);
        memcpy(&cfg[4], g_prefAudio, 6u);
        fwrite(cfg, 1, sizeof(cfg), fp);
        fclose(fp);
    }
}

static const WORD g_inputMasks[14] = {
    XINPUT_GAMEPAD_DPAD_UP,        XINPUT_GAMEPAD_DPAD_DOWN,
    XINPUT_GAMEPAD_DPAD_LEFT,      XINPUT_GAMEPAD_DPAD_RIGHT,
    XINPUT_GAMEPAD_START,          XINPUT_GAMEPAD_BACK,
    XINPUT_GAMEPAD_LEFT_THUMB,     XINPUT_GAMEPAD_RIGHT_THUMB,
    XINPUT_GAMEPAD_LEFT_SHOULDER,  XINPUT_GAMEPAD_RIGHT_SHOULDER,
    XINPUT_GAMEPAD_A,              XINPUT_GAMEPAD_B,
    XINPUT_GAMEPAD_X,              XINPUT_GAMEPAD_Y
};

#define REMAP_TOTAL_ROWS 23

/* Navigation & screen state */
static BT360_SCREEN           g_screen       = SCREEN_ROOT;
static float                  g_slideAnim    = 0.0f;
static float                  g_volAnim      = 80.0f;
static int                    g_rootSel      = 0;
static int                    g_btSel        = 0;
static int                    g_btScroll     = 0;
static int                    g_audioSel     = 0;
static int                    g_padSel       = 0;
static int                    g_remapPort    = 0;
static int                    g_remapRow     = 0;
static int                    g_remapScroll  = 0;
static int                    g_remapPreset  = 0;
static int                    g_optSel       = 0;

static BOOL                   g_confirmExit   = FALSE;
static BOOL                   g_confirmForget = FALSE;
static BOOL                   g_capturing     = FALSE;
static BOOL                   g_wizardActive  = FALSE;
static int                    g_wizardStep    = 0;
static DWORD                  g_wizardReadyAt = 0;
static DWORD                  g_captureStart  = 0;
static XINPUT_GAMEPAD         g_captureBase;

#define WIZARD_STEPS 14
static const uint8_t g_wizardOrder[WIZARD_STEPS] = {
    BT360_IN_A, BT360_IN_B, BT360_IN_X, BT360_IN_Y,
    BT360_IN_LB, BT360_IN_RB, BT360_IN_LT, BT360_IN_RT,
    BT360_IN_BACK, BT360_IN_START,
    BT360_IN_DPAD_UP, BT360_IN_DPAD_DOWN, BT360_IN_DPAD_LEFT, BT360_IN_DPAD_RIGHT
};
static BT360_REMAP_PROFILE    g_editProf;
static BOOL                   g_editProfLoaded = FALSE;
static DWORD                  g_testerHoldBStart = 0;
static BOOL                   g_blockBAfterTester = FALSE;
static DWORD                  g_frameNum     = 0;

/* Input hold-repeat state */
static WORD                   g_prevLogicDir = 0u;
static WORD                   g_holdDir      = 0u;
static DWORD                  g_holdNextTick = 0u;

static BT360_IPC_STATUS       g_status;
static BT360_IPC_PORT_INFO    g_ports[4];
static BT360_IPC_DEVICE       g_btList[BT360_IPC_MAX_DEVICES * 2u];
static DWORD                  g_btListCount  = 0;
static BT360_IPC_AUDIO_STATUS g_audioStatus;
static XINPUT_GAMEPAD         g_liveRaw;
static XINPUT_GAMEPAD         g_liveMapped;
static BOOL                   g_liveValid    = FALSE;

static char                   g_toastMsg[128];
static DWORD                  g_toastUntil   = 0;

static VOID set_toast(const char* msg) {
    _snprintf_s(g_toastMsg, sizeof(g_toastMsg), _TRUNCATE, "%s", msg ? msg : "");
    g_toastUntil = GetTickCount() + 2600u;
}

static BOOL mgr_contains_ci(const char* hay, const char* needle) {
    size_t i, j;
    if (!hay || !needle || !*needle) return FALSE;
    for (i = 0; hay[i]; i++) {
        for (j = 0; needle[j]; j++) {
            char a = hay[i + j];
            char b = needle[j];
            if (!a) return FALSE;
            if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
            if (a != b) break;
        }
        if (!needle[j]) return TRUE;
    }
    return FALSE;
}

static UINT get_pad_icon(uint8_t padType, const char* name) {
    if (padType == 6u || mgr_contains_ci(name, "Xbox")) return UI_ICON_PAD_XBOX;
    if (padType == 2u || padType == 3u || padType == 5u ||
        mgr_contains_ci(name, "DualSense") || mgr_contains_ci(name, "DualShock") ||
        mgr_contains_ci(name, "PLAYSTATION") || mgr_contains_ci(name, "Wireless Controller")) {
        return UI_ICON_PAD_PS;
    }
    if (padType == 4u || mgr_contains_ci(name, "Switch") ||
        mgr_contains_ci(name, "Joy-Con") || mgr_contains_ci(name, "Pro Control") ||
        mgr_contains_ci(name, "Nintendo")) {
        return UI_ICON_PAD_NINTENDO;
    }
    return UI_ICON_GAMEPAD;
}

static UINT get_audio_icon(const char* name) {
    if (mgr_contains_ci(name, "Buds") || mgr_contains_ci(name, "Pods") ||
        mgr_contains_ci(name, "TWS")  || mgr_contains_ci(name, "Ear")) {
        return UI_ICON_EARBUDS;
    }
    return UI_ICON_HEADPHONES;
}

static const char* audio_state_str(uint8_t st) {
    switch (st) {
        case BT360_AUDIO_STATE_CONNECTING: return L(S_ST_CONNECTING);
        case BT360_AUDIO_STATE_CONNECTED:  return L(S_CONNECTED);
        case BT360_AUDIO_STATE_STREAMING:  return L(S_ST_STREAMING);
        default:                           return L(S_ST_IDLE);
    }
}

static const char* input_name(int idx) {
    return L(S_IN_0 + idx);
}

static const char* target_input_name(uint8_t idx) {
    if (idx == BT360_IN_NONE) return L(S_DISABLED);
    if (idx < BT360_REMAP_INPUT_COUNT) return input_name(idx);
    return L(S_ORIGINAL);
}

/* --- Connection feedback (manager-side only, no IPC changes) --- */
#define CONNECT_TIMEOUT_MS 15000u
#define RESULT_SHOW_MS     5000u
static BOOL  g_connActive   = FALSE;   /* a connection attempt is being tracked */
static BYTE  g_connAddr[6];
static DWORD g_connStart    = 0u;
static BOOL  g_connIsAudio  = FALSE;
static BOOL  g_connSawBusy  = FALSE;   /* audio went through CONNECTING / SWITCHING */
static BOOL  g_connByUser   = FALSE;   /* started from this Manager (background auto-reconnects fail silently) */
static BYTE  g_resAddr[6];
static BOOL  g_resOk        = FALSE;
static DWORD g_resUntil     = 0u;

static const BT360_IPC_DEVICE* find_dev(const BYTE addr[6]) {
    DWORD i;
    for (i = 0; i < g_btListCount; i++) {
        if (memcmp(g_btList[i].bdAddr, addr, 6u) == 0) return &g_btList[i];
    }
    return NULL;
}

static BOOL addr_is_zero(const BYTE addr[6]) {
    int i;
    for (i = 0; i < 6; i++) {
        if (addr[i] != 0u) return FALSE;
    }
    return TRUE;
}

static VOID conn_begin(const BYTE addr[6], BOOL isAudio, BOOL byUser) {
    memcpy(g_connAddr, addr, 6u);
    g_connActive  = TRUE;
    g_connStart   = GetTickCount();
    g_connIsAudio = isAudio;
    g_connSawBusy = FALSE;
    g_connByUser  = byUser;
    g_resUntil    = 0u;
}

static VOID conn_finish(BOOL ok) {
    const BT360_IPC_DEVICE* d = find_dev(g_connAddr);
    char buf[96];
    const char* name = (d != NULL && d->name[0]) ? d->name : NULL;
    if (name == NULL && g_connIsAudio && g_audioStatus.deviceName[0]) name = g_audioStatus.deviceName;
    if (name == NULL) name = L(S_DEVICE);

    memcpy(g_resAddr, g_connAddr, 6u);
    g_resOk      = ok;
    g_resUntil   = GetTickCount() + RESULT_SHOW_MS;
    g_connActive = FALSE;

    if (!ok && !g_connByUser) {
        g_resUntil = 0u; /* plugin retry that gave up: no toast, sound or "no response" row */
        return;
    }
    if (ok) {
        _snprintf_s(buf, sizeof(buf), _TRUNCATE, L(S_CONN_OK_FMT), name);
        set_toast(buf);
        play_sfx(SFX_CONFIRM);
    } else {
        set_toast(L(S_CONN_FAIL));
        play_sfx(SFX_ERROR);
    }
}

/* Called after every IPC poll: detects success/failure and plugin-initiated connections */
static VOID conn_update(VOID) {
    DWORD now = GetTickCount();
    BOOL audioBusy = (g_audioStatus.state == BT360_AUDIO_STATE_CONNECTING ||
                      (g_audioStatus.audioFlags & BT360_AFLAG_SWITCHING) != 0u);
    BOOL audioMatch = (memcmp(g_audioStatus.bdAddr, g_connAddr, 6u) == 0);

    if (!g_connActive) {
        /* Plugin-initiated (auto-reconnect / Guide switch): follow it on the matching row */
        if (audioBusy && !addr_is_zero(g_audioStatus.bdAddr) && now >= g_resUntil) {
            conn_begin(g_audioStatus.bdAddr, TRUE, FALSE);
            g_connSawBusy = TRUE;
        }
        return;
    }

    if (g_connIsAudio) {
        if (audioMatch && audioBusy) g_connSawBusy = TRUE;
        if (audioMatch && g_audioStatus.state >= BT360_AUDIO_STATE_CONNECTED &&
            (g_audioStatus.audioFlags & BT360_AFLAG_SWITCHING) == 0u) {
            conn_finish(TRUE);
            return;
        }
        if (g_connSawBusy && g_audioStatus.state == BT360_AUDIO_STATE_IDLE) {
            conn_finish(FALSE);
            return;
        }
    } else {
        const BT360_IPC_DEVICE* d = find_dev(g_connAddr);
        if (d != NULL && d->isConnected) {
            conn_finish(TRUE);
            return;
        }
    }
    if ((now - g_connStart) >= CONNECT_TIMEOUT_MS) conn_finish(FALSE);
}

/* Three pulsing dots used as an "in progress" indicator */
static VOID draw_busy_dots(float x, float y, DWORD rgb) {
    int i;
    for (i = 0; i < 3; i++) {
        DWORD ph = (g_frameNum + (DWORD)(i * 10)) % 30u;
        DWORD a = (ph < 15u) ? (0x50u + ph * 10u) : (0x50u + (30u - ph) * 10u);
        Ui_FillRect(x + (float)i * 11.0f, y, 7.0f, 7.0f, (a << 24) | (rgb & 0x00FFFFFFu));
    }
}

static BOOL resolve_ipc(VOID) {
    HANDLE hMod = NULL;
    memset(&g_ipc, 0, sizeof(g_ipc));

    if (!NT_OK(XexGetModuleHandle("bt360.xex", &hMod)) || hMod == NULL) {
        return FALSE;
    }

    XexGetProcedureAddress(hMod, BT360_ORD_GET_STATUS,          (PVOID*)&g_ipc.GetStatus);
    XexGetProcedureAddress(hMod, BT360_ORD_START_SCAN,          (PVOID*)&g_ipc.StartScan);
    XexGetProcedureAddress(hMod, BT360_ORD_STOP_SCAN,           (PVOID*)&g_ipc.StopScan);
    XexGetProcedureAddress(hMod, BT360_ORD_GET_DISCOVERED,      (PVOID*)&g_ipc.GetDiscovered);
    XexGetProcedureAddress(hMod, BT360_ORD_GET_PAIRED,          (PVOID*)&g_ipc.GetPaired);
    XexGetProcedureAddress(hMod, BT360_ORD_CONNECT_DEVICE,      (PVOID*)&g_ipc.ConnectDevice);
    XexGetProcedureAddress(hMod, BT360_ORD_DISCONNECT_DEVICE,   (PVOID*)&g_ipc.DisconnectDevice);
    XexGetProcedureAddress(hMod, BT360_ORD_FORGET_DEVICE,       (PVOID*)&g_ipc.ForgetDevice);
    XexGetProcedureAddress(hMod, BT360_ORD_GET_VOLUME,          (PVOID*)&g_ipc.GetVolume);
    XexGetProcedureAddress(hMod, BT360_ORD_SET_VOLUME,          (PVOID*)&g_ipc.SetVolume);
    XexGetProcedureAddress(hMod, BT360_ORD_GET_ACTIVE_PORTS,    (PVOID*)&g_ipc.GetActivePorts);
    XexGetProcedureAddress(hMod, BT360_ORD_TEST_RUMBLE,         (PVOID*)&g_ipc.TestRumble);
    XexGetProcedureAddress(hMod, BT360_ORD_GET_REMAP_PROFILE,   (PVOID*)&g_ipc.GetRemapProfile);
    XexGetProcedureAddress(hMod, BT360_ORD_SET_REMAP_PROFILE,   (PVOID*)&g_ipc.SetRemapProfile);
    XexGetProcedureAddress(hMod, BT360_ORD_RESET_REMAP_PROFILE, (PVOID*)&g_ipc.ResetRemapProfile);
    XexGetProcedureAddress(hMod, BT360_ORD_APPLY_REMAP_PRESET,  (PVOID*)&g_ipc.ApplyRemapPreset);
    XexGetProcedureAddress(hMod, BT360_ORD_SET_REMAP_BYPASS,    (PVOID*)&g_ipc.SetRemapBypass);
    XexGetProcedureAddress(hMod, BT360_ORD_GET_RAW_PORT_STATE,  (PVOID*)&g_ipc.GetRawPortState);
    XexGetProcedureAddress(hMod, BT360_ORD_GET_AUDIO_STATUS,    (PVOID*)&g_ipc.GetAudioStatus);
    XexGetProcedureAddress(hMod, BT360_ORD_CONNECT_AUDIO,       (PVOID*)&g_ipc.ConnectAudio);
    XexGetProcedureAddress(hMod, BT360_ORD_DISCONNECT_AUDIO,    (PVOID*)&g_ipc.DisconnectAudio);
    XexGetProcedureAddress(hMod, BT360_ORD_SET_MUTE,            (PVOID*)&g_ipc.SetMute);
    XexGetProcedureAddress(hMod, BT360_ORD_SET_AUDIO_CAPTURE,   (PVOID*)&g_ipc.SetAudioCapture);
    XexGetProcedureAddress(hMod, BT360_ORD_PLAY_TEST_TONE,      (PVOID*)&g_ipc.PlayTestTone);

    g_ipc.loaded = (g_ipc.GetStatus != NULL) ? TRUE : FALSE;
    return g_ipc.loaded;
}

static VOID reload_edit_profile(VOID) {
    uint8_t i;
    memset(&g_editProf, 0, sizeof(g_editProf));
    for (i = 0; i < BT360_REMAP_INPUT_COUNT; i++) g_editProf.btnMap[i] = i;
    g_editProfLoaded = FALSE;

    if (g_ipc.loaded && g_ipc.GetRemapProfile != NULL && g_ports[g_remapPort].active) {
        if (g_ipc.GetRemapProfile(g_ports[g_remapPort].deviceId, &g_editProf)) {
            g_editProf.isUsb = g_ports[g_remapPort].isUsb;
            memcpy(g_editProf.deviceId, g_ports[g_remapPort].deviceId, 6u);
            g_editProfLoaded = TRUE;
        }
    }
}

static VOID poll_ipc_data(VOID) {
    BT360_IPC_DEVICE disc[BT360_IPC_MAX_DEVICES];
    BT360_IPC_DEVICE paired[BT360_IPC_MAX_DEVICES];
    DWORD dCnt = 0, pCnt = 0, i, j;

    if (!g_ipc.loaded) {
        resolve_ipc();
        if (!g_ipc.loaded) return;
    }

    if (g_ipc.GetStatus)      g_ipc.GetStatus(&g_status);
    if (g_ipc.GetActivePorts) g_ipc.GetActivePorts(g_ports);
    if (g_ipc.GetAudioStatus) g_ipc.GetAudioStatus(&g_audioStatus);

    g_btListCount = 0;
    if (g_ipc.GetPaired && g_ipc.GetPaired(paired, BT360_IPC_MAX_DEVICES, &pCnt)) {
        for (i = 0; i < pCnt && g_btListCount < (BT360_IPC_MAX_DEVICES * 2u); i++) {
            g_btList[g_btListCount++] = paired[i];
        }
    }
    if (g_ipc.GetDiscovered && g_ipc.GetDiscovered(disc, BT360_IPC_MAX_DEVICES, &dCnt)) {
        for (i = 0; i < dCnt && g_btListCount < (BT360_IPC_MAX_DEVICES * 2u); i++) {
            BOOL dup = FALSE;
            for (j = 0; j < g_btListCount; j++) {
                if (memcmp(g_btList[j].bdAddr, disc[i].bdAddr, 6u) == 0) {
                    if (disc[i].rssi != 0 && disc[i].rssi != -127) g_btList[j].rssi = disc[i].rssi;
                    if (disc[i].deviceClass == BT360_DEV_CLASS_AUDIO) g_btList[j].deviceClass = BT360_DEV_CLASS_AUDIO;
                    if (g_btList[j].name[0] == '\0' && disc[i].name[0] != '\0') {
                        memcpy(g_btList[j].name, disc[i].name, BT360_IPC_NAME_LEN);
                    }
                    if (disc[i].isConnected) g_btList[j].isConnected = 1u;
                    if (disc[i].reserved[0] != 0u && disc[i].reserved[0] != 0xFFu) {
                        g_btList[j].reserved[0] = disc[i].reserved[0];
                    }
                    dup = TRUE;
                    break;
                }
            }
            if (!dup) g_btList[g_btListCount++] = disc[i];
        }
    }

    if (g_btListCount == 0u) {
        g_btSel = 0;
        g_btScroll = 0;
    } else {
        if (g_btSel >= (int)g_btListCount) g_btSel = (int)g_btListCount - 1;
        if (g_btSel < 0) g_btSel = 0;
        if (g_btSel < g_btScroll) g_btScroll = g_btSel;
        if (g_btSel >= g_btScroll + DEV_VIS) g_btScroll = g_btSel - (DEV_VIS - 1);
    }

    if ((g_screen == SCREEN_REMAP || g_screen == SCREEN_TESTER) && !g_editProfLoaded && g_ports[g_remapPort].active) {
        reload_edit_profile();
    }
}

static int detect_pressed_input(const XINPUT_GAMEPAD* cur, const XINPUT_GAMEPAD* base) {
    int i;
    WORD newlyPressed = (WORD)(cur->wButtons & (~base->wButtons));
    if ((newlyPressed & BT360_XINPUT_GUIDE_BIT) != 0u) return BT360_IN_GUIDE;
    for (i = 0; i < 14; i++) {
        if ((newlyPressed & g_inputMasks[i]) != 0u) return i;
    }
    if (cur->bLeftTrigger >= 140u && base->bLeftTrigger < 100u)  return BT360_IN_LT;
    if (cur->bRightTrigger >= 140u && base->bRightTrigger < 100u) return BT360_IN_RT;
    return -1;
}

/* --- Authentic SystemScene.xur Reusable Primitives --- */
typedef enum _LEG_KIND { LEG_A = 0, LEG_B, LEG_X, LEG_Y, LEG_PILL } LEG_KIND;
typedef struct _LEGEND_ITEM {
    LEG_KIND    kind;
    const char* key;
    const char* label;
} LEGEND_ITEM;

static VOID draw_system_shell(const char* breadcrumb) {
    /* Authentic Xbox 360 3-band studio silver-grey horizon backdrop */
    Ui_FillGradRect(0.0f,   0.0f, UI_VIRTUAL_W, 220.0f, T->bgTop, 0xFF7E8388u);
    Ui_FillGradRect(0.0f, 220.0f, UI_VIRTUAL_W, 220.0f, 0xFF7E8388u, T->bgMid);
    Ui_FillGradRect(0.0f, 440.0f, UI_VIRTUAL_W, 280.0f, T->bgMid, T->bgBot);

    /* Clean Segoe UI Semilight 28px header (matches Console Settings / Storage Devices / Clock) */
    Ui_DrawText(UI_FONT_PIVOT, HEADER_X + 1.0f, 49.0f, 0x66000000u, breadcrumb);
    Ui_DrawText(UI_FONT_PIVOT, HEADER_X,        48.0f, T->headerText, breadcrumb);

    /* Subtle live status on far right of header */
    {
        float rx = PANEL_X + PANEL_W;
        char sbuf[80];
        sbuf[0] = '\0';
        if (g_connActive) {
            const BT360_IPC_DEVICE* d = find_dev(g_connAddr);
            const char* nm = (d != NULL && d->name[0]) ? d->name
                           : (g_audioStatus.deviceName[0] ? g_audioStatus.deviceName : L(S_DEVICE));
            if ((g_audioStatus.audioFlags & BT360_AFLAG_SWITCHING) != 0u) {
                _snprintf_s(sbuf, sizeof(sbuf), _TRUNCATE, "%s", L(S_HDR_SWITCHING));
            } else {
                _snprintf_s(sbuf, sizeof(sbuf), _TRUNCATE, L(S_HDR_CONNECTING), nm);
            }
        } else if (g_ipc.loaded && g_status.scanning) {
            _snprintf_s(sbuf, sizeof(sbuf), _TRUNCATE, L(S_HDR_SEARCHING), (unsigned)g_status.scanRemainingSec);
        }
        if (sbuf[0] != '\0') {
            float sw = Ui_MeasureText(UI_FONT_CAPTION, sbuf);
            draw_busy_dots(rx - sw - 44.0f, 64.0f, g_connActive ? XCOL_AMBER : 0xFFFFFFFFu);
            Ui_DrawTextRight(UI_FONT_CAPTION, rx + 1.0f, 59.0f, 0x55000000u, sbuf);
            Ui_DrawTextRight(UI_FONT_CAPTION, rx,        58.0f, T->headerText, sbuf);
        } else if (g_audioStatus.state >= BT360_AUDIO_STATE_CONNECTED) {
            char abuf[64];
            float aw;
            _snprintf_s(abuf, sizeof(abuf), _TRUNCATE, "%.20s  %u%%",
                        g_audioStatus.deviceName[0] ? g_audioStatus.deviceName : L(S_KIND_AUDIO),
                        g_audioStatus.muted ? 0u : (unsigned)g_audioStatus.volume);
            aw = Ui_MeasureText(UI_FONT_CAPTION, abuf) + 26.0f;
            Ui_DrawIcon(g_audioStatus.muted ? UI_ICON_MUTE : get_audio_icon(g_audioStatus.deviceName),
                        rx - aw, 57.0f, 18.0f, g_audioStatus.muted ? XCOL_RED : T->headerText);
            Ui_DrawTextRight(UI_FONT_CAPTION, rx + 1.0f, 59.0f, 0x55000000u, abuf);
            Ui_DrawTextRight(UI_FONT_CAPTION, rx,        58.0f, T->headerText, abuf);
        } else if (g_ipc.loaded && g_status.dongleReady) {
            Ui_DrawTextRight(UI_FONT_CAPTION, rx + 1.0f, 59.0f, 0x55000000u, L(S_HDR_BT_READY));
            Ui_DrawTextRight(UI_FONT_CAPTION, rx,        58.0f, T->headerSub, L(S_HDR_BT_READY));
        } else {
            Ui_DrawTextRight(UI_FONT_CAPTION, rx + 1.0f, 59.0f, 0x55000000u, L(S_HDR_NO_ADAPTER));
            Ui_DrawTextRight(UI_FONT_CAPTION, rx,        58.0f, XCOL_AMBER, L(S_HDR_NO_ADAPTER));
        }
    }
}

/* Draw the authentic 50/50 split Xbox 360 Settings container */
static VOID draw_split_container(float ox) {
    float px = PANEL_X + ox;
    /* Left column: pure white -> ivory */
    Ui_FillGradRect(px, PANEL_Y, LEFT_W, PANEL_H, T->leftTop, T->leftBot);
    /* Right column: matte slate grey */
    Ui_FillGradRect(px + LEFT_W, PANEL_Y, RIGHT_W, PANEL_H, T->rightTop, T->rightBot);
}

/* Draw the full-width Storage Devices container */
static VOID draw_full_container(float ox) {
    float px = PANEL_X + ox;
    Ui_FillGradRect(px, PANEL_Y, PANEL_W, PANEL_H, T->leftTop, T->leftBot);
}

/* Authentic Xbox 360 System Settings 1-line row (48px pitch, lush green gradient focus) */
static VOID draw_settings_row(float x, float y, float w, UINT iconId, const char* title, const char* rightVal, BOOL focused) {
    DWORD fg = focused ? T->focusText : T->rowText;
    DWORD sub = focused ? 0xE6FFFFFFu : T->rowSub;

    if (focused) {
        Ui_FillGradRect(x, y, w, ROW_H, T->focusTop, T->focusBot);
    } else {
        Ui_FillRect(x, y + ROW_H - 1.0f, w, 1.0f, T->ruleCol);
    }

    if (iconId < 32u) {
        Ui_DrawIcon(iconId, x + 16.0f, y + 10.0f, 26.0f, fg);
    }
    Ui_DrawText(UI_FONT_BODY, x + (iconId < 32u ? 54.0f : 22.0f), y + 12.0f, fg, title);
    if (rightVal != NULL && rightVal[0] != '\0') {
        Ui_DrawTextRight(UI_FONT_CAPTION, x + w - 18.0f, y + 15.0f, sub, rightVal);
    }
}

/* Authentic Xbox 360 Storage Devices 2-line rich row with official logo & mini fill bar */
static VOID draw_storage_row(float x, float y, float w, float h, UINT iconId,
                             const char* title, const char* sub, const char* rightTag,
                             int barPct, BOOL focused) {
    DWORD fg = focused ? T->focusText : T->rowText;
    DWORD sg = focused ? 0xEEFFFFFFu : T->rowSub;
    float iconY = y + (h - 44.0f) * 0.5f;
    float textX = x + 84.0f;

    if (focused) {
        Ui_FillGradRect(x, y, w, h, T->focusTop, T->focusBot);
    } else {
        Ui_FillRect(x, y + h - 1.0f, w, 1.0f, T->ruleCol);
    }

    if (iconId < 32u) {
        Ui_DrawIcon(iconId, x + 22.0f, iconY, 44.0f, fg);
    }

    Ui_DrawTextF(UI_FONT_TITLE, textX, y + 14.0f, fg, "%.38s", title ? title : "");

    /* Optional Xbox 360 Storage-style mini bar on Line 2 */
    if (barPct >= 0) {
        float bx = textX;
        float by = y + 54.0f;
        float bw = 72.0f;
        float bh = 10.0f;
        float fill = (bw * (float)(barPct > 100 ? 100 : barPct)) / 100.0f;
        Ui_FillRect(bx, by, bw, bh, focused ? 0x55000000u : 0xFFB8BFC4u);
        if (fill > 1.0f) {
            Ui_FillRect(bx, by, fill, bh, focused ? 0xFFFFFFFFu : 0xFF3E454Cu);
        }
        Ui_DrawText(UI_FONT_BODY, bx + bw + 14.0f, y + 48.0f, sg, sub ? sub : "");
    } else {
        Ui_DrawText(UI_FONT_BODY, textX, y + 48.0f, sg, sub ? sub : "");
    }

    if (rightTag != NULL && rightTag[0] != '\0') {
        Ui_DrawTextRight(UI_FONT_BODY, x + w - 26.0f, y + 48.0f, fg, rightTag);
    }
}

static VOID draw_legend(const LEGEND_ITEM* items, int count) {
    int i;
    float x = HEADER_X;
    DWORD now = GetTickCount();

    for (i = 0; i < count; i++) {
        float cy = LEGEND_Y + 14.0f;
        if (items[i].kind == LEG_PILL) {
            float pw = Ui_MeasureText(UI_FONT_CAPTION, items[i].key) + 16.0f;
            if (pw < 34.0f) pw = 34.0f;
            Ui_DrawXboxPill(x, cy - 11.0f, pw, 22.0f, items[i].key, T->badgeBg, T->ruleCol, T->modalText);
            x += pw + 8.0f;
        } else {
            DWORD col = XCOL_LIME;
            if (items[i].kind == LEG_B) col = XCOL_RED;
            else if (items[i].kind == LEG_X) col = XCOL_BLUE;
            else if (items[i].kind == LEG_Y) col = XCOL_AMBER;
            Ui_DrawXboxBtn(x, cy - 13.0f, 26.0f, items[i].key, col);
            x += 34.0f;
        }
        Ui_DrawText(UI_FONT_BODY, x + 1.0f, cy - 11.0f, 0x66000000u, items[i].label);
        Ui_DrawText(UI_FONT_BODY, x,        cy - 12.0f, T->headerText, items[i].label);
        x += Ui_MeasureText(UI_FONT_BODY, items[i].label) + 26.0f;
    }

    /* Right side subtle status toast */
    if (now < g_toastUntil && g_toastMsg[0] != '\0') {
        float tw = Ui_MeasureText(UI_FONT_BODY, g_toastMsg) + 28.0f;
        float tx = PANEL_X + PANEL_W - tw;
        Ui_FillRect(tx, LEGEND_Y - 2.0f, tw, 32.0f, T->modalBg);
        Ui_DrawBorder(tx, LEGEND_Y - 2.0f, tw, 32.0f, 1.5f, XCOL_GREEN);
        Ui_DrawTextCenter(UI_FONT_BODY, tx + tw * 0.5f, LEGEND_Y + 2.0f, T->modalText, g_toastMsg);
    }
}

/* --- SCREEN 0: Configuración de Bluetooth (Menú Raíz estilo SystemScene.xur) --- */
static VOID draw_screen_root(VOID) {
    UINT icons[6];
    int i;
    int activePads = 0;
    float ox = g_slideAnim;
    float px = PANEL_X + ox;
    float rx = px + LEFT_W + 32.0f;
    LEGEND_ITEM leg[2];

    for (i = 0; i < 4; i++) {
        if (g_ports[i].active) activePads++;
    }

    icons[0] = UI_ICON_BLUETOOTH;
    icons[1] = get_audio_icon(g_audioStatus.deviceName);
    icons[2] = UI_ICON_PAD_XBOX;
    icons[3] = UI_ICON_SLIDERS;
    icons[4] = UI_ICON_GAMEPAD;
    icons[5] = UI_ICON_SETTINGS;

    draw_system_shell(L(S_TITLE_ROOT));
    draw_split_container(ox);

    /* Left column: 6 authentic Xbox 360 Settings rows flush from PANEL_Y */
    for (i = 0; i < 6; i++) {
        char val[24];
        val[0] = '\0';
        if (i == 0 && g_btListCount > 0u) _snprintf_s(val, sizeof(val), _TRUNCATE, "%lu", (unsigned long)g_btListCount);
        else if (i == 1 && g_audioStatus.state >= BT360_AUDIO_STATE_CONNECTED) _snprintf_s(val, sizeof(val), _TRUNCATE, "%u%%", (unsigned)g_audioStatus.volume);
        else if (i == 2 && activePads > 0) _snprintf_s(val, sizeof(val), _TRUNCATE, "%d/4", activePads);

        draw_settings_row(px, PANEL_Y + (float)i * ROW_H, LEFT_W, icons[i], L(S_ROOT_LBL_0 + i), val, (i == g_rootSel));
    }

    /* Right column: current status + simple friendly description */
    Ui_DrawText(UI_FONT_TITLE, rx, PANEL_Y + 26.0f, T->rightText, L(S_ROOT_STATUS));
    Ui_DrawTextF(UI_FONT_BODY, rx + 10.0f, PANEL_Y + 62.0f, T->rightText,
                 L(S_ROOT_BT_FMT), (g_ipc.loaded && g_status.dongleReady) ? L(S_CONNECTED) : L(S_NO_ADAPTER_SHORT));
    Ui_DrawTextF(UI_FONT_BODY, rx + 10.0f, PANEL_Y + 88.0f, T->rightText,
                 L(S_ROOT_PADS_FMT), activePads);
    Ui_DrawTextF(UI_FONT_BODY, rx + 10.0f, PANEL_Y + 114.0f, T->rightText,
                 L(S_ROOT_AUDIO_FMT),
                 g_audioStatus.deviceName[0] ? g_audioStatus.deviceName : L(S_NONE));

    Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 178.0f, T->rightSub, L(S_ROOT_DESC_0 + g_rootSel));

    Ui_DrawText(UI_FONT_CAPTION, rx, PANEL_Y + 424.0f, T->rightSub, L(S_ROOT_TIP));

    /* Exit Confirmation Modal (on B from root — authentic Xbox 360 dialog) */
    if (g_confirmExit) {
        float mw = 540.0f, mh = 196.0f;
        float mx = (UI_VIRTUAL_W - mw) * 0.5f;
        float my = (UI_VIRTUAL_H - mh) * 0.5f;
        Ui_FillRect(0.0f, 0.0f, UI_VIRTUAL_W, UI_VIRTUAL_H, 0xB8080A0Du);
        Ui_FillRect(mx, my, mw, mh, T->modalBg);
        Ui_DrawBorder(mx, my, mw, mh, 2.0f, XCOL_GREEN);
        Ui_DrawText(UI_FONT_TITLE, mx + 28.0f, my + 24.0f, T->modalText, L(S_EXIT_TITLE));
        Ui_DrawText(UI_FONT_BODY, mx + 28.0f, my + 66.0f, T->modalSub, L(S_EXIT_BODY));
        Ui_DrawXboxBtn(mx + 28.0f,  my + 136.0f, 26.0f, "A", XCOL_LIME);
        Ui_DrawText(UI_FONT_BODY, mx + 62.0f, my + 136.0f, T->modalText, L(S_EXIT_YES));
        Ui_DrawXboxBtn(mx + 200.0f, my + 136.0f, 26.0f, "B", XCOL_RED);
        Ui_DrawText(UI_FONT_BODY, mx + 234.0f, my + 136.0f, T->modalText, L(S_CANCEL));
    }

    leg[0].kind = LEG_A; leg[0].key = "A"; leg[0].label = L(S_SELECT);
    leg[1].kind = LEG_B; leg[1].key = "B"; leg[1].label = L(S_EXIT);
    draw_legend(leg, 2);
}

/* --- SCREEN 1: Dispositivos Bluetooth (Estilo Storage Devices — Lista rica 2 líneas) --- */
static VOID draw_screen_devices(VOID) {
    int i;
    float ox = g_slideAnim;
    float px = PANEL_X + ox;
    LEGEND_ITEM leg[4];

    draw_system_shell(L(S_ROOT_LBL_0));
    draw_full_container(ox);

    /* Top scan strip inside full-width Storage-style panel */
    Ui_FillRect(px, PANEL_Y, PANEL_W, 44.0f, g_status.scanning ? XCOL_GREEN : T->badgeBg);
    Ui_DrawIcon(UI_ICON_SEARCH, px + 20.0f, PANEL_Y + 10.0f, 24.0f, g_status.scanning ? 0xFFFFFFFFu : T->rowText);
    Ui_DrawText(UI_FONT_BODY, px + 54.0f, PANEL_Y + 10.0f, g_status.scanning ? 0xFFFFFFFFu : T->rowText,
                g_status.scanning ? L(S_SCAN_STRIP) : L(S_SCAN_PROMPT));
    if (g_status.scanning) {
        char cntBuf[48];
        unsigned rem = (unsigned)g_status.scanRemainingSec;
        unsigned long newCnt = 0;
        float prog;
        DWORD k;
        for (k = 0; k < g_btListCount; k++) {
            if (!g_btList[k].isPaired) newCnt++;
        }
        if (rem > 35u) rem = 35u;
        prog = (float)(35u - rem) / 35.0f;
        _snprintf_s(cntBuf, sizeof(cntBuf), _TRUNCATE, L(S_SCAN_LEFT_FMT), rem, newCnt);
        Ui_DrawTextRight(UI_FONT_BODY, px + PANEL_W - 24.0f, PANEL_Y + 10.0f, 0xFFFFFFFFu, cntBuf);
        draw_busy_dots(px + PANEL_W - 70.0f - Ui_MeasureText(UI_FONT_BODY, cntBuf), PANEL_Y + 19.0f, 0xFFFFFFFFu);
        /* Progress bar along the bottom edge of the strip */
        Ui_FillRect(px, PANEL_Y + 40.0f, PANEL_W, 4.0f, 0x55000000u);
        Ui_FillRect(px, PANEL_Y + 40.0f, PANEL_W * prog, 4.0f, XCOL_LIME);
    } else if (g_btListCount > 0u) {
        char cntBuf[32];
        _snprintf_s(cntBuf, sizeof(cntBuf), _TRUNCATE, L(S_DEV_COUNT_FMT), (unsigned long)g_btListCount);
        Ui_DrawTextRight(UI_FONT_CAPTION, px + PANEL_W - 24.0f, PANEL_Y + 14.0f, T->rowSub, cntBuf);
    }

    if (g_btListCount == 0u) {
        Ui_DrawIcon(UI_ICON_BLUETOOTH, px + PANEL_W * 0.5f - 24.0f, PANEL_Y + 172.0f, 48.0f, T->rowSub);
        Ui_DrawTextCenter(UI_FONT_TITLE, px + PANEL_W * 0.5f, PANEL_Y + 232.0f, T->rowText, L(S_EMPTY_TITLE));
        Ui_DrawTextCenter(UI_FONT_BODY, px + PANEL_W * 0.5f, PANEL_Y + 266.0f, T->rowSub, L(S_EMPTY_SUB));
    } else {
        DWORD now = GetTickCount();
        Ui_SetScissor(px, PANEL_Y + 44.0f, PANEL_W, PANEL_H - 44.0f);
        for (i = 0; i < DEV_VIS; i++) {
            int idx = g_btScroll + i;
            const BT360_IPC_DEVICE* d;
            float ry = PANEL_Y + 44.0f + (float)i * DEV_ROW_H;
            UINT ico;
            const char* tag;
            const char* kind;
            char sub[128];
            int barPct = -1;
            BOOL connecting, failed, justOk;
            if (idx >= (int)g_btListCount) break;
            d = &g_btList[idx];
            ico = (d->deviceClass == BT360_DEV_CLASS_AUDIO)
                ? get_audio_icon(d->name)
                : get_pad_icon(d->padType, d->name);
            kind = (d->deviceClass == BT360_DEV_CLASS_AUDIO) ? L(S_KIND_AUDIO) : L(S_KIND_PAD);
            connecting = (g_connActive && memcmp(d->bdAddr, g_connAddr, 6u) == 0);
            failed = (!connecting && !d->isConnected && !g_resOk && now < g_resUntil &&
                      memcmp(d->bdAddr, g_resAddr, 6u) == 0);
            justOk = (d->isConnected && g_resOk && now < g_resUntil && memcmp(d->bdAddr, g_resAddr, 6u) == 0);
            tag = d->isConnected ? L(S_TAG_CONNECTED) : (d->isPaired ? L(S_TAG_SAVED) : L(S_TAG_NEW));
            if (justOk) tag = "";

            if (connecting) {
                _snprintf_s(sub, sizeof(sub), _TRUNCATE, L(S_CONNECTING_FMT),
                            (unsigned long)((now - g_connStart) / 1000u));
                tag = "";
            } else if (failed) {
                _snprintf_s(sub, sizeof(sub), _TRUNCATE, "%s",
                            d->isPaired ? L(S_FAIL_HINT_SAVED) : L(S_FAIL_HINT_NEW));
                tag = "";
            } else if (d->isConnected && d->reserved[0] != 0u && d->reserved[0] != 0xFFu) {
                barPct = (int)d->reserved[0];
                _snprintf_s(sub, sizeof(sub), _TRUNCATE, L(S_BATT_FMT), (unsigned)d->reserved[0], kind);
            } else if (d->rssi != -127 && d->rssi != 0) {
                int sig = ((int)d->rssi + 100) * 2;
                if (sig < 5) sig = 5;
                if (sig > 100) sig = 100;
                barPct = sig;
                _snprintf_s(sub, sizeof(sub), _TRUNCATE, L(S_SIGNAL_FMT), kind,
                            sig >= 65 ? L(S_SIG_STRONG) : (sig >= 35 ? L(S_SIG_MED) : L(S_SIG_WEAK)));
            } else {
                _snprintf_s(sub, sizeof(sub), _TRUNCATE, "%s  •  %s", kind,
                            d->isConnected ? L(S_CONNECTED) : L(S_SAVED));
            }

            draw_storage_row(px, ry, PANEL_W, DEV_ROW_H, ico,
                             d->name[0] ? d->name : L(S_RESOLVING),
                             sub, tag, barPct, (idx == g_btSel));

            /* Live status pill on the right: connecting (animated) / no response / just connected */
            if (connecting || failed || justOk) {
                const char* pl = connecting ? L(S_TAG_CONNECTING) : (failed ? L(S_TAG_FAILED) : L(S_TAG_CONNECTED));
                DWORD pc = connecting ? XCOL_AMBER : (failed ? XCOL_RED : XCOL_GREEN);
                float pw = Ui_MeasureText(UI_FONT_CAPTION, pl) + 24.0f;
                float pxr = px + PANEL_W - 26.0f - pw;
                Ui_DrawXboxPill(pxr, ry + 46.0f, pw, 24.0f, pl, pc, 0xFFFFFFFFu, 0xFFFFFFFFu);
                if (connecting) {
                    draw_busy_dots(pxr - 40.0f, ry + 55.0f, (idx == g_btSel) ? 0xFFFFFFFFu : XCOL_AMBER);
                    /* thin indeterminate bar under the row */
                    {
                        float t = (float)((now - g_connStart) % 1200u) / 1200.0f;
                        Ui_FillRect(px, ry + DEV_ROW_H - 3.0f, PANEL_W, 3.0f, 0x33000000u);
                        Ui_FillRect(px + (PANEL_W - 160.0f) * t, ry + DEV_ROW_H - 3.0f, 160.0f, 3.0f, XCOL_AMBER);
                    }
                }
            }
        }
        Ui_ClearScissor();
    }

    /* Confirm Forget Modal */
    if (g_confirmForget && g_btListCount > 0u && g_btSel < (int)g_btListCount) {
        const BT360_IPC_DEVICE* d = &g_btList[g_btSel];
        float mw = 560.0f, mh = 204.0f;
        float mx = (UI_VIRTUAL_W - mw) * 0.5f;
        float my = (UI_VIRTUAL_H - mh) * 0.5f;
        Ui_FillRect(0.0f, 0.0f, UI_VIRTUAL_W, UI_VIRTUAL_H, 0xB8080A0Du);
        Ui_FillRect(mx, my, mw, mh, T->modalBg);
        Ui_DrawBorder(mx, my, mw, mh, 2.0f, XCOL_RED);
        Ui_DrawText(UI_FONT_TITLE, mx + 28.0f, my + 24.0f, T->modalText, L(S_FORGET_TITLE));
        Ui_DrawTextF(UI_FONT_BODY, mx + 28.0f, my + 62.0f, XCOL_GREEN, "%.30s", d->name[0] ? d->name : L(S_DEVICE));
        Ui_DrawText(UI_FONT_BODY, mx + 28.0f, my + 92.0f, T->modalSub, L(S_FORGET_BODY));
        Ui_DrawXboxBtn(mx + 28.0f,  my + 148.0f, 26.0f, "A", XCOL_LIME);
        Ui_DrawText(UI_FONT_BODY, mx + 62.0f, my + 148.0f, T->modalText, L(S_FORGET_YES));
        Ui_DrawXboxBtn(mx + 210.0f, my + 148.0f, 26.0f, "B", XCOL_RED);
        Ui_DrawText(UI_FONT_BODY, mx + 244.0f, my + 148.0f, T->modalText, L(S_CANCEL));
    }

    leg[0].kind = LEG_A; leg[0].key = "A";
    leg[0].label = (g_btListCount > 0u && g_btList[g_btSel].isConnected) ? L(S_DISCONNECT) : L(S_CONNECT);
    leg[1].kind = LEG_X; leg[1].key = "X"; leg[1].label = g_status.scanning ? L(S_STOP) : L(S_SEARCH);
    leg[2].kind = LEG_Y; leg[2].key = "Y"; leg[2].label = L(S_FORGET);
    leg[3].kind = LEG_B; leg[3].key = "B"; leg[3].label = L(S_BACK);
    draw_legend(leg, 4);
}

/* --- SCREEN 2: Audio inalámbrico --- */
static VOID draw_screen_audio(VOID) {
    float ox = g_slideAnim;
    float px = PANEL_X + ox;
    float rx = px + LEFT_W + 32.0f;
    float rw = RIGHT_W - 64.0f;
    char vStr[16];
    LEGEND_ITEM leg[3];

    draw_system_shell(L(S_ROOT_LBL_1));
    draw_split_container(ox);

    _snprintf_s(vStr, sizeof(vStr), _TRUNCATE, "< %u%% >", (unsigned)g_audioStatus.volume);
    draw_settings_row(px, PANEL_Y + 0.0f * ROW_H, LEFT_W,
                      g_audioStatus.muted ? UI_ICON_MUTE : UI_ICON_SPEAKER,
                      L(S_VOLUME), vStr, (g_audioSel == 0));
    draw_settings_row(px, PANEL_Y + 1.0f * ROW_H, LEFT_W,
                      UI_ICON_MUTE, L(S_AUD_ROW_MUTE),
                      g_audioStatus.muted ? L(S_YES) : L(S_NO), (g_audioSel == 1));
    draw_settings_row(px, PANEL_Y + 2.0f * ROW_H, LEFT_W,
                      UI_ICON_SLIDERS, L(S_AUD_ROW_GAME),
                      g_audioStatus.captureEnabled ? L(S_ON) : L(S_OFF), (g_audioSel == 2));
    draw_settings_row(px, PANEL_Y + 3.0f * ROW_H, LEFT_W,
                      UI_ICON_SPEAKER, L(S_AUD_ROW_TEST),
                      g_audioStatus.testToneActive ? L(S_PLAYING) : L(S_PLAY), (g_audioSel == 3));
    draw_settings_row(px, PANEL_Y + 4.0f * ROW_H, LEFT_W,
                      get_audio_icon(g_audioStatus.deviceName), L(S_AUD_ROW_DISC),
                      "", (g_audioSel == 4));

    /* Right panel: Clean, simple Audio status (with live connection feedback) */
    Ui_DrawIcon(get_audio_icon(g_audioStatus.deviceName), rx, PANEL_Y + 28.0f, 52.0f, T->rightText);
    if (g_connActive && g_connIsAudio) {
        char cb[48];
        _snprintf_s(cb, sizeof(cb), _TRUNCATE, L(S_CONNECTING_FMT),
                    (unsigned long)((GetTickCount() - g_connStart) / 1000u));
        Ui_DrawText(UI_FONT_CAPTION, rx + 66.0f, PANEL_Y + 28.0f, XCOL_AMBER, cb);
        draw_busy_dots(rx + 72.0f + Ui_MeasureText(UI_FONT_CAPTION, cb), PANEL_Y + 33.0f, XCOL_AMBER);
    } else if (g_connIsAudio && !g_resOk && GetTickCount() < g_resUntil) {
        Ui_DrawText(UI_FONT_CAPTION, rx + 66.0f, PANEL_Y + 28.0f, XCOL_RED, L(S_CONN_FAIL));
    } else {
        Ui_DrawText(UI_FONT_CAPTION, rx + 66.0f, PANEL_Y + 28.0f,
                    (g_audioStatus.state >= BT360_AUDIO_STATE_CONNECTED) ? XCOL_LIME : T->rightSub,
                    audio_state_str(g_audioStatus.state));
    }
    Ui_DrawTextF(UI_FONT_TITLE, rx + 66.0f, PANEL_Y + 48.0f, T->rightText, "%.22s",
                 g_audioStatus.deviceName[0] ? g_audioStatus.deviceName : L(S_NO_HEADSET));
    Ui_FillRect(rx, PANEL_Y + 96.0f, rw, 1.0f, 0x44FFFFFFu);

    /* Volume bar */
    {
        float fillW = (rw * (g_audioStatus.muted ? 0.0f : g_volAnim)) / 100.0f;
        Ui_DrawTextF(UI_FONT_BODY, rx, PANEL_Y + 114.0f, T->rightText,
                     L(S_VOL_FMT), (unsigned)g_audioStatus.volume,
                     g_audioStatus.muted ? L(S_MUTED_PAREN) : "");
        Ui_FillRect(rx, PANEL_Y + 148.0f, rw, 14.0f, T->trackBg);
        if (fillW > 1.0f) {
            Ui_FillRect(rx, PANEL_Y + 148.0f, fillW, 14.0f, g_audioStatus.muted ? XCOL_RED : XCOL_LIME);
        }
    }

    Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 184.0f, T->rightSub, L(S_AUD_DESC_0 + g_audioSel));

    Ui_FillRect(rx, PANEL_Y + 278.0f, rw, 1.0f, 0x33FFFFFFu);
    Ui_DrawText(UI_FONT_TITLE, rx, PANEL_Y + 296.0f, T->rightText, L(S_SHORTCUTS_TITLE));
    Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 334.0f, T->rightSub, L(S_SHORTCUTS_BODY));

    leg[0].kind = LEG_A;    leg[0].key = "A";               leg[0].label = L(S_CHANGE);
    leg[1].kind = LEG_PILL; leg[1].key = L(S_LEFT_RIGHT);   leg[1].label = L(S_VOLUME);
    leg[2].kind = LEG_B;    leg[2].key = "B";               leg[2].label = L(S_BACK);
    draw_legend(leg, 3);
}

/* --- SCREEN 3: Mandos conectados (P1..P4 — Estilo Storage Devices) --- */
static VOID draw_screen_pads(VOID) {
    int i;
    float ox = g_slideAnim;
    float px = PANEL_X + ox;
    LEGEND_ITEM leg[3];

    draw_system_shell(L(S_ROOT_LBL_2));
    draw_full_container(ox);

    for (i = 0; i < 4; i++) {
        const BT360_IPC_PORT_INFO* p = &g_ports[i];
        char title[64];
        char sub[96];
        UINT ico = p->active ? get_pad_icon(p->padType, p->name) : UI_ICON_GAMEPAD;
        int barPct = -1;
        const char* btns = p->hasCustomRemap ? L(S_CUSTOM_BTNS) : L(S_NORMAL_BTNS);

        if (p->active) {
            _snprintf_s(title, sizeof(title), _TRUNCATE, L(S_PLAYER_NAME_FMT),
                        i + 1, p->name[0] ? p->name : L(S_WIRELESS_PAD));
            if (p->batteryInfo != 0u && p->batteryInfo != 0xFFu) {
                barPct = (int)p->batteryInfo;
                _snprintf_s(sub, sizeof(sub), _TRUNCATE, L(S_BATT_FMT), (unsigned)p->batteryInfo, btns);
            } else {
                _snprintf_s(sub, sizeof(sub), _TRUNCATE, "%s  •  %s",
                            p->isUsb ? L(S_WIRED) : L(S_WIRELESS), btns);
            }
        } else {
            _snprintf_s(title, sizeof(title), _TRUNCATE, L(S_PLAYER_FMT), i + 1);
            _snprintf_s(sub, sizeof(sub), _TRUNCATE, "%s", L(S_NO_PAD));
        }

        draw_storage_row(px, PANEL_Y + (float)i * 104.0f, PANEL_W, 104.0f, ico,
                         title, sub, p->active ? (p->isUsb ? L(S_TAG_CABLE) : "Bluetooth") : L(S_AVAILABLE),
                         barPct, (i == g_padSel));
    }

    Ui_DrawText(UI_FONT_CAPTION, px + 24.0f, PANEL_Y + 438.0f, T->rowSub, L(S_PADS_HINT));

    leg[0].kind = LEG_A; leg[0].key = "A"; leg[0].label = L(S_TEST_RUMBLE);
    leg[1].kind = LEG_X; leg[1].key = "X"; leg[1].label = L(S_TEST_BUTTONS);
    leg[2].kind = LEG_B; leg[2].key = "B"; leg[2].label = L(S_BACK);
    draw_legend(leg, 3);
}

/* --- SCREEN 4: Asignación de botones --- */
static VOID draw_screen_remap(VOID) {
    int i;
    int visRows = 9;
    float ox = g_slideAnim;
    float px = PANEL_X + ox;
    float rx = px + LEFT_W + 32.0f;
    float rw = RIGHT_W - 64.0f;
    const BT360_IPC_PORT_INFO* p = &g_ports[g_remapPort];
    LEGEND_ITEM leg[5];

    draw_system_shell(L(S_ROOT_LBL_3));
    draw_split_container(ox);

    /* Port strip inside top of left column */
    Ui_FillRect(px, PANEL_Y, LEFT_W, 42.0f, T->badgeBg);
    Ui_DrawText(UI_FONT_CAPTION, px + 14.0f, PANEL_Y + 12.0f, T->rowText, L(S_PORT_LTRT));
    for (i = 0; i < 4; i++) {
        BOOL sel = (i == g_remapPort);
        Ui_DrawXboxPill(px + 138.0f + (float)i * 64.0f, PANEL_Y + 9.0f, 54.0f, 24.0f,
                        i == 0 ? "1" : (i == 1 ? "2" : (i == 2 ? "3" : "4")),
                        sel ? XCOL_GREEN : T->leftBot,
                        sel ? XCOL_LIME : T->ruleCol,
                        sel ? 0xFFFFFFFFu : T->rowText);
    }

    Ui_SetScissor(px, PANEL_Y + 42.0f, LEFT_W, PANEL_H - 42.0f);
    for (i = 0; i < visRows; i++) {
        int row = g_remapScroll + i;
        float ry = PANEL_Y + 42.0f + (float)i * ROW_H;
        char val[48];
        if (row >= REMAP_TOTAL_ROWS) break;

        if (row < (int)BT360_REMAP_INPUT_COUNT) {
            _snprintf_s(val, sizeof(val), _TRUNCATE, "↔ %s", target_input_name(g_editProf.btnMap[row]));
            draw_settings_row(px, ry, LEFT_W, 99u, input_name(row), val, (row == g_remapRow));
        } else if (row == 17) {
            _snprintf_s(val, sizeof(val), _TRUNCATE, "< %u%% >", (unsigned)g_editProf.deadzonePct);
            draw_settings_row(px, ry, LEFT_W, 99u, L(S_DEADZONE), val, (row == g_remapRow));
        } else {
            uint8_t bit = (uint8_t)(1u << (row - 18));
            BOOL on = ((g_editProf.flags & bit) != 0u);
            draw_settings_row(px, ry, LEFT_W, 99u, L(S_FLAG_0 + (row - 18)), on ? L(S_YES) : L(S_NO), (row == g_remapRow));
        }
    }
    Ui_ClearScissor();

    /* Right column: clean info & preset summary (NO live inputs clashing!) */
    Ui_DrawIcon(p->active ? get_pad_icon(p->padType, p->name) : UI_ICON_GAMEPAD, rx, PANEL_Y + 28.0f, 48.0f, T->rightText);
    Ui_DrawTextF(UI_FONT_TITLE, rx + 62.0f, PANEL_Y + 28.0f, T->rightText, L(S_PLAYER_FMT), g_remapPort + 1);
    Ui_DrawTextF(UI_FONT_BODY, rx + 62.0f, PANEL_Y + 56.0f, T->rightSub, "%.24s",
                 p->active ? (p->name[0] ? p->name : L(S_KIND_PAD)) : L(S_NO_PAD_PORT));
    Ui_FillRect(rx, PANEL_Y + 96.0f, rw, 1.0f, 0x44FFFFFFu);

    Ui_DrawText(UI_FONT_CAPTION, rx, PANEL_Y + 114.0f, T->rightText, L(S_QUICK_CFG));
    Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 138.0f, T->rightSub, L(S_PRESET_0 + g_remapPreset));

    Ui_FillRect(rx, PANEL_Y + 186.0f, rw, 1.0f, 0x33FFFFFFu);
    Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 200.0f, T->rightText, L(S_GENERIC_Q));
    Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 228.0f, T->rightSub, L(S_WIZARD_DESC));

    Ui_DrawText(UI_FONT_CAPTION, rx, PANEL_Y + 306.0f, T->rightSub, L(S_REMAP_HELP));

    if (g_wizardActive) {
        float mw = 600.0f, mh = 248.0f;
        float mx = (UI_VIRTUAL_W - mw) * 0.5f;
        float my = (UI_VIRTUAL_H - mh) * 0.5f;
        float prog = (float)(g_wizardStep + 1) / (float)WIZARD_STEPS;
        uint8_t targetIdx = g_wizardOrder[g_wizardStep];
        Ui_FillRect(0.0f, 0.0f, UI_VIRTUAL_W, UI_VIRTUAL_H, 0xB8080A0Du);
        Ui_FillRect(mx, my, mw, mh, T->modalBg);
        Ui_DrawBorder(mx, my, mw, mh, 2.0f, XCOL_GREEN);
        Ui_DrawTextF(UI_FONT_TITLE, mx + 28.0f, my + 22.0f, T->modalText,
                     L(S_WIZ_TITLE_FMT), g_wizardStep + 1, WIZARD_STEPS);
        Ui_FillRect(mx + 28.0f, my + 60.0f, mw - 56.0f, 10.0f, T->badgeBg);
        Ui_FillRect(mx + 28.0f, my + 60.0f, (mw - 56.0f) * prog, 10.0f, XCOL_GREEN);
        Ui_DrawText(UI_FONT_BODY, mx + 28.0f, my + 86.0f, T->modalSub, L(S_WIZ_PROMPT));
        Ui_DrawTextCenter(UI_FONT_PIVOT, mx + mw * 0.5f, my + 124.0f, XCOL_GREEN, input_name(targetIdx));
        {
            char portBuf[64];
            _snprintf_s(portBuf, sizeof(portBuf), _TRUNCATE, L(S_WIZ_LISTEN_FMT), g_remapPort + 1);
            Ui_DrawTextCenter(UI_FONT_CAPTION, mx + mw * 0.5f, my + 180.0f, T->modalSub, portBuf);
        }
        Ui_DrawTextCenter(UI_FONT_CAPTION, mx + mw * 0.5f, my + 208.0f, T->modalText, L(S_WIZ_KEYS));
    } else if (g_capturing) {
        float mw = 560.0f, mh = 180.0f;
        float mx = (UI_VIRTUAL_W - mw) * 0.5f;
        float my = (UI_VIRTUAL_H - mh) * 0.5f;
        Ui_FillRect(0.0f, 0.0f, UI_VIRTUAL_W, UI_VIRTUAL_H, 0xB8080A0Du);
        Ui_FillRect(mx, my, mw, mh, T->modalBg);
        Ui_DrawBorder(mx, my, mw, mh, 2.0f, XCOL_GREEN);
        Ui_DrawTextCenter(UI_FONT_TITLE, mx + mw * 0.5f, my + 42.0f, T->modalText, L(S_CAPTURE_TITLE));
        Ui_DrawTextF(UI_FONT_BODY, mx + 36.0f, my + 92.0f, T->modalSub,
                     L(S_CAPTURE_FMT), g_remapPort + 1, input_name(g_remapRow));
    }

    leg[0].kind = LEG_PILL; leg[0].key = "LB";    leg[0].label = L(S_ASSISTANT);
    leg[1].kind = LEG_A;    leg[1].key = "A";     leg[1].label = L(S_CHANGE);
    leg[2].kind = LEG_PILL; leg[2].key = "START"; leg[2].label = L(S_SAVE);
    leg[3].kind = LEG_Y;    leg[3].key = "Y";     leg[3].label = L(S_DEFAULT);
    leg[4].kind = LEG_B;    leg[4].key = "B";     leg[4].label = L(S_BACK);
    draw_legend(leg, 5);
}

/* --- SCREEN 5: Controller test (isolated: hold B for 1.5 s to leave) --- */
static VOID draw_pad_stick(float cx, float cy, float r, SHORT sx, SHORT sy, BOOL pressed, uint8_t dzPct) {
    float nx = (float)sx / 32768.0f;
    float ny = -(float)sy / 32768.0f;
    float dotR = r * 0.45f;
    float dx = cx + nx * (r - dotR);
    float dy = cy + ny * (r - dotR);
    float dz = (float)dzPct / 100.0f;
    float dzR = r * dz;
    BOOL moved = ((nx * nx + ny * ny) > (dz * dz + 0.0025f)) ? TRUE : FALSE;

    /* The drawing already shows the stick: only a translucent glow when it is clicked */
    if (pressed) {
        Ui_DrawIcon(UI_ICON_BTN_BASE, cx - r, cy - r, r * 2.0f, 0x8860C030u);
    }
    if (dzR > 3.0f) {
        Ui_DrawIcon(UI_ICON_BTN_RIM, cx - dzR, cy - dzR, dzR * 2.0f, XCOL_AMBER);
    }
    Ui_DrawIcon(UI_ICON_BTN_BASE, dx - dotR, dy - dotR, dotR * 2.0f,
                pressed ? 0xFFFFFFFFu : (moved ? XCOL_LIME : 0xFF8C949Au));
}

/* Pressed-button overlay on top of the controller drawing: translucent fill + solid rim */
static VOID draw_press_glow(float cx, float cy, float r, DWORD col) {
    Ui_DrawIcon(UI_ICON_BTN_BASE, cx - r, cy - r, r * 2.0f, (col & 0x00FFFFFFu) | 0x88000000u);
    Ui_DrawIcon(UI_ICON_BTN_RIM,  cx - r, cy - r, r * 2.0f, col);
}

static VOID draw_screen_tester(VOID) {
    float px = PANEL_X;
    DWORD now = GetTickCount();
    float exitProg = 0.0f;
    const BT360_IPC_PORT_INFO* p = &g_ports[g_remapPort];
    const XINPUT_GAMEPAD* g = &g_liveMapped;
    WORD b = g->wButtons;
    /* CC0 controller drawing is 500x358 (coordinates below are measured in that space); drawn at 0.82x, centered */
    const float k = 0.82f;
    float x0 = px + (PANEL_W - 500.0f * 0.82f) * 0.5f;
    float y0 = PANEL_Y + 128.0f;
    float rx = px + PANEL_W - 24.0f;
    char hdr[80];
    LEGEND_ITEM leg[1];

#define PBX(v) (x0 + (float)(v) * k)
#define PBY(v) (y0 + (float)(v) * k)

    if (g_testerHoldBStart != 0u) {
        DWORD el = now - g_testerHoldBStart;
        exitProg = (el >= 1500u) ? 1.0f : ((float)el / 1500.0f);
    }

    draw_system_shell(L(S_ROOT_LBL_4));

    /* Full isolated panel */
    Ui_FillGradRect(px, PANEL_Y, PANEL_W, PANEL_H, T->rightTop, T->rightBot);
    Ui_DrawBorder(px, PANEL_Y, PANEL_W, PANEL_H, 1.5f, XCOL_GREEN);

    /* Header inside tester */
    if (p->active) {
        _snprintf_s(hdr, sizeof(hdr), _TRUNCATE, L(S_PLAYER_NAME_FMT), g_remapPort + 1,
                    p->name[0] ? p->name : L(S_ACTIVE_PAD));
    } else {
        _snprintf_s(hdr, sizeof(hdr), _TRUNCATE, "%s", L(S_TESTER_ANY));
    }
    Ui_DrawIcon(p->active ? get_pad_icon(p->padType, p->name) : UI_ICON_GAMEPAD, px + 24.0f, PANEL_Y + 18.0f, 38.0f, T->rightText);
    Ui_DrawText(UI_FONT_TITLE, px + 74.0f, PANEL_Y + 18.0f, T->rightText, hdr);
    Ui_DrawText(UI_FONT_CAPTION, px + 74.0f, PANEL_Y + 46.0f, T->rightSub, L(S_TESTER_HINT));
    if (p->active) {
        Ui_DrawBattery(px + PANEL_W - 110.0f, PANEL_Y + 26.0f, p->batteryInfo, T->rightSub, T->rightText);
    }
    Ui_FillRect(px + 20.0f, PANEL_Y + 72.0f, PANEL_W - 40.0f, 1.0f, 0x44FFFFFFu);

    /* Triggers: fill proportional to pressure, above the bumpers */
    {
        float tw = 110.0f * k;
        float ty = PANEL_Y + 88.0f;
        float lx = PBX(106) - tw * 0.5f; /* centred over each bumper */
        float rxt = PBX(394) - tw * 0.5f;
        Ui_DrawText(UI_FONT_CAPTION, lx - 26.0f, ty, T->rightText, "LT");
        Ui_FillRect(lx, ty, tw, 16.0f, T->trackBg);
        if (g->bLeftTrigger > 2u) {
            Ui_FillRect(lx, ty, (tw * (float)g->bLeftTrigger) / 255.0f, 16.0f, XCOL_BLUE);
        }
        Ui_DrawBorder(lx, ty, tw, 16.0f, 1.0f, 0xFF3A3F44u);

        Ui_DrawText(UI_FONT_CAPTION, rxt + tw + 8.0f, ty, T->rightText, "RT");
        Ui_FillRect(rxt, ty, tw, 16.0f, T->trackBg);
        if (g->bRightTrigger > 2u) {
            float fw = (tw * (float)g->bRightTrigger) / 255.0f;
            Ui_FillRect(rxt + tw - fw, ty, fw, 16.0f, XCOL_BLUE);
        }
        Ui_DrawBorder(rxt, ty, tw, 16.0f, 1.0f, 0xFF3A3F44u);
    }

    /* Bumpers: labelled pills just above the drawing's shoulders, lit on press */
    Ui_DrawXboxPill(PBX(106) - 24.0f, PBY(-24), 48.0f, 20.0f, "LB",
                    (b & XINPUT_GAMEPAD_LEFT_SHOULDER) ? XCOL_GREEN : 0xFF5A6066u, 0xFF2A2E33u, 0xFFFFFFFFu);
    Ui_DrawXboxPill(PBX(394) - 24.0f, PBY(-24), 48.0f, 20.0f, "RB",
                    (b & XINPUT_GAMEPAD_RIGHT_SHOULDER) ? XCOL_GREEN : 0xFF5A6066u, 0xFF2A2E33u, 0xFFFFFFFFu);

    /* Controller drawing: Grumbel (Open Clip Art, CC0) */
    Ui_DrawColorPad(x0, y0, 500.0f * k, 358.0f * k, 0xFFFFFFFFu);

    /* Sticks: dot + deadzone ring over the drawn sticks */
    draw_pad_stick(PBX(109), PBY(76), 30.0f * k, g->sThumbLX, g->sThumbLY,
                   (b & XINPUT_GAMEPAD_LEFT_THUMB) != 0u, g_editProf.deadzonePct);
    draw_pad_stick(PBX(323), PBY(162), 30.0f * k, g->sThumbRX, g->sThumbRY,
                   (b & XINPUT_GAMEPAD_RIGHT_THUMB) != 0u, g_editProf.deadzonePct);

    /* D-pad: the drawing only has the round well, so draw the cross in it */
    {
        float s = 15.0f * k;
        float cx = PBX(177) - s * 0.5f;
        float cy = PBY(160) - s * 0.5f;
        DWORD off = 0xFF4A4F54u;
        Ui_FillRect(cx, cy - s, s, s, (b & XINPUT_GAMEPAD_DPAD_UP)    ? XCOL_LIME : off);
        Ui_FillRect(cx, cy + s, s, s, (b & XINPUT_GAMEPAD_DPAD_DOWN)  ? XCOL_LIME : off);
        Ui_FillRect(cx - s, cy, s, s, (b & XINPUT_GAMEPAD_DPAD_LEFT)  ? XCOL_LIME : off);
        Ui_FillRect(cx + s, cy, s, s, (b & XINPUT_GAMEPAD_DPAD_RIGHT) ? XCOL_LIME : off);
        Ui_FillRect(cx, cy, s, s, off);
    }

    /* Back, Guide, Start and A/B/X/Y: glow over the drawn buttons while pressed */
    if (b & XINPUT_GAMEPAD_BACK)     draw_press_glow(PBX(199), PBY(84), 14.0f * k, XCOL_BLUE);
    if (b & XINPUT_GAMEPAD_START)    draw_press_glow(PBX(305), PBY(84), 14.0f * k, XCOL_BLUE);
    if (b & BT360_XINPUT_GUIDE_BIT)  draw_press_glow(PBX(253), PBY(84), 30.0f * k, XCOL_LIME);
    if (b & XINPUT_GAMEPAD_Y)        draw_press_glow(PBX(393), PBY(46), 20.0f * k, XCOL_AMBER);
    if (b & XINPUT_GAMEPAD_X)        draw_press_glow(PBX(357), PBY(82), 20.0f * k, XCOL_BLUE);
    if (b & XINPUT_GAMEPAD_B)        draw_press_glow(PBX(430), PBY(82), 20.0f * k, XCOL_RED);
    if (b & XINPUT_GAMEPAD_A)        draw_press_glow(PBX(393), PBY(119), 20.0f * k, XCOL_LIME);

    /* Small numeric readouts in the side columns */
    Ui_DrawTextF(UI_FONT_CAPTION, px + 24.0f, PANEL_Y + 160.0f, T->rightText, "LT  %3u", (unsigned)g->bLeftTrigger);
    Ui_DrawText(UI_FONT_CAPTION, px + 24.0f, PANEL_Y + 196.0f, T->rightText, L(S_LEFT_STICK));
    Ui_DrawTextF(UI_FONT_CAPTION, px + 24.0f, PANEL_Y + 216.0f, T->rightSub,
                 "X %6d   Y %6d", (int)g->sThumbLX, (int)g->sThumbLY);

    _snprintf_s(hdr, sizeof(hdr), _TRUNCATE, "RT  %3u", (unsigned)g->bRightTrigger);
    Ui_DrawTextRight(UI_FONT_CAPTION, rx, PANEL_Y + 160.0f, T->rightText, hdr);
    Ui_DrawTextRight(UI_FONT_CAPTION, rx, PANEL_Y + 196.0f, T->rightText, L(S_RIGHT_STICK));
    _snprintf_s(hdr, sizeof(hdr), _TRUNCATE, "X %6d   Y %6d", (int)g->sThumbRX, (int)g->sThumbRY);
    Ui_DrawTextRight(UI_FONT_CAPTION, rx, PANEL_Y + 216.0f, T->rightSub, hdr);

#undef PBX
#undef PBY

    /* Hold B 1.5 s exit progress bar */
    Ui_FillRect(px + 24.0f, PANEL_Y + 430.0f, PANEL_W - 48.0f, 34.0f, T->trackBg);
    if (exitProg > 0.01f) {
        Ui_FillRect(px + 24.0f, PANEL_Y + 430.0f, (PANEL_W - 48.0f) * exitProg, 34.0f, XCOL_GREEN);
    }
    Ui_DrawBorder(px + 24.0f, PANEL_Y + 430.0f, PANEL_W - 48.0f, 34.0f, 1.0f, T->ruleCol);
    Ui_DrawTextCenter(UI_FONT_BODY, px + PANEL_W * 0.5f, PANEL_Y + 435.0f, T->rightText, L(S_TESTER_EXIT));

    leg[0].kind = LEG_B; leg[0].key = "B"; leg[0].label = L(S_HOLD_BACK);
    draw_legend(leg, 1);
}

/* Paired headsets in g_btList order (paired entries come first); returns count */
static int pref_audio_candidates(const BT360_IPC_DEVICE* out[], int maxOut) {
    DWORD i;
    int   n = 0;
    for (i = 0; i < g_btListCount && n < maxOut; i++) {
        if (g_btList[i].isPaired && g_btList[i].deviceClass == BT360_DEV_CLASS_AUDIO) {
            out[n++] = &g_btList[i];
        }
    }
    return n;
}

static BOOL pref_audio_is_auto(VOID) {
    static const BYTE zero[6] = { 0, 0, 0, 0, 0, 0 };
    return (memcmp(g_prefAudio, zero, 6u) == 0) ? TRUE : FALSE;
}

/* Display name of the preferred headset (full name, or its address if it is no longer listed) */
static VOID pref_audio_label(char* buf, size_t bufLen) {
    const BT360_IPC_DEVICE* cand[BT360_IPC_MAX_DEVICES];
    int n = pref_audio_candidates(cand, (int)BT360_IPC_MAX_DEVICES);
    int i;
    if (pref_audio_is_auto()) {
        _snprintf_s(buf, bufLen, _TRUNCATE, "%s", L(S_PREF_AUTO));
        return;
    }
    for (i = 0; i < n; i++) {
        if (memcmp(cand[i]->bdAddr, g_prefAudio, 6u) == 0 && cand[i]->name[0] != '\0') {
            _snprintf_s(buf, bufLen, _TRUNCATE, "%s", cand[i]->name);
            return;
        }
    }
    _snprintf_s(buf, bufLen, _TRUNCATE, "%02X:%02X:%02X:%02X:%02X:%02X",
                g_prefAudio[0], g_prefAudio[1], g_prefAudio[2], g_prefAudio[3], g_prefAudio[4], g_prefAudio[5]);
}

/* Step Automatic -> headset 1 -> ... -> headset N -> Automatic (dir = +1 / -1) */
static VOID pref_audio_cycle(int dir) {
    const BT360_IPC_DEVICE* cand[BT360_IPC_MAX_DEVICES];
    int n   = pref_audio_candidates(cand, (int)BT360_IPC_MAX_DEVICES);
    int cur = -1;
    int i;
    for (i = 0; i < n && !pref_audio_is_auto(); i++) {
        if (memcmp(cand[i]->bdAddr, g_prefAudio, 6u) == 0) cur = i;
    }
    cur = ((cur + 1 + dir + (n + 1)) % (n + 1)) - 1;
    if (cur < 0) memset(g_prefAudio, 0, 6u);
    else         memcpy(g_prefAudio, cand[cur]->bdAddr, 6u);
}

/* --- SCREEN 6: Opciones y sistema --- */
/* Update dialog: shown over any screen when the background check found a newer signed release */
static BOOL g_updDismissed = FALSE;
static BOOL g_updAcked     = FALSE;
static BOOL g_updManual    = FALSE; /* "Buscar actualizaciones" pressed: show the result in Options */

static BOOL update_modal_active(VOID) {
    UPD_STATE s = Upd_GetState();
    if (s == UPD_AVAILABLE) return !g_updDismissed;
    if (s == UPD_DOWNLOADING) return TRUE;
    return (s == UPD_DONE || s == UPD_FAILED) && !g_updAcked;
}

/* Busy panel while the USB copy runs, so a slow stick never looks like a freeze */
static VOID draw_log_copy_overlay(VOID) {
    float mw = 460.0f, mh = 120.0f;
    float mx = (UI_VIRTUAL_W - mw) * 0.5f;
    float my = (UI_VIRTUAL_H - mh) * 0.5f;
    float track = mw - 56.0f, seg = 110.0f;
    DWORD t = GetTickCount();
    float pos = (float)(t % 1400u) / 1400.0f * (track + seg) - seg; /* slides left to right, clipped below */
    float x0 = (pos < 0.0f) ? 0.0f : pos;
    float x1 = (pos + seg > track) ? track : pos + seg;
    char  msg[96];

    _snprintf_s(msg, sizeof(msg), _TRUNCATE, "%s%.*s", L(S_T_LOG_SAVING), (int)((t / 350u) % 4u), "...");
    Ui_FillRect(0.0f, 0.0f, UI_VIRTUAL_W, UI_VIRTUAL_H, 0x80080A0Du);
    Ui_FillRect(mx, my, mw, mh, T->modalBg);
    Ui_DrawBorder(mx, my, mw, mh, 2.0f, XCOL_GREEN);
    Ui_DrawText(UI_FONT_BODY, mx + 28.0f, my + 26.0f, T->modalText, msg);
    Ui_FillRect(mx + 28.0f, my + 78.0f, track, 10.0f, 0x33FFFFFFu);
    if (x1 > x0) Ui_FillRect(mx + 28.0f + x0, my + 78.0f, x1 - x0, 10.0f, XCOL_GREEN);
}

/* "A Restart now   B Not now", shared by the install and update dialogs */
static VOID draw_restart_buttons(float mx, float by) {
    Ui_DrawXboxBtn(mx + 28.0f, by, 26.0f, "A", XCOL_LIME);
    Ui_DrawText(UI_FONT_BODY, mx + 62.0f, by, T->modalText, L(S_RESTART_NOW));
    Ui_DrawXboxBtn(mx + 280.0f, by, 26.0f, "B", XCOL_RED);
    Ui_DrawText(UI_FONT_BODY, mx + 314.0f, by, T->modalText, L(S_UPD_LATER));
}

static VOID update_modal_input(const XINPUT_GAMEPAD* cur, const XINPUT_GAMEPAD* prev) {
    WORD pressed = (WORD)(cur->wButtons & (~prev->wButtons));
    UPD_STATE s = Upd_GetState();
    if (s == UPD_AVAILABLE) {
        if (pressed & XINPUT_GAMEPAD_A) { Upd_StartInstall(); play_sfx(SFX_CONFIRM); }
        else if (pressed & XINPUT_GAMEPAD_B) { g_updDismissed = TRUE; play_sfx(SFX_BACK); }
    } else if (s == UPD_DONE && (pressed & XINPUT_GAMEPAD_A)) {
        play_sfx(SFX_CONFIRM);
        Inst_Reboot();
    } else if ((s == UPD_DONE || s == UPD_FAILED) && (pressed & (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B))) {
        g_updAcked = TRUE;
        play_sfx(SFX_CONFIRM);
    }
}

static VOID draw_update_modal(VOID) {
    float mw = 620.0f, mh = 280.0f;
    float mx = (UI_VIRTUAL_W - mw) * 0.5f;
    float my = (UI_VIRTUAL_H - mh) * 0.5f;
    UPD_STATE s = Upd_GetState();
    char title[96];

    Ui_FillRect(0.0f, 0.0f, UI_VIRTUAL_W, UI_VIRTUAL_H, 0xB8080A0Du);
    Ui_FillRect(mx, my, mw, mh, T->modalBg);
    Ui_DrawBorder(mx, my, mw, mh, 2.0f, (s == UPD_FAILED) ? XCOL_RED : XCOL_GREEN);

    if (s == UPD_AVAILABLE) {
        _snprintf_s(title, sizeof(title), _TRUNCATE, L(S_UPD_TITLE_FMT), Upd_NewVersion());
        Ui_DrawText(UI_FONT_TITLE, mx + 28.0f, my + 24.0f, T->modalText, title);
        Ui_DrawText(UI_FONT_BODY, mx + 28.0f, my + 66.0f, T->modalSub, Upd_Notes());
        Ui_DrawXboxBtn(mx + 28.0f, my + mh - 56.0f, 26.0f, "A", XCOL_LIME);
        Ui_DrawText(UI_FONT_BODY, mx + 62.0f, my + mh - 56.0f, T->modalText, L(S_UPD_UPDATE));
        Ui_DrawXboxBtn(mx + 240.0f, my + mh - 56.0f, 26.0f, "B", XCOL_RED);
        Ui_DrawText(UI_FONT_BODY, mx + 274.0f, my + mh - 56.0f, T->modalText, L(S_UPD_LATER));
    } else if (s == UPD_DOWNLOADING) {
        int pct = Upd_GetProgress();
        _snprintf_s(title, sizeof(title), _TRUNCATE, L(S_UPD_DL_FMT), pct);
        Ui_DrawText(UI_FONT_TITLE, mx + 28.0f, my + 24.0f, T->modalText, title);
        Ui_DrawText(UI_FONT_BODY, mx + 28.0f, my + 66.0f, T->modalSub, L(S_UPD_DL_BODY));
        Ui_FillRect(mx + 28.0f, my + 150.0f, mw - 56.0f, 14.0f, 0x33FFFFFFu);
        Ui_FillRect(mx + 28.0f, my + 150.0f, (mw - 56.0f) * (float)pct / 100.0f, 14.0f, XCOL_GREEN);
    } else {
        BOOL ok = (s == UPD_DONE);
        Ui_DrawText(UI_FONT_TITLE, mx + 28.0f, my + 24.0f, T->modalText, L(ok ? S_UPD_DONE_TITLE : S_UPD_FAIL_TITLE));
        Ui_DrawText(UI_FONT_BODY, mx + 28.0f, my + 66.0f, T->modalSub, L(ok ? S_UPD_DONE_BODY : S_UPD_FAIL_BODY));
        if (ok) {
            draw_restart_buttons(mx, my + mh - 56.0f);
            return;
        }
        Ui_DrawText(UI_FONT_CAPTION, mx + 28.0f, my + 150.0f, T->modalSub, Upd_Error());
        Ui_DrawXboxBtn(mx + 28.0f, my + mh - 56.0f, 26.0f, "A", XCOL_LIME);
        Ui_DrawText(UI_FONT_BODY, mx + 62.0f, my + mh - 56.0f, T->modalText, L(S_UPD_OK));
    }
}

/* Self-install dialog: shown at start when the plugin is not loaded but ships next to the app */
typedef enum { INSTUI_NONE = 0, INSTUI_OFFER, INSTUI_RESULT } INSTUI;
static INSTUI      g_instUi       = INSTUI_NONE;
static INST_RESULT g_instResult   = INST_OK;
static int         g_instDisabled = 0;

static VOID install_check_at_start(VOID) {
    if (g_ipc.loaded || !Inst_PluginBundled()) return;
    if (Inst_LaunchIniExists()) {
        g_instUi = INSTUI_OFFER;
    } else {
        g_instResult = INST_NO_LAUNCHINI;
        g_instUi     = INSTUI_RESULT;
    }
}

static VOID install_modal_input(const XINPUT_GAMEPAD* cur, const XINPUT_GAMEPAD* prev) {
    WORD pressed = (WORD)(cur->wButtons & (~prev->wButtons));
    if (g_instUi == INSTUI_OFFER) {
        if (pressed & XINPUT_GAMEPAD_A) {
            g_instResult = Inst_Install(&g_instDisabled);
            g_instUi     = INSTUI_RESULT;
            play_sfx(g_instResult == INST_OK ? SFX_CONFIRM : SFX_BACK);
        } else if (pressed & XINPUT_GAMEPAD_B) {
            g_instUi = INSTUI_NONE;
            play_sfx(SFX_BACK);
        }
    } else if (g_instResult == INST_OK && (pressed & XINPUT_GAMEPAD_A)) {
        play_sfx(SFX_CONFIRM);
        Inst_Reboot();
    } else if (pressed & (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B)) {
        g_instUi = INSTUI_NONE;
        play_sfx(SFX_CONFIRM);
    }
}

static VOID draw_install_modal(VOID) {
    float mw = 620.0f, mh = 280.0f;
    float mx = (UI_VIRTUAL_W - mw) * 0.5f;
    float my = (UI_VIRTUAL_H - mh) * 0.5f;
    BOOL  ok = (g_instUi == INSTUI_OFFER || g_instResult == INST_OK);

    Ui_FillRect(0.0f, 0.0f, UI_VIRTUAL_W, UI_VIRTUAL_H, 0xB8080A0Du);
    Ui_FillRect(mx, my, mw, mh, T->modalBg);
    Ui_DrawBorder(mx, my, mw, mh, 2.0f, ok ? XCOL_GREEN : XCOL_RED);

    if (g_instUi == INSTUI_OFFER) {
        Ui_DrawText(UI_FONT_TITLE, mx + 28.0f, my + 24.0f, T->modalText, L(S_INST_TITLE));
        Ui_DrawText(UI_FONT_BODY, mx + 28.0f, my + 66.0f, T->modalSub, L(S_INST_BODY));
        Ui_DrawXboxBtn(mx + 28.0f, my + mh - 56.0f, 26.0f, "A", XCOL_LIME);
        Ui_DrawText(UI_FONT_BODY, mx + 62.0f, my + mh - 56.0f, T->modalText, L(S_INST_DO));
        Ui_DrawXboxBtn(mx + 240.0f, my + mh - 56.0f, 26.0f, "B", XCOL_RED);
        Ui_DrawText(UI_FONT_BODY, mx + 274.0f, my + mh - 56.0f, T->modalText, L(S_UPD_LATER));
        return;
    }
    if (g_instResult == INST_OK) {
        Ui_DrawText(UI_FONT_TITLE, mx + 28.0f, my + 24.0f, T->modalText, L(S_INST_DONE_TITLE));
        Ui_DrawText(UI_FONT_BODY, mx + 28.0f, my + 66.0f, T->modalSub, L(S_INST_DONE_BODY));
        if (g_instDisabled > 0) {
            char note[200];
            _snprintf_s(note, sizeof(note), _TRUNCATE, L(S_INST_DISABLED_FMT), g_instDisabled);
            Ui_DrawText(UI_FONT_CAPTION, mx + 28.0f, my + 120.0f, T->modalSub, note);
        }
        draw_restart_buttons(mx, my + mh - 56.0f);
        return;
    }
    {
        const char* why = (g_instResult == INST_NO_LAUNCHINI) ? L(S_INST_NO_DL)
                        : (g_instResult == INST_NO_SLOT)      ? L(S_INST_NO_SLOT)
                        :                                       L(S_INST_WRITE);
        Ui_DrawText(UI_FONT_TITLE, mx + 28.0f, my + 24.0f, T->modalText, L(S_INST_FAIL_TITLE));
        Ui_DrawText(UI_FONT_BODY, mx + 28.0f, my + 66.0f, T->modalSub, why);
    }
    Ui_DrawXboxBtn(mx + 28.0f, my + mh - 56.0f, 26.0f, "A", XCOL_LIME);
    Ui_DrawText(UI_FONT_BODY, mx + 62.0f, my + mh - 56.0f, T->modalText, L(S_UPD_OK));
}

static VOID draw_screen_options(VOID) {
    float ox = g_slideAnim;
    float px = PANEL_X + ox;
    float rx = px + LEFT_W + 32.0f;
    float rw = RIGHT_W - 64.0f;
    LEGEND_ITEM leg[2];

    static const char* const langNames[4] = { NULL, "Español", "English", "Português" };
    const char* langVal = (g_langSetting >= 1 && g_langSetting <= 3) ? langNames[g_langSetting] : L(S_LANG_AUTO);
    char langBuf[40];
    char prefName[BT360_IPC_NAME_LEN + 8];
    char prefShort[24];

    draw_system_shell(L(S_ROOT_LBL_5));
    draw_split_container(ox);

    _snprintf_s(langBuf, sizeof(langBuf), _TRUNCATE, "< %s >", langVal);
    pref_audio_label(prefName, sizeof(prefName));
    /* Row value is narrow: Automatic shows its short word, long headset names are cut */
    if (pref_audio_is_auto()) {
        _snprintf_s(prefShort, sizeof(prefShort), _TRUNCATE, "< %s >", L(S_LANG_AUTO));
    } else if (strlen(prefName) > 14u) {
        _snprintf_s(prefShort, sizeof(prefShort), _TRUNCATE, "< %.12s... >", prefName);
    } else {
        _snprintf_s(prefShort, sizeof(prefShort), _TRUNCATE, "< %s >", prefName);
    }
    draw_settings_row(px, PANEL_Y + 0.0f * ROW_H, LEFT_W,
                      g_sfxEnabled ? UI_ICON_SPEAKER : UI_ICON_MUTE,
                      L(S_OPT_SFX), g_sfxEnabled ? L(S_OPT_ON) : L(S_OPT_OFF), (g_optSel == 0));
    draw_settings_row(px, PANEL_Y + 1.0f * ROW_H, LEFT_W, UI_ICON_SETTINGS,
                      L(S_OPT_LANG), langBuf, (g_optSel == 1));
    draw_settings_row(px, PANEL_Y + 2.0f * ROW_H, LEFT_W, UI_ICON_HEADPHONES,
                      L(S_OPT_PREF_AUDIO), prefShort, (g_optSel == 2));
    draw_settings_row(px, PANEL_Y + 3.0f * ROW_H, LEFT_W, UI_ICON_BLUETOOTH,
                      L(S_OPT_AUTORC), g_audioAutoReconnect ? L(S_OPT_YES) : L(S_OPT_NO), (g_optSel == 3));
    draw_settings_row(px, PANEL_Y + 4.0f * ROW_H, LEFT_W, UI_ICON_PAD_XBOX,
                      L(S_OPT_SHORTCUTS), "", (g_optSel == 4));
    draw_settings_row(px, PANEL_Y + 5.0f * ROW_H, LEFT_W, UI_ICON_SETTINGS,
                      L(S_OPT_ABOUT), "v" BLUE360_VERSION, (g_optSel == 5));
    draw_settings_row(px, PANEL_Y + 6.0f * ROW_H, LEFT_W, UI_ICON_SEARCH,
                      L(S_OPT_UPD), "", (g_optSel == 6));
    draw_settings_row(px, PANEL_Y + 7.0f * ROW_H, LEFT_W, UI_ICON_USB,
                      L(S_OPT_LOG), "", (g_optSel == 7));
    draw_settings_row(px, PANEL_Y + 8.0f * ROW_H, LEFT_W, UI_ICON_EXIT,
                      L(S_OPT_QUIT), "", (g_optSel == 8));

    /* Dynamic right panel matching selected option */
    if (g_optSel == 0) {
        Ui_DrawText(UI_FONT_TITLE, rx, PANEL_Y + 34.0f, T->rightText, L(S_OPT_SFX));
        Ui_FillRect(rx, PANEL_Y + 72.0f, rw, 1.0f, 0x44FFFFFFu);
        Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 90.0f, T->rightSub, L(S_OPT_SFX_DESC));
    } else if (g_optSel == 1) {
        Ui_DrawText(UI_FONT_TITLE, rx, PANEL_Y + 34.0f, T->rightText, L(S_OPT_LANG));
        Ui_FillRect(rx, PANEL_Y + 72.0f, rw, 1.0f, 0x44FFFFFFu);
        Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 90.0f, T->rightSub, L(S_OPT_LANG_DESC));
        Ui_DrawText(UI_FONT_TITLE, rx, PANEL_Y + 186.0f, XCOL_LIME, langVal);
    } else if (g_optSel == 2) {
        Ui_DrawText(UI_FONT_TITLE, rx, PANEL_Y + 34.0f, T->rightText, L(S_OPT_PREF_AUDIO));
        Ui_FillRect(rx, PANEL_Y + 72.0f, rw, 1.0f, 0x44FFFFFFu);
        Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 90.0f, T->rightSub, L(S_OPT_PREF_DESC));
        Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 186.0f, XCOL_LIME, prefName);
    } else if (g_optSel == 3) {
        Ui_DrawText(UI_FONT_TITLE, rx, PANEL_Y + 34.0f, T->rightText, L(S_OPT_AUTORC_TITLE));
        Ui_FillRect(rx, PANEL_Y + 72.0f, rw, 1.0f, 0x44FFFFFFu);
        Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 90.0f, T->rightSub, L(S_OPT_AUTORC_DESC));
        Ui_DrawText(UI_FONT_TITLE, rx, PANEL_Y + 250.0f, XCOL_LIME, g_audioAutoReconnect ? L(S_OPT_YES) : L(S_OPT_NO));
    } else if (g_optSel == 4) {
        Ui_DrawText(UI_FONT_TITLE, rx, PANEL_Y + 34.0f, T->rightText, L(S_OPT_SHORTCUTS));
        Ui_FillRect(rx, PANEL_Y + 72.0f, rw, 1.0f, 0x44FFFFFFu);
        Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 90.0f, T->rightText, L(S_OPT_SC_INTRO));
        Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 132.0f, T->rightSub, L(S_OPT_SC_BODY));
    } else if (g_optSel == 5) {
        Ui_DrawText(UI_FONT_TITLE, rx, PANEL_Y + 28.0f, T->rightText, L(S_OPT_ABOUT));
        Ui_FillRect(rx, PANEL_Y + 66.0f, rw, 1.0f, 0x44FFFFFFu);
        Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 80.0f, T->rightText, L(S_ABOUT_LINE));
        Ui_DrawText(UI_FONT_CAPTION, rx, PANEL_Y + 110.0f, T->rightSub, L(S_ABOUT_BY));
        Ui_DrawText(UI_FONT_CAPTION, rx, PANEL_Y + 214.0f, T->rightText, L(S_QR_HINT));
        /* QR (148 px, 4 px modules incl. quiet zone) at native size, right of the author text: white square, dark modules */
        Ui_FillRect(rx + rw - 148.0f, PANEL_Y + 74.0f, 148.0f, 148.0f, 0xFFFFFFFFu);
        Ui_DrawIconRect(UI_ICON_QR_GITHUB, rx + rw - 148.0f, PANEL_Y + 74.0f, 148.0f, 148.0f, 0xFF000000u);
        Ui_FillRect(rx, PANEL_Y + 268.0f, rw, 1.0f, 0x33FFFFFFu);
        Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 276.0f, T->rightText, L(S_CREDITS_TITLE));
        Ui_DrawText(UI_FONT_CAPTION, rx, PANEL_Y + 304.0f, T->rightSub, L(S_CREDITS_LIST));
        Ui_DrawTextF(UI_FONT_CAPTION, rx, PANEL_Y + 440.0f, T->rightSub, L(S_ABOUT_ADAPTER_FMT),
                     (g_ipc.loaded && g_status.dongleReady) ? L(S_CONNECTED) : L(S_NOT_DETECTED),
                     (unsigned long)g_status.pairedCount);
    } else if (g_optSel == 6) {
        UPD_STATE us = Upd_GetState();
        Ui_DrawText(UI_FONT_TITLE, rx, PANEL_Y + 34.0f, T->rightText, L(S_OPT_UPD));
        Ui_FillRect(rx, PANEL_Y + 72.0f, rw, 1.0f, 0x44FFFFFFu);
        Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 90.0f, T->rightSub, L(S_OPT_UPD_DESC));
        Ui_DrawText(UI_FONT_CAPTION, rx, PANEL_Y + 186.0f, T->rightSub, L(S_ABOUT_LINE));
        if (us == UPD_CHECKING) {
            Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 230.0f, XCOL_LIME, L(S_UPD_CHECKING));
        } else if (g_updManual && us == UPD_UP_TO_DATE) {
            Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 230.0f, XCOL_LIME, L(S_UPD_LATEST));
        } else if (g_updManual && us == UPD_CHECK_FAILED) {
            Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 230.0f, XCOL_RED, L(S_UPD_NOCONN));
            Ui_DrawText(UI_FONT_CAPTION, rx, PANEL_Y + 258.0f, T->rightSub, Upd_Error());
        }
    } else if (g_optSel == 7) {
        Ui_DrawText(UI_FONT_TITLE, rx, PANEL_Y + 34.0f, T->rightText, L(S_OPT_LOG));
        Ui_FillRect(rx, PANEL_Y + 72.0f, rw, 1.0f, 0x44FFFFFFu);
        Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 90.0f, T->rightSub, L(S_OPT_LOG_DESC));
    } else {
        Ui_DrawText(UI_FONT_TITLE, rx, PANEL_Y + 34.0f, T->rightText, L(S_OPT_QUIT));
        Ui_FillRect(rx, PANEL_Y + 72.0f, rw, 1.0f, 0x44FFFFFFu);
        Ui_DrawText(UI_FONT_BODY, rx, PANEL_Y + 90.0f, T->rightSub, L(S_OPT_QUIT_DESC));
    }

    leg[0].kind = LEG_A; leg[0].key = "A"; leg[0].label = L(S_SELECT);
    leg[1].kind = LEG_B; leg[1].key = "B"; leg[1].label = L(S_BACK);
    draw_legend(leg, 2);
}

/* --- D-Pad + Left Stick hold-repeat navigation --- */
static WORD compute_nav_repeat(const XINPUT_GAMEPAD* gp) {
    DWORD now = GetTickCount();
    WORD curDir = (WORD)(gp->wButtons & (XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN |
                                         XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT));
    WORD edge;
    WORD out = 0u;

    if (gp->sThumbLY >  18000) curDir |= XINPUT_GAMEPAD_DPAD_UP;
    if (gp->sThumbLY < -18000) curDir |= XINPUT_GAMEPAD_DPAD_DOWN;
    if (gp->sThumbLX < -18000) curDir |= XINPUT_GAMEPAD_DPAD_LEFT;
    if (gp->sThumbLX >  18000) curDir |= XINPUT_GAMEPAD_DPAD_RIGHT;

    edge = (WORD)(curDir & (~g_prevLogicDir));
    g_prevLogicDir = curDir;

    if (edge != 0u) {
        g_holdDir = edge;
        g_holdNextTick = now + 380u;
        out |= edge;
    } else if (curDir == 0u) {
        g_holdDir = 0u;
    } else if ((curDir & g_holdDir) != 0u && now >= g_holdNextTick) {
        g_holdNextTick = now + 90u;
        out |= (WORD)(curDir & g_holdDir);
    }
    return out;
}

static VOID go_screen(BT360_SCREEN next, BOOL forward) {
    g_screen    = next;
    g_slideAnim = forward ? 36.0f : -36.0f;
    play_sfx(forward ? SFX_PIVOT : SFX_BACK);
    if (next == SCREEN_REMAP || next == SCREEN_TESTER) {
        if (!g_ports[g_remapPort].active) {
            int i;
            for (i = 0; i < 4; i++) {
                if (g_ports[i].active) {
                    g_remapPort = i;
                    break;
                }
            }
        }
        reload_edit_profile();
    }
}

/* --- Input handling --- */
static BOOL handle_input(const XINPUT_GAMEPAD* gp, const XINPUT_GAMEPAD* prev) {
    WORD pressed = (WORD)(gp->wButtons & (~prev->wButtons));
    WORD nav;

    /* Isolated Exclusive Controller Tester: hold B for 1.5 seconds to exit! */
    if (g_screen == SCREEN_TESTER) {
        if ((gp->wButtons & XINPUT_GAMEPAD_B) != 0u) {
            DWORD now = GetTickCount();
            if (g_testerHoldBStart == 0u) {
                g_testerHoldBStart = now;
            } else if ((now - g_testerHoldBStart) >= 1500u) {
                g_testerHoldBStart  = 0u;
                g_blockBAfterTester = TRUE;
                go_screen(SCREEN_ROOT, FALSE);
            }
        } else {
            g_testerHoldBStart = 0u;
        }
        return TRUE;
    }

    if (g_blockBAfterTester) {
        if ((gp->wButtons & XINPUT_GAMEPAD_B) == 0u) {
            g_blockBAfterTester = FALSE;
        } else {
            pressed &= (WORD)(~XINPUT_GAMEPAD_B);
        }
    }

    /* Step-by-step Button Mapping Wizard (for generic controllers) */
    if (g_wizardActive) {
        DWORD now = GetTickCount();
        if (pressed & XINPUT_GAMEPAD_BACK) {
            g_wizardActive = FALSE;
            if (g_ipc.SetRemapBypass) g_ipc.SetRemapBypass(FALSE);
            play_sfx(SFX_BACK);
            set_toast(L(S_T_WIZ_CANCEL));
            return TRUE;
        }
        if (now < g_wizardReadyAt) {
            g_captureBase = g_liveRaw;
            return TRUE;
        }
        if (pressed & XINPUT_GAMEPAD_START) {
            g_wizardStep++;
            g_wizardReadyAt = now + 260u;
            g_captureBase   = g_liveRaw;
            play_sfx(SFX_FOCUS);
        } else if (g_liveValid) {
            int phys = detect_pressed_input(&g_liveRaw, &g_captureBase);
            if (phys >= 0) {
                g_editProf.btnMap[g_wizardOrder[g_wizardStep]] = (uint8_t)phys;
                g_wizardStep++;
                g_wizardReadyAt = now + 280u;
                g_captureBase   = g_liveRaw;
                play_sfx(SFX_CONFIRM);
            }
        }
        if (g_wizardStep >= WIZARD_STEPS) {
            g_wizardActive = FALSE;
            if (g_ipc.SetRemapBypass) g_ipc.SetRemapBypass(FALSE);
            if (g_ports[g_remapPort].active && g_ipc.SetRemapProfile) {
                g_editProf.inUse = 1u;
                g_editProf.isUsb = g_ports[g_remapPort].isUsb;
                memcpy(g_editProf.deviceId, g_ports[g_remapPort].deviceId, 6u);
                g_ipc.SetRemapProfile(&g_editProf);
            }
            play_sfx(SFX_CONFIRM);
            set_toast(L(S_T_WIZ_DONE));
        }
        return TRUE;
    }

    /* Interactive single-button remap capture mode */
    if (g_capturing) {
        if ((GetTickCount() - g_captureStart) >= 5000u) {
            g_capturing = FALSE;
            if (g_ipc.SetRemapBypass) g_ipc.SetRemapBypass(FALSE);
            play_sfx(SFX_BACK);
            set_toast(L(S_T_CAP_CANCEL));
            return TRUE;
        }
        if (g_liveValid) {
            int phys = detect_pressed_input(&g_liveRaw, &g_captureBase);
            if (phys >= 0 && g_remapRow < (int)BT360_REMAP_INPUT_COUNT) {
                g_editProf.btnMap[g_remapRow] = (uint8_t)phys;
                g_capturing = FALSE;
                if (g_ipc.SetRemapBypass) g_ipc.SetRemapBypass(FALSE);
                play_sfx(SFX_CONFIRM);
                set_toast(L(S_T_CAPTURED));
            }
        }
        return TRUE;
    }

    nav = compute_nav_repeat(gp);

    /* Confirm Exit Modal */
    if (g_confirmExit) {
        if (pressed & XINPUT_GAMEPAD_A) return FALSE;
        if (pressed & XINPUT_GAMEPAD_B) {
            g_confirmExit = FALSE;
            play_sfx(SFX_BACK);
        }
        return TRUE;
    }

    /* Confirm Forget Modal */
    if (g_confirmForget) {
        if (pressed & XINPUT_GAMEPAD_A) {
            if (g_btListCount > 0u && g_btSel < (int)g_btListCount && g_ipc.ForgetDevice) {
                g_ipc.ForgetDevice(g_btList[g_btSel].bdAddr);
                if (memcmp(g_btList[g_btSel].bdAddr, g_prefAudio, 6u) == 0) {
                    memset(g_prefAudio, 0, 6u); /* forgotten headset can no longer be the preferred one */
                    settings_save();
                }
                play_sfx(SFX_CONFIRM);
                set_toast(L(S_T_FORGOTTEN));
            }
            g_confirmForget = FALSE;
        } else if (pressed & XINPUT_GAMEPAD_B) {
            g_confirmForget = FALSE;
            play_sfx(SFX_BACK);
        }
        return TRUE;
    }

    /* --- SCREEN_ROOT --- */
    if (g_screen == SCREEN_ROOT) {
        if (nav & XINPUT_GAMEPAD_DPAD_UP)   { g_rootSel = (g_rootSel + 5) % 6; play_sfx(SFX_FOCUS); }
        if (nav & XINPUT_GAMEPAD_DPAD_DOWN) { g_rootSel = (g_rootSel + 1) % 6; play_sfx(SFX_FOCUS); }

        if (pressed & XINPUT_GAMEPAD_A) {
            if (g_rootSel == 0)      go_screen(SCREEN_DEVICES, TRUE);
            else if (g_rootSel == 1) go_screen(SCREEN_AUDIO, TRUE);
            else if (g_rootSel == 2) go_screen(SCREEN_PADS, TRUE);
            else if (g_rootSel == 3) go_screen(SCREEN_REMAP, TRUE);
            else if (g_rootSel == 4) {
                g_testerHoldBStart = 0u;
                go_screen(SCREEN_TESTER, TRUE);
            } else {
                go_screen(SCREEN_OPTIONS, TRUE);
            }
        } else if (pressed & XINPUT_GAMEPAD_B) {
            g_confirmExit = TRUE;
            play_sfx(SFX_FOCUS);
        }
        return TRUE;
    }

    /* Back button returns cleanly to Root on all sub-screens */
    if (pressed & XINPUT_GAMEPAD_B) {
        go_screen(SCREEN_ROOT, FALSE);
        return TRUE;
    }

    /* --- SCREEN_OPTIONS --- */
    if (g_screen == SCREEN_OPTIONS) {
        if (nav & XINPUT_GAMEPAD_DPAD_UP)   { g_optSel = (g_optSel + 8) % 9; play_sfx(SFX_FOCUS); }
        if (nav & XINPUT_GAMEPAD_DPAD_DOWN) { g_optSel = (g_optSel + 1) % 9; play_sfx(SFX_FOCUS); }

        if (g_optSel == 0 && ((pressed & XINPUT_GAMEPAD_A) || (nav & (XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT)))) {
            g_sfxEnabled = g_sfxEnabled ? FALSE : TRUE;
            settings_save();
            play_sfx(SFX_CONFIRM);
            set_toast(g_sfxEnabled ? L(S_T_SFX_ON) : L(S_T_SFX_OFF));
        } else if (g_optSel == 1 && ((pressed & XINPUT_GAMEPAD_A) || (nav & (XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT)))) {
            /* Cycle Automático -> Español -> English -> Português, saved immediately */
            g_langSetting = (nav & XINPUT_GAMEPAD_DPAD_LEFT) ? ((g_langSetting + 3) % 4) : ((g_langSetting + 1) % 4);
            lang_apply();
            settings_save();
            play_sfx(SFX_CONFIRM);
        } else if (g_optSel == 2 && ((pressed & XINPUT_GAMEPAD_A) || (nav & (XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT)))) {
            pref_audio_cycle((nav & XINPUT_GAMEPAD_DPAD_LEFT) ? -1 : 1);
            settings_save();
            play_sfx(SFX_CONFIRM);
        } else if (g_optSel == 3 && ((pressed & XINPUT_GAMEPAD_A) || (nav & (XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT)))) {
            g_audioAutoReconnect = g_audioAutoReconnect ? FALSE : TRUE;
            settings_save();
            play_sfx(SFX_CONFIRM);
        } else if (g_optSel == 6 && (pressed & XINPUT_GAMEPAD_A)) {
            g_updManual    = TRUE;
            g_updDismissed = FALSE; /* a manual check always shows the update dialog */
            Upd_StartCheck();
            play_sfx(SFX_CONFIRM);
        } else if (g_optSel == 7 && (pressed & XINPUT_GAMEPAD_A)) {
            log_copy_start();
            play_sfx(SFX_CONFIRM);
        } else if (g_optSel == 8 && (pressed & XINPUT_GAMEPAD_A)) {
            return FALSE;
        }
        return TRUE;
    }

    if (!g_ipc.loaded) return TRUE;

    /* --- SCREEN_DEVICES --- */
    if (g_screen == SCREEN_DEVICES) {
        if (g_btListCount > 0u) {
            if (nav & XINPUT_GAMEPAD_DPAD_UP) {
                g_btSel = (g_btSel > 0) ? (g_btSel - 1) : ((int)g_btListCount - 1);
                play_sfx(SFX_FOCUS);
            }
            if (nav & XINPUT_GAMEPAD_DPAD_DOWN) {
                g_btSel = (g_btSel + 1) % (int)g_btListCount;
                play_sfx(SFX_FOCUS);
            }
            if (g_btSel < g_btScroll) g_btScroll = g_btSel;
            if (g_btSel >= g_btScroll + DEV_VIS) g_btScroll = g_btSel - (DEV_VIS - 1);
        }
        if (pressed & XINPUT_GAMEPAD_X) {
            if (g_status.scanning && g_ipc.StopScan) {
                g_ipc.StopScan();
                play_sfx(SFX_BACK);
                set_toast(L(S_T_SCAN_STOP));
            } else if (g_ipc.StartScan) {
                g_ipc.StartScan(35u);
                play_sfx(SFX_CONFIRM);
                set_toast(L(S_T_SCAN_START));
            }
        }
        if (g_btListCount > 0u && g_btSel < (int)g_btListCount) {
            const BT360_IPC_DEVICE* d = &g_btList[g_btSel];
            if (pressed & XINPUT_GAMEPAD_A) {
                if (d->isConnected) {
                    play_sfx(SFX_BACK);
                    if (d->deviceClass == BT360_DEV_CLASS_AUDIO && g_ipc.DisconnectAudio) {
                        g_ipc.DisconnectAudio();
                        set_toast(L(S_T_AUDIO_OFF));
                    } else if (g_ipc.DisconnectDevice) {
                        g_ipc.DisconnectDevice(d->bdAddr);
                        set_toast(L(S_T_DEV_OFF));
                    }
                } else {
                    play_sfx(SFX_CONFIRM);
                    if (d->deviceClass == BT360_DEV_CLASS_AUDIO && g_ipc.ConnectAudio) {
                        conn_begin(d->bdAddr, TRUE, TRUE);
                        g_ipc.ConnectAudio(d->bdAddr);
                        set_toast(L(S_T_CONN_AUDIO));
                    } else if (g_ipc.ConnectDevice) {
                        conn_begin(d->bdAddr, FALSE, TRUE);
                        g_ipc.ConnectDevice(d->bdAddr, d->addrType);
                        set_toast(L(S_T_CONN_PAD));
                    }
                }
            } else if (pressed & XINPUT_GAMEPAD_Y) {
                g_confirmForget = TRUE;
                play_sfx(SFX_FOCUS);
            }
        }
    }
    /* --- SCREEN_AUDIO --- */
    else if (g_screen == SCREEN_AUDIO) {
        if (nav & XINPUT_GAMEPAD_DPAD_UP)   { g_audioSel = (g_audioSel + 4) % 5; play_sfx(SFX_FOCUS); }
        if (nav & XINPUT_GAMEPAD_DPAD_DOWN) { g_audioSel = (g_audioSel + 1) % 5; play_sfx(SFX_FOCUS); }

        if (g_audioSel == 0 && g_ipc.SetVolume) {
            DWORD v = g_audioStatus.volume;
            if (nav & XINPUT_GAMEPAD_DPAD_LEFT) {
                v = (v >= 5u) ? (v - 5u) : 0u;
                g_ipc.SetVolume(v);
            } else if (nav & XINPUT_GAMEPAD_DPAD_RIGHT) {
                v = (v <= 95u) ? (v + 5u) : 100u;
                g_ipc.SetVolume(v);
            }
        } else if (g_audioSel == 1 && (pressed & XINPUT_GAMEPAD_A) && g_ipc.SetMute) {
            g_ipc.SetMute(g_audioStatus.muted ? FALSE : TRUE);
            play_sfx(SFX_CONFIRM);
        } else if (g_audioSel == 2 && (pressed & XINPUT_GAMEPAD_A) && g_ipc.SetAudioCapture) {
            g_ipc.SetAudioCapture(g_audioStatus.captureEnabled ? FALSE : TRUE);
            play_sfx(SFX_CONFIRM);
        } else if (g_audioSel == 3 && (pressed & XINPUT_GAMEPAD_A) && g_ipc.PlayTestTone) {
            g_ipc.PlayTestTone();
            play_sfx(SFX_CONFIRM);
            set_toast(L(S_T_MELODY));
        } else if (g_audioSel == 4 && (pressed & XINPUT_GAMEPAD_A) && g_ipc.DisconnectAudio) {
            g_ipc.DisconnectAudio();
            play_sfx(SFX_BACK);
            set_toast(L(S_T_AUDIO_OFF));
        }
    }
    /* --- SCREEN_PADS --- */
    else if (g_screen == SCREEN_PADS) {
        if (nav & XINPUT_GAMEPAD_DPAD_UP)   { g_padSel = (g_padSel + 3) % 4; play_sfx(SFX_FOCUS); }
        if (nav & XINPUT_GAMEPAD_DPAD_DOWN) { g_padSel = (g_padSel + 1) % 4; play_sfx(SFX_FOCUS); }

        if (pressed & XINPUT_GAMEPAD_A) {
            if (g_ports[g_padSel].active && g_ipc.TestRumble) {
                g_ipc.TestRumble((DWORD)g_padSel, 220u, 220u, 600u);
                play_sfx(SFX_CONFIRM);
                set_toast(L(S_T_RUMBLE));
            } else {
                play_sfx(SFX_ERROR);
                set_toast(L(S_NO_PAD_PORT));
            }
        } else if (pressed & XINPUT_GAMEPAD_X) {
            g_remapPort = g_padSel;
            g_testerHoldBStart = 0u;
            go_screen(SCREEN_TESTER, TRUE);
        }
    }
    /* --- SCREEN_REMAP --- */
    else if (g_screen == SCREEN_REMAP) {
        if (gp->bLeftTrigger >= 180u && prev->bLeftTrigger < 120u) {
            g_remapPort = (g_remapPort + 3) % 4;
            reload_edit_profile();
            play_sfx(SFX_FOCUS);
        }
        if (gp->bRightTrigger >= 180u && prev->bRightTrigger < 120u) {
            g_remapPort = (g_remapPort + 1) % 4;
            reload_edit_profile();
            play_sfx(SFX_FOCUS);
        }
        if (nav & XINPUT_GAMEPAD_DPAD_UP) {
            g_remapRow = (g_remapRow > 0) ? (g_remapRow - 1) : (REMAP_TOTAL_ROWS - 1);
            play_sfx(SFX_FOCUS);
        }
        if (nav & XINPUT_GAMEPAD_DPAD_DOWN) {
            g_remapRow = (g_remapRow + 1) % REMAP_TOTAL_ROWS;
            play_sfx(SFX_FOCUS);
        }
        if (g_remapRow < g_remapScroll) g_remapScroll = g_remapRow;
        if (g_remapRow >= g_remapScroll + 9) g_remapScroll = g_remapRow - 8;

        if (g_remapRow < (int)BT360_REMAP_INPUT_COUNT) {
            if (nav & XINPUT_GAMEPAD_DPAD_LEFT) {
                uint8_t cur = g_editProf.btnMap[g_remapRow];
                if (cur == 0u) cur = BT360_IN_NONE;
                else if (cur == BT360_IN_NONE) cur = (uint8_t)(BT360_REMAP_INPUT_COUNT - 1u);
                else cur--;
                g_editProf.btnMap[g_remapRow] = cur;
                play_sfx(SFX_FOCUS);
            } else if (nav & XINPUT_GAMEPAD_DPAD_RIGHT) {
                uint8_t cur = g_editProf.btnMap[g_remapRow];
                if (cur == BT360_IN_NONE) cur = 0u;
                else if (cur >= (uint8_t)(BT360_REMAP_INPUT_COUNT - 1u)) cur = BT360_IN_NONE;
                else cur++;
                g_editProf.btnMap[g_remapRow] = cur;
                play_sfx(SFX_FOCUS);
            } else if (pressed & XINPUT_GAMEPAD_A) {
                if (g_ipc.SetRemapBypass) g_ipc.SetRemapBypass(TRUE);
                g_captureBase  = g_liveRaw;
                g_captureStart = GetTickCount();
                g_capturing    = TRUE;
                play_sfx(SFX_CONFIRM);
            }
        } else if (g_remapRow == 17) {
            if (nav & XINPUT_GAMEPAD_DPAD_LEFT) {
                g_editProf.deadzonePct = (g_editProf.deadzonePct >= 5u) ? (uint8_t)(g_editProf.deadzonePct - 5u) : 0u;
                play_sfx(SFX_FOCUS);
            } else if (nav & XINPUT_GAMEPAD_DPAD_RIGHT) {
                g_editProf.deadzonePct = (g_editProf.deadzonePct <= 25u) ? (uint8_t)(g_editProf.deadzonePct + 5u) : 30u;
                play_sfx(SFX_FOCUS);
            }
        } else {
            uint8_t bit = (uint8_t)(1u << (g_remapRow - 18));
            if ((pressed & XINPUT_GAMEPAD_A) || (nav & (XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT))) {
                g_editProf.flags ^= bit;
                play_sfx(SFX_CONFIRM);
            }
        }

        if (pressed & XINPUT_GAMEPAD_LEFT_SHOULDER) {
            if (g_ports[g_remapPort].active) {
                if (g_ipc.SetRemapBypass) g_ipc.SetRemapBypass(TRUE);
                g_wizardActive  = TRUE;
                g_wizardStep    = 0;
                g_wizardReadyAt = GetTickCount() + 300u;
                g_captureBase   = g_liveRaw;
                play_sfx(SFX_CONFIRM);
            } else {
                play_sfx(SFX_ERROR);
                set_toast(L(S_T_CONNECT_FIRST));
            }
            return TRUE;
        }
        if (pressed & XINPUT_GAMEPAD_X) {
            if (g_ports[g_remapPort].active && g_ipc.ApplyRemapPreset) {
                g_remapPreset = (g_remapPreset + 1) % 3;
                g_ipc.ApplyRemapPreset(g_ports[g_remapPort].deviceId, g_ports[g_remapPort].isUsb, (DWORD)g_remapPreset);
                reload_edit_profile();
                play_sfx(SFX_CONFIRM);
                set_toast(L(S_T_PRESET));
            } else {
                play_sfx(SFX_ERROR);
                set_toast(L(S_T_NEED_PAD));
            }
        }
        if (pressed & XINPUT_GAMEPAD_START) {
            if (g_ports[g_remapPort].active && g_ipc.SetRemapProfile) {
                g_editProf.inUse = 1u;
                g_editProf.isUsb = g_ports[g_remapPort].isUsb;
                memcpy(g_editProf.deviceId, g_ports[g_remapPort].deviceId, 6u);
                g_ipc.SetRemapProfile(&g_editProf);
                play_sfx(SFX_CONFIRM);
                set_toast(L(S_T_SAVED));
            } else {
                play_sfx(SFX_ERROR);
                set_toast(L(S_T_NEED_PAD));
            }
        }
        if (pressed & XINPUT_GAMEPAD_Y) {
            if (g_ports[g_remapPort].active && g_ipc.ResetRemapProfile) {
                g_ipc.ResetRemapProfile(g_ports[g_remapPort].deviceId);
                reload_edit_profile();
                play_sfx(SFX_BACK);
                set_toast(L(S_T_RESET));
            } else {
                play_sfx(SFX_ERROR);
                set_toast(L(S_T_NEED_PAD));
            }
        }
    }

    return TRUE;
}

void __cdecl main(void) {
    XINPUT_STATE   st;
    XINPUT_GAMEPAD prevGp;
    DWORD          lastPollTick = 0;
    BOOL           running = TRUE;

    memset(&prevGp, 0, sizeof(prevGp));
    memset(&g_status, 0, sizeof(g_status));
    memset(g_ports, 0, sizeof(g_ports));
    memset(&g_audioStatus, 0, sizeof(g_audioStatus));
    memset(g_toastMsg, 0, sizeof(g_toastMsg));

    if (!Ui_Init()) {
        return;
    }

    UiSfx_Init();
    mount_hdd1();
    settings_load();
    lang_apply();
    settings_save(); /* publish the resolved language (byte 2) for bt360.xex */
    resolve_ipc();
    install_check_at_start();
    poll_ipc_data();
    reload_edit_profile();
    Upd_StartCheck();

    while (running) {
        DWORD now = GetTickCount();
        DWORD u;
        XINPUT_GAMEPAD curGp;
        BOOL anyPad = FALSE;
        memset(&curGp, 0, sizeof(curGp));

        for (u = 0; u < 4u; u++) {
            memset(&st, 0, sizeof(st));
            if (XInputGetState(u, &st) == ERROR_SUCCESS) {
                if (!anyPad) {
                    curGp = st.Gamepad;
                    anyPad = TRUE;
                }
                if (st.Gamepad.wButtons != 0u ||
                    st.Gamepad.bLeftTrigger > 60u || st.Gamepad.bRightTrigger > 60u ||
                    st.Gamepad.sThumbLX > 12000 || st.Gamepad.sThumbLX < -12000 ||
                    st.Gamepad.sThumbLY > 12000 || st.Gamepad.sThumbLY < -12000) {
                    curGp = st.Gamepad;
                    break;
                }
            }
        }

        if (g_ipc.loaded && g_ipc.GetRawPortState && g_ports[g_remapPort].active) {
            g_liveValid = g_ipc.GetRawPortState((DWORD)g_remapPort, &g_liveRaw, &g_liveMapped);
        } else {
            /* In Tester Mode, also reflect native Xbox 360 controllers seamlessly! */
            g_liveRaw    = curGp;
            g_liveMapped = curGp;
            g_liveValid  = anyPad;
        }

        if (now - lastPollTick >= 150u) {
            lastPollTick = now;
            poll_ipc_data();
            if (g_ipc.loaded) conn_update();
        }

        /* Screenshot: click both sticks (L3 + R3), saved as Hdd1:\blue360_NN.bmp; sound only so the shot stays clean */
        {
            const WORD shot = (WORD)(XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB);
            if ((curGp.wButtons & shot) == shot && (prevGp.wButtons & shot) != shot) {
                static int shotIdx = 1;
                char path[40];
                FILE* probe;
                for (; shotIdx < 100; shotIdx++) {
                    _snprintf_s(path, sizeof(path), _TRUNCATE, "Hdd1:\\blue360_%02d.bmp", shotIdx);
                    probe = fopen(path, "rb");
                    if (probe == NULL) break;
                    fclose(probe);
                }
                if (shotIdx < 100) {
                    Ui_RequestScreenshot(path);
                    shotIdx++;
                    play_sfx(SFX_CONFIRM);
                }
            }
        }

        if (g_logCopy == 1) { /* copying: ignore input so the app can't exit mid-write */ }
        else if (g_instUi != INSTUI_NONE) install_modal_input(&curGp, &prevGp);
        else if (update_modal_active()) update_modal_input(&curGp, &prevGp);
        else running = handle_input(&curGp, &prevGp);
        prevGp = curGp;
        g_frameNum++;

        if (g_logCopy >= 2) { /* background USB copy finished */
            BOOL ok = (g_logCopy == 2);
            InterlockedExchange(&g_logCopy, 0);
            play_sfx(ok ? SFX_CONFIRM : SFX_ERROR);
            set_toast(ok ? L(S_T_LOG_OK) : L(S_T_LOG_FAIL));
        }

        g_slideAnim *= 0.72f;
        if (g_slideAnim > -0.4f && g_slideAnim < 0.4f) g_slideAnim = 0.0f;
        g_volAnim += ((float)g_audioStatus.volume - g_volAnim) * 0.28f;

        Ui_BeginFrame(T->bgBot);
        if (g_screen == SCREEN_ROOT)         draw_screen_root();
        else if (g_screen == SCREEN_DEVICES) draw_screen_devices();
        else if (g_screen == SCREEN_AUDIO)   draw_screen_audio();
        else if (g_screen == SCREEN_PADS)    draw_screen_pads();
        else if (g_screen == SCREEN_REMAP)   draw_screen_remap();
        else if (g_screen == SCREEN_TESTER)  draw_screen_tester();
        else                                 draw_screen_options();
        if (g_instUi != INSTUI_NONE) draw_install_modal();
        else if (update_modal_active()) draw_update_modal();
        if (g_logCopy == 1) draw_log_copy_overlay();
        Ui_EndFrame();
    }

    if (g_ipc.loaded) {
        if (g_ipc.SetRemapBypass) {
            g_ipc.SetRemapBypass(FALSE);
        }
        if (g_ipc.SetAudioCapture && g_audioStatus.captureEnabled) {
            g_ipc.SetAudioCapture((BOOL)2);
            Sleep(30u);
        }
    }
    UiSfx_Shutdown();
    Ui_Shutdown();
    XLaunchNewImage(XLAUNCH_KEYWORD_DEFAULT_APP, 0u);
}
