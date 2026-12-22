package dev.botwcraft.item;

import dev.botwcraft.BotwCraft;
import dev.botwcraft.link.BotwLink;
import dev.botwcraft.link.Proto;
import java.util.Arrays;
import net.minecraft.server.level.ServerPlayer;
import net.minecraft.core.component.DataComponents;
import net.minecraft.world.entity.EquipmentSlot;
import net.minecraft.world.item.ItemStack;

/**
 * BOTW bridge (report 88, step 8): Minecraft's helmet, chestplate and leggings are BOTW's head, body and legs. What
 * Steve wears there is what Link wears: sent to the bridge (the pouch request wear), which equips it in the pouch and
 * has the game make it and put it on Link, so the game's own defence and effects count. Boots stay Minecraft's.
 * What is changed in the game's own menu, Steve changes as well.
 *
 * <p>Minecraft's own helmets, chestplates and leggings become the game's armour (BotwCrafted). At the start, a part
 * Steve has nothing on gets what Link wears there (one item, two views). Runs on the server thread, for the player who
 * plays the other game, before BotwItemSync.
 */
public final class BotwArmor {
	private BotwArmor() {
	}

	private static final EquipmentSlot[] SLOTS = { EquipmentSlot.HEAD, EquipmentSlot.CHEST, EquipmentSlot.LEGS };
	private static final String[] PARTS = { "Head", "Upper", "Lower" };
	/** What was last sent for each part (head, upper, lower): the armour's name, "" none; null not yet. */
	private static final String[] sent = new String[3];
	/** Whether Link was seen in what was last sent, and for how many ticks since then he wears another piece. */
	private static final boolean[] worn = new boolean[3];
	private static final int[] other = new int[3];
	private static final int CHANGED_TICKS = 5;

	/** Minecraft's slot for the pouch's armour type (4 head, 5 upper, 6 lower). */
	public static EquipmentSlot slotOf(int type) {
		return type == Proto.POUCH_HEAD ? EquipmentSlot.HEAD : type == Proto.POUCH_UPPER ? EquipmentSlot.CHEST : EquipmentSlot.LEGS;
	}

	/** Send everything anew (a save of the other game was loaded: Link wears what that save had). */
	public static void reset() {
		Arrays.fill(sent, null);
		Arrays.fill(worn, false);
	}

	public static void tick(ServerPlayer player) {
		BotwLink.Pouch pouch = BotwLink.readPouch();
		if (pouch == null || !pouch.live()) {
			return;
		}
		for (int i = 0; i < SLOTS.length; i++) {
			int type = Proto.POUCH_HEAD + i;
			String name = BotwItems.nameOf(player.getItemBySlot(SLOTS[i]));
			BotwItemInfo.Info info = BotwItemInfo.of(name);
			if (info == null || info.armorType() != type) {
				name = "";
			}
			if (sent[i] == null && name.isEmpty()) {
				BotwLink.PouchItem on = null;
				for (BotwLink.PouchItem item : pouch.items()) {
					BotwItemInfo.Info its = BotwItemInfo.of(item.name());
					if (item.equipped() && item.type() == type && its != null && its.armor()) {
						on = item;
					}
				}
				if (on != null) {
					if (!BotwItemSync.ready()) {
						continue; // the counts first
					}
					if (BotwItemSync.outOfPouch(on.name(), 1) == 1) {
						player.setItemSlot(SLOTS[i], BotwItems.armor(on.name(), on.value()));
						sent[i] = on.name();
						BotwCraft.LOG.info("[BotwArmor] Steve wears Link's {} ({})", on.name(), PARTS[i]);
						continue;
					}
				}
			}
			if (!name.isEmpty() && name.equals(sent[i]) && !has(pouch, name) && upgraded(player, pouch, i, name)) {
				continue;
			}
			if (name.equals(sent[i]) && changedInGame(player, pouch, i, name)) {
				continue;
			}
			if (name.equals(sent[i]) || !name.isEmpty() && !has(pouch, name)) {
				continue; // a piece new to the game: once its pouch has it (BotwItemSync asks for it)
			}
			if (BotwLink.pushPouchRequest(Proto.POUCH_WEAR, type, name) != 0) {
				sent[i] = name;
				worn[i] = false;
				BotwCraft.LOG.info("[BotwArmor] Link wears {} ({})", name.isEmpty() ? "nothing of the game's" : name, PARTS[i]);
			}
		}
	}

