# Enhancement backlog

Updated **2026-12-21**. See the [roadmap](ROADMAP.md#summarized-roadmap) for
release and source status, and the [architecture guide](ENHANCEMENT_ARCHITECTURE.md)
for implementation contracts. See [preview milestones](ROADMAP.md#preview-milestones) for delivery status.

## Suggested next increments

### Smooth Flight

The Preview 12 development build extends the [1440p prototype](#high-refresh-presentation).
The board continues at **59.637 Hz**. Input sampling, collisions, animation
events, timers and audio remain on the arcade clock. See the
[measurements and open checks](ENGINE_NOTES.md#preview-12-smooth-flight).

| Preview 11 carryover | Implemented locally | Remaining qualification |
| --- | --- | --- |
| Frame pacing | Independent 60, 90 and 120 Hz targets and fallback by display mode | Measure physical scanout and input latency. Stage 18 averaged 119.95 submissions/s at 1440p with one gap above 16.67 ms. |
| Aircraft and scenery | Camera roll, player position and tracked HD world objects including jets and helicopters | Review extreme clipping and banks across backends. |
| Moving effects | Interpolate tracked HD missiles, trails and explosions while preserving animation frames and draw order | Ambiguous draws retain board placement. |
| Graphics presets | Six profiles, saved settings and manual overrides | Check device-specific window limits. |
| HD memory and caching | Reuse compatible registrations and generate software reflections on demand within a per-layer budget | Monitor low-memory devices across pack changes. |
| Sustained 4K | [Retested Stage 22](ENGINE_NOTES.md#mac-pacing-and-audio-follow-up) with both effects settings after parallel shading and audio buffering | Continue tracking outliers and qualify native 4K scanout. |
| Steam Deck | 1280×800 profile and Mac sizing check | Measure battery, thermals, readability and pacing on hardware. |
| Performance overlay | Shipped in Preview 11. F3 cycles Off, FPS and Detailed | Use separate simulation and submission counters when profiling. |

#### Graphics presets

HD Complete selects artwork. [Graphics presets](WORKFLOW.md#native-settings-menu)
also control display and effects. Manual edits switch to Custom.

| Profile | Behavior |
| --- | --- |
| Arcade | Original artwork, viewport and cadence |
| HD | HD Complete at arcade cadence in 16:9 |
| HD Smooth | HD Complete with interpolated motion, requesting 120 Hz |
| Ultra | 3840×2160 window request and all four transparency effects |
| Steam Deck | 1280×800 window request, HD artwork at native cadence, transparency off |
| Custom | Individual artwork, resolution, refresh and effect choices |

### Preview 13 and later previews

**Preview 13 — Living Skies.** The first [optional layers](SPRITE_REPLACEMENT.md#living-skies)
cover parallax clouds, storm lighting, horizon haze, sunset and night tones,
water ripples and reflected sky light. Five independent flight controls add
engine heat distortion, persistent smoke trails, wing condensation,
explosion lighting and subtle camera vibration.
Check readability, horizon continuity and frame cost during steep rolls.

**Preview 14 — Arcade Plus.** [Local modes](ARCADE_PLUS.md) include Stage 1 Time Attack, replay playback
and one-life Survival with rising score targets. Consider Boss Rush,
landing and refueling training, evasive practice, seeded daily challenges
and a campaign editor once the underlying results are reproducible.

**Preview 16 — Spatial audio.** The optional mix adds an F-14 engine,
directional aircraft and missile passes with Doppler, distance-sensitive
explosions and adjustable headphone rear level. Five presets include
environmental acoustics and threat-sensitive mixing options.
[Carrier approaches](CUSTOM_STAGES.md#carrier-approach-instruments) add
deck sounds, illuminated guidance and interactive landing grades. [Flight sound](SPATIAL_AUDIO_PLAN.md#preview-16-flight-sound)
describes the controls and boundaries. Next, compare front and rear localization
during dense combat on headphones and check the balance on physical speakers.

**Future — Platform optimization and compatibility.** Validate the Deck
profile and Android graphics memory on hardware. Add movable Android controls
with saved size and opacity. Evaluate named controller and HOTAS profiles,
saveable graphics and control configurations, live settings previews,
screenshot and cinematic replay modes, and multilingual menus.

### Enhancements

| Proposal | First deliverable | Acceptance |
| --- | --- | --- |
| Refine the full F-14 flight artwork | Use the 22-pose Antigravity pack for flight review. Refine pose registration, exhaust centers and attachment points where needed. | Review continuous pitch and bank sweeps, both mirrored directions, exhaust overlap and LOD transitions. |
| Improve the Android touch overlay | Honor display insets and add saved size and opacity controls. Keep the layout preview interactive in Settings. | Check reach, cutouts and simultaneous steering, throttle and fire on a phone and tablet. Exercise rotation and resume. |
| Finish the bundled custom stages | All 19 stages have scripted completion evidence. Review the six-mission campaign with human players. | Repeat full runs with ordinary player inputs and report platform, pack version and objective outcome. |

### Optimizations

| Proposal | First deliverable | Acceptance |
| --- | --- | --- |
| Profile sustained peak-load flight | Record the same representative and dense sections in Original and 21:9, then add CRT and HRTF one at a time. Start with the slowest reproducible platform. | Compare p50/p95/p99 frame times, audio underruns and CPU/GPU time over repeated runs. Target the measured bottleneck while preserving native RGB, PCM and time. |
| Reduce software HD-pack memory | Measure resident memory at load, during flight and across reload with 22 images at 1440×564. Evaluate a bounded cache for reflected textures. | Report peak and steady-state memory, bank-transition frame times and alpha/detail checks for all flips. Preserve transactional reload. |

### Additional features

| Proposal | First deliverable | Acceptance |
| --- | --- | --- |
| Local Time Attack | Add one fixed Practice route with a board-frame timer and saved personal bests keyed by route, settings and ruleset version. | Rerun the same input to reproduce the result. Compare competing records only within the same ruleset. |
| Custom-stage results | The development campaign already records medals and bests per mission. Consider separate records per difficulty and ruleset. | Verify win, loss, retry and persistence; a pack edit must not combine incompatible records. |
| Replay browser | List and play existing input recordings with their stage, ROM identity, settings and elapsed time. | Reject incompatible recordings with a clear reason. Replay compatible recordings with the original result and frame count. |

## Assessed difficulty scale

Ratings estimate the remaining implementation and validation work from the
current code, including ROM research, integration, Original-mode fidelity and
physical hardware checks where applicable. They are engineering assessments,
not measured effort, delivery dates or priority rankings. Existing dependencies
are assumed available only where already implemented; unfinished prerequisites
are included in the assessment.

| Rating | Level | Typical scope |
| --- | --- | --- |
| 1/5 | Easy | Small, isolated change using an existing interface and focused checks |
| 2/5 | Moderate | Bounded feature using established interfaces, with integration or device checks |
| 3/5 | Hard | New subsystem interface, ROM research or substantial scene/platform validation |
| 4/5 | Very hard | Several coupled systems, broad fidelity work, content tooling or hardware integration |
| 5/5 | Highest | Foundational architecture changes combining multiplayer, deterministic state and recovery |

Ranges reflect grouped proposals. Reassess when scope and platforms are chosen;
ratings apply to future work, not delivered foundations.

## Delivered foundations

| Area | Current implementation | Remaining acceptance / extension |
| --- | --- | --- |
| Menus | Arcade-font initial/pause menus; Arcade, Practice, Shuffle and Custom Stage on `main`; grouped settings, live input calibration, mouse/controller navigation and persisted preferences | Service/sound test, coin ratios, high-score persistence and additional modes |
| Input | Keyboard/gamepad/raw-joystick remapping, axes/buttons/hats, deadzone/sensitivity/polarity, full-axis throttle, hotplug and community mappings | Named HOTAS/retro-controller presets, response curves and physical calibration across platforms |
| Feedback | SDL body/trigger rumble, motor tests, per-effect levels and lifecycle stops, including layered landing, takeoff and refueling cues | Physical controller validation, warning cues and advanced feedback in the [haptics plan](HAPTICS_PLAN.md) |
| Presentation | EPX, Scale3x and ScaleFX; GPU composition with CPU fallback; configurable native effects and CRT; optional RetroArch `.slangp` on macOS Metal and Windows/Linux Vulkan | Other shader backends, HDR, sustained performance and new assets |
| Ground/horizon | Targeted roll-wedge correction; wide-plane corner/clipped-horizon fill, both actual roll directions and terrain protection checked | Broader scene audit and optional continuous ground projection |
| Widescreen | 16:9, 16:10 and 21:9 previews with wider road/tiles/sprites, detached scenery, horizon/water extension and render-side visibility recovery | Broader scene, performance and physical ultrawide acceptance, plus optional HUD anchoring. [Widescreen plan](WIDESCREEN_PLAN.md) |
| Music | Six WAV/FLAC replacements, preview/fallback, separate gains and live active-song changes; all six native song contexts/fades observed | Replacement-file natural fade and listening checks; [plan](MUSIC_REPLACEMENT_PLAN.md) |
| Spatial output | OpenAL Soft chip-rate interpolation, headphone HRTF and speaker profiles, dry stereo music, and object audio for supported sources | Physical listening, latency, device switching and remaining cue ownership. [Spatial audio plan](SPATIAL_AUDIO_PLAN.md) |
| Distribution | Preview 11 for Apple Silicon / macOS 26+, Linux x86-64 / Steam Deck, Android ARM64 and unsigned experimental Windows x64. Linux ARM64 remains on Preview 8 | Trusted Windows signing and physical device acceptance |

The 2026-10-22 macOS checkpoint passed the complete `required` and supplemental
`full` gates, including the local spatial-audio and HUD changes. The later CRT
addition has separate local validation; see the
[current roadmap](ROADMAP.md#next-acceptance-tasks).
The integrated Preview 3 source subsequently passed a fresh complete
`required` release gate on 2026-10-23; see
[the release record](ENGINE_NOTES.md#preview-3-release-2026-10-23).
Current whole-credit and platform acceptance gates are tracked in the
[roadmap](ROADMAP.md#next-acceptance-tasks).

## Menus, controls and convenience

| Proposed increment | Assessed difficulty | Dependency / boundary |
| --- | --- | --- |
| Additional persisted options and device-specific calibration aids | 1–2/5 | Existing menu/preferences hooks and live bound-input display; add concrete options as their owning feature is implemented; physical device acceptance remains separate |
| Service/sound-test access, coin ratios and high-score persistence | 3/5 | Verified cabinet/DIP/NVRAM ownership and lifecycle/persistence checks; do not treat existing lives/difficulty/Ship Increase menus as unfinished |
| Controller/HOTAS presets | 2–3/5 | Preset data uses existing remapping; test named devices and transports; generic mappings do not establish calibration for Thrustmaster, Logitech, Turtle Beach, VKB or retro USB controllers |
| Advanced force feedback | 4/5 | Capability/axis/effect limits, conservative spring/damper/recoil and physical acceptance; trigger vibration is not adaptive resistance |
| Moving-cabinet / rig integration | 4/5 | Verified cabinet commands/feedback before external telemetry or vendor/SimHub/UDP integration, plus physical rig validation; separate from basic rumble |
| Save states | 4/5 | Versioned CPU/device/pending-continuation, persistent and extension state; deterministic resume, not RAM-only snapshots |
| Cannonball ecosystem adaptations | 2–4/5 | Scope-dependent placeholder: evaluate concrete QoL ideas from Cannonball, Cannonball-SE and Cannonball DX individually, with compatible licensing; rate each selected adaptation separately |

## Display and assets

| Proposed increment | Assessed difficulty | Dependency / boundary |
| --- | --- | --- |
| CRT display and pacing improvements | 2–3/5 remaining | [CRT display](CRT_DISPLAY.md) includes built-in scanlines/RGB mask and optional RetroArch `.slangp` on desktop. Broader shader load acceptance, HDR, parameter UI and pacing checks remain |
| Sprite extraction and replacement review | Implemented | [Indexed PNG export and runtime observations](SPRITE_EXTRACTION.md): 2,931 structural candidates, review sheets, observed palette IDs and explicit per-frame drafts. Object ownership and animation-family review remain open |
| Replacement sprites, higher-resolution textures and RGBA assets | 4/5 remaining | The [HD aircraft loader](SPRITE_REPLACEMENT.md) supports all 22 player flight roots and five LODs per root. The bundled packs also cover seven enemy aircraft families, scenery, effects, overlays and the gameplay HUD. Registration and live palette review remain |
| Soft clouds, fading trails and additional visual particles | 3/5 | Existing ordered fragment interface plus RGBA assets and lifetime events; validate ordering and dense-scene cost; implemented original-art translucency is already separate |
| High-resolution HUD / 4K presentation | 3–4/5 | Desktop-resolution output and optional higher-resolution HUD tiles already exist. Gameplay HUD includes authored instrument tiles and moving radar art. Physical GPU and platform acceptance remain open. Details below |
| Smoother sprite rotation | 3/5 | Stable pivots, interpolation or additional art/banks without changing native roll logic; preserve alignment and priority across rotation |
| Additional scalers | 2–3/5 | CPU integration can reuse existing filter interfaces; GPU versions and border/readback comparisons add work; license compatibility required; xBRZ/ScaleHQ remain proposals |
| High-refresh presentation | 4/5 | Selectable 60/90/120 Hz presentation interpolates camera, aircraft and tracked HD objects on the native board clock. Scanout timing, input-to-display latency and broader GPU acceptance remain open. Details below |
| Additional aspect acceptance, ultrawide and optional pixel-aspect correction | 2–3/5 | Preview 8 includes 16:9, 16:10 and 21:9. Additional aspect options need a width/aspect policy and independent scene, UI, GPU and performance checks |
| Continuous ground/horizon projection | 4/5 | ROM-derived bank/pitch/altitude and layer audit across rolls/inversion; preserve the completed targeted correction and Original terrain behavior |

Dynamic presentation storage already addresses native request/depth bottlenecks.
It does not create new gameplay objects. Denser decorative scenery/particles
belong in the enhanced presentation; expanded combat object counts require
separate allocation, behavior and balance work.

### High-resolution presentation

The high-DPI window and desktop fullscreen already support 1080p, 1440p and
4K output. The original board raster remains 320×224, and the widescreen
presentation adds scene width at 224 logical rows. Output scaling changes
how those pixels are sampled. Authored [aircraft poses](SPRITE_REPLACEMENT.md)
and [HUD tiles](HUD_PRESENTATION.md) can add detail above the original raster
using the existing placement and priority rules.

A short Stage 7 sweep on SDL's headless software renderer confirmed drawable
sizes through 3840×2160. With the original HUD and CRT off, median frame work
rose from 11.9 ms at 1080p to 16.4 ms at 1440p and 25.6 ms at 4K. With Sharp
3x HUD and Arcade CRT, the corresponding medians were 15.9, 22.0 and 39.8 ms.
These measurements cover CPU rendering and submission on one host.

The M1 Pro Metal run rendered a 3840×2160 target and presented it through a
2560×1440 swapchain. Two 1,800-frame Stage 7 runs averaged 58.2 frames/s with
both HUD/CRT configurations, with a 25.2 ms 99th-percentile frame interval.
Native 4K scanout and sustained operation within the 16.768 ms frame budget
remain open.

1. Validate 1080p, 1440p and 4K on physical GPUs at native cadence. Compare
   nearest and integer scaling, HD aircraft and HUD, built-in CRT effects
   and representative shader presets. Record actual drawable dimensions,
   frame-time percentiles and texture memory with each setting.
2. Use 1440p as the first target for the 120 Hz prototype, then qualify 4K
   separately. A 4K surface has 2.25× as many pixels as 1440p. Check the
   presentation cost against the 8.33 ms refresh interval independently of
   native board updates, including window resize, fullscreen and monitor
   changes. Keep output-aligned CRT masks at the physical pixel grid.
3. Audit the shipped HD aircraft and HUD across a whole run. Compare
   sustained results with the [Preview 11 benchmarks](ENGINE_NOTES.md#preview-11-hd-complete-performance-pass).

### High-refresh presentation

The board produces a frame every 16.768 ms (about 59.637 Hz). The current
default draws once per board frame. The original `--display-1440p120` prototype
schedules up to 120 submissions per second while continuing to step the board
at its native cadence. The M1 Pro test measured 116.6 submissions and 59.635
board frames per second at 2560×1440, with zero CoreAudio underruns. Repeated
submissions can reproject the world and translate the original or HD aircraft
between completed board snapshots. [Usage](WORKFLOW.md#native-settings-menu)

1. Measure native frame delivery and input latency on fixed 60, 90, 120 and
   144 Hz displays and with variable refresh enabled where supported. Report
   the display mode, app submissions and observed presentation intervals
   separately.
2. Review aircraft pose transitions and world edges during rolls and stage
   changes. Smooth Flight interpolates position and camera roll. Each native
   aircraft pose still comes from its completed board frame.
3. Check frame-time tails with common scalers and CRT settings. Compare input
   latency to the native path, since buffering two completed snapshots can
   add up to a board frame of delay. Verify native capture parity and inspect
   bank transitions, pause and resume, and display or mode changes on each supported backend.

## Gameplay and content

These features need verified subsystem interfaces and a distinct enhanced mode.
They must preserve original arithmetic, update order and MAME regressions when
disabled. Ratings use the same implementation/validation scale as the other
backlog sections; new encounter systems also require content and balance work.

| Proposal | Assessed difficulty | Prerequisites / retained ideas |
| --- | --- | --- |
| Mission/stage selection and Time Attack | 3/5 remaining | Local [Stage Select / Practice](PRACTICE_MODE.md) adds a fresh directed session, retry and arcade return; full entry-state fidelity, stage looping and more Time Attack routes remain |
| Missile near-miss scoring and sound cues | 3–4/5 | Verified trajectories/collision events, explicit bonus/combo policy and spatial whoosh cues |
| Expanded gameplay object counts and further arranged rules | 4/5 remaining | Local [Shuffle](SHUFFLE_MODE.md) provides continuous seeded stage permutations; expanded allocation/ownership, spawn sequencing, modifiers, balance, daily seeds and palette/environment choices remain |
| Alternative simulation rates | Deferred | Outside Smooth Flight. All planned refresh modes retain the arcade simulation clock. |
| Extend procedural environments and formations | 4/5 | Custom stages already include weather, formations and run mutators. Tune existing missions and validate their deterministic outcomes before adding encounter families |
| Extend special stages | 4/5 | Start with completion and balance checks for the [bundled packs](CUSTOM_STAGES.md#bundled-stages-by-completion-status). Existing scenarios include Leviathan and Carrier Recovery |
| Validate and extend interactive landing/refueling | 4/5 | Interactive rearm is implemented on `main`. Verify the landing grades, bolter/retry and refuel outcomes with physical input across the documented sequences. [Custom stages](CUSTOM_STAGES.md#5-interactive-rearm-carrier-landings-and-bosses) |
| Local two-player wingman mode | 4/5 | Second player, camera/dual HUD, targeting, collisions, scoring, liveries, competitive statistics and optional friendly fire |
| Networked co-op / rollback | 5/5 | Local multiplayer plus deterministic snapshots, synchronization, prediction and recovery |

The custom-stage system can support formations and scenery designed for wider
viewports. Full-width combat needs a gameplay and targeting policy.

## Delivery order and validation

First finish the acceptance gaps in the implemented features. Smaller follow-ups
include concrete menu additions, hardware presets and measured CRT/pacing work.
Asset extraction precedes replacement assets; verified stage/event interfaces
precede new gameplay; deterministic serialization precedes rollback/netplay.
These dependencies replace an outdated easiest-to-hardest list that mixed
already implemented rumble/widescreen work with future features.

Follow [ROADMAP's validation cadence](ROADMAP.md#working-on-the-remaining-tasks-read-this-first).
New ports/probes need independent MAME fixtures and rejected mutations. Preserve
all existing fixtures, controls and Original-mode coverage. Store ROM-derived
exports/captures and personal assets only in ignored local directories.
