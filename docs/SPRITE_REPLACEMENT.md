# Sprite registration reference

Start with [Using and creating sprite packs](SPRITE_PACKS.md) for the menu,
custom mapping files and a working example.

## Registered HD player-aircraft packs

The [Antigravity F-14 pack](../assets/player-aircraft/antigravity-f14-v1/README.md)
supplies 22 HD flight poses, including three detailed top views for pitch 4.

```sh
./afterburner2 --player-aircraft assets/player-aircraft/antigravity-f14-v1/antigravity-f14.aircraft
```

Build and launch the opt-in neutral/gentle-bank pack:

```sh
python3 tools/workflow.py run native-release -j 4
./build/afterburner2-release --player-aircraft assets/player-aircraft/neutral-gentle-v1.aircraft
```

The [F-14D Super Tomcat pack](../assets/player-aircraft/super-tomcat-v1/README.md)
uses the supplied Gemini reference sheet's pixel art for the same level-flight
and gentle-bank slots.
Pass `assets/player-aircraft/super-tomcat-v1/super-tomcat.aircraft` to
`--player-aircraft` to select it.

Omit `--player-aircraft` to use the saved player choice. The command-line
option overrides this category for the current launch. Normal coin/start, input and gameplay remain ROM-owned.

The two-pose packs contain neutral flight and the first gentle bank at the same
pitch. A full pack supplies all 22 unique flight roots across the five pitch
tables and 11 signed bank selections. Supply one image per root. The ROM reuses
bank roots in both directions and applies hardware reflection. Each root covers
its five ROM LOD records. Unlisted flight poses and unmatched descriptors use
the original artwork. Carrier, crash and afterburner art have separate toggles.
The original single-image option remains
supported, with its neutral-only mapping and automatic alpha bounds:

```sh
./build/afterburner2-release --player-aircraft assets/player-aircraft/level-flight-hd-v1.png
```

## Registered pack format

A `.aircraft` file is UTF-8 text starting with `aircraft-pack 1`. Blank lines and
lines starting with `#` are ignored. Image paths are quoted and relative to the
manifest directory. The supplied [pack](../assets/player-aircraft/neutral-gentle-v1.aircraft)
is an editable example; it contains artist registration and ROM identifiers,
without ROM pixels or copied gameplay tables.

```text
pose ROOT "IMAGE" SX SY SW SH BASE_W BASE_H ART_PIVOT_X ART_PIVOT_Y NATIVE_PIVOT_X NATIVE_PIVOT_Y SCALE_X SCALE_Y
nozzle ROOT "NAME" ART_X ART_Y NATIVE_X NATIVE_Y
align-exhaust ROOT
palette ROOT PALETTE
lod ROOT FRAME NATIVE_PIVOT_X NATIVE_PIVOT_Y SCALE_X SCALE_Y
```

`pose` defines the fixed source rectangle in image pixels, reference-frame
dimensions, a corresponding point in the image and reference frame, and image
pixels per reference-frame unit along each axis. These points determine stable
placement; alpha bounds are never recomputed for a pack. The supplied neutral
entry freezes the accepted PNG preview's registration. The bank source keeps
its authored canvas and explicitly positions its reference point.

`nozzle` annotates corresponding points in image and reference coordinates.
`align-exhaust` opts a pose into presentation-only attachment using its
`left` and `right` nozzles. The renderer identifies the original flame pair,
projects the authored nozzles at the active LOD and reflection, and moves each
flame's visible base to the matching point. The board continues to publish the
same flame sprites and timing. Unmatched pairs retain Original.

For wing condensation, add three more `nozzle` point annotations to each
aligned player pose. Place `wing-left` and `wing-right` on the outer wing
panels and `forward` on the fuselage near the nose. Use the unmirrored image.
The renderer projects the three art points with the pose and directs vapor
from the wings along the line from the forward point to the engine midpoint.
The **Wing Condensation** switch also enables a vapor layer over the
fuselage near top speed. A pose missing any of these three annotations
still supports exhaust, engine glow and heat but omits condensation.
The glow uses the aligned left and right nozzles during gameplay and
brightens at full throttle. **Engine Heat** controls background distortion
independently.

`lod` is
optional and uses the matched
LOD's native source-pixel units. Missing overrides use the base pose's normalized
registration; an override whose pivot does not fit the actual ROM LOD also uses
that default. `palette` restricts a scene pose to one hardware palette ID from
0 to 255. All annotations follow their `pose`. Duplicate roots within a
manifest are rejected. Separate scene packs may share a root if each
registration specifies a different palette.

