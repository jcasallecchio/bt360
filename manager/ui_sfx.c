#include "ui_sfx.h"
#include "ui_sfx_data.h"
#include <xaudio2.h>
#include <stdint.h>
#include <string.h>

#define SFX_VOICES 4u

static IXAudio2*               g_xa      = NULL;
static IXAudio2MasteringVoice* g_master  = NULL;
static IXAudio2SourceVoice*    g_voices[SFX_VOICES];
static UINT                    g_voiceRR = 0u;
static BOOL                    g_ready   = FALSE;

static const int16_t* const g_pcmData[SFX_COUNT] = {
    g_pcm_SFX_FOCUS,
    g_pcm_SFX_PIVOT,
    g_pcm_SFX_CONFIRM,
    g_pcm_SFX_BACK,
    g_pcm_SFX_ERROR
};

static const UINT32 g_lenBytes[SFX_COUNT] = {
    UI_SFX_LEN_SFX_FOCUS   * (UINT32)sizeof(int16_t),
    UI_SFX_LEN_SFX_PIVOT   * (UINT32)sizeof(int16_t),
    UI_SFX_LEN_SFX_CONFIRM * (UINT32)sizeof(int16_t),
    UI_SFX_LEN_SFX_BACK    * (UINT32)sizeof(int16_t),
    UI_SFX_LEN_SFX_ERROR   * (UINT32)sizeof(int16_t)
};

BOOL UiSfx_Init(VOID) {
    WAVEFORMATEX wf;
    HRESULT hr;
    UINT i;

    if (g_ready) return TRUE;
    memset(g_voices, 0, sizeof(g_voices));

    hr = XAudio2Create(&g_xa, 0u, XAUDIO2_DEFAULT_PROCESSOR);
    if (FAILED(hr) || g_xa == NULL) {
        return FALSE;
    }

    hr = IXAudio2_CreateMasteringVoice(g_xa, &g_master, XAUDIO2_DEFAULT_CHANNELS, UI_SFX_SAMPLE_RATE, 0u, 0u, NULL);
    if (FAILED(hr) || g_master == NULL) {
        UiSfx_Shutdown();
        return FALSE;
    }

    memset(&wf, 0, sizeof(wf));
    wf.wFormatTag      = WAVE_FORMAT_PCM;
    wf.nChannels       = 1u;
    wf.nSamplesPerSec  = UI_SFX_SAMPLE_RATE;
    wf.wBitsPerSample  = 16u;
    wf.nBlockAlign     = 2u;
    wf.nAvgBytesPerSec = UI_SFX_SAMPLE_RATE * 2u;

    for (i = 0; i < SFX_VOICES; i++) {
        hr = IXAudio2_CreateSourceVoice(g_xa, &g_voices[i], &wf, 0u, XAUDIO2_DEFAULT_FREQ_RATIO, NULL, NULL, NULL);
        if (FAILED(hr) || g_voices[i] == NULL) {
            UiSfx_Shutdown();
            return FALSE;
        }
        IXAudio2SourceVoice_Start(g_voices[i], 0u, XAUDIO2_COMMIT_NOW);
    }

    g_ready = TRUE;
    return TRUE;
}

VOID UiSfx_Shutdown(VOID) {
    UINT i;
    g_ready = FALSE;
    for (i = 0; i < SFX_VOICES; i++) {
        if (g_voices[i] != NULL) {
            IXAudio2SourceVoice_Stop(g_voices[i], 0u, XAUDIO2_COMMIT_NOW);
            IXAudio2SourceVoice_FlushSourceBuffers(g_voices[i]);
            IXAudio2SourceVoice_DestroyVoice(g_voices[i]);
            g_voices[i] = NULL;
        }
    }
    if (g_master != NULL) {
        IXAudio2MasteringVoice_DestroyVoice(g_master);
        g_master = NULL;
    }
    if (g_xa != NULL) {
        IXAudio2_Release(g_xa);
        g_xa = NULL;
    }
}

VOID UiSfx_Play(UI_SFX_ID id) {
    XAUDIO2_BUFFER buf;
    IXAudio2SourceVoice* v;

    if (!g_ready || id >= SFX_COUNT) return;

    v = g_voices[g_voiceRR];
    g_voiceRR = (g_voiceRR + 1u) % SFX_VOICES;
    if (v == NULL) return;

    IXAudio2SourceVoice_Stop(v, 0u, XAUDIO2_COMMIT_NOW);
    IXAudio2SourceVoice_FlushSourceBuffers(v);

    memset(&buf, 0, sizeof(buf));
    buf.Flags      = XAUDIO2_END_OF_STREAM;
    buf.AudioBytes = g_lenBytes[id];
    buf.pAudioData = (const BYTE*)g_pcmData[id];

    IXAudio2SourceVoice_SubmitSourceBuffer(v, &buf, NULL);
    IXAudio2SourceVoice_Start(v, 0u, XAUDIO2_COMMIT_NOW);
}
