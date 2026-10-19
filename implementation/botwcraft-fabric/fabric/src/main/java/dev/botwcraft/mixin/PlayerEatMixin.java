package dev.botwcraft.mixin;

import com.llamalad7.mixinextras.injector.ModifyReturnValue;
import dev.botwcraft.item.BotwFood;
import net.minecraft.world.entity.player.Player;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;

/** BOTW bridge (report 88, step 10): with no hunger, food can always be eaten (it heals) while BOTW's food rules hold. */
@Mixin(Player.class)
public abstract class PlayerEatMixin {
	@ModifyReturnValue(method = "canEat", at = @At("RETURN"))
	private boolean botwcraft$alwaysEat(boolean can) {
		return can || BotwFood.active((Player) (Object) this);
	}
}