Loads are transactional: a failed image or manifest reload retains all previous
textures, registrations and admitted roots. Bounds are 64 KiB per manifest,
64 poses, eight nozzle annotations and 64 LOD overrides per pose, images through
4096×4096, and 96 Mi source pixels across scene manifests and 20 Mi separately for damage.
The player loads separately with its own 96 Mi allowance. A 22-pose set at 1440×564 per image fits both budgets. Scale is finite and
within 1/4096..4096 pixels per reference unit. Paths cannot escape the pack
directory, including through symlinks. Software rendering counts all four cached
image orientations against the budget; those copies preserve HD linear sampling
when SDL's software reflection path would downsample a logical ownership row.
No image copying or orientation allocation occurs during gameplay rendering.
Software row endpoints also align to physical pixel ownership so fractional
window sizes do not leave cracks or blend adjacent strips twice. Source checks
include 522-wide 21:9: endpoint multiplication follows SDL's float arithmetic
and integer viewport origin, including exact pixel-center ties.

For a full set, use the original reference sheet's Sub CPU frame addresses as
the `ROOT` values and list each distinct address once. `BASE_W` and `BASE_H`
come from that root's frame in `build/sprites/mapping.json`, generated by
`python3 tools/workflow.py run extract-sprites`. If the full canvas corresponds
to the native frame, set the registration points to the centers of their
respective frames and the scales to `SW / BASE_W` and `SH / BASE_H`. Use the
explicit pivot and bounds fields when the authored canvas has different padding.

## Identity and presentation contract

Main `$99BE..$9A48` selects signed bank `-5..5` and one of five pitch tables from
`$28C94`. The neutral pitch-2/bank-0 entry points to Sub `$100A0`; banks -1/+1
both point to `$10230`. Repeated signed selections are deduplicated, and signed
bank pairs must agree on their root before they are admitted. The normal
aircraft palette is `$F2`; exhaust uses `$80`. The presentation adapter reads
the identity and LOD offsets from the user's ROM at runtime. It does not infer
identity from screen position, palette alone, or a sprite-list slot.

`WideScene` supplies a separate underlay, per-clip aircraft rectangles and native
ownership masks. Accepted aircraft descriptors are omitted from the underlay;
later sprites and tile/text priority clip the HD draw. Descriptor placement,
zoom and flips come from the original hardware list. Ambiguous/unsupported
descriptors fall back to native art. Fullcolor replacement art cannot reproduce
palette effect pens; overlapping later shadow effects, or later effects whose
translucency option is enabled, conservatively retain the native aircraft for
that clip. This avoids blending effects against an aircraft-free underlay.
In high-refresh mode, the renderer can draw a paired opaque exhaust layer with
the aircraft so camera reprojection leaves it attached. It uses the completed
board pose when the flame order or viewport edge prevents detachment.
With detached Sharp/Custom HUD text, priority-3 aircraft descriptors also retain
Original because authored glyph/aircraft alpha can differ from native coverage.
The observed active-flight aircraft uses priority 1 and remains supported.
The original board RGB, audio, timing and
sprite feedback remain authoritative and unchanged.

The frontend draws RGBA art at output resolution before CRT presentation.
Pack source rectangles preserve fixed authored padding; only the legacy image
option auto-trims alpha. RGB is premultiplied before filtering to retain
antialiased edges. The authored PNG is preserved.
This RGBA prototype uses its authored colors; it does not reproduce native
aircraft palette animation or recoloring.
The default registration scales to each native LOD extent. Production work
still needs nozzle/pivot review and appropriate LOD art, rather than assuming
one image is final at every size. Aircraft whose complete rectangle crosses
the native 320-column safe area retain Original: the present HD ownership mask
cannot represent a widescreen overhang without losing underlying margin pixels.

## Sprite Replacements submenu

Open **Settings → Graphics → Sprite Replacements → Select Sprite Pack**.
**HD Complete** loads all seven enemy families alongside the detailed
Antigravity F-14 and the rest of the bundled art. Use **Advanced** to
change individual categories. Enabled clouds, trails, explosions and flames blend over the HD aircraft
when their sprite order places them in front.
**F-14 Damage & Crash** controls the matching damage, tumble and breakup art.
Set **Ground Targets** to **HD** to replace the scoring ground targets.
This setting can be used alongside any enemy aircraft pack. The choices apply
when you resume and are saved in the frontend settings. A command-line aircraft
pack overrides its corresponding aircraft row for that launch.

