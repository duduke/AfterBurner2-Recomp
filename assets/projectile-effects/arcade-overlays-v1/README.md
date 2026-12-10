# Arcade Overlays

Mission Complete uses five independent distance frames. Game Over uses seven
unique glyphs at five distances. The two E slots share the same frame IDs.
Each transparent PNG uses twelve texels per native pixel and keeps its native
frame bounds. Gemini Antigravity designed the original glyph contours and
base color treatments to match the HD F-14's metal shading.

The two overlays now have brighter metal faces, recessed bevels, and finer
gold and copper accent lines. All 40 textures keep their original canvas
dimensions and alpha masks, including the smallest distance cels.

The attract-mode extension adds 55 title-letter frames, five title-sphere
frames, 20 Roman II, start, coin and standalone Lock On frames, the two demo
overlays, and one alternate wordmark. The renderer requires the exact
published distance frame before using the attract art. The demo Sight and
badge are restricted to their native palettes.

The attract artwork uses the same brighter faces and cut bevels as the
Mission Complete and Game Over overlays. The title sphere has a clearer rim
and stronger surface highlights. The lettering, prompts and demo graphics
retain their original canvas dimensions and alpha masks at every distance.

The sprite descriptors still drive animation and placement. The presentation
samples the live overlay palette for color modulation, including the rotating
Game Over color bands and the changing attract title colors.

The same toggle loads the 218-tile text atlas in `art/`. It uses a 16×32
grid of 96-pixel cells indexed by the native 9-bit text code. Red stores
the original palette pen and alpha stores coverage. Texels tagged with
blue `0xa5` use green as a light multiplier on that live pen. The bevels
use the same metal finish as the sprite overlays and continue across the
two halves of tall characters. The blank cell at `0x15c` stays transparent.

The attract scoreboard uses `art/attract-scoreboard-atlas.png` under the
same Arcade Overlays toggle. Its 98 visible 96×96 cells and transparent
spacer `0x020` use the same palette-indexed format. There are 47 shared
Best Fighters banner and heading tiles and 51 Antigravity digits, initials
and rank insignia tiles. Attract mode uses the native tilemap pages, scroll
registers, palette banks and per-pixel priority to position and shade them.
