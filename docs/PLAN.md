# D3Graphics + D3Physics — technical plan

Working document for the implementer (Claude). The owner reads Russian; this file is in English
on purpose. It records every requirement the owner stated, the decisions taken, the order of
work and what is still open. Update it whenever something is decided, done or changed.

Markers, same discipline as FythOS docs:

- `[VERIFIED]` checked by running code or reading a primary source.
- `[FROM MEMORY]` believed true, not checked in this repo.
- `[NEEDS TEST]` only real hardware (owner's PC or phones) can answer.
- `[OPEN]` waiting for an owner decision (see section 12).

---

## 0. Status

| Date | State |
|---|---|
| 2026-11-26 | Plan written. No engine code yet. Decisions D1–D8 proposed, not all confirmed. |
| 2026-11-26 (late) | **v0.1 code**: d3core (math, sun, atmosphere + multi-scattering, tests pass), d3graphics Vulkan renderer (sky LUT, PCSS sun shadows with physical penumbra, window polygon light, split-flux interreflection, SSAO, glass pane Fresnel, auto exposure, AgX, pre-rotation), showcase app (room, stick, speed multiplier, look drag, settings EN/RU), desktop + headless runner, Android project. Verified on lavapipe with validation layers: 0 errors. **APK not built yet**: GitHub-hosted Actions fail in 2 s for every private repo of the account (same in YudUi), and the container cannot reach dl.google.com (the approval card for adding it cannot be confirmed from the phone app; owner to allow it from a computer or in environment settings). |

---

## 1. Vision (owner's words, condensed)

- Three engines, one family: **D3Sound** (exists, spatial audio, JS), **D3Graphics** (new, light and
  rendering), **D3Physics** (new, "realistic physics of everything").
- Fully **open source**, built to earn reputation. Must be **embeddable anywhere**: own native
  games, Unreal, Unity, Minecraft mods (later "D3ComboMC"), mobile.
- Must run on **strong and weak hardware**: owner's PC (GTX 1660 6 GB) and phones.
  **Owner's main phone and the device all APKs are tested on: Xiaomi 15** (Snapdragon 8
  Elite, Adreno 830 [FROM MEMORY]). Weak-end references: Redmi Note 8 Pro / Mali-G76 MC4,
  Redmi 9 / Mali-G52 MC2 (FythOS phones, not the test device).
- Main accents: **light through glass and water** (refraction, non-uniform blur, dirt, scratches,
  patterned glass), **tiny close-up detail** (fibers, dust, wall roughness), **physically correct
  shadows** (sharp or soft depending on source size and distances), **water physics**.
- Showcases for TikTok / friends: slow-motion stone into an iced river, bottles sliding down stairs
  and shattering, a mug breaking, a fully detailed room on a phone (APK).
- Later: Udemy courses on D3Physics and D3Graphics; a game engine "Kinex" (MCP server for agents,
  Scratch-like visual blocks, many scripting languages); a Minecraft combo mod. Not now.

Current priority (2026-11-26): **D3Graphics first**, first drafts of D3Physics, D3Sound untouched.
Not for Minecraft yet.

---

## 2. Requirements register

IDs are stable; refer to them in commits and reviews.

### 2.1 D3Graphics

