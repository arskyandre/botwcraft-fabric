package dev.botwcraft.item;

import dev.botwcraft.BotwCraft;
import dev.botwcraft.combat.BotwNames;
import dev.botwcraft.link.BotwLink;
import dev.botwcraft.link.Proto;
import java.util.ArrayList;
import java.util.List;
import net.minecraft.core.Registry;
import net.minecraft.core.component.DataComponents;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.network.chat.Component;
import net.minecraft.resources.Identifier;
import net.minecraft.server.level.ServerPlayer;
import net.minecraft.world.Container;
import net.minecraft.world.SimpleContainer;
import net.minecraft.world.SimpleMenuProvider;
import net.minecraft.world.entity.player.Inventory;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.flag.FeatureFlags;
import net.minecraft.world.inventory.ChestMenu;
import net.minecraft.world.inventory.ContainerInput;
import net.minecraft.world.inventory.ContainerData;
import net.minecraft.world.inventory.MenuType;
import net.minecraft.world.inventory.SimpleContainerData;
import net.minecraft.world.inventory.Slot;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.component.ItemLore;

/**
 * BOTW bridge (report 88, the pouch screen): Link's inventory as a chest of six rows above the player's own, in the
 * game's sections (tabs). Minecraft's chest screen draws it, so taking works as with any chest: a click takes a stack
 * to the cursor, shift-click to the inventory, a number key to that hotbar slot. Shift-click on a stack of the game's
 * things in the inventory puts it back to wait in the pouch. Things the game keeps by count can be taken (what waits
 * in the pouch), and weapons, bows, shields, armour and dishes, each its own; key items are shown only, for now.
 */
public final class BotwPouchMenu extends ChestMenu {
	public static final MenuType<BotwPouchMenu> TYPE = Registry.register(BuiltInRegistries.MENU,
		Identifier.fromNamespaceAndPath(BotwCraft.MOD_ID, "pouch"), new MenuType<>(BotwPouchMenu::new, FeatureFlags.VANILLA_SET));
	public static final int ROWS = 6;
	public static final int SLOTS = ROWS * 9;
	/** The tabs, in the game's order, and the kinds (PouchType) each shows. */
	public static final String[] TABS = { "Weapons", "Bows", "Shields", "Armor", "Materials", "Food", "Key Items" };
	private static final int[][] TAB_TYPES = { { Proto.POUCH_SWORD }, { Proto.POUCH_BOW, Proto.POUCH_ARROW }, { Proto.POUCH_SHIELD },
		{ Proto.POUCH_HEAD, Proto.POUCH_UPPER, Proto.POUCH_LOWER }, { Proto.POUCH_MATERIAL }, { Proto.POUCH_FOOD }, { Proto.POUCH_KEY } };
	/** Menu buttons: 0-6 a tab, 7 the page before, 8 the page after. */
	public static final int BUTTON_PREVIOUS = 7, BUTTON_NEXT = 8;
	/** Synced to the screen: the tab, the page, how many pages. */
	public final ContainerData data;
	private final PouchContainer pouch;

	/** The screen's side: its slots are filled by the server. */
	public BotwPouchMenu(int id, Inventory inventory) {
		this(id, inventory, new SimpleContainer(SLOTS), null, new SimpleContainerData(3));
	}

	private BotwPouchMenu(int id, Inventory inventory, Container container, PouchContainer pouch, ContainerData data) {
		super(TYPE, id, inventory, container, ROWS);
		this.pouch = pouch;
		this.data = data;
		addDataSlots(data);
		for (int i = 0; i < SLOTS; i++) {
			Slot old = slots.get(i);
			Slot place = new PouchSlot(container, i, old.x, old.y);
			place.index = i;
			slots.set(i, place);
		}
	}

	/**
	 * A place of the pouch. Minecraft's slots take anything by default, and the pouch keeps nothing put in it (the
	 * user's test, 2026-10-18: planks put there were lost). Here only the game's things go in, into an empty place,
	 * and they go back to wait in the pouch; what the pouch does not take stays on the cursor.
	 */
	static final class PouchSlot extends Slot {
		PouchSlot(Container container, int index, int x, int y) {
			super(container, index, x, y);
		}

		@Override
		public boolean mayPlace(ItemStack stack) {
			return !hasItem() && BotwMatches.botwName(stack) != null;
		}

		@Override
		public ItemStack safeInsert(ItemStack stack, int n) {
			if (!(container instanceof PouchContainer pouch) || stack.isEmpty() || !mayPlace(stack)) {
				return stack;
			}
			int moved = BotwItemSync.intoPouch(BotwMatches.botwName(stack), Math.min(n, stack.getCount()));
			stack.shrink(moved);
			pouch.refreshed = 0;
			pouch.refresh();
			return stack;
		}
	}

	public static void init() {
	}

	/** Opens the pouch for the player who plays the other game (server thread). */
	public static void open(ServerPlayer player) {
		open(player, 4);
	}

