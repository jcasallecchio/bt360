#include "ui_d3d9.h"
#include "ui_atlas.h"
#include "ui_color_atlas.h"
#include <d3dx9.h>
#include <xgraphics.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef struct _UI_VERTEX {
    float x, y, z, w;
    DWORD color;
    float u, v;
} UI_VERTEX;

#define UI_MAX_QUADS 4096u

static IDirect3D9*                  g_d3d      = NULL;
static IDirect3DDevice9*            g_dev      = NULL;
static IDirect3DVertexDeclaration9* g_vdecl    = NULL;
static IDirect3DVertexShader9*      g_vs       = NULL;
static IDirect3DPixelShader9*       g_psSolid  = NULL;
static IDirect3DPixelShader9*       g_psAtlas  = NULL;
static IDirect3DPixelShader9*       g_psColor  = NULL;
static IDirect3DTexture9*           g_atlasTex = NULL;
static IDirect3DTexture9*           g_colorTex = NULL;

static BOOL  g_widescreen = TRUE;
static float g_bbW        = 1280.0f;
static float g_bbH        = 720.0f;
static float g_scaleX     = 1.0f;
static float g_scaleY     = 1.0f;
static float g_offX       = 0.0f;
static float g_offY       = 0.0f;

static UI_VERTEX g_quadVerts[UI_MAX_QUADS * 4u];
static UINT      g_quadCount  = 0;
static int       g_batchMode  = 0; /* 0=solid, 1=A8 atlas, 2=ARGB color sprites */

static const char g_vsSrc[] =
    "struct VS_IN { float4 pos : POSITION; float4 col : COLOR0; float2 uv : TEXCOORD0; };\n"
    "struct VS_OUT { float4 pos : POSITION; float4 col : COLOR0; float2 uv : TEXCOORD0; };\n"
    "float4 cInvScreen : register(c0);\n"
    "VS_OUT main(VS_IN i) {\n"
    "  VS_OUT o;\n"
    "  o.pos.x = (i.pos.x * cInvScreen.x) * 2.0f - 1.0f;\n"
    "  o.pos.y = 1.0f - (i.pos.y * cInvScreen.y) * 2.0f;\n"
    "  o.pos.z = 0.0f;\n"
    "  o.pos.w = 1.0f;\n"
    "  o.col = i.col;\n"
    "  o.uv  = i.uv;\n"
    "  return o;\n"
    "}\n";

static const char g_psSolidSrc[] =
    "struct PS_IN { float4 col : COLOR0; float2 uv : TEXCOORD0; };\n"
    "float4 main(PS_IN i) : COLOR0 { return i.col; }\n";

/* A8 texture on Xenos samples RGB as 0, so alpha comes from .a while RGB comes strictly from vertex color */
static const char g_psAtlasSrc[] =
    "sampler2D sAtlas : register(s0);\n"
    "struct PS_IN { float4 col : COLOR0; float2 uv : TEXCOORD0; };\n"
    "float4 main(PS_IN i) : COLOR0 {\n"
    "  float a = tex2D(sAtlas, i.uv).a;\n"
    "  return float4(i.col.rgb, i.col.a * a);\n"
    "}\n";

/* Full-color ARGB sprite sheet shader (own glossy A/B/X/Y buttons & Guide button) */
static const char g_psColorSrc[] =
    "sampler2D sColor : register(s0);\n"
    "struct PS_IN { float4 col : COLOR0; float2 uv : TEXCOORD0; };\n"
    "float4 main(PS_IN i) : COLOR0 {\n"
    "  return tex2D(sColor, i.uv) * i.col;\n"
    "}\n";

static VOID flush_batch(VOID) {
    if (g_quadCount == 0 || g_dev == NULL) return;
    if (g_batchMode == 1) {
        IDirect3DDevice9_SetPixelShader(g_dev, g_psAtlas);
        IDirect3DDevice9_SetTexture(g_dev, 0, (IDirect3DBaseTexture9*)g_atlasTex);
    } else if (g_batchMode == 2) {
        IDirect3DDevice9_SetPixelShader(g_dev, g_psColor);
        IDirect3DDevice9_SetTexture(g_dev, 0, (IDirect3DBaseTexture9*)g_colorTex);
    } else {
        IDirect3DDevice9_SetPixelShader(g_dev, g_psSolid);
        IDirect3DDevice9_SetTexture(g_dev, 0, NULL);
    }
    IDirect3DDevice9_DrawPrimitiveUP(g_dev, D3DPT_QUADLIST, g_quadCount, g_quadVerts, sizeof(UI_VERTEX));
    g_quadCount = 0;
}

