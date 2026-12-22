package dev.botwcraft.combat;

import dev.botwcraft.BotwCraft;
import dev.botwcraft.link.Proto;
import dev.botwcraft.link.BotwLink;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.Iterator;
import java.util.List;
import java.util.Map;
import net.fabricmc.fabric.api.event.lifecycle.v1.ServerTickEvents;
import net.fabricmc.fabric.api.object.builder.v1.entity.FabricDefaultAttributeRegistry;
import net.minecraft.core.Registry;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.core.registries.Registries;
import net.minecraft.network.chat.Component;
import net.minecraft.resources.Identifier;
import net.minecraft.resources.ResourceKey;
import net.minecraft.server.MinecraftServer;
import net.minecraft.server.level.ServerLevel;
import net.minecraft.server.level.ServerPlayer;
import net.minecraft.world.damagesource.DamageSource;
import net.minecraft.world.damagesource.DamageSources;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.entity.EntityType;
import net.minecraft.world.entity.LivingEntity;
import net.minecraft.world.entity.MobCategory;
import org.jspecify.annotations.Nullable;

/**
 * Combat between the Minecraft player and BOTW actors, server side.
 *
 * <p>Every BOTW actor near the player gets an invisible {@link BotwActorEntity} at its exact
 * position. Minecraft weapons hit those like any mob; the resulting damage is sent to BOTW, which
 * applies it to the real actor (scaled by level) and makes it fight back. BOTW's hits on the player
 * come back as Minecraft damage from the attacker's stand-in, so armor, shields, knockback, hurt
 * sounds and death all work the Minecraft way.
 */
public final class BotwCombat {
	public static final ResourceKey<EntityType<?>> BOTW_ACTOR_KEY =
		ResourceKey.create(Registries.ENTITY_TYPE, Identifier.fromNamespaceAndPath(BotwCraft.MOD_ID, "botw_actor"));
	public static final EntityType<BotwActorEntity> BOTW_ACTOR = Registry.register(
		BuiltInRegistries.ENTITY_TYPE,
		BOTW_ACTOR_KEY,
		EntityType.Builder.<BotwActorEntity>of(BotwActorEntity::new, MobCategory.MISC)
			.sized(0.6F, 1.8F)
			.noSave()
			.noSummon()
			.noLootTable()
			.clientTrackingRange(10)
			.updateInterval(1)
			.build(BOTW_ACTOR_KEY)
	);

	/** BOTW damage is divided by this for Minecraft (a 15-damage bandit swing = 3 = 1.5 hearts). */
	public static final float BOTW_TO_MC_DAMAGE = 5.0F;

	private static final Map<Integer, BotwActorEntity> PROXIES = new HashMap<>();
	private static final List<BotwLink.Actor> ACTORS = new ArrayList<>();

	private BotwCombat() {
	}

	public static void init() {
		FabricDefaultAttributeRegistry.register(BOTW_ACTOR, LivingEntity.createLivingAttributes());
		ServerTickEvents.END_SERVER_TICK.register(BotwCombat::serverTick);
	}

	public static @Nullable BotwActorEntity proxy(int formId) {
		return PROXIES.get(formId);
	}

	private static void serverTick(MinecraftServer server) {
		List<ServerPlayer> players = server.getPlayerList().getPlayers();
		if (!BotwLink.active() || players.isEmpty()) {
			removeAll();
			return;
		}
		ServerLevel level = players.getFirst().level();
		for (ServerPlayer player : players) {
			pickUpNearby(player);
		}
		if (BotwLink.readActors(ACTORS)) {
			sync(level);
		}
		// Hits land during the tick (melee, sweeps, arrows, fire); send one combined hit per actor.
		for (BotwActorEntity proxy : PROXIES.values()) {
			float[] hit = proxy.takeHit();
			if (hit != null && (hit[0] > 0.0F || hit[3] > 0.0F)) {
				BotwLink.pushEvent(
					Proto.EV_HIT_ACTOR, proxy.formId(), hit[0], hit[1], hit[2], hit[3], Float.floatToRawIntBits(hit[4]), Float.floatToRawIntBits(hit[5])
				);
				BotwCraft.LOG.info("BotwCraft: hit {} for {} (knockback {}, by {})", proxy.getName().getString(), hit[0], hit[3], proxy.lastSource());
			}
		}
	}

