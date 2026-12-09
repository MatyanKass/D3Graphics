package dev.d3.combo.client;

import dev.d3.combo.client.compat.Compat;
import dev.d3.combo.client.physics.DebrisParticle;
import java.io.File;
import java.util.ArrayList;
import java.util.List;
import net.minecraft.client.Minecraft;
import net.minecraft.client.Screenshot;
import net.minecraft.client.server.IntegratedServer;
import net.minecraft.core.BlockPos;
import net.minecraft.core.registries.Registries;
import net.minecraft.world.Difficulty;
import net.minecraft.world.level.GameRules;
import net.minecraft.world.level.GameType;
import net.minecraft.world.level.LevelSettings;
import net.minecraft.world.level.WorldDataConfiguration;
import net.minecraft.world.level.levelgen.WorldOptions;
import net.minecraft.world.level.levelgen.presets.WorldPresets;
import net.minecraftforge.event.TickEvent;

/**
 * Development aid, off unless the game is started with -Dd3combo.smoke=&lt;directory&gt;:
 * creates a flat world, builds a pool and a few blocks, drops things into the water,
 * breaks the blocks, saves screenshots of each step into &lt;directory&gt;/screenshots and quits.
 * Lets the mod be checked on a machine nobody is sitting at.
 */
public final class SmokeTest {
	private static final String DIR = System.getProperty("d3combo.smoke");
	private static int idle, t = -1;
	private static boolean started;
	private static int bx, by, bz;

	public static boolean active() { return DIR != null; }

	private static void run(Minecraft mc, String... commands) {
		IntegratedServer server = mc.getSingleplayerServer();
		if (server == null) return;
		List<String> list = new ArrayList<>(List.of(commands));
		server.execute(() -> {
			for (String c : list) server.getCommands().performPrefixedCommand(server.createCommandSourceStack(), c);
		});
	}

	private static void shot(Minecraft mc, String name) {
		Screenshot.grab(new File(DIR), name + ".png", mc.getMainRenderTarget(), m -> {});
		D3ComboClient.LOG.info("[d3combo smoke] shot {} ripples={} debris={} embeddium={} shaderPack={}", name, WaterState.RIPPLES.count(),
				DebrisParticle.alive, Compat.EMBEDDIUM, Compat.shaderPackInUse());
	}

	public static void onClientTick(TickEvent.ClientTickEvent event) {
		if (event.phase != TickEvent.Phase.END || DIR == null) return;
		Minecraft mc = Minecraft.getInstance();
		try {
			if (mc.player == null || mc.level == null) {
				if (!started && ++idle == 100) {   // title screen has settled
					started = true;
					LevelSettings settings = new LevelSettings("d3smoke", GameType.CREATIVE, false, Difficulty.PEACEFUL, true, new GameRules(),
							WorldDataConfiguration.DEFAULT);
					mc.createWorldOpenFlows().createFreshLevel("d3smoke_" + System.currentTimeMillis(), settings, new WorldOptions(7L, false, false),
							access -> access.registryOrThrow(Registries.WORLD_PRESET).getHolderOrThrow(WorldPresets.FLAT).value().createWorldDimensions());
				}
				return;
			}
			t++;
			if (t == 60) {
				BlockPos p = mc.player.blockPosition();
				bx = p.getX(); by = p.getY(); bz = p.getZ();
				run(mc, "time set 6000", "weather clear",
						"fill " + (bx - 8) + " " + (by - 1) + " " + (bz + 2) + " " + (bx + 8) + " " + (by - 1) + " " + (bz + 16) + " minecraft:stone",
						"fill " + (bx - 6) + " " + (by - 1) + " " + (bz + 5) + " " + (bx + 6) + " " + (by - 1) + " " + (bz + 13) + " minecraft:water",
						"setblock " + (bx - 3) + " " + by + " " + (bz + 3) + " minecraft:oak_planks",
						"setblock " + (bx - 1) + " " + by + " " + (bz + 3) + " minecraft:stone",
						"setblock " + (bx + 1) + " " + by + " " + (bz + 3) + " minecraft:grass_block",
						"setblock " + (bx + 3) + " " + by + " " + (bz + 3) + " minecraft:bricks",
						"setblock " + (bx + 3) + " " + (by + 1) + " " + (bz + 3) + " minecraft:oak_slab",
						"tp @p " + (bx + 0.5) + " " + (by + 2.0) + " " + (bz - 2.5) + " 0 22",
						"summon minecraft:pig " + (bx - 2) + " " + by + " " + (bz + 8),
						"summon minecraft:pig " + (bx + 3) + " " + by + " " + (bz + 10));
			}
			if (t == 100) run(mc, "tp @p " + (bx + 0.5) + " " + (by + 1.2) + " " + (bz + 3.2) + " 0 28");
			if (t == 130) shot(mc, "1_water");
			if (t == 140) run(mc, "summon minecraft:pig " + (bx + 1) + " " + (by + 6) + " " + (bz + 7),
					"summon minecraft:item " + (bx - 3) + " " + (by + 5) + " " + (bz + 9) + " {Item:{id:\"minecraft:stone\",Count:1b}}");
			if (t == 160) shot(mc, "1b_water_close");
			if (t == 164) run(mc, "tp @p " + (bx + 0.5) + " " + (by + 2.0) + " " + (bz - 2.5) + " 0 22");
			if (t == 172) shot(mc, "2_splash");
			if (t == 180) run(mc,
					"setblock " + (bx - 3) + " " + by + " " + (bz + 3) + " minecraft:air destroy",
					"setblock " + (bx - 1) + " " + by + " " + (bz + 3) + " minecraft:air destroy",
					"setblock " + (bx + 1) + " " + by + " " + (bz + 3) + " minecraft:air destroy",
					"setblock " + (bx + 3) + " " + (by + 1) + " " + (bz + 3) + " minecraft:air destroy",
					"setblock " + (bx + 3) + " " + by + " " + (bz + 3) + " minecraft:air destroy");
			if (t == 186) shot(mc, "3_debris_flying");
			if (t == 215) shot(mc, "4_debris_settled");
			if (t == 290) shot(mc, "5_debris_fading");
			if (t == 330) shot(mc, "6_end");
			if (t == 345) mc.stop();
		} catch (RuntimeException e) {
			D3ComboClient.LOG.error("[d3combo smoke] failed", e);
			mc.stop();
		}
	}

	private SmokeTest() {}
}
