package dev.botwcraft.world;

import static dev.botwcraft.link.Proto.*;
import static java.lang.foreign.ValueLayout.*;

import dev.botwcraft.BotwCraft;
import dev.botwcraft.link.BotwLink;
import java.lang.foreign.MemorySegment;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;
import net.minecraft.core.BlockPos;
import net.minecraft.world.phys.shapes.BitSetDiscreteVoxelShape;
import net.minecraft.world.phys.shapes.CubeVoxelShape;
import net.minecraft.world.phys.shapes.Shapes;
import net.minecraft.world.phys.shapes.VoxelShape;
import org.jspecify.annotations.Nullable;

/**
 * BOTW's world geometry as Minecraft sees it: an 8x8x8 sub-voxel collision shape per block
 * position, streamed from the bridge. These are not blocks; they are merged into block
 * collision queries (see BlockCollisionsMixin) so vanilla movement code collides with them.
 */
public final class BotwCollision {
	/** BOTW regions are streamed as cubes of this many blocks. Must match the bridge's side. */
	public static final int REGION_SIZE = 8;

	private static final ConcurrentHashMap<Long, VoxelShape> SHAPES = new ConcurrentHashMap<>();
	// Per block: sub-voxel count (bits 0-9), any in the lower half (bit 10), any in the upper half (bit 11).
	private static final ConcurrentHashMap<Long, Integer> FILL = new ConcurrentHashMap<>();
	private static final int FILL_LOWER = 1 << 10;
	private static final int FILL_UPPER = 1 << 11;
	private static final int FILL_TOP_SHIFT = 12; // highest occupied of the 8 voxel layers (3 bits)
	private static final ConcurrentHashMap<Long, BotwTri[]> TRIS = new ConcurrentHashMap<>();
	// Diggable surfaces as they were before blocks were dug out of them (Proto.TRI_GHOST).
	private static final ConcurrentHashMap<Long, BotwTri[]> GHOSTS = new ConcurrentHashMap<>();
	// A hash of each region's triangles as last received, and the regions whose triangles changed
	// since the client last looked (the walls of dug holes are drawn from them).
	private static final ConcurrentHashMap<Long, Long> TRI_HASH = new ConcurrentHashMap<>();
	private static final java.util.concurrent.ConcurrentLinkedQueue<Long> CHANGED = new java.util.concurrent.ConcurrentLinkedQueue<>();

	/** Regions (min corner, as BlockPos longs) whose triangles changed since the last call. */
	public static void takeChangedRegions(java.util.function.LongConsumer out) {
		Long key;
		while ((key = CHANGED.poll()) != null) {
			out.accept(key);
		}
	}
	/**
	 * BOTW bridge (report 74). A body of the other game that moves: its triangles where it is now, and its
	 * transform there (three columns of rotation, then its place). Replaced whole by each message.
	 */
	private static final class Mover {
		final int id;
		final BotwTri[] tris;
		final double[] xf;
		final double minX, minY, minZ, maxX, maxY, maxZ;
		final long movedAt; // System.nanoTime() when it was last seen to travel, not only to tremble
		final double fromX, fromZ; // where it was at the start of the present quarter of a second
		final long fromAt;

		Mover(int id, BotwTri[] tris, double[] xf, @Nullable Mover before) {
			this.id = id;
			long now = System.nanoTime();
			boolean first = before == null || now - before.fromAt > 4 * TRAVEL_NANOS, over = !first && now - before.fromAt >= TRAVEL_NANOS;
			this.movedAt = first ? now - GIVES_NANOS : over && Math.hypot(before.fromX - xf[9], before.fromZ - xf[11]) > TRAVEL ? now : before.movedAt;
			this.fromX = first || over ? xf[9] : before.fromX;
			this.fromZ = first || over ? xf[11] : before.fromZ;
			this.fromAt = first || over ? now : before.fromAt;
			this.tris = tris;
			this.xf = xf;
			double x0 = Double.POSITIVE_INFINITY, y0 = x0, z0 = x0, x1 = Double.NEGATIVE_INFINITY, y1 = x1, z1 = x1;
			for (BotwTri t : tris) {
				x0 = Math.min(x0, t.minX);
				y0 = Math.min(y0, t.minY);
				z0 = Math.min(z0, t.minZ);
				x1 = Math.max(x1, t.maxX);
				y1 = Math.max(y1, t.maxY);
				z1 = Math.max(z1, t.maxZ);
			}
			this.minX = x0;
			this.minY = y0;
			this.minZ = z0;
			this.maxX = x1;
			this.maxY = y1;
			this.maxZ = z1;
		}

