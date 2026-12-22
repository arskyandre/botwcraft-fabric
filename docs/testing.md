# Testing

A change is not done when it builds. It is run, and the pictures of the run are looked at: numbers alone have missed
faults that anyone would see.

## Your own game is left alone

`session.py` and `start.py` never write into your saves or settings.

- Tests work in `lab/` beside the scripts: `lab/save` is copied once from your saves, `lab/savagewind.ini` is made from your
  settings at each start. Playing works the same way in `play/`.
- Savage Wind itself writes its log and its shader cache into its own folder, as it always does.
- Start the game only through these scripts. `savagewind.exe` by itself, with whatever option, uses your real saves.

## Environment

| Variable | What |
|---|---|
| `BOTWCRAFT_DATA` | The folder to work in, instead of `lab` (the launcher sets it to `play`). |
| `BOTWCRAFT_HANDS_OFF=1` | A run beside your own work: no sound, and the mouse, the keyboard and the window in front stay yours. |
| `SAVAGEWIND_HOST_INPUT=99999999:key:F13:1` | Savage Wind takes keys as if its window had the focus, without having it. Set it in every hands-off test of the game's keys: without the focus Savage Wind treats them in another way, and such a test shows nothing. |
| `BOTWCRAFT_HEADLESS=1` | The same with no window at all. |
| `BOTWCRAFT_DISPLAY="2 NAME"` | The display for this run, as `savagewind.ini` names it. |

## The checks

Each starts the game, does its test and closes it. Close your own game and Minecraft first.

| Script | What it looks at |
|---|---|
| `link_check.py` | Link's place and the time of day in Minecraft; `/time set` in the game. |
| `ground_check.py` | The ground given to Minecraft lies under Link's feet. |
| `lead_check.py` | Steve leads: Link's body and the camera follow him. |
| `draw_check.py` | Minecraft's blocks in the game's picture. |
| `shadow_check.py` | The game's shadow layers with Steve's camera and with the game's own. |
| `rate_check.py 120` | Frame times at a limit: standing, turning, sprinting, beside enemies. |
| `survey.py` | Writes down the passes of one frame. |
| `peek.py` | Reads the running game's memory, for finding where things are. |

## The log and the words

The bridge writes `lab/bridge.log` (`play/bridge.log` when playing), one JSON object a line, each with the milliseconds
since the start and an `"event"`: `both` once a second (both players' places, who leads, the life), `mode`, `struck`,
`hurt_sent`, `swing`, `tool`, `water`, `pouch_request` and so on.

A test plays through the bridge, not through the real mouse and keyboard: lines written into the input file of the
working folder are done by the bridge.

| Line | What |
|---|---|
| `key N`, `down N`, `up N` | a key for Minecraft (SDL's key codes) |
| `mouse 1 1`, `mouse 1 0` | a mouse button down, up (1 left, 3 right) |
| `look <yaw> <pitch>` | where Steve looks |
| `text ...` | typed text, for a command in the chat |
| `host N 1`, `host N 0` | a key as the real keyboard gives it, so also the game's own keys (G, F7, M) |

`session.py`'s `do('press a')`, `do('shot name.png')` and `ask('teleport x y z')` go to Savage Wind's own debug port. Its
picture of the game is taken before Minecraft's HUD is drawn on it.

## Pitfalls that cost time

- Give the test's Steve resistance (`/effect give @s resistance 600 4 true`): bees and wolves end tests.
- Empty his hand first: a rune in the hand changes the view.
- A full pouch takes no more weapons. A test that gives weapons should look at how many there are.
- A Minecraft started by hand like a player's needs the Java options of Mojang's own launcher. Without
  `-XX:StackShadowPages=32` its shader libraries crash Java, at times, and it is gone without a word.
- One good run proves little when a fault comes only at times: start it several times.
- Teleport on or a little above the ground; under it, he falls.
- Test the thing that was asked for, not something beside it, and run the old library once for the "before" picture.