	private static void sync(ServerLevel level) {
		Map<Integer, BotwLink.Actor> live = new HashMap<>();
		for (BotwLink.Actor a : ACTORS) {
			if (!a.dead()) {
				live.put(a.formId(), a);
			}
		}
		for (Iterator<Map.Entry<Integer, BotwActorEntity>> it = PROXIES.entrySet().iterator(); it.hasNext(); ) {
			Map.Entry<Integer, BotwActorEntity> e = it.next();
			BotwActorEntity proxy = e.getValue();
			if (!live.containsKey(e.getKey()) || proxy.isRemoved() || proxy.level() != level) {
				proxy.discard();
				it.remove();
			}
		}
		int before = PROXIES.size();
		for (BotwLink.Actor a : live.values()) {
			BotwActorEntity proxy = PROXIES.get(a.formId());
			if (proxy == null) {
				proxy = new BotwActorEntity(BOTW_ACTOR, level);
				proxy.setFormId(a.formId());
				proxy.setSize(a.width(), a.height());
				proxy.setSolid(a.solid());
				proxy.setCook(a.name().startsWith("Item_CookSet"));
				proxy.snapTo(a.x(), a.y(), a.z(), a.yaw(), 0.0F);
				if (!a.name().isEmpty()) {
					proxy.setCustomName(Component.literal(BotwNames.display(a.name()))); // the game's own name: the death message shows it
				}
				if (!level.addFreshEntity(proxy)) {
					continue;
				}
				PROXIES.put(a.formId(), proxy);
				continue;
			}
			proxy.setSize(a.width(), a.height());
			proxy.setSolid(a.solid());
			proxy.setPos(a.x(), a.y(), a.z());
			proxy.setYRot(a.yaw());
			proxy.setYHeadRot(a.yaw());
			stepOnTriggers(level, proxy);
		}
		if (PROXIES.size() != before && (PROXIES.size() % 5 == 0 || PROXIES.size() < 5)) {
			BotwCraft.LOG.info("BotwCraft: {} BOTW actors mirrored as hittable stand-ins", PROXIES.size());
		}
	}

	/**
	 * BOTW's NPCs press pressure plates and trip tripwires. Their stand-ins are placed, not moved
	 * (no physics), so Minecraft never checks what they step into; do it for those blocks here.
	 */
	private static void stepOnTriggers(ServerLevel level, BotwActorEntity proxy) {
		var box = proxy.getBoundingBox().deflate(1.0E-5);
		var from = net.minecraft.core.BlockPos.containing(box.minX, box.minY, box.minZ);
		var to = net.minecraft.core.BlockPos.containing(box.maxX, box.maxY, box.maxZ);
		for (var pos : net.minecraft.core.BlockPos.betweenClosed(from, to)) {
			var state = level.getBlockState(pos);
			if (state.getBlock() instanceof net.minecraft.world.level.block.BasePressurePlateBlock
				|| state.getBlock() instanceof net.minecraft.world.level.block.TripWireBlock) {
				state.entityInside(level, pos, proxy, net.minecraft.world.entity.InsideBlockEffectApplier.NOOP, true);
			}
		}
	}

	/**
	 * Items and stuck arrows on BOTW ground rest on its collision voxels, which on steep or rough
	 * terrain can sit a little off from where the player (on BOTW's exact triangles) stands.
	 * Touch them over a slightly bigger area than vanilla's so walking over them picks them up.
	 * playerTouch applies all of Minecraft's own rules (pickup delay, owner, inventory space).
	 */
	private static void pickUpNearby(ServerPlayer player) {
		if (!player.isAlive() || player.isSpectator()) {
			return;
		}
		for (Entity entity : player.level().getEntities(player, player.getBoundingBox().inflate(1.25, 1.0, 1.25))) {
			if (!entity.isRemoved() && (entity instanceof net.minecraft.world.entity.item.ItemEntity
				|| entity instanceof net.minecraft.world.entity.projectile.arrow.AbstractArrow)) {
				entity.playerTouch(player);
			}
		}
	}