		/** Feet at (x, y, z) stand on one of its walkable faces. */
		boolean rests(double x, double y, double z) {
			if (x < this.minX - 0.2 || x > this.maxX + 0.2 || z < this.minZ - 0.2 || z > this.maxZ + 0.2 || y < this.minY - 0.2 || y > this.maxY + 0.4) {
				return false;
			}
			for (BotwTri t : this.tris) {
				if (!t.walkable || t.minY > y + RIDE_ABOVE || t.maxY < y - RIDE_BELOW) {
					continue;
				}
				for (double[] f : FEET) {
					double h = t.heightAt(x + f[0], z + f[1]);
					if (!Double.isNaN(h) && h <= y + RIDE_ABOVE && h >= y - RIDE_BELOW) {
						return true;
					}
				}
			}
			return false;
		}
	}

	private static final double RIDE_ABOVE = 0.15, RIDE_BELOW = 0.35;
	private static final double[][] FEET = { { 0, 0 }, { 0.15, 0 }, { -0.15, 0 }, { 0, 0.15 }, { 0, -0.15 } };
	private static final ConcurrentHashMap<Integer, Mover> MOVERS = new ConcurrentHashMap<>();
	// Client thread only: each body's transform at the last call of carried().
	private static final java.util.HashMap<Integer, double[]> CARRY_FROM = new java.util.HashMap<>();

	public static int moverCount() {
		return MOVERS.size();
	}

	/**
	 * Where feet at (x, y, z) that rest on a moving body have been taken by it since the last call, or null.
	 * To be called once every client tick. The body's motion between two transforms is rigid, so a point that
	 * stood on it before stands on it now after the same motion; that is tested against its triangles as they
	 * are now.
	 */
	public static double @Nullable [] carried(double x, double y, double z) {
		double[] result = null;
		for (Mover m : MOVERS.values()) {
			double[] from = CARRY_FROM.put(m.id, m.xf);
			if (from == null || from == m.xf || result != null || java.util.Arrays.equals(from, m.xf)) {
				continue;
			}
			double dx = x - from[9], dy = y - from[10], dz = z - from[11];
			double lx = from[0] * dx + from[1] * dy + from[2] * dz;
			double ly = from[3] * dx + from[4] * dy + from[5] * dz;
			double lz = from[6] * dx + from[7] * dy + from[8] * dz;
			double nx = m.xf[9] + m.xf[0] * lx + m.xf[3] * ly + m.xf[6] * lz;
			double ny = m.xf[10] + m.xf[1] * lx + m.xf[4] * ly + m.xf[7] * lz;
			double nz = m.xf[11] + m.xf[2] * lx + m.xf[5] * ly + m.xf[8] * lz;
			// More than this in one tick is a body that was put somewhere else, not one that moved there.
			if (Math.abs(nx - x) > 4 || Math.abs(ny - y) > 4 || Math.abs(nz - z) > 4) {
				continue;
			}
			if (m.rests(nx, ny, nz)) {
				result = new double[] { nx, ny, nz };
			}
		}
		if (CARRY_FROM.size() > MOVERS.size()) {
			CARRY_FROM.keySet().retainAll(MOVERS.keySet());
		}
		return result;
	}

	private static final long GIVES_NANOS = 500_000_000L, TRAVEL_NANOS = 250_000_000L;
	private static final double TRAVEL = 0.04; // blocks

	/** Something of the other game that can move stands in this box, higher than a step over its floor; {@code onItsWay}: and it is on its way. */
	public static boolean movable(net.minecraft.world.phys.AABB box, boolean onItsWay) {
		if (MOVERS.isEmpty()) {
			return false;
		}
		long now = System.nanoTime();
		for (Mover m : MOVERS.values()) {
			if ((!onItsWay || now - m.movedAt < GIVES_NANOS) && m.maxY > box.minY + 0.7 && m.maxX >= box.minX && m.minX <= box.maxX && m.maxY >= box.minY && m.minY <= box.maxY && m.maxZ >= box.minZ && m.minZ <= box.maxZ) {
				return true;
			}
		}
		return false;
	}

