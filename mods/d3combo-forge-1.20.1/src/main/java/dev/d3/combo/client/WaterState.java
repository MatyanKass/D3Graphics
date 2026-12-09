package dev.d3.combo.client;

import dev.d3.combo.Ripples;

/** What the water shaders need every frame; filled on the client tick, read on the render thread. */
public final class WaterState {
	public static final Ripples RIPPLES = new Ripples();
	public static volatile boolean enabled = true;
	/** Height of the ambient swell, blocks. */
	public static volatile float swell = 0.045f;
	/** Strength of the per-pixel shading of waves and ripples. */
	public static volatile float shading = 1.0f;

	private static final long START = System.nanoTime();

	/** Seconds since start, wrapped hourly so a float keeps millisecond precision. */
	public static float now() {
		return (float) ((System.nanoTime() - START) / 1e9 % 3600.0);
	}

	/** Set while a mesher thread is emitting water (not lava) faces through the vanilla fluid renderer. */
	public static final ThreadLocal<Boolean> MESHING_WATER = ThreadLocal.withInitial(() -> Boolean.FALSE);

	/** Alpha value that marks a water vertex for the vanilla shader (255 everywhere else). */
	public static final int WATER_ALPHA = 0xFD;

	private WaterState() {}
}