	private static void removeAll() {
		if (PROXIES.isEmpty()) {
			return;
		}
		PROXIES.values().forEach(Entity::discard);
		PROXIES.clear();
	}

	/**
	 * BOTW bridge: what a hit of Minecraft's own does to the player. A witch's potion of harming takes 6, all of the three
	 * hearts Link begins with: it takes half of the player's full health at most, so one alone never kills from full health.
	 * From six hearts on it is Minecraft's own again.
	 */
	public static float fairDamage(ServerPlayer player, DamageSource source, float damage) {
		return source.getEntity() instanceof net.minecraft.world.entity.monster.Witch && source.is(net.minecraft.world.damagesource.DamageTypes.INDIRECT_MAGIC)
			? Math.min(damage, player.getMaxHealth() / 2.0F) : damage;
	}

	/**
	 * BOTW hit the player. Runs on the server thread. {@code kind} is a Proto.HURT_* value and
	 * {@code botwDamage} is what BOTW would have taken off the player's health.
	 */
	/** How long a raised shield of the game's takes to be up in the game too (Link's guard), in ticks. */
	private static final int GUARD_UP_TICKS = 6;

	public static void hurtPlayer(ServerPlayer player, int kind, float botwDamage, int attackerFormId, int flags) {
		if (!player.isAlive() || botwDamage <= 0.0F) {
			return;
		}
		ServerLevel level = player.level();
		BotwActorEntity attacker = PROXIES.get(attackerFormId);
		if (attacker != null && attacker.distanceToSqr(player) > 24.0 * 24.0) {
			attacker = null; // a guest's own NPC with the same form id as one of the host's
		}
		DamageSources sources = level.damageSources();
		DamageSource source = switch (kind) {
			case Proto.HURT_MELEE -> attacker != null ? sources.mobAttack(attacker) : sources.generic();
			case Proto.HURT_PROJECTILE -> attacker != null ? sources.mobProjectile(attacker, attacker) : sources.generic();
			case Proto.HURT_THROWN -> attacker != null ? sources.thrown(attacker, attacker) : sources.generic(); // "was pummeled by"
			case Proto.HURT_MAGIC -> attacker != null ? sources.indirectMagic(attacker, attacker) : sources.magic();
			case Proto.HURT_FIRE -> sources.inFire(); // BOTW bridge: armour, fire protection and fire resistance apply as to Minecraft's own fire
			default -> sources.generic();
		};
		float damage = botwDamage / BOTW_TO_MC_DAMAGE;
		if (dev.botwcraft.item.BotwGear.guarding(player) && player.getTicksUsingItem() >= GUARD_UP_TICKS) {
			// Report 88, step 13: Link guarded with the game's shield, and the game still let this hit through (from
			// behind, too strong, a guard break): Minecraft's shield does not take it away again. In the raise's first
			// moments Link's shield is not up in the game yet (route-472: hits 0.1 s after a raise): Minecraft's blocks.
			player.stopUsingItem();
		}
		float healthBefore = player.getHealth();
		boolean blocking = player.isBlocking();
		boolean hurt = player.hurtServer(level, source, damage);
		trainDefence(player, damage, blocking && player.getHealth() >= healthBefore - 1.0E-3F);
		BotwCraft.LOG.info("BotwCraft: BOTW hit the player for {} ({} Minecraft): health {} -> {}{}{}, by {}", botwDamage, damage, healthBefore, player.getHealth(),
			hurt ? "" : " (blocked/immune)", kind == Proto.HURT_FIRE ? " [fire]" : "", attacker != null ? attacker.getName().getString() : "no known attacker (form " + attackerFormId + ")");
		if (hurt && attacker != null && (flags & Proto.HURT_POWER_ATTACK) != 0 && !player.isBlocking()) {
			// Power attacks shove harder, like a sprint hit does in Minecraft.
			player.knockback(0.5, attacker.getX() - player.getX(), attacker.getZ() - player.getZ(), source, damage);
		}
	}

