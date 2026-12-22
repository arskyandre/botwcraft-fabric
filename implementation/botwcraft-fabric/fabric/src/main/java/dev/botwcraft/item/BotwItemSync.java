package dev.botwcraft.item;

import dev.botwcraft.BotwCraft;
import dev.botwcraft.link.BotwLink;
import dev.botwcraft.link.Proto;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;
import net.minecraft.network.chat.Component;
import net.minecraft.server.level.ServerPlayer;
import net.minecraft.world.InteractionHand;
import net.minecraft.world.entity.player.Inventory;
import net.minecraft.world.item.ItemStack;

/**
 * BOTW bridge (report 88, "one item, two views"): the things the player carries are the other game's, counted once.
 *
 * <p>For each thing the game keeps by count (BotwMatches.counted), the game's count B is what the player has: the
 * Minecraft stacks he carries (M) and the rest, which waits in the pouch (B - M; the pouch screen shows it). A change
 * on Minecraft's side (crafted with, placed, dropped, put in a chest, picked up) is asked of the game by its own
 * functions; a change on the game's side (picked up there, sold, cooked) is followed here: what the game gains waits
 * in the pouch, what it loses comes first from the pouch and then from the player's stacks.
 *
 * <p>What the game refuses (its pouch is full) stays Minecraft's only. While another screen than the player's own
 * inventory is open (a crafting table, a chest), Minecraft's side is counted after it closes. The game's side is
 * followed only when its list has not changed for half a second (a save being loaded rebuilds the list), and a load
 * (BotwSaves) starts the count anew. Runs on the server thread, for the player who plays the other game.
 */
public final class BotwItemSync {
	private BotwItemSync() {
	}

	/** The game's count as last agreed, with what was asked of it since. */
	private static final Map<String, Integer> synced = new HashMap<>();
	/** The Minecraft count as last agreed. */
	private static final Map<String, Integer> carried = new HashMap<>();
	/** Carried in Minecraft but refused by the game. */
	private static final Map<String, Integer> mcOnly = new HashMap<>();
	/** The serial of a request in flight, and how many it asked for. */
	private static final Map<String, int[]> pending = new HashMap<>();
	private static boolean based;
	private static int lastHash;
	private static int lastSize;
	private static long stableSince;
	private static long waitsSince;
	private static Map<String, Integer> lastBotw = Map.of();
	/** How long the game's list was when it last refused something: another length may have room. */
	private static int refusedSize;

	/** Count anew (a save of the other game was loaded, and BotwSaves put back what the player carried with it). */
	public static void rebase() {
		based = false;
		BotwArmor.reset();
		BotwPotMenu.forget();
	}

	/** The game's counts of the things kept by count. */
	private static Map<String, Integer> botwCounts(BotwLink.Pouch pouch) {
		Map<String, Integer> out = new HashMap<>();
		for (BotwLink.PouchItem item : pouch.items()) {
			if (BotwMatches.counted(item.type(), item.name())) {
				out.merge(item.name(), Math.max(item.value(), 0), Integer::sum);
			} else if (BotwMatches.single(item.name())) {
				out.merge(item.name(), 1, Integer::sum); // one each: weapons, bows, shields
			}
		}
		return out;
	}

	/** What the player carries of the game's things: his inventory, and in his own inventory screen what the cursor holds and the crafting grid. */
	private static Map<String, Integer> mcCounts(ServerPlayer player) {
		Map<String, Integer> out = new HashMap<>();
		Inventory inventory = player.getInventory();
		for (int slot = 0; slot < inventory.getContainerSize(); slot++) {
			count(out, inventory.getItem(slot));
		}
		if (player.containerMenu == player.inventoryMenu) {
			count(out, player.containerMenu.getCarried());
			var grid = player.inventoryMenu.getCraftSlots();
			for (int slot = 0; slot < grid.getContainerSize(); slot++) {
				count(out, grid.getItem(slot));
			}
		}
		return out;
	}

	private static void count(Map<String, Integer> out, ItemStack stack) {
		String name = BotwMatches.botwName(stack);
		if (name != null) {
			out.merge(name, stack.getCount(), Integer::sum);
		}
	}

	/** The latest pouch, for the pouch screen: the game's counts of the things kept by count. */
	public static Map<String, Integer> lastBotw() {
		return lastBotw;
	}

