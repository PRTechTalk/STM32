/** @file Texture-based eyes. No HAL, heap, hardware initialization or RTOS dependency. */
#ifndef EYES_H
#define EYES_H
#include "gc9a01.h"
#include "eyes_asset.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { int16_t x,y; uint16_t blink,pupil; } eyes_pose_t; /* blink 0..256; pupil Q8 128..384 */
typedef struct { const eyes_asset_t *asset; uint8_t panel_mask,fps; bool automatic; } eyes_config_t;
typedef struct { uint32_t frames,last_frame_us; uint64_t service_us; } eyes_stats_t;
/** One active pair; call after GC9A01_Init. 1..60 fps, LEFT or BOTH.
 * Assets must remain in readable flash for the lifetime of the renderer. */
gc9a01_status_t Eyes_Init(const eyes_config_t *config);
/** Draw at most one 8-row strip and/or submit one DMA per call. Never waits for DMA.
 * Call from one task/main loop, not an ISR. Small command transfers are blocking.
 * Shared SPI must remain reserved for this renderer until Eyes_IsIdle(). */
gc9a01_status_t Eyes_Process(void);
/** Automatic=false: set synchronized pose before a new frame. Returns INVALID_ARGUMENT
 * for invalid ranges. Pose is frozen at frame start, so changes never tear a frame. */
gc9a01_status_t Eyes_SetPose(eyes_pose_t pose);
/** Change asset only when idle; invalidates all previous pixels. */
gc9a01_status_t Eyes_SetAsset(const eyes_asset_t *asset);
bool Eyes_IsIdle(void);
/** True if immediate useful work exists; false while waiting for DMA or next frame.
 * Bare-metal applications may sleep on interrupts when false. */
bool Eyes_NeedsService(void);
const eyes_stats_t *Eyes_GetStats(void);
#ifdef __cplusplus
}
#endif
#endif