	private static void moversNear(net.minecraft.world.phys.AABB box, java.util.List<BotwTri> out) {
		if (MOVERS.isEmpty()) {
			return;
		}
		for (Mover m : MOVERS.values()) {
			if (m.maxX < box.minX || m.minX > box.maxX || m.maxY < box.minY || m.minY > box.maxY || m.maxZ < box.minZ || m.minZ > box.maxZ) {
				continue;
			}
			for (BotwTri t : m.tris) {
				if (t.maxX >= box.minX && t.minX <= box.maxX && t.maxY >= box.minY && t.minY <= box.maxY && t.maxZ >= box.minZ && t.minZ <= box.maxZ) {
					out.add(t);
				}
			}
		}
	}

	private static void readBody(MemorySegment s, long p) {
		int id = s.get(JAVA_INT, p);
		int flags = s.get(JAVA_INT, p + 4);
		int msgEpoch = s.get(JAVA_INT, p + 24);
		int count = s.get(JAVA_INT, p + 28);
		adoptEpochIfFresh(msgEpoch);
		if (msgEpoch != epoch) {
			return;
		}
		if ((flags & COL_BODY_GONE) != 0 || count <= 0) {
			MOVERS.remove(id);
			return;
		}
		double[] xf = new double[12];
		for (int k = 0; k < 12; k++) {
			xf[k] = s.get(JAVA_FLOAT, p + 32 + k * 4L);
		}
		BotwTri[] tris = new BotwTri[count];
		float[] v = new float[9];
		int kept = 0;
		long e = p + COL_BODY_HEADER_BYTES;
		for (int i = 0; i < count; i++, e += COL_TRI_BYTES) {
			for (int k = 0; k < 9; k++) {
				v[k] = s.get(JAVA_FLOAT, e + k * 4L);
			}
			BotwTri t = new BotwTri(v, 0, s.get(JAVA_INT, e + 36));
			if (!t.degenerate()) {
				tris[kept++] = t;
			}
		}
		MOVERS.put(id, new Mover(id, java.util.Arrays.copyOf(tris, kept), xf, MOVERS.get(id)));
	}

	private static volatile java.util.function.Predicate<net.minecraft.world.entity.Entity> smoothCollider = e -> false;
	private static final Set<Long> KNOWN_REGIONS = ConcurrentHashMap.newKeySet();
	private static volatile int epoch = -1;
	private static Thread consumer;

	private BotwCollision() {
	}

	public static @Nullable VoxelShape shapeAt(BlockPos pos) {
		return SHAPES.isEmpty() ? null : SHAPES.get(pos.asLong());
	}

	/** Entities (the local player) that collide with BOTW's exact triangles instead of its voxels. */
	public static void setSmoothCollider(java.util.function.Predicate<net.minecraft.world.entity.Entity> predicate) {
		smoothCollider = predicate;
	}

	public static boolean usesSmoothCollider(net.minecraft.world.entity.@Nullable Entity entity) {
		return entity != null && smoothCollider.test(entity);
	}

	/** Adds every BOTW triangle whose bounds overlap {@code box}. */
	public static void trianglesNear(net.minecraft.world.phys.AABB box, java.util.List<BotwTri> out) {
		moversNear(box, out);
		if (TRIS.isEmpty()) {
			return;
		}
		int rx0 = Math.floorDiv((int) Math.floor(box.minX), REGION_SIZE), rx1 = Math.floorDiv((int) Math.floor(box.maxX), REGION_SIZE);
		int ry0 = Math.floorDiv((int) Math.floor(box.minY), REGION_SIZE), ry1 = Math.floorDiv((int) Math.floor(box.maxY), REGION_SIZE);
		int rz0 = Math.floorDiv((int) Math.floor(box.minZ), REGION_SIZE), rz1 = Math.floorDiv((int) Math.floor(box.maxZ), REGION_SIZE);
		for (int rx = rx0; rx <= rx1; rx++) {
			for (int ry = ry0; ry <= ry1; ry++) {
				for (int rz = rz0; rz <= rz1; rz++) {
					BotwTri[] tris = TRIS.get(regionKey(rx, ry, rz));
					if (tris == null) {
						continue;
					}
					for (BotwTri t : tris) {
						if (t.maxX >= box.minX && t.minX <= box.maxX && t.maxY >= box.minY && t.minY <= box.maxY && t.maxZ >= box.minZ && t.minZ <= box.maxZ) {
							out.add(t);
						}
					}
				}
			}
		}
	}

