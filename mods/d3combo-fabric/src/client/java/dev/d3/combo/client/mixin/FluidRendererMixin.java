package dev.d3.combo.client.mixin;

import dev.d3.combo.client.WaterState;
import net.minecraft.client.renderer.block.FluidRenderer;
import net.minecraft.tags.FluidTags;
import net.minecraft.world.level.material.FluidState;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.ModifyVariable;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/**
 * Marks every water vertex in the chunk mesh (alpha 253 instead of 255) so the terrain
 * shader can tell water from everything else. The mesh itself is untouched: same
 * vertices, same positions, so nothing about collisions or the server changes.
 */
@Mixin(FluidRenderer.class)
public abstract class FluidRendererMixin {
	@Inject(method = "tesselate", at = @At("HEAD"))
	private void d3combo$begin(net.minecraft.client.renderer.block.BlockAndTintGetter level, net.minecraft.core.BlockPos pos,
			FluidRenderer.Output output, net.minecraft.world.level.block.state.BlockState blockState, FluidState fluidState, CallbackInfo ci) {
		WaterState.MESHING_WATER.set(fluidState.is(FluidTags.WATER));
	}

	@Inject(method = "tesselate", at = @At("RETURN"))
	private void d3combo$end(CallbackInfo ci) {
		WaterState.MESHING_WATER.set(Boolean.FALSE);
	}

	@ModifyVariable(method = "vertex", at = @At("HEAD"), argsOnly = true, ordinal = 0)
	private int d3combo$tag(int color) {
		return WaterState.MESHING_WATER.get() ? (color & 0x00FFFFFF) | (WaterState.WATER_ALPHA << 24) : color;
	}
}
