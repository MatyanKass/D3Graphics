# D3Graphics: optional hardware ray tracing (design)

Date: 2026-12-02. Branch: `feat/raytracing` (from `ccr-ee4bda70-jbsqxa`).
Goal (owner): real refraction through glass and water (Snell + exact Fresnel), reflections,
where possible RT shadows and dispersion (different n for R/G/B). RT is an **option**: a
switch, and an automatic fall back to the current raster path when the GPU lacks it.
Priority is speed: playable on GTX 1660 and, where Vulkan ray query exists, Adreno 830.

## 1. What the hardware actually offers  `[VERIFIED]` on the dev PC

`vulkaninfo`, NVIDIA GeForce GTX 1660, driver 621.40, Vulkan 1.4.357:

| Extension | GTX 1660 |
|---|---|
| VK_KHR_acceleration_structure | yes (`accelerationStructure = true`) |
| VK_KHR_ray_tracing_pipeline | yes (`rayTracingPipeline = true`) |
| **VK_KHR_ray_query** | **no** |
| VK_KHR_deferred_host_operations, buffer_device_address, descriptor_indexing, spirv_1_4 | yes |

So the recommended "ray query from existing shaders" path **does not run on the owner's PC**.
Adreno 830 (Xiaomi 15) is the opposite case `[FROM MEMORY]`, `[NEEDS TEST]`: Qualcomm exposes
VK_KHR_ray_query (Adreno 740+) and not the ray tracing pipeline.

## 2. Options considered

| | Ray query only | RT pipeline only | **Shared trace core, two thin backends** |
|---|---|---|---|
| GTX 1660 | ✗ (no extension) | ✓ | ✓ (pipeline) |
| Adreno 830 | ✓ | ✗ | ✓ (query) |
| Code | compute shader | raygen/miss/chit + SBT | one `rt_core.glsl`, `trace()` implemented twice |

**Choice: shared core with two backends.** All shading lives in `shaders/rt_core.glsl`
and works on a plain `Hit {t, instance, primitive, bary, frontFace}` record. Only the
function that finds the hit differs:

- `query` backend: `rt_*.comp` compute shaders, `rayQueryEXT` (`traceRayEXT` never used);
- `pipeline` backend: `rt_*.rgen` raygen shaders calling `traceRayEXT`, one tiny closest-hit
  shader that writes the hit record into the payload, one miss shader. No any-hit shaders.

Backend selection: `auto` prefers query (no SBT, cheapest dispatch), else pipeline, else off.
A full recursive RT pipeline (shading in hit shaders) is rejected: slower on the emulated
GTX 16xx path, impossible on Adreno, and doubles the shading code.

## 3. Hybrid frame (what changes in `renderer.cpp`)

Raster stays the primary-visibility renderer (G-buffer-free forward pipeline is unchanged).
RT is added only where raster lies:

1. **RT sun shadows** (setting `rtShadows`): compute/raygen pass after the depth prepass.
   Reconstruct world position from depth, one shadow ray per pixel towards a point
   sampled on the sun disk (angular radius from the atmosphere code → physical penumbra,
   noise resolved by TAA), opaque instances only (cull mask `0x01`). Writes `rtShadow_`
   (R8, render resolution). `opaque.frag` uses it instead of PCSS when the frame flag is set.
   Lamp shadows keep the shadow map.
2. **RT transparency** (glass + water): after the opaque/sky part of the main pass, the lit
   opaque frame is copied to `sceneColor_` (this copy already exists for water). Then the RT
   pass, per pixel:
   - primary ray against transmissive instances only (mask `0x02`), `tMax` = opaque depth
     distance → miss = pixel untouched (early out, most pixels);
   - hit → dielectric path, up to `rtMaxBounces` interfaces (default 8): exact unpolarised
     Fresnel, Snell refraction, total internal reflection, Beer–Lambert absorption inside
     the medium, a small medium stack (air / glass / water) so water inside a glass tank
     uses n_water/n_glass at the wall;
   - the reflected branch is traced once at the first interface (RT reflection), the
     transmitted branch is followed; energy split by Fresnel, not by a random choice;
   - where a path ends on an opaque surface: if that point projects on screen and matches
     the depth buffer (±1 %), reuse the lit HDR from `sceneColor_` (keeps GI, SSAO, PCSS,
     lamp — everything raster computed); otherwise shade it in RT: sun (with a shadow ray),
     ceiling lamp, window light estimate and the ambient cube, material albedo/texture;
   - a miss shades the sky from the sky-view LUT.
   - **dispersion**: per-material Abbe number; n(λ) from Cauchy fitted to n_d and V_d at
     R/G/B wavelengths (≈ 650 / 550 / 450 nm). Mode 1 (default): one colour channel per
     pixel per frame (hero wavelength, weight 3), TAA integrates; mode 2: three paths.
   - writes final pre-exposed radiance into `hdr_` (storage image) → TAA, bloom, AgX as now.
   With RT on, the raster glass/water/glass-outer draws are skipped (droplets stay raster).
3. Timestamps around the RT passes and around the whole frame (`FrameStats::gpuMs`,
   `rtMs`) for the benchmark.

## 4. Acceleration structures

- **BLAS per `DrawItem`** (opaque, glass, glass-outer), built once at init in one command
  buffer, `PREFER_FAST_TRACE`, geometry = the draw's index range in the shared vertex and
  index buffers (`vertexOffset`, `firstIndex`), local mesh space, `OPAQUE` flag (no any-hit).
  Alpha-masked draws are left out of the BLAS set for v1 (they cast no RT shadow; raster
  still draws them) — `[OPEN]` stochastic alpha later.
