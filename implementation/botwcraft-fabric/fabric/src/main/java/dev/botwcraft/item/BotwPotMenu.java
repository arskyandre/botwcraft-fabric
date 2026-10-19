package dev.botwcraft.item;

import dev.botwcraft.BotwCraft;
import dev.botwcraft.combat.BotwNames;
import dev.botwcraft.link.BotwLink;
import dev.botwcraft.link.Proto;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import net.minecraft.network.chat.Component;
import net.minecraft.server.level.ServerPlayer;
import net.minecraft.world.SimpleContainer;
import net.minecraft.world.SimpleMenuProvider;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.inventory.HopperMenu;
import net.minecraft.world.item.ItemStack;

/**
 * BOTW bridge (report 88, step 11): a BOTW cooking pot, right-clicked (its stand-in, BotwActorEntity). Minecraft's
 * hopper screen with its five places, one thing cooked from each, and a Cook button (BotwPouchScreens). The game's own
 * cooking makes the dish from the things' names (the bridge's pouch request cook) and puts it in Link's pouch; the
 * dish then goes to the player's inventory, with its own numbers. The things are taken from the places at once; if
 * the game makes nothing (its food pouch full), they come back.
 *
 * <p>Only the game's things cook (a Minecraft match counts: an apple, a steak). What the places hold when the screen
 * closes goes back to the player.
 */
public final class BotwPotMenu extends HopperMenu {
	public static final String TITLE = "Cooking Pot";
	public static final int BUTTON_COOK = 0;
	private static final long ANSWER_MS = 10000, LIST_MS = 3000;

	private final ServerPlayer player;
	private final SimpleContainer pot;
	/** A cooking in flight: its request's serial (0 none), when it was asked, when the game answered (0 not yet). */
	private int serial;
	private long asked, answered;
	/** The dishes of the pouch before it, by name and numbers; the things taken, for giving back. */
	private Map<String, Integer> before = Map.of();
	private final List<ItemStack> taken = new ArrayList<>();
	private BotwLink.PouchItem made;

	private BotwPotMenu(int id, ServerPlayer player, SimpleContainer pot) {
		super(id, player.getInventory(), pot);
		this.player = player;
		this.pot = pot;
	}

	/** Opens a pot's screen for the player who plays the other game (server thread). */
	public static void open(ServerPlayer player) {
		player.openMenu(new SimpleMenuProvider((id, inventory, p) -> new BotwPotMenu(id, (ServerPlayer) p, new SimpleContainer(CONTAINER_SIZE)),
			Component.literal(TITLE)));
	}

	@Override
	public boolean clickMenuButton(Player p, int id) {
		if (id != BUTTON_COOK || p != player) {
			return false;
		}
		if (serial != 0) {
			tell("The pot is cooking.");
			return true;
		}
		BotwLink.Pouch pouch = BotwLink.readPouch();
		if (!BotwLink.active() || pouch == null || !pouch.live() || !BotwItemSync.ready()) {
			tell("The pot cooks only while the other game is on.");
			return true;
		}
		List<String> names = new ArrayList<>();
		List<Integer> places = new ArrayList<>();
		for (int i = 0; i < pot.getContainerSize(); i++) {
			ItemStack stack = pot.getItem(i);
			if (stack.isEmpty()) {
				continue;
			}
			String name = BotwMatches.botwName(stack);
			if (name == null) {
				tell("Only things of the other game cook here: " + stack.getHoverName().getString() + " does not.");
				return true;
			}
			if (BotwMatches.dish(name)) {
				tell("A dish does not cook again.");
				return true;
			}
			names.add(name);
			places.add(i);
		}
		if (names.isEmpty()) {
			tell("Put one to five things in the pot.");
			return true;
		}
		for (int i = 0; i < names.size(); i++) {
			if (BotwLink.pushPouchRequest(Proto.POUCH_COOK_THING, i, names.get(i)) == 0) {
				tell("The other game is busy; try again.");
				return true;
			}
		}
		int s = BotwLink.pushPouchRequest(Proto.POUCH_COOK, names.size(), "");
		if (s == 0) {
			tell("The other game is busy; try again.");
			return true;
		}
		serial = s;
		asked = System.currentTimeMillis();
		answered = 0;
		made = null;
		before = dishes(pouch);
		taken.clear();
		for (int i : places) {
			taken.add(pot.getItem(i).split(1));
		}
		pot.setChanged();
		BotwCraft.LOG.info("[BotwPot] cooking {} ({})", names, serial);
		return true;
	}

