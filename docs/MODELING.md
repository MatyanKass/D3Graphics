# Modelling guide (showcase models)

Every object in the showcase room is a C++ function in its own file
`apps/showcase/models/<id>.cpp`, registered with `D3_MODEL`. The room
(`apps/showcase/room.cpp`) places models by id; a missing model is skipped. This lets
several people (or agents) build models in parallel without touching each other's files.

Reference: `apps/showcase/models/wooden_stool.cpp` (textured, bevelled, deterministic).

## Rules

1. **One file per model, only your files.** Do not edit any other file (engine, room,
   other models, CMake). Helper functions go in an anonymous namespace in your file.
2. **Units and frame.** Metres. +Y up. Origin = centre of the footprint on the floor
   (y = 0) — for objects that sit on something else (sill items, desk items), y = 0 is
   the surface they stand on. The front faces **+Z**. Declared size in `D3_MODEL(id,
   summary, width_x, height_y, depth_z)` must match the real object.
3. **Real proportions, original designs.** Use real-world sizes (door 2.0 m high, ceiling
   2.65 m, sill top at 0.85 m, desk top 0.75 m, seat 0.45 m, A4 21 x 29.7 cm, laminate
   board 1.38 x 0.19 m). The room has the shell of a real flat, but every piece of
   furniture and every object is designed by us: no replicas of anyone's belongings,
   no brands, logos, real text or copied artwork.
4. **No perfectly sharp edges.** Use `roundedBox` (r = 1–3 mm for small parts, 3–8 mm for
   furniture panels), `lathe` for turned/round parts, `tube` for rails, cables and bent
   metal, `sheet` for cloth, paper, blinds and anything soft (mark it two-sided:
   `m.emit(mat, true)`), `extrude` for shaped flat parts (desk tops, cut-outs).
5. **Materials are physical.**
   - `albedo` is linear RGB. Use `srgb(r, g, b)` to convert colours picked from photos —
     but photos are exposed and white-balanced, so keep albedo within 0.02 (black
     plastic) … 0.85 (white paint). Nothing is 1.0.
   - Metals: `metallic = 1`, albedo = F0 (steel ~0.56, aluminium ~0.91, brass
     (1.0, 0.78, 0.34) scaled ~0.9, chrome 0.55).
   - Roughness: glossy lacquer 0.15–0.3, satin wood 0.35–0.5, matte paint 0.8–0.9,
     fabric 0.85–1.0, plastic 0.3–0.5.
   - Glass and water: separate draw with `m.emit(mat, false, false, DrawKind::Glass)`
     (the renderer treats glass draws as thin dielectric panes for now).
6. **Textures from code.** `m.texture(name, albedoRough(u,v), height(u,v), bump, opacity(u,v))`
   generates a 1024 x 1024 tile once at load: return `vec4(linear rgb, roughness)`; the
   optional height (0..1) becomes a normal map. Set `material.albedoTexture`,
   `normalTexture`, and `uvScaleU/V` (= repeats per metre of mesh UV; mesh UVs are in
   metres for `quad`, `roundedBox`, `lathe`, `tube`, `sheet`).
   Budget: **at most 2 textures per model**. Texture and material names are global:
   always prefix them with your model id (`"kids_desk/beech"`), never use another
   model's names. Keep textures tileable (use the `period` argument of `noise2`/`fbm2`). Never copy third-party images,
   logos, characters or designs: patterns are your own.
7. **Deterministic.** Randomness only from `m.rng` (seeded per instance) or seeded
   noise. No `rand()`, no time.
8. **Budget.** Large furniture ≤ 40k triangles, small objects ≤ 8k, clutter groups
   ≤ 30k. Keep draws per model reasonable (≤ 40 `emit` calls): merge parts with the same
   material before emitting.
9. **Two-sided only when needed** (cloth, paper, blinds) — it costs shading.

### Sheer, see-through and fuzzy materials

- **Alpha-masked cloth** (gauze stripes, net curtains, lace, mesh): give the texture an
  opacity function (5th argument, 0..1) and set `material.alphaMask = true`. The
  renderer uses stochastic transparency resolved by TAA, so 0.3 really lets 70 % of the
  view and of the sunlight (shadow map) through. Emit two-sided.
- **Thin translucent sheets** (blinds, lampshades, paper, thin curtains): set
  `material.transmission` (0..1, typical 0.3–0.6): light hitting the back side (sun and
  sky through the window) comes out diffusely on the front, tinted by the albedo.
- **Pile** (rugs, carpets, towels, plush): emit the base mesh, then add a
  `d3::gfx::PileSurface` with `m.pile(p)`: real strands are generated on the GPU around
  the camera within the detail radius. `p.placement` is in model space (patch centre,
  +Y = strand direction), `sizeX/sizeZ` in metres, `material` = the base material,
  `uvU/uvV` map patch xz to the base mesh UVs so strand colours match the texture
  (see `pile_test_rug.cpp`). Typical: height 6–15 mm, density 40k–80k per m².

## API cheat sheet (`model.h`, `d3/graphics/scene.h`)

```cpp
D3_MODEL(my_id, "what it is", 0.80f, 0.75f, 0.60f) {   // body gets ModelCtx& m
    Material mat; mat.name = "my_id/oak"; mat.albedo = srgb(170, 120, 80); mat.roughness = 0.45f;
    uint32_t oak = m.material(mat);                   // dedup by name
    m.b.roundedBox({-0.4f, 0, -0.3f}, {0.4f, 0.75f, 0.3f}, 0.005f);
    m.b.transform(translate({0, 0, 0}) * rotateY(0.1f));   // transforms what is in m.b
    m.emit(oak);                                      // emits m.b with the material, clears it
}
```
Primitives on `m.b`: `box`, `roundedBox(mn, mx, r, seg)`, `quad(o, u, v)`,
`sphere(c, r, seg, rings)`, `cylinder(base, r, h, seg)`, `lathe(base, {{r,h},...}, seg)`,
`tube(points, r, seg)`, `sheet(nu, nv, f(s,t)->vec3)`, `extrude(polygonXZ, y0, y1)`,
`transform(mat4)`, `append(other)`. Helpers: `trs(t, rotYdeg, s)`, `rotX(deg)`,
`rotZ(deg)`, `translate`, `rotateY(rad)`, `scale`, `noise2/fbm2/noise3`, `srgb`.

## Checking your work

```bash
tools/modelview.sh <id> /tmp/<id>.png                 # compile + 4-view sheet (~10 s)
tools/modelview.sh <id> /tmp/<id>-close.png --cam 4.5,0.8,4.2,-120,-25 --size 1280x720
```
The studio model stands at (4, 0, 4) with its front towards +X. `--cam x,y,z,yaw,pitch`
(degrees; yaw 0 looks along +Z, yaw -90 along -X, pitch negative looks down). Add
`--time 20 --lamp 1` for an evening render, `--no-taa` to see raw shading.

Look at every render. Compare with how such an object really looks (silhouette,
proportions, colour, gloss, wear) and check it in the room with `tools/roomview.sh`.
Iterate until it reads as a photographed real object at 1 m and at 20 cm.