## HD enemy aircraft

Use the [Antigravity enemy jet pack](../assets/enemy-aircraft/antigravity-v1/README.md)
to replace the 35 `sub_011530` poses in arcade flight or a custom stage. The
detailed repaint retains each pose's transparency, bank and distance
registrations.

```sh
./afterburner2 --stage 7 --enemy-aircraft assets/enemy-aircraft/antigravity-v1/enemy-jet.aircraft
```

The [head-on enemy pack](../assets/enemy-aircraft/head-on-v1/README.md) replaces
the seven nose-facing `sub_01e7e0` poses in Stage 1 with detailed metal and
canopy shading on the original silhouettes.

```sh
./afterburner2 --stage 1 --enemy-aircraft assets/enemy-aircraft/head-on-v1/head-on.aircraft
```

The four alternate fixed-wing packs add detailed metal, canopy and exhaust
shading to 65 poses, using the original silhouettes and LOD registrations.
Run the example stage with its manifest passed to `--enemy-aircraft`.

| ROM family | Poses | Example stage | Manifest |
| --- | ---: | ---: | --- |
| `sub_01e5b0` | 7 | 12 | [enemy.aircraft](../assets/enemy-aircraft/sub-01e5b0-v1/enemy.aircraft) |
| `sub_018af0` | 16 | 2 | [enemy.aircraft](../assets/enemy-aircraft/sub-018af0-v1/enemy.aircraft) |
| `sub_019a40` | 21 | 7 | [enemy.aircraft](../assets/enemy-aircraft/sub-019a40-v1/enemy.aircraft) |
| `sub_019cc0` | 21 | 7 | [enemy.aircraft](../assets/enemy-aircraft/sub-019cc0-v1/enemy.aircraft) |
| `sub_018000` (helicopters) | 20 | 18 | [helicopter.aircraft](../assets/enemy-aircraft/helicopter-v1/helicopter.aircraft) |

The helicopter repaint adds detailed metal, glass, and rotor shading to the
20 poses while retaining the original blade silhouettes and distance records.

`--enemy-aircraft` accepts the same registered pack format as `--player-aircraft`.
Both options can be active together. Main `$34DE8` selects the tail-view
poses, `$37E2` supplies the head-on row at `$4116`, and Main `$2757E` supplies
the alternate bank rows for the other four fixed-wing families. Main `$35088`
selects the helicopter elevation and bank rows. Sub `$9E4`
selects among the five distance frames per pose. Descriptor zoom,
origin and reflections drive the RGBA draw, including left/right banks and
widescreen anchors. The integrated and snapshot renderers use the same HD
compositor. Original sprite pixels are retained for unrecognized descriptors
and under later native sprite effects, with tile and HUD priority respected.
The RGBA layer moves with camera interpolation in the optional 120 Hz mode.

Run `python3 tools/workflow.py run test-enemy-aircraft` with the local ROM set
to verify all seven packs, their five distance records per pose, reflected and reversed
draws, widescreen placement and native occlusion. Under `--profile`, the game
also reports the enemy frames and orientations encountered during flight.

## HD ground targets

The [ground-target pack](../assets/ground-targets/antigravity-v1/ground-targets.aircraft)
covers the 11 scoring target families used in Stages 5, 8, 13, and 17. Enable
it with **Ground Targets** in **Settings → Graphics → Sprite Replacements → Advanced**.
The detailed textures add weathered steel and concrete, stitched canvas,
and vehicle hardware. The two shared truck families retain their distinct
scoring and ground-service liveries.
The matcher reads the graphics pointers through the Main ROM object table at
`$3F000` and resolves the five distance records per family through Sub `$9E4`.

All 55 frame IDs have individual registration against the original visible
bounds. Each family shares a single HD texture across its five records. The
pack uses the descriptor's zoom, anchor and reflections and the existing
sprite ownership masks, including priority relative to HD enemy aircraft.

## F-14 recovery after a crash

**Player Aircraft → HD F-14** covers the airframe as it returns from below
the screen. It uses the existing pose art and keeps the native zoom, sprite
priority, and HUD layering as the enlarged jet crosses the viewport edges.

## HD tanker and carrier

