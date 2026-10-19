package dev.botwcraft.world;

import dev.botwcraft.BotwCraft;
import dev.botwcraft.link.BotwLink;
import dev.botwcraft.link.Proto;
import net.fabricmc.fabric.api.event.lifecycle.v1.ServerTickEvents;
import net.minecraft.core.Holder;
import net.minecraft.server.MinecraftServer;
import net.minecraft.world.clock.ServerClockManager;
import net.minecraft.world.clock.WorldClock;

/**
 * BOTW bridge (report 89): Minecraft's time of day is the other game's. Minecraft's clock does not run by itself in the
 * mirror world (the rule advance_time is off); each tick it is set to the game's hour (BotwState.gameHour, a game minute a
 * second), the days counted on. Minecraft's day begins at 6:00: 0 is 6:00, 6000 noon, 13000 19:00, 18000 midnight.
 * A change of the clock by anything else (/time set, /time add) goes to the other game (EV_SET_TIME), which moves its own
 * sky; Minecraft waits for it a moment before it follows the game again.
 */
public final class BotwTime {
	private BotwTime() {
	}

	private static final long HOLD_MS = 3000;
	/** The clock as last set or seen, -1 none; the game's hour as last read; until when a command's time is kept. */
	private static long lastTicks = -1;
	private static float lastHour = -1.0F;
	private static long days = Long.MIN_VALUE;
	private static long holdUntil;
	private static final BotwLink.BotwState STATE = new BotwLink.BotwState();

	public static void init() {
		ServerTickEvents.END_SERVER_TICK.register(BotwTime::tick);
	}

	/** Minecraft's ticks of a time of day in hours, on the day counted. */
	static long ticksOf(long day, float hour) {
		return day * 24000L + Math.round((hour - 6.0F) * 1000.0F);
	}

	/** The hour (0 to 24) of a Minecraft clock's ticks. */
	public static float hourOf(long ticks) {
		return (float) ((Math.floorMod(ticks, 24000L) / 1000.0 + 6.0) % 24.0);
	}

	private static void tick(MinecraftServer server) {
		var clockHolder = server.overworld().dimensionTypeRegistration().value().defaultClock();
		if (clockHolder.isEmpty()) {
			return;
		}
		Holder<WorldClock> clock = clockHolder.get();
		ServerClockManager clocks = server.clockManager();
		long now = clocks.getInstance(clock).totalTicks();
		long ms = System.currentTimeMillis();
		if (lastTicks >= 0 && now != lastTicks) {
			// set by a command: the game's time follows
			float hour = hourOf(now);
			BotwLink.pushEvent(Proto.EV_SET_TIME, 0, hour, 0.0F, 0.0F, 0.0F, 0);
			BotwCraft.LOG.info("[BotwTime] Minecraft's time set to {} ({}:{}): to the game", now, (int) hour, String.format("%02d", (int) (hour % 1 * 60)));
			holdUntil = ms + HOLD_MS;
			lastTicks = now;
			days = Math.floorDiv(now + 6000L, 24000L);
			lastHour = -1.0F;
			return;
		}
		lastTicks = now;
		if (ms < holdUntil || !BotwLink.readBotwState(STATE) || !(STATE.gameHour >= 0.0F && STATE.gameHour <= 24.0F)) {
			return;
		}
		float hour = STATE.gameHour;
		if (days == Long.MIN_VALUE) {
			days = Math.floorDiv(now + 6000L, 24000L); // the day Minecraft is on, counted from midnight
		} else if (lastHour >= 0.0F && hour < lastHour - 12.0F) {
			days++; // past midnight
		} else if (lastHour >= 0.0F && hour > lastHour + 12.0F) {
			days--;
		}
		lastHour = hour;
		long target = ticksOf(days, hour);
		if (target != now) {
			clocks.setTotalTicks(clock, target);
			lastTicks = target;
		}
	}
}
