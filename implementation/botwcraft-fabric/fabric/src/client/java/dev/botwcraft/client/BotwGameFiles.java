package dev.botwcraft.client;

import com.mojang.blaze3d.platform.NativeImage;
import dev.botwcraft.BotwCraft;
import dev.botwcraft.combat.BotwNames;
import dev.botwcraft.item.BotwItemInfo;
import dev.botwcraft.link.BotwLink;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.TreeMap;
import net.minecraft.client.Minecraft;

/**
 * BOTW bridge: what Minecraft needs of the other game's own files: its English names of creatures and things, the
 * numbers of its weapons, armour and food (BotwItemInfo), and its item icons, as a resource pack in Minecraft's folder.
 * Read from the player's own copy beside the running game (Savage Wind keeps it in extracted/romfs; the Switch version
 * 1.9.0, little-endian), once per start, on a thread of its own; nothing of the game's is in the mod.
 *
 * <p>The world opens after this (MirrorWorld), so that the first item already has its name and numbers. The icons are
 * made once (some seconds) and kept. Without the files (another emulator) the names and numbers of
 * -Dbotwcraft.actorNames and -Dbotwcraft.itemInfo stay.
 */
public final class BotwGameFiles {
	private static final String PACK = "botw-icons", PACK_ID = "file/" + PACK, MADE = "made-by-botwcraft.txt", VERSION = "switch 1";
	/** Minecraft 26.3's resource format, and the icons' size: the item atlas holds every icon, and goes to the bridge. */
	private static final int FORMAT = 97, SIZE = 96;

	private static volatile boolean started, read, iconsNew, iconsThere;
	private static boolean chosen;

	private BotwGameFiles() {
	}

	/** Each frame while the other game is there and no world is open: true when the world may be opened. */
	public static boolean ready(Minecraft minecraft) {
		if (!started) {
			started = true;
			Path files = folder();
			Path pack = minecraft.gameDirectory.toPath().resolve("resourcepacks").resolve(PACK);
			if (files == null) {
				read = true;
				BotwCraft.LOG.info("BotwCraft: no files of the game beside it; names and numbers as they were given");
			} else {
				Thread thread = new Thread(() -> readAll(files, pack), "BotwCraft game files");
				thread.setDaemon(true);
				thread.start();
			}
		}
		if (!read) {
			return false;
		}
		if (!chosen) {
			chosen = true;
			if (iconsThere) {
				choose(minecraft);
			}
		}
		return true;
	}

	private static void choose(Minecraft minecraft) {
		var packs = minecraft.getResourcePackRepository();
		packs.reload();
		boolean was = packs.getSelectedIds().contains(PACK_ID);
		if (!was && packs.addPack(PACK_ID)) {
			minecraft.options.updateResourcePacks(packs); // saves the choice and loads the packs again
		} else if (was && iconsNew) {
			minecraft.reloadResourcePacks();
		}
	}

	/** The game's files: extracted/romfs beside the program the bridge runs in, or null. */
	private static Path folder() {
		String program = ProcessHandle.of(BotwLink.botwPid()).flatMap(p -> p.info().command()).orElse(null);
		if (program == null || Path.of(program).getParent() == null) {
			return null;
		}
		Path files = Path.of(program).getParent().resolve("extracted").resolve("romfs");
		return Files.isDirectory(files) ? files : null;
	}

	private static void readAll(Path files, Path pack) {
		long began = System.currentTimeMillis();
		Map<String, String> sameIcon = new TreeMap<>();
		try {
			Map<String, String> names = names(files);
			BotwNames.put(names);
			Map<String, BotwItemInfo.Info> info = info(files, sameIcon);
			BotwItemInfo.put(info);
			BotwCraft.LOG.info("BotwCraft: from the game's files: {} names, numbers of {} things ({} ms)", names.size(), info.size(), System.currentTimeMillis() - began);
		} catch (Exception e) {
			BotwCraft.LOG.warn("BotwCraft: the game's names and numbers were not read from {}", files, e);
		}
		try {
			Path made = pack.resolve(MADE);
			if (!Files.isRegularFile(made) || !Files.readString(made).equals(VERSION)) {
				int count = icons(files.resolve("UI").resolve("StockItem"), pack, sameIcon);
				Files.writeString(made, VERSION);
				iconsNew = true;
				BotwCraft.LOG.info("BotwCraft: {} item icons made from the game's files ({} ms)", count, System.currentTimeMillis() - began);
			}
			iconsThere = true;
		} catch (Exception e) {
			BotwCraft.LOG.warn("BotwCraft: the game's item icons were not made", e);
		}
		read = true;
	}

