package dev.botwcraft.item;

import dev.botwcraft.link.BotwLink;
import dev.botwcraft.net.BotwNet;
import net.minecraft.server.level.ServerPlayer;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.food.FoodProperties;
import net.minecraft.world.item.ItemStack;

/**
 * BOTW bridge (report 88, step 10): BOTW's rules for food, for the player who plays the other game while it is on the
 * other end. No hunger: the food bar stays full and is not shown, and nothing heals by itself (Minecraft's healing from
 * a full food bar is gone; effects such as Regeneration still heal). Food can always be eaten and heals hearts: the
 * game's own amount for the game's things (an apple half a heart, a seared steak a heart and a half), and for
 * Minecraft's own food its nutrition in half hearts.
 */
public final class BotwFood {
	private BotwFood() {
	}

	/** Whether BOTW's food rules hold for this player (on the server, or this machine's own client). */
	public static boolean active(Player player) {
		if (!BotwLink.active()) {
			return false;
		}
		return player instanceof ServerPlayer server ? BotwNet.isHost(server) : player.level().isClientSide();
	}

	/** Minecraft health points the food heals. */
	public static float heals(ItemStack stack, FoodProperties food) {
		BotwItemInfo.Info info = BotwItemInfo.of(BotwMatches.botwName(stack));
		return info != null && info.food() ? info.heal() / 2.0F : food.nutrition();
	}

	/** Eaten: hearts instead of food. */
	public static void eat(Player player, ItemStack stack, FoodProperties food) {
		if (!player.level().isClientSide()) {
			player.heal(heals(stack, food));
		}
	}
}
