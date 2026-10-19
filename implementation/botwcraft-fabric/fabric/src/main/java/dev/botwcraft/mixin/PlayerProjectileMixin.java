package dev.botwcraft.mixin;

import dev.botwcraft.item.BotwArrows;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.item.ItemStack;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfoReturnable;

/** BOTW bridge (report 88, step 12): the bow shoots the kind of the game's arrows picked with the wheel (BotwArrows). */
@Mixin(Player.class)
public abstract class PlayerProjectileMixin {
	@Inject(method = "getProjectile", at = @At("HEAD"), cancellable = true)
	private void botwcraft$arrowKind(ItemStack weapon, CallbackInfoReturnable<ItemStack> cir) {
		Player self = (Player) (Object) this;
		if (BotwArrows.active(self, weapon)) {
			ItemStack stack = BotwArrows.projectile(self);
			if (!stack.isEmpty()) {
				cir.setReturnValue(stack);
			}
		}
	}
}
