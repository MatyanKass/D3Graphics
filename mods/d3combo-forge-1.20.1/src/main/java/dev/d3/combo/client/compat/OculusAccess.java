package dev.d3.combo.client.compat;

import net.irisshaders.iris.api.v0.IrisApi;

/** Only loaded when Oculus is installed (see {@link Compat#shaderPackInUse()}). */
final class OculusAccess {
	static boolean shaderPackInUse() {
		return IrisApi.getInstance().isShaderPackInUse();
	}

	private OculusAccess() {}
}
