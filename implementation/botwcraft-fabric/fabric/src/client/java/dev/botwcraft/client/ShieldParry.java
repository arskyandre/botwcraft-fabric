package dev.botwcraft.client;

import dev.botwcraft.item.BotwGear;
import net.fabricmc.fabric.api.client.event.lifecycle.v1.ClientTickEvents;
import net.minecraft.client.Minecraft;

/**
 * BOTW bridge (report 88, step 13): the game's parry. While a shield of the game's is up (Link guards: ZL), a click of the
 * attack button is the game's A: Link parries by the game's own timing. Minecraft swallows that click anyway (no attack
 * while an item is used); it is taken before Minecraft's keys are handled.
 */
public final class ShieldParry {
	private ShieldParry() {
	}

	private static final long PRESS_MS = 150;
	private static long until;

	public static void init() {
		ClientTickEvents.START_CLIENT_TICK.register(ShieldParry::tick);
	}

	private static void tick(Minecraft minecraft) {
		boolean clicked = false;
		boolean guarding = minecraft.player != null && minecraft.gui.screen() == null && BotwGear.guarding(minecraft.player);
		if (guarding) {
			while (minecraft.options.keyAttack.consumeClick()) {
				clicked = true;
			}
		}
		if (clicked) {
			until = System.currentTimeMillis() + PRESS_MS;
		} else if (!guarding) {
			until = 0;
		}
	}

	/** The game's A is held now (Proto.MC_PARRY). */
	public static boolean pressed() {
		return System.currentTimeMillis() < until;
	}
}
