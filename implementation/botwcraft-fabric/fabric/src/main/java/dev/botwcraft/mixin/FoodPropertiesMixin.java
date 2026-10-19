package dev.botwcraft.mixin;

import com.llamalad7.mixinextras.injector.wrapoperation.Operation;
import com.llamalad7.mixinextras.injector.wrapoperation.WrapOperation;
import com.llamalad7.mixinextras.sugar.Local;
import dev.botwcraft.item.BotwFood;
import net.minecraft.world.entity.LivingEntity;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.food.FoodData;
import net.minecraft.world.food.FoodProperties;
import net.minecraft.world.item.ItemStack;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;

/** BOTW bridge (report 88, step 10): food eaten heals hearts instead of filling the food bar while BOTW's food rules hold. */
@Mixin(FoodProperties.class)
public abstract class FoodPropertiesMixin {
	@WrapOperation(method = "onConsume", at = @At(value = "INVOKE", target = "Lnet/minecraft/world/food/FoodData;eat(Lnet/minecraft/world/food/FoodProperties;)V"))
	private void botwcraft$heal(FoodData food, FoodProperties properties, Operation<Void> original, @Local(argsOnly = true) LivingEntity entity,
		@Local(argsOnly = true) ItemStack stack) {
		if (entity instanceof Player player && BotwFood.active(player)) {
			BotwFood.eat(player, stack, properties);
			return;
		}
		original.call(food, properties);
	}
}