**Player Aircraft → HD F-14** uses the detailed Super Tomcat art for the
carrier launch and the refueling airframe. The carrier uses three poses from
the flight pack and shades them with the live palette's hull highlight. The
refueling handler selects ten roots already in the F-14 pack. The renderer
uses the published frame, including its bank and distance record, and reads
the live hull highlight to shade the HD art for the three alternate
palettes. **Refueling Tanker** continues to control the tanker and boom art.

In **Settings → Graphics → Sprite Replacements → Advanced**, enable **Refueling Tanker**
or **Aircraft Carrier** independently. Both default to **Original**.

The [tanker pack](../assets/rearm/antigravity-v1/tanker.aircraft) uses the first
Antigravity design with weathered panel work, detailed turbine housings, and
machined boom fittings. The new paint retains the original transparency and
registration of all 12 textures. The game flips the same wing for the opposite
side and chooses among the ten boom cels using the original refueling sequence.
The [carrier pack](../assets/rearm/antigravity-v1/carrier.aircraft)
uses one HD hull texture registered to all five arcade distance frames.
The 1920×944 carrier artwork adds weathered deck plating, cable anchors,
catwalks, bridge glazing, radar bracing, and hull vents. Its transparent
bounds and all five native pivots retain the previous registration. Close
passes use the same HD texture when the hull is clipped by the viewport.
These options apply to the arcade sprites, including stages that reuse them.
Custom-stage packages can also supply their own deck artwork.

## HD ground service

Enable **Ground Service** in **Settings → Graphics → Sprite Replacements → Advanced** for
the walking crew, fuel and missile trucks, dispatch motorcycle and chase car.
The [ground-service pack](../assets/ground-service/antigravity-v1/ground-service.aircraft)
has 12 base poses and four smaller distance records per pose. The detailed
textures add stitched flight-deck gear, weathered truck hardware and
paintwork, and detailed wheels and vents while retaining the revised
arcade-inspired motorcycle and chase car. The additional standing crew group
is registered, though no live arcade selector has been identified.

During landing and rearm, the service palette selects the **Ground Service**
truck textures. The scoring-object palette selects the **Ground Targets**
textures for the same two ROM truck families. Both toggles default to
**Original** and can be enabled independently.

## HD trees and buildings

Enable **Scenery** under **Settings → Graphics → Sprite Replacements → Advanced**. It
defaults to **Original** and works alongside **Ground Targets** and
**Ground Service**. The bundled art covers 29 tree, foliage and architectural
families with 131 bank textures and 655 original frame registrations. The
detailed textures add layered leaf clusters, bark, masonry, roof materials and
weathering. The ROM still chooses the bank, mirror flags and distance record.

The five [scenery manifests](../assets/scenery/antigravity-v1/) normalize the
HD art to each ROM record's visible bounds. The shipped textures use a
320-pixel maximum dimension so the scenery can load alongside the other
bundled sprite packs. Each family uses one representative colorway across
its native palette variants. Five architecture families have indexed artwork
but no placement in the standard stage scenery streams.

## HD terrain and atmospheric scenery

The same **Scenery** toggle also covers 14 additional families with 46 bank
textures and 230 ROM frame registrations. The [rocks](../assets/scenery/antigravity-v1/rocks.aircraft),
[terrain props](../assets/scenery/antigravity-v1/terrain-props.aircraft), and
[water and atmosphere](../assets/scenery/antigravity-v1/water-and-atmosphere.aircraft)
manifests cover cliffs, boulders, timber and stone barriers, pools, sea
patches, clouds, and several small ambient sprites. The detailed artwork
adds eroded rock layers, wood grain, individual masonry joints, water
ripples, and softer cloud edges.

The game selects native banks, reflections and distance records. At the
one-dot gravel and surface-speck LODs, the registrations sample a single
authored fleck. **Transparency → Clouds** also applies to the HD cloud
banks. The indexed rock-rimmed pool has no verified standard stage placement.
With trees and buildings, **Scenery** covers 885 frame registrations.

## HD missiles and explosions

In **Settings → Graphics → Sprite Replacements → Advanced**, **Missiles** switches the
player and enemy projectiles and missile smoke. **Explosions** switches the
blast, impact, and burst or crash debris art. The two saved options default to
Original and work with the player, enemy aircraft, and ground-target packs.
The refined art adds brushed metal, recessed nozzles, and more detailed
fire, smoke and spray. Existing Transparency settings still apply to the
missile trails and explosions they cover.

