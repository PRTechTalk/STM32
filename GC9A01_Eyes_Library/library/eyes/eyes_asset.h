/** Eye Studio export ABI v1. All arrays are immutable flash data, row-major.
 * RGB565 uint16_t values are native C values; renderer emits HIGH byte first.
 * Textures use a 240x240 logical canvas sampled at texture_size (128 or 240).
 * Background is always full 240x240. A8 masks: 0 transparent, 255 opaque. */
#ifndef EYES_ASSET_H
#define EYES_ASSET_H
#include <stdint.h>
#define EYES_ASSET_VERSION 1U
typedef struct {
  const uint16_t *background, *iris, *shine, *composite;
  const uint8_t *iris_alpha, *pupil_alpha, *shine_alpha, *composite_alpha;
  const int16_t *upper_open, *upper_closed, *lower_open, *lower_closed;
  int16_t pupil_cx, pupil_cy;
  int16_t bounds_x0,bounds_y0,bounds_x1,bounds_y1; /* conservative dynamic bounds, pupil up to 1.5x */
} eyes_asset_panel_t;
typedef struct {
  uint32_t version;
  uint16_t texture_size, lid_color, lash_color, pupil_color, lash_width;
  uint16_t iris_radius, pupil_radius, iris_fixed;
  uint16_t gaze_x, gaze_y, blink_ms, blink_min_ms, blink_max_ms;
  eyes_asset_panel_t panel[2]; /* anatomical left, right, as seen facing the figure */
} eyes_asset_t;
#endif
