package dev.d3.combo.client.physics;

import com.mojang.blaze3d.vertex.VertexConsumer;
import java.util.List;
import net.minecraft.client.Camera;
import net.minecraft.client.Minecraft;
import net.minecraft.client.multiplayer.ClientLevel;
import net.minecraft.client.particle.ParticleRenderType;
import net.minecraft.client.particle.TextureSheetParticle;
import net.minecraft.client.renderer.LevelRenderer;
import net.minecraft.core.BlockPos;
import net.minecraft.util.Mth;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.phys.AABB;
import net.minecraft.world.phys.Vec3;
import org.joml.Quaternionf;
import org.joml.Vector3f;

/**
 * D3Physics for Minecraft, debris: a solid piece of a broken block. A small textured cube
 * that keeps the part of the block's texture it was cut from, falls, hits the world,
 * bounces, tumbles, comes to rest lying flat, and fades out.
 *
 * It is a particle on purpose: the game's particle engine already lights, culls, batches
 * and draws particles (and shader packs already handle them), so a piece costs six quads
 * and one box sweep per tick while it moves, and nothing but its lifetime once it sleeps.
 * Nothing here touches the server or any collision other entities see.
 */
public final class DebrisParticle extends TextureSheetParticle {
	/**
	 * Pieces alive, for the spawner's budget. Recounted every tick from the pieces that
	 * actually ticked (the particle engine can drop particles without telling them, on a
	 * world change for instance, so a plain increment/decrement would drift).
	 */
	public static int alive;
	private static int ticked;

	/** End of a client tick: the pieces that ticked are the pieces that exist. */
	public static void endTick() {
		alive = ticked;
		ticked = 0;
	}

	private static final float GRAVITY = 0.036f;       // blocks / tick^2 (14.4 m/s^2: reads right at block scale)
	private static final float RESTITUTION = 0.32f;
	private static final int FADE_TICKS = 24;

