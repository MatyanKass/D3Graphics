package dev.d3.combo.client.mixin;

import dev.d3.combo.client.WaterUniform;
import net.minecraft.client.renderer.DynamicGpuData;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.ModifyArg;

/** Makes room in the terrain uniform block for the wave data appended by {@link TerrainTransformMixin}. */
@Mixin(DynamicGpuData.class)
public abstract class DynamicGpuDataMixin {
	@ModifyArg(method = "<init>", index = 1,
			at = @At(value = "INVOKE", ordinal = 1,
					target = "Lnet/minecraft/client/renderer/DynamicGpuDataStorageMapped;<init>(Ljava/lang/String;III)V"))
	private int d3combo$terrainBlockSize(int size) {
		return WaterUniform.SIZE;
	}
}
