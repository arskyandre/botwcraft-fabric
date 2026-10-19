package dev.botwcraft.item;

import dev.botwcraft.BotwCraft;
import dev.botwcraft.link.BotwLink;
import dev.botwcraft.link.Proto;
import net.minecraft.server.level.ServerPlayer;
import net.minecraft.world.InteractionHand;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.item.ItemStack;

/**
 * BOTW bridge (report 88, step 13): the bow and the shield of the game's that Steve holds are Link's (the pouch request
 * gear), as the weapon in his main hand is (BotwWeapons). A bow in either hand (the main hand first), a shield in either
 * hand (the off hand first). Their durability is one number: the game's wear (a guard, a parry) comes back to the stack,
 * Minecraft's (an arrow shot, a Minecraft mob's blow on the raised shield) goes to the game. Runs on the server thread,
 * for the player who plays the other game, after BotwWeapons.
 */
public final class BotwGear {
	private BotwGear() {
	}

	/** Per kind (0 bow, 1 shield): what was last sent (the hand and the name, "" none), its durability, the pouch's as last seen. */
	private static final String[] sent = new String[2];
	private static final int[] sentValue = { -1, -1 }, lastPouch = { -1, -1 };
	private static final boolean[] between = new boolean[2];
	/** When it was last asked again (the game had not equipped it: it was not in the pouch yet, a stack just made). */
	private static final long[] askedAt = new long[2];
	/** When another one was last sent: the game's values right after are not wear (route-472: a bow took another's life). */
	private static final long[] sentAt = new long[2];

	/** The hand holding a bow (kind 0) or a shield (kind 1) of the game's, or null. */
	public static InteractionHand handOf(Player player, int kind) {
		InteractionHand[] order = kind == 0 ? new InteractionHand[] { InteractionHand.MAIN_HAND, InteractionHand.OFF_HAND }
			: new InteractionHand[] { InteractionHand.OFF_HAND, InteractionHand.MAIN_HAND };
		for (InteractionHand hand : order) {
			BotwItemInfo.Info info = BotwItemInfo.of(BotwItems.nameOf(player.getItemInHand(hand)));
			if (info != null && (kind == 0 ? info.bow() : info.shield())) {
				return hand;
			}
		}
		return null;
	}

	/** Steve raises a shield of the game's (Link guards: Proto.MC_GUARD). */
	public static boolean guarding(Player player) {
		InteractionHand hand = handOf(player, 1);
		return hand != null && player.isUsingItem() && player.getUsedItemHand() == hand;
	}

	public static void tick(ServerPlayer player) {
		for (int kind = 0; kind < 2; kind++) {
			tick(player, kind);
		}
	}

	private static void tick(ServerPlayer player, int kind) {
		InteractionHand hand = handOf(player, kind);
		ItemStack stack = hand != null ? player.getItemInHand(hand) : ItemStack.EMPTY;
		String name = hand != null ? BotwItems.nameOf(stack) : "";
		String key = hand != null ? (hand == InteractionHand.MAIN_HAND ? player.getInventory().getSelectedSlot() : "off") + ":" + name : "";
		if (!key.equals(sent[kind])) {
			boolean sameName = hand != null && sent[kind] != null && sent[kind].endsWith(":" + name);
			if (sameName && !between[kind]) {
				if (send(kind, "", 0)) {
					between[kind] = true; // another stack of the same name: none first, then it (the bridge equips by the nearest durability)
				}
				return;
			}
			int value = hand != null ? BotwItems.valueOf(stack) : 0;
			if (send(kind, name, value)) {
				sent[kind] = key;
				sentValue[kind] = value;
				lastPouch[kind] = -1;
				between[kind] = false;
			}
			return;
		}
		if (hand == null) {
			return;
		}
		BotwLink.Pouch pouch = BotwLink.readPouch();
		BotwLink.PouchItem equipped = null;
		boolean there = false;
		if (pouch != null && pouch.live()) {
			for (BotwLink.PouchItem item : pouch.items()) {
				there |= item.name().equals(name);
				if (item.equipped() && item.name().equals(name)) {
					equipped = item;
				}
			}
		}
		int value = BotwItems.valueOf(stack);
		long now = System.currentTimeMillis();
		if (equipped == null && there && now - askedAt[kind] > 1000) {
			askedAt[kind] = now; // the bridge refused it before the pouch had it: ask again
			send(kind, name, value);
			return;
		}
		if (now - sentAt[kind] < 1500) {
			return;
		}
		if (equipped != null && equipped.value() != lastPouch[kind]) {
			lastPouch[kind] = equipped.value(); // the game's wear: to the stack
			if (lastPouch[kind] > 0 && lastPouch[kind] != value) {
				BotwItems.setValue(stack, lastPouch[kind]);
				BotwCraft.LOG.info("[BotwGear] the game wore Link's {}: {} -> {}", name, value, lastPouch[kind]);
			}
			sentValue[kind] = lastPouch[kind];
		} else if (value != sentValue[kind] && send(kind, name, value)) {
			sentValue[kind] = value; // Minecraft's own wear or repair: to the game
		}
	}

	private static boolean send(int kind, String name, int value) {
		int serial = BotwLink.pushPouchRequest(Proto.POUCH_GEAR, name.isEmpty() ? (kind == 0 ? Proto.POUCH_BOW : Proto.POUCH_SHIELD) : value, name);
		if (serial != 0) {
			sentAt[kind] = System.currentTimeMillis();
			BotwCraft.LOG.info("[BotwGear] Link's {}: {} ({})", kind == 0 ? "bow" : "shield", name.isEmpty() ? "none" : name, value);
		}
		return serial != 0;
	}
}
