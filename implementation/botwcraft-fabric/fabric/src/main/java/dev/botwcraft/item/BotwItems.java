package dev.botwcraft.item;

import com.mojang.serialization.Codec;
import dev.botwcraft.BotwCraft;
import dev.botwcraft.combat.BotwNames;
import net.minecraft.core.Registry;
import net.minecraft.core.component.DataComponentType;
import net.minecraft.core.component.DataComponents;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.core.registries.Registries;
import net.minecraft.network.chat.Component;
import net.minecraft.network.codec.ByteBufCodecs;
import net.minecraft.resources.Identifier;
import net.minecraft.resources.ResourceKey;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;

/**
 * BOTW bridge (report 88): one Minecraft item for every thing of the other game that has no Minecraft match
 * (a Bokoblin Horn, a Silent Princess). Which one it is: its component botwcraft:botw_name, the game's actor name;
 * its name in the game's own words comes from the player's copy of the game (BotwNames).
 */
public final class BotwItems {
	public static final DataComponentType<String> BOTW_NAME = Registry.register(BuiltInRegistries.DATA_COMPONENT_TYPE,
		Identifier.fromNamespaceAndPath(BotwCraft.MOD_ID, "botw_name"),
		DataComponentType.<String>builder().persistent(Codec.STRING).networkSynchronized(ByteBufCodecs.STRING_UTF8).build());
	public static final Item BOTW_ITEM = register("botw_item");

	private BotwItems() {
	}

	public static void init() {
	}

	/** A stack of the other game's thing by its actor name. */
	public static ItemStack stack(String name, int count) {
		ItemStack stack = new ItemStack(BOTW_ITEM, count);
		stack.set(BOTW_NAME, name);
		stack.set(DataComponents.ITEM_NAME, Component.literal(BotwNames.display(name)));
		return stack;
	}

	/** The actor name of a botw_item stack, or null for any other stack. */
	public static String nameOf(ItemStack stack) {
		return stack.is(BOTW_ITEM) ? stack.get(BOTW_NAME) : null;
	}

	private static Item register(String name) {
		ResourceKey<Item> key = ResourceKey.create(Registries.ITEM, Identifier.fromNamespaceAndPath(BotwCraft.MOD_ID, name));
		return Registry.register(BuiltInRegistries.ITEM, key, new Item(new Item.Properties().setId(key)));
	}
}
