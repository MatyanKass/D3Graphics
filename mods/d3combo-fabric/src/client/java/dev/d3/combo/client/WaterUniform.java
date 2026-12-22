package dev.d3.combo.client;

import com.mojang.blaze3d.buffers.Std140Builder;
import com.mojang.blaze3d.buffers.Std140SizeCalculator;
import dev.d3.combo.Ripples;
import java.nio.ByteBuffer;
import org.joml.Matrix4fc;

/**
 * Layout of the extended TerrainUniform block. Must match
 * assets/minecraft/shaders/include/terrainglobals.glsl in this mod.
 */
public final class WaterUniform {
	public static final int SIZE;

	static {
		Std140SizeCalculator c = new Std140SizeCalculator().putMat4f().putIVec2().putVec4().putVec4();
		for (int i = 0; i < Ripples.MAX; i++) c.putVec4();
		SIZE = c.get();
	}

	public static void write(ByteBuffer buffer, Matrix4fc modelView, int atlasW, int atlasH) {
		Ripples r = WaterState.RIPPLES;
		float now = WaterState.now();
		boolean on = WaterState.enabled;
		int n;
		Std140Builder b = Std140Builder.intoBuffer(buffer).putMat4f(modelView).putIVec2(atlasW, atlasH);
		synchronized (r) {
			n = on ? r.count() : 0;
			// x: time (s), y: swell height (blocks), z: ripple count, w: shading strength (0 = mod off)
			b.putVec4(now, on ? WaterState.swell : 0.0f, n, on ? WaterState.shading : 0.0f);
			// camera block position modulo the swell period, so wave phases use small numbers
			b.putVec4(Math.floorMod(WaterState.camX, 1024), Math.floorMod(WaterState.camY, 1024), Math.floorMod(WaterState.camZ, 1024), 0.0f);
			for (int i = 0; i < Ripples.MAX; i++) {
				if (i < n) {
					// position relative to the camera block, age in seconds, strength
					float age = now - r.birth[i];
					if (age < 0) age += 3600.0f;  // the clock wraps hourly
					b.putVec4((float) (r.x[i] - WaterState.camX), (float) (r.z[i] - WaterState.camZ), age, r.strength[i]);
				} else {
					b.putVec4(0, 0, 1000.0f, 0);
				}
			}
		}
	}

	private WaterUniform() {}
}