The [missile manifest](../assets/projectile-effects/antigravity-v1/missiles.aircraft)
registers 115 frames, and the
[explosion manifest](../assets/projectile-effects/antigravity-v1/explosions.aircraft)
registers 280. The 79 authored textures retain separate pivots and scales for the
five ROM distance records. The bundled textures use a 320-pixel maximum
dimension so both packs fit alongside the aircraft and ground art.

The presentation observer retains the selected Sub ROM frame and the source
object's role. The frame disambiguates launch sprites whose five LOD records
share pixels. The source role distinguishes crash flashes from missile
shadows that use the same frames and palette. Shadow requests stay in the
original sprite composition. The original hardware descriptors still control
placement, reflection, and sprite order.

## HD afterburner flames

**Settings → Graphics → Sprite Replacements → Advanced → Afterburner Flames** selects
**Original** or **HD**, independently of the player airframe. The two
[exhaust manifests](../assets/projectile-effects/afterburner-v1/) ship 90 PNGs
at six pixels per native pixel. Each physical frame ID carries its own canvas
and nozzle point, including frames shared by multiple distance records.

The ROM selects the left and right flames, phase, bank, reflection and LOD.
With a nozzle-registered player pack, the flame's registered mouth follows
the corresponding airframe nozzle. In the optional high-refresh mode the
aligned pair moves with the aircraft.

For the bundled HD F-14, the two manifests use `plume-1` and `plume-2`
as nozzle names. These select the corresponding generated exhaust profile
when a `forward` point and both engine nozzles are available. The jets
share the axis from the forward point to the midpoint between nozzles.
Each starts at its own nozzle. A custom manifest can use `flame` instead
to display its own PNG unchanged. With Original airframe art, the flame
draws use the stock sprite positions. The separate **Transparency Effects →
Afterburner** setting still applies at full throttle.

## HD Vulcan tracers and targeting sprites

**Settings → Graphics → Sprite Replacements → Advanced** has independent **Vulcan
Tracers** and **Targeting Sprites** toggles. The
[Vulcan and targeting pack](../assets/projectile-effects/vulcan-targeting-v1/)
covers 32 ROM frame IDs and 55 palette registrations. The five Vulcan
distance records use separate player and enemy colors, and the two farthest
records stay blank. Keep the two player rounds in separate halves of each
cel. The renderer reduces their size and aligns the pair with the HD
aircraft's wing axis around the original shot center. Enemy fire keeps its
own presentation. The targeting pack includes both aiming flash colors,
the animated lock brackets, and the alternate lock alert. The brackets
follow the live arcade palette.

Lock marker ownership comes from the native request handler. Draws of the
same frame and palette by the player shadow stay in the hardware sprite
composition. Mirroring, scale, triggering and timing come from the original
descriptors.

## HD F-14 damage and crash

**Settings → Graphics → Sprite Replacements → Advanced → F-14 Damage & Crash** defaults
to **Original**. The [damage pack](../assets/projectile-effects/f14-damage-v1/)
contains 50 intact damage and tumble poses and three fuselage breakup poses.
Each pose has an individual PNG for each of the five ROM distance records,
for 265 images at six pixels per native pixel.

The three breakup poses use the HD F-14 airframe as their visual reference.
They show progressive wing-root damage, exposed structure and a detached
wingtip while keeping the canopy, twin tails and exhaust nozzles visible.
The same toggle adds 20 metal overlay textures across four spark cels and
five distances. These fragments follow the native companion tracks while
the existing sparks, fire and smoke continue to render.

The player damage handler and selected frame identify each replacement. The
hardware descriptor still supplies bank reflection, scale and clipping. Enemy
aircraft that use the same frame IDs retain their existing art. The pack
works independently of **Player Aircraft** and **Explosions**. When both crash
and explosion replacements are enabled, the damage pack supplies the player
fuselage while the explosion pack continues to supply fire, smoke and debris.

## Detailed rolling horizon and cast shadows

**Settings → Graphics → Sprite Replacements → Advanced** has separate **Rolling
Horizon** and **Cast Shadows** options. Both default to **Original**.

The **Detailed** Rolling Horizon setting uses the bundled
[horizon, road and sky textures](../assets/scenery/environment-v1/). The
horizon material follows the displayed strip through banks across all 32
ROM frames. The road and sky materials tint eligible flight background pixels
with the live arcade palette, and a separate distant cloud bank follows the
sky side of the displayed strip. The **Ground** setting still controls
sky and ground correction. Keyed custom skies keep their own artwork.

