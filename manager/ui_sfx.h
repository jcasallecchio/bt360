#ifndef BT360_UI_SFX_H
#define BT360_UI_SFX_H

#include <xtl.h>

typedef enum _UI_SFX_ID {
    SFX_FOCUS = 0,
    SFX_PIVOT,
    SFX_CONFIRM,
    SFX_BACK,
    SFX_ERROR,
    SFX_COUNT
} UI_SFX_ID;

#ifdef __cplusplus
extern "C" {
#endif

BOOL UiSfx_Init(VOID);
VOID UiSfx_Shutdown(VOID);
VOID UiSfx_Play(UI_SFX_ID id);

#ifdef __cplusplus
}
#endif

#endif /* BT360_UI_SFX_H */
