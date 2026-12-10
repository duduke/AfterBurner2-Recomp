# HD cast shadow masks

Cast Shadows loads these 15 black RGBA attenuation masks at eight texels
per native sprite pixel. Antigravity designed the opacity treatments.
Each mask retains the source record's canvas and occupied cells.

| Owner | Palette | Native frame IDs |
| --- | --- | --- |
| F-14 shadow | `F1` | `011EA0`, `011EB0`, `011EC0`, `011ED0`, `011EE0` |
| Missile shadow, initial | `2C` | `019040`, `019050`, `019060`, `019070`, `019080` |
| Missile shadow, tracking | `2C` | `018FF0`, `019000`, `019010`, `019020`, `019030` |

The passive sprite decoder supplies the ROM address and source phase for
each native footprint pixel. The original descriptor controls the
footprint, reflection, and LOD. When a marker is above ground, the
renderer moves the footprint as a whole along the measured horizon normal.
Mask alpha applies only on visible ground.
The existing projected F-14 silhouette remains part of Cast Shadows.

The missile frame IDs also serve the explosion pack. Shadow lookup
requires the original shadow owner and palette in addition to the frame ID.
