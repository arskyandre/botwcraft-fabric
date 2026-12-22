package dev.botwcraft.link;

/**
 * Mirror of protocol/botwcraft_protocol.h. Keep the two in sync.
 */
public final class Proto {
	private Proto() {
	}

	public static final int MAGIC = 0x43594B53;
	public static final int VERSION = 24; // 24: the render ring 128 MB (the game's item icons, report 88)
	// A second client on the same PC (multiplayer testing) talks to its own stand-in BOTW:
	// -Dbotwcraft.link=Local\BotwCraft_guest (see tools/fake_guest.py).
	public static final String MAPPING_NAME = System.getProperty("botwcraft.link", "Local\\BotwCraft_v1");
	public static final double UNITS_PER_BLOCK = 70.0;

	public static final long OFF_HEADER = 0x0;
	public static final long OFF_SKY_STATE = 0x100;
	public static final long OFF_MC_STATE = 0x200;
	public static final long OFF_WATER_GRID = 0x400;
	public static final int WATER_GRID_SIZE = 16;
	public static final long WG_SEQ = 0x0, WG_ORIGIN_X = 0x4, WG_ORIGIN_Z = 0x8, WG_WORLD_ID = 0xC, WG_SURFACE = 0x10;
	public static final long OFF_OVERLAY_CTL = 0x300;
	public static final long OFF_OVERLAY_SLOT_HDR = 0x340;
	public static final long OFF_INPUT_RING = 0x1000;
	public static final long OFF_COLLISION_RING = 0x20000;
	public static final long COLLISION_RING_BYTES = 32L << 20;
	public static final long OFF_OVERLAY_PIXELS = OFF_COLLISION_RING + COLLISION_RING_BYTES;
	public static final int MAX_OVERLAY_W = 3840;
	public static final int MAX_OVERLAY_H = 2160;
	public static final long OVERLAY_SLOT_BYTES = (long) MAX_OVERLAY_W * MAX_OVERLAY_H * 4;
	public static final int OVERLAY_SLOTS = 3;
	public static final long OFF_ACTOR_TABLE = 0x12000;
	public static final long OFF_EVENT_RING = 0x17000;
	public static final long OFF_WORLD_ENTITIES = 0x1C000;
	public static final long OFF_RENDER_RING = OFF_OVERLAY_PIXELS + OVERLAY_SLOT_BYTES * OVERLAY_SLOTS;
	public static final long RENDER_RING_BYTES = 128L << 20;
	public static final long OFF_POUCH = OFF_RENDER_RING + RENDER_RING_BYTES; // BOTW bridge (version 23): Link's inventory
	public static final long POUCH_BYTES = 0x10000;
	public static final long MAPPING_BYTES = OFF_POUCH + POUCH_BYTES;

	// Link's inventory (relative to OFF_POUCH): PouchTable, then the request ring at POUCH_REQUESTS
	public static final int POUCH_MOST = 420;
	public static final long PT_SEQ = 0x00, PT_COUNT = 0x04, PT_LIVE = 0x08, PT_DONE = 0x0C, PT_RECORDS = 0x40;
	public static final long POUCH_RECORD_BYTES = 128, PR_TYPE = 0, PR_VALUE = 4, PR_FLAGS = 8, PR_NAME = 64;
	// A dish's (report 88, step 11): what it heals in quarter hearts, its effect's time in seconds, its price, its effect (a float, -1 none), the effect's level (a float)
	public static final long PR_HEAL = 12, PR_EFFECT_TIME = 16, PR_PRICE = 20, PR_EFFECT = 24, PR_EFFECT_LEVEL = 28;
	public static final int POUCH_EQUIPPED = 1;
	// The game's item kinds (PouchType)
	public static final int POUCH_SWORD = 0, POUCH_BOW = 1, POUCH_ARROW = 2, POUCH_SHIELD = 3, POUCH_HEAD = 4, POUCH_UPPER = 5,
		POUCH_LOWER = 6, POUCH_MATERIAL = 7, POUCH_FOOD = 8, POUCH_KEY = 9;
	public static final long POUCH_REQUESTS = 0xE000, PQ_HEAD = 0x00, PQ_TAIL = 0x40, PQ_DATA = 0x80, POUCH_REQUEST_BYTES = 80;
	public static final int POUCH_REQUEST_ENTRIES = 64;
	public static final int POUCH_ADD = 1, POUCH_REMOVE = 2, POUCH_EQUIP = 3, POUCH_WEAR = 4;
	// Report 88, step 11: one of up to five things for the pot (value its place, 0 to 4); cook them (value how many; no name);
	// a dish Steve ate gives Link its effect (value = id | level << 8 | seconds << 16; no name)
	public static final int POUCH_COOK_THING = 5, POUCH_COOK = 6, POUCH_EFFECT = 7;
	// Step 13: the bow or shield Steve holds is Link's (value its durability * 100); no name: none of that type (value the type)
	public static final int POUCH_GEAR = 8;

