package dev.d3.combo.mixin.embeddium;

import dev.d3.combo.client.compat.EmbeddiumWater;
import me.jellysquid.mods.sodium.client.render.chunk.terrain.material.DefaultMaterials;
import me.jellysquid.mods.sodium.client.render.chunk.terrain.material.Material;
import net.minecraft.world.level.material.FluidState;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Pseudo;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Redirect;

/**
 * Embeddium replaces vanilla fluid meshing, so this is where water is marked when Embeddium
 * is installed: water gets a copy of its material with the D3 bit (see EmbeddiumWater).
 */
@Pseudo
@Mixin(targets = "me.jellysquid.mods.sodium.client.render.chunk.compile.pipeline.FluidRenderer", remap = false)
public abstract class FluidRendererMixin {
	@Redirect(method = "render", remap = false,
			at = @At(value = "INVOKE", remap = false,
					target = "Lme/jellysquid/mods/sodium/client/render/chunk/terrain/material/DefaultMaterials;forFluidState(Lnet/minecraft/world/level/material/FluidState;)Lme/jellysquid/mods/sodium/client/render/chunk/terrain/material/Material;"))
	private Material d3combo$waterMaterial(FluidState fluidState) {
		return EmbeddiumWater.tag(DefaultMaterials.forFluidState(fluidState), fluidState);
	}
}
