package dev.d3.combo.client.mixin;

import dev.d3.combo.client.physics.Debris;
import net.minecraft.client.multiplayer.ClientLevel;
import net.minecraft.core.BlockPos;
import net.minecraft.world.level.block.state.BlockState;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** A broken block falls apart into solid pieces instead of the flat dust squares. */
@Mixin(ClientLevel.class)
public abstract class ClientLevelMixin {
	@Inject(method = "addDestroyBlockEffect", at = @At("HEAD"), cancellable = true)
	private void d3combo$debris(BlockPos pos, BlockState blockState, CallbackInfo ci) {
		if (Debris.shatter((ClientLevel) (Object) this, pos, blockState)) ci.cancel();
	}
}
