package dev.botwcraft.world;

import java.util.List;
import net.fabricmc.fabric.api.event.lifecycle.v1.ServerTickEvents;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Direction;
import net.minecraft.server.MinecraftServer;
import net.minecraft.server.level.ServerLevel;
import net.minecraft.server.level.ServerPlayer;
import net.minecraft.util.Mth;
import net.minecraft.util.RandomSource;
import net.minecraft.world.Difficulty;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.entity.EntitySpawnReason;
import net.minecraft.world.entity.EntityType;
import net.minecraft.world.entity.EntityTypes;
import net.minecraft.world.entity.Mob;
import net.minecraft.world.entity.MobCategory;
import net.minecraft.world.level.LightLayer;
import net.minecraft.world.level.gamerules.GameRules;

/**
 * BOTW bridge (report 89): Minecraft's monsters come out at night on the other game's land, as they do in Minecraft. The
 * mirror world is a void with no biome to spawn from, and its land is the game's collision, not blocks; so this spawns
 * them itself, by Minecraft's numbers where it can: at night (Minecraft's clock, which is the game's), in the dark of
 * block light, 24 or more blocks from every player, up to 70 monsters within 128 blocks, in packs of up to four, the
 * kinds and weights of Minecraft's plains. They burn at sunrise and go away when far, as Minecraft's own do. Respects
 * peaceful and the rules spawn_mobs and spawn_monsters.
 */
public final class BotwNightSpawner {
	private BotwNightSpawner() {
	}

	/**
	 * The game's ground is known to Minecraft only so far around the player: the bridge reads it in regions of 8, two
	 * around the one he is in for walking (route-479: every column 20 to 64 away unknown) and an outer ring to four
	 * (native_regions.h, kOuterReach); so 24 (Minecraft's nearest) to 36 blocks, not Minecraft's 24 to 128.
	 */
	private static final int CAP = 70, NEAREST = 24, FARTHEST = 36, COUNTED = 128, EVERY_TICKS = 10;
	/** Monsters held where the ground under them is not known (they would fall through it into the void). */
	private static final java.util.Set<java.util.UUID> HELD = new java.util.HashSet<>();

	private record Kind(EntityType<? extends Mob> type, int weight, int most) {
	}

	private static final List<Kind> KINDS = List.of(new Kind(EntityTypes.ZOMBIE, 95, 4), new Kind(EntityTypes.ZOMBIE_VILLAGER, 5, 1),
		new Kind(EntityTypes.SKELETON, 100, 4), new Kind(EntityTypes.SPIDER, 100, 4), new Kind(EntityTypes.CREEPER, 100, 4),
		new Kind(EntityTypes.ENDERMAN, 10, 4), new Kind(EntityTypes.WITCH, 5, 1));
	private static final int TOTAL = KINDS.stream().mapToInt(Kind::weight).sum();

	private static int ticks;
	/** For the log, every 30 s: packs tried, places found, monsters made. */
	private static int tried, placed, made, columnsUnknown, held, notFree, lit, wet, near;

	public static void init() {
		ServerTickEvents.END_SERVER_TICK.register(BotwNightSpawner::tick);
	}

	private static void tick(MinecraftServer server) {
		if (!BotwCollision.active()) {
			return;
		}
		ServerLevel level = server.overworld();
		hold(level);
		if (++ticks % EVERY_TICKS != 0) {
			return;
		}
		if (ticks % 200 == 0) {
			double nearest = Double.MAX_VALUE;
			int monsters = 0, targeting = 0;
			Mob chaser = null;
			for (Entity e : level.getAllEntities()) {
				if (e instanceof Mob m && e.getType().getCategory() == MobCategory.MONSTER) {
					monsters++;
					targeting += m.getTarget() != null ? 1 : 0;
					if (m.getTarget() != null && (chaser == null || m.distanceToSqr(m.getTarget()) < chaser.distanceToSqr(chaser.getTarget()))) {
						chaser = m;
					}
					for (ServerPlayer p : level.players()) {
						nearest = Math.min(nearest, Math.sqrt(e.distanceToSqr(p)));
					}
				}
			}
			if (chaser != null) {
				var path = chaser.getNavigation().getPath();
				var target = chaser.getTarget();
				dev.botwcraft.BotwCraft.LOG.info("[BotwNightSpawner] nearest chaser {} at {} {} {} ({} from its target, {} above), on ground {}: {}", chaser.getType().toShortString(),
					String.format("%.1f", chaser.getX()), String.format("%.1f", chaser.getY()), String.format("%.1f", chaser.getZ()),
					String.format("%.1f", chaser.distanceTo(target)), String.format("%.1f", chaser.getY() - target.getY()), chaser.onGround(),
					path == null ? "no path" : "path of " + path.getNodeCount() + " nodes, at " + path.getNextNodeIndex() + ", reaches " + path.canReach()
						+ ", ends at " + path.getEndNode());
			}
			dev.botwcraft.BotwCraft.LOG.info("[BotwNightSpawner] dark {} (sky darken {}), packs tried {}, places {}, monsters made {}; columns unknown {}, held {}, not free {}, lit {}, wet {}, near a player {}; monsters {}, held in the air {}, after a player {}, nearest {}",
				!level.isBrightOutside(), level.getSkyDarken(), tried, placed, made, columnsUnknown, held, notFree, lit, wet, near, monsters, HELD.size(), targeting,
				monsters > 0 ? String.format("%.1f", nearest) : "-");
			tried = placed = made = columnsUnknown = held = notFree = lit = wet = near = 0;
		}
		GameRules rules = server.getGameRules();
		if (level.getDifficulty() == Difficulty.PEACEFUL || !rules.get(GameRules.SPAWN_MOBS) || !rules.get(GameRules.SPAWN_MONSTERS)
			|| level.isBrightOutside()) {
			return;
		}
		for (ServerPlayer player : level.players()) {
			if (!player.isSpectator() && monstersNear(level, player) < CAP) {
				spawnPack(level, player, level.getRandom());
			}
		}
	}