	public static void tick(ServerPlayer player) {
		BotwLink.Pouch pouch = BotwLink.readPouch();
		if (pouch == null || !pouch.live()) {
			return;
		}
		Map<String, Integer> botw = botwCounts(pouch);
		lastBotw = botw;
		long now = System.currentTimeMillis();
		int hash = botw.hashCode();
		if (hash != lastHash) {
			if (lastSize > 8 && botw.size() < lastSize / 2) {
				based = false; // most of the list went at once: the game is loading a save
			}
			lastHash = hash;
			lastSize = botw.size();
			stableSince = now;
		}
		boolean stable = now - stableSince >= 500;
		boolean otherScreen = player.containerMenu != player.inventoryMenu;
		Map<String, Integer> mc = mcCounts(player);
		if (!based) {
			// what was asked before the load is answered here too, or this would wait for it forever
			pending.values().removeIf(asked -> pouch.done() - asked[0] >= 0);
			if (stable && !otherScreen && pending.isEmpty()) {
				base(botw, mc);
				waitsSince = 0;
			} else if (waitsSince == 0) {
				waitsSince = now;
			} else if (now - waitsSince > 5000) {
				waitsSince = now;
				BotwCraft.LOG.info("[BotwItems] not counted yet: stable {}, another screen {}, open requests {} (the game answered {})", stable, otherScreen,
					pending.keySet(), pouch.done());
			}
			return;
		}
		Set<String> names = new HashSet<>(botw.keySet());
		names.addAll(mc.keySet());
		names.addAll(synced.keySet());
		for (String name : names) {
			int b = botw.getOrDefault(name, 0);
			int[] asked = pending.get(name);
			if (asked != null) {
				if (pouch.done() - asked[0] < 0) {
					continue; // the game has not answered yet
				}
				pending.remove(name);
				int expected = synced.getOrDefault(name, 0);
				if (asked[1] > 0 && b < expected) {
					int refused = Math.min(expected - b, asked[1]);
					mcOnly.merge(name, refused, Integer::sum);
					synced.put(name, expected - refused);
					BotwCraft.LOG.info("[BotwItems] the game refused {} {} (its pouch is full): they stay Minecraft's only", refused, name);
					refusedSize = pouch.items().size();
					if (BotwMatches.single(name) && b == 0) {
						tellRefused(player, name);
					}
				}
			}
			int m = mc.getOrDefault(name, 0);
			int dm = m - carried.getOrDefault(name, 0);
			if (dm != 0 && !otherScreen) {
				int only = mcOnly.getOrDefault(name, 0);
				if (dm < 0 && only > 0) {
					int fromOnly = Math.min(only, -dm);
					mcOnly.put(name, only - fromOnly);
					dm += fromOnly;
				}
				if (dm != 0 && !(dm > 0 && BotwMatches.single(name) ? askSingle(player, pouch, name, dm) : ask(name, dm))) {
					continue; // no room in the request ring: again next time
				}
				carried.put(name, m);
				continue;
			}
			if (!stable) {
				continue;
			}
			int s = synced.getOrDefault(name, 0);
			if (b == s) {
				continue;
			}
			int inGame = m - mcOnly.getOrDefault(name, 0);
			if (b < inGame) {
				if (otherScreen) {
					continue; // after the screen closes
				}
				int taken = BotwMatches.single(name) ? takeSingle(player, pouch, name, inGame - b) : take(player, name, inGame - b);
				carried.put(name, m - taken);
				BotwCraft.LOG.info("[BotwItems] the game has {} {} now: {} taken from the player", b, name, taken);
			} else {
				BotwCraft.LOG.info("[BotwItems] the game has {} {} now ({} before): {} wait in the pouch", b, name, s, b - inGame);
			}
			synced.put(name, b);
		}
		if (stable && !otherScreen && pouch.items().size() != refusedSize) {
			refusedSize = pouch.items().size();
			askHeldAgain(player, pouch);
		}
	}

	/** What the player holds and the game refused is asked for again: its pouch has changed, a shield broke or was sold. */
	private static void askHeldAgain(ServerPlayer player, BotwLink.Pouch pouch) {
		for (InteractionHand hand : InteractionHand.values()) {
			String name = BotwMatches.botwName(player.getItemInHand(hand));
			if (name == null || !BotwMatches.single(name) || BotwMatches.dish(name) || pending.containsKey(name) || mcOnly.getOrDefault(name, 0) <= 0) {
				continue;
			}
			if (askSingle(player, pouch, name, 1)) {
				mcOnly.merge(name, -1, Integer::sum);
			}
		}
	}

	/** A shield Link does not have guards against nothing of the game's, however high Steve holds it: say so. */
	private static void tellRefused(ServerPlayer player, String name) {
		for (InteractionHand hand : InteractionHand.values()) {
			ItemStack stack = player.getItemInHand(hand);
			if (name.equals(BotwMatches.botwName(stack))) {
				player.sendSystemMessage(Component.literal(BotwItemInfo.of(name).shield() ? "Link's shield slots are full: this one won't guard" : "Link's pouch is full: this stays in Minecraft"), true);

				return;
			}
		}
	}

