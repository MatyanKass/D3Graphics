package dev.d3.combo.client.compat;

import net.minecraftforge.fml.loading.LoadingModList;

/** Which optional companions are installed. Usable from mixins and mesher threads. */
public final class Compat {
	public static final boolean EMBEDDIUM = present("embeddium");
	public static final boolean OCULUS = present("oculus");

	private static boolean present(String modid) {
		LoadingModList list = LoadingModList.get();
		return list != null && list.getModFileById(modid) != null;
	}

	/** True while an Oculus shader pack draws the world (then the pack, not the mod, shades water). */
	public static boolean shaderPackInUse() {
		if (!OCULUS) return false;
		try {
			return OculusAccess.shaderPackInUse();
		} catch (Throwable t) {
			return false;
		}
	}

	private Compat() {}
}