Detailed shadows project a soft F-14 silhouette with swept wings, separate
engine nacelles, and tailplanes onto the road or sea beneath the player.
The shadow darkens the existing surface and clips against the strip's
observed ground edge during steep banks. Cast Shadows also loads
[15 HD attenuation masks](../assets/scenery/cast-shadows-v1/) for the
native player and missile shadows. The descriptor selects the footprint,
reflection and LOD. During flight, the renderer projects the shadow from
the center of the F-14 perpendicular to the visible horizon. It keeps the
marker’s depth where there is room for the footprint below the jet and
moves the mask and silhouette together. If the aircraft pose is ambiguous,
the grounded marker supplies the position. Shared missile and explosion frame IDs are resolved by
object owner and palette before applying shadow art.

## Living Skies

Open **Settings → Graphics → Living Skies**.
Enable **Rolling Horizon** here or select HD Complete. Both menus share
the same horizon switch. The new layers start off. Try **Parallax Clouds**
and **Distance Haze** with **Sunset** lighting first.

| Setting | What changes |
| --- | --- |
| Parallax Clouds | Two drifting cloud layers at different heights and speeds above the distant cloud bank, with drifting shadows on water |
| Distance Haze | A band of light that fades with distance from the rolling horizon |
| Thunderstorm | Darker skies and a slow glow inside the clouds. Weather is visual only. |
| Water Ripples | Wind-driven ripples and long streaks on the moving sea |
| Reflections | A broken streak of light across the water. Its color follows the lighting choice. |
| Lighting | Original palette, Sunset or Night for the horizon and environment |
| Sea Conditions | By Stage or a fixed ocean style for all water scenes |

**By Stage** uses the current stage number, including in Practice. The
styles only appear where the renderer detects sea. To compare all four,
fly Stage 1 and change **Sea Conditions** from the pause menu.

| Stages | Sea Conditions | Appearance |
| --- | --- | --- |
| 1–4 | Tropical Coast | Turquoise shallows and scattered foam |
| 5–13 | Calm Pacific | Deep blue water, gentle swells and fewer whitecaps |
| 14–22 | Rough Seas | Darker water with larger breaking waves |
| 23 | Sunset Ocean | Dark blue water and warm glints with Reflections enabled |

For a matching sky, select **Sunset** under **Lighting**. Night lighting
takes precedence over the warm reflection color.

With **Scenery** and **Rolling Horizon** enabled, stock flight scenes with a
blue sea and a visible horizon use one continuous water surface. Broad
swells, short waves and patches of navy and turquoise water move toward
you at the aircraft’s speed and spread outward as they pass. Whitecaps
form on steep crests and fade into the distance. **Water Ripples** adds
wind motion and streaks. **Reflections** makes light shimmer on passing waves even
when wind motion is off. Both switches work independently.
The horizon blends the sky and surface colors across a narrow strip as the
view rolls. Where water meets sand, the original wave footprints define
a strip of animated surf. Without a usable horizon, the renderer keeps
the wave sprites.

Cloud layers need the optional cloud map. Turning off Rolling Horizon keeps your choices for next
time. Keyed custom skies keep their authored backgrounds. Water detection
uses the live palette and horizon position, so some tinted seas may stay
unchanged. Reflections represent sky light. They do not mirror aircraft.

### Flight effects

Select **HD Complete** and scroll below **Lighting** in Living Skies.
These five switches work independently of Rolling Horizon. Each starts
off. The Arcade graphics preset clears all five.

| Setting | Visible result | Required HD art |
| --- | --- | --- |
| Engine Heat | Background detail ripples behind both nozzles, more strongly at full throttle | F-14 with aligned nozzle points |
| Smoke Trails | Smoke lingers for about half a second after the source passes | Missiles with trail frames |
| Wing Condensation | Wing wisps in banks and vapor across the airframe near top speed | F-14 with aligned nozzles, wing points and a forward point |
| Explosion Light | A warm halo follows visible bursts and changes size with the animation | Explosions |
| Camera Vibration | A short pulse moves the world by less than one native pixel while the HUD stays fixed | Explosions |

Custom packs can reuse the existing registrations. There are no extra
textures to supply. The settings file stores the switches in
`flight-effects` with bit values 1, 2, 4, 8 and 16 in table order.