	/**
	 * Every monster whose feet are where the game's ground is not known stays still in the air until it is (the
	 * player comes nearer), as Minecraft's own mobs wait at the edge of loaded chunks.
	 */
	private static void hold(ServerLevel level) {
		for (Entity e : level.getAllEntities()) {
			if (!(e instanceof Mob mob) || e.getType().getCategory() != MobCategory.MONSTER) {
				continue;
			}
			int x = Mth.floor(mob.getX()), y = Mth.floor(mob.getY()), z = Mth.floor(mob.getZ());
			boolean known = BotwCollision.isKnown(x, y, z) && BotwCollision.isKnown(x, y - 2, z);
			if (!known && !mob.isNoGravity()) {
				HELD.add(mob.getUUID());
				mob.setNoGravity(true);
			}
			if (!known && HELD.contains(mob.getUUID())) {
				mob.setDeltaMovement(net.minecraft.world.phys.Vec3.ZERO);
			} else if (known && HELD.remove(mob.getUUID())) {
				mob.setNoGravity(false);
			}
		}
		HELD.removeIf(id -> level.getEntity(id) == null);
	}

	private static int monstersNear(ServerLevel level, ServerPlayer player) {
		int n = 0;
		for (Entity e : level.getAllEntities()) {
			if (e.getType().getCategory() == MobCategory.MONSTER && e.distanceToSqr(player) < COUNTED * COUNTED) {
				n++;
			}
		}
		return n;
	}

	private static void spawnPack(ServerLevel level, ServerPlayer player, RandomSource random) {
		int pick = random.nextInt(TOTAL);
		Kind kind = KINDS.get(0);
		for (Kind k : KINDS) {
			if ((pick -= k.weight()) < 0) {
				kind = k;
				break;
			}
		}
		double angle = random.nextDouble() * Math.PI * 2.0, distance = Mth.nextDouble(random, NEAREST, FARTHEST);
		int cx = Mth.floor(player.getX() + Math.sin(angle) * distance), cz = Mth.floor(player.getZ() + Math.cos(angle) * distance);
		int size = 1 + random.nextInt(kind.most());
		tried++;
		for (int i = 0; i < size; i++) {
			int x = cx + random.nextInt(7) - 3, z = cz + random.nextInt(7) - 3;
			BlockPos at = ground(level, x, Mth.floor(player.getY()), z);
			if (at != null && !farFromPlayers(level, at)) {
				near++;
			}
			if (at != null && farFromPlayers(level, at)) {
				placed++;
				spawn(level, kind.type(), at, random);
			}
		}
	}

	/** A place to stand in this column near the height given: held up from below, two cells free, dark, dry; or null. */
	private static BlockPos ground(ServerLevel level, int x, int y, int z) {
		boolean known = false;
		for (int dy = 24; dy >= -32; dy--) {
			BlockPos pos = new BlockPos(x, y + dy, z);
			if (!BotwCollision.isKnown(x, pos.getY(), z)) {
				continue;
			}
			known = true;
			BlockPos below = pos.below();
			// isFaceSturdy is true on the game's ground too (BlockStateBaseMixin)
			if (!(level.getBlockState(below).isFaceSturdy(level, below, Direction.UP) || BotwCollision.supportsFromBelow(pos))) {
				continue;
			}
			held++;
			if (!free(level, pos) || !free(level, pos.above())) {
				notFree++;
			} else if (level.getBrightness(LightLayer.BLOCK, pos) != 0) {
				lit++;
			} else if (BotwWater.depthIn(pos) != 0.0F) {
				wet++;
			} else {
				return pos;
			}
		}
		if (!known) {
			columnsUnknown++;
		}
		return null;
	}

	private static boolean free(ServerLevel level, BlockPos pos) {
		return level.getBlockState(pos).getCollisionShape(level, pos).isEmpty() && level.getFluidState(pos).isEmpty()
			&& BotwCollision.solidFraction(pos) < 0.4F && !(BotwCollision.hasGeometry(pos) && BotwCollision.groundTop(pos) > 0.5F);
	}

	private static boolean farFromPlayers(ServerLevel level, BlockPos pos) {
		for (ServerPlayer p : level.players()) {
			if (p.distanceToSqr(pos.getX() + 0.5, pos.getY(), pos.getZ() + 0.5) < NEAREST * NEAREST) {
				return false;
			}
		}
		return true;
	}

	private static void spawn(ServerLevel level, EntityType<? extends Mob> type, BlockPos pos, RandomSource random) {
		Mob mob = type.create(level, EntitySpawnReason.NATURAL);
		if (mob == null) {
			return;
		}
		double y = pos.getY() + (BotwCollision.hasGeometry(pos) ? BotwCollision.groundTop(pos) : 0.0F) + 0.02;
		mob.snapTo(new net.minecraft.world.phys.Vec3(pos.getX() + 0.5, y, pos.getZ() + 0.5), random.nextFloat() * 360.0F, 0.0F);
		if (!mob.checkSpawnObstruction(level)) {
			mob.discard();
			return;
		}
		mob.finalizeSpawn(level, level.getCurrentDifficultyAt(pos), EntitySpawnReason.NATURAL, null);
		level.addFreshEntityWithPassengers(mob);
		made++;
	}
}