	// Input types added in v5
	public static final int IN_HURT = 7;
	public static final int IN_OPEN_MENU = 8;
	public static final int IN_HEAL = 9; // BOTW bridge: a = Minecraft health points * 100
	public static final int IN_MAX_HEALTH = 10; // BOTW bridge: a = the player's most health in Minecraft health points * 100
	public static final int IN_EFFECT = 11; // BOTW bridge: code = the game's effect id, a = level, b = seconds (0: until it is used up)
	public static final int IN_RUNES = 12; // BOTW bridge: a = the runes the game's player owns, bit i for the rune the game numbers i; bit 5: the paraglider
	public static final int IN_LIFE = 14; // BOTW bridge: the game set its player's life anew (a load, its own revive): a = red hearts, b = yellow hearts, health points * 100
	public static final int IN_STAMINA = 16; // BOTW bridge: the game's stamina: a = what there is, b = the most, both in its units * 10
	public static final int IN_SAFE_FALL = 15; // BOTW bridge: the height the game's player falls without harm: a = blocks * 100
	public static final int IN_SAVE = 13; // BOTW bridge: the game wrote a save (code 0) or loaded one (code 1): a = the save's time, b = the message's number, c = seconds played
	public static final int HURT_MELEE = 0;
	public static final int HURT_PROJECTILE = 1;
	public static final int HURT_MAGIC = 2;
	public static final int HURT_OTHER = 3;
	public static final int HURT_THROWN = 5; // BOTW bridge (version 21): something the attacker threw
	public static final int HURT_FIRE = 4; // BOTW bridge
	public static final int HURT_BLOCKED_IN_BOTW = 1;
	public static final int HURT_POWER_ATTACK = 2;

	// Actor table (relative to OFF_ACTOR_TABLE)
	public static final int MAX_ACTORS = 256;
	public static final long AT_SEQ = 0x00;
	public static final long AT_COUNT = 0x04;
	public static final long AT_RECORDS = 0x40;
	public static final long ACTOR_RECORD_BYTES = 64;
	public static final int ACTOR_HOSTILE = 1;
	public static final int ACTOR_DEAD = 1 << 1;
	public static final int ACTOR_ESSENTIAL = 1 << 2;
	public static final int ACTOR_IN_COMBAT = 1 << 3;
	public static final int ACTOR_SOLID = 1 << 4;

