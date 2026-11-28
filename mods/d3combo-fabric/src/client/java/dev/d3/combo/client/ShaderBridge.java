package dev.d3.combo.client;

import com.mojang.blaze3d.platform.NativeImage;
import dev.d3.combo.Ripples;
import net.minecraft.client.Minecraft;
import net.minecraft.client.renderer.texture.DynamicTexture;
import net.minecraft.resources.Identifier;

/**
 * Data bridge to shader packs. A shader pack cannot receive values from a mod, but it
 * can sample a texture by its game identifier, so the state D3 Combo wants to share is
 * written every frame into a tiny texture, {@code d3combo:bridge} (32 x 4, RGBA8):
 *
 * <pre>
 * (0,0)  magic 0xD3 0xC0 0x3B: the pack checks it, anything else means "no D3 Combo"
 * (1,0)  R ripple count, G swell height / 0.2 blocks, B shading strength / 2
 * (i,1)  ripple i: world X modulo 4096 as 24-bit fixed point (12.12), R high .. B low
 * (i,2)  ripple i: world Z, same
 * (i,3)  ripple i: R,G age / life as 16 bits, B strength
 * </pre>
 *
 * The shader side of the format is include/d3combo.glsl in the shader pack.
 */
public final class ShaderBridge {
	public static final Identifier ID = Identifier.fromNamespaceAndPath("d3combo", "bridge");
	private static final int W = 32, H = 4;
	private static DynamicTexture texture;
	private static boolean failed;

	private static int abgr(int r, int g, int b) {
		return 0xFF000000 | (b & 255) << 16 | (g & 255) << 8 | (r & 255);
	}

	private static int fixed24(double world) {
		double m = world % 4096.0;
		if (m < 0) m += 4096.0;
		return (int) Math.min(16777215.0, Math.floor(m * 4096.0));
	}

	/** Render thread, once per frame. */
	public static void update() {
		if (failed) return;
		try {
			if (texture == null) {
				texture = new DynamicTexture(() -> "D3 Combo bridge", W, H, true);
				Minecraft.getInstance().getTextureManager().register(ID, texture);
			}
			NativeImage px = texture.getPixels();
			Ripples r = WaterState.RIPPLES;
			float now = WaterState.now();
			boolean on = WaterState.enabled;
			synchronized (r) {
				int n = on ? r.count() : 0;
				px.setPixelABGR(0, 0, abgr(0xD3, 0xC0, 0x3B));
				px.setPixelABGR(1, 0, abgr(n, Math.round((on ? WaterState.swell : 0f) / 0.2f * 255f), Math.round((on ? WaterState.shading : 0f) / 2f * 255f)));
				for (int i = 0; i < Ripples.MAX; i++) {
					if (i >= n) {
						px.setPixelABGR(i, 3, abgr(255, 255, 0));
						continue;
					}
					int x = fixed24(r.x[i]), z = fixed24(r.z[i]);
					float age = now - r.birth[i];
					if (age < 0) age += 3600.0f;
					int a = Math.max(0, Math.min(65535, Math.round(age / Ripples.LIFE * 65535f)));
					px.setPixelABGR(i, 1, abgr(x >> 16, x >> 8, x));
					px.setPixelABGR(i, 2, abgr(z >> 16, z >> 8, z));
					px.setPixelABGR(i, 3, abgr(a >> 8, a, Math.round(Math.min(1f, r.strength[i]) * 255f)));
				}
			}
			texture.upload();
		} catch (RuntimeException e) {
			failed = true;  // never take the game down over an optional bridge
		}
	}

	private ShaderBridge() {}
}