static VOID push_quad4_mode(
    float x, float y, float w, float h,
    float u0, float v0, float u1, float v1,
    DWORD cTL, DWORD cTR, DWORD cBR, DWORD cBL,
    int mode
) {
    float sx0, sy0, sx1, sy1;
    UI_VERTEX* v;

    if (w <= 0.0f || h <= 0.0f) return;

    if (g_quadCount > 0 && g_batchMode != mode) {
        flush_batch();
    }
    if (g_quadCount >= UI_MAX_QUADS) {
        flush_batch();
    }
    g_batchMode = mode;

    sx0 = g_offX + x * g_scaleX;
    sy0 = g_offY + y * g_scaleY;
    sx1 = g_offX + (x + w) * g_scaleX;
    sy1 = g_offY + (y + h) * g_scaleY;

    v = &g_quadVerts[g_quadCount * 4u];
    v[0].x = sx0; v[0].y = sy0; v[0].z = 0.0f; v[0].w = 1.0f; v[0].color = cTL; v[0].u = u0; v[0].v = v0;
    v[1].x = sx1; v[1].y = sy0; v[1].z = 0.0f; v[1].w = 1.0f; v[1].color = cTR; v[1].u = u1; v[1].v = v0;
    v[2].x = sx1; v[2].y = sy1; v[2].z = 0.0f; v[2].w = 1.0f; v[2].color = cBR; v[2].u = u1; v[2].v = v1;
    v[3].x = sx0; v[3].y = sy1; v[3].z = 0.0f; v[3].w = 1.0f; v[3].color = cBL; v[3].u = u0; v[3].v = v1;
    g_quadCount++;
}

static VOID push_quad4(
    float x, float y, float w, float h,
    float u0, float v0, float u1, float v1,
    DWORD cTL, DWORD cTR, DWORD cBR, DWORD cBL,
    BOOL useAtlas
) {
    push_quad4_mode(x, y, w, h, u0, v0, u1, v1, cTL, cTR, cBR, cBL, useAtlas ? 1 : 0);
}

static VOID push_quad_grad(
    float x, float y, float w, float h,
    float u0, float v0, float u1, float v1,
    DWORD colTop, DWORD colBot, BOOL useAtlas
) {
    push_quad4(x, y, w, h, u0, v0, u1, v1, colTop, colTop, colBot, colBot, useAtlas);
}

static BOOL build_atlas_texture(VOID) {
    D3DLOCKED_RECT lr;
    HRESULT hr;
    uint8_t* raw = NULL;
    UINT src = 0u;
    UINT dst = 0u;
    UINT y;

    raw = (uint8_t*)malloc(UI_ATLAS_RAW_SIZE);
    if (raw == NULL) return FALSE;
    memset(raw, 0, UI_ATLAS_RAW_SIZE);

    /* PackBits RLE decode matching tools/bake_ui_atlas.py */
    while (src < UI_ATLAS_RLE_SIZE && dst < UI_ATLAS_RAW_SIZE) {
        uint8_t ctrl = g_uiAtlasRle[src++];
        if ((ctrl & 0x80u) != 0u) {
            UINT count = (UINT)(ctrl & 0x7Fu) + 3u;
            uint8_t val;
            if (src >= UI_ATLAS_RLE_SIZE) break;
            val = g_uiAtlasRle[src++];
            if (dst + count > UI_ATLAS_RAW_SIZE) count = UI_ATLAS_RAW_SIZE - dst;
            memset(&raw[dst], val, count);
            dst += count;
        } else {
            UINT count = (UINT)ctrl + 1u;
            if (src + count > UI_ATLAS_RLE_SIZE) count = UI_ATLAS_RLE_SIZE - src;
            if (dst + count > UI_ATLAS_RAW_SIZE) count = UI_ATLAS_RAW_SIZE - dst;
            memcpy(&raw[dst], &g_uiAtlasRle[src], count);
            src += count;
            dst += count;
        }
    }

    hr = IDirect3DDevice9_CreateTexture(
        g_dev, UI_ATLAS_W, UI_ATLAS_H, 1u, 0u, D3DFMT_LIN_A8, D3DPOOL_DEFAULT, &g_atlasTex, NULL
    );
    if (FAILED(hr) || g_atlasTex == NULL) {
        free(raw);
        return FALSE;
    }

    hr = IDirect3DTexture9_LockRect(g_atlasTex, 0u, &lr, NULL, 0u);
    if (FAILED(hr)) {
        free(raw);
        return FALSE;
    }

    for (y = 0; y < UI_ATLAS_H; y++) {
        BYTE* rowDst = (BYTE*)lr.pBits + y * (UINT)lr.Pitch;
        memcpy(rowDst, &raw[y * UI_ATLAS_W], UI_ATLAS_W);
    }

    IDirect3DTexture9_UnlockRect(g_atlasTex, 0u);
    free(raw);
    return TRUE;
}

