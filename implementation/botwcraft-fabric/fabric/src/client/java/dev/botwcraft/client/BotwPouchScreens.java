package dev.botwcraft.client;

import dev.botwcraft.item.BotwPotMenu;
import dev.botwcraft.item.BotwPouchMenu;
import net.fabricmc.fabric.api.client.screen.v1.ScreenEvents;
import net.fabricmc.fabric.api.client.screen.v1.Screens;
import net.minecraft.client.Minecraft;
import net.minecraft.client.gui.components.Button;
import net.minecraft.client.gui.screens.MenuScreens;
import net.minecraft.client.gui.screens.inventory.ContainerScreen;
import net.minecraft.client.gui.screens.inventory.CreativeModeInventoryScreen;
import net.minecraft.client.gui.screens.inventory.HopperScreen;
import net.minecraft.client.gui.screens.inventory.InventoryScreen;
import net.minecraft.network.chat.Component;

/**
 * BOTW bridge (report 88, the pouch screen): a "BOTW Pouch" button on Minecraft's inventory opens Link's inventory
 * (BotwPouchMenu, drawn by Minecraft's chest screen), with a column of the game's tabs beside it and page buttons beside it.
 */
public final class BotwPouchScreens {
	private BotwPouchScreens() {
	}

	public static void register() {
		MenuScreens.register(BotwPouchMenu.TYPE, ContainerScreen::new);
		ScreenEvents.AFTER_INIT.register((minecraft, screen, width, height) -> {
			if (screen instanceof InventoryScreen || screen instanceof CreativeModeInventoryScreen) {
				boolean creative = screen instanceof CreativeModeInventoryScreen;
				int x = creative ? (width + 195) / 2 - 70 : (width + 176) / 2 - 70;
				int y = creative ? (height - 136) / 2 - 52 : (height - 166) / 2 - 22;
				Screens.getWidgets(screen).add(Button.builder(Component.literal("BOTW Pouch"), b -> open(minecraft)).pos(x, y).size(70, 20).build());
			} else if (screen instanceof ContainerScreen chest && chest.getMenu() instanceof BotwPouchMenu menu) {
				tabs(minecraft, chest, menu, width, height);
			} else if (screen instanceof HopperScreen pot && pot.getTitle().getString().equals(BotwPotMenu.TITLE)) {
				// a BOTW cooking pot (BotwPotMenu, drawn by Minecraft's hopper screen): its Cook button, right of it
				int x = (width + 176) / 2 + 4;
				int y = (height - 133) / 2 + 16;
				Screens.getWidgets(screen).add(Button.builder(Component.literal("Cook"), b -> {
					if (minecraft.gameMode != null) {
						minecraft.gameMode.handleInventoryButtonClick(pot.getMenu().containerId, BotwPotMenu.BUTTON_COOK);
					}
				}).pos(x, y).size(50, 20).build());
			}
		});
	}

	private static void tabs(Minecraft minecraft, ContainerScreen screen, BotwPouchMenu menu, int width, int height) {
		// A column left of the chest, as the game's tabs; the page buttons on the right (a 720p screen has no room above).
		int top = Math.max(2, (height - 222) / 2);
		int left = (width - 176) / 2 - 62;
		Button[] tabs = new Button[BotwPouchMenu.TABS.length];
		for (int i = 0; i < tabs.length; i++) {
			int id = i;
			tabs[i] = Button.builder(Component.literal(BotwPouchMenu.TABS[i]), b -> press(minecraft, menu, id)).pos(left, top + 4 + i * 22).size(60, 20).build();
			Screens.getWidgets(screen).add(tabs[i]);
		}
		int side = (width + 176) / 2 + 4;
		Button previous = Button.builder(Component.literal("<"), b -> press(minecraft, menu, BotwPouchMenu.BUTTON_PREVIOUS)).pos(side, top + 2).size(20, 20).build();
		Button page = Button.builder(Component.literal("1/1"), b -> { }).pos(side, top + 24).size(40, 20).build();
		Button next = Button.builder(Component.literal(">"), b -> press(minecraft, menu, BotwPouchMenu.BUTTON_NEXT)).pos(side + 20, top + 2).size(20, 20).build();
		page.active = false;
		Screens.getWidgets(screen).add(previous);
		Screens.getWidgets(screen).add(next);
		Screens.getWidgets(screen).add(page);
		ScreenEvents.afterTick(screen).register(s -> {
			for (int i = 0; i < tabs.length; i++) {
				tabs[i].active = i != menu.tab();
			}
			page.setMessage(Component.literal((menu.page() + 1) + "/" + menu.pages()));
			previous.active = menu.page() > 0;
			next.active = menu.page() + 1 < menu.pages();
		});
	}

	private static void press(Minecraft minecraft, BotwPouchMenu menu, int id) {
		if (minecraft.gameMode != null) {
			minecraft.gameMode.handleInventoryButtonClick(menu.containerId, id);
		}
	}

	/** Opens the pouch: on the server thread, for this client's player (the one who plays the other game). */
	public static void open(Minecraft minecraft) {
		open(minecraft, 4);
	}

	/** Opens the pouch on a tab (0-6). */
	public static void open(Minecraft minecraft, int tab) {
		var server = minecraft.getSingleplayerServer();
		if (minecraft.player == null || server == null) {
			return;
		}
		var uuid = minecraft.player.getUUID();
		server.execute(() -> {
			var player = server.getPlayerList().getPlayer(uuid);
			if (player != null && player.isAlive()) {
				BotwPouchMenu.open(player, tab);
			}
		});
	}
}
