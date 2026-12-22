package dev.botwcraft.client;

import dev.botwcraft.BotwCraft;
import dev.botwcraft.link.BotwLink;
import dev.botwcraft.link.Proto;
import java.util.LinkedHashMap;
import java.util.Map;
import net.minecraft.client.Minecraft;

/**
 * Link's inventory as the bridge reads it from the game (report 88, step 3): the latest list, a line in the log when
 * it changes, and /pouch for tests (/pouch, /pouch add NAME [N], /pouch remove NAME [N]; names are the game's actor
 * names, such as Item_Fruit_A). The pouch screen and the shared items build on this.
 */
public final class BotwPouch {
	private BotwPouch() {
	}

	private static BotwLink.Pouch latest;
	private static Map<String, Integer> told = Map.of();
	private static int ticks;

	/** The list as last read (null: no link yet). */
	public static BotwLink.Pouch latest() {
		return latest;
	}

	public static void tick(Minecraft minecraft) {
		if (++ticks % 2 != 0) {
			return;
		}
		onServer(minecraft, player -> {
			if (dev.botwcraft.link.BotwLink.readPouch() != null) {
				dev.botwcraft.item.BotwCrafted.convert(player);
			}
			dev.botwcraft.item.BotwWeapons.tick(player);
			dev.botwcraft.item.BotwGear.tick(player);
			dev.botwcraft.item.BotwArmor.tick(player);
			dev.botwcraft.item.BotwItemSync.tick(player);
			dev.botwcraft.item.BotwPotMenu.tick(player);
		});
		BotwLink.Pouch pouch = BotwLink.readPouch();
		if (pouch == null) {
			return;
		}
		latest = pouch;
		Map<String, Integer> now = totals(pouch);
		if (now.equals(told)) {
			return;
		}
		StringBuilder changes = new StringBuilder();
		for (var e : now.entrySet()) {
			Integer before = told.get(e.getKey());
			if (!e.getValue().equals(before)) {
				changes.append(' ').append(e.getKey()).append(' ').append(before == null ? "-" : before).append("->").append(e.getValue());
			}
		}
		for (var e : told.entrySet()) {
			if (!now.containsKey(e.getKey())) {
				changes.append(' ').append(e.getKey()).append(' ').append(e.getValue()).append("->-");
			}
		}
		BotwCraft.LOG.info("[BotwPouch] live={} done={} items={} changes:{}", pouch.live(), pouch.done(), pouch.items().size(),
			told.isEmpty() ? " (first list)" : changes);
		told = now;
	}

	/** Each name's total: a count for things that stack, the number of pieces for weapons and armour. */
	private static Map<String, Integer> totals(BotwLink.Pouch pouch) {
		Map<String, Integer> out = new LinkedHashMap<>();
		for (BotwLink.PouchItem item : pouch.items()) {
			boolean counted = item.type() == Proto.POUCH_ARROW || item.type() == Proto.POUCH_MATERIAL || item.type() == Proto.POUCH_FOOD
				|| item.type() == Proto.POUCH_KEY;
			out.merge(item.name(), counted ? Math.max(item.value(), 1) : 1, Integer::sum);
		}
		return out;
	}

	public static void register() {
		net.fabricmc.fabric.api.client.command.v2.ClientCommandRegistrationCallback.EVENT.register((dispatcher, context) -> {
			dispatcher.register(net.fabricmc.fabric.api.client.command.v2.ClientCommands.literal("pouch")
				.executes(c -> {
					BotwLink.Pouch pouch = latest;
					String text = pouch == null ? "No link to the game yet." : (pouch.live() ? "" : "(the game's list is not found yet) ")
						+ pouch.items().size() + " items: " + totals(pouch);
					c.getSource().sendFeedback(net.minecraft.network.chat.Component.literal(text));
					return 1;
				})
				.then(change("add", Proto.POUCH_ADD))
				.then(net.fabricmc.fabric.api.client.command.v2.ClientCommands.literal("open").executes(x -> {
					Minecraft minecraft = Minecraft.getInstance();
					minecraft.execute(() -> BotwPouchScreens.open(minecraft));
					return 1;
				}).then(net.fabricmc.fabric.api.client.command.v2.ClientCommands.argument("tab", com.mojang.brigadier.arguments.IntegerArgumentType.integer(0, 6)).executes(x -> {
					Minecraft minecraft = Minecraft.getInstance();
					int tab = com.mojang.brigadier.arguments.IntegerArgumentType.getInteger(x, "tab");
					minecraft.execute(() -> BotwPouchScreens.open(minecraft, tab));
					return 1;
				})))
				.then(net.fabricmc.fabric.api.client.command.v2.ClientCommands.literal("pot").executes(x -> {
					// a cooking pot's screen without a pot of the game's near (BotwPotMenu; for tests)
					Minecraft minecraft = Minecraft.getInstance();
					minecraft.execute(() -> onServer(minecraft, dev.botwcraft.item.BotwPotMenu::open));
					return 1;
				}))
				.then(net.fabricmc.fabric.api.client.command.v2.ClientCommands.literal("arrow").then(net.fabricmc.fabric.api.client.command.v2.ClientCommands
					.argument("kind", com.mojang.brigadier.arguments.IntegerArgumentType.integer(0, 5)).executes(x -> {
						// the kind of arrow the bow shoots, as the wheel picks it while drawing (BotwArrows; for tests)
						dev.botwcraft.item.BotwArrows.pick(com.mojang.brigadier.arguments.IntegerArgumentType.getInteger(x, "kind"));
						return 1;
					})))
				.then(move("take", true))
				.then(move("put", false))
				.then(change("remove", Proto.POUCH_REMOVE))
				.then(change("equip", Proto.POUCH_EQUIP)));
		});
	}

