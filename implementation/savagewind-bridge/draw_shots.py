"""Pictures of the screen as the player sees it (the runtime's own `shot` is taken before Minecraft's HUD is on it)."""
import ctypes
from PIL import ImageGrab
import session as s
ctypes.windll.user32.SetProcessDPIAware()


def shot(name): ImageGrab.grab().save(s.LAB / name)
