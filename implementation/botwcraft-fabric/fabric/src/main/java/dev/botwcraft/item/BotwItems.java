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
import net.minecraft.world.item.Item;
import net.minecraft.world.entity.EquipmentSlotGroup;
import net.minecraft.world.entity.ai.attributes.AttributeModifier;
import net.minecraft.world.entity.ai.attributes.Attributes;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.component.ItemAttributeModifiers;
import net.minecraft.world.item.component.Consumables;
import net.minecraft.world.item.component.Weapon;
import net.minecraft.world.food.FoodProperties;
import net.minecraft.world.item.equipment.EquipmentAsset;
import net.minecraft.world.item.equipment.EquipmentAssets;
import net.minecraft.world.item.equipment.Equippable;
import net.minecraft.core.Holder;
import net.minecraft.resources.ResourceKey;
import net.minecraft.sounds.SoundEvent;
import net.minecraft.sounds.SoundEvents;
import net.minecraft.world.item.enchantment.Enchantable;

/**
 * BOTW bridge (report 88): one Minecraft item for every thing of the other game that has no Minecraft match
 * (a Bokoblin Horn, a Silent Princess). Which one it is: its component botwcraft:botw_name, the game's actor name;
 * its name in the game's own words comes from the player's copy of the game (BotwNames).
 */
public final class BotwItems {
	public static final DataComponentType<String> BOTW_NAME = Registry.register(BuiltInRegistries.DATA_COMPONENT_TYPE,
		Identifier.fromNamespaceAndPath(BotwCraft.MOD_ID, "botw_name"),
		DataComponentType.<String>builder().persistent(Codec.STRING).networkSynchronized(ByteBufCodecs.STRING_UTF8).build());
	/** A weapon's, bow's or shield's durability as the game keeps it (a hundred a point); Minecraft's bar shows it in points. */
	public static final DataComponentType<Integer> BOTW_VALUE = Registry.register(BuiltInRegistries.DATA_COMPONENT_TYPE,
		Identifier.fromNamespaceAndPath(BotwCraft.MOD_ID, "botw_value"),
		DataComponentType.<Integer>builder().persistent(Codec.INT).networkSynchronized(ByteBufCodecs.VAR_INT).build());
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
		BotwItemInfo.Info info = BotwItemInfo.of(name);
		if (info != null && info.food() && !info.weapon()) {
			// the game's food can be eaten in Minecraft too: it heals the game's amount (BotwFood)
			stack.set(DataComponents.FOOD, new FoodProperties(Math.max(1, info.heal() / 2), 0.0F, true));
			stack.set(DataComponents.CONSUMABLE, Consumables.DEFAULT_FOOD);
		}
		return stack;
	}

	/**
	 * One of the game's weapons, bows or shields (report 88, step 7): one to a stack, Minecraft's durability bar its
	 * durability (a point a blow, as in the game), and a weapon swung in the hand hits Minecraft's mobs for
	 * 2 + the game's attack / 6 and wears a point a blow. Value: the game's (a hundred a point).
	 */
	public static ItemStack weapon(String name, int value) {
		ItemStack stack = stack(name, 1);
		BotwItemInfo.Info info = BotwItemInfo.of(name);
		if (info == null || !info.weapon()) {
			return stack;
		}
		stack.set(DataComponents.MAX_STACK_SIZE, 1);
		stack.set(DataComponents.MAX_DAMAGE, info.life());
		setValue(stack, value);
		if (info.melee()) {
			double speed = info.kind().equals("WeaponLargeSword") ? -3.0 : info.kind().equals("WeaponSpear") ? -2.6 : -2.4;
			stack.set(DataComponents.ATTRIBUTE_MODIFIERS, ItemAttributeModifiers.builder()
				.add(Attributes.ATTACK_DAMAGE, new AttributeModifier(Item.BASE_ATTACK_DAMAGE_ID, 1 + info.attack() / 6.0, AttributeModifier.Operation.ADD_VALUE), EquipmentSlotGroup.MAINHAND)
				.add(Attributes.ATTACK_SPEED, new AttributeModifier(Item.BASE_ATTACK_SPEED_ID, speed, AttributeModifier.Operation.ADD_VALUE), EquipmentSlotGroup.MAINHAND)
				.build());
			stack.set(DataComponents.WEAPON, new Weapon(1));
			stack.set(DataComponents.ENCHANTABLE, new Enchantable(10));
		}
		return stack;
	}

	/**
	 * One of the game's pieces of armour (report 88, step 8): one to a stack, worn in Minecraft's helmet, chestplate or
	 * leggings slot. No Minecraft armour points: the game's own defence counts, as Link wears it (BotwArmor). On Steve
	 * it looks like the nearest Minecraft armour by the game's defence. Value: the game's (its dye, 0 none).
	 */
	public static ItemStack armor(String name, int value) {
		ItemStack stack = stack(name, 1);
		BotwItemInfo.Info info = BotwItemInfo.of(name);
		if (info == null || !info.armor()) {
			return stack;
		}
		int defence = info.defence();
		ResourceKey<EquipmentAsset> look = defence < 4 ? EquipmentAssets.LEATHER : defence < 12 ? EquipmentAssets.IRON
			: defence < 20 ? EquipmentAssets.DIAMOND : EquipmentAssets.NETHERITE;
		Holder<SoundEvent> sound = defence < 4 ? SoundEvents.ARMOR_EQUIP_LEATHER : defence < 12 ? SoundEvents.ARMOR_EQUIP_IRON
			: defence < 20 ? SoundEvents.ARMOR_EQUIP_DIAMOND : SoundEvents.ARMOR_EQUIP_NETHERITE;
		stack.set(DataComponents.MAX_STACK_SIZE, 1);
		stack.set(DataComponents.EQUIPPABLE, Equippable.builder(BotwArmor.slotOf(info.armorType())).setEquipSound(sound).setAsset(look)
			.setDamageOnHurt(false).build());
		stack.set(BOTW_VALUE, value);
		return stack;
	}

	/** The game's durability of a weapon stack: its own value while Minecraft's bar agrees with it, else the bar's points. */
	public static int valueOf(ItemStack stack) {
		Integer max = stack.get(DataComponents.MAX_DAMAGE);
		if (max == null) {
			return stack.getOrDefault(BOTW_VALUE, 0); // a piece of armour: its dye
		}
		int points = max - stack.getDamageValue();
		Integer value = stack.get(BOTW_VALUE);
		return value != null && (value + 99) / 100 == points ? value : points * 100;
	}

	/** Sets a weapon stack's durability (the game's value). */
	public static void setValue(ItemStack stack, int value) {
		Integer max = stack.get(DataComponents.MAX_DAMAGE);
		if (max == null) {
			return;
		}
		int points = Math.clamp((value + 99) / 100, 1, max);
		stack.set(DataComponents.DAMAGE, max - points);
		stack.set(BOTW_VALUE, value);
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
