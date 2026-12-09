package dev.d3.combo.client.compat;

import dev.d3.combo.client.D3ComboClient;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import me.jellysquid.mods.sodium.client.gl.shader.ShaderLoader;
import net.minecraft.resources.ResourceLocation;

/**
 * Embeddium path, GPU side. Embeddium draws every chunk pass with its own program
 * (sodium:blocks/block_layer_opaque.vsh/.fsh, read from the classpath, so a resource
 * pack cannot replace it). ShaderLoaderMixin hands the sources through {@link #patch}, which
 * inserts include/d3water.glsl and two hooks: the vertex shader moves surface vertices of
 * water (material bit 7, see {@link EmbeddiumWater}), the fragment shader lights them.
 * Both files are patched or neither (a half-patched pair would not link). The uniform
 * values are set by ChunkShaderInterfaceMixin.
 *
 * Only loaded when Embeddium is installed.
 */
public final class EmbeddiumShaderPatch {
	static final ResourceLocation VSH = new ResourceLocation("sodium", "blocks/block_layer_opaque.vsh");
	static final ResourceLocation FSH = new ResourceLocation("sodium", "blocks/block_layer_opaque.fsh");

	private static final String MARK = "D3_WATER_GLSL";
	private static final String VSH_ANCHOR = "vec3 position = _vert_position + translation;";
	private static final String FSH_ANCHOR = "fragColor = _linearFog(";

	private static final String VSH_CODE = """

			out vec3 d3_rel;        // position relative to the camera block
			out float d3_surface;   // 1 on the water surface

			vec3 d3_displace(vec3 position, vec3 local, uint material) {
			    d3_rel = position + D3CamFrac.xyz;
			    d3_surface = 0.0;
			    if (D3Water.w > 0.0 && (material & 128u) != 0u) {
			        // only the surface moves: the bottom of a water block sits on a whole number
			        float f = fract(local.y);
			        if (f > 0.3) {
			            d3_surface = 1.0;
			            float dy = d3_vertex_offset(d3_rel, f);
			            position.y += dy;
			            d3_rel.y += dy;
			        }
			    }
			    return position;
			}
			""";

	private static final String FSH_CODE = """

			in vec3 d3_rel;
			in float d3_surface;
			""";

	private static final ThreadLocal<Boolean> RAW = ThreadLocal.withInitial(() -> Boolean.FALSE);
	private static volatile Boolean ready, active;
	private static String include;

	/** ShaderLoaderMixin: the patched source, or null to keep the original. */
	public static String patch(ResourceLocation name, String source) {
		if (source == null || RAW.get()) return null;
		boolean v = VSH.equals(name), f = FSH.equals(name);
		if (!v && !f) return null;
		if (!ready()) return null;
		String code = v ? include + VSH_CODE : include + FSH_CODE;
		String out = insertAfterVersion(source, code);
		if (v) {
			out = out.replace(VSH_ANCHOR, VSH_ANCHOR + "\n    position = d3_displace(position, _vert_position, _material_params);");
		} else {
			out = out.replace(FSH_ANCHOR, "if (d3_surface > 0.5 && D3Water.w > 0.0) {\n"
					+ "        diffuseColor = d3_shade(diffuseColor, d3_rel, v_Color.rgb * v_Color.a);\n"
					+ "    }\n    " + FSH_ANCHOR);
		}
		D3ComboClient.LOG.info("D3 Combo: patched Embeddium chunk shader {}", name);
		return out;
	}

	/**
	 * True when Embeddium's chunk shaders come out patched, i.e. the loader hook is in place
	 * and both anchors were found. Mesher threads ask this before tagging water.
	 */
	public static boolean active() {
		Boolean a = active;
		if (a == null) {
			boolean ok;
			try {
				ok = ShaderLoader.getShaderSource(VSH).contains(MARK) && ShaderLoader.getShaderSource(FSH).contains(MARK);
			} catch (Throwable t) {
				ok = false;
			}
			active = a = ok;
			if (!ok) D3ComboClient.LOG.warn("D3 Combo: Embeddium chunk shader not patched; water stays still with Embeddium");
		}
		return a;
	}

	/** Both original sources have the anchors and our include is readable. */
	private static boolean ready() {
		Boolean r = ready;
		if (r == null) {
			boolean ok = false;
			RAW.set(Boolean.TRUE);
			try {
				include = readInclude();
				String vs = ShaderLoader.getShaderSource(VSH), fs = ShaderLoader.getShaderSource(FSH);
				ok = include != null && vs.contains("#version") && fs.contains("#version") && vs.contains(VSH_ANCHOR) && fs.contains(FSH_ANCHOR)
						&& vs.contains("_material_params") && fs.contains("diffuseColor") && fs.contains("v_Color");
			} catch (Throwable t) {
				D3ComboClient.LOG.warn("D3 Combo: could not read Embeddium chunk shaders", t);
			} finally {
				RAW.set(Boolean.FALSE);
			}
			if (!ok) D3ComboClient.LOG.warn("D3 Combo: Embeddium chunk shader layout not recognised; water effect off under Embeddium");
			ready = r = ok;
		}
		return r;
	}

	private static String insertAfterVersion(String source, String code) {
		int v = source.indexOf("#version");
		int eol = source.indexOf('\n', v);
		if (eol < 0) return source + "\n" + code;
		return source.substring(0, eol + 1) + code + source.substring(eol + 1);
	}

	private static String readInclude() throws IOException {
		try (InputStream in = EmbeddiumShaderPatch.class.getResourceAsStream("/assets/minecraft/shaders/include/d3water.glsl")) {
			return in == null ? null : new String(in.readAllBytes(), StandardCharsets.UTF_8);
		}
	}

	private EmbeddiumShaderPatch() {}
}
