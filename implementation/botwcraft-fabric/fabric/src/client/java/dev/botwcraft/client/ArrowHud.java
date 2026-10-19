package dev.botwcraft.client;

import dev.botwcraft.item.BotwArrows;
import dev.botwcraft.item.BotwItems;
import net.minecraft.client.DeltaTracker;
import net.minecraft.client.Minecraft;
import net.minecraft.client.gui.GuiGraphicsExtractor;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.Items;

/**
 * BOTW bridge (report 88, step 12): while a bow or crossbow is held, the kind of arrow it shoots and how many the
 * player carries, right of the hotbar (the mouse wheel changes it while the bow is drawn).
 */
public final class ArrowHud {
	private ArrowHud() {
	}

	public static void extract(GuiGraphicsExtractor graphics, DeltaTracker delta) {
		Minecraft minecraft = Minecraft.getInstance();
		var player = minecraft.player;
		if (player == null) {
			return;
		}
		ItemStack bow = player.getMainHandItem();
		if (!BotwArrows.active(player, bow)) {
			bow = player.getOffhandItem();
			if (!BotwArrows.active(player, bow)) {
				return;
			}
		}
		int kind = BotwArrows.current(player);
		ItemStack icon = kind == BotwArrows.NORMAL ? new ItemStack(Items.ARROW) : BotwItems.stack(BotwArrows.KINDS[kind], 1);
		int x = graphics.guiWidth() / 2 + 91 + 10, y = graphics.guiHeight() - 20;
		graphics.fill(x - 2, y - 2, x + 18, y + 18, 0x80000000);
		graphics.item(icon, x, y);
		String count = String.valueOf(BotwArrows.count(player, kind));
		graphics.text(minecraft.font, count, x + 18 - minecraft.font.width(count), y + 10, 0xFFFFFFFF, true);
	}
}
