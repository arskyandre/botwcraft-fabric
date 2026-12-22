package dev.botwcraft.client.mixin;

import com.llamalad7.mixinextras.injector.v2.WrapWithCondition;
import com.mojang.renderpearl.api.device.GpuSurface;
import dev.botwcraft.client.BotwClient;
import net.minecraft.client.Minecraft;
import net.minecraft.client.renderer.GameRenderer;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

@Mixin(Minecraft.class)
public abstract class MinecraftMixin {
	@Inject(method = "runTick", at = @At("HEAD"))
	private void botwcraft$beginFrame(boolean advanceGameTime, CallbackInfo ci) {
		BotwClient.beginFrame();
	}

	/** The hidden window shows nothing to anybody: as while a window is minimized, nothing is put on it. */
	@WrapWithCondition(
		method = "renderFrame",
		at = @At(value = "INVOKE", target = "Lcom/mojang/renderpearl/api/device/GpuSurface;acquireNextTexture()V")
	)
	private boolean botwcraft$windowSeen(GpuSurface surface) {
		return !BotwClient.unseen();
	}

	/** The hand, the HUD and the screens are drawn no more often than BotwClient.drawsNow() says; all else goes on each frame. */
	@WrapWithCondition(
		method = "renderFrame",
		at = @At(value = "INVOKE", target = "Lnet/minecraft/client/renderer/GameRenderer;render()V")
	)
	private boolean botwcraft$draws(GameRenderer renderer) {
		return BotwClient.drawsNow();
	}

	@Inject(
		method = "renderFrame",
		at = @At(value = "INVOKE", target = "Lnet/minecraft/client/renderer/GameRenderer;render()V", shift = At.Shift.AFTER)
	)
	private void botwcraft$afterRender(boolean advanceGameTime, CallbackInfo ci) {
		BotwClient.afterRender();
	}

	@Inject(method = "renderFrame", at = @At("TAIL"))
	private void botwcraft$pace(boolean advanceGameTime, CallbackInfo ci) {
		BotwClient.paceFrame();
	}
}