	/**
	 * BOTW bridge (report 75). True if a surface the other game calls a ladder is within reach of this box:
	 * its bounds meet the box widened by {@code reach} to the sides, and its plane is no farther than that
	 * from the side of the box (the collider keeps the box's upright axis half a box away from a wall).
	 */
	public static boolean ladderAt(net.minecraft.world.phys.AABB box, double reach) {
		if (TRIS.isEmpty()) {
			return false;
		}
		java.util.ArrayList<BotwTri> near = new java.util.ArrayList<>();
		trianglesNear(box.inflate(reach, 0, reach), near);
		double x = (box.minX + box.maxX) * 0.5, y = (box.minY + box.maxY) * 0.5, z = (box.minZ + box.maxZ) * 0.5, half = (box.maxX - box.minX) * 0.5;
		for (BotwTri t : near) {
			if (t.ladder && Math.abs(t.nx * (x - t.ax) + t.ny * (y - t.ay) + t.nz * (z - t.az)) <= half + reach) {
				return true;
			}
		}
		return false;
	}

	/**
	 * BOTW bridge: the wall of the other game's that a body in {@code box} can climb (BotwClimb): a surface too
	 * steep to walk on, no ladder, not marked as not to be climbed, with a point at most {@code reach} from the
	 * body's side at the height of its feet, its middle or its head, and no lower than {@code lowest}. Returns the
	 * level direction from the body to the nearest such point (x and z, of length one), or null.
	 */
	public static double[] climbAt(net.minecraft.world.phys.AABB box, double reach, double lowest) {
		java.util.ArrayList<BotwTri> near = new java.util.ArrayList<>();
		trianglesNear(box.inflate(reach, 0, reach), near);
		if (near.isEmpty()) {
			return null;
		}
		double x = (box.minX + box.maxX) * 0.5, z = (box.minZ + box.maxZ) * 0.5, half = (box.maxX - box.minX) * 0.5;
		double[] heights = {box.minY + 0.1, (box.minY + box.maxY) * 0.5, box.maxY - 0.1};
		double[] q = new double[3];
		double[] to = null;
		double best = Double.MAX_VALUE;
		for (BotwTri t : near) {
			if (t.walkable || t.ladder || t.noClimb || t.stairHelper) {
				continue;
			}
			double level = Math.sqrt(t.nx * t.nx + t.nz * t.nz);
			if (level < 1e-6) {
				continue;
			}
			// The body is a box: how far its side reaches towards this wall depends on the wall's direction.
			double allowed = half * (Math.abs(t.nx) + Math.abs(t.nz)) / level + reach;
			for (double y : heights) {
				t.closest(x, y, z, q);
				if (q[1] < lowest) {
					continue;
				}
				double dx = q[0] - x, dy = q[1] - y, dz = q[2] - z, d = Math.sqrt(dx * dx + dy * dy + dz * dz), flat = Math.sqrt(dx * dx + dz * dz);
				if (d <= allowed && d < best && flat > 1e-6) {
					best = d;
					to = new double[] {dx / flat, dz / flat};
					climbTri = t;
				}
			}
		}
		return to;
	}

	public static double[] climbAt(net.minecraft.world.phys.AABB box, double reach) {
		return climbAt(box, reach, Double.NEGATIVE_INFINITY);
	}

	/** The surface climbAt last answered with (for the log). */
	public static volatile BotwTri climbTri;

	/**
	 * Every BOTW surface whose bounds overlap {@code box} as it was before anything was dug out
	 * of it: what's behind these is inside BOTW's geometry (BotwDig).
	 */
	public static void originalSurfacesNear(net.minecraft.world.phys.AABB box, java.util.List<BotwTri> out) {
		trianglesNear(box, out);
		near(GHOSTS, box, out);
	}

