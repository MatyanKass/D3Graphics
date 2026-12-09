package dev.d3.combo.mixin.embeddium;

import dev.d3.combo.client.compat.EmbeddiumShaderPatch;
import net.minecraft.resources.ResourceLocation;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Pseudo;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfoReturnable;

/** Hands Embeddium's chunk shader sources through EmbeddiumShaderPatch. */
@Pseudo
@Mixin(targets = "me.jellysquid.mods.sodium.client.gl.shader.ShaderLoader", remap = false)
public abstract class ShaderLoaderMixin {
	@Inject(method = "getShaderSource", at = @At("RETURN"), cancellable = true, remap = false)
	private static void d3combo$patch(ResourceLocation name, CallbackInfoReturnable<String> cir) {
		String patched = EmbeddiumShaderPatch.patch(name, cir.getReturnValue());
		if (patched != null) cir.setReturnValue(patched);
	}
}
