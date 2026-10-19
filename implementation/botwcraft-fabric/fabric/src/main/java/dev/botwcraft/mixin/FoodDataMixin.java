package dev.botwcraft.mixin;

import dev.botwcraft.item.BotwFood;
import net.minecraft.server.level.ServerPlayer;
import net.minecraft.world.food.FoodData;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** BOTW bridge (report 88, step 10): no hunger and no healing by a full food bar while BOTW's food rules hold (BotwFood). */
@Mixin(FoodData.class)
public abstract class FoodDataMixin {
	@Inject(method = "tick", at = @At("HEAD"), cancellable = true)
	private void botwcraft$noHunger(ServerPlayer player, CallbackInfo ci) {
		if (BotwFood.active(player)) {
			FoodData food = (FoodData) (Object) this;
			food.setFoodLevel(20); // full: sprinting stays allowed
			food.setSaturation(5.0F);
			ci.cancel();
		}
	}
}