static BOOL build_color_texture(VOID) {
    D3DLOCKED_RECT lr;
    HRESULT hr;
    const UINT rawSize = UI_COLOR_ATLAS_W * UI_COLOR_ATLAS_H * 4u;
    uint8_t* raw = (uint8_t*)malloc(rawSize);
    UINT src = 0u, dst = 0u, y;

    if (raw == NULL) return FALSE;
    memset(raw, 0, rawSize);

    /* PackBits RLE decode matching tools/bake_color_sprites.py */
    while (src < UI_COLOR_RLE_SIZE && dst < rawSize) {
        uint8_t ctrl = g_uiColorAtlasRle[src++];
        if ((ctrl & 0x80u) != 0u) {
            UINT count = (UINT)(257u - (UINT)ctrl);
            uint8_t val;
            if (src >= UI_COLOR_RLE_SIZE) break;
            val = g_uiColorAtlasRle[src++];
            if (dst + count > rawSize) count = rawSize - dst;
            memset(&raw[dst], val, count);
            dst += count;
        } else {
            UINT count = (UINT)ctrl + 1u;
            if (src + count > UI_COLOR_RLE_SIZE) count = UI_COLOR_RLE_SIZE - src;
            if (dst + count > rawSize) count = rawSize - dst;
            memcpy(&raw[dst], &g_uiColorAtlasRle[src], count);
            src += count;
            dst += count;
        }
    }

    hr = IDirect3DDevice9_CreateTexture(
        g_dev, UI_COLOR_ATLAS_W, UI_COLOR_ATLAS_H, 1u, 0u, D3DFMT_LIN_A8R8G8B8, D3DPOOL_DEFAULT, &g_colorTex, NULL
    );
    if (FAILED(hr) || g_colorTex == NULL) {
        free(raw);
        return FALSE;
    }

    hr = IDirect3DTexture9_LockRect(g_colorTex, 0u, &lr, NULL, 0u);
    if (FAILED(hr)) {
        free(raw);
        return FALSE;
    }

    for (y = 0; y < UI_COLOR_ATLAS_H; y++) {
        BYTE* rowDst = (BYTE*)lr.pBits + y * (UINT)lr.Pitch;
        memcpy(rowDst, &raw[y * UI_COLOR_ATLAS_W * 4u], UI_COLOR_ATLAS_W * 4u);
    }

    IDirect3DTexture9_UnlockRect(g_colorTex, 0u);
    free(raw);
    return TRUE;
}

BOOL Ui_Init(VOID) {
    XVIDEO_MODE           vm;
    D3DPRESENT_PARAMETERS d3dpp;
    ID3DXBuffer*          code = NULL;
    HRESULT               hr;
    static const D3DVERTEXELEMENT9 elems[] = {
        { 0,  0, D3DDECLTYPE_FLOAT4,   D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 },
        { 0, 16, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR,    0 },
        { 0, 20, D3DDECLTYPE_FLOAT2,   D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 },
        D3DDECL_END()
    };

    memset(&vm, 0, sizeof(vm));
    XGetVideoMode(&vm);
    g_widescreen = vm.fIsWideScreen ? TRUE : FALSE;

    memset(&d3dpp, 0, sizeof(d3dpp));
    if (g_widescreen) {
        d3dpp.BackBufferWidth  = 1280u;
        d3dpp.BackBufferHeight = 720u;
    } else {
        d3dpp.BackBufferWidth  = 640u;
        d3dpp.BackBufferHeight = 480u;
    }
    d3dpp.BackBufferFormat       = D3DFMT_A8R8G8B8;
    d3dpp.FrontBufferFormat      = D3DFMT_LE_X8R8G8B8;
    d3dpp.BackBufferCount        = 1u;
    d3dpp.MultiSampleType        = D3DMULTISAMPLE_NONE;
    d3dpp.SwapEffect             = D3DSWAPEFFECT_DISCARD;
    d3dpp.EnableAutoDepthStencil = FALSE;
    d3dpp.PresentationInterval   = D3DPRESENT_INTERVAL_ONE;

    g_bbW = (float)d3dpp.BackBufferWidth;
    g_bbH = (float)d3dpp.BackBufferHeight;

    if (g_widescreen) {
        g_scaleX = 1.0f;
        g_scaleY = 1.0f;
        g_offX   = 0.0f;
        g_offY   = 0.0f;
    } else {
        float uni = g_bbW / UI_VIRTUAL_W;
        g_scaleX = uni;
        g_scaleY = uni;
        g_offX   = 0.0f;
        g_offY   = (g_bbH - UI_VIRTUAL_H * uni) * 0.5f;
    }

    g_d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (g_d3d == NULL) return FALSE;

    hr = IDirect3D9_CreateDevice(g_d3d, 0u, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &d3dpp, &g_dev);
    if (FAILED(hr) || g_dev == NULL) return FALSE;

    hr = IDirect3DDevice9_CreateVertexDeclaration(g_dev, elems, &g_vdecl);
    if (FAILED(hr)) return FALSE;

    hr = D3DXCompileShader(g_vsSrc, (UINT)strlen(g_vsSrc), NULL, NULL, "main", "vs_2_0", 0u, &code, NULL, NULL);
    if (FAILED(hr) || code == NULL) return FALSE;
    hr = IDirect3DDevice9_CreateVertexShader(g_dev, (const DWORD*)code->lpVtbl->GetBufferPointer(code), &g_vs);
    code->lpVtbl->Release(code);
    code = NULL;
    if (FAILED(hr)) return FALSE;

    hr = D3DXCompileShader(g_psSolidSrc, (UINT)strlen(g_psSolidSrc), NULL, NULL, "main", "ps_2_0", 0u, &code, NULL, NULL);
    if (FAILED(hr) || code == NULL) return FALSE;
    hr = IDirect3DDevice9_CreatePixelShader(g_dev, (const DWORD*)code->lpVtbl->GetBufferPointer(code), &g_psSolid);
    code->lpVtbl->Release(code);
    code = NULL;
    if (FAILED(hr)) return FALSE;

    hr = D3DXCompileShader(g_psAtlasSrc, (UINT)strlen(g_psAtlasSrc), NULL, NULL, "main", "ps_2_0", 0u, &code, NULL, NULL);
    if (FAILED(hr) || code == NULL) return FALSE;
    hr = IDirect3DDevice9_CreatePixelShader(g_dev, (const DWORD*)code->lpVtbl->GetBufferPointer(code), &g_psAtlas);
    code->lpVtbl->Release(code);
    code = NULL;
    if (FAILED(hr)) return FALSE;

    hr = D3DXCompileShader(g_psColorSrc, (UINT)strlen(g_psColorSrc), NULL, NULL, "main", "ps_2_0", 0u, &code, NULL, NULL);
    if (FAILED(hr) || code == NULL) return FALSE;
    hr = IDirect3DDevice9_CreatePixelShader(g_dev, (const DWORD*)code->lpVtbl->GetBufferPointer(code), &g_psColor);
    code->lpVtbl->Release(code);
    code = NULL;
    if (FAILED(hr)) return FALSE;

    if (!build_atlas_texture()) return FALSE;
    if (!build_color_texture()) return FALSE;

    return TRUE;
}

