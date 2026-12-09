# D3 Combo (Forge, Minecraft 1.20.1)

Port of the Fabric 26.3 mod in `../d3combo-fabric` (same features, same config, same
shader-pack bridge format). Client side only, visual only: collisions, fluid states and
the server are untouched, so it works on any server.

* moving water: a slow swell on every water surface, short wind chop and light on the
  slopes per pixel, ring ripples from everything touching water near you (mobs, players,
  boats, things falling in, rain);
* debris: a broken block falls apart into up to 27 small textured cubes that bounce,
  roll, settle on a face and fade (`client/physics/`).

How the water is drawn on 1.20.1:

| Setup | Mesh side | GPU side |
|---|---|---|
| vanilla chunks | `LiquidBlockRendererMixin` gives water vertices alpha 253 | `assets/minecraft/shaders/core/rendertype_translucent.*` (+ D3 uniforms, set each frame by `WaterUniforms`) |
| Embeddium 0.3.x | `FluidRendererMixin` meshes water with a copy of its material carrying bit 7 | `ShaderLoaderMixin` patches `sodium:blocks/block_layer_opaque.vsh/.fsh` at load; `ChunkShaderInterfaceMixin` binds and sets the uniforms |
| Oculus shader pack | nothing (the pack draws water) | the pack reads `d3combo:bridge` (format in `ShaderBridge`) |

The wave and ripple maths lives in `dev.d3.combo.Ripples` and
`assets/minecraft/shaders/include/d3water.glsl` (shared by both GPU paths).
The Embeddium mixins are `@Pseudo`, skipped by a config plugin when Embeddium is absent,
and `require 0`: an unknown Embeddium build only turns the water effect off.

Settings: `config/d3combo.properties` (`enabled`, `swell` in blocks, `shading`, `debris`,
`debrisBudget`, `debrisSeconds`).

Shader packs: in `shaders.properties` declare e.g. `customTexture.d3bridge=d3combo:bridge`
and read it as in the Fabric README (Nonsense: `shaders/lib/d3/d3combo.glsl`).

Build: `./gradlew build` (JDK 17 through the Gradle toolchain; runs the numeric checks);
the jar is `build/libs/forge-1.20.1_d3Combo-<version>.jar`. Embeddium and Oculus are
compile-only, read from `compatMods` in `gradle.properties` (a mods folder).
Dev run: `./gradlew runClient [-PwithEmbeddium] [-Pd3comboSmoke=<dir>]` (the smoke test
builds a pool, splashes, breaks blocks, saves screenshots to `<dir>/screenshots`, quits).