	private static void near(ConcurrentHashMap<Long, BotwTri[]> store, net.minecraft.world.phys.AABB box, java.util.List<BotwTri> out) {
		if (store.isEmpty()) {
			return;
		}
		int rx0 = Math.floorDiv((int) Math.floor(box.minX), REGION_SIZE), rx1 = Math.floorDiv((int) Math.floor(box.maxX), REGION_SIZE);
		int ry0 = Math.floorDiv((int) Math.floor(box.minY), REGION_SIZE), ry1 = Math.floorDiv((int) Math.floor(box.maxY), REGION_SIZE);
		int rz0 = Math.floorDiv((int) Math.floor(box.minZ), REGION_SIZE), rz1 = Math.floorDiv((int) Math.floor(box.maxZ), REGION_SIZE);
		for (int rx = rx0; rx <= rx1; rx++) {
			for (int ry = ry0; ry <= ry1; ry++) {
				for (int rz = rz0; rz <= rz1; rz++) {
					BotwTri[] tris = store.get(regionKey(rx, ry, rz));
					if (tris == null) {
						continue;
					}
					for (BotwTri t : tris) {
						if (t.maxX >= box.minX && t.minX <= box.maxX && t.maxY >= box.minY && t.minY <= box.maxY && t.maxZ >= box.minZ && t.minZ <= box.maxZ) {
							out.add(t);
						}
					}
				}
			}
		}
	}

	/** True once BOTW has sent the region containing this block (even if it was empty). */
	public static boolean isKnown(int x, int y, int z) {
		return KNOWN_REGIONS.contains(regionKey(Math.floorDiv(x, REGION_SIZE), Math.floorDiv(y, REGION_SIZE), Math.floorDiv(z, REGION_SIZE)));
	}

	/** True if any BOTW geometry exists in the 3x3 column below (x, y, z), down to {@code depth} blocks. */
	public static boolean hasSolidBelow(int x, int y, int z, int depth) {
		// A moving body under the place counts (the lift of a shrine): roughly, by its bounds.
		for (Mover m : MOVERS.values()) {
			if (m.maxX >= x - 1 && m.minX <= x + 2 && m.maxZ >= z - 1 && m.minZ <= z + 2 && m.maxY >= y - depth && m.minY <= y + 1) {
				return true;
			}
		}
		for (int dy = 0; dy <= depth; dy++) {
			for (int dx = -1; dx <= 1; dx++) {
				for (int dz = -1; dz <= 1; dz++) {
					if (SHAPES.containsKey(BlockPos.asLong(x + dx, y - dy, z + dz))) {
						return true;
					}
				}
			}
		}
		return false;
	}

	/** Fraction (0..1) of this block's volume that is BOTW geometry. */
	public static float solidFraction(BlockPos pos) {
		Integer fill = FILL.isEmpty() ? null : FILL.get(pos.asLong());
		return fill == null ? 0.0F : (fill & 0x3FF) / 512.0F;
	}

	/** True if any BOTW geometry is in this cell. */
	public static boolean hasGeometry(BlockPos pos) {
		return !FILL.isEmpty() && FILL.containsKey(pos.asLong());
	}

	/**
	 * How high (0..1) BOTW geometry reaches in this cell: the top of its highest part. Terrain
	 * arrives as a thin surface, so what lies below that surface counts as ground too.
	 */
	public static float groundTop(BlockPos pos) {
		Integer fill = FILL.isEmpty() ? null : FILL.get(pos.asLong());
		return fill == null ? 0.0F : (((fill >> FILL_TOP_SHIFT) & 7) + 1) / 8.0F;
	}

	/** True if BOTW ground holds up whatever is in this cell (terrain in its lower half or the top of the cell below). */
	public static boolean supportsFromBelow(BlockPos pos) {
		if (FILL.isEmpty()) {
			return false;
		}
		Integer here = FILL.get(pos.asLong());
		if (here != null && (here & FILL_LOWER) != 0) {
			return true;
		}
		Integer below = FILL.get(BlockPos.asLong(pos.getX(), pos.getY() - 1, pos.getZ()));
		return below != null && (below & FILL_UPPER) != 0;
	}

	public static int blockCount() {
		return SHAPES.size();
	}

	public static int regionCount() {
		return KNOWN_REGIONS.size();
	}

	/** BOTW is describing its world around the player (false in a plain Minecraft world). */
	public static boolean active() {
		return !KNOWN_REGIONS.isEmpty();
	}

	private static long regionKey(int rx, int ry, int rz) {
		return BlockPos.asLong(rx, ry, rz);
	}

