package dev.botwcraft.item;

import dev.botwcraft.BotwCraft;
import dev.botwcraft.link.BotwLink;
import dev.botwcraft.link.Proto;
import dev.botwcraft.net.BotwNet;
import java.util.Set;
import net.minecraft.server.level.ServerPlayer;
import net.minecraft.world.effect.MobEffectInstance;
import net.minecraft.world.effect.MobEffects;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.food.FoodProperties;
import net.minecraft.world.item.ItemStack;

/**
 * BOTW bridge (report 88, step 10): BOTW's rules for food, for the player who plays the other game while it is on the
 * other end. No hunger: the food bar stays full and is not shown, and nothing heals by itself (Minecraft's healing from
 * a full food bar is gone; effects such as Regeneration still heal). Food can always be eaten and heals hearts: the
 * game's own amount for the game's things (an apple half a heart, a seared steak a heart and a half), and for
 * Minecraft's own food its nutrition in half hearts.
 *
 * <p>Step 11: a dish heals what its own numbers say, and its effect goes to both: Link gets it from the bridge (the
 * game's effects it can give: spawn.h), Steve the nearest Minecraft effect (mirror, also for what Link eats there).
 */
public final class BotwFood {
	private BotwFood() {
	}

	/** The game's effects the bridge gives Link (CookEffectId): heat, cold and shock resistance, attack, defence, stealth, speed, flame guard. */
	private static final Set<Integer> LINK_EFFECTS = Set.of(4, 5, 6, 10, 11, 12, 13, 16);

	/** What Steve has from the last thing eaten: the game knows one such effect at a time, so the next one ends it. */
	private record Mirrored(net.minecraft.core.Holder<net.minecraft.world.effect.MobEffect> kind, int amplifier) {
	}

	private static final java.util.Map<java.util.UUID, Mirrored> LAST = new java.util.HashMap<>();

	/** Whether BOTW's food rules hold for this player (on the server, or this machine's own client). */
	public static boolean active(Player player) {
		if (!BotwLink.active()) {
			return false;
		}
		return player instanceof ServerPlayer server ? BotwNet.isHost(server) : player.level().isClientSide();
	}

	/** Minecraft health points the food heals. */
	public static float heals(ItemStack stack, FoodProperties food) {
		BotwItems.Dish dish = stack.get(BotwItems.BOTW_DISH);
		if (dish != null) {
			return dish.heal() / 2.0F;
		}
		BotwItemInfo.Info info = BotwItemInfo.of(BotwMatches.botwName(stack));
		return info != null && info.food() ? info.heal() / 2.0F : food.nutrition();
	}

	/** Eaten: hearts instead of food, and a dish's effect. */
	public static void eat(Player player, ItemStack stack, FoodProperties food) {
		if (player.level().isClientSide()) {
			return;
		}
		player.heal(heals(stack, food));
		BotwItems.Dish dish = stack.get(BotwItems.BOTW_DISH);
		if (dish != null && dish.effect() > 0 && dish.level() > 0 && player instanceof ServerPlayer server) {
			if (LINK_EFFECTS.contains(dish.effect()) && dish.seconds() > 0) {
				int value = dish.effect() | Math.min(dish.level(), 255) << 8 | Math.min(dish.seconds(), 0x7FFF) << 16;
				int serial = BotwLink.pushPouchRequest(Proto.POUCH_EFFECT, value, "");
				BotwCraft.LOG.info("[BotwFood] {} eaten: Link gets {} level {} for {} s ({})", BotwMatches.botwName(stack),
					BotwItems.Dish.effectName(dish.effect()), dish.level(), dish.seconds(), serial != 0 ? "asked" : "not sent");
			}
			mirror(server, dish.effect(), dish.level(), dish.seconds());
		}
	}

	/**
	 * A thing eaten with an effect (Steve's dish, or what Link ate in the game): its Minecraft match on Steve. The game's
	 * effect ids (CookEffectId): 2 LifeMaxUp (yellow hearts: level is their amount in quarter hearts), 10 AttackUp,
	 * 11 DefenseUp, 13 AllSpeed, 16 Fireproof. The others have no match in Minecraft and stay the game's own.
	 * Server thread.
	 */
	public static void mirror(ServerPlayer player, int id, int level, int seconds) {
		if (player == null || !player.isAlive() || level <= 0) {
			return;
		}
		int ticks = seconds > 0 ? seconds * 20 : MobEffectInstance.INFINITE_DURATION;
		String what;
		if (id == 2) {
			// Yellow hearts: Minecraft's absorption, of the same amount (a quarter heart is half a health point).
			float extra = level * 0.5F;
			int amplifier = Math.max(0, (int) Math.ceil(extra / 4.0F) - 1);
			player.addEffect(new MobEffectInstance(MobEffects.ABSORPTION, MobEffectInstance.INFINITE_DURATION, amplifier));
			player.setAbsorptionAmount(extra);
			what = "absorption " + extra;
		} else {
			var kind = switch (id) {
				case 10 -> MobEffects.STRENGTH;
				case 11 -> MobEffects.RESISTANCE;
				case 13 -> MobEffects.SPEED;
				case 16 -> MobEffects.FIRE_RESISTANCE;
				default -> null;
			};
			Mirrored last = LAST.remove(player.getUUID());
			if (last != null && last.kind() != kind) {
				var has = player.getEffect(last.kind());
				if (has != null && has.getAmplifier() == last.amplifier()) { // else a stronger potion of Minecraft's: it stays
					player.removeEffect(last.kind());
					BotwCraft.LOG.info("BotwCraft: the game's effect {} ends {}", id, last.kind().getRegisteredName());
				}
			}
			if (kind == null) {
				return;
			}
			LAST.put(player.getUUID(), new Mirrored(kind, Math.min(level, 4) - 1));
			player.addEffect(new MobEffectInstance(kind, ticks, Math.min(level, 4) - 1));
			what = kind.getRegisteredName() + " " + level;
		}
		BotwCraft.LOG.info("BotwCraft: the game's effect {} level {} for {} s: {}", id, level, seconds, what);
	}
}