	// ---- names and numbers ----------------------------------------------------------------------------------------------

	private static Map<String, String> names(Path files) throws IOException {
		Map<String, String> names = new HashMap<>();
		byte[] messages = sarc(Files.readAllBytes(files.resolve("Pack/Bootup_USen.pack"))).get("Message/Msg_USen.product.ssarc");
		for (var file : sarc(unpack(messages)).entrySet()) {
			if (!file.getKey().startsWith("ActorType/") || !file.getKey().endsWith(".msbt")) {
				continue;
			}
			for (var text : msbt(unpack(file.getValue())).entrySet()) {
				String name = text.getValue().strip().replaceAll("\\s+", " ");
				if (text.getKey().endsWith("_Name") && !name.isEmpty()) {
					names.put(text.getKey().substring(0, text.getKey().length() - 5), name);
				}
			}
		}
		return names;
	}

	/** ActorInfo's numbers of what Link can carry; sameIcon gets the things that show another's icon (armour with stars). */
	private static Map<String, BotwItemInfo.Info> info(Path files, Map<String, String> sameIcon) throws IOException {
		Map<String, BotwItemInfo.Info> out = new HashMap<>();
		Object root = new Byml(unpack(Files.readAllBytes(files.resolve("Actor/ActorInfo.product.sbyml")))).root();
		for (Object one : (List<?>) ((Map<?, ?>) root).get("Actors")) {
			Map<?, ?> actor = (Map<?, ?>) one;
			String kind = text(actor, "profile"), name = text(actor, "name"), icon = text(actor, "itemUseIconActorName");
			if (!icon.isEmpty()) {
				sameIcon.put(name, icon);
			}
			if (kind.startsWith("Weapon") || kind.startsWith("Armor") || kind.equals("Bullet") || !icon.isEmpty() || number(actor, "cureItemHitPointRecover") != 0) {
				out.put(name, new BotwItemInfo.Info(kind, number(actor, "attackPower"), number(actor, "generalLife"), number(actor, "weaponCommonGuardPower"),
					number(actor, "armorDefenceAddLevel"), number(actor, "cureItemHitPointRecover"), text(actor, "armorNextRankName")));
			}
		}
		return out;
	}

	private static String text(Map<?, ?> actor, String key) {
		return actor.get(key) instanceof String s && !s.equals("None") ? s : "";
	}

	private static int number(Map<?, ?> actor, String key) {
		return actor.get(key) instanceof Number n ? n.intValue() : 0;
	}

	// ---- the icons ------------------------------------------------------------------------------------------------------

	private static int icons(Path from, Path pack, Map<String, String> sameIcon) throws IOException {
		Path textures = pack.resolve("assets/botwcraft/textures/item/botw"), models = pack.resolve("assets/botwcraft/models/item/botw"), items = pack.resolve("assets/botwcraft/items");
		for (Path folder : List.of(textures, models, items)) {
			Files.createDirectories(folder);
		}
		TreeMap<String, Path> found = new TreeMap<>();
		try (var list = Files.newDirectoryStream(from, "*.sbitemico")) {
			for (Path file : list) {
				String name = file.getFileName().toString();
				found.put(name.substring(0, name.length() - ".sbitemico".length()), file);
			}
		}
		if (found.isEmpty()) {
			throw new IOException("no icons in " + from);
		}
		List<String> cases = new ArrayList<>(), bows = new ArrayList<>();
		for (var e : found.entrySet()) {
			String name = e.getKey(), key = name.toLowerCase(java.util.Locale.ROOT);
			try (NativeImage image = icon(unpack(Files.readAllBytes(e.getValue())))) {
				image.writeToFile(textures.resolve(key + ".png"));
			} catch (IllegalArgumentException | IndexOutOfBoundsException odd) {
				BotwCraft.LOG.warn("BotwCraft: the icon {} was not read: {}", name, odd.toString());
				continue;
			}
			boolean held = name.startsWith("Weapon_Sword") || name.startsWith("Weapon_Lsword") || name.startsWith("Weapon_Spear"); // in the hand as Minecraft's swords
			Files.writeString(models.resolve(key + ".json"), "{\"parent\":\"minecraft:item/" + (held ? "handheld" : "generated") + "\",\"textures\":{\"layer0\":\"botwcraft:item/botw/" + key + "\"}}");
			String icon = model("botwcraft:item/botw/" + key);
			if (name.startsWith("Weapon_Shield")) {
				icon = inGui(icon, SHIELD);
			}
			if (name.startsWith("Weapon_Bow")) {
				bows.add(when(name, inGui(icon, BOW)));
			}
			cases.add(when(name, icon));
		}
		for (var e : sameIcon.entrySet()) {
			if (!found.containsKey(e.getKey()) && found.containsKey(e.getValue())) {
				cases.add(when(e.getKey(), model("botwcraft:item/botw/" + e.getValue().toLowerCase(java.util.Locale.ROOT))));
			}
		}
		Files.writeString(items.resolve("botw_item.json"), select(cases, model("botwcraft:item/botw_item")));
		Files.writeString(items.resolve("botw_bow.json"), select(bows, BOW));
		Files.writeString(pack.resolve("pack.mcmeta"), "{\"pack\":{\"description\":\"The game's item icons, from your copy of the game\",\"min_format\":" + FORMAT + ",\"max_format\":" + FORMAT + "}}");
		return cases.size();
	}