	public static synchronized void startConsumer() {
		if (consumer != null) {
			return;
		}
		consumer = new Thread(BotwCollision::consumeLoop, "BotwCraft collision");
		consumer.setDaemon(true);
		consumer.start();
	}

	private static void consumeLoop() {
		while (true) {
			try {
				if (!drainOnce()) {
					Thread.sleep(2);
				}
			} catch (InterruptedException e) {
				return;
			} catch (Throwable t) {
				BotwCraft.LOG.error("BotwCraft: collision consumer error", t);
				try {
					Thread.sleep(500);
				} catch (InterruptedException e) {
					return;
				}
			}
		}
	}

	/** Processes all pending collision messages. Returns true if anything was consumed. */
	private static boolean drainOnce() {
		MemorySegment s = BotwLink.segment();
		if (s == null) {
			return false;
		}
		long head = BotwLink.collisionHead();
		long tail = BotwLink.collisionTail();
		if (tail >= head) {
			return false;
		}
		long data = OFF_COLLISION_RING + CR_DATA;
		while (tail < head) {
			long pos = tail % CR_DATA_BYTES;
			int type = s.get(JAVA_INT, data + pos);
			int payloadBytes = s.get(JAVA_INT, data + pos + 4);
			if (type == COL_PAD) {
				tail += CR_DATA_BYTES - pos;
				continue;
			}
			long payload = data + pos + 8;
			switch (type) {
				case COL_CLEAR -> clear(s.get(JAVA_INT, payload));
				case COL_REGION -> readRegion(s, payload);
				case COL_TRIS -> readTris(s, payload);
				case COL_BODY -> readBody(s, payload);
				default -> BotwCraft.LOG.warn("BotwCraft: unknown collision message {}", type);
			}
			tail += align8(8 + payloadBytes);
		}
		BotwLink.setCollisionTail(tail);
		return true;
	}

	private static long align8(long v) {
		return (v + 7) & ~7L;
	}

	/** A freshly started client joins whatever collision epoch BOTW is already on. */
	private static void adoptEpochIfFresh(int msgEpoch) {
		if (epoch == -1) {
			epoch = msgEpoch;
			BotwCraft.LOG.info("BotwCraft: joined collision epoch {} already in progress", msgEpoch);
		}
	}

	private static void clear(int newEpoch) {
		SHAPES.clear();
		FILL.clear();
		TRIS.clear();
		MOVERS.clear();
		GHOSTS.clear();
		TRI_HASH.clear();
		KNOWN_REGIONS.clear();
		epoch = newEpoch;
		BotwCraft.LOG.info("BotwCraft: collision cleared (epoch {})", newEpoch);
	}

	private static void readRegion(MemorySegment s, long p) {
		int minX = s.get(JAVA_INT, p);
		int minY = s.get(JAVA_INT, p + 4);
		int minZ = s.get(JAVA_INT, p + 8);
		int maxX = s.get(JAVA_INT, p + 12);
		int maxY = s.get(JAVA_INT, p + 16);
		int maxZ = s.get(JAVA_INT, p + 20);
		int msgEpoch = s.get(JAVA_INT, p + 24);
		int count = s.get(JAVA_INT, p + 28);
		adoptEpochIfFresh(msgEpoch);
		if (msgEpoch != epoch) {
			return; // stale region from before a world change
		}

		// Build the new shapes first so readers never see a half-empty region.
		java.util.HashMap<Long, VoxelShape> fresh = new java.util.HashMap<>(count * 2);
		java.util.HashMap<Long, Integer> freshFill = new java.util.HashMap<>(count * 2);
		long e = p + COL_REGION_HEADER_BYTES;
		for (int i = 0; i < count; i++, e += COL_BLOCK_BYTES) {
			int x = s.get(JAVA_INT, e);
			int y = s.get(JAVA_INT, e + 4);
			int z = s.get(JAVA_INT, e + 8);
			VoxelShape shape = buildShape(s, e + 16);
			if (shape != null) {
				long key = BlockPos.asLong(x, y, z);
				fresh.put(key, shape);
				freshFill.put(key, fillInfo(s, e + 16));
			}
		}

		for (int x = minX; x <= maxX; x++) {
			for (int y = minY; y <= maxY; y++) {
				for (int z = minZ; z <= maxZ; z++) {
					long key = BlockPos.asLong(x, y, z);
					VoxelShape shape = fresh.get(key);
					if (shape != null) {
						SHAPES.put(key, shape);
						FILL.put(key, freshFill.get(key));
					} else {
						SHAPES.remove(key);
						FILL.remove(key);
					}
				}
			}
		}

		for (int rx = Math.floorDiv(minX, REGION_SIZE); rx <= Math.floorDiv(maxX, REGION_SIZE); rx++) {
			for (int ry = Math.floorDiv(minY, REGION_SIZE); ry <= Math.floorDiv(maxY, REGION_SIZE); ry++) {
				for (int rz = Math.floorDiv(minZ, REGION_SIZE); rz <= Math.floorDiv(maxZ, REGION_SIZE); rz++) {
					KNOWN_REGIONS.add(regionKey(rx, ry, rz));
				}
			}
		}
	}

