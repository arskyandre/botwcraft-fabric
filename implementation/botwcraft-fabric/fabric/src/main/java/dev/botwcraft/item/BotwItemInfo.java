package dev.botwcraft.item;

import dev.botwcraft.BotwCraft;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HashMap;
import java.util.Map;

/**
 * BOTW bridge (report 88, steps 7-9): the other game's numbers for its weapons and armour (attack, durability, kind).
 * The client reads them from the player's copy of the game (BotwGameFiles); a file of them may also be named by
 * -Dbotwcraft.itemInfo. Without them a weapon of the game is a plain thing with no numbers.
 */
public final class BotwItemInfo {
	private BotwItemInfo() {
	}

	/** kind: the game's profile (WeaponSmallSword, WeaponLargeSword, WeaponSpear, WeaponBow, WeaponShield, ArmorUpper...). */
	public record Info(String kind, int attack, int life, int guard, int defence, int heal, String next) {
		public boolean weapon() {
			return kind.startsWith("Weapon") && life > 0;
		}

		/** Swung in the hand: a sword, a two-handed weapon, a spear. */
		public boolean melee() {
			return kind.equals("WeaponSmallSword") || kind.equals("WeaponLargeSword") || kind.equals("WeaponSpear");
		}

		/** Food: how much it heals, in the game's quarter hearts (0: none known). */
		public boolean food() {
			return heal > 0;
		}

		/** The pouch's type of a piece of armour (4 head, 5 upper, 6 lower), 0 for anything else. */
		public int armorType() {
			return switch (kind) {
				case "ArmorHead" -> 4;
				case "ArmorUpper" -> 5;
				case "ArmorLower" -> 6;
				default -> 0;
			};
		}

		public boolean armor() {
			return armorType() != 0;
		}

		public boolean bow() {
			return kind.equals("WeaponBow") && life > 0;
		}

		public boolean shield() {
			return kind.equals("WeaponShield") && life > 0;
		}

		/** BOTW's rule for the off hand: no shield with these. */
		public boolean twoHanded() {
			return kind.equals("WeaponLargeSword") || kind.equals("WeaponBow");
		}
	}

	private static volatile Map<String, Info> info = load();

	public static void put(Map<String, Info> read) {
		if (!read.isEmpty()) {
			info = read;
		}
	}

	private static Map<String, Info> load() {
		Map<String, Info> out = new HashMap<>();
		String file = System.getProperty("botwcraft.itemInfo");
		if (file == null || file.isBlank()) {
			return out;
		}
		try {
			var json = com.google.gson.JsonParser.parseString(Files.readString(Path.of(file), StandardCharsets.UTF_8)).getAsJsonObject();
			for (var entry : json.entrySet()) {
				if (!entry.getValue().isJsonObject()) {
					continue; // "_format"
				}
				var o = entry.getValue().getAsJsonObject();
				out.put(entry.getKey(), new Info(o.has("kind") ? o.get("kind").getAsString() : "", number(o, "attack"), number(o, "life"),
					number(o, "guard"), number(o, "defence"), number(o, "heal"), o.has("next") ? o.get("next").getAsString() : ""));
			}
			BotwCraft.LOG.info("BotwCraft: the game's numbers of {} weapons and armour", out.size());
		} catch (Exception e) {
			BotwCraft.LOG.warn("BotwCraft: the game's item numbers were not read from {}: {}", file, e.toString());
		}
		return out;
	}

	private static int number(com.google.gson.JsonObject o, String key) {
		return o.has(key) && o.get(key).isJsonPrimitive() ? o.get(key).getAsInt() : 0;
	}

	/** The numbers of the game's thing, or null. */
	public static Info of(String name) {
		return name == null ? null : info.get(name);
	}
}