	// Event ring (relative to OFF_EVENT_RING)
	public static final int EVENT_RING_ENTRIES = 512;
	public static final long ER_HEAD = 0x00;
	public static final long ER_TAIL = 0x40;
	public static final long ER_DATA = 0x80;
	public static final long EVENT_BYTES = 32;
	public static final int EV_HIT_ACTOR = 1;
	public static final int EV_PLAYER_DIED = 2; // formId = attacker, flags = DEATH_* (version 21)
	// What killed the player (EV_PLAYER_DIED's flags; DeathCause in the header).
	public static final int DEATH_OTHER = 0, DEATH_ATTACK = 1, DEATH_FALL = 2, DEATH_FIRE = 3, DEATH_DROWN = 4, DEATH_FREEZE = 5,
		DEATH_LIGHTNING = 6, DEATH_EXPLOSION = 7, DEATH_VOID = 8, DEATH_STARVE = 9, DEATH_IN_WALL = 10, DEATH_PROJECTILE = 11;
	public static final int EV_EXPLOSION = 3;
	public static final int EV_ARROW_STUCK = 4;
	public static final int EV_SKILL_USE = 5;
	public static final int EV_SWING = 6;
	public static final int EV_SET_TIME = 7; // report 89: Minecraft's time was set (/time): a = the hour for the other game
	// EV_SWING flags, low byte: what the look ended on (the tier of the held tool is in the next byte)
	public static final int SWING_AIR = 0;
	public static final int SWING_SURFACE = 1;
	public static final int SWING_ACTOR = 2;
	public static final int SWING_HELD = 3;
	public static final int SWING_ARROW = 4; // an arrow ended on the other game's collision: d its yaw, formId the bits of its pitch
	public static final int SWING_ARROW_EFFECT = 5; // an arrow of the game's landed on its world or a creature: a, b, c where; its kind << 8 (BotwArrows)
	public static final int ARROW_LIGHT = 15; // in its kind's place: no arrow, flint and steel used there
	// BOTW skills (ActorValue) Minecraft reports use of; weapon skills come from EV_HIT_ACTOR.
	public static final int SKILL_BLOCK = 9;
	public static final int SKILL_SMITHING = 10;
	public static final int SKILL_HEAVY_ARMOR = 11;
	public static final int SKILL_LIGHT_ARMOR = 12;
	public static final int HIT_CRITICAL = 1;
	public static final int HIT_PROJECTILE = 1 << 1;
	public static final int HIT_SWEEP = 1 << 2;
	public static final int HIT_FIRE = 1 << 3;
	public static final int WEAPON_UNARMED = 0;
	public static final int WEAPON_BLADE = 1;
	public static final int WEAPON_AXE = 2;
	public static final int WEAPON_BLUNT = 3;
	public static final int WEAPON_PIERCE = 4;
	public static final int WEAPON_ARROW = 5;
	public static final int WEAPON_PICK = 6;

	// World entities (relative to OFF_WORLD_ENTITIES)
	public static final int MAX_WORLD_ENTITIES = 160;
	public static final long WE_SEQ = 0x00;
	public static final long WE_COUNT = 0x04;
	public static final long WE_HAS_SELECTION = 0x08;
	public static final long WE_SEL_MIN = 0x0C;
	public static final long WE_SEL_MAX = 0x18;
	public static final long WE_RECORDS = 0x40;
	public static final long WORLD_ENTITY_BYTES = 96;
	public static final int WE_ARROW = 1;
	public static final int WE_ITEM = 2;
	public static final int WE_TRIDENT = 3;
	public static final int WE_BLOCK = 4;
	public static final int WE_CRACK = 5;
	public static final int WE_SHADOW = 6;

	// Render ring (relative to OFF_RENDER_RING)
	public static final long RR_HEAD = 0x00;
	public static final long RR_TAIL = 0x40;
	public static final long RR_DATA = 0x80;
	public static final long RR_DATA_BYTES = RENDER_RING_BYTES - RR_DATA;
	public static final int REN_PAD = 0;
	public static final int REN_ATLAS = 1;
	public static final int REN_SECTION = 2;
	public static final int REN_CLEAR_ALL = 3;
	public static final int REN_TEXTURE = 4;
	public static final int REN_AVATAR = 5;
	public static final int REN_SCENE = 6;
	public static final int REN_ATLAS_REGION = 7;
	public static final int REN_LIGHTS = 8;
	public static final int REN_RAGDOLL = 9;
	public static final int REN_SOLIDS = 10;
	public static final int REN_DUG = 11;
	public static final int PART_HEAD = 1, PART_BODY = 2, PART_RIGHT_ARM = 3, PART_LEFT_ARM = 4, PART_RIGHT_LEG = 5, PART_LEFT_LEG = 6;
	public static final int LIGHT_STEADY = 0, LIGHT_FLAME = 1, LIGHT_LAVA = 2;
	public static final int REN_VERTEX_BYTES = 32;

