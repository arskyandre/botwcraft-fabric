package dev.botwcraft.client;

import com.mojang.blaze3d.platform.InputConstants;
import dev.botwcraft.item.BotwArrows;
import dev.botwcraft.item.BotwFood;
import dev.botwcraft.item.BotwItems;
import dev.botwcraft.combat.BotwNames;
import java.util.List;
import net.fabricmc.fabric.api.client.event.lifecycle.v1.ClientTickEvents;
import net.minecraft.client.DeltaTracker;
import net.minecraft.client.KeyMapping;
import net.minecraft.client.Minecraft;
import net.minecraft.client.gui.GuiGraphicsExtractor;
import net.minecraft.util.Mth;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.Items;

/**
 * BOTW bridge (report 88, step 12; the user's design of 2026-10-20): the arrow wheel. Holding the mouse wheel's button
 * for 0.3 s opens a wheel of the kinds of arrow the player carries; moving the mouse points at one (the camera stays
 * still), and letting go picks it: the wheel shrinks away and the picked arrow flies to the arrow icon beside the
 * hotbar (ArrowHud). A short click is Minecraft's own (pick block). Only with the other game on.
 */
public final class ArrowWheel {
	private ArrowWheel() {
	}

	private static final long HOLD_MS = 300, OPEN_MS = 120, CLOSE_MS = 220;
	/** The wheel's radius and the pointer's reach, in GUI pixels; the pointer must leave the middle to point. */
	private static final float RADIUS = 46.0F, REACH = 40.0F, DEAD = 10.0F, MOUSE_SCALE = 0.25F;

	private static boolean held;
	private static long pressedAt, openedAt, closedAt = -1;
	private static boolean open;
	/** The kinds shown (fixed while open), the one pointed at, the pointer. */
	private static List<Integer> kinds = List.of();
	private static int pointed = -1, picked = -1;
	private static float px, py;
	/** How far each place has grown into the highlight (0 to 1), eased toward the one pointed at (the user, 2026-10-20). */
	private static final float[] grow = new float[BotwArrows.KINDS.length];
	private static final float GROW_MS = 90.0F;
	private static long drawnAt;

	public static void init() {
		ClientTickEvents.END_CLIENT_TICK.register(minecraft -> tick(minecraft));
	}

	private static boolean usable(Minecraft minecraft) {
		return minecraft.player != null && minecraft.gui.screen() == null && BotwArrows.linked() && BotwFood.active(minecraft.player);
	}

	/** The mouse wheel's button (MouseScrollMixin). Returns whether it is the wheel's (Minecraft must not see it). */
	public static boolean button(boolean down) {
		Minecraft minecraft = Minecraft.getInstance();
		if (down) {
			if (!usable(minecraft)) {
				return false;
			}
			held = true;
			pressedAt = System.currentTimeMillis();
			return true;
		}
		if (!held) {
			return false;
		}
		held = false;
		if (open) {
			close(true);
		} else {
			// a short click: Minecraft's own (pick block)
			KeyMapping.click(InputConstants.Type.MOUSE.getOrCreate(2));
		}
		return true;
	}

	private static void tick(Minecraft minecraft) {
		if (open && !usable(minecraft)) {
			close(false);
			held = false;
			return;
		}
		if (held && !open && System.currentTimeMillis() - pressedAt >= HOLD_MS && usable(minecraft)) {
			kinds = BotwArrows.available(minecraft.player);
			pointed = kinds.indexOf(BotwArrows.current(minecraft.player));
			for (int i = 0; i < grow.length; i++) {
				grow[i] = i == pointed ? 1.0F : 0.0F;
			}
			drawnAt = 0;
			px = py = 0.0F;
			open = true;

			openedAt = System.currentTimeMillis();
			closedAt = -1;
		}
	}

	private static void close(boolean pick) {
		open = false;
		closedAt = System.currentTimeMillis();
		picked = pick && pointed >= 0 && pointed < kinds.size() ? pointed : -1;
		if (picked >= 0) {
			BotwArrows.pick(kinds.get(picked));
			dev.botwcraft.BotwCraft.LOG.info("[ArrowWheel] picked {}", BotwArrows.KINDS[kinds.get(picked)]);
		}
	}

	public static boolean isOpen() {
		return open;
	}

	/** The mouse moved while the wheel is open (MouseScrollMixin, instead of turning): the pointer, and what it points at. */
	public static void move(double dx, double dy) {
		px += (float) dx * MOUSE_SCALE;
		py += (float) dy * MOUSE_SCALE;
		float length = Mth.sqrt(px * px + py * py);
		if (length > REACH) {
			px *= REACH / length;
			py *= REACH / length;
			length = REACH;
		}
		if (length >= DEAD && !kinds.isEmpty()) {
			// the first kind at the top, then clockwise; each kind owns the slice around its place
			float angle = (float) Math.atan2(px, -py);
			float step = Mth.TWO_PI / kinds.size();
			pointed = Math.floorMod(Math.round(angle / step), kinds.size());
		}
	}

	/** The mouse wheel while open: steps the kind pointed at. */
	public static void scroll(double y) {
		if (!kinds.isEmpty()) {
			pointed = Math.floorMod(Math.max(pointed, 0) + (y > 0 ? -1 : 1), kinds.size());
		}
	}

