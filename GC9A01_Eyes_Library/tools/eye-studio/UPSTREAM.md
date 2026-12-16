# Eye Studio source and attribution

This local tool includes and adapts drawing code from **Eye Studio by MEUWI**.
The original project is [Meuwi/LCD-Eyes](https://github.com/Meuwi/LCD-Eyes),
licensed under the MIT License.

The upstream version used here is commit
`f8a9392c1a791f6b460ac4e0ff6de477f980e437`. Its original page is preserved at
`upstream/index.html`. The local `index.html` adds an STM32 asset exporter.
`stm32-layers.js` adapts Eye Studio drawing functions for texture baking, and
`stm32-export.js` and the STM32 runtime are project additions.

The MIT license permits reuse and modification when its copyright and
permission notice accompany copies or substantial portions of the software.
The complete upstream notice is in `LICENSE.meuwi`. The asset exporter embeds
the complete notice in each generated `.c` file. Keep that notice and the
`MEUWI` credit when distributing generated assets. Keep `LICENSE.meuwi` when
distributing this tool or any upstream source files.

This project does not claim authorship of the upstream Eye Studio drawing code.
Its local STM32 exporter, asset format, and firmware renderer are identified as
local additions.
