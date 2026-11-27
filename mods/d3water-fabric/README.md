# D3 Water (Fabric, Minecraft 26.3)

Water that moves. Client side only: a visual effect, nothing about collisions, fluid
states or the server changes, so it works on any server.

* a slow swell on every water surface (the surface vertices ride it);
* short wind chop and light on the slopes, per pixel;
* ring ripples from everything that touches water near you: swimming and wading mobs
  and players, boats, things falling in, rain.

How it works: the mod marks water vertices when chunks are meshed (alpha 253), extends
the terrain uniform block with the time and up to 24 ripples, and replaces the vanilla
`core/terrain` shaders with versions that move and light marked vertices. The ripple
maths lives in `dev.d3.water.Ripples` and is mirrored in `include/d3water.glsl`.

Settings: `config/d3water.properties` (`enabled`, `swell` in blocks, `shading`).

Build: JDK 25, `./gradlew build` (runs the numeric checks), jar in `build/libs`.

Limits: renderers that replace the vanilla terrain pipeline or its shaders (Sodium,
Iris shader packs) do not run this shader, so the effect does not show with them.
Status: builds and loads; the shaders pass an offline GLSL compile; not yet verified in
a running game (no display on the build machine).
