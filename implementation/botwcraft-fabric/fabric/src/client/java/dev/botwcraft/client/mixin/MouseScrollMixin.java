package dev.botwcraft.client.mixin;

import dev.botwcraft.client.ArrowWheel;
import dev.botwcraft.item.BotwArrows;
import net.minecraft.client.Minecraft;
import net.minecraft.client.MouseHandler;
import net.minecraft.client.input.MouseButtonInfo;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Shadow;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/**
 * BOTW bridge (report 88, step 12): the kind of arrow. While a bow is drawn the mouse wheel picks it, not the hotbar
 * slot; holding the wheel's button opens the arrow wheel (ArrowWheel), which then takes the mouse's moves and clicks.
 */
@Mixin(MouseHandler.class)
public abstract class MouseScrollMixin {
	@Shadow
	private double accumulatedDX;
	@Shadow
	private double accumulatedDY;

	@Inject(method = "onScroll", at = @At("HEAD"), cancellable = true)
	private void botwcraft$arrowWheel(long window, double x, double y, CallbackInfo ci) {
		Minecraft minecraft = Minecraft.getInstance();
		var player = minecraft.player;
		if (ArrowWheel.isOpen()) {
			if (y != 0) {
				ArrowWheel.scroll(y);
			}
			ci.cancel();
			return;
		}
		if (minecraft.gui.screen() != null || player == null || y == 0 || !player.isUsingItem() || !BotwArrows.active(player, player.getUseItem())) {
			return;
		}
		BotwArrows.step(player, y > 0 ? -1 : 1);
		ci.cancel();
	}

	@Inject(method = "onButton", at = @At("HEAD"), cancellable = true)
	private void botwcraft$wheelButton(long window, MouseButtonInfo info, int action, CallbackInfo ci) {
		if (Minecraft.getInstance().gui.screen() != null && !ArrowWheel.isOpen()) {
			return;
		}
		if (info.button() == 2 && action != 2) {
			if (ArrowWheel.button(action == 1)) {
				ci.cancel();
			}
		} else if (ArrowWheel.isOpen()) {
			ci.cancel(); // no attack or use while choosing
		}
	}

	@Inject(method = "turnPlayer", at = @At("HEAD"), cancellable = true)
	private void botwcraft$wheelPointer(double movementTime, CallbackInfo ci) {
		if (!ArrowWheel.isOpen()) {
			return;
		}
		ArrowWheel.move(this.accumulatedDX, this.accumulatedDY);
		this.accumulatedDX = 0.0;
		this.accumulatedDY = 0.0;
		ci.cancel();
	}
}