	private static ItemStack icon(int kind) {
		return kind == BotwArrows.NORMAL ? new ItemStack(Items.ARROW) : BotwItems.stack(BotwArrows.KINDS[kind], 1);
	}

	private static float easeOut(float t) {
		t = Mth.clamp(t, 0.0F, 1.0F);
		return 1.0F - (1.0F - t) * (1.0F - t) * (1.0F - t);
	}

	/** A colour between two (ARGB), channel by channel. */
	private static int mix(int from, int to, float t) {
		int out = 0;
		for (int shift = 0; shift < 32; shift += 8) {
			int a = (from >>> shift) & 0xFF, b = (to >>> shift) & 0xFF;
			out |= Math.round(Mth.lerp(t, a, b)) << shift;
		}
		return out;
	}

	private static int alpha(int argb, float a) {
		return (Math.round(((argb >>> 24) & 0xFF) * Mth.clamp(a, 0.0F, 1.0F)) << 24) | (argb & 0xFFFFFF);
	}

	public static void extract(GuiGraphicsExtractor graphics, DeltaTracker delta) {
		Minecraft minecraft = Minecraft.getInstance();
		var player = minecraft.player;
		long now = System.currentTimeMillis();
		float show;
		if (open) {
			show = easeOut((now - openedAt) / (float) OPEN_MS);
		} else if (closedAt >= 0 && now - closedAt < CLOSE_MS) {
			show = 1.0F - easeOut((now - closedAt) / (float) CLOSE_MS);
		} else {
			return;
		}
		if (player == null || kinds.isEmpty()) {
			return;
		}
		float cx = graphics.guiWidth() / 2.0F, cy = graphics.guiHeight() / 2.0F;
		float radius = RADIUS * (0.6F + 0.4F * show);
		// the ring: dots around a dark disc
		for (int ring = 0; ring < 3; ring++) {
			float r = radius + 14.0F - ring * 6.0F;
			int dots = 64;
			for (int i = 0; i < dots; i++) {
				float a = Mth.TWO_PI * i / dots;
				int x = Math.round(cx + Mth.sin(a) * r), y = Math.round(cy - Mth.cos(a) * r);
				graphics.fill(x - 1, y - 1, x + 1, y + 1, alpha(ring == 0 ? 0xC0FFFFFF : 0x60000000, show));
			}
		}
		int n = kinds.size();
		// each place grows into the highlight and shrinks out of it, smoothly
		float step = drawnAt == 0 ? 1.0F : Mth.clamp((now - drawnAt) / GROW_MS, 0.0F, 1.0F);
		drawnAt = now;
		for (int i = 0; i < n && i < grow.length; i++) {
			grow[i] += ((i == pointed ? 1.0F : 0.0F) - grow[i]) * step;
		}
		for (int i = 0; i < n; i++) {
			float a = Mth.TWO_PI * i / n;
			float x = cx + Mth.sin(a) * radius, y = cy - Mth.cos(a) * radius;
			boolean on = i == pointed;
			float g = i < grow.length ? grow[i] : on ? 1.0F : 0.0F;
			boolean flying = !open && i == picked;
			if (flying) {
				// the picked arrow flies to the icon beside the hotbar
				float t = 1.0F - show;
				float tx = graphics.guiWidth() / 2.0F + 91 + 18, ty = graphics.guiHeight() - 12;
				x = Mth.lerp(t, x, tx);
				y = Mth.lerp(t, y, ty);
			}
			float scale = Mth.lerp(g, 1.15F, 1.6F) * (flying ? Mth.lerp(1.0F - show, 1.0F, 0.7F) : show);
			if (scale < 0.05F) {
				continue;
			}
			int box = Math.round(12 * scale);
			graphics.fill(Math.round(x) - box, Math.round(y) - box, Math.round(x) + box, Math.round(y) + box, alpha(mix(0x90000000, 0xB0FFFFFF, g), flying ? 1.0F : show));
			if (g > 0.02F) {
				graphics.fill(Math.round(x) - box + 1, Math.round(y) - box + 1, Math.round(x) + box - 1, Math.round(y) + box - 1, alpha(0xC0203040, (flying ? 1.0F : show) * g));
			}
			graphics.pose().pushMatrix();
			graphics.pose().translate(x, y);
			graphics.pose().scale(scale, scale);
			graphics.item(icon(kinds.get(i)), -8, -8);
			graphics.pose().popMatrix();
			if (!flying && show > 0.5F) {
				String count = String.valueOf(BotwArrows.count(player, kinds.get(i)));
				graphics.text(minecraft.font, count, Math.round(x) + box - minecraft.font.width(count), Math.round(y) + box - 8, alpha(0xFFFFFFFF, show), true);
			}
		}
		// the pointer, and the name of what it points at in the middle
		if (open) {
			int x = Math.round(cx + px), y = Math.round(cy + py);
			graphics.fill(x - 2, y - 2, x + 2, y + 2, alpha(0xFFFFFFFF, show));
			if (pointed >= 0 && pointed < n) {
				int kind = kinds.get(pointed);
				String name = kind == BotwArrows.NORMAL ? "Arrow" : BotwNames.display(BotwArrows.KINDS[kind]);
				graphics.text(minecraft.font, name, Math.round(cx - minecraft.font.width(name) / 2.0F), Math.round(cy) + 8, alpha(0xFFFFFFFF, show), true);
			}
		}
	}
}
