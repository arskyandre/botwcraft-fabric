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
 * dish then goes to the player's inventory, with its own numbers. The screen closes when the cooking begins: at a
 * burning pot the game plays its own cooking scene, and its end brings the dish. The things are taken from the places
 * at once; if the game makes nothing, they come back.
 *
 * <p>Only the game's things cook (a Minecraft match counts: an apple, a steak). What the places hold when the screen
 * closes goes back to the player.
 */
public final class BotwPotMenu extends HopperMenu {
	public static final String TITLE = "Cooking Pot";
	public static final int BUTTON_COOK = 0;
	/** From the button to the dish: the game's scene lasts as long as its last window stays open. */
	private static final long DISH_MS = 60000;
	private static final int FOOD_SLOTS = 60;
	/** The pot that cooks now (its screen is closed), or null. */
	private static BotwPotMenu cooking;

	private ServerPlayer player;
	private final SimpleContainer pot;
	/** A cooking in flight: its request's serial, and when it was asked. */
	private int serial;
	private long asked;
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
		if (cooking != null) {
			tell("The pot is cooking.");
			return true;
		}
		BotwLink.Pouch pouch = BotwLink.readPouch();
		if (!BotwLink.active() || pouch == null || !pouch.live() || !BotwItemSync.ready()) {
			tell("The pot cooks only while the other game is on.");
			return true;
		}
		if (pouch.items().stream().filter(item -> item.type() == Proto.POUCH_FOOD).count() >= FOOD_SLOTS) {
			tell("The pouch has no room for another dish.");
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
		made = null;
		before = dishes(pouch);
		taken.clear();
		for (int i : places) {
			taken.add(pot.getItem(i).split(1));
		}
		pot.setChanged();
		BotwCraft.LOG.info("[BotwPot] cooking {} ({})", names, serial);
		cooking = this;
		player.closeContainer();
		return true;
	}

	/** Follows a cooking in flight to its dish. */
	public static void tick(ServerPlayer player) {
		if (cooking != null) {
			cooking.player = player;
			cooking.step();
		}
	}

	/** A save of the game was loaded: what was in the pot belongs to the time before. */
	static void forget() {
		cooking = null;
	}

	private void step() {
		long now = System.currentTimeMillis();
		BotwLink.Pouch pouch = BotwLink.readPouch();
		if (pouch == null) {
			return;
		}
		if (made == null && pouch.done() - serial >= 0) {
			made = newDish(pouch);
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
			} else if (now - asked > DISH_MS) {
				tell("Cooked: " + BotwNames.display(made.name()) + ". It waits in the BOTW pouch.");
				done();
			}
			return;
		}
		if (now - asked > DISH_MS) {
			fail("The pot made nothing.");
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
		cooking = null;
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