	// Header
	public static final long H_MAGIC = 0x00;
	public static final long H_VERSION = 0x04;
	public static final long H_BOTW_PID = 0x08;
	public static final long H_MC_PID = 0x0C;
	public static final long H_BOTW_HEARTBEAT = 0x10;
	public static final long H_MC_HEARTBEAT = 0x18;

	// BotwState (relative to OFF_SKY_STATE)
	public static final long SS_SEQ = 0x00;
	public static final long SS_FLAGS = 0x04;
	public static final long SS_WORLD_ID = 0x08;
	public static final long SS_COLLISION_EPOCH = 0x0C;
	public static final long SS_POS_X = 0x10;
	public static final long SS_POS_Y = 0x18;
	public static final long SS_POS_Z = 0x20;
	public static final long SS_YAW = 0x28;
	public static final long SS_PITCH = 0x2C;
	public static final long SS_TELEPORT_SEQ = 0x30;
	public static final long SS_VIEWPORT_W = 0x34;
	public static final long SS_VIEWPORT_H = 0x38;
	public static final long SS_GAME_HOUR = 0x3C;

	public static final int BOTW_IN_GAME = 1;
	public static final int BOTW_MENU_OPEN = 1 << 1;
	public static final int BOTW_LOADING = 1 << 2;
	public static final int BOTW_HOLD = 1 << 3; // BOTW: collision ahead is not ready; wait in place, keep keys and velocity

	// McState (relative to OFF_MC_STATE)
	public static final long MS_SEQ = 0x00;
	public static final long MS_FLAGS = 0x04;
	public static final long MS_X = 0x08;
	public static final long MS_Y = 0x10;
	public static final long MS_Z = 0x18;
	public static final long MS_YAW = 0x20;
	public static final long MS_PITCH = 0x24;
	public static final long MS_EYE_HEIGHT = 0x28;
	public static final long MS_SENSITIVITY = 0x2C;
	public static final long MS_TELEPORT_ACK = 0x30;
	public static final long MS_GUI_SCALE = 0x34;
	public static final long MS_FRAME_COUNTER = 0x38;
	public static final long MS_FOV = 0x40;
	public static final long MS_BOB_PHASE = 0x44;
	public static final long MS_BOB_AMOUNT = 0x48;
	public static final long MS_HEALTH = 0x4C; // BOTW bridge (was padding)
	public static final long MS_EYE_X = 0x50;
	public static final long MS_EYE_Y = 0x58;
	public static final long MS_EYE_Z = 0x60;
	public static final long MS_TICK_QPC = 0x68;
	public static final long MS_PREV_X = 0x70;
	public static final long MS_CUR_X = 0x88;
	public static final long MS_EYE_HEIGHT_O = 0xA0;
	public static final long MS_EYE_HEIGHT_T = 0xA4;
	public static final long MS_WALK_O = 0xA8;
	public static final long MS_WALK = 0xAC;
	public static final long MS_BOB_O = 0xB0;
	public static final long MS_BOB = 0xB4;
	public static final long MS_TICK_MS = 0xB8;
	public static final long MS_MAX_HEALTH = 0xBC; // BOTW bridge (was padding)
	public static final long MS_CAMERA_MODE = 0xC0;
	public static final long MS_CAMERA_DISTANCE = 0xC4;
	public static final long MS_HELD_RUNE = 0xC8; // BOTW bridge (version 14)
	public static final long MS_ABSORPTION = 0xCC; // BOTW bridge (version 18)
	public static final long MS_PUSH_X = 0xD0, MS_PUSH_Z = 0xD4; // BOTW bridge (version 22)

	public static final int MC_IN_WORLD = 1;
	public static final int MC_SCREEN_OPEN = 1 << 1;
	public static final int MC_ON_GROUND = 1 << 2;
	public static final int MC_SNEAKING = 1 << 3;
	public static final int MC_SPRINTING = 1 << 4;
	public static final int MC_DEAD = 1 << 5;
	public static final int MC_SWIMMING = 1 << 6;
	public static final int MC_FLYING = 1 << 7;
	public static final int MC_CLIMBING = 1 << 8; // BOTW bridge (version 20): going up a wall of the game's: this costs its stamina
	public static final int MC_POINTER = 1 << 9; // BOTW bridge: the arrow wheel is open: the mouse moves its pointer, not the look
	public static final int MC_GUARD = 1 << 10; // BOTW bridge (report 88, step 13): a shield of the game's is raised: Link guards
	public static final int MC_PARRY = 1 << 11; // and a click while it is up: the game's parry, for 150 ms
	public static final int MC_PUSHING = 1 << 12; // BOTW bridge: what stops the player's step can move (a boulder of the game's)

