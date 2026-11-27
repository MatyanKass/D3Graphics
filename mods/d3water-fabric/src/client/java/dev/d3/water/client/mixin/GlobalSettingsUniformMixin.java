package dev.d3.water.client.mixin;

import dev.d3.water.client.WaterState;
import net.minecraft.client.renderer.GlobalSettingsUniform;
import net.minecraft.util.Mth;
import net.minecraft.world.phys.Vec3;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** Remembers the camera block the frame is drawn relative to (the shader's CameraBlockPos). */
@Mixin(GlobalSettingsUniform.class)
public abstract class GlobalSettingsUniformMixin {
	@Inject(method = "update", at = @At("HEAD"))
	private void d3water$camera(int width, int height, double glintAlpha, long gameTime, float worldPartialTicks, int menuBlurRadius,
			Vec3 cameraPos, boolean useRgss, CallbackInfo ci) {
		WaterState.camX = Mth.floor(cameraPos.x);
		WaterState.camY = Mth.floor(cameraPos.y);
		WaterState.camZ = Mth.floor(cameraPos.z);
	}
}
