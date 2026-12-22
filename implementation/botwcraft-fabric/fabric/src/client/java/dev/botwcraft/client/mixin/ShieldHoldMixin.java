package dev.botwcraft.client.mixin;

import com.llamalad7.mixinextras.injector.wrapoperation.Operation;
import com.llamalad7.mixinextras.injector.wrapoperation.WrapOperation;
import com.llamalad7.mixinextras.sugar.Local;
import dev.botwcraft.item.BotwItemInfo;
import dev.botwcraft.item.BotwItems;
import net.minecraft.client.renderer.FirstPersonHandsAndItemsRenderer;
import net.minecraft.world.item.ItemStack;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;

/**
 * BOTW bridge: a raised shield of the game's is held as Minecraft's own shield. Any other item that blocks is turned
 * across as a sword would be, which put the shield's model out of the picture in first person.
 */
@Mixin(FirstPersonHandsAndItemsRenderer.class)
public abstract class ShieldHoldMixin {
	@WrapOperation(method = "submitArmWithItem", at = @At(value = "CONSTANT", args = "classValue=net/minecraft/world/item/ShieldItem"))
	private boolean botwcraft$asAShield(Object item, Operation<Boolean> original, @Local(argsOnly = true) ItemStack stack) {
		if (original.call(item)) {
			return true;
		}
		BotwItemInfo.Info info = BotwItemInfo.of(BotwItems.nameOf(stack));
		return info != null && info.shield();
	}
}