	private static String model(String name) {
		return "{\"type\":\"minecraft:model\",\"model\":\"" + name + "\"}";
	}

	private static String when(String name, String model) {
		return "{\"when\":\"" + name + "\",\"model\":" + model + "}";
	}

	private static String select(List<String> cases, String fallback) {
		return "{\"model\":{\"type\":\"minecraft:select\",\"property\":\"minecraft:component\",\"component\":\"botwcraft:botw_name\",\"cases\":["
			+ String.join(",", cases) + "],\"fallback\":" + fallback + "}}";
	}

	/** The icon in the inventory (and in an item frame), the Minecraft model anywhere else. */
	private static String inGui(String icon, String held) {
		return "{\"type\":\"minecraft:select\",\"property\":\"minecraft:display_context\",\"cases\":[{\"when\":[\"gui\",\"fixed\"],\"model\":" + icon + "}],\"fallback\":" + held + "}";
	}

	// The game's bows and shields are drawn as Minecraft's in the hand and in the world: the bow drawn back as it pulls, the shield raised.
	private static final String BOW = "{\"type\":\"minecraft:condition\",\"property\":\"minecraft:using_item\",\"on_false\":" + model("minecraft:item/bow")
		+ ",\"on_true\":{\"type\":\"minecraft:range_dispatch\",\"property\":\"minecraft:use_duration\",\"scale\":0.05,\"entries\":["
		+ "{\"threshold\":0.65,\"model\":" + model("minecraft:item/bow_pulling_1") + "},{\"threshold\":0.9,\"model\":" + model("minecraft:item/bow_pulling_2")
		+ "}],\"fallback\":" + model("minecraft:item/bow_pulling_0") + "}}";
	private static final String SHIELD = "{\"type\":\"minecraft:condition\",\"property\":\"minecraft:using_item\",\"on_false\":" + shield("minecraft:item/shield")
		+ ",\"on_true\":" + shield("minecraft:item/shield_blocking")
		+ ",\"transformation\":{\"left_rotation\":[0,0,0,1],\"right_rotation\":[0,0,0,1],\"scale\":[1,-1,-1],\"translation\":[0,0,0]}}";

	private static String shield(String base) {
		return "{\"type\":\"minecraft:special\",\"base\":\"" + base + "\",\"model\":{\"type\":\"minecraft:shield\"}}";
	}

