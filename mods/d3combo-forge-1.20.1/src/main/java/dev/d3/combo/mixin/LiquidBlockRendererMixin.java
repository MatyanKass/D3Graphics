package dev.d3.combo.mixin;

import com.mojang.blaze3d.vertex.VertexConsumer;
import dev.d3.combo.client.WaterState;
import dev.d3.combo.client.compat.Compat;
import net.minecraft.client.renderer.block.LiquidBlockRenderer;
import net.minecraft.core.BlockPos;
import net.minecraft.tags.FluidTags;
import net.minecraft.world.level.BlockAndTintGetter;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.material.FluidState;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.ModifyVariable;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/**
 * Vanilla path (no Embeddium): marks every water vertex in the chunk mesh (alpha 253
 * instead of 255) so the translucent chunk shader can tell water from everything else.
 * The mesh itself is untouched: same vertices, same positions. With Embeddium installed
 * this renderer does not mesh water (Embeddium's FluidRenderer does, see the embeddium
 * mixins), and with an Oculus shader pack the pack draws water, so neither is marked here.
 */
@Mixin(LiquidBlockRenderer.class)
public abstract class LiquidBlockRendererMixin {
	@Inject(method = "tesselate", at = @At("HEAD"))
	private void d3combo$begin(BlockAndTintGetter level, BlockPos pos, VertexConsumer consumer, BlockState blockState, FluidState fluidState, CallbackInfo ci) {
		WaterState.MESHING_WATER.set(WaterState.enabled && !Compat.EMBEDDIUM && fluidState.is(FluidTags.WATER) && !Compat.shaderPackInUse());
	}

	@Inject(method = "tesselate", at = @At("RETURN"))
	private void d3combo$end(BlockAndTintGetter level, BlockPos pos, VertexConsumer consumer, BlockState blockState, FluidState fluidState, CallbackInfo ci) {
		WaterState.MESHING_WATER.set(Boolean.FALSE);
	}

	// vertex(consumer, x, y, z, red, green, blue, alpha, u, v, light): alpha is the 4th float.
	// Forge replaced the vanilla method with this overload, so its name is not obfuscated.
	@ModifyVariable(method = "vertex", at = @At("HEAD"), argsOnly = true, ordinal = 3, remap = false)
	private float d3combo$tag(float alpha) {
		return WaterState.MESHING_WATER.get() ? WaterState.WATER_ALPHA / 255.0f : alpha;
	}
}