	/** Each tick while the screen is open: follows a cooking in flight to its dish. */
	@Override
	public void broadcastChanges() {
		step();
		super.broadcastChanges();
	}

	private void step() {
		if (serial == 0) {
			return;
		}
		long now = System.currentTimeMillis();
		BotwLink.Pouch pouch = BotwLink.readPouch();
		if (pouch == null) {
			return;
		}
		if (answered == 0 && pouch.done() - serial >= 0) {
			answered = now;
		}
		if (answered != 0 && made == null) {
			made = newDish(pouch);
			if (made == null && now - answered > LIST_MS) {
				fail("The pot made nothing (the game's food pouch may be full).");
				return;
			}
		}
		if (made != null) {
			// the sync first counts the new dish as waiting in the pouch, then it leaves it for the player
			if (BotwItemSync.outOfPouch(made.name(), 1) == 1) {
				ItemStack dish = BotwMatches.single(made);
				String shown = BotwNames.display(made.name());
				if (!player.getInventory().add(dish)) {
					player.drop(dish, false, net.minecraft.util.Prediction.SERVER_ONLY);
				}
				tell("Cooked: " + shown + ".");
				BotwCraft.LOG.info("[BotwPot] cooked {} {}", made.name(), BotwItems.Dish.of(made));
				done();
			} else if (now - asked > ANSWER_MS) {
				tell("Cooked: " + BotwNames.display(made.name()) + ". It waits in the BOTW pouch.");
				done();
			}
			return;
		}
		if (now - asked > ANSWER_MS) {
			fail("The other game did not answer.");
		}
	}

	/** The pouch's dishes, counted by name and numbers. */
	private static Map<String, Integer> dishes(BotwLink.Pouch pouch) {
		Map<String, Integer> out = new HashMap<>();
		for (BotwLink.PouchItem item : pouch.items()) {
			if (BotwMatches.dish(item.name())) {
				out.merge(key(item), 1, Integer::sum);
			}
		}
		return out;
	}

	private static String key(BotwLink.PouchItem item) {
		return item.name() + " " + BotwItems.Dish.of(item);
	}

	/** The dish the pouch has now and did not have before, or null. */
	private BotwLink.PouchItem newDish(BotwLink.Pouch pouch) {
		Map<String, Integer> left = new HashMap<>(before);
		for (BotwLink.PouchItem item : pouch.items()) {
			if (!BotwMatches.dish(item.name())) {
				continue;
			}
			int had = left.getOrDefault(key(item), 0);
			if (had == 0) {
				return item;
			}
			left.put(key(item), had - 1);
		}
		return null;
	}

	private void fail(String why) {
		tell(why);
		for (ItemStack stack : taken) {
			if (!player.getInventory().add(stack)) {
				player.drop(stack, false, net.minecraft.util.Prediction.SERVER_ONLY);
			}
		}
		BotwCraft.LOG.info("[BotwPot] {} ({})", why, serial);
		done();
	}

	private void done() {
		serial = 0;
		taken.clear();
		made = null;
	}

	private void tell(String text) {
		player.sendSystemMessage(Component.literal(text), true);
	}

	@Override
	public void removed(Player p) {
		super.removed(p);
		clearContainer(p, pot);
	}
}
