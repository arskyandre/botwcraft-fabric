package dev.botwcraft.mixin;

import dev.botwcraft.world.BotwCollision;
import net.minecraft.core.BlockPos;
import net.minecraft.world.level.BlockGetter;
import net.minecraft.world.level.pathfinder.PathType;
import net.minecraft.world.level.pathfinder.WalkNodeEvaluator;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfoReturnable;

/**
 * BOTW bridge (report 89): Minecraft's mobs find their way over the other game's land. Their path finder sees only
 * blocks; the game's ground is collision in empty cells, so every path over it was open air with nothing to stand on
 * and a monster after the player stood still (route-482: 22 after him, none nearer than 24 blocks). A cell under the
 * game's surface is a blocked cell to it, and the floor in a cell of the game's ground is the ground's top.
 */
@Mixin(WalkNodeEvaluator.class)
public abstract class WalkNodeEvaluatorMixin {
	@Inject(method = "getPathTypeFromState", at = @At("HEAD"), cancellable = true)
	private static void botwcraft$botwGround(BlockGetter level, BlockPos pos, CallbackInfoReturnable<PathType> cir) {
		if (BotwCollision.active() && level.getBlockState(pos).isAir()
			&& (BotwCollision.supportsFromBelow(pos.above()) || BotwCollision.solidFraction(pos) >= 0.5F)) {
			cir.setReturnValue(PathType.BLOCKED);
		}
	}

	@Inject(method = "getFloorLevel(Lnet/minecraft/world/level/BlockGetter;Lnet/minecraft/core/BlockPos;)D", at = @At("RETURN"), cancellable = true)
	private static void botwcraft$botwFloor(BlockGetter level, BlockPos pos, CallbackInfoReturnable<Double> cir) {
		if (!BotwCollision.active()) {
			return;
		}
		double floor = Double.NEGATIVE_INFINITY;
		if (BotwCollision.hasGeometry(pos) && BotwCollision.groundTop(pos) <= 0.5F) {
			floor = pos.getY() + BotwCollision.groundTop(pos); // the surface is in this cell's lower half
		} else if (BotwCollision.supportsFromBelow(pos)) {
			BlockPos below = pos.below();
			floor = below.getY() + (BotwCollision.hasGeometry(below) ? BotwCollision.groundTop(below) : 1.0F);
		}
		if (floor > cir.getReturnValueD()) {
			cir.setReturnValue(floor);
		}
	}
}
