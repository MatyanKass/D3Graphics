package dev.d3.combo.client;

import com.mojang.blaze3d.shaders.Uniform;
import dev.d3.combo.Ripples;
import net.minecraft.client.renderer.GameRenderer;
import net.minecraft.client.renderer.ShaderInstance;
import net.minecraft.util.Mth;
import net.minecraft.world.phys.Vec3;
import org.joml.Matrix4f;

/**
 * The per-frame wave data, in the layout of include/d3water.glsl: D3Water, D3CameraMod,
 * D3CamFrac (vec4 each) and D3Rip0..D3Rip5 (mat4, one ripple per column). Computed once
 * per frame on the render thread, then handed to the vanilla translucent shader here and
 * to Embeddium's chunk shader by ChunkShaderInterfaceMixin.
 */
public final class WaterUniforms {
	public static final int MATRICES = Ripples.MAX / 4;

	public static final float[] WATER = new float[4];
	public static final float[] CAMERA_MOD = new float[4];
	public static final float[] CAMERA_FRAC = new float[4];
	public static final Matrix4f[] RIPPLES = new Matrix4f[MATRICES];
	private static final float[] COLUMNS = new float[16];

	static {
		for (int i = 0; i < MATRICES; i++) RIPPLES[i] = new Matrix4f().zero();
	}

	/** Render thread, once per frame, with the camera the frame is drawn from. */
	public static void update(Vec3 camera) {
		int cx = Mth.floor(camera.x), cy = Mth.floor(camera.y), cz = Mth.floor(camera.z);
		CAMERA_MOD[0] = Math.floorMod(cx, 1024);
		CAMERA_MOD[1] = Math.floorMod(cy, 1024);
		CAMERA_MOD[2] = Math.floorMod(cz, 1024);
		CAMERA_FRAC[0] = (float) (camera.x - cx);
		CAMERA_FRAC[1] = (float) (camera.y - cy);
		CAMERA_FRAC[2] = (float) (camera.z - cz);
		Ripples r = WaterState.RIPPLES;
		float now = WaterState.now();
		boolean on = WaterState.enabled;
		synchronized (r) {
			int n = on ? r.count() : 0;
			// x: time (s), y: swell height (blocks), z: ripple count, w: shading strength (0 = mod off)
			WATER[0] = now;
			WATER[1] = on ? WaterState.swell : 0.0f;
			WATER[2] = n;
			WATER[3] = on ? WaterState.shading : 0.0f;
			for (int m = 0; m < MATRICES; m++) {
				for (int c = 0; c < 4; c++) {
					int i = m * 4 + c;
					if (i < n) {
						// position relative to the camera block, age in seconds, strength
						float age = now - r.birth[i];
						if (age < 0) age += 3600.0f;  // the clock wraps hourly
						COLUMNS[c * 4] = (float) (r.x[i] - cx);
						COLUMNS[c * 4 + 1] = (float) (r.z[i] - cz);
						COLUMNS[c * 4 + 2] = age;
						COLUMNS[c * 4 + 3] = r.strength[i];
					} else {
						COLUMNS[c * 4] = 0;
						COLUMNS[c * 4 + 1] = 0;
						COLUMNS[c * 4 + 2] = 1000.0f;
						COLUMNS[c * 4 + 3] = 0;
					}
				}
				RIPPLES[m].set(COLUMNS);   // column-major: column c = ripple m*4+c
			}
		}
		pushVanilla();
	}

	/** Vanilla path: the uniforms declared in shaders/core/rendertype_translucent.json. */
	private static void pushVanilla() {
		ShaderInstance shader = GameRenderer.getRendertypeTranslucentShader();
		if (shader == null) return;
		set(shader, "D3Water", WATER);
		set(shader, "D3CameraMod", CAMERA_MOD);
		set(shader, "D3CamFrac", CAMERA_FRAC);
		for (int m = 0; m < MATRICES; m++) {
			Uniform u = shader.getUniform("D3Rip" + m);
			if (u != null) u.set(RIPPLES[m]);
		}
	}

	private static void set(ShaderInstance shader, String name, float[] v) {
		Uniform u = shader.getUniform(name);
		if (u != null) u.set(v[0], v[1], v[2], v[3]);
	}

	private WaterUniforms() {}
}
