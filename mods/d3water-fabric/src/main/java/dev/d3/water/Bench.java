package dev.d3.water;

/** Numeric checks of the ripple pool (no game needed): gradle bench. */
public final class Bench {
	private static int fails;

	private static void check(boolean ok, String what) {
		if (!ok) { fails++; System.out.println("FAIL " + what); }
	}

	public static void main(String[] a) {
		Ripples r = new Ripples();
		r.add(0, 62, 0, 0f, 1f);
		check(r.count() == 1, "one ripple");
		// the crest ring is where the front is
		float t = 1.5f, front = Ripples.SPEED * t;
		float best = 0, bestR = 0;
		for (float d = 0; d < 12; d += 0.01f) {
			float h = Math.abs(r.height(0, d, t));
			if (h > best) { best = h; bestR = d; }
		}
		check(Math.abs(bestR - front) < Ripples.WAVELENGTH, "ring at the front: " + bestR + " vs " + front);
		check(best > 0.05f && best <= 1f, "amplitude sane: " + best);
		check(r.height(0, 3f, Ripples.LIFE + 0.1f) == 0, "dead after its life");
		check(Math.abs(r.height(0, 30f, 1f)) < 1e-6f, "nothing far ahead of the front");
		r.prune(Ripples.LIFE + 1);
		check(r.count() == 0, "pruned");
		// a full pool keeps strong ripples and drops weak ones
		for (int i = 0; i < Ripples.MAX; i++) r.add(i, 0, 0, 10f, 0.5f);
		r.add(99, 0, 0, 10.5f, 0.01f);
		boolean has99 = false;
		for (int i = 0; i < r.count(); i++) has99 |= r.x[i] == 99;
		check(!has99 && r.count() == Ripples.MAX, "weak ripple does not evict stronger ones");
		r.add(77, 0, 0, 10.5f, 1f);
		boolean has77 = false;
		for (int i = 0; i < r.count(); i++) has77 |= r.x[i] == 77;
		check(has77, "strong ripple gets a slot");
		System.out.println(fails == 0 ? "d3water: all passed" : "d3water: " + fails + " FAILED");
		if (fails != 0) System.exit(1);
	}
}