	// Overlay
	public static final long OC_STATE = 0x00;
	public static final long OC_FRAMES_PUBLISHED = 0x08;
	public static final int OVERLAY_DIRTY = 1 << 2;
	public static final long SLOT_HDR_SIZE = 0x40;
	public static final long SH_WIDTH = 0x00;
	public static final long SH_HEIGHT = 0x04;
	public static final long SH_FLAGS = 0x08;
	public static final long SH_FRAME_ID = 0x10;

	// Input ring (relative to OFF_INPUT_RING)
	public static final int INPUT_RING_ENTRIES = 4096;
	public static final long IR_HEAD = 0x00;
	public static final long IR_TAIL = 0x40;
	public static final long IR_DATA = 0x80;
	public static final int IN_KEY = 1;
	public static final int IN_MOUSE_BUTTON = 2;
	public static final int IN_SCROLL = 3;
	public static final int IN_CURSOR = 4;
	public static final int IN_TEXT = 5;
	public static final int IN_RELEASE_ALL = 6;

	// Collision ring (relative to OFF_COLLISION_RING)
	public static final long CR_HEAD = 0x00;
	public static final long CR_TAIL = 0x40;
	public static final long CR_DATA = 0x80;
	public static final long CR_DATA_BYTES = COLLISION_RING_BYTES - CR_DATA;
	public static final int COL_PAD = 0;
	public static final int COL_CLEAR = 1;
	public static final int COL_REGION = 2;
	public static final int COL_TRIS = 3;
	public static final int COL_BODY = 4; // BOTW bridge (version 16): one moving body, whole (ColBody + triangles)
	public static final int COL_BODY_HEADER_BYTES = 80;
	public static final int COL_BODY_GONE = 1;
	public static final int COL_TRI_BYTES = 40;
	public static final int TRI_STAIR_HELPER = 1;
	public static final int TRI_DIGGABLE = 2;
	public static final int TRI_GHOST = 4;
	public static final int TRI_TERRAIN = 8;
	public static final int TRI_NO_CLIMB = 32; // BOTW bridge (version 20): the game says its player cannot climb it
	public static final int TRI_LADDER = 16; // BOTW bridge (version 16): climbed as a Minecraft ladder
	public static final int TRI_MATERIAL_SHIFT = 8;
	// BOTW bridge (version 20): the game's own word for the triangle where its bridge knows it (TRI_USER_KNOWN): the wall
	// code (5 bits) and the material with the sub-material (10 bits).
	public static final int TRI_WALL_SHIFT = 16, TRI_USER_KNOWN = 1 << 21, TRI_USER_SHIFT = 22;
	// DigMaterial (botwcraft_protocol.h)
	public static final int DIG_NONE = 0, DIG_GRASS = 1, DIG_DIRT = 2, DIG_STONE = 3, DIG_COBBLE = 4, DIG_SNOW = 5, DIG_ICE = 6, DIG_SAND = 7,
		DIG_GRAVEL = 8, DIG_MUD = 9, DIG_OAK_LOG = 10, DIG_SPRUCE_LOG = 11, DIG_BIRCH_LOG = 12, DIG_PLANKS = 13, DIG_METAL = 14, DIG_GLASS = 15,
		DIG_ORGANIC = 16, DIG_CLOTH = 17, DIG_BONE = 18, DIG_WEB = 19, DIG_ASH = 20, DIG_BEDROCK = 21, DIG_MATERIAL_COUNT = 22;
	public static final int COL_REGION_HEADER_BYTES = 32;
	public static final int COL_BLOCK_BYTES = 80;
}
