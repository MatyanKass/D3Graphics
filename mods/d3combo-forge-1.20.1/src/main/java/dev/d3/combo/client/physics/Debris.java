package dev.d3.combo.client.physics;

import net.minecraft.client.Minecraft;
import net.minecraft.client.multiplayer.ClientLevel;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Direction;
import net.minecraft.util.RandomSource;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.phys.shapes.VoxelShape;
import net.minecraftforge.client.extensions.common.IClientBlockExtensions;

/** Breaks a block into pieces. Decides how many, so the cost stays bounded however fast blocks go. */
public final class Debris {
	public static volatile boolean enabled = true;
	/** Most pieces alive at once. */
	public static volatile int budget = 420;
	/** Seconds a piece lies around before it fades (plus up to 40% at random). */
	public static volatile float lifeSeconds = 4.5f;

	private static final RandomSource RANDOM = RandomSource.create();

	/** @return true if the pieces were spawned (the caller then skips the vanilla dust) */
	public static boolean shatter(ClientLevel level, BlockPos pos, BlockState state) {
		if (!enabled || state.isAir() || !state.shouldSpawnParticlesOnBreak()) return false;
		// blocks with their own break effects (Forge IClientBlockExtensions) keep them
		if (IClientBlockExtensions.of(state) != IClientBlockExtensions.DEFAULT) return false;
		Minecraft mc = Minecraft.getInstance();
		if (mc.player == null) return false;
		double dist2 = mc.player.distanceToSqr(pos.getX() + 0.5, pos.getY() + 0.5, pos.getZ() + 0.5);
		if (dist2 > 48.0 * 48.0) return false;   // too far to tell pieces from dust
		// 27 pieces up close with room in the budget, 8 when busy or further away, none when full
		int room = budget - DebrisParticle.alive;
		if (room < 8) return false;
		int n = room >= 120 && dist2 < 20.0 * 20.0 ? 3 : 2;
		VoxelShape shape = state.getShape(level, pos);
		if (shape.isEmpty()) return false;
		double x1 = shape.min(Direction.Axis.X), x2 = shape.max(Direction.Axis.X);
		double y1 = shape.min(Direction.Axis.Y), y2 = shape.max(Direction.Axis.Y);
		double z1 = shape.min(Direction.Axis.Z), z2 = shape.max(Direction.Axis.Z);
		double wx = x2 - x1, wy = y2 - y1, wz = z2 - z1;
		float cell = 1.0f / n;
		// thin shapes (slabs, plates, torches) get fewer layers across their thin side
		int nx = Math.max(1, Math.min(n, (int) Math.ceil(wx / cell - 0.25)));
		int ny = Math.max(1, Math.min(n, (int) Math.ceil(wy / cell - 0.25)));
		int nz = Math.max(1, Math.min(n, (int) Math.ceil(wz / cell - 0.25)));
		// the push: away from the centre of the block, a little up, and away from the player who hit it
		double px = pos.getX() + 0.5 - mc.player.getX(), pz = pos.getZ() + 0.5 - mc.player.getZ();
		double pl = Math.sqrt(px * px + pz * pz);
		if (pl > 1e-3 && pl < 6.0) { px = px / pl * 0.045; pz = pz / pl * 0.045; } else { px = 0; pz = 0; }
		for (int ix = 0; ix < nx; ix++)
			for (int iy = 0; iy < ny; iy++)
				for (int iz = 0; iz < nz; iz++) {
					double fx = (ix + 0.5) / nx, fy = (iy + 0.5) / ny, fz = (iz + 0.5) / nz;
					double bx = x1 + fx * wx, by = y1 + fy * wy, bz = z1 + fz * wz;
					float edge = (float) Math.min(cell, Math.min(wx / nx, Math.min(wy / ny, wz / nz))) * (0.62f + 0.3f * RANDOM.nextFloat());
					if (edge < 0.05f) edge = 0.05f;
					double vx = (fx - 0.5) * 0.11 + (RANDOM.nextDouble() - 0.5) * 0.05 + px;
					double vy = (fy - 0.5) * 0.08 + 0.05 + RANDOM.nextDouble() * 0.09;
					double vz = (fz - 0.5) * 0.11 + (RANDOM.nextDouble() - 0.5) * 0.05 + pz;
					int life = (int) (lifeSeconds * 20f * (1.0f + 0.4f * RANDOM.nextFloat()));
					mc.particleEngine.add(new DebrisParticle(level, state, pos, pos.getX() + bx, pos.getY() + by, pos.getZ() + bz, edge, vx, vy, vz,
							(float) bx, (float) by, (float) bz, cell, life));
				}
		return true;
	}

	private Debris() {}
}
