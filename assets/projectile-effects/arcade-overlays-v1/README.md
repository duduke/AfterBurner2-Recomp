# Arcade Overlays

Mission Complete uses five independent distance frames. Game Over uses seven
unique glyphs at five distances. The two E slots share the same frame IDs.
Each transparent PNG uses twelve texels per native pixel and keeps its native
frame bounds. Gemini Antigravity designed the original glyph contours and
base color treatments to match the HD F-14's metal shading.

The attract-mode extension adds 55 title-letter frames, five title-sphere
frames, 20 Roman II, start, coin and standalone Lock On frames, the two demo
overlays, and one alternate wordmark. The renderer requires the exact
published distance frame before using the attract art. The demo Sight and
badge are restricted to their native palettes.

The sprite descriptors still drive animation and placement. The presentation
samples the live overlay palette for color modulation, including the rotating
Game Over color bands and the changing attract title colors.
