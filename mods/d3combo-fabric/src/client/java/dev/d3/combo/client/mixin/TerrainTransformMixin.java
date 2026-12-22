package dev.d3.combo.client.mixin;

import dev.d3.combo.client.WaterUniform;
import java.nio.ByteBuffer;
import net.minecraft.client.renderer.DynamicGpuData;
import org.joml.Matrix4fc;
import org.spongepowered.asm.mixin.Final;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Shadow;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** Writes the terrain uniform block with the wave data after the vanilla fields. */
@Mixin(DynamicGpuData.TerrainTransform.class)
public abstract class TerrainTransformMixin {
	@Shadow @Final private Matrix4fc modelView;
	@Shadow @Final private int textureAtlasWidth;
	@Shadow @Final private int textureAtlasHeight;

	@Inject(method = "write", at = @At("HEAD"), cancellable = true)
	private void d3combo$write(ByteBuffer buffer, CallbackInfo ci) {
		WaterUniform.write(buffer, this.modelView, this.textureAtlasWidth, this.textureAtlasHeight);
		ci.cancel();
	}
}
