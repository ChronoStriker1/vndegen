import os
import sys
import textwrap
import types

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
hook_path = os.path.join(root, "Packages", "VNDegenKit", "Sources", "EngineRenPy", "Support", "scripts", "zz_vndegen.rpy")

with open(hook_path) as f:
    lines = f.readlines()

start = next(i for i, l in enumerate(lines) if l.startswith("init 999 python in _vndegen:")) + 1
body = []
for line in lines[start:]:
    if line.strip() and not line.startswith("    "):
        break
    body.append(line)
source = textwrap.dedent("".join(body))

posted_pygame = []
posted_controller = []


class FakeEvent(object):
    def __init__(self, typ, **kwargs):
        self.type = typ
        for k, v in kwargs.items():
            setattr(self, k, v)


pygame = types.ModuleType("pygame")
pygame.KEYDOWN = 1
pygame.KEYUP = 2
pygame.MOUSEBUTTONDOWN = 3
pygame.MOUSEBUTTONUP = 4
pygame.TEXTINPUT = 5
pygame.K_z = ord("z")
pygame.event = types.SimpleNamespace(Event=FakeEvent, post=lambda ev: posted_pygame.append(ev))
pygame.mouse = types.SimpleNamespace(get_pos=lambda: (0, 0))
sys.modules["pygame"] = pygame

renpy = types.ModuleType("renpy")
renpy.ios = True
renpy.Keymap = lambda **kw: kw
renpy.display = types.ModuleType("renpy.display")
renpy.display.screen = types.SimpleNamespace(get_screen_variant=lambda name: None)


class FakeInput(object):
    def event(self, ev, x, y, st):
        return None


renpy.display.behavior = types.SimpleNamespace(Input=FakeInput, map_event=lambda ev, name: False)
renpy.display.interface = types.SimpleNamespace(keyboard_focused=True)


def orig_post_event(control, state, repeat):
    posted_controller.append((control, state, repeat))


renpy.display.controller = types.SimpleNamespace(post_event=orig_post_event)

renpy_persistent = types.ModuleType("renpy.persistent")


def orig_dumps(o, highest=False, bad_reduction_name=None):
    return b"orig"


renpy_persistent.dumps = orig_dumps
renpy.persistent = renpy_persistent
sys.modules["renpy"] = renpy
sys.modules["renpy.display"] = renpy.display
sys.modules["renpy.persistent"] = renpy_persistent


def run_game(buttons=None, renpy7=None):
    os.environ.pop("VNDEGEN_BUTTONS", None)
    os.environ.pop("VNDEGEN_RENPY7_GAME", None)
    os.environ.pop("VNDEGEN_DATA", None)
    os.environ.pop("VNDEGEN_WINDOW", None)
    os.environ.pop("VNDEGEN_PROBE", None)
    if buttons is not None:
        os.environ["VNDEGEN_BUTTONS"] = buttons
    if renpy7 is not None:
        os.environ["VNDEGEN_RENPY7_GAME"] = renpy7

    config = types.SimpleNamespace(
        keymap={},
        pad_bindings={"pad_a_press": ["dismiss"], "pad_a_release": [], "repeat_pad_a_press": []},
        underlay=[],
        periodic_callbacks=[],
        screen_width=1280,
        screen_height=720,
        has_quicksave=False,
        autosave_on_quit=False,
    )
    store = types.ModuleType("store")
    store.config = config
    store.renpy = renpy
    store._preferences = types.SimpleNamespace(fullscreen=False)
    store.Return = lambda v: v
    sys.modules["store"] = store
    exec(compile(source, hook_path, "exec"), {})


run_game(buttons="a=key:K_z", renpy7="1")
assert renpy_persistent.dumps is not orig_dumps
renpy.display.controller.post_event("a", "press", False)
assert len(posted_pygame) == 1 and posted_pygame[0].key == pygame.K_z

posted_pygame.clear()
posted_controller.clear()
run_game(buttons=None, renpy7=None)
assert renpy_persistent.dumps is orig_dumps, "persistent.dumps was not restored"
renpy.display.controller.post_event("a", "press", False)
assert posted_pygame == [], "previous game's button remap leaked into next game: %r" % (posted_pygame,)
assert posted_controller == [("a", "press", False)]
print("renpy reload: ok")