VOID Ui_Shutdown(VOID) {
    if (g_colorTex) { IDirect3DTexture9_Release(g_colorTex); g_colorTex = NULL; }
    if (g_atlasTex) { IDirect3DTexture9_Release(g_atlasTex); g_atlasTex = NULL; }
    if (g_psColor)  { IDirect3DPixelShader9_Release(g_psColor); g_psColor = NULL; }
    if (g_psAtlas)  { IDirect3DPixelShader9_Release(g_psAtlas); g_psAtlas = NULL; }
    if (g_psSolid)  { IDirect3DPixelShader9_Release(g_psSolid); g_psSolid = NULL; }
    if (g_vs)       { IDirect3DVertexShader9_Release(g_vs); g_vs = NULL; }
    if (g_vdecl)    { IDirect3DVertexDeclaration9_Release(g_vdecl); g_vdecl = NULL; }
    if (g_dev)      { IDirect3DDevice9_Release(g_dev); g_dev = NULL; }
    if (g_d3d)      { IDirect3D9_Release(g_d3d); g_d3d = NULL; }
}

BOOL Ui_IsWidescreen(VOID) {
    return g_widescreen;
}

VOID Ui_BeginFrame(DWORD clearColor) {
    float invScreen[4];
    invScreen[0] = 1.0f / g_bbW;
    invScreen[1] = 1.0f / g_bbH;
    invScreen[2] = 0.0f;
    invScreen[3] = 0.0f;

    IDirect3DDevice9_Clear(g_dev, 0u, NULL, D3DCLEAR_TARGET, clearColor, 1.0f, 0u);
    IDirect3DDevice9_BeginScene(g_dev);

    IDirect3DDevice9_SetRenderState(g_dev, D3DRS_ZENABLE, FALSE);
    IDirect3DDevice9_SetRenderState(g_dev, D3DRS_CULLMODE, D3DCULL_NONE);
    IDirect3DDevice9_SetRenderState(g_dev, D3DRS_ALPHABLENDENABLE, TRUE);
    IDirect3DDevice9_SetRenderState(g_dev, D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    IDirect3DDevice9_SetRenderState(g_dev, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    IDirect3DDevice9_SetRenderState(g_dev, D3DRS_HALFPIXELOFFSET, TRUE);
    IDirect3DDevice9_SetRenderState(g_dev, D3DRS_SCISSORTESTENABLE, FALSE);

    IDirect3DDevice9_SetSamplerState(g_dev, 0u, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    IDirect3DDevice9_SetSamplerState(g_dev, 0u, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    IDirect3DDevice9_SetSamplerState(g_dev, 0u, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    IDirect3DDevice9_SetSamplerState(g_dev, 0u, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);

    IDirect3DDevice9_SetVertexDeclaration(g_dev, g_vdecl);
    IDirect3DDevice9_SetVertexShader(g_dev, g_vs);
    IDirect3DDevice9_SetVertexShaderConstantF(g_dev, 0u, invScreen, 1u);

    g_quadCount = 0;
}

static char g_shotPath[64];

VOID Ui_RequestScreenshot(const char* path) {
    _snprintf_s(g_shotPath, sizeof(g_shotPath), _TRUNCATE, "%s", path ? path : "");
}

static VOID put_le(BYTE* p, DWORD v, int n) {
    int i;
    for (i = 0; i < n; i++) { p[i] = (BYTE)(v & 0xFFu); v >>= 8; }
}

/* Resolve the finished frame out of EDRAM into a linear texture and write it as a 24-bit BMP. */
static VOID save_screenshot(VOID) {
    IDirect3DTexture9* tex = NULL;
    D3DLOCKED_RECT lr;
    UINT w = (UINT)g_bbW, h = (UINT)g_bbH, x, y;
    BYTE hdr[54];
    BYTE* row;
    FILE* fp;

    DWORD* lin;

    /* Resolve always writes the GPU's tiled layout: untile into a plain buffer before writing the BMP */
    if (FAILED(IDirect3DDevice9_CreateTexture(g_dev, w, h, 1u, 0u, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &tex, NULL)) || tex == NULL) return;
    IDirect3DDevice9_Resolve(g_dev, D3DRESOLVE_RENDERTARGET0, NULL, (D3DBaseTexture*)tex, NULL, 0u, 0u, NULL, 0.0f, 0u, NULL);
    IDirect3DDevice9_BlockUntilIdle(g_dev);

    lin = (DWORD*)malloc(w * h * 4u);
    row = (BYTE*)malloc(w * 3u);
    fp  = fopen(g_shotPath, "wb");
    if (lin != NULL && row != NULL && fp != NULL && SUCCEEDED(IDirect3DTexture9_LockRect(tex, 0u, &lr, NULL, D3DLOCK_READONLY))) {
        XGUntileSurface(lin, w * 4u, NULL, lr.pBits, w, h, NULL, 4u);
        memset(hdr, 0, sizeof(hdr));
        hdr[0] = 'B'; hdr[1] = 'M';
        put_le(&hdr[2], 54u + w * h * 3u, 4);
        put_le(&hdr[10], 54u, 4);
        put_le(&hdr[14], 40u, 4);
        put_le(&hdr[18], w, 4);
        put_le(&hdr[22], h, 4);  /* positive height = bottom-up rows */
        put_le(&hdr[26], 1u, 2);
        put_le(&hdr[28], 24u, 2);
        put_le(&hdr[34], w * h * 3u, 4);
        fwrite(hdr, 1, sizeof(hdr), fp);
        for (y = h; y-- > 0u;) {
            const DWORD* src = lin + y * w;
            for (x = 0; x < w; x++) {
                DWORD c = src[x];
                row[x * 3u + 0u] = (BYTE)(c);
                row[x * 3u + 1u] = (BYTE)(c >> 8);
                row[x * 3u + 2u] = (BYTE)(c >> 16);
            }
            fwrite(row, 1, w * 3u, fp);  /* 1280*3 and 640*3 are already 4-byte aligned */
        }
        IDirect3DTexture9_UnlockRect(tex, 0u);
    }
    if (fp != NULL) fclose(fp);
    free(lin);
    free(row);
    IDirect3DTexture9_Release(tex);
}

VOID Ui_EndFrame(VOID) {
    flush_batch();
    if (g_shotPath[0] != '\0') {
        save_screenshot();
        g_shotPath[0] = '\0';
    }
    IDirect3DDevice9_SetRenderState(g_dev, D3DRS_SCISSORTESTENABLE, FALSE);
    IDirect3DDevice9_EndScene(g_dev);
    IDirect3DDevice9_Present(g_dev, NULL, NULL, NULL, NULL);
}

VOID Ui_SetScissor(float x, float y, float w, float h) {
    RECT rc;
    int x0, y0, x1, y1;
    flush_batch();
    x0 = (int)floorf(g_offX + x * g_scaleX + 0.5f);
    y0 = (int)floorf(g_offY + y * g_scaleY + 0.5f);
    x1 = (int)floorf(g_offX + (x + w) * g_scaleX + 0.5f);
    y1 = (int)floorf(g_offY + (y + h) * g_scaleY + 0.5f);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)g_bbW) x1 = (int)g_bbW;
    if (y1 > (int)g_bbH) y1 = (int)g_bbH;
    if (x1 < x0) x1 = x0;
    if (y1 < y0) y1 = y0;
    rc.left   = (LONG)x0;
    rc.top    = (LONG)y0;
    rc.right  = (LONG)x1;
    rc.bottom = (LONG)y1;
    IDirect3DDevice9_SetScissorRect(g_dev, &rc);
    IDirect3DDevice9_SetRenderState(g_dev, D3DRS_SCISSORTESTENABLE, TRUE);
}

VOID Ui_ClearScissor(VOID) {
    flush_batch();
    IDirect3DDevice9_SetRenderState(g_dev, D3DRS_SCISSORTESTENABLE, FALSE);
}

VOID Ui_FillRect(float x, float y, float w, float h, DWORD color) {
    push_quad_grad(x, y, w, h, 0.0f, 0.0f, 1.0f, 1.0f, color, color, FALSE);
}

VOID Ui_FillGradRect(float x, float y, float w, float h, DWORD colTop, DWORD colBot) {
    push_quad_grad(x, y, w, h, 0.0f, 0.0f, 1.0f, 1.0f, colTop, colBot, FALSE);
}

VOID Ui_FillGradRectH(float x, float y, float w, float h, DWORD colLeft, DWORD colRight) {
    push_quad4(x, y, w, h, 0.0f, 0.0f, 1.0f, 1.0f, colLeft, colRight, colRight, colLeft, FALSE);
}

VOID Ui_DrawBorder(float x, float y, float w, float h, float t, DWORD color) {
    if (t <= 0.0f) return;
    Ui_FillRect(x, y, w, t, color);
    Ui_FillRect(x, y + h - t, w, t, color);
    Ui_FillRect(x, y + t, t, h - t * 2.0f, color);
    Ui_FillRect(x + w - t, y + t, t, h - t * 2.0f, color);
}

VOID Ui_DrawMetroTile(float x, float y, float w, float h, DWORD fillTop, DWORD fillBot, DWORD borderCol, BOOL focused, DWORD focusCol) {
    if (focused) {
        DWORD halo = (focusCol & 0x00FFFFFFu) | 0x30000000u;
        Ui_DrawBorder(x - 3.0f, y - 3.0f, w + 6.0f, h + 6.0f, 2.0f, halo);
    }
    Ui_FillGradRect(x, y, w, h, fillTop, fillBot);
    /* Crisp top bevel highlight */
    Ui_FillRect(x + 1.0f, y + 1.0f, w - 2.0f, 1.0f, 0x16FFFFFFu);
    Ui_DrawBorder(x, y, w, h, focused ? 2.0f : 1.0f, focused ? focusCol : borderCol);
}

VOID Ui_DrawIconRect(UINT iconId, float x, float y, float w, float h, DWORD color) {
    const UI_ICON_INFO* ic;
    float u0, v0, u1, v1;
    if (iconId >= UI_ICON_COUNT) return;
    ic = &g_uiIcons[iconId];
    u0 = (float)ic->x / (float)UI_ATLAS_W;
    v0 = (float)ic->y / (float)UI_ATLAS_H;
    u1 = (float)(ic->x + ic->w) / (float)UI_ATLAS_W;
    v1 = (float)(ic->y + ic->h) / (float)UI_ATLAS_H;
    push_quad_grad(x, y, w, h, u0, v0, u1, v1, color, color, TRUE);
}

VOID Ui_DrawIconExact(UINT iconId, float x, float y, DWORD color) {
    const UI_ICON_INFO* ic;
    if (iconId >= UI_ICON_COUNT) return;
    ic = &g_uiIcons[iconId];
    Ui_DrawIconRect(iconId, floorf(x + 0.5f), floorf(y + 0.5f), (float)ic->w, (float)ic->h, color);
}

VOID Ui_DrawIcon(UINT iconId, float x, float y, float size, DWORD color) {
    const UI_ICON_INFO* ic;
    float dw, dh, ox, oy;
    if (iconId >= UI_ICON_COUNT) return;
    ic = &g_uiIcons[iconId];
    if (ic->w >= ic->h) {
        dw = size;
        dh = size * ((float)ic->h / (float)ic->w);
    } else {
        dh = size;
        dw = size * ((float)ic->w / (float)ic->h);
    }
    ox = (size - dw) * 0.5f;
    oy = (size - dh) * 0.5f;
    Ui_DrawIconRect(iconId, x + ox, y + oy, dw, dh, color);
}

VOID Ui_DrawRoL(float x, float y, float size, int playerIdx, BOOL active, DWORD activeCol, DWORD ringCol) {
    Ui_DrawIconRect(UI_ICON_ROL_RING, x, y, size, size, ringCol);
    if (active && playerIdx >= 0 && playerIdx < 4) {
        Ui_DrawIconRect(UI_ICON_ROL_Q1 + (UINT)playerIdx, x, y, size, size, activeCol);
    }
}

VOID Ui_DrawColorSprite(UINT spriteId, float x, float y, float size, DWORD tint) {
    float u0, u1;
    if (spriteId >= 5u) return;
    u0 = (float)(spriteId * UI_COLOR_SPRITE_S) / (float)UI_COLOR_ATLAS_W;
    u1 = (float)((spriteId + 1u) * UI_COLOR_SPRITE_S) / (float)UI_COLOR_ATLAS_W;
    push_quad4_mode(x, y, size, size, u0, 0.0f, u1, (float)UI_COLOR_SPRITE_S / (float)UI_COLOR_ATLAS_H,
                    tint, tint, tint, tint, 2);
}

VOID Ui_DrawColorPad(float x, float y, float w, float h, DWORD tint) {
    push_quad4_mode(x, y, w, h,
                    0.0f, (float)UI_COLOR_SPRITE_S / (float)UI_COLOR_ATLAS_H,
                    (float)UI_COLOR_PAD_W / (float)UI_COLOR_ATLAS_W, 1.0f,
                    tint, tint, tint, tint, 2);
}

VOID Ui_DrawXboxBtn(float x, float y, float size, const char* label, DWORD faceCol) {
    DWORD tint = (faceCol & 0xFF000000u) | 0x00FFFFFFu;
    if (label != NULL) {
        if (label[0] == 'A' && label[1] == '\0') { Ui_DrawColorSprite(UI_SPRITE_A, x, y, size, tint); return; }
        if (label[0] == 'B' && label[1] == '\0') { Ui_DrawColorSprite(UI_SPRITE_B, x, y, size, tint); return; }
        if (label[0] == 'X' && label[1] == '\0') { Ui_DrawColorSprite(UI_SPRITE_X, x, y, size, tint); return; }
        if (label[0] == 'Y' && label[1] == '\0') { Ui_DrawColorSprite(UI_SPRITE_Y, x, y, size, tint); return; }
    }
    Ui_DrawColorSprite(UI_SPRITE_A, x, y, size, tint);
}

VOID Ui_DrawXboxPill(float x, float y, float w, float h, const char* label, DWORD fillCol, DWORD borderCol, DWORD textCol) {
    float lh = Ui_GetFontLineHeight(UI_FONT_CAPTION);
    Ui_FillGradRect(x, y, w, h, fillCol, (fillCol & 0xFF000000u) | (((fillCol >> 1) & 0x007F7F7Fu)));
    Ui_DrawBorder(x, y, w, h, 1.0f, borderCol);
    if (label != NULL && label[0] != '\0') {
        Ui_DrawTextCenter(UI_FONT_CAPTION, x + w * 0.5f, y + (h - lh) * 0.5f - 1.0f, textCol, label);
    }
}

VOID Ui_DrawBattery(float x, float y, uint8_t battInfo, DWORD frameCol, DWORD textCol) {
    BOOL known = (battInfo != 0xFFu);
    BOOL charging = known && ((battInfo & 0x80u) != 0u);
    UINT pct = known ? (UINT)(battInfo & 0x7Fu) : 0u;
    DWORD fillCol;
    float fillW;
    if (pct > 100u) pct = 100u;

    /* Crisp 28x16 battery icon */
    Ui_DrawIconExact(UI_ICON_BATT, x, y, frameCol);

    if (known && pct > 0u) {
        if (charging)      fillCol = 0xFF5DC21Eu;
        else if (pct > 50) fillCol = 0xFF5DC21Eu;
        else if (pct > 20) fillCol = 0xFFE5A00Du;
        else               fillCol = 0xFFD93838u;
        fillW = (18.0f * (float)pct) / 100.0f;
        if (fillW < 2.0f) fillW = 2.0f;
        Ui_FillRect(x + 3.0f, y + 3.0f, fillW, 10.0f, fillCol);
    }

    if (charging) {
        Ui_DrawIconExact(UI_ICON_BOLT, x + 28.0f, y - 2.0f, 0xFF9AF030u);
        Ui_DrawTextF(UI_FONT_CAPTION, x + 44.0f, y - 2.0f, textCol, "%u%%", pct);
    } else if (known) {
        Ui_DrawTextF(UI_FONT_CAPTION, x + 34.0f, y - 2.0f, textCol, "%u%%", pct);
    } else {
        Ui_DrawText(UI_FONT_CAPTION, x + 34.0f, y - 2.0f, frameCol, "--");
    }
}

/* Decode ASCII + UTF-8 Spanish/Portuguese characters matching tools/bake_ui_atlas.py (0..128) */
static UINT decode_glyph(const unsigned char** pp) {
    unsigned char c = **pp;
    (*pp)++;
    if (c >= 0x20u && c <= 0x7Eu) {
        return (UINT)(c - 0x20u);
    }
    if (c == 0xC3u && **pp != 0u) {
        unsigned char c2 = **pp;
        (*pp)++;
        switch (c2) {
            case 0xA1u: return 95u;  /* á */
            case 0xA9u: return 96u;  /* é */
            case 0xADu: return 97u;  /* í */
            case 0xB3u: return 98u;  /* ó */
            case 0xBAu: return 99u;  /* ú */
            case 0xB1u: return 100u; /* ñ */
            case 0x81u: return 101u; /* Á */
            case 0x89u: return 102u; /* É */
            case 0x8Du: return 103u; /* Í */
            case 0x93u: return 104u; /* Ó */
            case 0x9Au: return 105u; /* Ú */
            case 0x91u: return 106u; /* Ñ */
            case 0xBCu: return 107u; /* ü */
            case 0x9Cu: return 108u; /* Ü */
            case 0x97u: return 114u; /* × */
            case 0xA3u: return 115u; /* ã */
            case 0xB5u: return 116u; /* õ */
            case 0xA7u: return 117u; /* ç */
            case 0xA2u: return 118u; /* â */
            case 0xAAu: return 119u; /* ê */
            case 0xB4u: return 120u; /* ô */
            case 0xA0u: return 121u; /* à */
            case 0x83u: return 122u; /* Ã */
            case 0x95u: return 123u; /* Õ */
            case 0x87u: return 124u; /* Ç */
            case 0x82u: return 125u; /* Â */
            case 0x8Au: return 126u; /* Ê */
            case 0x94u: return 127u; /* Ô */
            case 0x80u: return 128u; /* À */
            default:    return 31u;  /* '?' */
        }
    }
    if (c == 0xC2u && **pp != 0u) {
        unsigned char c2 = **pp;
        (*pp)++;
        if (c2 == 0xBFu) return 109u; /* ¿ */
        if (c2 == 0xA1u) return 110u; /* ¡ */
        if (c2 == 0xB0u) return 111u; /* ° */
        return 0u;
    }
    if (c == 0xE2u && (*pp)[0] == 0x80u && (*pp)[1] == 0xA2u) {
        (*pp) += 2;
        return 112u; /* • */
    }
    if (c == 0xE2u && (*pp)[0] == 0x86u && (*pp)[1] == 0x94u) {
        (*pp) += 2;
        return 113u; /* ↔ */
    }
    return 0u;
}

static int find_kern(UINT fontId, UINT prevIdx, UINT curIdx) {
    const UI_FONT_INFO* f = &g_uiFonts[fontId];
    UINT i;
    UINT end = f->kernStart + f->kernCount;
    if (prevIdx >= UI_GLYPH_COUNT || curIdx >= UI_GLYPH_COUNT) return 0;
    for (i = f->kernStart; i < end && i < UI_KERN_COUNT; i++) {
        if (g_uiKernPairs[i].leftIdx == (uint8_t)prevIdx &&
            g_uiKernPairs[i].rightIdx == (uint8_t)curIdx) {
            return (int)g_uiKernPairs[i].delta;
        }
    }
    return 0;
}

float Ui_GetFontLineHeight(UINT fontId) {
    if (fontId >= UI_FONT_COUNT) fontId = UI_FONT_BODY;
    return (float)g_uiFonts[fontId].lineHeight;
}

float Ui_MeasureText(UINT fontId, const char* text) {
    const unsigned char* p = (const unsigned char*)text;
    float w = 0.0f;
    UINT prevIdx = UI_GLYPH_COUNT;
    if (text == NULL) return 0.0f;
    if (fontId >= UI_FONT_COUNT) fontId = UI_FONT_BODY;
    while (*p != 0u) {
        UINT idx;
        if (*p == '\n') break;
        idx = decode_glyph(&p);
        if (idx < UI_GLYPH_COUNT) {
            if (prevIdx < UI_GLYPH_COUNT) {
                w += (float)find_kern(fontId, prevIdx, idx);
            }
            w += (float)g_uiGlyphs[fontId][idx].adv;
            prevIdx = idx;
        }
    }
    return w;
}

VOID Ui_DrawText(UINT fontId, float x, float y, DWORD color, const char* text) {
    const unsigned char* p = (const unsigned char*)text;
    const UI_FONT_INFO* fi;
    float cx = floorf(x + 0.5f);
    float cy = floorf(y + 0.5f);
    UINT prevIdx = UI_GLYPH_COUNT;

    if (text == NULL) return;
    if (fontId >= UI_FONT_COUNT) fontId = UI_FONT_BODY;
    fi = &g_uiFonts[fontId];

    while (*p != 0u) {
        UINT idx;
        const UI_GLYPH_INFO* g;
        if (*p == '\n') {
            p++;
            cx = floorf(x + 0.5f);
            cy += (float)fi->lineHeight;
            prevIdx = UI_GLYPH_COUNT;
            continue;
        }
        idx = decode_glyph(&p);
        if (idx >= UI_GLYPH_COUNT) continue;
        g = &g_uiGlyphs[fontId][idx];

        if (prevIdx < UI_GLYPH_COUNT) {
            cx += (float)find_kern(fontId, prevIdx, idx);
        }

        if (g->w > 0u && g->h > 0u) {
            float gx = floorf(cx + (float)g->bx + 0.5f);
            float gy = floorf(cy + (float)fi->ascent + (float)g->by + 0.5f);
            float u0 = (float)g->x / (float)UI_ATLAS_W;
            float v0 = (float)g->y / (float)UI_ATLAS_H;
            float u1 = (float)(g->x + g->w) / (float)UI_ATLAS_W;
            float v1 = (float)(g->y + g->h) / (float)UI_ATLAS_H;
            push_quad_grad(gx, gy, (float)g->w, (float)g->h, u0, v0, u1, v1, color, color, TRUE);
        }
        cx += (float)g->adv;
        prevIdx = idx;
    }
}

VOID Ui_DrawTextF(UINT fontId, float x, float y, DWORD color, const char* fmt, ...) {
    char buf[256];
    va_list args;
    va_start(args, fmt);
    _vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, args);
    va_end(args);
    Ui_DrawText(fontId, x, y, color, buf);
}

VOID Ui_DrawTextCenter(UINT fontId, float cx, float y, DWORD color, const char* text) {
    float w = Ui_MeasureText(fontId, text);
    Ui_DrawText(fontId, floorf(cx - w * 0.5f + 0.5f), y, color, text);
}

VOID Ui_DrawTextRight(UINT fontId, float rx, float y, DWORD color, const char* text) {
    float w = Ui_MeasureText(fontId, text);
    Ui_DrawText(fontId, floorf(rx - w + 0.5f), y, color, text);
}
