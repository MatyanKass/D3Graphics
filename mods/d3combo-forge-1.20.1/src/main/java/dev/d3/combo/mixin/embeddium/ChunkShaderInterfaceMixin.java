package dev.d3.combo.mixin.embeddium;

import dev.d3.combo.client.D3ComboClient;
import dev.d3.combo.client.WaterUniforms;
import dev.d3.combo.client.compat.EmbeddiumShaderPatch;
import java.util.function.IntFunction;
import me.jellysquid.mods.sodium.client.gl.shader.uniform.GlUniform;
import me.jellysquid.mods.sodium.client.gl.shader.uniform.GlUniformFloat4v;
import me.jellysquid.mods.sodium.client.gl.shader.uniform.GlUniformMatrix4f;
import me.jellysquid.mods.sodium.client.render.chunk.shader.ChunkShaderOptions;
import me.jellysquid.mods.sodium.client.render.chunk.shader.ShaderBindingContext;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Pseudo;
import org.spongepowered.asm.mixin.Unique;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** Binds the D3 water uniforms of the patched Embeddium chunk shader and sets them every draw setup. */
@Pseudo
@Mixin(targets = "me.jellysquid.mods.sodium.client.render.chunk.shader.ChunkShaderInterface", remap = false)
public abstract class ChunkShaderInterfaceMixin {
	@Unique private GlUniformFloat4v d3combo$water, d3combo$cameraMod, d3combo$cameraFrac;
	@Unique private GlUniformMatrix4f[] d3combo$ripples;

	@Inject(method = "<init>", at = @At("TAIL"), remap = false)
	private void d3combo$bind(ShaderBindingContext context, ChunkShaderOptions options, CallbackInfo ci) {
		if (!EmbeddiumShaderPatch.active()) return;
		d3combo$water = d3combo$uniform(context, "D3Water", GlUniformFloat4v::new);
		d3combo$cameraMod = d3combo$uniform(context, "D3CameraMod", GlUniformFloat4v::new);
		d3combo$cameraFrac = d3combo$uniform(context, "D3CamFrac", GlUniformFloat4v::new);
		d3combo$ripples = new GlUniformMatrix4f[WaterUniforms.MATRICES];
		int bound = (d3combo$water != null ? 1 : 0) + (d3combo$cameraMod != null ? 1 : 0) + (d3combo$cameraFrac != null ? 1 : 0);
		for (int i = 0; i < WaterUniforms.MATRICES; i++) {
			d3combo$ripples[i] = d3combo$uniform(context, "D3Rip" + i, GlUniformMatrix4f::new);
			if (d3combo$ripples[i] != null) bound++;
		}
		D3ComboClient.LOG.info("D3 Combo: bound {}/{} water uniforms on an Embeddium chunk program", bound, 3 + WaterUniforms.MATRICES);
	}

	/** A uniform the driver dropped (or a program that was not patched) has no location: skip it. */
	@Unique
	private static <U extends GlUniform<?>> U d3combo$uniform(ShaderBindingContext context, String name, IntFunction<U> factory) {
		try {
			return context.bindUniform(name, factory);
		} catch (RuntimeException e) {
			return null;
		}
	}

	@Inject(method = "setupState", at = @At("TAIL"), remap = false)
	private void d3combo$upload(CallbackInfo ci) {
		if (d3combo$water != null) d3combo$water.set(WaterUniforms.WATER);
		if (d3combo$cameraMod != null) d3combo$cameraMod.set(WaterUniforms.CAMERA_MOD);
		if (d3combo$cameraFrac != null) d3combo$cameraFrac.set(WaterUniforms.CAMERA_FRAC);
		if (d3combo$ripples != null) {
			for (int i = 0; i < d3combo$ripples.length; i++) {
				if (d3combo$ripples[i] != null) d3combo$ripples[i].set(WaterUniforms.RIPPLES[i]);
			}
		}
	}
}