	/** Opens the pouch on a tab (0-6). */
	public static void open(ServerPlayer player, int tab) {
		player.openMenu(new SimpleMenuProvider((id, inventory, p) -> {
			PouchContainer pouch = new PouchContainer((ServerPlayer) p);
			pouch.data.set(0, Math.clamp(tab, 0, TABS.length - 1));
			pouch.refreshed = 0;
			pouch.refresh();
			return new BotwPouchMenu(id, inventory, pouch, pouch, pouch.data);
		}, Component.literal("BOTW Pouch")));
	}

	public int tab() {
		return data.get(0);
	}

	public int page() {
		return data.get(1);
	}

	public int pages() {
		return Math.max(1, data.get(2));
	}

	@Override
	public boolean clickMenuButton(Player player, int id) {
		if (pouch == null) {
			return false;
		}
		if (id >= 0 && id < TABS.length) {
			data.set(0, id);
			data.set(1, 0);
		} else if (id == BUTTON_PREVIOUS) {
			data.set(1, Math.max(0, data.get(1) - 1));
		} else if (id == BUTTON_NEXT) {
			data.set(1, Math.min(pages() - 1, data.get(1) + 1));
		} else {
			return false;
		}
		pouch.refresh();
		return true;
	}

	@Override
	public void broadcastChanges() {
		if (pouch != null) {
			pouch.refresh();
		}
		super.broadcastChanges();
	}

	/**
	 * A number key on a place of the pouch, and the middle click. Minecraft's own would copy the place's stack (the
	 * display's, not taken from the pouch) into the hotbar: here a number key takes from the pouch into an empty
	 * hotbar place, or puts the hotbar's stack of the game's thing back into an empty place of the pouch.
	 */
	@Override
	public void clicked(int slotId, int button, ContainerInput input, Player player) {
		if (slotId >= 0 && slotId < SLOTS && (input == ContainerInput.SWAP || input == ContainerInput.CLONE)) {
			if (input == ContainerInput.SWAP && pouch != null && player instanceof ServerPlayer && (button >= 0 && button < 9 || button == 40)) {
				Inventory inventory = player.getInventory();
				ItemStack held = inventory.getItem(button);
				Entry entry = pouch.entry(slotId);
				if (held.isEmpty() && entry != null && entry.takes()) {
					int k = BotwItemSync.outOfPouch(entry.name, entry.single ? 1 : mostOf(entry.name));
					if (k > 0) {
						inventory.setItem(button, entry.single ? BotwMatches.single(entry.item) : BotwMatches.stack(entry.name, k));
					}
				} else if (!held.isEmpty() && entry == null && BotwMatches.botwName(held) != null) {
					held.shrink(BotwItemSync.intoPouch(BotwMatches.botwName(held), held.getCount()));
				}
				pouch.refreshed = 0;
				pouch.refresh();
			}
			return;
		}
		super.clicked(slotId, button, input, player);
	}

	/** The most of the game's thing one Minecraft stack holds (16 eggs, 64 logs). */
	static int mostOf(String name) {
		return BotwMatches.stack(name, 1).getMaxStackSize();
	}

	@Override
	public ItemStack quickMoveStack(Player player, int index) {
		if (pouch == null || !(player instanceof ServerPlayer server)) {
			return ItemStack.EMPTY;
		}
		if (index < SLOTS) {
			Entry entry = pouch.entry(index);
			if (entry != null && entry.counted) {
				BotwItemSync.fromPouch(server, entry.name, 64);
			} else if (entry != null && entry.single && server.getInventory().add(BotwMatches.single(entry.item))) {
				BotwItemSync.outOfPouch(entry.name, 1);
			}
		} else {
			Slot slot = slots.get(index);
			String name = BotwMatches.botwName(slot.getItem());
			if (name != null) {
				ItemStack stack = slot.getItem();
				int moved = BotwItemSync.intoPouch(name, stack.getCount());
				stack.shrink(moved);
				slot.setChanged();
			}
		}
		pouch.refresh();
		return ItemStack.EMPTY; // nothing more to move: vanilla stops asking
	}

	/** One place of the pouch screen: a thing of the game's, how many wait in the pouch (or its value), whether it can be taken, the game's entry. */
	record Entry(String name, int type, int value, boolean equipped, boolean counted, boolean single, BotwLink.PouchItem item) {
		/** Can be taken: what the game keeps by count, and its weapons, bows and shields (each its own). */
		boolean takes() {
			return counted || single;
		}
	}

	/** The server's side: the pouch's things for the tab and page, built from the game's list. */
	static final class PouchContainer implements Container {
		final ServerPlayer player;
		final SimpleContainerData data = new SimpleContainerData(3);
		private final List<Entry> shown = new ArrayList<>();
		private final ItemStack[] stacks = new ItemStack[SLOTS];
		long refreshed;

		PouchContainer(ServerPlayer player) {
			this.player = player;
			data.set(0, 4); // Materials first
			java.util.Arrays.fill(stacks, ItemStack.EMPTY);
			refresh();
		}

		Entry entry(int slot) {
			int i = data.get(1) * SLOTS + slot;
			return i < shown.size() ? shown.get(i) : null;
		}

