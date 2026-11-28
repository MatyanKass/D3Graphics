# D3 Combo (Fabric, Minecraft 26.3)

Water that moves. Client side only: a visual effect, nothing about collisions, fluid
states or the server changes, so it works on any server.

* a slow swell on every water surface (the surface vertices ride it);
* short wind chop and light on the slopes, per pixel;
* ring ripples from everything that touches water near you: swimming and wading mobs
  and players, boats, things falling in, rain.

**Debris (D3Physics for Minecraft).** A broken block falls apart into solid pieces
instead of flat dust squares: up to 27 small cubes, each keeping the part of the block's
texture it was cut from. They are pushed away from the hit, fall, bounce off the world,
roll, tip over onto a face, lie for a few seconds and fade out. Each piece is a particle
(six quads, one box sweep per tick while it moves, nothing once it sleeps), the number
alive is capped (`debrisBudget`), and far or busy scenes get 8 pieces per block or the
vanilla dust. Code: `client/physics/`.

How the water works: the mod marks water vertices when chunks are meshed (alpha 253), extends
the terrain uniform block with the time and up to 24 ripples, and replaces the vanilla
`core/terrain` shaders with versions that move and light marked vertices. The ripple
maths lives in `dev.d3.combo.Ripples` and is mirrored in `include/d3water.glsl`.

Settings: `config/d3combo.properties` (`enabled`, `swell` in blocks, `shading`, `debris`,
`debrisBudget`, `debrisSeconds`).

Build: JDK 25, `./gradlew build` (runs the numeric checks), jar in `build/libs`.

Shader packs: a pack cannot receive values from a mod, but it can sample a texture by
its game identifier. Every frame the mod writes its state (ripples, swell, strength)
into `d3combo:bridge`, a 32 x 4 texture; the format is in `ShaderBridge`. A pack that
supports D3 Combo (Nonsense: `shaders/lib/d3/d3combo.glsl`) reads it and draws the
ripples in its own water. With a shader pack active the vanilla-shader path above does
not run, so packs without that support show no D3 water.
Status: builds and loads; the shaders pass an offline GLSL compile; not yet verified in
a running game (no display on the build machine).
