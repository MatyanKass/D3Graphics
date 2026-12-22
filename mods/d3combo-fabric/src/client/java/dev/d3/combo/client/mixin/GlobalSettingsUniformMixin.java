package dev.d3.combo.client.mixin;

import dev.d3.combo.client.WaterState;
import net.minecraft.client.renderer.GlobalSettingsUniform;
import net.minecraft.util.Mth;
import net.minecraft.world.phys.Vec3;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** Once per frame: remembers the camera block the frame is drawn relative to and refreshes the shader-pack bridge. */
@Mixin(GlobalSettingsUniform.class)
public abstract class GlobalSettingsUniformMixin {
	@Inject(method = "update", at = @At("HEAD"))
	private void d3combo$camera(int width, int height, double glintAlpha, long gameTime, float worldPartialTicks, int menuBlurRadius,
			Vec3 cameraPos, boolean useRgss, CallbackInfo ci) {
		WaterState.camX = Mth.floor(cameraPos.x);
		WaterState.camY = Mth.floor(cameraPos.y);
		WaterState.camZ = Mth.floor(cameraPos.z);
		dev.d3.combo.client.ShaderBridge.update();
	}
}
