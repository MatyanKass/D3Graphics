package dev.d3.water.client;

import dev.d3.water.Ripples;

/** What the terrain shader needs every frame; filled on the client tick, read on the render thread. */
public final class WaterState {
	public static final Ripples RIPPLES = new Ripples();
	public static volatile boolean enabled = true;
	/** Height of the ambient swell, blocks. */
	public static volatile float swell = 0.045f;
	/** Strength of the per-pixel shading of waves and ripples. */
	public static volatile float shading = 1.0f;
	/** Camera block position used for the frame being drawn (ripples are sent relative to it). */
	public static volatile int camX, camY, camZ;

	private static final long START = System.nanoTime();

	/** Seconds since start, wrapped hourly so a float keeps millisecond precision. */
	public static float now() {
		return (float) ((System.nanoTime() - START) / 1e9 % 3600.0);
	}

	/** Set while a section mesher thread is emitting water (not lava) faces. */
	public static final ThreadLocal<Boolean> MESHING_WATER = ThreadLocal.withInitial(() -> Boolean.FALSE);

	/** Alpha value that marks a water vertex for the shader (255 everywhere else). */
	public static final int WATER_ALPHA = 0xFD;

	private WaterState() {}
}
