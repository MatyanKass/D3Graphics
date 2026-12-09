package dev.d3.combo.client;

import dev.d3.combo.Ripples;
import dev.d3.combo.client.compat.Compat;
import dev.d3.combo.client.physics.Debris;
import dev.d3.combo.client.physics.DebrisParticle;
import java.io.IOException;
import java.io.Reader;
import java.io.Writer;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HashMap;
import java.util.Iterator;
import java.util.Map;
import java.util.Properties;
import java.util.Random;
import net.minecraft.client.Minecraft;
import net.minecraft.client.multiplayer.ClientLevel;
import net.minecraft.core.BlockPos;
import net.minecraft.tags.FluidTags;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.level.levelgen.Heightmap;
import net.minecraftforge.client.event.RenderLevelStageEvent;
import net.minecraftforge.common.MinecraftForge;
import net.minecraftforge.event.TickEvent;
import net.minecraftforge.fml.loading.FMLPaths;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

/**
 * D3 Combo, client side only. Every tick it looks at what touches water near the player
 * (anything swimming, wading, falling in, rain) and starts ring ripples there; the chunk
 * shader (vanilla's, or Embeddium's when it is installed) draws the moving surface, and
 * shader packs read the same state through {@link ShaderBridge}. Nothing is sent to or
 * changed on the server, and no collision shape or fluid state is touched.
 */
public final class D3ComboClient {
	public static final Logger LOG = LoggerFactory.getLogger("d3combo");
	private static final double RANGE = 40.0;
	private static final D3ComboClient INSTANCE = new D3ComboClient();

	private final Map<Integer, Track> tracks = new HashMap<>();
	private final Random random = new Random(20261127L);
	private int tick;
	private boolean frameDone;

	private static final class Track {
		double x, y, z;
		boolean inWater;
		int lastRipple = -1000;
		int seen;
	}

	/** From the mod constructor, client only. */
	public static void init() {
		loadConfig();
		MinecraftForge.EVENT_BUS.addListener(INSTANCE::onClientTick);
		MinecraftForge.EVENT_BUS.addListener(INSTANCE::onRenderStage);
		MinecraftForge.EVENT_BUS.addListener(INSTANCE::onRenderTick);
		if (SmokeTest.active()) MinecraftForge.EVENT_BUS.addListener(SmokeTest::onClientTick);
		LOG.info("D3 Combo client ready (Embeddium: {}, Oculus: {})", Compat.EMBEDDIUM, Compat.OCULUS);
	}

	/** Once per frame, before the terrain is drawn: the wave uniforms and the shader-pack bridge. */
	private void onRenderStage(RenderLevelStageEvent event) {
		if (event.getStage() != RenderLevelStageEvent.Stage.AFTER_SKY) return;
		WaterUniforms.update(event.getCamera().getPosition());
		ShaderBridge.update();
		frameDone = true;
	}

	/** Fallback for frames where the sky stage was not posted (some render mods skip it). */
	private void onRenderTick(TickEvent.RenderTickEvent event) {
		if (event.phase != TickEvent.Phase.END) return;
		if (!frameDone && Minecraft.getInstance().level != null) {
			WaterUniforms.update(Minecraft.getInstance().gameRenderer.getMainCamera().getPosition());
			ShaderBridge.update();
		}
		frameDone = false;
	}