	private static void readTris(MemorySegment s, long p) {
		int minX = s.get(JAVA_INT, p);
		int minY = s.get(JAVA_INT, p + 4);
		int minZ = s.get(JAVA_INT, p + 8);
		int msgEpoch = s.get(JAVA_INT, p + 24);
		int count = s.get(JAVA_INT, p + 28);
		adoptEpochIfFresh(msgEpoch);
		if (msgEpoch != epoch) {
			return;
		}
		BotwTri[] tris = new BotwTri[count];
		java.util.List<BotwTri> ghosts = new java.util.ArrayList<>();
		float[] v = new float[9];
		int kept = 0;
		long hash = count;
		long e = p + COL_REGION_HEADER_BYTES;
		for (int i = 0; i < count; i++, e += COL_TRI_BYTES) {
			for (int k = 0; k < 9; k++) {
				v[k] = s.get(JAVA_FLOAT, e + k * 4L);
				hash = hash * 31 + Float.floatToRawIntBits(v[k]);
			}
			int flags = s.get(JAVA_INT, e + 36);
			hash = hash * 31 + flags;
			BotwTri t = new BotwTri(v, 0, flags);
			if (t.degenerate()) {
				continue;
			}
			if ((flags & TRI_GHOST) != 0) {
				ghosts.add(t);
			} else {
				tris[kept++] = t;
			}
		}
		long region = regionKey(Math.floorDiv(minX, REGION_SIZE), Math.floorDiv(minY, REGION_SIZE), Math.floorDiv(minZ, REGION_SIZE));
		if (ghosts.isEmpty()) {
			GHOSTS.remove(region);
		} else {
			GHOSTS.put(region, ghosts.toArray(new BotwTri[0]));
		}
		TRIS.put(region, java.util.Arrays.copyOf(tris, kept));
		Long before = TRI_HASH.put(region, hash);
		if (before == null || before != hash) {
			CHANGED.add(BlockPos.asLong(minX, minY, minZ));
		}
	}

	public static int triangleCount() {
		int n = 0;
		for (BotwTri[] t : TRIS.values()) {
			n += t.length;
		}
		return n;
	}

	private static int fillInfo(MemorySegment s, long bitsOff) {
		int count = 0;
		int info = 0;
		int top = 0;
		for (int y = 0; y < 8; y++) {
			long layer = s.get(JAVA_LONG, bitsOff + y * 8L);
			count += Long.bitCount(layer);
			if (layer != 0) {
				info |= y < 4 ? FILL_LOWER : FILL_UPPER;
				top = y;
			}
		}
		return info | count | top << FILL_TOP_SHIFT;
	}

	private static @Nullable VoxelShape buildShape(MemorySegment s, long bitsOff) {
		boolean any = false;
		boolean full = true;
		long[] layers = new long[8];
		for (int y = 0; y < 8; y++) {
			layers[y] = s.get(JAVA_LONG, bitsOff + y * 8L);
			any |= layers[y] != 0;
			full &= layers[y] == -1L;
		}
		if (!any) {
			return null;
		}
		if (full) {
			return Shapes.block();
		}
		BitSetDiscreteVoxelShape discrete = new BitSetDiscreteVoxelShape(8, 8, 8);
		for (int y = 0; y < 8; y++) {
			long layer = layers[y];
			while (layer != 0) {
				int bit = Long.numberOfTrailingZeros(layer);
				layer &= layer - 1;
				discrete.fill(bit & 7, y, bit >>> 3);
			}
		}
		return new CubeVoxelShape(discrete);
	}
}
