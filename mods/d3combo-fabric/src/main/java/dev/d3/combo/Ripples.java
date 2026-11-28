package dev.d3.combo;

/**
 * Ring ripples on the water surface: a small fixed pool of circular wave packets, each
 * born at a point and spreading outwards while it fades. Pure data, no game types, so
 * it can be checked without the game. The shader evaluates the same formula per pixel.
 */
public final class Ripples {
	public static final int MAX = 24;
	/** Seconds a ripple stays alive. */
	public static final float LIFE = 4.0f;
	/** Blocks per second the ring travels. */
	public static final float SPEED = 1.7f;
	/** Blocks between crests. */
	public static final float WAVELENGTH = 0.85f;

	public final double[] x = new double[MAX], y = new double[MAX], z = new double[MAX];
	public final float[] birth = new float[MAX], strength = new float[MAX];
	private int count;

	public int count() { return count; }

	/** Adds a ripple; when the pool is full the weakest one right now gives way. */
	public void add(double px, double py, double pz, float now, float s) {
		if (s <= 0) return;
		int slot = count;
		if (count < MAX) {
			count++;
		} else {
			float weakest = Float.MAX_VALUE;
			for (int i = 0; i < MAX; i++) {
				float w = strength[i] * envelope(now - birth[i]);
				if (w < weakest) { weakest = w; slot = i; }
			}
			if (weakest >= s) return;
		}
		x[slot] = px; y[slot] = py; z[slot] = pz;
		birth[slot] = now;
		strength[slot] = Math.min(s, 1.0f);
	}

	/** Drops the ripples that have died out. */
	public void prune(float now) {
		for (int i = 0; i < count; ) {
			float age = now - birth[i];
			if (age < 0) age += 3600.0f;  // the clock wraps hourly
			if (age >= LIFE) {
				int last = --count;
				x[i] = x[last]; y[i] = y[last]; z[i] = z[last];
				birth[i] = birth[last]; strength[i] = strength[last];
			} else {
				i++;
			}
		}
	}

	public void clear() { count = 0; }

	/** Fade over the life of a ripple: quick rise, long tail, exactly zero at the end. */
	public static float envelope(float age) {
		if (age <= 0 || age >= LIFE) return 0;
		float k = age / LIFE;
		return Math.min(1.0f, age * 8.0f) * (1 - k) * (1 - k);
	}

	/** Surface height contributed by ripple i at horizontal distance r, blocks. Mirrors the shader. */
	public float height(int i, float r, float now) {
		float age = now - birth[i];
		float env = envelope(age);
		if (env == 0) return 0;
		float front = SPEED * age;
		float d = r - front;
		float packet = (float) Math.exp(-d * d / (1.1f * 1.1f + 0.35f * front));
		float spread = 1.0f / (1.0f + 0.6f * front);  // energy spreads over a growing ring
		return strength[i] * env * packet * spread * (float) Math.sin(6.2831853f / WAVELENGTH * d);
	}
}
