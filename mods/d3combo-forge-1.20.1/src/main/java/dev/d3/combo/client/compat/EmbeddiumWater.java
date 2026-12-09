package dev.d3.combo.client.compat;

import dev.d3.combo.client.D3ComboClient;
import dev.d3.combo.client.WaterState;
import me.jellysquid.mods.sodium.client.render.chunk.terrain.material.Material;
import net.minecraft.tags.FluidTags;
import net.minecraft.world.level.material.FluidState;

/**
 * Embeddium path, mesh side. Embeddium's vertex colour alpha carries the ambient-occlusion
 * shade, so the vanilla alpha-253 mark cannot be used. Instead water is meshed with a copy
 * of its material whose per-vertex material bits carry one extra flag (bit 7; Embeddium
 * uses bits 0..2). The patched chunk shader moves and lights only vertices with that bit.
 * Same render pass, same buffers, so nothing else about the mesh changes.
 *
 * Only loaded when Embeddium is installed.
 */
public final class EmbeddiumWater {
	public static final int WATER_BIT = 0x80;

	/** {base material, tagged copy}: replaced as one so mesher threads never see a mismatched pair. */
	private static volatile Material[] cache;
	private static volatile boolean announced;

	private static final class Tagged extends Material {
		Tagged(Material m) {
			super(m.pass, m.alphaCutoff, m.mipped);
		}

		@Override
		public int bits() {
			return super.bits() | WATER_BIT;
		}
	}

	/** Mesher threads: the material to use for this fluid. */
	public static Material tag(Material material, FluidState fluid) {
		if (!WaterState.enabled || !fluid.is(FluidTags.WATER) || Compat.shaderPackInUse() || !EmbeddiumShaderPatch.active()) return material;
		Material[] c = cache;
		if (c == null || c[0] != material) {
			c = new Material[] {material, new Tagged(material)};
			cache = c;
		}
		if (!announced) {
			announced = true;
			D3ComboClient.LOG.info("D3 Combo: Embeddium fluid renderer hook active (water meshed with the D3 material bit)");
		}
		return c[1];
	}

	private EmbeddiumWater() {}
}