	/**
	 * A Great Fairy made the piece Steve wears better: the game renamed it in the pouch to its next rank (ActorInfo's
	 * armorNextRankName), still worn by Link. Steve's piece becomes that one, with its enchantments and name kept.
	 */
	private static boolean upgraded(ServerPlayer player, BotwLink.Pouch pouch, int part, String worn) {
		String next = worn;
		for (int rank = 0; rank < 4; rank++) {
			BotwItemInfo.Info info = BotwItemInfo.of(next);
			next = info == null ? "" : info.next();
			if (next.isEmpty()) {
				return false;
			}
			for (BotwLink.PouchItem item : pouch.items()) {
				if (item.name().equals(next) && item.equipped() && item.type() == Proto.POUCH_HEAD + part) {
					ItemStack old = player.getItemBySlot(SLOTS[part]);
					ItemStack better = BotwItems.armor(next, item.value());
					better.set(DataComponents.ENCHANTMENTS, old.get(DataComponents.ENCHANTMENTS));
					better.set(DataComponents.CUSTOM_NAME, old.get(DataComponents.CUSTOM_NAME));
					better.set(DataComponents.TRIM, old.get(DataComponents.TRIM));
					player.setItemSlot(SLOTS[part], better);
					sent[part] = next;
					BotwCraft.LOG.info("[BotwArmor] {} was made better: Steve wears {} ({})", worn, next, PARTS[part]);
					return true;
				}
			}
		}
		return false;
	}

	/**
	 * Link's clothes were changed in the game's own menu: Steve changes too. Only after Link was seen in what Steve wears,
	 * so that a piece still on its way to him is not taken for a change.
	 */
	private static boolean changedInGame(ServerPlayer player, BotwLink.Pouch pouch, int part, String name) {
		BotwLink.PouchItem on = null;
		for (BotwLink.PouchItem item : pouch.items()) {
			if (item.equipped() && item.type() == Proto.POUCH_HEAD + part) {
				on = item;
			}
		}
		String now = on == null ? "" : on.name();
		if (now.equals(name)) {
			worn[part] = true;
			other[part] = 0;
			return false;
		}
		if (!worn[part] || !name.isEmpty() && !has(pouch, name) || ++other[part] < CHANGED_TICKS) {
			return false;
		}
		worn[part] = false;
		other[part] = 0;
		ItemStack piece = ItemStack.EMPTY;
		if (on != null) {
			var inventory = player.getInventory();
			for (int slot = 0; slot < inventory.getContainerSize() && piece.isEmpty(); slot++) {
				if (now.equals(BotwItems.nameOf(inventory.getItem(slot)))) {
					piece = inventory.removeItemNoUpdate(slot); // Steve carries it already
				}
			}
			if (piece.isEmpty()) {
				if (BotwItemSync.outOfPouch(now, 1) != 1) {
					return false;
				}
				piece = BotwItems.armor(now, on.value());
			}
		}
		ItemStack old = player.getItemBySlot(SLOTS[part]);
		player.setItemSlot(SLOTS[part], piece);
		if (!old.isEmpty()) {
			boolean plain = !old.isEnchanted() && !old.has(DataComponents.CUSTOM_NAME) && !old.has(DataComponents.TRIM);
			if (name.isEmpty() || !plain || BotwItemSync.intoPouch(name, 1) != 1) {
				if (!player.getInventory().add(old)) {
					player.drop(old, false, net.minecraft.util.Prediction.SERVER_ONLY);
				}
			}
		}
		sent[part] = now;
		worn[part] = true;
		BotwCraft.LOG.info("[BotwArmor] changed in the game: Steve wears {} ({})", now.isEmpty() ? "nothing of the game's" : now, PARTS[part]);
		return true;
	}

	private static boolean has(BotwLink.Pouch pouch, String name) {
		for (BotwLink.PouchItem item : pouch.items()) {
			if (item.name().equals(name)) {
				return true;
			}
		}
		return false;
	}
}
