package dev.botwcraft.item;

import dev.botwcraft.BotwCraft;
import dev.botwcraft.link.BotwLink;
import dev.botwcraft.link.Proto;
import java.util.Arrays;
import java.util.HashMap;
import java.util.Map;
import net.minecraft.core.component.DataComponents;
import net.minecraft.server.level.ServerPlayer;
import net.minecraft.world.entity.EquipmentSlot;
import net.minecraft.world.entity.player.Inventory;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.Items;

/**
 * BOTW bridge (report 88, step 8): Minecraft's helmet, chestplate and leggings are BOTW's head, body and legs. What
 * Steve wears there is what Link wears: sent to the bridge (the pouch request wear), which equips it in the pouch and
 * has the game make it and put it on Link, so the game's own defence and effects count. Boots stay Minecraft's.
 *
 * <p>Minecraft's own helmets, chestplates and leggings become the game's armour as they come to the player (crafted,
 * found, picked up), with their enchantments: leather, chainmail, copper and gold the Hylian set, iron the Soldier's,
 * diamond the Soldier's with three stars, netherite the Ancient with four. At the start, a part Steve has nothing on
 * gets what Link wears there (one item, two views). Runs on the server thread, for the player who plays the other
 * game, before BotwItemSync.
 */
public final class BotwArmor {
	private BotwArmor() {
	}

	private static final EquipmentSlot[] SLOTS = { EquipmentSlot.HEAD, EquipmentSlot.CHEST, EquipmentSlot.LEGS };
	private static final String[] PARTS = { "Head", "Upper", "Lower" };
	/** Minecraft's armour → the game's set (its actor name without the part). */
	private static final Map<Item, String> CRAFTED = new HashMap<>();
	/** What was last sent for each part (head, upper, lower): the armour's name, "" none; null not yet. */
	private static final String[] sent = new String[3];

	static {
		crafted("Armor_001", Items.LEATHER_HELMET, Items.LEATHER_CHESTPLATE, Items.LEATHER_LEGGINGS);
		crafted("Armor_001", Items.CHAINMAIL_HELMET, Items.CHAINMAIL_CHESTPLATE, Items.CHAINMAIL_LEGGINGS);
		crafted("Armor_001", Items.COPPER_HELMET, Items.COPPER_CHESTPLATE, Items.COPPER_LEGGINGS);
		crafted("Armor_001", Items.GOLDEN_HELMET, Items.GOLDEN_CHESTPLATE, Items.GOLDEN_LEGGINGS);
		crafted("Armor_020", Items.IRON_HELMET, Items.IRON_CHESTPLATE, Items.IRON_LEGGINGS);
		crafted("Armor_097", Items.DIAMOND_HELMET, Items.DIAMOND_CHESTPLATE, Items.DIAMOND_LEGGINGS);
		crafted("Armor_102", Items.NETHERITE_HELMET, Items.NETHERITE_CHESTPLATE, Items.NETHERITE_LEGGINGS);
	}

	private static void crafted(String set, Item head, Item upper, Item lower) {
		CRAFTED.put(head, set + "_Head");
		CRAFTED.put(upper, set + "_Upper");
		CRAFTED.put(lower, set + "_Lower");
	}

	/** Minecraft's slot for the pouch's armour type (4 head, 5 upper, 6 lower). */
	public static EquipmentSlot slotOf(int type) {
		return type == Proto.POUCH_HEAD ? EquipmentSlot.HEAD : type == Proto.POUCH_UPPER ? EquipmentSlot.CHEST : EquipmentSlot.LEGS;
	}

	/** Send everything anew (a save of the other game was loaded: Link wears what that save had). */
	public static void reset() {
		Arrays.fill(sent, null);
	}

	public static void tick(ServerPlayer player) {
		BotwLink.Pouch pouch = BotwLink.readPouch();
		if (pouch == null || !pouch.live()) {
			return;
		}
		convert(player);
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
			if (name.equals(sent[i]) || !name.isEmpty() && !has(pouch, name)) {
				continue; // a piece new to the game: once its pouch has it (BotwItemSync asks for it)
			}
			if (BotwLink.pushPouchRequest(Proto.POUCH_WEAR, type, name) != 0) {
				sent[i] = name;
				BotwCraft.LOG.info("[BotwArmor] Link wears {} ({})", name.isEmpty() ? "nothing of the game's" : name, PARTS[i]);
			}
		}
	}

	private static boolean has(BotwLink.Pouch pouch, String name) {
		for (BotwLink.PouchItem item : pouch.items()) {
			if (item.name().equals(name)) {
				return true;
			}
		}
		return false;
	}

	/** Minecraft's helmets, chestplates and leggings the player has: the game's armour, with their enchantments. */
	private static void convert(ServerPlayer player) {
		Inventory inventory = player.getInventory();
		boolean changed = false;
		for (int slot = 0; slot < inventory.getContainerSize(); slot++) {
			ItemStack stack = inventory.getItem(slot);
			ItemStack made = converted(stack);
			if (made != null) {
				inventory.setItem(slot, made);
				changed = true;
			}
		}
		if (player.containerMenu == player.inventoryMenu) {
			ItemStack made = converted(player.containerMenu.getCarried());
			if (made != null) {
				player.containerMenu.setCarried(made);
				changed = true;
			}
		}
		if (changed) {
			player.containerMenu.broadcastChanges();
		}
	}

	private static ItemStack converted(ItemStack stack) {
		String name = stack.isEmpty() ? null : CRAFTED.get(stack.getItem());
		if (name == null || BotwItemInfo.of(name) == null) {
			return null; // without the game's numbers (no copy of the game read) Minecraft's armour stays
		}
		ItemStack made = BotwItems.armor(name, 0);
		var enchantments = stack.get(DataComponents.ENCHANTMENTS);
		if (enchantments != null && !enchantments.isEmpty()) {
			made.set(DataComponents.ENCHANTMENTS, enchantments);
		}
		var custom = stack.get(DataComponents.CUSTOM_NAME);
		if (custom != null) {
			made.set(DataComponents.CUSTOM_NAME, custom);
		}
		return made;
	}
}
