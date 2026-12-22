package dev.botwcraft.item;

import java.util.HashMap;
import java.util.Map;
import net.minecraft.core.component.DataComponents;
import net.minecraft.server.level.ServerPlayer;
import net.minecraft.world.entity.player.Inventory;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.Items;

/**
 * BOTW bridge (report 88, steps 8 and 9): Minecraft's swords, helmets, chestplates and leggings become low-tier things
 * of the game as they reach the player (crafted, found, picked up), with their enchantments, name and wear.
 *
 * <p>Swords: wooden the Tree Branch, stone, copper and gold the Traveler's Sword, iron the Soldier's Broadsword, diamond
 * the Knight's Broadsword. Armour (weak, made stronger by the Great Fairies as in the game; design of 2026-10-20):
 * leather, chainmail, copper and gold the Hylian set (3 a piece), iron the Soldier's (4), diamond the Soldier's with one
 * star (7), netherite the Ancient with one star (7: with none it would be 4, less than the diamond it is made from).
 * A bow becomes the Traveler's Bow and a shield the Wooden Shield (step 13; a shield's banner is lost).
 * Tools stay Minecraft's (design of 2026-10-20), and so do netherite swords, crossbows and boots. Without the game's numbers (no copy of the game read) nothing changes.
 */
public final class BotwCrafted {
	private BotwCrafted() {
	}

	private static final Map<Item, String> TABLE = new HashMap<>();

	static {
		TABLE.put(Items.WOODEN_SWORD, "Weapon_Sword_044");
		TABLE.put(Items.STONE_SWORD, "Weapon_Sword_001");
		TABLE.put(Items.COPPER_SWORD, "Weapon_Sword_001");
		TABLE.put(Items.GOLDEN_SWORD, "Weapon_Sword_001");
		TABLE.put(Items.IRON_SWORD, "Weapon_Sword_002");
		TABLE.put(Items.DIAMOND_SWORD, "Weapon_Sword_003");
		TABLE.put(Items.BOW, "Weapon_Bow_001"); // step 13: the Traveler's Bow
		TABLE.put(Items.SHIELD, "Weapon_Shield_001"); // the Wooden Shield
		armor("Armor_001", Items.LEATHER_HELMET, Items.LEATHER_CHESTPLATE, Items.LEATHER_LEGGINGS);
		armor("Armor_001", Items.CHAINMAIL_HELMET, Items.CHAINMAIL_CHESTPLATE, Items.CHAINMAIL_LEGGINGS);
		armor("Armor_001", Items.COPPER_HELMET, Items.COPPER_CHESTPLATE, Items.COPPER_LEGGINGS);
		armor("Armor_001", Items.GOLDEN_HELMET, Items.GOLDEN_CHESTPLATE, Items.GOLDEN_LEGGINGS);
		armor("Armor_020", Items.IRON_HELMET, Items.IRON_CHESTPLATE, Items.IRON_LEGGINGS);
		armor("Armor_095", Items.DIAMOND_HELMET, Items.DIAMOND_CHESTPLATE, Items.DIAMOND_LEGGINGS);
		armor("Armor_099", Items.NETHERITE_HELMET, Items.NETHERITE_CHESTPLATE, Items.NETHERITE_LEGGINGS);
	}

	private static void armor(String set, Item head, Item upper, Item lower) {
		TABLE.put(head, set + "_Head");
		TABLE.put(upper, set + "_Upper");
		TABLE.put(lower, set + "_Lower");
	}

	/** Every such Minecraft thing the player has (and holds on the cursor in his inventory screen): the game's. */
	public static void convert(ServerPlayer player) {
		Inventory inventory = player.getInventory();
		boolean changed = false;
		for (int slot = 0; slot < inventory.getContainerSize(); slot++) {
			ItemStack made = converted(inventory.getItem(slot));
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

	/** The game's thing a Minecraft stack becomes, or null when it stays. */
	static ItemStack converted(ItemStack stack) {
		String name = stack.isEmpty() ? null : TABLE.get(stack.getItem());
		BotwItemInfo.Info info = BotwItemInfo.of(name);
		if (info == null) {
			return null;
		}
		ItemStack made;
		if (info.armor()) {
			made = BotwItems.armor(name, 0);
		} else {
			// its wear kept: the same share of the game's durability (a hundred a point)
			int max = stack.getMaxDamage();
			double left = max > 0 ? (max - stack.getDamageValue()) / (double) max : 1;
			made = BotwItems.weapon(name, Math.max(100, (int) Math.round(info.life() * 100 * left)));
		}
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
