# D3 Combo (Fabric, Minecraft 26.3)

Water that moves. Client side only: a visual effect, nothing about collisions, fluid
states or the server changes, so it works on any server.

* a slow swell on every water surface (the surface vertices ride it);
* short wind chop and light on the slopes, per pixel;
* ring ripples from everything that touches water near you: swimming and wading mobs
  and players, boats, things falling in, rain.

How it works: the mod marks water vertices when chunks are meshed (alpha 253), extends
the terrain uniform block with the time and up to 24 ripples, and replaces the vanilla
`core/terrain` shaders with versions that move and light marked vertices. The ripple
maths lives in `dev.d3.combo.Ripples` and is mirrored in `include/d3water.glsl`.

Settings: `config/d3combo.properties` (`enabled`, `swell` in blocks, `shading`).

Build: JDK 25, `./gradlew build` (runs the numeric checks), jar in `build/libs`.

Shader packs: a pack cannot receive values from a mod, but it can sample a texture by
its game identifier. Every frame the mod writes its state (ripples, swell, strength)
into `d3combo:bridge`, a 32 x 4 texture; the format is in `ShaderBridge`. A pack that
supports D3 Combo (Nonsense: `shaders/lib/d3/d3combo.glsl`) reads it and draws the
ripples in its own water. With a shader pack active the vanilla-shader path above does
not run, so packs without that support show no D3 water.
Status: builds and loads; the shaders pass an offline GLSL compile; not yet verified in
a running game (no display on the build machine).
