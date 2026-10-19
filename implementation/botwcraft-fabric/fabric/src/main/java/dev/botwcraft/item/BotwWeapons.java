package dev.botwcraft.item;

import dev.botwcraft.BotwCraft;
import dev.botwcraft.link.BotwLink;
import dev.botwcraft.link.Proto;
import net.minecraft.server.level.ServerPlayer;
import net.minecraft.world.InteractionHand;
import net.minecraft.world.item.ItemStack;

/**
 * BOTW bridge (report 88, step 7): the weapon in Steve's main hand is Link's equipped one. A weapon of the game's
 * (a sword, a two-handed weapon, a spear) held there is sent to the bridge (the pouch request equip), which gives it
 * to Link and lets the game wear it; its durability is then one number: the game's wear comes back to the stack, and
 * Minecraft's own (blows on Minecraft's mobs, an anvil) goes to the game. Anything else held: none (the bridge's own
 * weapons for Minecraft's tools, as before). BOTW's rule for the off hand: no shield with a two-handed weapon or a bow.
 * Runs on the server thread, for the player who plays the other game, before BotwItemSync.
 */
public final class BotwWeapons {
	private BotwWeapons() {
	}

	/** What was last sent: the hotbar place and the weapon's name ("" none), and the durability. */
	private static String sent = null;
	private static int sentValue = -1;
	/** The equipped pouch item's durability as last seen. */
	private static int lastPouch = -1;
	/** Another stack of the same name was taken in hand: "none" first, then it (the bridge equips by the nearest durability). */
	private static boolean between = false;

	public static void tick(ServerPlayer player) {
		ItemStack hand = player.getMainHandItem();
		String name = BotwItems.nameOf(hand);
		BotwItemInfo.Info info = BotwItemInfo.of(name);
		boolean melee = info != null && info.melee();
		String key = melee ? player.getInventory().getSelectedSlot() + ":" + name : "";
		if (info != null && info.twoHanded() && player.isUsingItem() && player.getUsedItemHand() == InteractionHand.OFF_HAND) {
			player.stopUsingItem(); // no shield with a two-handed weapon or a bow
		}
		if (!key.equals(sent)) {
			boolean sameName = melee && sent != null && sent.endsWith(":" + name);
			if (sameName && !between) {
				if (send("", 0)) {
					between = true;
				}
				return;
			}
			int value = melee ? BotwItems.valueOf(hand) : 0;
			if (send(melee ? name : "", value)) {
				sent = key;
				sentValue = value;
				lastPouch = -1;
				between = false;
			}
			return;
		}
		if (!melee) {
			return;
		}
		BotwLink.Pouch pouch = BotwLink.readPouch();
		BotwLink.PouchItem equipped = null;
		if (pouch != null && pouch.live()) {
			for (BotwLink.PouchItem item : pouch.items()) {
				if (item.equipped() && item.name().equals(name)) {
					equipped = item;
				}
			}
		}
		int value = BotwItems.valueOf(hand);
		if (equipped != null && equipped.value() != lastPouch) {
			lastPouch = equipped.value(); // the game's wear: to the stack
			if (lastPouch > 0 && lastPouch != value) {
				BotwItems.setValue(hand, lastPouch);
			}
			sentValue = lastPouch;
		} else if (value != sentValue && send(name, value)) {
			sentValue = value; // Minecraft's own wear or repair: to the game
		}
	}

	private static boolean send(String name, int value) {
		int serial = BotwLink.pushPouchRequest(Proto.POUCH_EQUIP, value, name);
		if (serial != 0) {
			BotwCraft.LOG.info("[BotwWeapons] Link holds {} ({})", name.isEmpty() ? "nothing of the game's" : name, value);
		}
		return serial != 0;
	}
}
