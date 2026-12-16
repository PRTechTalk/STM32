# Host tests

From the repository root, build and run the portable texture engine test:

```sh
cc -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -Ilibrary/gc9a01 -Ilibrary/eyes -Iassets \
  library/gc9a01/gc9a01.c library/eyes/eyes.c assets/studio_blue.c \
  tests/test_eyes_texture.c -o /tmp/test_eyes_texture
/tmp/test_eyes_texture
```

This test uses a simulated panel and delayed DMA reads. It covers buffer ownership,
one and two panels, asymmetric panel layers, fixed iris, no-change skipping,
delta/full-render equality and DMA timeout. Target hardware still needs a visual
check with the actual board, CubeMX2 generated HAL, wiring and display modules.
