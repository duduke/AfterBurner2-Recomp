# Vulcan and targeting sprites

Gemini Antigravity authored the original tracer and sight artwork. These
manifests bundle the selector-backed cels from the review pack at four pixels
per native pixel, so they fit alongside the other bundled scene packs.

- **Vulcan Tracers** loads five distance records in both the player and enemy
  palettes. The two farthest records are fully transparent.
- **Targeting Sprites** loads 18 aiming-indicator records in both flash colors
  and nine lock-marker records, including the alert used in attract mode.
  The standalone brackets follow the live color of their original pen.

The refined tracers have tapered hot cores in gold and red. The aiming lights
use shaded lenses and cooler metal edges, and the lock brackets use a brighter
grayscale highlight for palette tinting. The 51 visible textures retain their
original alpha masks. The four fully transparent textures are unchanged.

The player shadow shares frame IDs and palette with some lock markers. Only
the native target-lock handler authorizes the lock-marker art. The alternate
ROM artwork with unverified selectors remains in the review export.