## HD arcade overlays

Enable **Arcade Overlays** under **Settings → Graphics → Sprite
Replacements** to use the [123-frame pack](../assets/projectile-effects/arcade-overlays-v1/).
It includes five Mission Complete frames, 35 Game Over frames, 60 frames for
the attract title letters and sphere, two demo overlays, and 21 additional
ROM cels for Roman II, coin and start prompts, the standalone Lock On warning,
and an alternate wordmark. Both Game Over E slots share their artwork.

The renderer uses the native sprite positions, visibility, order and distance
selection. Each visible row samples the corresponding live arcade palette
color, including the color bands in Game Over and the animated title
palette. Attract art requires the exact published frame. The default is
**Original**.

The same setting also loads 218 indexed text tiles for Continue, the
post-game Best Fighters screen and initials controls, and the coin,
start, and credit prompts. The HUD renderer shades each live palette pen
with the atlas's bevel lighting and follows the original partial-frame
palette and hardware priority for each selected tile. Shared tile IDs keep
the chosen HUD style in their other roles.

Arcade Overlays also loads the scrolling attract scoreboard's separate atlas
with 98 visible tiles and one transparent spacer. The scoreboard uses native
page selection, per-row scroll and live palette banks for the banner, column
headings, digits, initials and rank insignia. The background and foreground
tile layers keep their hardware priority relative to text and sprites.

## HD gameplay HUD

**Gameplay HUD** supplies the [55 indexed instrument tiles and moving
radar artwork](../assets/projectile-effects/gameplay-hud-v1/). The four
STAGE label tiles use the live gameplay palette. The marker
uses the native sprite position, flash palette and scale selection. Its
18 IDs are registered under both flash palettes. When Gameplay HUD and
Targeting Sprites are enabled together, the gameplay pip and the existing
target lock artwork share the native sprite order.

## Remaining work

- Review silhouette and shading in motion.
- Review the Antigravity pack's pitch and bank transitions, mirrored banks and
  apparent size across LODs in sustained flight.
- Extend effect-palette support, sustained-load and Windows/Linux acceptance.
- Broaden natural scene/overlap coverage; this prototype does not close the
  roadmap's whole-credit CPU/device/RGB/audio acceptance.

Art provenance and the exact generation prompt are in the
[asset directory](../assets/player-aircraft/README.md). Extracted ROM references
and captures stay under ignored `build/`, as required by the project policy.

## Validation and preview

Run `python3 tools/workflow.py run verify-player-aircraft-exhaust` to check
both native flame phases with all aircraft roots, signed banks and LODs using
the Antigravity pack and locally supplied ROMs. The check covers nozzle
alignment, parallel projected jets and brightness falloff at the largest LOD.

```sh
python3 tools/workflow.py run test-native-player-aircraft-mutations test-player-aircraft-mutations verify-player-aircraft -j 4
python3 tools/workflow.py run verify-gpu-player-aircraft -j 4
python3 tools/workflow.py run preview-player-aircraft -j 4
```

The preview command replays physical inputs and saves the first observed HD
neutral aircraft to ignored `build/oracle/player-aircraft-active-flight.bmp` and
both banks to sibling `-bank-unflipped.bmp` / `-bank-mirrored.bmp` files. It does
not seed the board or add synthetic aircraft. The recorded zero-based input
frames are 1098, 1928 and 2552. With the stick centered at other times, native
pitch selection can select another frame and therefore Original.

The local replay checks all 55 signed flight selections at five ROM LODs, then
compares 3,000 input frames plus four restart frames against a separate native
session, with exact native RGB/PCM/time and zero skips. Original
sprite reconstruction at 320/358/398 uses the unchanged hardware renderer and
each partial frontier's palette. It observes both base frames in attract and
active flight; smaller LODs remain covered by generated direction/zoom fixtures
rather than claiming natural in-flight observations. The software loader test
loads 22 images at 1440×564. Software and 4K Metal
tests cover alpha, flips, registered bounds/pivots, LOD overrides, masks and
invalid input. Current source layout tests include 320/358/398/522, with
retained frontend mutations. See the
[21:9 follow-up](ENGINE_NOTES.md#219-and-main-functionality-workflow-2026-10-31).
Retained mutations prove the gates reject faults.
See [engine evidence](ENGINE_NOTES.md#registered-aircraft-pack-and-gentle-bank-2026-10-23)
for logs and remaining acceptance scope.