	/** The one texture of an icon's file (a BNTX inside a BFRES), made SIZE pixels wide. */
	private static NativeImage icon(byte[] file) {
		ByteBuffer b = ByteBuffer.wrap(file).order(ByteOrder.LITTLE_ENDIAN);
		int bntx = find(file, "BNTX", 0), t = find(file, "BRTI", bntx);
		int format = b.getInt(t + 0x1C), width = b.getInt(t + 0x24), height = b.getInt(t + 0x28), blockLog = b.getInt(t + 0x34);
		if (b.getShort(t + 0x12) != 0 || (format & 0xFF00) != 0x0B00 || width < 1 || height < 1 || width > 1024 || height > 1024 || blockLog < 0 || blockLog > 5) {
			throw new IllegalArgumentException("format " + Integer.toHexString(format) + ", " + width + "x" + height);
		}
		int data = bntx + (int) b.getLong(bntx + (int) b.getLong(t + 0x70)); // of the largest picture
		int across = (width * 4 + 63) / 64, block = 512 << blockLog;
		NativeImage out = new NativeImage(SIZE, SIZE, false);
		// Each pixel is the mean of what it covers, by alpha, so that no dark edge comes from the unseen pixels.
		for (int y = 0; y < SIZE; y++) {
			for (int x = 0; x < SIZE; x++) {
				double x0 = (double) x * width / SIZE, x1 = (double) (x + 1) * width / SIZE, y0 = (double) y * height / SIZE, y1 = (double) (y + 1) * height / SIZE;
				double red = 0, green = 0, blue = 0, alpha = 0, area = 0;
				for (int v = (int) y0; v < Math.min(height, Math.ceil(y1)); v++) {
					for (int u = (int) x0; u < Math.min(width, Math.ceil(x1)); u++) {
						double part = (Math.min(x1, u + 1) - Math.max(x0, u)) * (Math.min(y1, v + 1) - Math.max(y0, v));
						// The Switch's block layout: blocks of (1 << blockLog) GOBs one over another, a GOB 64 bytes by 8 rows.
						int byteX = u * 4, gob = (v >> 3 & (1 << blockLog) - 1) * 512;
						int at = data + ((v >> 3 >> blockLog) * across + byteX / 64) * block + gob
							+ ((byteX & 63) >> 5 << 8) + ((v & 6) >> 1 << 6) + ((byteX & 31) >> 4 << 5) + ((v & 1) << 4) + (byteX & 15);
						double a = part * (file[at + 3] & 255);
						red += a * (file[at] & 255);
						green += a * (file[at + 1] & 255);
						blue += a * (file[at + 2] & 255);
						alpha += a;
						area += part;
					}
				}
				int a = (int) Math.round(alpha / area);
				out.setPixel(x, y, alpha <= 0 ? 0 : a << 24 | (int) Math.round(red / alpha) << 16 | (int) Math.round(green / alpha) << 8 | (int) Math.round(blue / alpha));
			}
		}
		return out;
	}

	private static int find(byte[] in, String word, int from) {
		byte[] w = word.getBytes(StandardCharsets.US_ASCII);
		for (int i = Math.max(0, from); i + 4 <= in.length; i++) {
			if (in[i] == w[0] && in[i + 1] == w[1] && in[i + 2] == w[2] && in[i + 3] == w[3]) {
				return i;
			}
		}
		throw new IllegalArgumentException("no " + word);
	}

	// ---- the game's file formats ------------------------------------------------------------------------------------------

	/** Yaz0, or the bytes as they are. */
	private static byte[] unpack(byte[] in) {
		if (in.length < 16 || in[0] != 'Y' || in[1] != 'a' || in[2] != 'z' || in[3] != '0') {
			return in;
		}
		byte[] out = new byte[ByteBuffer.wrap(in).getInt(4)];
		int from = 16, to = 0;
		while (to < out.length) {
			int code = in[from++];
			for (int bit = 0; bit < 8 && to < out.length; bit++, code <<= 1) {
				if ((code & 0x80) != 0) {
					out[to++] = in[from++];
					continue;
				}
				int pair = (in[from] & 255) << 8 | in[from + 1] & 255;
				from += 2;
				int back = (pair & 0xFFF) + 1, length = pair >> 12;
				length = length == 0 ? (in[from++] & 255) + 0x12 : length + 2;
				for (int end = Math.min(to + length, out.length); to < end; to++) {
					out[to] = out[to - back];
				}
			}
		}
		return out;
	}

	/** An archive's files by name. */
	private static Map<String, byte[]> sarc(byte[] in) {
		ByteBuffer b = ByteBuffer.wrap(in).order(ByteOrder.LITTLE_ENDIAN);
		int data = b.getInt(12), count = b.getShort(0x1A) & 0xFFFF, names = 0x20 + 16 * count + 8;
		Map<String, byte[]> out = new TreeMap<>();
		for (int i = 0; i < count; i++) {
			int entry = 0x20 + 16 * i;
			out.put(string(in, names + (b.getInt(entry + 4) & 0xFFFFFF) * 4), java.util.Arrays.copyOfRange(in, data + b.getInt(entry + 8), data + b.getInt(entry + 12)));
		}
		return out;
	}

	private static String string(byte[] in, int at) {
		int end = at;
		while (in[end] != 0) {
			end++;
		}
		return new String(in, at, end - at, StandardCharsets.UTF_8);
	}

