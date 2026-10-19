package dev.botwcraft.item;

import dev.botwcraft.link.BotwLink;
import dev.botwcraft.link.Proto;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import net.minecraft.tags.ItemTags;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.Items;

/**
 * BOTW bridge (report 88): which things of the other game are a Minecraft item. One for one: a Minecraft stack of a
 * match is that many of the game's thing. Several Minecraft items can be one thing of the game (every log is its
 * Wood); what the game gives is the first of them. Everything else of the game is a botw_item (BotwItems).
 */
public final class BotwMatches {
	private BotwMatches() {
	}

	private static final Map<String, List<Item>> MATCHES = new HashMap<>();
	private static final Map<Item, String> BY_ITEM = new HashMap<>();
	/** The game's Wood: every log that burns. */
	public static final String WOOD = "Obj_FireWoodBundle";

	static {
		match("Item_Fruit_A", Items.APPLE);
		match("Item_Fruit_B", Items.SWEET_BERRIES);
		match("Item_Fruit_F", Items.MELON_SLICE);
		match("Item_Fruit_J", Items.PUMPKIN);
		match("Item_Meat_01", Items.BEEF, Items.PORKCHOP, Items.MUTTON, Items.RABBIT);
		match("Item_Meat_06", Items.CHICKEN);
		match("Item_Roast_01", Items.COOKED_BEEF, Items.COOKED_PORKCHOP, Items.COOKED_MUTTON, Items.COOKED_RABBIT);
		match("Item_Roast_02", Items.COOKED_CHICKEN);
		match("Item_FishGet_A", Items.COD);
		match("Item_FishGet_I", Items.SALMON);
		match("Item_RoastFish_01", Items.COOKED_COD);
		match("Item_RoastFish_04", Items.COOKED_SALMON);
		match("Item_Material_04", Items.EGG, Items.BROWN_EGG, Items.BLUE_EGG);
		match("Item_Material_07", Items.WHEAT);
		match("Item_Material_01", Items.SUGAR);
		match("Item_Ore_I", Items.FLINT);
		match("Item_Ore_A", Items.DIAMOND);
		match("Item_Ore_G", Items.GLOWSTONE_DUST);
		match("Item_Ore_F", Items.RESIN_CLUMP);
		match("Item_Mushroom_E", Items.RED_MUSHROOM);
		match("Item_PlantGet_M", Items.CARROT);
		match("Item_PlantGet_B", Items.BEETROOT);
		match("Item_Enemy_40", Items.SLIME_BALL);
		match("NormalArrow", Items.ARROW);
		MATCHES.put(WOOD, List.of(Items.OAK_LOG));
	}

	private static void match(String name, Item... items) {
		MATCHES.put(name, List.of(items));
		for (Item item : items) {
			BY_ITEM.put(item, name);
		}
	}

	/** Whether a thing of the game is kept in step by count (arrows, materials, food that stacks; not dishes yet, nor weapons and armour). */
	public static boolean counted(int type, String name) {
		return type == Proto.POUCH_ARROW || type == Proto.POUCH_MATERIAL
			|| type == Proto.POUCH_FOOD && !name.startsWith("Item_Cook") && !name.startsWith("Obj_");
	}

	/** The game's thing a Minecraft stack is, or null when it is Minecraft's only. */
	public static String botwName(ItemStack stack) {
		if (stack.isEmpty()) {
			return null;
		}
		String name = BotwItems.nameOf(stack);
		if (name != null) {
			return name;
		}
		if (stack.is(ItemTags.LOGS_THAT_BURN)) {
			return WOOD;
		}
		return BY_ITEM.get(stack.getItem());
	}

	/** A dish of the game (cooked: meals, elixirs, dubious food): each one its own, with its own numbers. */
	public static boolean dish(String name) {
		return name != null && name.startsWith("Item_Cook_");
	}

	/** A weapon, bow, shield, piece of armour or dish of the game: each one is its own (one to a Minecraft stack, its own value). */
	public static boolean single(String name) {
		if (dish(name)) {
			return true;
		}
		BotwItemInfo.Info info = BotwItemInfo.of(name);
		return info != null && (info.weapon() || info.armor());
	}

	/** One of the game's single things with its value (a weapon's durability, an armour's dye; a dish without its numbers). */
	public static ItemStack single(String name, int value) {
		if (dish(name)) {
			return BotwItems.dish(name, BotwItems.Dish.NONE);
		}
		BotwItemInfo.Info info = BotwItemInfo.of(name);
		return info != null && info.armor() ? BotwItems.armor(name, value) : BotwItems.weapon(name, value);
	}

	/** The Minecraft stack of one of the pouch's single things: its value, a dish its numbers. */
	public static ItemStack single(BotwLink.PouchItem item) {
		return dish(item.name()) ? BotwItems.dish(item.name(), BotwItems.Dish.of(item)) : single(item.name(), item.value());
	}

	/** How far a pouch item is from standing for a stack of its name: 0 the same (a dish's numbers, a weapon's durability). */
	public static long distance(BotwLink.PouchItem item, ItemStack stack) {
		if (dish(item.name())) {
			return BotwItems.Dish.of(item).equals(stack.get(BotwItems.BOTW_DISH)) ? 0 : 1;
		}
		return Math.abs((long) item.value() - BotwItems.valueOf(stack));
	}

	/** A new one's value: a weapon at full durability, an armour undyed, a dish one. */
	public static int fresh(String name) {
		if (dish(name)) {
			return 1;
		}
		BotwItemInfo.Info info = BotwItemInfo.of(name);
		return info == null || info.armor() ? 0 : info.life() * 100;
	}

	/** What the game's thing is in Minecraft: n of its first match, or a botw_item (a weapon at full durability). */
	public static ItemStack stack(String name, int n) {
		List<Item> items = MATCHES.get(name);
		if (items == null && single(name)) {
			return single(name, fresh(name));
		}
		return items != null ? new ItemStack(items.get(0), n) : BotwItems.stack(name, n);
	}
}