	// face i: outward normal N, and the face's texture axes T (texture right) and B (texture up),
	// with T x B = N so the corners below wind counter-clockwise seen from outside.
	private static final float[][] FACE_N = {{0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
	private static final float[][] FACE_T = {{1, 0, 0}, {-1, 0, 0}, {0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}};
	private static final float[][] FACE_B = {{0, 1, 0}, {0, 1, 0}, {0, 1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}};
	// render-thread scratch
	private static final Quaternionf Q = new Quaternionf(), QF = new Quaternionf();
	private static final Vector3f N = new Vector3f(), T = new Vector3f(), B = new Vector3f();

	private final float half;                 // half of the cube's edge
	private final float[] u0 = new float[6], u1 = new float[6], v0 = new float[6], v1 = new float[6];
	private final Quaternionf rot = new Quaternionf(), oRot = new Quaternionf();
	private final Quaternionf settle = new Quaternionf();
	private final Vector3f spinAxis = new Vector3f();
	private float spin;                       // radians / tick
	private boolean sleeping;
	private int settleTicks;

	/**
	 * @param cx,cy,cz centre of the piece
	 * @param edge edge length, blocks
	 * @param fu,fv,fw where in the block the piece was cut from, 0..1 (centre of the piece)
	 * @param cell size of the cut in block units (1 / pieces per side)
	 */
	public DebrisParticle(ClientLevel level, BlockState state, BlockPos pos, double cx, double cy, double cz, float edge,
			double vx, double vy, double vz, float fu, float fv, float fw, float cell, int lifetime) {
		super(level, cx, cy - edge * 0.5, cz);
		Minecraft mc = Minecraft.getInstance();
		this.setSprite(mc.getBlockRenderer().getBlockModelShaper().getTexture(state, level, pos));
		this.half = edge * 0.5f;
		this.setSize(edge, edge);
		this.setPos(cx, cy - half, cz);
		this.xo = this.x; this.yo = this.y; this.zo = this.z;
		this.xd = vx; this.yd = vy; this.zd = vz;
		this.lifetime = lifetime;
		this.hasPhysics = true;
		this.gravity = 0;
		this.rCol = this.gCol = this.bCol = 1.0f;
		if (!state.is(Blocks.GRASS_BLOCK)) {   // like vanilla terrain particles: grass breaks as dirt colour
			int col = mc.getBlockColors().getColor(state, level, pos, 0);
			if (col != -1) {
				this.rCol = (col >> 16 & 0xFF) / 255.0f;
				this.gCol = (col >> 8 & 0xFF) / 255.0f;
				this.bCol = (col & 0xFF) / 255.0f;
			}
		}
		// each face shows the part of the texture the piece occupied on that side of the block
		float h = cell * 0.5f;
		for (int f = 0; f < 6; f++) {
			float a, b;   // texture coordinates of the piece centre on this face, 0..1
			switch (f) {
				case 0 -> { a = fu; b = 1 - fv; }
				case 1 -> { a = 1 - fu; b = 1 - fv; }
				case 2 -> { a = 1 - fw; b = 1 - fv; }
				case 3 -> { a = fw; b = 1 - fv; }
				case 4 -> { a = fu; b = fw; }
				default -> { a = fu; b = 1 - fw; }
			}
			// TextureAtlasSprite.getU/getV take 0..16 in 1.20.1
			u0[f] = this.sprite.getU(Mth.clamp(a - h, 0f, 1f) * 16f);
			u1[f] = this.sprite.getU(Mth.clamp(a + h, 0f, 1f) * 16f);
			v0[f] = this.sprite.getV(Mth.clamp(b - h, 0f, 1f) * 16f);
			v1[f] = this.sprite.getV(Mth.clamp(b + h, 0f, 1f) * 16f);
		}
		spinAxis.set(this.random.nextFloat() - 0.5f, this.random.nextFloat() - 0.5f, this.random.nextFloat() - 0.5f);
		if (spinAxis.lengthSquared() < 1e-4f) spinAxis.set(1, 0, 0);
		spinAxis.normalize();
		spin = 0.15f + this.random.nextFloat() * 0.45f;
		rot.rotationAxis(this.random.nextFloat() * 0.5f, spinAxis);
		oRot.set(rot);
		alive++;
	}

	@Override
	public void tick() {
		this.xo = this.x; this.yo = this.y; this.zo = this.z;
		oRot.set(rot);
		if (this.age++ >= this.lifetime) { this.remove(); return; }
		ticked++;
		if (settleTicks > 0) {             // easing onto a face after coming to rest
			rot.slerp(settle, 1.0f / settleTicks);
			settleTicks--;
		}
		if (sleeping) {
			// asleep: no physics at all; every 12 ticks look whether the floor is still there
			if ((this.age % 12) == 0 && !supported()) { sleeping = false; settleTicks = 0; }
			return;
		}
		this.yd -= GRAVITY;
		Vec3 want = new Vec3(this.xd, this.yd, this.zd);
		Vec3 got = Entity.collideBoundingBox(null, want, this.getBoundingBox(), this.level, List.of());
		if (got.x != 0.0 || got.y != 0.0 || got.z != 0.0) {
			this.setBoundingBox(this.getBoundingBox().move(got));
			this.setLocationFromBoundingbox();
		}
		boolean hitX = got.x != want.x, hitY = got.y != want.y, hitZ = got.z != want.z;
		if (hitX) { this.xd = -this.xd * RESTITUTION; spin *= 0.7f; }
		if (hitZ) { this.zd = -this.zd * RESTITUTION; spin *= 0.7f; }
		this.onGround = hitY && want.y < 0.0;
		if (hitY) {
			double vy = -this.yd * RESTITUTION;
			this.yd = Math.abs(vy) > 0.06 ? vy : 0.0;
			this.xd *= 0.62; this.zd *= 0.62;
			// rolling: the spin follows the slide, around the horizontal axis across it
			double sp = Math.sqrt(this.xd * this.xd + this.zd * this.zd);
			if (sp > 0.01) { spinAxis.set((float) (this.zd / sp), 0f, (float) (-this.xd / sp)); spin = (float) (sp / half) * 0.6f; }
			else spin *= 0.5f;
			if (this.onGround && this.yd == 0.0 && sp < 0.012) fallAsleep();
		} else {
			this.xd *= 0.985; this.yd *= 0.985; this.zd *= 0.985;
		}
		if (spin > 1e-3f && !sleeping) {
			QF.rotationAxis(spin, spinAxis);
			rot.premul(QF).normalize();
		}
	}

	@Override
	protected int getLightColor(float pt) {
		// light at the centre of the piece, not at its underside (which may sit in the floor block)
		BlockPos p = BlockPos.containing(this.x, this.y + half, this.z);
		return this.level.hasChunkAt(p) ? LevelRenderer.getLightColor(this.level, p) : 0;
	}

	private boolean supported() {
		AABB bb = this.getBoundingBox();
		return !this.level.noCollision(new AABB(bb.minX, bb.minY - 0.05, bb.minZ, bb.maxX, bb.minY, bb.maxZ));
	}

	/** Comes to rest: stop, and tip over onto the nearest face so it lies flat. */
	private void fallAsleep() {
		sleeping = true;
		this.xd = this.yd = this.zd = 0.0;
		spin = 0;
		float best = -1;
		Vector3f axis = new Vector3f(), bestAxis = new Vector3f(0, 1, 0);
		for (float[] n : FACE_N) {
			axis.set(n[0], n[1], n[2]).rotate(rot);
			if (axis.y > best) { best = axis.y; bestAxis.set(axis); }
		}
		settle.rotationTo(bestAxis, new Vector3f(0, 1, 0)).mul(rot).normalize();
		settleTicks = 5;
	}

	@Override
	public ParticleRenderType getRenderType() {
		// block atlas, blending on (needed for the fade-out), depth written
		return ParticleRenderType.TERRAIN_SHEET;
	}

	@Override
	public void render(VertexConsumer buffer, Camera camera, float pt) {
		Vec3 cam = camera.getPosition();
		float fade = Mth.clamp((this.lifetime - this.age - pt) / FADE_TICKS, 0f, 1f);
		fade = fade * fade * (3 - 2 * fade);
		float s = half * (0.55f + 0.45f * fade);
		float cx = (float) (Mth.lerp(pt, this.xo, this.x) - cam.x());
		float cy = (float) (Mth.lerp(pt, this.yo, this.y) - cam.y()) + s;
		float cz = (float) (Mth.lerp(pt, this.zo, this.z) - cam.z());
		oRot.slerp(rot, pt, Q);
		int light = this.getLightColor(pt);
		// the alpha test of the particle shader drops alpha < 0.1: keep a sliver until the very end
		float alpha = Math.max(fade, 0.11f);
		for (int f = 0; f < 6; f++) {
			float[] n = FACE_N[f];
			N.set(n[0], n[1], n[2]).rotate(Q);
			float fx = cx + N.x * s, fy = cy + N.y * s, fz = cz + N.z * s;
			// skip faces turned away from the eye: they are culled anyway, this saves the vertices
			if (N.x * fx + N.y * fy + N.z * fz > 0) continue;
			float[] t = FACE_T[f], b = FACE_B[f];
			T.set(t[0], t[1], t[2]).rotate(Q).mul(s);
			B.set(b[0], b[1], b[2]).rotate(Q).mul(s);
			// the same face shading blocks get: top bright, bottom dark, sides in between
			float shade = 0.74f + 0.26f * N.y - 0.10f * Math.abs(N.x);
			float r = this.rCol * shade, g = this.gCol * shade, bl = this.bCol * shade;
			// counter-clockwise seen from outside: (-T-B) (+T-B) (+T+B) (-T+B)
			buffer.vertex(fx - T.x - B.x, fy - T.y - B.y, fz - T.z - B.z).uv(u0[f], v1[f]).color(r, g, bl, alpha).uv2(light).endVertex();
			buffer.vertex(fx + T.x - B.x, fy + T.y - B.y, fz + T.z - B.z).uv(u1[f], v1[f]).color(r, g, bl, alpha).uv2(light).endVertex();
			buffer.vertex(fx + T.x + B.x, fy + T.y + B.y, fz + T.z + B.z).uv(u1[f], v0[f]).color(r, g, bl, alpha).uv2(light).endVertex();
			buffer.vertex(fx - T.x + B.x, fy - T.y + B.y, fz - T.z + B.z).uv(u0[f], v0[f]).color(r, g, bl, alpha).uv2(light).endVertex();
		}
	}
}