	private static com.mojang.brigadier.builder.LiteralArgumentBuilder<net.fabricmc.fabric.api.client.command.v2.FabricClientCommandSource> change(String word, int kind) {
		return net.fabricmc.fabric.api.client.command.v2.ClientCommands.literal(word)
			.then(net.fabricmc.fabric.api.client.command.v2.ClientCommands.argument("name", com.mojang.brigadier.arguments.StringArgumentType.word())
				.executes(x -> ask(x, kind, 1))
				.then(net.fabricmc.fabric.api.client.command.v2.ClientCommands.argument("n", com.mojang.brigadier.arguments.IntegerArgumentType.integer(1, 100000))
					.executes(x -> ask(x, kind, com.mojang.brigadier.arguments.IntegerArgumentType.getInteger(x, "n")))));
	}

	/** Runs on the server thread for the player who plays the other game (this client's player, single player or the LAN host). */
	private static void onServer(Minecraft minecraft, java.util.function.Consumer<net.minecraft.server.level.ServerPlayer> work) {
		var server = minecraft.getSingleplayerServer();
		if (minecraft.player == null || server == null) {
			return;
		}
		var uuid = minecraft.player.getUUID();
		server.execute(() -> {
			var player = server.getPlayerList().getPlayer(uuid);
			if (player != null && player.isAlive()) {
				work.accept(player);
			}
		});
	}

	/** take: what waits in the pouch to the inventory; put: back to the pouch (as the pouch screen will). */
	private static com.mojang.brigadier.builder.LiteralArgumentBuilder<net.fabricmc.fabric.api.client.command.v2.FabricClientCommandSource> move(String word, boolean take) {
		return net.fabricmc.fabric.api.client.command.v2.ClientCommands.literal(word)
			.then(net.fabricmc.fabric.api.client.command.v2.ClientCommands.argument("name", com.mojang.brigadier.arguments.StringArgumentType.word())
				.then(net.fabricmc.fabric.api.client.command.v2.ClientCommands.argument("n", com.mojang.brigadier.arguments.IntegerArgumentType.integer(1, 100000))
					.executes(x -> {
						String name = com.mojang.brigadier.arguments.StringArgumentType.getString(x, "name");
						int n = com.mojang.brigadier.arguments.IntegerArgumentType.getInteger(x, "n");
						onServer(Minecraft.getInstance(), player -> {
							int moved = take ? dev.botwcraft.item.BotwItemSync.fromPouch(player, name, n) : dev.botwcraft.item.BotwItemSync.toPouch(player, name, n);
							BotwCraft.LOG.info("[BotwPouch] {} {} {}: {} moved", word, n, name, moved);
						});
						return 1;
					})));
	}

	private static int ask(com.mojang.brigadier.context.CommandContext<net.fabricmc.fabric.api.client.command.v2.FabricClientCommandSource> x, int kind, int n) {
		String name = com.mojang.brigadier.arguments.StringArgumentType.getString(x, "name");
		int serial = BotwLink.pushPouchRequest(kind, n, name);
		BotwCraft.LOG.info("[BotwPouch] asked kind={} n={} name={} serial={}", kind, n, name, serial);
		x.getSource().sendFeedback(net.minecraft.network.chat.Component.literal(serial == 0 ? "Not sent (no link)." : "Asked the game (" + serial + ")."));
		return serial == 0 ? 0 : 1;
	}
}
