package dev.botwcraft.item;

import dev.botwcraft.BotwCraft;
import dev.botwcraft.link.BotwLink;
import dev.botwcraft.link.Proto;
import java.util.ArrayList;
import java.util.List;
import net.minecraft.core.BlockPos;
import net.minecraft.server.level.ServerLevel;
import net.minecraft.tags.ItemTags;
import net.minecraft.world.effect.MobEffectInstance;
import net.minecraft.world.effect.MobEffects;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.entity.EquipmentSlot;
import net.minecraft.world.entity.LivingEntity;
import net.minecraft.world.entity.Mob;
import net.minecraft.world.entity.player.Inventory;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.entity.projectile.arrow.AbstractArrow;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.ProjectileWeaponItem;
import net.minecraft.world.level.Level;
import net.minecraft.world.level.block.BaseFireBlock;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.material.Fluids;
import net.minecraft.world.phys.Vec3;

/**
 * BOTW bridge (report 88, steps 12 and 13): the game's arrows on Minecraft's bow. While the bow is drawn the mouse
 * wheel picks the kind (BotwArrowsClient): normal (Minecraft's arrows, the game's NormalArrow), fire, ice, shock, bomb,
 * ancient (the game's arrows, botw_item stacks the player carries; Minecraft's crafted arrows are the game's normal ones). The bow then shoots that kind (PlayerProjectileMixin)
 * and uses one of it, so the game's count goes down too; a kind the player has none of shoots normal arrows. An icon
 * beside the hotbar shows the kind and how many.
 *
 * <p>Where such an arrow lands in Minecraft it does what it does in the game: fire sets alight, ice freezes (and
 * makes ice on water), shock stuns (a mob drops what it holds), bomb explodes (hurting, not breaking blocks), ancient
 * strikes for a great deal. It is used up there. A burning arrow of a Flame bow lights fire where it lands too.
 * On the other game's own world and creatures the game makes the effect (Proto.SWING_ARROW_EFFECT: the bridge makes
 * the actors its rods make where they strike, as its arrow actors do nothing when made alone, route-444/445); a
 * creature of the game's hit by a fire or ancient arrow also burns or takes the blow through its stand-in.
 */
public final class BotwArrows {
	private BotwArrows() {
	}

	/** The kinds in the wheel's order: the game's names. */
	public static final String[] KINDS = { "NormalArrow", "FireArrow", "IceArrow", "ElectricArrow", "BombArrow_A", "AncientArrow" };
	public static final int NORMAL = 0, FIRE = 1, ICE = 2, SHOCK = 3, BOMB = 4, ANCIENT = 5;
	/** The kind picked (the host's: the player who plays the other game; one machine, so client and server see it alike). */
	private static volatile int chosen = NORMAL;

	public static int chosen() {
		return chosen;
	}

	/** Whether the game's arrow rules hold for this player and this weapon (a bow or crossbow). */
	public static boolean active(Player player, ItemStack weapon) {
		return weapon.getItem() instanceof ProjectileWeaponItem && BotwFood.active(player);
	}

	/** How many arrows of a kind the player carries: normal ones are Minecraft's arrows, the others the game's. */
	public static int count(Player player, int kind) {
		Inventory inventory = player.getInventory();
		int n = 0;
		for (int slot = 0; slot < inventory.getContainerSize(); slot++) {
			ItemStack stack = inventory.getItem(slot);
			if (kind == NORMAL ? stack.is(ItemTags.ARROWS) : KINDS[kind].equals(BotwItems.nameOf(stack))) {
				n += stack.getCount();
			}
		}
		return n;
	}

	/** The kinds the player can pick now: normal, and those of the game's he carries. */
	public static List<Integer> available(Player player) {
		List<Integer> out = new ArrayList<>();
		out.add(NORMAL);
		for (int kind = 1; kind < KINDS.length; kind++) {
			if (count(player, kind) > 0) {
				out.add(kind);
			}
		}
		return out;
	}

	/** The wheel: the next (or previous) kind the player has. */
	public static void step(Player player, int direction) {
		List<Integer> kinds = available(player);
		int at = Math.max(0, kinds.indexOf(chosen));
		chosen = kinds.get(Math.floorMod(at + direction, kinds.size()));
	}

	/** Picks a kind (0 normal to 5 ancient; /pouch arrow, for tests). */
	public static void pick(int kind) {
		chosen = Math.clamp(kind, 0, KINDS.length - 1);
	}

	/** The kind shown and shot: the one picked, or normal when none of it is left. */
	public static int current(Player player) {
		int kind = chosen;
		return kind != NORMAL && count(player, kind) == 0 ? NORMAL : kind;
	}

	/** The stack the bow shoots for the picked kind of the game's, or empty for Minecraft's own choice. */
	public static ItemStack projectile(Player player) {
		int kind = current(player);
		if (kind == NORMAL) {
			return ItemStack.EMPTY;
		}
		Inventory inventory = player.getInventory();
		for (int slot = 0; slot < inventory.getContainerSize(); slot++) {
			ItemStack stack = inventory.getItem(slot);
			if (KINDS[kind].equals(BotwItems.nameOf(stack))) {
				return stack;
			}
		}
		return ItemStack.EMPTY;
	}