	/** The first count: Minecraft stacks the game does not have yet are given to it; the rest of the game's waits in the pouch. */
	private static void base(Map<String, Integer> botw, Map<String, Integer> mc) {
		synced.clear();
		carried.clear();
		mcOnly.clear();
		synced.putAll(botw);
		for (var e : mc.entrySet()) {
			int b = botw.getOrDefault(e.getKey(), 0);
			carried.put(e.getKey(), e.getValue());
			if (e.getValue() > b) {
				carried.put(e.getKey(), b);
			}
		}
		based = true;
		BotwCraft.LOG.info("[BotwItems] counted anew: {} of the game's things, {} carried in Minecraft", botw.size(), mc.size());
		// What the player carries beyond the game's count is asked of the game on the next ticks (carried was set to the game's count).
	}

	/** Asks the game for a change of dm (more or less); false when it could not be sent. */
	private static boolean ask(String name, int dm) {
		int serial = BotwLink.pushPouchRequest(dm > 0 ? Proto.POUCH_ADD : Proto.POUCH_REMOVE, Math.abs(dm), name);
		if (serial == 0) {
			return false;
		}
		pending.put(name, new int[] { serial, dm });
		synced.merge(name, dm, Integer::sum);
		BotwCraft.LOG.info("[BotwItems] Minecraft {} {} {}: asked the game ({})", dm > 0 ? "gained" : "lost", Math.abs(dm), name, serial);
		return true;
	}

	/**
	 * The player's weapons of that name gained in Minecraft (from a chest, picked up) given to the game, each with its
	 * own durability: those of his stacks no pouch item stands for.
	 */
	private static boolean askSingle(ServerPlayer player, BotwLink.Pouch pouch, String name, int dm) {
		if (BotwMatches.dish(name)) {
			// the game cannot be given a dish with its numbers yet (only its own pot makes one): Minecraft's only
			mcOnly.merge(name, dm, Integer::sum);
			BotwCraft.LOG.info("[BotwItems] Minecraft gained {} {}: a dish stays Minecraft's only", dm, name);
			return true;
		}
		List<ItemStack> spare = match(player, pouch, name).stacks();
		boolean armor = BotwItemInfo.of(name).armor();
		int serial = 0;
		for (int i = 0; i < dm; i++) {
			int value = i < spare.size() ? BotwItems.valueOf(spare.get(i)) : BotwMatches.fresh(name);
			// the request's value: a weapon's durability, or a piece of armour's dye (0: none)
			int s = BotwLink.pushPouchRequest(Proto.POUCH_ADD, armor ? Math.max(value, 0) : Math.max(value, 100), name);
			if (s == 0) {
				break;
			}
			serial = s;
		}
		if (serial == 0) {
			return false;
		}
		pending.put(name, new int[] { serial, dm });
		synced.merge(name, dm, Integer::sum);
		BotwCraft.LOG.info("[BotwItems] Minecraft gained {} {}: asked the game ({})", dm, name, serial);
		return true;
	}

	/** The game lost weapons of that name (one broke, was sold, dropped there): the player's stacks no pouch item stands for go. */
	private static int takeSingle(ServerPlayer player, BotwLink.Pouch pouch, String name, int n) {
		List<ItemStack> spare = match(player, pouch, name).stacks();
		int taken = 0;
		for (ItemStack stack : spare) {
			if (taken < n) {
				stack.shrink(1);
				taken++;
			}
		}
		if (taken < n) {
			taken += take(player, name, n - taken);
		} else if (taken > 0) {
			player.containerMenu.broadcastChanges();
		}
		return taken;
	}

	/** Weapons of one name on both sides that do not stand for each other: pouch items (their values) and the player's stacks. */
	public record Unmatched(List<BotwLink.PouchItem> items, List<ItemStack> stacks) {
	}

	/** Whether the game's counts are agreed (BotwArmor waits for it before it dresses Steve as Link). */
	public static boolean ready() {
		return based;
	}

