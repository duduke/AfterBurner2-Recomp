# F-14 damage and crash sprites

The five manifests cover the 53 player damage and crash poses at all five
ROM distances. Each PNG has its own physical frame ID and native canvas
registration at 6× scale. The player damage controller determines which
sprites receive this artwork.

The 22 poses shared with normal flight use separately exported copies of
the HD F-14 artwork. When a flight master changes, refresh the corresponding
damage frames at all five distances. Pitch 4 also uses the level master
`0x10140` for tumble roots `0x105f0`, `0x10780`, `0x10910`, `0x10b80`,
`0x10d10`, `0x10ea0` and `0x11030`.

Antigravity
designed the transforms for the other 28 intact poses. The three fuselage
breakup cels were produced with ImageGen using the installed HD F-14's
`pose-10410.png` as the airframe reference. The sequence progresses from
torn wing-root panels to a detached wingtip and concentrated fire around the
right engine. Each breakup cel is banked and fitted to its ROM frame at each
distance with the artwork's proportions preserved. The ROM references are
kept in the ignored local build directory.

The 50 intact poses carry localized wing-root scorch and chipped-metal detail
derived from an ImageGen weathering decal. The detail is registered at every
LOD and preserves each cel's alpha mask. The same damage carries through the
shared flight-angle and steep tumble poses when the damage controller is active.

The debris manifest adds 20 metal overlays across four independently animated
spark cels and their five distance records. ImageGen used the torn wing on
the revised fuselage as the material reference for the wingtip and rib
artwork. The overlays follow the original motion and reflection, with the
underlying spark, fire and smoke cels composited as usual.