| ID | Requirement | Source |
|---|---|---|
| G1 | Two modes: **real-time** renderer and **offline** ("one-time") renderer, like Eevee vs Cycles. Offline may take minutes for ~30 s of video, at very high resolution. | owner |
| G2 | Same scene, same materials, same physics of light in both modes. Offline is the reference the real-time mode is checked against. | owner + plan |
| G3 | Glass is the flagship: IOR, dispersion, absorption, thickness, roughness, **non-uniform blur** (not a uniform Gaussian), dirt, smudges, fingerprints, **scratches**, condensation, own texture maps. | owner |
| G4 | **Patterned glass** (owner's door inserts: smooth on one side, ribbed / textured on the other). Close up the pattern distorts the image; from afar it reads as a soft, blurred transmission; the light it passes gives a diffuse shadow with barely visible bright/dark variations. | owner |
| G5 | Shadows follow physics: penumbra from source size and distances. Spotlight → sharp. Window / large source → soft. | owner |
| G6 | Close-up detail: walk up to a painted wall and see its roughness and every dust particle; a hoodie on a hanger shows fibers; a speaker grille fabric shows individual threads. | owner |
| G7 | **Detail radius**: quality increases near the camera; far objects simplified, but never visibly (no 2–4 px textures). Reflections stay decent. | owner |
| G8 | **Optimizer level** setting. High: nothing outside the view is processed; detail streams in smoothly when approached or turned to (hide with fade / motion blur). Low: more is processed off-screen for stability. | owner |
| G9 | **Seeded procedural materials**: textures (e.g. metal, paint, dust) generated at load from a seed, identical on every launch. | owner |
| G10 | Time of day, scrubbable to the second, instant and optimized. Air haze / fog / transparency of air depends on "climate" (humidity, dust), computed by D3Physics in the showcase. | owner |
| G11 | An algorithmic "DLSS-like" upscaler / reconstruction (noise-based, temporal), no neural network required. | owner |
| G12 | Huge settings menu: graphics level, optimizer level, color, everything, up to "looks real". | owner |
| G13 | Owner dislikes ray casting as "unoptimized"; prefers analytic / coordinate-based methods. Rays acceptable when there is no other way, and freely in offline mode. | owner |
| G14 | Runs on GTX 1660 and Mali phones; 30 FPS is acceptable for "cinematic" scenes. | owner |

### 2.2 D3Physics

| ID | Requirement | Source |
|---|---|---|
| P1 | Multi-domain: rigid bodies (falling, bouncing, elasticity, friction), fracture (glass, ceramic, ice), water, ice, sand, snow, grass, wind / air, cloth. "Basic things any game has." | owner |
| P2 | Realistic but **cheap**. 1000 independent physical objects must not lag. | owner |
| P3 | Two modes: **real-time** (lower update rate / quality, used in editor and games) and **offline** (full quality, as configured, may compute ahead). Editor preview should not differ much from the final render. | owner |
| P4 | Per-object and per-parameter settings, usable in games, animations, editor. | owner |
| P5 | "Physics of light" shared with D3Graphics (same optics), D3Graphics does the heavy rendering. | owner |
| P6 | "Physics of sound" simplified, for compatibility with D3Sound (same geometry and materials, events). | owner |
| P7 | Ice showcase: stone / clod into a river covered by ice, snow around, slow motion; impact makes a wave (owner calls it "shock wave"), ice cracks progressively, dense cracks at the center, barely visible far away. | owner + reference video, see section 8 S1 |
| P8 | Bottles sliding / tumbling down stairs and shattering; mug breaking. | owner |
| P9 | Splashes that land on the ground soak in / fade (visual only). | owner (MC discussion) |
| P10 | Backlog jokes / far future: plate tectonics, "everything physics". | owner |

### 2.3 Room showcase (Android APK, also desktop)

| ID | Requirement |
|---|---|
| R1 | One small room, extreme detail; view to the street through a window; flying outside allowed but outside detail is much lower (near-window objects 2 levels, far houses ~20 polygons). |
| R2 | Contents: creative mess, coat hanger with hoodie, half-open wardrobe, aquarium, running PC, 3D printers, filament spools, trash, dust, painted walls (maybe wallpaper), floor of wood-look tiles / laminate ([OPEN] exact type), speaker with fabric grille, door with ribbed glass insert. |
| R3 | Controls: left-bottom virtual stick (slightly larger radius for fine speed control) for forward/back/strafe; above it a **speed multiplier** (e.g. 0.2x, 0.5x, …) to crawl up to details; drag anywhere else on the right side to rotate camera (no multiplier); top-right corner settings button. |
| R4 | Settings: graphics level, optimizer level, color, time of day and the rest of G12. |
| R5 | Built and delivered as an APK for the owner to evaluate. |

### 2.4 Cross-cutting

| ID | Requirement |
|---|---|
| X1 | Open source; embeddable in native games, Unreal, Unity, Minecraft mods. |
| X2 | Content via a multi-agent pipeline (owner's method): stage 1 — N agents each make 3–5 models "detailed but moderate"; stage 2 — new agents refine (more polygons, small details, irregularities, normal/roughness maps); stage 3 — polish to "ideal". 5–7 agents per stage, Sonnet 5.5 High. Room objects get 3 stages, outside objects 1–2. Needs explicit Workflow opt-in at that time. |
| X3 | Combined branding for videos: "D3Combo (Sound, Physics, Graphics)". |

---

## 3. Decisions

| ID | Decision | Status |
|---|---|---|
| D1 | Core language **C++20**, public boundary is a **C API** (Unity P/Invoke, Unreal plugin, JNI for Android and Minecraft, any native game). | confirmed 2026-11-26 |
| D2 | GPU API **Vulkan 1.1 baseline** with optional features (ray query, descriptor indexing, subgroups, fp16) probed at runtime. Works on Mali-G52/G76 and GTX 1660. | confirmed; G52/G76 Vulkan 1.1 [FROM MEMORY][NEEDS TEST] |
| D3 | Shaders in **Slang**: one source, emitted as SPIR-V (Vulkan), HLSL (Unity / Unreal), GLSL (Iris for Minecraft later). Fallback if Slang is a problem on Android builds: GLSL + glslang. | owner said ok; superseded for now by D9 |
| D4 | **Monorepo** in `MatyanKass/D3Graphics` for d3core + d3graphics + d3physics until the owner creates separate repos (Claude cannot create repos in this environment). | owner agreed "keep everything in D3Graphics" |
| D5 | Build: CMake; Android via Gradle + NDK, GameActivity; desktop window via GLFW (or SDL3). | proposed |
| D6 | **Everything seeded and deterministic** (procedural textures, fracture patterns, particle emission, noise). Physics fixed time step. | from G9, P3 |
| D7 | SI units everywhere; light in photometric units (lux, cd, cd/m²), camera in EV. | plan |
| D8 | License: **Apache-2.0** (permissive, patent grant, good for adoption in Unity/Unreal projects). | confirmed 2026-11-26 |
| D9 | D3 revised: shaders are **GLSL 450 compiled by glslangValidator** for now (Slang compiler is not downloadable in Claude's container: GitHub releases blocked; `slangpy` wheel has no CLI). Cross-target output later via **SPIRV-Cross** (SPIR-V → HLSL/MSL/GLSL), which gives the same "write once" goal. Revisit Slang when tooling is available. | 2026-11-26 |
| D10 | First platform: **phone (APK)**, owner tests on **Xiaomi 15** (main phone). Desktop build kept for development and headless checks. | owner 2026-11-26 |
| D11 | UI language: **English by default, Russian switchable** in settings. | owner 2026-11-26 |
| D12 | Order: D3Graphics base first (colour, light, shadows), then D3Physics up to tests, then the ice showcase. | owner 2026-11-26 |
| D13 | Ice showcase replicates the reference video as closely as possible, **real time speed (no slow motion)**; the ice physics is computed by D3Physics. | owner 2026-11-26 |
| D14 | Content: Claude decides room contents. Headless Blender works in the container (`pip install bpy` → 5.3.0, verified 2026-11-26): models can be built/checked in real Blender, Cycles renders can serve as reference images. | 2026-11-26 |
| D15 | **Quality bar is set by the flagship, never lowered for weak devices.** Every feature is designed for Xiaomi 15 (Adreno 830) and GTX 1660 at full quality first; weaker GPUs get scaled-down variants of the same physics, not the other way round. On flagship Adreno the showcase starts on Ultra. Hardware ray query is used where present (Adreno 830 [NEEDS TEST]) instead of being avoided. | owner 2026-11-26 |

Note on G13 (no ray casting): "ray tracing" only means answering "what is visible from here in
that direction". Real-time mode uses rasterization, analytic models, screen-space methods,
precomputed transfer and low-resolution distance fields wherever they give the same answer.
Rays are used only where nothing else is correct (offline mode, and optionally on strong GPUs).
The GTX 1660 and the Mali GPUs have no RT cores, so the real-time baseline cannot depend on rays
anyway.

---

## 4. Architecture

```
d3core/        math, SI units, seeded RNG and noise, job system (thread pool), scene graph,
               asset loading (glTF 2.0), material database (optical + acoustic + mechanical)
d3physics/     solvers (section 6), events, caches for offline mode
d3graphics/
  rhi/         thin Vulkan layer: device, memory, pipelines, descriptors, swapchain
  graph/       render graph: passes declare inputs/outputs, transient memory aliasing
  realtime/    real-time pipeline (section 5.2)
  offline/     offline path tracer (section 5.3), CPU and GPU-compute backends
  materials/   material model + procedural generators (section 5.4)
shaders/       Slang sources, shared by realtime and offline where possible
bindings/      C API, later Unity / Unreal / JNI wrappers
apps/
  showcase-room/   desktop + Android (R1–R5)
  ice-river/       offline render of P7 (+ real-time preview)
  sandbox/         developer test scenes
tools/         asset baking, texture generation CLI, bench runner
tests/         unit tests, image tests vs reference, physics tests vs theory
docs/          this plan, architecture notes, measured results
```

### 4.1 Shared material record

One record describes a material for all three engines:

- **Optical**: base color / albedo, metalness, roughness (+ anisotropy), IOR, Abbe number,
  transmission, absorption coefficient per channel (or spectral), thickness / thin-walled flag,
  subsurface mean free path per channel, sheen (fabric), clearcoat (paint, car paint), emission.
- **Acoustic** (from D3Sound `materials.js`): α, s, R per octave 125–8000 Hz, density, thickness.
- **Mechanical**: density, restitution, static / dynamic friction, Young's modulus, Poisson ratio,
  fracture toughness / tensile strength, fracture style (brittle / ductile).

Glass therefore looks, sounds and breaks like glass from a single entry.

### 4.2 Hardware tiers

| Tier | Example | Notes |
|---|---|---|
| T0 | Mali-G52 MC2 (Redmi 9) | lowest; 4 GB RAM device |
| T1 | Mali-G76 MC4 (Redmi Note 8 Pro) | |
| T2 | GTX 1660 6 GB (owner's PC), any GPU without RT | main desktop target |
| T2m | **Xiaomi 15**, Adreno 830 (owner's main phone, the APK test device) | flagship mobile: High preset by default; hardware ray query likely available [FROM MEMORY][NEEDS TEST] |
| T3 | GPU with RT cores | optional extras only |

Tier is chosen from probed features + a short first-launch benchmark, then a runtime governor
(p95 frame time, thermal state) lowers render resolution first, then expensive effects, with
hysteresis, never mid-animation. Same principle as FythOS `FythGlassGovernor`.

---

## 5. D3Graphics

### 5.1 Physics of light that both modes share

- **Penumbra** width `w = D · (d_r − d_b) / d_b` (D source size, d_b source→blocker,
  d_r source→receiver). Sun angular diameter 0.53° → `w ≈ 0.0093 · (blocker→receiver distance)`.
  Every light has a physical size; there is no "softness" slider.
- **Fresnel** from IOR (dielectric, n = 1.5 glass → 4 % at normal incidence; water n = 1.33),
  conductor Fresnel for metals.
- **GGX** microfacet with multiple-scattering energy compensation.
- **Beer–Lambert** absorption by path length (thick glass edges turn green, deep water loses red).
- **Dispersion** via Abbe number (crown glass V ≈ 59 → weak; only prisms / gems show rainbows).
- **Physical sky** (Rayleigh + Mie + ozone), sun and moon in lux, eye adaptation.
- **Participating media**: fog / haze density, anisotropy (Henyey–Greenstein), driven by humidity
  and dust from D3Physics.

### 5.2 Real-time pipeline

Forward+ (clustered) on mobile to respect tile-based GPUs; visibility-buffer or deferred on
desktop. Temporal reconstruction everywhere.

| Feature | T0–T1 (phones) | T2 (GTX 1660) | T3 |
|---|---|---|---|
| Sun / spot shadows | 1–3 cascades, PCSS with the physical formula, contact shadows | virtual / high-res cascades + PCSS | ray-traced option |
| Area lights | LTC (analytic, no noise) | LTC | LTC |
| Window light | window as area light ("portal") carrying sky radiance | same | same |
| GI static room | **precomputed transfer**: per-probe / lightmap SH visibility of sky and sun, baked offline (rays at bake time only); runtime relight for any time of day is dot products | same + small dynamic additions | + dynamic GI |
| GI dynamic objects | probe grid sampling, capsule / SDF occlusion | same | same |
| Reflections | baked probes + parallax correction | + hierarchical-Z SSR | + traced |
| Volumetrics | froxel fog, low res | froxel fog | same |
| Upscaling | own temporal upscaler (TAAU) — G11 | same; FSR 2 (MIT) as an option [FROM MEMORY] | same |

#### Glass in real time (G3, G4) — no ray tracing needed

1. **Screen-space refraction with a color pyramid.** Opaque scene → mip pyramid. Each glass pixel
   refracts its view ray (Snell, using the surface normal + normal map), finds the background
   point, and samples the pyramid at a **mip chosen from roughness × distance behind the glass**.
   Physical consequence: what touches frosted glass is sharp, what is far behind is blurred
   (blur radius ≈ distance_behind · tan(scatter angle)). This is the "non-uniform blur".
2. **Thickness**: back-face depth pass → two-interface refraction for solid objects (bottles,
   aquarium walls, glass blocks). Flat thin panes: almost no displacement (4 mm at 45° shifts
   ≈ 1.3 mm), only Fresnel, tint and reflection.
3. **Patterned / ribbed glass, analytic** (G4): the rib profile is a periodic function
   (cylindrical lens, pitch p, radius R). Per pixel: evaluate profile → normal → Snell → offset.
   Each rib is a cylindrical lens with focal length `f = R / (n − 1)` (= 2R for n = 1.5), so it
   spreads transmitted light across roughly `±atan(p / (2f))` perpendicular to the ribs.
   Far away (rib pitch below a pixel) the pattern is replaced by its statistical equivalent:
   an **anisotropic roughness lobe** of that width. Near: the real pattern. Same physics, no seam.
   *State 2026-12-22:* items 1 and 2 are built (`shaders/glass_refract.frag`, `RenderSettings::glassQuality`
   0..3) and used whenever RT is not [VERIFIED on lavapipe only; phones and GTX 1660 NEEDS TEST].
   The exit point comes from Newton steps on a back-face picture (depth + normal), the ray that
   leaves is looked up in the frame, and where the frame has no answer in a cube of the
   surroundings (one face per frame) marched for parallax. Closed meshes with outward normals are
   needed; `thinGlass` panes stay blended. Item 3 works as real geometry only (`glass_lab`).
   **Pictures** (400 x 250 each, lavapipe): [glass-lab](renders/glass-lab.png), [glass-set](renders/glass-set.png),
   [glass-tank](renders/glass-tank.png), [flux-room](renders/flux-room.png). The RT path is a reference for shapes only: it
   ignores roughness, leaves out the part reflected inside the glass, and lights what is off screen with the uniform estimate.
   Still wrong in ours:
   - Phone level: thin streaks at the upper edge of the ball, dotted rim of the tumbler. The checkers in the ball's lower half
     are there; at levels 2 and 3 the window behind the viewer, reflected once inside, lies over them. RT drops that light. It
     fills most of a ball rightly: once reflected, the ray turns by 2 i - 4 r = -0.63 i for n = 1.52, a third of the front reflection.
   - Tank, 2026-12-26 ([before, now, traced with 8 interfaces, with 32](renders/glass-tank-front.png)). Three causes of the front that differed from the traced picture.
     First, **the traced picture was wrong**: a path was cut after 8 interfaces and went on straight; through two panes, the water and its total reflections it
     needs 9 to 30. With 32 the left end is dark and the end face bright, as ours had it. Default now 16: 1.3 steps from 32, 8 was 8.7 (box of the tank).
     Second, the far sides of the water body were drawn over its surface, which so showed no reflection above the front rim (all levels, since the first version).
     Third, the water knew only the frame's reflections and took the window for a mean grey: it reads the cube now. The same cube was marched past the edge of the
     window: the step from the wall to the sky was too long, the edge stood about 2 degrees off and its side was missing; rays now stop at the walls of the room.
     Left: RT shows no reflection of the surface behind a pane (it follows the first reflection only), ours does; the inner lower edges and
     the green of the cut edges are missing in ours, and there is a light line under the front bottom edge.
   - Tank before that: even as in RT ([before and after](renders/glass-second.png): phone before, after, ultra before, after, RT). Its
     water is still a little bluer than in RT (item 5), a pale patch at its left end (table view) is larger, its inner edges and the colours of the far corner
     are missing under water, the surface seen from the side is paler than in RT,
     and streaks stay where rays leave the picture and meet the table at a flat angle in the cube.
   - Edges of thick blocks are soft (filtered normals); glass seen through frosted glass is not blurred by its own distance.
   - Three pieces of glass in a row: the farthest is missing. No caustics, no coloured shadows.
   - Flux ([before left, after right](renders/flux-second.png), 32 cells above, 64 below): the dark wedge in the corner and the
     light through walls are gone in any room. Faint blotches stay at 64 cells: variation of cell size on the left wall
     0.99 -> 0.82 steps of 255 in the first frame, 0.70 after 600 frames; 0.17 -> 0.10 at 32 cells; no gain on the floor. They
     are in Flux's values (more cycles lower them), not in the lookup. No light from what is smaller than half a cell; behind
     sheer cloth the sky is too bright (see 7.1).

   **In motion** (2026-12-22, 480 x 300, lavapipe, 60 frames per second, [picture](renders/motion.png): frame, change before, change
   after, x 12). `tools/motion_diff.py` follows every pixel into the frame before; steps of 255. "Out of range": change that the
   5 x 5 pixels around the old place do not explain.

   | view | level | what | before | after |
   |---|---|---|---|---|
   | glass_lab, still | 1 / 3 | change of the opaque picture, mean | 1.88 / 1.31 | 0.27 / 0.18 |
   | glass_lab, still | 1 / 3 | change in glass, mean | 3.14 / 2.72 | 0.91 / 0.62 |
   | glass_lab, pan 0.12 degrees a frame | 1 | glass out of range, worst frame | 0.28 | 0.11 |
   | glass_lab, a ball moves 0.24 m/s | 1 / 2 | the same | 0.96 / 0.24 | 0.11 / 0.08 |
   | empty room with Flux: still, pan, walk 1.2 m/s | 2 | out of range, mean | - | 0.000 / 0.002 / 0.001 |

   Causes found: TAA read its history beside the place by the jitter of the frame, so the whole picture shook and blurred (old fault,
   not of the glass); one sample of a coarse mip pulsed in frosted glass; the cube moved with the glass while its faces were older.

   **Cost, counted from the source.** Reads per glass pixel, at most, without material textures and sun shadow:

   | | 1 phone | 2 high | 3 ultra |
   |---|---|---|---|
   | nearest front and back face | 2 | 2 | 2 |
   | exit point | 5 | 5 | 7 |
   | frame lookup, polished | 4 | 5 | 6 |
   | colour fringes | 0 | 2 | 2 |
   | cube, per ray that needs it (reflection always); a second edge on the way adds 4 | 12 | 14 | 14 |
   | reflection in place of the cube march where glass mirrors less than 8 % | 3 | - | - |
   | screen-space reflection | 0 | up to 22 | up to 46 |
   | layers that pay this | 1 | 2 | 2 |
   | geometry passes: faces + layers | 2 + 1 | 3 + 2 | 3 + 2 |
   | frame copies (first whole, rest the box of the glass), dry / with water | 1 / 2 | 2 / 3 | 2 / 3 |
   | cube faces per frame | 1/2 of 64² | 1 of 128² | 1 of 256² |

   Frosted glass in the scene adds the mip chain to every copy. Flux: one read of the walls between cells, then 1 to 3 of the light
   (flat walls: 1), up to 5 with gloss; twice that where two levels blend. It stands in place of 9 reads of the one-bounce sun and the
   window polygon. Upload: at most one level per frame, 1.0 MB with 32 cells, 7.3 MB with 64, nothing while the light stands still.

   **Relative times, lavapipe**, 480 x 300 x 0.8, glass on 14 % of the picture, machine shared (load 10 on 4 cores), least of
   five runs: faces 2.6 / 6.2 / 4.1 ms, cube 1.4 / 1.5 / 1.4 ms, layers with copies and water 22 / 65 / 43 ms for levels
   1 / 2 / 3. The spread is up to twofold, so levels 2 and 3 cannot be ranked. RT glass and water in the same view: 132 ms
   plus 32 ms for its structures. Whole frame in the empty room, four runs: 95-161 ms before, 59-98 ms with Flux (the window polygon goes).

   **Reads really made, phone level**, counted by a shader that adds them up (480 x 222, mean over the pixels; a filtered read of the
   volume counts 2; without sun shadow and material textures), before -> after ([pictures](renders/phone-cost.png): before, after,
   difference x 8):

   | view | glass, share of picture | reads per glass pixel | Flux, units per opaque pixel |
   |---|---|---|---|
   | glass_lab | 16 % | 24.7 -> 19.3 | 8.8 -> 3.1 |
   | table with ball, tumbler, tank | 20 % | 25.7 -> 20.5 | 9.3 -> 3.4 |
   | tank | 10 % | 27.1 -> 20.1 | 8.8 -> 3.2 |

   What went: gloss reads the light of the diffuse part on rough surfaces (from 0.35 on phones, 0.6 elsewhere) and shares sides with
   it; reflections of little weight take 3 reads. 99 % of the pixels change by at most 10 steps of 255, the most by 33 (reflection low in the balls).

   **Mali-G76 MC4: an estimate, nothing was measured** [NEEDS TEST]; the first phone was slower than such counts by a large factor, see "First numbers from a real phone" below. Four cores at 800 MHz
   ([MediaTek](https://www.mediatek.com/products/smartphones/mediatek-helio-g90)); 2 texels per clock and core
   ([AnandTech](https://www.anandtech.com/show/12834/arm-announces-the-mali-g76-scaling-up-bifrost/2)) and 24 lanes per core
   ([Android Authority](https://androidauthority.com/arm-mali-g76-gpu-deep-dive-870897)), both seen only in a search excerpt, the
   pages did not open. Trilinear costs twice bilinear
   ([Arm forum](https://community.arm.com/support-forums/f/mobile-graphics-and-gaming-forum/54081/mali-offline-compiler---arithmetics-cycles-vs-texture-cycles));
   that a volume read does too is what Arm says of G71 (link below); our assumption is that a third of the peak rate is reached. 1521 x 702 shaded pixels (Medium):

   | ms, by reads | Flux | glass | first copy, faces | sum |
   |---|---|---|---|---|
   | glass_lab | 3.6 -> 1.3 | 1.9 -> 1.5 | 1.2 | 6.7 -> 4.0 |
   | table | 3.6 -> 1.3 | 2.5 -> 2.0 | 1.2 | 7.3 -> 4.5 |
   | tank, plus a second copy for the water | 3.9 -> 1.4 | 1.4 -> 1.1 | 1.4 | 6.7 -> 3.9 |

   **Arithmetic, counted along the path each pixel takes** (`tools/shader_cost.py` puts counters into the compiled SPIR-V; scalar
   operations, sin/cos 6, pow 9, atan 12 are our prices; everything in the pixel's own shader, sun shadow and material included; phone
   level with Flux, 480 x 222), before -> after:

   | view | glass: share, operations, reads | opaque: share, operations, reads | ms at one operation per lane and clock |
   |---|---|---|---|
   | glass_lab | 16 %, 941 -> 939, 20.1 -> 19.7 | 83 %, 660 -> 635, 20.2 -> 17.1 | 9.6 -> 9.4 |
   | table | 20 %, 1091 -> 1089, 23.5 -> 22.7 | 76 %, 1714 -> 888, 26.3 -> 23.3 | 21.2 -> 12.4 |
   | tank | 10 %, 1041 -> 1039, 21.9 -> 21.3 | 86 %, 1162 -> 699, 18.9 -> 17.6 | 15.4 -> 9.9 |
   | empty room | none | 96 %, 620 -> 620, 12.2 -> 12.2 | 8.3 -> 8.3 |

   Dear was not glass but the noise of painted surfaces, up to 1700 operations a pixel. The eight corners of a noise cell now share
   their work, its slope comes from the formula in place of three more noises, and octaves with cells under two pixels fade out (they
   could only flicker). The sun shadow searches with 8 reads on phones in place of 12 and stops early in full shadow. Pictures: mean
   change at most 0.08 of 255 at noon, single pixels up to 30 on edges of sun light; the grain of the painted table in low sun is gone.
   Wood grain (no model uses it now) loses its finest rings far away. What is left of an opaque pixel (views above): Flux 230-270 operations, sun and its shadow 100-270, the
   blend of the occlusion 100-125. Of a glass pixel: the way to the far side 370-390, reflection 70, the rest the entry, exit and light.
   The milliseconds are for 24 lanes x 4 cores x 800 MHz = 76.8 G lane-clocks a second and 1521 x 702 pixels, without the other passes [NEEDS TEST];
   they halve if every clock also does an addition. Reads of the same pixels: 19-23 a pixel of the picture in the glass views, 3-4 ms at the peak
   rate, 9-12 at a third of it. So neither is proven to be the limit, and both miss 4 ms; these shaders alone take a third or more of the 33 ms of 30 pictures a second. So the phone level may get nothing that
   runs on every opaque pixel for more than some 50 operations (0.7 ms). Next to try on a real phone: 16-bit arithmetic, which Bifrost
   runs at twice the rate ([Arm](https://developer.arm.com/community/arm-community-blogs/b/mobile-graphics-and-gaming-blog/posts/the-mali-gpu-an-abstract-machine-part-4---the-bifrost-shader-core),
   which also says that a volume read takes twice the cycles of a flat one; it describes G71, not G76).
   For the glass and Flux part alone, 4 ms is met by the count of reads only. Low (scale 0.5) takes 0.6 of all this. Not done: a copy at half resolution (about
   -0.7 ms, but everything behind clear glass gets soft) and Flux at half resolution (saves little: the way back up costs 4 reads itself).
   **First numbers from a real phone, and what the estimates missed.** Owner, 2026-12-24, Xiaomi 15 (Adreno 830), build 87ee82f without
   Flux, camera turning over the main scene, adaptive mode on with a target of 60, so partly at reduced quality; read off the FPS line:

   | preset | measured, pictures a second | measured, ms | estimated before |
   |---|---|---|---|
   | Low | ~55 | ~18 | none |
   | High | ~35 | ~29 | none |
   | High + RT | 19-20 | 50-53 | none |
   | Ultra | 23-29 | 34-43 | none |

   This phone had no estimate of its own. The one above is for a Mali-G76 at Medium: 4 ms by reads for glass and Flux, more by operations,
   without the other passes. An Adreno 830 should need a small part of that, so the counts missed most of the frame: they know shader work only.
   The cause [VERIFIED]: in landscape the app made a **new swapchain after every frame**. `Swapchain::create()` asks for the
   identity transform, Android's loader then answers `VK_SUBOPTIMAL_KHR` to every present
   ([source, `pre_transform != window_transform_hint`](https://android.googlesource.com/platform/frameworks/native/+/refs/heads/main/vulkan/libvulkan/swapchain.cpp)),
   and the app took that for "make a new one": wait for the idle GPU, new screen buffers, new framebuffers, no work of CPU and GPU at the
   same time. After the fix the same phone shows 60 pictures a second with every preset, 0 new swapchains (build bcceeb9, display at
   60 Hz, output 2670 x 1200, no throttling, table of the speed test, ms):

   | | Low | Medium | High | Ultra | High + RT |
   |---|---|---|---|---|---|
   | render size | 1335x600 | 1735x780 | 2136x960 | 2670x1200 | 2136x960 |
   | FPS | 60.7 | 60.7 | 60.7 | 59.4 | 60.7 |
   | GPU | 10.15 | 12.19 | 12.95 | 16.76 | 13.91 |
   | opaque + sky | 4.01 | 4.80 | 4.59 | 5.32 | 2.75 |
   | glass | 1.96 | 1.89 | 3.96 | 4.08 | (RT glass, water) 7.33 |
   | AO | - | 0.69 | 0.58 | 3.29 | 0.42 |
   | TAA | 1.18 | 1.35 | 1.04 | 1.15 | 0.75 |
   | bloom | - | 0.98 | 0.65 | 0.70 | 0.45 |
   | water, GPU | 0.56 | 0.52 | 0.60 | 0.52 | - |
   | post + UI | 1.54 | 1.01 | 0.50 | 0.35 | 0.35 |
   | water step, CPU | 5.66 | 5.65 | 6.61 | 5.37 | 5.32 |

   **These times are not prices.** Low has 2.5 times fewer pixels than High and takes nearly as long; High without water (13.96) or without AO (13.52)
   takes longer than with them. The GPU lowers its clock until the frame is only just ready for the display. So neither the reserve nor
   the price of a pass can be read from this table; that is what the full load below is for.

   **At full load** (same phone, build 33dda06, speed test, medians, ms) [VERIFIED]; always limited by the GPU, 1 % slower after a minute:

   | | Low | Medium | High | Ultra | High + RT |
   |---|---|---|---|---|---|
   | possible FPS | 451 | 244 | 113 | 61 | 73 |
   | GPU | 2.22 | 4.09 | 9.07 | 16.76 | 13.36 |
   | CPU, with recording and submission | 0.89 | 1.46 | 1.60 | 1.30 | 1.57 |
   | water step, own thread | 4.71 | 4.72 | 4.71 | 3.28 | 4.71 |
   | opaque + sky | 0.84 | 1.58 | 3.12 | 5.33 | 2.66 |
   | glass | 0.42 | 0.62 | 2.71 | 4.07 | (RT glass, water) 7.05 |
   | water, GPU | 0.12 | 0.17 | 0.41 | 0.51 | - |
   | TAA | 0.29 | 0.48 | 0.73 | 1.15 | 0.73 |
   | AO | - | 0.23 | 0.40 | 3.27 | 0.41 |
   | bloom | - | 0.37 | 0.51 | 0.72 | 0.48 |
   | post + UI | 0.34 | 0.34 | 0.34 | 0.35 | 0.34 |
   | scene copy | 0.06 | 0.11 | 0.23 | 0.38 | 0.16 |

   High without one thing, GPU: flat glass 6.65, no TAA 6.90, no SSR 7.66, no sun shadow 8.20, no AO 8.33, no water 8.40, no bloom 8.58, half the
   scale 3.01. TAA seemed to cost 2.17 where its pass takes 0.73: without TAA the renderer has no last picture for reflections and
   leaves SSR out too, and 0.73 + 1.41 is that sum. The row is now called "no TAA, SSR". From Medium to High the pixels grow 1.5 times, glass 4.4 times and opaque 2 times: the dear part was
   the second layer of glass and SSR, not the size. High needs 9.1 ms, so 90 Hz with a quarter to spare (8.9) was just missed, and
   the display stayed at 60 Hz as designed (or the phone is set to 60: unknown).

   **What was cut after that table** (High; pictures on lavapipe, 480 x 270 and 640 x 360, steps of 255):

   | what | picture | expected on that phone |
   |---|---|---|
   | lit frame, its copy and glow in `B10G11R11` (4 bytes), dithered; Low to High without rays. TAA history stays 16 bit | mean 0.2 | half the bandwidth of the lit frame, ms unknown |
   | opaque shader compiled for what the frame has (`constant_id` 1-8), on a thread; the general one draws until then | equal | unknown |
   | glass below Ultra: light with a share under 8 % is read from the cube by the short way; red and blue use the distance that green found | mean 0.1, single pixels up to 60 | with the next row 2.7 -> about 1.2 ms |
   | High: the glass behind the nearest glass is blended in with the opaque pass, as on Low; one pass and one copy less | mean 0.3 for both; the box around tank and glass is 12.0 / 16.1 from the traced picture, before 12.0 / 15.8 | |
   | SSR marches in clip space; with up to 24 steps no march where it could change less than 2 % of the light | at most 4 | up to 0.7 ms |
   | window light without arrays, horizon cut edge by edge | with the rows above | unknown |
   | AO keeps its depth: 4 reads in place of 7 on the way back up | at most 8 | about 0.1 ms |
   | sun shadow with 10 samples or fewer reads 2 x 2 texels at a time (`textureGather`): 4 + 5 reads in place of 8 + 10, for more texels | edges only: 0.1 % of the pixels by more than 16 | up to 0.4 ms |
   | glow with the compact format: 5 reads down and 4 up in place of 13 and 9 | mean 0.2, at most 4 | up to 0.2 ms |
   | Ultra: AO at half resolution, 16 samples | mean 0.06, at most 9 | 3.3 -> about 0.8 ms |

   The expected times are the phone's table times the ratio of the pass on lavapipe (640 x 360, one thread, against TAA, which did not
   change: opaque 1.40 -> 1.06, glass 0.71 -> 0.29), or guesses [NEEDS TEST]. Together High would take about 6.5 ms in place of 9.1, just at the aim, without what
   the compact format saves; 120 Hz by itself needs 6.7. Still open: `kPoisson` on Ultra, subpass inputs.

   **16 bit arithmetic, on trial** (`RenderSettings::half`, off; tab Optimizer; `--half`). `float16_t` where the device has `shaderFloat16`, so that lavapipe shows
   the loss as well (a `mediump` hint would do nothing there): TAA, glow, and of the opaque shader the way back up of AO, the filter of the
   sun shadow and two fits of curves. The rest of the opaque shader works on positions and on light in cd/m2 (up to 100 000), which 16 bits do not hold;
   it would have to be exposed first. Pictures at three presets: mean change 0.1 steps of 255 or less, at most 8. The speed test has the row "High: 16 bit" just before "High again"
   and a line "32 -> 16 bit" with the three passes [NEEDS TEST: is it faster at all].

   **Water step, 5.3 to 6.6 ms** where this server needs 1.8 or less. Not a slow path: clang makes NEON loops of all the
   large loops (checked in the arm64 assembly); only the search for the largest speed went one by one. By the model of `llvm-mca` for a Cortex-X4 (this phone has
   other cores [NEEDS TEST]) a step at rest took about 5.3 million cycles, 1.2 ms at 4.3 GHz; 6.6 ms would be a clock of about
   0.8 GHz, and the values come in steps (5.3, 5.7, 6.6) as clocks do. So: a low clock, as the thread slept most of the time. The step now has one division a
   cell in place of six, about 2.5 million cycles by the same model, and a thread of its own (`apps/showcase/water_runner.h`):
   60 steps a second whatever the frame rate; a frame shows the water between the last two finished steps, so one step and one
   frame behind the input (33 ms at 60 pictures a second, 25 at 120).

   **Speed test.** Button "Speed test" in the showcase (about 60 s), or `--headless out.png --speedtest N` with N frames per case; the same text goes to
   the log as lines with `SPEED`. At full load: frames go into an image that is not presented (`Swapchain::setHidden`), as fast as they
   come, ten a second are shown; so the clocks go up and FPS is what the device can do with these settings. "limit" names the slower
   side. "High again" at the end tells what heat has cost, "High, shown" is the frame rate on the display. A pass is charged with the
   time from the end of the one before to its own end. Sky and SSR are drawn inside other passes: only the rows "without" show SSR, the sky has none.

   **Frame rate.** By itself the app takes the highest rate of the display that the reserve allows with a quarter to spare, else 60. The
   reserve is measured in the same way, for 0.8 s two seconds after the start and again after the settings were open; the picture runs on meanwhile at some 40
   pictures a second. Asked for with `ANativeWindow_setFrameRate` (Android 11) and with the window's preferred display mode. If the rate is missed for a second
   it goes one step down, before the quality does; after two minutes the reserve is measured again. By hand: tab Optimizer. What the
   phone makes of the wish is [NEEDS TEST].

   **Adaptive quality.** Down one level (of 4) when the rate is more than 7 % below the target for a second and the time of the graphics card is
   above three quarters of a frame; when frames are missed the clock is up and that time can be trusted. If the card is not what is late,
   fewer samples would not help and nothing is lowered. Up only by the measured reserve, first 8 s after the quality was lowered: neither the frame rate nor the
   GPU time shows it under the pace of the display. The better level is on trial: measured at once, taken back below 1.1 times the target, and then asked for again after
   16, 32 ... 120 s. The old rule waited for 97 % of the target for 8 to 120 s and then guessed. While the settings are open they show and
   change the chosen values, not the lowered ones.

   **What a tile based GPU dislikes here** (weights are guesses from the sizes, for High at 2136 x 960 with 8 bytes a pixel, about 16 MB per
   full image [NEEDS TEST]). Fixed ones change no pixel (byte for byte equal pictures on lavapipe):

   | what | weight | state |
   |---|---|---|
   | swapchain made anew every frame | very high | fixed |
   | the whole frame waited for the image of the screen (`ALL_COMMANDS`) | medium: whole display steps when just too slow | fixed: scene and output are two submissions |
   | water pass loaded and stored colour and depth of the whole frame for a small tank | medium, ~49 MB | fixed: box of the water and its drops |
   | depth written back by passes that only read it | small to medium, ~8 MB each | fixed where `VK_EXT_load_store_op_none` exists; also ends a write-while-sampled hazard that synchronisation validation reported |
   | barriers from everything to everything, so vertices of a pass waited for the pixels of the last one | medium on Mali, small on Adreno | fixed without rays; with rays as before |
   | 9 reads of bounced light and 9 for AO per opaque pixel although both were off | medium (bounced light is off in all presets) | fixed |
   | frame created for storage use although no rays are traced: may switch its compression off | unknown, up to medium | fixed: only with rays |
   | sun shadow map (2048, Ultra 4096) and sky table drawn every frame | small; the table more on weak GPUs | fixed: only on change. While time flows, still every frame |
   | sky shader wrote depth, so it ran behind everything | small | fixed |
   | exposure buffer not marked read-only in the pixel shaders | unknown, small | fixed |
   | AO pass drawn while AO is off | very small | fixed |
   | water step on the render thread, 12 inner steps at 60 FPS, twice as many at 30: a slow phone gets slower | medium on weak CPUs | fixed: a thread of its own; step 3.7 -> 1.3 ms (clang -O2, this server, lively motion) |
   | all colour targets 16 bit float (8 bytes); `B10G11R11` halves them | high | done for the lit frame, its copy and the glow, dithered, below Ultra; the TAA history stays |
   | copy of the whole lit frame, then two more of the glass box | medium, 33 MB + boxes | open: only the box plus what bent rays reach would do; half size blurs |
   | 3 to 5 passes over the lit frame, each loads and stores its box | medium | one less on High (one layer of glass); more needs subpass inputs |
   | compositor turns the picture by 90 degrees (identity transform) | unknown | open: `post.frag` can draw rotated; an earlier attempt gave stretched pictures and wrong touches |
   | uniform switches keep dear paths in one shader (registers) | medium | done for the opaque shader; water and glass still ask |
   | no 16 bit arithmetic anywhere | medium to high on Mali | on trial: a switch, off by default, for TAA, glow and small parts of the opaque shader |
   | arrays read with a running index (`kPoisson`, clipped window polygon) may go through memory | unknown | polygon: done; `kPoisson` open |
   | sky at full resolution inside the opaque pass | small | open |
   | depth drawn first, then again with colour | small, few triangles | keep: AO, SSR and glass read it |

   **Changes at run time.** Draws may be moved, removed or added from geometry the renderer has, without a call; new vertices, indices or
   materials need `Renderer::sceneChanged()`, which waits for the GPU and uploads the scene whole (a hitch: for loading, not for every
   frame). Ray tracing steps aside until that call. `tests/test_runtime.cpp` (ctest `runtime_<mode>_<part>`, under validation, lavapipe) adds clear
   and frosted glass, swaps and removes, moves glass past the eye, resizes from 160 x 20 to 1 x 1, and compares each picture at rest with
   a renderer started on that scene: at most 0.8 steps of 255, mean over the picture; each mode is split into four tests, every one makes all changes and compares two of the eight pictures: 55-101 s each, two at a time, up to 215 s with other work on the machine. The cube of the surroundings keeps the exposure it
   was drawn with: after a sudden change of light, glass follows within about 20 frames.
4. **Shadows through glass**: shadow lookups multiply by transmittance (colored, Beer–Lambert).
   Patterned / frosted glass also widens the penumbra by the spread angle of item 3 — this gives
   the owner's "diffuse shadow with faint bright/dark variation".
5. **Caustics without ray tracing**: *caustic mapping* — rasterize a grid of light-space samples
   through the glass / water surface, refract in the vertex shader, splat into a light-space
   caustic texture, sample it when shading receivers. Used for the aquarium (water surface
   caustics on walls and floor) and bottles.
   *Items 4 and 5: design, nothing built* [OPEN]. One small picture seen from the sun (RGBA16F, 512 or less) beside the shadow map, with
   the light that arrives through glass and water. (a) Colour: glass faces are drawn with multiplying blend, each by exp(-absorption
   times its way) (1 - R), over the opaque depth. (b) Focus: a grid of points on glass and water is moved along the refracted sun ray to
   the opaque depth behind it; each triangle adds area before / area after, which is the brightening of a lens. For water the grid is the height field.
   Drawn anew only when sun, glass or water moves. Read once next to the sun shadow, where that says "lit"; one place holds one receiver, so
   what lies behind it in the same ray gets the same light. Phones: colour only, or off (5.2, 50 operations left). To be
   compared with the RT picture, whose sun ray today also meets opaque things only, so it needs coloured shadow rays first.
   *Water colour, 2026-12-23*: with the same light in the room (no Flux) the mirrored band in the tank differs from RT by (3, 3, 6) steps
   of 255, before (5, 4, 8): the way out through the far wall now loses its Fresnel part and the colour of the glass. With Flux the band is brown where
   RT is blue; that is not the water: the band mirrors the upper wall, which Flux and the raster frame show warm, while RT lights what
   lies outside the picture with the uniform estimate. The way through the bottom pane is still not counted.
6. **Surface layers** on any glass: dirt (albedo + roughness), smudges / fingerprints (roughness
   + slight normal), dust (top-facing), condensation (droplet normal map + roughness), **scratches**
   (a scratch layer with direction: each scratch glints as a line toward the light — anisotropic
   micro-groove BRDF).

#### Water in real time

Heightfield wave simulation from D3Physics (interactive ripples), normal from the heightfield,
optics as for glass with n = 1.33 + Beer–Lambert per channel + Snell's window from below,
caustic mapping, foam and bubbles. **Distance LOD**: sub-pixel waves become roughness
(LEAN / Toksvig-style), reflection steps budgeted by distance and roughness — this is exactly
what the old Minecraft pack (MatyanRT) did wrong (30 SSR steps + 8-fetch parallax per pixel at
any distance) [VERIFIED in `Noncency-shaders` code, 2026-11-24].

### 5.3 Offline renderer (G1)

- Unidirectional **path tracer**, spectral (hero-wavelength sampling) so dispersion, thin-film and
  water absorption are exact.
- Next-event estimation + MIS; **manifold next event estimation (MNEE)** for caustics through
  glass / water (light through the aquarium, bottles, ice).
- Volumetric path tracing for fog, ice bubbles, snow sub-surface.
- Same materials and scene as real time. Outputs EXR / PNG frame sequences; video via ffmpeg.
- **CPU backend first**: it runs in Claude's container (no GPU here), so images can be produced
  and checked during development. GPU compute backend (Vulkan, software BVH) after that.
- Also used as the **baker** for real-time precomputed transfer (5.2) and as the reference for
  image tests (FLIP / PSNR thresholds per tier).

### 5.4 Materials and close-up detail (G6, G7, G9)

- Texture map vocabulary used in this project: base color (albedo), **normal map** (changes how
  light hits the surface, not the polygons), bump / height map, displacement (moves actual
  geometry), roughness, metallic, ambient occlusion, emissive, opacity, transmission, thickness,
  subsurface color / radius, anisotropy direction, clearcoat, sheen.
- **Seeded procedural generators** (run on GPU at load, cached on disk, deterministic): paint
  orange-peel and roller texture, plaster, wood grain, laminate print, brushed / cast metal,
  plastic (3D-printed layer lines on printed parts!), fabric weaves (knit, plain, grille mesh),
  dust accumulation (by up-facing normal × cavity × age), scratches, fingerprints, rust.
- **Detail radius system**:
  - far: base material, LOD mesh;
  - mid: + micro-normal layers;
  - near (≈ < 1 m): + high-res procedural tiles, parallax;
  - macro (≈ < 20–30 cm): + **strand geometry** generated around the camera only (fabric fibers,
    fuzz, hairs), dust particles as real tiny meshes, shell / volumetric fuzz for fabrics.
  Transitions by dithered fade over several frames, hidden by temporal reconstruction.
- **Streaming**: virtual-texture pages and mesh LODs requested by distance + screen coverage;
  optimizer level (G8) controls off-screen processing and look-ahead.

---

## 6. D3Physics

### 6.1 Core

- Fixed time step, substepping. **XPBD** (extended position-based dynamics) as the unified
  constraint solver: rigid bodies, joints, soft bodies, cloth, ropes / chains, particles.
- Rigid bodies: sphere, box, capsule, convex hull, compound; static triangle meshes. Restitution,
  static / dynamic friction, rolling resistance.
- Broad phase: dynamic AABB tree (+ uniform grid for particles). Narrow phase: GJK/EPA + SAT
  for boxes.
- **Performance for P2** (1000 objects): islands + sleeping, data in SoA arrays with SIMD, job
  system across cores, CCD only for fast small objects, LOD for distant bodies (lower substeps).
  Target: 1000 active rigid bodies at 60 Hz within ~4 ms on Ryzen 5 3600 [NEEDS TEST].
- **Events**: contact begin / impact (impulse, relative speed, materials, point) → D3Sound
  (impact sounds, modal synthesis like D3SoundMC panels) and D3Graphics (decals, wetness, dust
  puffs).

### 6.2 Domains

| Domain | Real-time | Offline |
|---|---|---|
| Fracture (glass, ceramic) | pre-fractured seeded Voronoi pieces held by breakable constraints; break when impulse / stress exceeds material strength | runtime fracture at impact point, finer pieces, crack propagation |
| **Ice sheet (P7)** | 2D **bonded lattice / peridynamics plate** over a heightfield water layer; impact → flexural wave in ice + water; bonds break when strain exceeds the limit → radial + concentric cracks emerge naturally, dense at center, sparse far | same model at much higher resolution and time resolution (slow motion) |
| Water surface | heightfield / shallow-water waves, buoyancy by submerged volume | higher res + FLIP splash |
| Splashes / droplets | particles (position-based fluids), soak-in / fade on ground (P9) | FLIP / SPH |
| Sand, snow | heightfield with angle-of-repose relaxation + particles in active areas | MPM (material point method) |
| Grass, foliage | wind field + rotational springs, displacement field from contacts | same |
| Cloth | XPBD cloth (hoodie, curtains) | higher res |
| Air / wind / climate | low-res grid fluid → wind, dust motes, humidity → fog density for D3Graphics | same, finer |
| Light | uses d3core optics; e.g. sunlight heating, nothing heavy | — |
| Sound | geometry + materials + events export for D3Sound | — |

### 6.3 Real-time vs offline (P3)

Same solver, different settings (substeps, resolution, iteration counts). Chaotic systems
(fracture, splashes) diverge between settings, so the showcase pipeline is: **simulate offline →
store a cache → render the cache**; the editor preview uses real-time settings and is close but
not identical. Determinism with identical settings is guaranteed (D6).

---

## 7. Integration (X1)

- C API over d3core / d3physics / d3graphics.
- **Physics** embeds easily everywhere (Unity, Unreal, native, JNI).
- **Graphics**: a full second renderer inside Unreal / Unity is impractical. Integration means
  (a) the material / shading models (glass, water, fabric, procedural generators) emitted from
  Slang as HLSL for their pipelines, (b) render-to-texture for special views, (c) the offline
  renderer as an external tool. Honest limit, to be revisited.
- Minecraft: later, as D3ComboMC (D3SoundMC + D3GraphicsMC shader pack + D3PhysicsMC visual
  effects). Notes from 2026-11-24: Iris supports only OpenGL up to 26.3; its Vulkan successor
  Aperture is in private beta [VERIFIED via web, 2026-11-24]. MatyanRT is a Complementary
  Reimagined fork under the Complementary License — its code must not be reused [VERIFIED].

### 7.1 Flux in the renderer: what it lacks (2026-12-22)

The lookup (`shaders/flux.glsl`): the first cell whose centre lies in front of the surface, moved to the other side of a corner's
wall if that stands between, then hardware filtering only towards neighbours that no surface cuts off. `tests/test_flux.cpp`
mirrors it. rms error against a path tracer, old -> new:

| | 64 cells, day / lamp | 32 cells, day / lamp |
|---|---|---|
| open places | 10.1 -> 11.7 % / 2.9 -> 2.0 % | 12.8 -> 10.4 % / 3.8 -> 2.9 % |
| 3 cm from a corner | 38.6 -> 22.1 % / 24.4 -> 5.2 % | 32.1 -> 7.6 % / 34.9 -> 9.9 % |
| dark room behind a 2 cm wall, share of the lit side | 17 -> 10 % | 50 -> 0 % |

Wanted in D3 Physics, exactly:

1. Done 2026-12-23 (D3 Physics f477f0c): `textureInfo(true)` and `fillTexture(level, out, true)` give the places of surfaces in our
   packing; the private header `flux_impl.h` is no longer used. D3 Physics from f477f0c on is needed.
2. Done (683e6f2): the solver no longer leaks through thin walls. Dark room behind a 2 cm wall, 64 cells: 3.9 lx -> 0.000 lx, lit side
   39 lx; `d3_flux_tests` now demands less than 1 % at 64 cells too.
3. Done: a clear mesh that is not closed counts as a whole pane, for the sun and for the sweeps. We charged it twice: under a cloth that lets half
   of the sun through there was 0.249 of the light, now 0.495 (new test). The window stays the 5 mm box it was; it need not be one.
4. Done (79e4521): `flux_sample.glsl` for Vulkan, reading the first cell in front. We keep `shaders/flux.glsl`: with its `fluxPlace` in our
   shader an opaque pixel costs 167-190 operations more (empty room 620 -> 804, table 888 -> 1075) and a read, for the same picture (mean
   0.02 of 255 at most, single pixels 19); it also has no gloss from shared sides, no fade between levels, and lies in a
   repository that a build without Flux does not have. Its look round outer edges is taken over (the cell across, behind both walls), with one
   case more: where one wall and then another one is crossed, the way leads over the other neighbour first. Before, the floor within 12 cm of
   a dark side of a box with the lamp in it read up to 249 lx, as much as inside; now 0.000 lx at 64 cells, 0.1 at 32 (new test). By reading, not run:
   `fluxPlace` in D3 Physics lacks that second case. Price: 65-78 operations and one read a pixel (room 620 -> 685, table 888 -> 956).
5. Values of the first layer: more or better spread directions per cycle, so that even walls have no blotches after `settle(8)`.
   Here `settleCycles` is 16 at the start (twice the time), 48 at rest, `movingAverage` 16.
6. `setSun`: a sun that creeps every frame keeps the solver awake and its average short. We tell it only steps of 0.1 degree.
7. A namespace and target names of its own: both repositories use `d3`, `d3/core`; we compile Flux with `d3` renamed.
8. Openings are rounded to whole cells: +-7 % light in the test room, by where the grid falls.
9. 255 materials, one flat colour each; the sky has three colours, so the glow around the sun is spread evenly.

---

## 8. Showcases

### S1 Ice river (P7) — TikTok, offline render

Reference video received 2026-11-26 (owner upload; third-party footage, so it is **not**
committed to the repo — only this analysis). Format: 1080×1920, 60 fps, 14.8 s, with audio
[VERIFIED by ffprobe].

What the reference actually shows [VERIFIED by frame extraction]:

1. Camera on a high rock ledge (lichen-covered granite, dry grass in the foreground), looking
   down at a lake / slow river. Low, warm sun (late autumn / early winter), bare birches and
   pines on the far bank, blue sky.
2. A large angular boulder (~1–2 m, layered rock with cracks) is pushed off the ledge and falls
   for several seconds (part of it is slowed down — free fall alone would need >100 m).
3. The surface is **thin, perfectly clear "black ice"**: it reads as open water — mirror
   reflections of trees and sky, dark blue depth, a sunlit band. Only frozen-in twigs, leaves
   and white frost / snow specks reveal that it is solid. The owner remembers snow; the video
   shows specks, not snow cover.
4. Impact (≈ 6.5 s): within ~0.1 s a **spider-web fracture** appears: a dense fan of radial cracks
   from a bright crushed center, plus **concentric rings made of straight chords** between radial
   cracks. Over ~0.5 s more rings appear further out in pulses — they follow the outgoing
   **flexural (bending) wave** of the ice plate (what the owner calls a "shock wave"). Outer
   rings are faint, incomplete arcs; radial cracks thin out with distance.
5. Cracks are **white / pale blue lines**: thin air-filled gaps scatter and totally reflect
   light; in direct sun they glitter.
6. ≈ 1 s after impact a **plume of crushed ice + water spray** bursts up from the hole, glitters
   in the sun and drifts to the left (wind); the center becomes a white disc of slush.

Physics to reproduce: elastic ice plate on a water foundation (characteristic length
`l = (D / (ρ_w g))^(1/4)`, `D = E h³ / (12 (1 − ν²))`) — radial cracks from tensile hoop
stress first, ring cracks at multiples of the flexural wavelength as the wave travels outward;
brittle bonds in a lattice / peridynamics plate reproduce both. Then particles (ice fragments +
water droplets, wind drift) for the plume. Rendering: clear ice as a thin dielectric slab over
deep water (reflections, depth absorption), crack network as thin scattering sheets, sun glints.

Output: vertical 1080×1920, 60 fps like the reference (TikTok), offline render; real-time
preview at lower quality.

### S2 Bottles down stairs, S3 mug break

Rigid bodies + fracture + glass rendering + D3Sound impact sounds.

### S4 Room (R1–R5) — APK + desktop

See 2.3. The room is also the test bed for G3–G12.

---

## 9. Milestones

Order follows the owner's priority (graphics first). Each milestone ends with something
runnable and a proof (test output, image, or owner measurement).

| M | Content | Proof |
|---|---|---|
| M0 | Repo skeleton, CMake, d3core (math, units, seeded RNG / noise, job system), CI on GitHub Actions (Linux, Windows, Android) | CI green, unit tests |
| M1 | **Offline CPU path tracer v0**: camera, BVH, dielectric / rough dielectric / metal / diffuse, textures, sky, area lights, spectral; image tests | rendered PNGs committed under `docs/renders/` |
| M2 | Vulkan RHI + render graph; desktop window; Android shell (GameActivity) with stick, speed multiplier, look-drag, settings button | runs on desktop; APK installs [NEEDS TEST on phone] |
| M3 | Real-time PBR base: physical camera / exposure, physical sky + time-of-day, sun / spot / area lights with physical penumbra, tonemapping | screenshots vs M1 reference |
| M4 | **Glass** real time (5.2 items 1–6) + offline MNEE caustics | glass test scene, both modes side by side |
| M5 | Water: heightfield sim + optics + caustics; aquarium prototype | |
| M6 | Procedural seeded materials, detail radius, LOD / streaming, optimizer levels | |
| M7 | Precomputed transfer GI (baked with M1) + time scrubbing; volumetric fog | |
| M8 | Room content via multi-agent pipeline (X2) → APK + desktop build | APK to owner |
| M9 | D3Physics v1: rigid bodies, 1000-body benchmark, fracture, events → D3Sound | bench numbers |
| M10 | Ice showcase S1 (ice lattice + water + snow), offline render | video |
| M11 | S2 / S3 | videos |
| M12 | C API, Unity / Unreal plugin prototypes | |

Backlog: sand / snow MPM, cloth, wind field, Minecraft combo, Kinex engine, plate tectonics.

External consumer (owner's YudUi, "New Gen", only at the very end of that project): **water
player** — audio-reactive water surface behind a transparent window (bass = large slow
waves, highs = fine ripples), desktop behind refracted through the water, UI reflected in it.
Physics from D3Physics (heightfield waves), image from D3Graphics (water optics). Source:
`YudUi docs/newgen/FEEDBACK.md` on branch `claude/new-gen-features-bugs-uj0eq0`. ("Udemy" in
earlier notes was a voice-typing error for YudUi.)

### Progress against milestones (2026-11-26)

| M | State |
|---|---|
| M0 | done: CMake, d3core, tests, CI workflow written (cannot run: account Actions problem) |
| M1 | not started (CPU path tracer) |
| M2 | done: Vulkan RHI, passes, desktop + headless, Android shell with controls; APK 0.1.0 built in the container (Android SDK in /opt/android-sdk, NDK 27.3.13750724) and sent to the owner; on-device run [NEEDS TEST] |
| M3 | mostly done: physical camera/exposure, physical sky (multi-scattering) + time of day, sun PCSS with physical penumbra, window as polygon area light, ceiling lamp as Lambertian disk with PCSS, SSAO (full-res), one-bounce sun GI (RSM, quarter-res + edge-aware denoise), TAA, SSR with glossy blur, planar reflection in the window glass, bloom, AgX. Missing: spot lights, probe GI |
| M6 (partial) | close-up detail: GPU rug strands within a detail radius; alpha-masked sheer cloth (stochastic transparency); diffuse transmission for thin sheets; adaptive quality (target FPS) in the Optimizer tab |

Next steps for D3Graphics (in order):
1. Owner runs APK 0.1.0 on Xiaomi 15: start-up, rotation, touch, FPS per preset. (dl.google.com now allowed in the environment; build: `apps/showcase/android`, `local.properties` sdk.dir=/opt/android-sdk, `./gradlew assembleRelease -Pd3.ndkVersion=27.3.13750724`.)
2. Indirect light with spatial variation: sun patch / window as secondary sources (cheap probe grid baked by the CPU path tracer M1).
3. Glass flagship (M4): screen-space refraction with distance blur, ribbed door glass, aquarium.
4. Seeded procedural materials and detail radius (M6).

---

## 10. Verification

- Claude's container has **no GPU**. What can be proven here: unit tests, physics tests against
  theory (like D3Sound vs Sabine), the CPU path tracer and its images, Vulkan correctness through
  a software driver (Mesa lavapipe) [NEEDS check that it installs here].
- **Performance and look on real hardware** only from the owner: GTX 1660 (Windows), Redmi Note
  8 Pro, Redmi 9. Each milestone ships a bench mode that writes a CSV / screenshot the owner sends
  back.
- Real-time vs offline image comparison per scene with per-tier error thresholds.

---

## 11. Risks and honest limits

- Scope: this is years of work for a team in industry. Plan for vertical slices: a narrow,
  impressive scene first, generality later. A first showcase in weeks is realistic; "all of it in
  a week" is not.
- Fibers / dust at macro distance on a Mali phone: strand rendering must stay inside a small
  radius and budget [NEEDS TEST].
- Precomputed GI does not react to moved furniture; dynamic objects use probes.
- Chaotic physics: preview ≠ final unless baked (6.3).
- **D3Sound open-sourcing**: `D3Sound/public/music/` contains Portal / Portal Stories: Mel tracks;
  they cannot be published in an open-source repository.
- Asset pipeline by agents produces code-generated models (procedural generators → glTF);
  quality depends on stages; Blender headless (`bpy`) is an option if installable [NEEDS check].

---

## 12. Open questions (asked 2026-11-26)

1. ~~Reference video for S1~~ received, analysed in section 8. Open: exact copy of the reference
   (cliff + clear ice) or the owner's variant with snow on the banks?
2. First target: desktop (GTX 1660) or phone APK? First showcase: room or ice river?
3. D1 C++20 + C API, D2 Vulkan, D3 Slang — confirm.
4. D8 license.
5. Room: real photos of the owner's room / door glass / speaker for reference? Floor type?
6. Offline video format for TikTok (1080×1920? fps? length? slow-motion factor).
7. Ice scene details: river width, light (sunny / overcast), time of day, stone vs mud clod.
8. Udemy "player with blurred water background" — what exactly it is.
9. UI language of the showcase (RU / EN).

---

## 13. Log

| Date | What |
|---|---|
| 2026-11-24 | Discussion: tiers, glass physics, FythOS context, Minecraft / Iris status, MatyanRT review. |
| 2026-11-26 | Requirements captured, plan written. |
| 2026-11-26 | Room replica from the owner's photos: model pipeline (one file per model, studio sheets, prebuilt engine), 7 model groups x create/refine/polish by agents. Engine for realism (dev-engine): rug strands, lamp disk + PCSS, profiled skirting, full-res AO with accurate depth normals, alpha-masked sheers, SSR, planar window reflection, street + hallway, presets Low..Ultra, transmission, bloom, GI denoise, adaptive quality. |
| 2026-11-26 | Reference video analysed. Owner answers: phone first, replicate the video, C++/Vulkan, Apache-2.0, EN default UI, graphics then physics. v0.1 renderer + showcase written and verified headless; sky model calibrated (multiple scattering added after tests showed single scattering 2-3x too dark). |
| 2026-12-22 | Glass without rays: two layers (near glass over water over far glass), Snell and exact Fresnel at both faces, Beer-Lambert per material (`Material::absorption`), total reflection inside, colour fringes, frosted glass from the frame's mips, surroundings cube. Levels: Low/Medium 1, High 2, Ultra 3. Compared with the RT path: ball, prism, tumbler and tank agree in shape. The RT path drops the part reflected inside the glass (`T *= 1 - R` in `rt_core.glsl`), so its ball is darker than ours; it also ignores roughness. Undo: `--glass 0` or `glassQuality = 0`. |
| 2026-12-22 | Indirect light from D3 Physics' Flux as an option (`D3_FLUX_DIR`): the renderer knows only `IndirectVolume`; `d3flux/` turns the scene into meshes and flat materials and is compiled with `d3` renamed, because both repositories define the same namespace, headers and targets. The volume replaces the uniform estimate, the window polygon and the one-bounce sun, never adds to them, and takes the binding of the latter (still 16 samplers). Upload: one level per frame through a buffer per frame slot, no waiting. `tests/test_flux.cpp` compares with an independent path tracer in a small room: rms error 10 % by day and 3 % by lamp with 64 cells, 13 % and 4 % with 32; the best uniform value would give 32 % and 14 %. Undo: build without the option, or `--flux 0`. |
| 2026-12-22 | Motion measured (5.2): TAA no longer shakes with the jitter; two cubes of surroundings that blend over 8 frames in place of one whose faces lag; frosted glass takes 4 / 8 / 12 samples; pictures of the glass are read only inside the box drawn in this frame. New: `--seq --still --fps --pan --track --turn` in the headless showcase, `tools/motion_diff.py`. Undo: revert the commit; only the blend: `kProbeFadeFrames`. |
| 2026-12-22 | Second look at the glass (5.2). Tank: the way through the water starts at the wall where the ray enters (it began at the point where the unbent eye ray met the bottom) and is solved in the nearest layer, so all levels have it. Dark and bright lines: the march in the cube took thin things (the cut rim of the tank) for what lay behind them; a jump in depth is now an edge to pass. The frame is not read where glass is drawn over it. Phone level: 2 exit steps and a finer march, no dark patches on the ball. Undo: revert the commit. |
| 2026-12-22 | Flux lookup (5.2, 7.1): knows the walls between cells, for any room; the clamp to the known box is gone. The texture has one more block of `cells` slices; a volume that exceeds the device's 3D limit is refused with a message. 16 cycles at the start in place of 8: settling takes about twice as long. New tests: corners, dark room behind a thin wall. Undo: revert the commit; only the start: `FluxOptions::settleCycles`. |
| 2026-12-22 | Phone cost of glass and Flux cut by about 40 % by count (5.2). Undo: `fluxInfo.w = 1` brings the gloss reads back, `probeQuick` out of `glass_refract.frag` the exact reflections. The lookup starts 0.1 cell towards the eye (0.05 left single bright dots in a corner: walls are stored in twentieths of a cell). |
| 2026-12-22 | Scenes that change at run time (5.2): draws are known by content, not by place; `Renderer::sceneChanged()` for new geometry and materials. Before, the GPU read past the end of the index buffer, a swap of two draws kept the old glass, the first frosted glass had no blur, and Flux kept the light of a removed thing. Textures, piles and water stay as at the start [OPEN]. Undo: revert the commit. |
| 2026-12-23 | Arithmetic of glass and opaque pixels counted from the SPIR-V along the path taken (5.2, `tools/shader_cost.py`); noise of materials made cheap and limited to what a pixel can show, 8 blocker reads on phones, early end in full sun shadow. Painted table 1714 -> 888 operations a pixel. Undo: revert the commit; for the look alone, pass 0 as `perPixel` to `fbm` and set `seen = 1` in `materials.glsl`, `nSearch = 12` in `lighting.glsl`. |
| 2026-12-23 | The run-time test split into four parts per mode (12 tests, 16 with Flux); same comparisons, same limit of 1.0, same 40 frames at rest. Parts that leave a comparison to another one run on for 4 frames there. `d3_runtime_tests` without arguments still does all in one go. Undo: revert the commit. |
| 2026-12-23 | Tank: a ray that leaves through the far wall loses the Fresnel part and the absorption of that pane (5.2 item 5). Coloured shadows and caustics put off, design noted under items 4 and 5. Undo: revert the commit. |
| 2026-12-23 | Flux through its public calls only (7.1, items 1-4); the 1 % check on light behind a thin wall holds at 64 cells; no light round outer edges; cloth no longer too dark. Undo: revert the commit (needs `flux_impl.h` again); for the edges alone, take the last part of `fluxPlace` out of `shaders/flux.glsl`. |
| 2026-12-24 | First numbers from a phone (5.2): the app made a new swapchain in every frame in landscape; fixed. Speed test in the showcase, GPU time of every pass, amber line when adaptive quality is lowered. Work that tile based GPUs dislike cut without changing a pixel; the list with weights is in 5.2. Undo: revert the single commits; for the submission in two parts alone, never set `App::outputCmd` and give the wait semaphore to the first submission in `swapchain.cpp`. |
| 2026-12-24 | Reserve, water thread, frame rate (5.2). Speed test at full load; water on a thread of its own; 90 / 120 Hz where the reserve allows. The smoothed FPS came from the mean of rates, where the first frame counted as millions a second and hid slowness for some ten seconds; now from the mean of times. Undo, each alone: `fullLoad = false` in `SpeedCase`; the call `setWaterThread(true)`; `rateMode_ = 60`. |
| 2026-12-24 | Adaptive quality by missed frames, GPU time and the measured reserve (5.2, "Adaptive quality"). Undo: revert the commit. |
| 2026-12-24 | High made cheaper after the first table at full load (5.2, "What was cut"). Aim: under 6.5 ms on an Adreno 830. Undo, each alone: `compactFrame = false`; return null from `Renderer::opaqueFor()`; `glassLayers` back to `glassQ >= 2`; `littleLight()` false; `traceSSR` with `spec` returns the plain one; `aoFullRes = true` for Ultra. |
| 2026-12-26 | Tank against the traced picture (5.2, "Tank, 2026-12-26"): RT follows 16 interfaces in place of 8; water mirrors the cube; its far sides no longer cover its surface; the cube is asked at the walls of the room. Undo, each alone: `rtMaxBounces = 8`; `waterCubePipe_` never bound; the `discard` in `water.frag`; `wallAhead()` returning 0 in `cube_quick.glsl` and 1e9 in `glass_refract.frag`. |
| 2026-12-26 | 16 bit arithmetic behind a switch, with its row in the speed test (5.2). The speed test now waits for special pipelines, so no case is partly drawn by the general shader. If the phone gains nothing: remove `half`, `D3_HALF` and the four variants in `CMakeLists.txt`. |