	/** The kind of an arrow in flight (its pickup stack names it), or NORMAL. */
	public static int kindOf(AbstractArrow arrow) {
		String name = BotwItems.nameOf(arrow.getPickupItemStackOrigin());
		for (int kind = 1; kind < KINDS.length; kind++) {
			if (KINDS[kind].equals(name)) {
				return kind;
			}
		}
		return NORMAL;
	}

	/** A shot of the game's arrow: fire arrows burn in flight, and none of them can be picked up again (used up, as in the game). */
	public static void shot(AbstractArrow arrow) {
		int kind = kindOf(arrow);
		if (kind == NORMAL) {
			return;
		}
		arrow.pickup = AbstractArrow.Pickup.DISALLOWED;
		if (kind == FIRE) {
			arrow.igniteForSeconds(100.0F);
		}
	}

	/**
	 * An arrow of the game's ended on a creature (target) or a place (target null), of the other game's (botw: its
	 * collision or a stand-in) or Minecraft's: its effect there, on the server.
	 * Returns whether the arrow is used up (bomb and ancient always; the others where they land on a block).
	 */
	public static boolean hit(AbstractArrow arrow, Entity target, Vec3 at, boolean botw) {
		int kind = kindOf(arrow);
		if (!(arrow.level() instanceof ServerLevel level)) {
			return false;
		}
		if (kind == NORMAL) {
			// step 13: a Flame bow's burning arrow is a fire arrow where it lands (on a creature Minecraft's Flame already burns)
			if (target == null && arrow.isOnFire() && arrow.getOwner() instanceof Player player && BotwFood.active(player)) {
				light(level, BlockPos.containing(at));
			}
			return false;
		}
		Entity owner = arrow.getOwner();
		if (botw) {
			// the game makes it there (fire, ice, shock, bomb); a stand-in still burns or takes an ancient arrow's blow
			BotwLink.pushEvent(Proto.EV_SWING, 0, (float) at.x, (float) at.y, (float) at.z, 0.0F, Proto.SWING_ARROW_EFFECT | kind << 8, Proto.WEAPON_ARROW);
			if (kind != FIRE && kind != ANCIENT || target == null) {
				BotwCraft.LOG.info("[BotwArrows] {} landed on the other game's {}", KINDS[kind], target != null ? target.getName().getString() : "world");
				return true;
			}
		}
		switch (kind) {
			case FIRE -> {
				if (target != null) {
					target.igniteForSeconds(8.0F);
				} else {
					light(level, BlockPos.containing(at));
				}
			}
			case ICE -> {
				if (target instanceof LivingEntity living) {
					living.setTicksFrozen(living.getTicksRequiredToFreeze() + 200);
					living.addEffect(new MobEffectInstance(MobEffects.SLOWNESS, 100, 3), owner);
					living.clearFire();
				} else {
					freeze(level, BlockPos.containing(at));
				}
			}
			case SHOCK -> {
				if (target instanceof LivingEntity living) {
					living.addEffect(new MobEffectInstance(MobEffects.SLOWNESS, 60, 6), owner);
					living.addEffect(new MobEffectInstance(MobEffects.WEAKNESS, 60, 1), owner);
					if (living instanceof Mob mob && !mob.getMainHandItem().isEmpty()) {
						mob.spawnAtLocation(level, mob.getMainHandItem().copy());
						mob.setItemSlot(EquipmentSlot.MAINHAND, ItemStack.EMPTY);
					}
				}
			}
			case BOMB -> level.explode(arrow, at.x, at.y, at.z, 2.5F, Level.ExplosionInteraction.NONE);
			case ANCIENT -> {
				if (target instanceof LivingEntity living) {
					living.hurtServer(level, level.damageSources().magic(), 60.0F);
				}
			}
			default -> {
			}
		}
		BotwCraft.LOG.info("[BotwArrows] {} landed on {}", KINDS[kind], target != null ? target.getName().getString() : "a block");
		return kind == BOMB || kind == ANCIENT || target == null;
	}

	/** Fire where a fire arrow struck a block: on the air beside it, as a flint and steel would. */
	private static void light(ServerLevel level, BlockPos pos) {
		for (BlockPos place : new BlockPos[] { pos, pos.above() }) {
			if (level.getBlockState(place).isAir() && BaseFireBlock.canBePlacedAt(level, place, net.minecraft.core.Direction.UP)) {
				level.setBlockAndUpdate(place, BaseFireBlock.getState(level, place));
				return;
			}
		}
	}

	/** Ice where an ice arrow struck: still water near it turns to ice, as the game's arrow makes a block of ice on water. */
	private static void freeze(ServerLevel level, BlockPos pos) {
		for (BlockPos place : BlockPos.betweenClosed(pos.offset(-1, -1, -1), pos.offset(1, 1, 1))) {
			if (level.getFluidState(place).is(Fluids.WATER) && level.getFluidState(place).isSource() && level.getBlockState(place).is(Blocks.WATER)) {
				level.setBlockAndUpdate(place, Blocks.ICE.defaultBlockState());
			}
		}
	}

	/** Whether the link to the other game is on (the icon and the wheel only then). */
	public static boolean linked() {
		return BotwLink.active();
	}
}
