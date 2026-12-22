package dev.botwcraft.client.mixin;

import dev.botwcraft.client.BotwClient;
import dev.botwcraft.client.BotwCollider;
import dev.botwcraft.world.BotwCollision;
import net.minecraft.client.player.LocalPlayer;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.phys.Vec3;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Unique;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfoReturnable;

/**
 * After vanilla has collided the local player's movement with Minecraft blocks, collide it with
 * BOTW's exact triangles (smooth slopes instead of voxel stair-steps).
 */
@Mixin(Entity.class)
public abstract class EntityCollideMixin {
	@Inject(method = "collide", at = @At("RETURN"), cancellable = true)
	private void botwcraft$smoothBotwCollision(Vec3 movement, CallbackInfoReturnable<Vec3> cir) {
		if ((Object) this instanceof LocalPlayer player && BotwClient.linked() && !player.noPhysics) {
			Vec3 moved = BotwCollider.collide(player, cir.getReturnValue());
			moved = botwcraft$staysBehind(player, movement, moved);
			cir.setReturnValue(moved);
			// What collision took from the step: the player pushes against that (BotwClient: McState.pushX/Z).
			BotwClient.blockedX = movement.x - moved.x;
			BotwClient.blockedZ = movement.z - moved.z;
		}
	}

	/**
	 * Pushing a round boulder nearly head-on, the player would slide off around it within two seconds. While it gives
	 * way, most of that slide is taken: they stay behind what they push. What does not move is slid along as ever.
	 */
	@Unique
	private static Vec3 botwcraft$staysBehind(LocalPlayer player, Vec3 wanted, Vec3 moved) {
		double length = Math.hypot(wanted.x, wanted.z);
		if (length < 0.02 || !player.onGround() || (moved.x * wanted.x + moved.z * wanted.z) / length > 0.41 * length) {
			return moved; // free, or at a slant of more than 40 degrees
		}
		if (!BotwCollision.movable(player.getBoundingBox().expandTowards(wanted.x, 0, wanted.z).inflate(0.05, 0, 0.05), true)) {
			return moved;
		}
		return new Vec3(moved.x * 0.2, moved.y, moved.z * 0.2);
	}
}