	private void onClientTick(TickEvent.ClientTickEvent event) {
		if (event.phase != TickEvent.Phase.END) return;
		Minecraft mc = Minecraft.getInstance();
		DebrisParticle.endTick();
		ClientLevel level = mc.level;
		Ripples ripples = WaterState.RIPPLES;
		if (level == null || mc.player == null) {
			synchronized (ripples) { ripples.clear(); }
			tracks.clear();
			return;
		}
		if (mc.isPaused() || !WaterState.enabled) return;
		tick++;
		float now = WaterState.now();
		double px = mc.player.getX(), py = mc.player.getY(), pz = mc.player.getZ();
		synchronized (ripples) {
			ripples.prune(now);
			for (Entity e : level.entitiesForRendering()) {
				double dx = e.getX() - px, dy = e.getY() - py, dz = e.getZ() - pz;
				if (dx * dx + dz * dz > RANGE * RANGE || Math.abs(dy) > 24) continue;
				Track t = tracks.computeIfAbsent(e.getId(), id -> {
					Track n = new Track();
					n.x = e.getX(); n.y = e.getY(); n.z = e.getZ();
					n.inWater = e.isInWater();
					return n;
				});
				t.seen = tick;
				boolean inWater = e.isInWater();
				double vx = e.getX() - t.x, vy = e.getY() - t.y, vz = e.getZ() - t.z;   // blocks per tick
				double speed = Math.sqrt(vx * vx + vz * vz);
				float size = Math.max(0.25f, Math.min(1.5f, e.getBbWidth()));
				if (inWater != t.inWater) {
					// fell in or climbed out: a splash scaled by how hard and how big
					float s = (float) Math.min(1.0, 0.35 + Math.abs(vy) * 1.6 + speed * 1.2) * size;
					ripples.add(e.getX(), e.getY(), e.getZ(), now, s);
					t.lastRipple = tick;
				} else if (inWater && !e.isUnderWater()) {
					// moving along the surface: a train of rings, more often and stronger with speed
					double motion = speed + Math.abs(vy) * 0.5;
					if (motion > 0.02) {
						int every = motion > 0.15 ? 4 : (motion > 0.07 ? 7 : 11);
						if (tick - t.lastRipple >= every) {
							ripples.add(e.getX(), e.getY(), e.getZ(), now, (float) Math.min(0.8, 0.15 + motion * 2.2) * size);
							t.lastRipple = tick;
						}
					}
				}
				t.x = e.getX(); t.y = e.getY(); t.z = e.getZ();
				t.inWater = inWater;
			}
			// rain drops on open water around the player
			if (level.isRaining()) {
				BlockPos.MutableBlockPos pos = new BlockPos.MutableBlockPos();
				for (int i = 0; i < 2; i++) {
					int x = (int) Math.floor(px + (random.nextDouble() - 0.5) * 28.0), z = (int) Math.floor(pz + (random.nextDouble() - 0.5) * 28.0);
					int top = level.getHeight(Heightmap.Types.MOTION_BLOCKING, x, z);
					pos.set(x, top - 1, z);
					if (!level.getFluidState(pos).is(FluidTags.WATER)) continue;
					pos.set(x, top, z);
					if (!level.isRainingAt(pos)) continue;
					ripples.add(x + random.nextDouble(), top, z + random.nextDouble(), now, 0.16f + 0.1f * random.nextFloat());
				}
			}
		}
		if ((tick & 63) == 0) {
			for (Iterator<Track> it = tracks.values().iterator(); it.hasNext(); ) if (tick - it.next().seen > 40) it.remove();
		}
	}

	/** config/d3combo.properties: enabled, swell (blocks), shading (0..2), debris settings. Written with defaults if missing. */
	private static void loadConfig() {
		Path file = FMLPaths.CONFIGDIR.get().resolve("d3combo.properties");
		Properties p = new Properties();
		try {
			if (Files.exists(file)) {
				try (Reader in = Files.newBufferedReader(file)) { p.load(in); }
			}
			WaterState.enabled = Boolean.parseBoolean(p.getProperty("enabled", "true"));
			WaterState.swell = clamp(parse(p.getProperty("swell"), 0.045f), 0.0f, 0.2f);
			WaterState.shading = clamp(parse(p.getProperty("shading"), 1.0f), 0.01f, 2.0f);
			Debris.enabled = Boolean.parseBoolean(p.getProperty("debris", "true"));
			Debris.budget = (int) clamp(parse(p.getProperty("debrisBudget"), 420f), 16f, 4000f);
			Debris.lifeSeconds = clamp(parse(p.getProperty("debrisSeconds"), 4.5f), 0.5f, 60f);
			if (!Files.exists(file)) {
				p.setProperty("enabled", "true");
				p.setProperty("swell", "0.045");
				p.setProperty("shading", "1.0");
				p.setProperty("debris", "true");
				p.setProperty("debrisBudget", "420");
				p.setProperty("debrisSeconds", "4.5");
				try (Writer out = Files.newBufferedWriter(file)) {
					p.store(out, "D3 Combo. swell: wave height in blocks (0..0.2); shading: strength of light on waves (0.01..2); debris: broken blocks fall apart into pieces; debrisBudget: most pieces alive at once; debrisSeconds: how long they lie before fading");
				}
			}
		} catch (IOException | RuntimeException e) {
			LOG.warn("D3 Combo: could not read {}, using defaults", file, e);
		}
	}

	private static float parse(String s, float def) {
		try { return s == null ? def : Float.parseFloat(s.trim()); } catch (NumberFormatException e) { return def; }
	}

	private static float clamp(float v, float lo, float hi) { return Math.max(lo, Math.min(hi, v)); }

	private D3ComboClient() {}
}