	/** A message file's labels and texts, without the control tags. */
	private static Map<String, String> msbt(byte[] in) {
		ByteBuffer b = ByteBuffer.wrap(in).order(ByteOrder.LITTLE_ENDIAN);
		Map<String, Integer> labels = new HashMap<>();
		List<String> texts = new ArrayList<>();
		int at = 0x20;
		for (int section = b.getShort(0xE); section > 0; section--) {
			String magic = new String(in, at, 4, StandardCharsets.US_ASCII);
			int size = b.getInt(at + 4), body = at + 0x10, count = magic.equals("LBL1") || magic.equals("TXT2") ? b.getInt(body) : 0;
			for (int i = 0; i < count && magic.equals("LBL1"); i++) {
				int p = body + b.getInt(body + 8 + i * 8);
				for (int n = b.getInt(body + 4 + i * 8); n > 0; n--) {
					int length = in[p] & 255;
					labels.put(new String(in, p + 1, length, StandardCharsets.US_ASCII), b.getInt(p + 1 + length));
					p += 5 + length;
				}
			}
			for (int i = 0; i < count && magic.equals("TXT2"); i++) {
				StringBuilder text = new StringBuilder();
				int p = body + b.getInt(body + 4 + 4 * i), end = i + 1 < count ? body + b.getInt(body + 8 + 4 * i) : body + size;
				while (p + 1 < end) {
					char c = b.getChar(p);
					if (c == 0) {
						break;
					}
					if (c == 0x0E) { // a tag: group, type, size of its parameters
						p += 8 + (b.getShort(p + 6) & 0xFFFF);
					} else if (c == 0x0F) { // the end of one that spans text
						p += 6;
					} else {
						text.append(c);
						p += 2;
					}
				}
				texts.add(text.toString());
			}
			at = body + size + 15 & ~15;
		}
		Map<String, String> out = new HashMap<>();
		labels.forEach((label, index) -> {
			if (index < texts.size()) {
				out.put(label, texts.get(index));
			}
		});
		return out;
	}

	/** BYML version 2: dictionaries, lists, texts and numbers. */
	private static final class Byml {
		private final byte[] in;
		private final ByteBuffer b;
		private final List<String> keys, texts;

		Byml(byte[] in) {
			this.in = in;
			this.b = ByteBuffer.wrap(in).order(ByteOrder.LITTLE_ENDIAN);
			if (in[0] != 'Y' || in[1] != 'B') {
				throw new IllegalArgumentException("not a little-endian BYML");
			}
			this.keys = strings(b.getInt(4));
			this.texts = strings(b.getInt(8));
		}

		Object root() {
			return node(b.getInt(12));
		}

		private List<String> strings(int at) {
			List<String> out = new ArrayList<>();
			for (int i = 0, count = at == 0 ? 0 : b.getInt(at) >>> 8; i < count; i++) {
				out.add(string(in, at + b.getInt(at + 4 + 4 * i)));
			}
			return out;
		}

		private Object node(int at) {
			int kind = in[at] & 255, count = b.getInt(at) >>> 8;
			if (kind == 0xC1) {
				Map<String, Object> out = new HashMap<>();
				for (int i = 0; i < count; i++) {
					int entry = at + 4 + 8 * i;
					out.put(keys.get(b.getInt(entry) & 0xFFFFFF), value(in[entry + 3] & 255, b.getInt(entry + 4)));
				}
				return out;
			}
			if (kind != 0xC0) {
				throw new IllegalArgumentException("node type " + kind);
			}
			List<Object> out = new ArrayList<>();
			int start = at + 4 + (count + 3 & ~3);
			for (int i = 0; i < count; i++) {
				out.add(value(in[at + 4 + i] & 255, b.getInt(start + 4 * i)));
			}
			return out;
		}

		private Object value(int kind, int raw) {
			return switch (kind) {
				case 0xA0 -> texts.get(raw);
				case 0xC0, 0xC1 -> node(raw);
				case 0xD0 -> raw != 0;
				case 0xD1 -> raw;
				case 0xD2 -> Float.intBitsToFloat(raw);
				case 0xD3 -> raw & 0xFFFFFFFFL;
				case 0xD4, 0xD5 -> b.getLong(raw);
				case 0xD6 -> b.getDouble(raw);
				case 0xFF -> null;
				default -> throw new IllegalArgumentException("node type " + kind);
			};
		}
	}
}