- **Water**: CPU fills a per-frame-slot host-visible vertex buffer from the height field in
  `updateWater` (128×60 grid, 15k triangles), BLAS built with `ALLOW_UPDATE` and **refit**
  (`MODE_UPDATE`) every frame; full rebuild every 64 frames to keep quality. Side walls of
  the water volume are included so the volume is closed.
- **TLAS**: one instance per BLAS, `transform = DrawItem::model`, `instanceCustomIndex` =
  draw index (water = special index), mask `0x01` opaque / `0x02` transmissive. Rebuilt every
  frame on the GPU (a few hundred instances: microseconds) → moving objects only need their
  `model` changed; skinned / deforming meshes need a BLAS refit like the water.
- Shaders fetch vertices/indices through the existing buffers bound as storage buffers
  (no buffer-device-address pointers in shaders, so the same code works on both backends) and
  a `DrawInfo` SSBO (firstIndex, vertexOffset, material, kind, normal matrix).

## 5. Materials

`MaterialGPU::extra` (yzw were reserved): `y` = IOR n_d (0 → 1.52 default for glass),
`z` = Abbe number V_d (0 = no dispersion), `w` = flags (bit 0: thin sheet — a single quad
such as the window pane is a thin slab: Fresnel of both faces, no bending). `Material` gets
`ior`, `abbe`, `thinGlass` fields. Water: n = 1.333, V_d ≈ 55.7, absorption from `WaterBody`.

## 6. Switch and degradation

- `ContextDesc::rayTracing` (request) → `Context::rt` caps `{query, pipeline}`. Extensions and
  features are enabled only if the whole set is present and features report true; any
  failure → caps cleared, log line, raster path. Ray-tracing entry points are loaded with
  `vkGetDeviceProcAddr` (Android's loader does not export them).
- `RenderSettings::rayTracing` (on/off at runtime, no device re-creation), `rtShadows`,
  `rtDispersion` (0/1/2), `rtMaxBounces`, `rtBackend` (auto/query/pipeline).
  `Renderer::rtAvailable()`, `rtBackendName()`. If RT is off or unavailable the frame is
  byte-for-byte the old raster frame.
- Desktop CLI: `--rt 0|1`, `--rt-backend auto|query|pipeline`, `--rt-shadows 0|1`,
  `--bench N` (prints mean GPU ms over N frames after warm-up). UI: a "Ray tracing" checkbox
  greyed out with the reason when unsupported.
- RT shaders are compiled with `--target-env spirv1.4` (needs VK_KHR_spirv_1_4 on a 1.1
  device); the raster shaders keep `vulkan1.1`.

## 7. Performance plan

GTX 1660 has no RT cores; the driver runs BVH traversal on the shader cores. Budget: RT
shadows ≤ 2 ms and transparency ≤ 3 ms at 1080p for the room scene. Levers if over budget:
shadows at half resolution + upsample; primary transmissive test from a raster stencil mask
instead of a ray; `rtMaxBounces` 4. Measured numbers go to §9.

## 8. Verification

Headless renders RT off/on (`docs/renders/rt-*.png`), validation layers on with 0 errors,
`--bench` timings with RT on/off, forced-unsupported run (`--rt-backend none`, and a build
where caps are cleared) to show the fallback, d3_tests green.

## 9. Results

Measured 2026-12-03 on the GTX 1660 (driver 621.40), headless, default void-room camera,
High preset (render scale 0.8), pipeline backend (the only one this GPU has). GPU time from
timestamps, median over 200-400 frames after 30 warm-up frames (`--bench`).

| Output | RT | GPU total | AS builds | RT shadows | RT glass/water |
|---|---|---|---|---|---|
| 1280x720 | off | 2.2 ms | - | - | - |
| 1280x720 | on, shadows on | 4.1 ms | 0.16 | 0.36 | 2.3 |
| 1280x720 | on, shadows off | 3.2 ms | 0.16 | - | 2.1 |
| 1920x1080 | off | 3.0 ms | - | - | - |
| 1920x1080 | on, dispersion 0 | 7.8 ms | 0.16 | 1.97 | 2.9 |
| 1920x1080 | on, dispersion 1 (default) | 10.6 ms | 0.16 | 1.97 | 5.7 |
| 1920x1080 | on, dispersion 2 | 13.9 ms | 0.16 | 1.97 | 9.2 |
| 1920x1080 | on, dispersion 1, 4 interfaces | 9.7 ms | 0.16 | 1.97 | 4.7 |

Budget check at 1080p: shadows 2.0 ms (at the 2 ms budget), glass/water 2.9 ms without
dispersion (within 3 ms), 5.7 ms with the default hero-wavelength dispersion (over: the second
path diverges inside every warp). Headless timings vary +-20 % run to run (the queue idles
between frames). Renders: `docs/renders/rt-off.png`, `rt-on.png`, `rt-*-closeup.png`; 0
validation errors with RT on and off.

Deviations from sections 3-5, decided during implementation:
- The water BLAS is the free surface only. The sides and bottom of a `WaterBody` are its
  container's faces, and water faces lying on them z-fought with the glass (alternating
  water->air TIR and water->glass refraction per pixel). Whether a point is in the water is
  decided from the height field wherever a glass face is crossed (`rtInsideWater`); glass
  uses a 4-deep material stack.
- The glass/water pass is dispatched over the screen box of the transmissive objects only.
- Dispersion mode 1 uses the green path as a control variate: `L_G + 3 e_c (L_c - L_G)[c]`,
  same mean as one channel at weight 3, but noise only on the colour fringes (the plain
  weight-3 channel left strong chroma noise through the 10 % TAA blend).
- The reflected branch at the first interface sees opaque geometry only (other glass is
  skipped).
- The ray query backend compiles and is selectable but could not be run on this PC.
