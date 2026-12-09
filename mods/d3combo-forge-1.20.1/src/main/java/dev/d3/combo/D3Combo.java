package dev.d3.combo;

import net.minecraftforge.api.distmarker.Dist;
import net.minecraftforge.fml.DistExecutor;
import net.minecraftforge.fml.common.Mod;

/** Forge entry point. Everything the mod does is on the client; on a server it stays idle. */
@Mod(D3Combo.MODID)
public final class D3Combo {
	public static final String MODID = "d3combo";

	@SuppressWarnings("removal")
	public D3Combo() {
		DistExecutor.safeRunWhenOn(Dist.CLIENT, () -> dev.d3.combo.client.D3ComboClient::init);
	}
}