	/**
	 * BOTW skills for taking a hit: Block when the shield caught it, otherwise Light or Heavy
	 * Armor by what the player mostly wears (leather, chainmail, gold, copper and turtle count as
	 * light; iron, diamond and netherite as heavy). Only the host's own BOTW is told.
	 */
	private static void trainDefence(ServerPlayer player, float damage, boolean blocked) {
		if (!dev.botwcraft.net.BotwNet.isHost(player) || damage <= 0.0F) {
			return;
		}
		if (blocked) {
			BotwLink.pushEvent(Proto.EV_SKILL_USE, Proto.SKILL_BLOCK, damage, 0.0F, 0.0F, 0.0F, 0);
			return;
		}
		int light = 0, heavy = 0;
		for (var slot : new net.minecraft.world.entity.EquipmentSlot[] { net.minecraft.world.entity.EquipmentSlot.HEAD, net.minecraft.world.entity.EquipmentSlot.CHEST,
			net.minecraft.world.entity.EquipmentSlot.LEGS, net.minecraft.world.entity.EquipmentSlot.FEET }) {
			var stack = player.getItemBySlot(slot);
			if (stack.isEmpty()) {
				continue;
			}
			String path = net.minecraft.core.registries.BuiltInRegistries.ITEM.getKey(stack.getItem()).getPath();
			if (path.startsWith("iron_") || path.startsWith("diamond_") || path.startsWith("netherite_")) {
				heavy++;
			} else {
				light++;
			}
		}
		if (light + heavy > 0) {
			BotwLink.pushEvent(Proto.EV_SKILL_USE, heavy > light ? Proto.SKILL_HEAVY_ARMOR : Proto.SKILL_LIGHT_ARMOR, damage * (light + heavy) / 4.0F, 0.0F, 0.0F,
				0.0F, 0);
		}
	}

	/** Form id of the BOTW actor behind a damage source, or 0. */
	public static int attackerFormId(DamageSource source) {
		return source.getEntity() instanceof BotwActorEntity proxy ? proxy.formId() : 0;
	}

	/** What killed a player, for the other game (Proto.DEATH_*). The kind of harm before who did it. */
	public static int deathCause(DamageSource source) {
		if (source.is(net.minecraft.tags.DamageTypeTags.IS_FALL)) {
			return Proto.DEATH_FALL;
		}
		if (source.is(net.minecraft.tags.DamageTypeTags.IS_FIRE)) {
			return Proto.DEATH_FIRE;
		}
		if (source.is(net.minecraft.tags.DamageTypeTags.IS_DROWNING)) {
			return Proto.DEATH_DROWN;
		}
		if (source.is(net.minecraft.tags.DamageTypeTags.IS_FREEZING)) {
			return Proto.DEATH_FREEZE;
		}
		if (source.is(net.minecraft.tags.DamageTypeTags.IS_LIGHTNING)) {
			return Proto.DEATH_LIGHTNING;
		}
		if (source.is(net.minecraft.tags.DamageTypeTags.IS_EXPLOSION)) {
			return Proto.DEATH_EXPLOSION;
		}
		if (source.is(net.minecraft.world.damagesource.DamageTypes.FELL_OUT_OF_WORLD)) {
			return Proto.DEATH_VOID;
		}
		if (source.is(net.minecraft.world.damagesource.DamageTypes.STARVE)) {
			return Proto.DEATH_STARVE;
		}
		if (source.is(net.minecraft.world.damagesource.DamageTypes.IN_WALL)) {
			return Proto.DEATH_IN_WALL;
		}
		if (source.is(net.minecraft.tags.DamageTypeTags.IS_PROJECTILE)) {
			return Proto.DEATH_PROJECTILE;
		}
		return source.getEntity() != null ? Proto.DEATH_ATTACK : Proto.DEATH_OTHER;
	}
}
