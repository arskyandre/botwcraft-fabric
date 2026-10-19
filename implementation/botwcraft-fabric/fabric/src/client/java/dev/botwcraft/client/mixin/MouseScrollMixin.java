package dev.botwcraft.client.mixin;

import dev.botwcraft.item.BotwArrows;
import net.minecraft.client.Minecraft;
import net.minecraft.client.MouseHandler;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** BOTW bridge (report 88, step 12): while a bow is drawn the mouse wheel picks the kind of arrow, not the hotbar slot. */
@Mixin(MouseHandler.class)
public abstract class MouseScrollMixin {
	@Inject(method = "onScroll", at = @At("HEAD"), cancellable = true)
	private void botwcraft$arrowWheel(long window, double x, double y, CallbackInfo ci) {
		Minecraft minecraft = Minecraft.getInstance();
		var player = minecraft.player;
		if (minecraft.gui.screen() != null || player == null || y == 0 || !player.isUsingItem() || !BotwArrows.active(player, player.getUseItem())) {
			return;
		}
		BotwArrows.step(player, y > 0 ? -1 : 1);
		ci.cancel();
	}
}