		void refresh() {
			long now = System.currentTimeMillis();
			if (now - refreshed < 100) {
				return;
			}
			refreshed = now;
			shown.clear();
			BotwLink.Pouch list = BotwLink.readPouch();
			int tab = Math.clamp(data.get(0), 0, TABS.length - 1);
			java.util.Set<String> seen = new java.util.HashSet<>();
			if (list != null) {
				for (BotwLink.PouchItem item : list.items()) {
					boolean inTab = false;
					for (int type : TAB_TYPES[tab]) {
						inTab |= item.type() == type;
					}
					if (!inTab) {
						continue;
					}
					boolean counted = BotwMatches.counted(item.type(), item.name());
					if (counted) {
						if (seen.add(item.name())) {
							int waiting = BotwItemSync.waiting(item.name());
							if (waiting > 0) {
								shown.add(new Entry(item.name(), item.type(), waiting, false, true, false, item));
							}
						}
					} else if (BotwMatches.single(item.name())) {
						if (seen.add(item.name())) { // those of the pouch's weapons of this name the player does not carry
							for (BotwLink.PouchItem left : BotwItemSync.match(player, list, item.name()).items()) {
								shown.add(new Entry(left.name(), left.type(), left.value(), left.equipped(), false, true, left));
							}
						}
					} else {
						shown.add(new Entry(item.name(), item.type(), item.value(), item.equipped(), false, false, item));
					}
				}
			}
			data.set(2, Math.max(1, (shown.size() + SLOTS - 1) / SLOTS));
			data.set(1, Math.min(data.get(1), data.get(2) - 1));
			for (int slot = 0; slot < SLOTS; slot++) {
				Entry e = entry(slot);
				stacks[slot] = e == null ? ItemStack.EMPTY : display(e);
			}
		}

		/** What a place shows: the thing as it would be in Minecraft, its count, and a line with the game's numbers. */
		private static ItemStack display(Entry e) {
			ItemStack stack = BotwMatches.stack(e.name, 1);
			List<Component> lines = new ArrayList<>();
			if (e.counted) {
				stack.set(DataComponents.MAX_STACK_SIZE, 99);
				stack.setCount(Math.clamp(e.value, 1, 99));
				lines.add(Component.literal("In the pouch: " + e.value));
			} else {
				stack = e.single ? BotwMatches.single(e.item) : BotwItems.stack(e.name, 1);
				if (BotwMatches.dish(e.name)) {
					lines.addAll(BotwItems.Dish.of(e.item).lines());
				}
				if (e.type <= Proto.POUCH_SHIELD && e.type != Proto.POUCH_ARROW) {
					lines.add(Component.literal("Durability: " + e.value / 100));
				}
				if (e.equipped) {
					lines.add(Component.literal("Equipped"));
				}
				if (!e.single) {
					lines.add(Component.literal("Stays in the pouch for now"));
				}
			}
			stack.set(DataComponents.ITEM_NAME, Component.literal(BotwNames.display(e.name)));
			stack.set(DataComponents.LORE, new ItemLore(lines));
			return stack;
		}

		@Override
		public int getContainerSize() {
			return SLOTS;
		}

		@Override
		public boolean isEmpty() {
			return shown.isEmpty();
		}

		@Override
		public ItemStack getItem(int slot) {
			return slot >= 0 && slot < SLOTS ? stacks[slot] : ItemStack.EMPTY;
		}

		/** A click on a place: up to n of what waits in the pouch, as the Minecraft stack, for the cursor. */
		@Override
		public ItemStack removeItem(int slot, int n) {
			Entry e = entry(slot);
			if (e == null || !e.takes()) {
				return ItemStack.EMPTY;
			}
			int k = BotwItemSync.outOfPouch(e.name, e.single ? 1 : Math.min(n, mostOf(e.name)));
			refreshed = 0;
			refresh();
			return k <= 0 ? ItemStack.EMPTY : e.single ? BotwMatches.single(e.item) : BotwMatches.stack(e.name, k);
		}

		@Override
		public ItemStack removeItemNoUpdate(int slot) {
			return ItemStack.EMPTY;
		}

		/** A stack put into a place by a number key or by spreading: what the pouch takes goes back to it, the rest to the player. */
		@Override
		public void setItem(int slot, ItemStack stack) {
			String name = BotwMatches.botwName(stack);
			if (name == null) {
				return; // the display's own stacks, and nothing (a take)
			}
			ItemStack rest = stack.copy();
			rest.shrink(BotwItemSync.intoPouch(name, rest.getCount()));
			if (!rest.isEmpty() && !player.getInventory().add(rest)) {
				player.drop(rest, false, net.minecraft.util.Prediction.SERVER_ONLY);
			}
			refreshed = 0;
			refresh();
		}

		@Override
		public boolean canPlaceItem(int slot, ItemStack stack) {
			return false;
		}

		@Override
		public void setChanged() {
		}

		@Override
		public boolean stillValid(Player p) {
			return p == player && p.isAlive();
		}

		@Override
		public void clearContent() {
		}
	}
}