	/**
	 * Pairs the player's stacks of a weapon, armour or dish with the pouch's items of that name: the stack in his main
	 * hand (the armour slot of its part) with the equipped item, the rest by the nearest durability (a dish: the same
	 * numbers first). What is left on either side is returned.
	 */
	public static Unmatched match(ServerPlayer player, BotwLink.Pouch pouch, String name) {
		List<BotwLink.PouchItem> items = new ArrayList<>();
		if (pouch != null) {
			for (BotwLink.PouchItem item : pouch.items()) {
				if (item.name().equals(name)) {
					items.add(item);
				}
			}
		}
		List<ItemStack> stacks = new ArrayList<>();
		Inventory inventory = player.getInventory();
		for (int slot = 0; slot < inventory.getContainerSize(); slot++) {
			ItemStack stack = inventory.getItem(slot);
			if (name.equals(BotwItems.nameOf(stack))) {
				stacks.add(stack);
			}
		}
		if (player.containerMenu == player.inventoryMenu && name.equals(BotwItems.nameOf(player.containerMenu.getCarried()))) {
			stacks.add(player.containerMenu.getCarried());
		}
		BotwItemInfo.Info info = BotwItemInfo.of(name);
		net.minecraft.world.InteractionHand gear = info != null && (info.bow() || info.shield()) ? BotwGear.handOf(player, info.bow() ? 0 : 1) : null;
		ItemStack hand = info != null && info.armor() ? player.getItemBySlot(BotwArmor.slotOf(info.armorType()))
			: gear != null ? player.getItemInHand(gear) : player.getMainHandItem();
		if (stacks.remove(hand)) {
			BotwLink.PouchItem equipped = items.stream().filter(BotwLink.PouchItem::equipped).findFirst().orElse(null);
			if (equipped != null) {
				items.remove(equipped);
			} else {
				stacks.add(0, hand);
			}
		}
		List<ItemStack> spare = new ArrayList<>();
		for (ItemStack stack : stacks) {
			BotwLink.PouchItem best = null;
			for (BotwLink.PouchItem item : items) {
				if (best == null || BotwMatches.distance(item, stack) < BotwMatches.distance(best, stack)) {
					best = item;
				}
			}
			if (best != null) {
				items.remove(best);
			} else {
				spare.add(stack);
			}
		}
		return new Unmatched(items, spare);
	}

	/** Takes up to n of the game's thing from the player's stacks; how many were taken. */
	private static int take(ServerPlayer player, String name, int n) {
		Inventory inventory = player.getInventory();
		int left = n;
		for (int slot = inventory.getContainerSize() - 1; slot >= 0 && left > 0; slot--) {
			ItemStack stack = inventory.getItem(slot);
			if (name.equals(BotwMatches.botwName(stack))) {
				int k = Math.min(left, stack.getCount());
				stack.shrink(k);
				left -= k;
			}
		}
		if (left < n) {
			player.containerMenu.broadcastChanges();
		}
		return n - left;
	}

	/** How many of the game's thing wait in the pouch (the game has them, the player does not carry them). */
	public static int waiting(String name) {
		return Math.max(0, synced.getOrDefault(name, 0) - (carried.getOrDefault(name, 0) - mcOnly.getOrDefault(name, 0)));
	}

	/** The pouch screen (and /pouch take): n of what waits in the pouch go to the player's inventory; how many went. */
	public static int fromPouch(ServerPlayer player, String name, int n) {
		if (!based) {
			return 0;
		}
		int k = Math.min(n, waiting(name));
		int given = 0;
		if (BotwMatches.single(name)) {
			for (BotwLink.PouchItem item : match(player, BotwLink.readPouch(), name).items()) {
				if (given >= k || !player.getInventory().add(BotwMatches.single(item))) {
					break;
				}
				given++;
			}
			k = 0;
		}
		while (given < k) {
			ItemStack stack = BotwMatches.stack(name, Math.min(k - given, 64));
			int size = stack.getCount();
			if (!player.getInventory().add(stack)) {
				given += size - stack.getCount();
				break;
			}
			given += size;
		}
		if (given > 0) {
			carried.merge(name, given, Integer::sum);
			player.containerMenu.broadcastChanges();
		}
		return given;
	}

	/** The pouch screen's click: up to n of what waits in the pouch leave it for the cursor; how many (the caller makes the stack). */
	public static int outOfPouch(String name, int n) {
		if (!based) {
			return 0;
		}
		int k = Math.min(n, waiting(name));
		carried.merge(name, k, Integer::sum);
		return k;
	}

	/** The pouch screen's shift-click on a stack of the inventory: up to n go back to the pouch; how many (the caller shrinks the stack). */
	public static int intoPouch(String name, int n) {
		if (!based) {
			return 0;
		}
		int k = Math.max(0, Math.min(n, carried.getOrDefault(name, 0) - mcOnly.getOrDefault(name, 0)));
		carried.merge(name, -k, Integer::sum);
		return k;
	}

	/** The pouch screen (and /pouch put): n of the player's stacks of the game's thing go back to wait in the pouch; how many went. */
	public static int toPouch(ServerPlayer player, String name, int n) {
		if (!based) {
			return 0;
		}
		int k = take(player, name, Math.min(n, carried.getOrDefault(name, 0) - mcOnly.getOrDefault(name, 0)));
		carried.merge(name, -k, Integer::sum);
		return k;
	}
}
