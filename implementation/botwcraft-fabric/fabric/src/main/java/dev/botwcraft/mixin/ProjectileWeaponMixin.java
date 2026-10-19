package dev.botwcraft.mixin;

import dev.botwcraft.item.BotwArrows;
import net.minecraft.world.entity.projectile.Projectile;
import net.minecraft.world.entity.projectile.arrow.AbstractArrow;
import net.minecraft.world.item.ProjectileWeaponItem;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfoReturnable;

/** BOTW bridge (report 88, step 12): an arrow of the game's leaves the bow: it burns if it is a fire arrow and is not picked up again. */
@Mixin(ProjectileWeaponItem.class)
public abstract class ProjectileWeaponMixin {
	@Inject(method = "createProjectile", at = @At("RETURN"))
	private void botwcraft$gameArrow(CallbackInfoReturnable<Projectile> cir) {
		if (cir.getReturnValue() instanceof AbstractArrow arrow) {
			BotwArrows.shot(arrow);
		}
	}
}
