#!/usr/bin/env python3
"""
Emberdeep asset generator.

Every graphic in the game is drawn here, either as hand-written pixel grids
(characters, monsters, items) or procedurally (dungeon tiles, UI pieces).
Running this script writes indexed BMP files plus Butano JSON descriptors
into ../graphics.

All sprites share one 8bpp palette and all backgrounds share another one, so
the game never has to juggle palettes at runtime.
"""

import json
import os
import random
import sys

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'graphics')

# ---------------------------------------------------------------------------
# Shared colour legend for hand-drawn sprites
# ---------------------------------------------------------------------------

LEGEND = {
    '.': None,
    'k': (22, 17, 28),      # outline
    'd': (58, 56, 70),      # dark grey
    'g': (108, 108, 122),   # grey
    'l': (170, 170, 184),   # light grey
    'w': (236, 236, 240),   # white
    's': (234, 184, 142),   # skin
    'S': (184, 122, 92),    # skin shadow
    'b': (124, 78, 44),     # brown
    'B': (76, 46, 28),      # dark brown
    't': (204, 168, 108),   # tan / leather light
    'y': (244, 204, 64),    # gold
    'Y': (178, 128, 30),    # dark gold
    'r': (206, 52, 52),     # red
    'R': (122, 24, 34),     # dark red
    'o': (238, 124, 40),    # orange
    'O': (255, 196, 90),    # light orange / flame core
    'G': (38, 98, 52),      # dark green
    'n': (78, 168, 70),     # green
    'N': (152, 222, 112),   # light green
    'u': (62, 102, 204),    # blue
    'U': (34, 50, 120),     # dark blue
    'c': (110, 206, 232),   # cyan
    'C': (200, 240, 255),   # pale cyan
    'p': (146, 74, 176),    # purple
    'P': (78, 40, 102),     # dark purple
    'm': (226, 112, 178),   # pink
    'e': (156, 166, 188),   # steel
    'E': (92, 98, 124),     # dark steel
    'h': (222, 212, 182),   # bone
    'H': (160, 148, 120),   # bone shadow
    'x': (255, 255, 160),   # glow
}


def grid(rows, extra=None):
    """Turn a list of strings into a 16x16 (or rows x width) RGBA image."""
    legend = dict(LEGEND)
    if extra:
        legend.update(extra)
    h = len(rows)
    w = max(len(r) for r in rows)
    img = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            col = legend.get(ch)
            if ch not in legend:
                raise ValueError('unknown legend char %r' % ch)
            if col is not None:
                img.putpixel((x, y), col + (255,))
    return img


def fit16(img):
    """Pad/crop a sprite grid to exactly 16x16 (anchored to bottom centre)."""
    out = Image.new('RGBA', (16, 16), (0, 0, 0, 0))
    ox = (16 - img.width) // 2
    oy = 16 - img.height
    out.paste(img, (ox, oy))
    return out


def bob(img):
    """Second idle frame: everything above the bottom 3 rows moves down 1px."""
    w, h = img.size
    out = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    feet = h - 3 if h == 16 else h - 6
    top = img.crop((0, 0, w, feet))
    bottom = img.crop((0, feet, w, h))
    out.paste(bottom, (0, feet))
    out.alpha_composite(top, (0, 1))
    return out


def scale2(img):
    return img.resize((img.width * 2, img.height * 2), Image.NEAREST)


def recolor(img, mapping):
    out = img.copy()
    px = out.load()
    for y in range(out.height):
        for x in range(out.width):
            p = px[x, y]
            if p[3] and p[:3] in mapping:
                px[x, y] = mapping[p[:3]] + (255,)
    return out


# ---------------------------------------------------------------------------
# Heroes
# ---------------------------------------------------------------------------

KNIGHT = [
    "................",
    "......kkkk......",
    ".....keeeek.....",
    "....keelleek....",
    "....kekkkkek..k.",
    "....keeeeeek.kek",
    ".....kEeeEk..kek",
    "....kuuuuuuk.kek",
    "...kuuwuuwuuk.ek",
    "...keuuwwuuekkyk",
    "...kskuuuuuksk..",
    "....kkUUUUkk.k..",
    ".....kUkkUk.....",
    ".....kEk.kEk....",
    "....kEEk.kEEk...",
    "....kkk...kkk...",
]

MAGE = [
    "........kk......",
    ".......kpk......",
    "......kppk......",
    ".....kpppk.....k",
    "....kppyppk...kc",
    "...kkkkkkkkk..kk",
    ".....kssssk...b.",
    ".....kskskk...b.",
    "....kppppppk..b.",
    "...kpppyypppk.b.",
    "...ksppyyppskkb.",
    "....kppppppk..b.",
    "....kPppppPk..b.",
    "....kPPppPPk....",
    "....kkPPPPkk....",
    ".....kk..kk.....",
]

ROGUE = [
    "................",
    "......kkkk......",
    ".....kddddk.....",
    "....kddddddk....",
    "....kdkssksk....",
    "....kdsssssk....",
    ".....kdSSSk.....",
    "....kGGddGGk....",
    "...kGGGddGGGk...",
    "...kGGGddGGGk.k.",
    "...ksGGddGGskek.",
    "....kkbyybkkkk..",
    ".....kdkkdk.....",
    ".....kBk.kBk....",
    "....kBBk.kBBk...",
    "....kkk...kkk...",
]

RANGER = [
    "................",
    "......kkkk....k.",
    ".....knnnnk..kbk",
    "....knnnnnrk.kbk",
    "....knssssnk.k.b",
    "....kssksskk.k.b",
    ".....kSSSSk..k.b",
    "....kbnnnnbk.k.b",
    "...ksbnnnnbsk..b",
    "...ksknnnnkskk.b",
    "....kkbyybkk.k.b",
    "....kGnnnnGk.kbk",
    ".....kGkkGk..kbk",
    ".....kbk.kbk..k.",
    "....kBBk.kBBk...",
    "....kkk...kkk...",
]

# ---------------------------------------------------------------------------
# Monsters (16x16)
# ---------------------------------------------------------------------------

RAT = [
    "................",
    "................",
    "................",
    "................",
    "................",
    "........kk......",
    "...kk..kggk.....",
    "..kmmkkgggkk....",
    "..kmkgggggggkk..",
    "...kggrgggggggk.",
    "..kgggggglggggk.",
    ".kmgggglllgggk..",
    "..kkkgllllgkkk..",
    "....kkkkkkkk.kk.",
    "....km.km...kmmk",
    "..............kk",
]

SLIME = [
    "................",
    "................",
    "................",
    "................",
    "................",
    ".......kk.......",
    "......kNNk......",
    ".....kNNnnk.....",
    "....kNnnnnnk....",
    "...kNnwknwknk...",
    "...knnkknkknk...",
    "..kNnnnnnnnnGk..",
    "..knnnnnnnnnGk..",
    ".kNnnnnnnnnGGGk.",
    ".kGGnnnnnnGGGGk.",
    "..kkkkkkkkkkkk..",
]

KOBOLD = [
    "...........k....",
    "..........kek...",
    "......kkk..k....",
    ".....koook.k....",
    "....kooooook....",
    "...kowkooook....",
    "....kooooobk....",
    ".....kkoook.k...",
    "....kbbtbbk.k...",
    "...kobbtbbok.k..",
    "...kokbbbbkkok..",
    "....k.kbbk..k...",
    ".....kokkok.k...",
    ".....kok.kok....",
    "....kook.kook...",
    "....kkk...kkk...",
]

BAT = [
    "................",
    "................",
    "................",
    "kk............kk",
    "kPk..k....k..kPk",
    "kPPk.kk..kk.kPPk",
    "kPpPkkpkkpkkPpPk",
    ".kPppkppppkppPk.",
    ".kPpppprrppppPk.",
    "..kPppppppppPk..",
    "..kPPkpwwpkPPk..",
    "...kk.kppk.kk...",
    "......kkkk......",
    "................",
    "................",
    "................",
]

GOBLIN = [
    "................",
    ".......kk.......",
    "......kxyk......",
    ".....kkYYkk.....",
    "....kEEEEEEk....",
    "..kkkEEEEEEkkk..",
    "..knkkkkkkkknk..",
    "...knnrnnrnnk...",
    "....knnnnnnk....",
    ".....knkknk.kk..",
    "....kbbbbbbkbbk.",
    "...knbbBBbbnkbk.",
    "....kkbbbbkkkk..",
    ".....kGkkGk.....",
    "....kGGk.kGGk...",
    "....kkk...kkk...",
]

SPIDER = [
    "................",
    "................",
    "................",
    "................",
    "..k..........k..",
    ".kdk..kkkk..kdk.",
    "..kdkkddddkkdk..",
    "...kdddddddddk..",
    ".kkkddrdrdddkkk.",
    "kdk.kddddddk.kdk",
    "k..kddkddkddk..k",
    "..kdk.kddk.kdk..",
    ".kdk...kk...kdk.",
    ".kk..........kk.",
    "................",
    "................",
]

SKELETON = [
    "................",
    "......kkkk......",
    ".....khhhhk.....",
    "....khhhhhhk....",
    "....khkkhkkk....",
    "....khhhhhhk....",
    ".....khkhkk..k..",
    "......kkkk..kek.",
    "....khkhhkhkkek.",
    "...khk.hh.khkek.",
    "...kk.khhk.kkyk.",
    "......khhk..k...",
    ".....khkkhk.....",
    ".....khk.khk....",
    "....khhk.khhk...",
    "....kkk...kkk...",
]

GHOST = [
    "................",
    "......kkkk......",
    ".....kCCCCk.....",
    "....kCCCCCCk....",
    "...kCCkkCkkCk...",
    "...kCCkkCkkCk...",
    "...kCCCCCCCCk...",
    "...kCcCkkCCcCk..",
    "..kCCcCCCCCcCk..",
    "..kCcCCCCCCcCk..",
    "..kCcccCCCcccCk.",
    "..kcccccccccck..",
    "...kccccccccck..",
    "...kcckcckcck...",
    "....kk.kk.kk....",
    "................",
]

CULTIST = [
    "................",
    "......kkkk......",
    ".....kRrrRk.....",
    "....kRrrrrRk....",
    "....krkkkkrk....",
    "....krkxkxrk....",
    "....kRkkkkRk....",
    "....kRrrrrRk....",
    "...kRrryyrrRk...",
    "..kxkrrrrrrkxk..",
    "..kOkrrrrrrkOk..",
    "...k.kRrrRk.k...",
    "....kRrrrrRk....",
    "....kRRrrRRk....",
    "...kRRRRRRRRk...",
    "...kkkkkkkkkk...",
]

IMP = [
    "................",
    ".k..........k...",
    ".kk..kkkkk.kk...",
    "..kkkrrrrrkk....",
    "...krrrrrrrk....",
    "...krykrykrk..k.",
    "...krrrrrrrk.krk",
    "....krwkwrk..k.k",
    ".kk.kkrrrkk..k..",
    "kRRkrrrrrrrk.k..",
    "kRRRkrrrrrrkk...",
    ".kRRkrrrrrk.....",
    "..kk.krrrk......",
    ".....kr.rk......",
    "....krk.krk.....",
    "....kk...kk.....",
]

SALAMANDER = [
    "................",
    "................",
    "................",
    "................",
    "...........kkk..",
    "..........kooyk.",
    ".........koookOk",
    ".kk.....kooooook",
    "kOok...kooyoyok.",
    ".kook.kooooook..",
    "..kooooyooyook..",
    "...koooooooook..",
    "....kokkkkkok...",
    "...kok....kok...",
    "...kk.....kk....",
    "................",
]

HELLHOUND = [
    "................",
    "................",
    "................",
    "..........k.k...",
    ".........kokok..",
    "...kk...kodddkk.",
    "..kOok.kdddddyk.",
    "...kook.kdddddkk",
    "....kodddddddrk.",
    "...kdddddddddk..",
    "..koddddddddk...",
    "..kdddddddddk...",
    "..kdkkdkkdkdk...",
    "..kdk.kdkkdk....",
    "..kk..kk.kk.....",
    "................",
]

# Bosses: 16x16 designs that are shown at double size.

SLIME_KING = [
    "....k.k.k.k.....",
    "....kykykyk.....",
    "....kyyyyyk.....",
    ".....kkkkk......",
    ".....kNNNk......",
    "....kNNnnnk.....",
    "...kNnnnnnnk....",
    "..kNnwwknwwnk...",
    "..knnwkknwknnk..",
    ".kNnnnnnnnnnGk..",
    ".knnnkkkkknnGk..",
    "kNnnnnnnnnnGGGk.",
    "knnnnnnnnnnGGGk.",
    "kGnnnnnnnnGGGGk.",
    "kGGGnnnnnGGGGk..",
    ".kkkkkkkkkkkkk..",
]

GOLEM = [
    "................",
    ".....kkkkkk.....",
    "....keeeeeek....",
    "....kecceccek...",
    "....keeeeeek....",
    "..kkkEeeeeEkkk..",
    ".keeekEEEEkeeek.",
    "keeeeeeeeeeeeeek",
    "keEkeeeyyeeekEek",
    "keEkeeeeeeeekEek",
    "kEEkEeeeeeeEkEEk",
    ".kk.kEeeeeEk.kk.",
    "....keeEEeek....",
    "...keeek.keeek..",
    "...kEEEk.kEEEk..",
    "...kkkkk.kkkkk..",
]

LICH = [
    "....k.k..k.k....",
    "....kykkkyk.....",
    "....kyyyyyyk....",
    "....khhhhhhk....",
    "....khkkhkkk....",
    "....khxkhxkk....",
    ".....khhhhk.....",
    "...kkPkhkhkPkk..",
    "..kPPPkkkkPPPPk.",
    ".kxkPpppppppPkck",
    ".kOkpppyyppppkpk",
    "..k.kppyyppPkkk.",
    "....kPpppppPk...",
    "...kPPpppppPPk..",
    "..kPPPPPPPPPPPk.",
    "..kkkkkkkkkkkkk.",
]

WYRM = [
    "........kk......",
    ".......kRRk...kk",
    "......kRrrRk.kok",
    ".....kRrrrrRkkok",
    "....kRrrrrrrRRk.",
    "...kRrkyrrrrrrk.",
    "..kRrrkkrrrrrRk.",
    ".kRrrrrrrrrrRk..",
    "kRrrrwwrrrrRk...",
    "kRrkkrwrrrRRk...",
    ".kk.kRrrrRRRRk..",
    "...kOkrrrRRRRk..",
    "..kOOokrrrRRRRk.",
    "..kOoookrrrRRRk.",
    ".kOoOooOkrrRRRk.",
    ".kkkkkkkkkkkkkk.",
]

# ---------------------------------------------------------------------------
# Items (16x16)
# ---------------------------------------------------------------------------

ITEM_DAGGER = [
    "................",
    "................",
    "................",
    "...........kk...",
    "..........klk...",
    ".........klwk...",
    "........klwk....",
    ".......klwk.....",
    "......klwk......",
    "...kk.kwk.......",
    "...kykkk........",
    "....kyk.........",
    "...kbkyk........",
    "..kbk.kk........",
    "..kk............",
    "................",
]

ITEM_SWORD = [
    "............kk..",
    "...........klk..",
    "..........klwk..",
    ".........klwk...",
    "........klwk....",
    ".......klwk.....",
    "......klwk......",
    ".....klwk.......",
    "..kk.kwk........",
    "..kykkk.........",
    "...kyk..........",
    "..kbkyk.........",
    ".kbk.kk.........",
    ".kk.............",
    "................",
    "................",
]

ITEM_MACE = [
    "................",
    "..........k.k...",
    ".........kekek..",
    "........keeeek..",
    ".......kkeeEekk.",
    "........keEEk...",
    ".......kbkkk.k..",
    "......kbk.......",
    ".....kbk........",
    "....kbk.........",
    "...kbk..........",
    "..kBk...........",
    "..kk............",
    "................",
    "................",
    "................",
]

ITEM_AXE = [
    "................",
    "........kkk.....",
    ".......klwek....",
    "......klweEk....",
    "......kwbkEk....",
    "......kkbkek....",
    ".......kbkk.....",
    "......kbk.......",
    ".....kbk........",
    "....kbk.........",
    "...kbk..........",
    "..kBk...........",
    "..kk............",
    "................",
    "................",
    "................",
]

ITEM_SPEAR = [
    "............kk..",
    "...........kwk..",
    "..........klek..",
    ".........kelk...",
    "........kbkk....",
    ".......kbk......",
    "......kbk.......",
    ".....kbk........",
    "....kbk.........",
    "...kbk..........",
    "..kbk...........",
    ".kBk............",
    ".kk.............",
    "................",
    "................",
    "................",
]

ITEM_GREATSWORD = [
    "...........kkk..",
    "..........klwk..",
    ".........klwlk..",
    "........klwlk...",
    ".......klwlk....",
    "......klwlk.....",
    ".....klwlk......",
    "..k.klwlk.......",
    "..kykwlk........",
    "...kykk.........",
    "..kbkyk.........",
    ".kbk.kyk........",
    "kbk...k.........",
    "kk..............",
    "................",
    "................",
]

ITEM_STAFF = [
    "............kk..",
    "...........kck..",
    "..........kcwk..",
    "..........kkk...",
    ".........kbk....",
    "........kbk.....",
    ".......kbk......",
    "......kbk.......",
    ".....kbk........",
    "....kbk.........",
    "...kbk..........",
    "..kBk...........",
    "..kk............",
    "................",
    "................",
    "................",
]

ITEM_ROBE = [
    "................",
    "................",
    ".....kk..kk.....",
    "....kppkkppk....",
    "...kpppyyppk....",
    "..kpppppppppk...",
    "..kpkpppppkpk...",
    "..kk.kpppk.kk...",
    ".....kpppk......",
    "....kpppppk.....",
    "....kpPpPpk.....",
    "...kppPpPppk....",
    "...kkkkkkkkk....",
    "................",
    "................",
    "................",
]

ITEM_LEATHER = [
    "................",
    "................",
    ".....kk..kk.....",
    "....kbbkkbbk....",
    "...kbbbttbbbk...",
    "..kbbbbttbbbbk..",
    "..kbkbbttbbkbk..",
    "..kk.kbbbbk.kk..",
    ".....kbttbk.....",
    ".....kbbbbk.....",
    ".....kBBBBk.....",
    ".....kkkkkk.....",
    "................",
    "................",
    "................",
    "................",
]

ITEM_CHAIN = [
    "................",
    "................",
    ".....kk..kk.....",
    "....keekkeek....",
    "...kelelelelk...",
    "..kelelelelelk..",
    "..kekelelelkek..",
    "..kk.kelelk.kk..",
    ".....klelek.....",
    ".....kelelk.....",
    ".....kEEEEk.....",
    ".....kkkkkk.....",
    "................",
    "................",
    "................",
    "................",
]

ITEM_PLATE = [
    "................",
    "................",
    "....kkk..kkk....",
    "...keeekkeeek...",
    "..keewweeeeEEk..",
    "..kewweeeeeeEk..",
    "..keekeeeeekEk..",
    "..kk.keeeek.kk..",
    ".....kyeeyk.....",
    ".....keeeek.....",
    ".....kEEEEk.....",
    ".....kkkkkk.....",
    "................",
    "................",
    "................",
    "................",
]

ITEM_POTION = [  # 'X' = liquid, 'Z' = liquid highlight
    "................",
    "................",
    "......kkkk......",
    "......kbbk......",
    "......kkkk......",
    ".......kk.......",
    "......kwlk......",
    ".....kwllkk.....",
    "....kwXXXXXk....",
    "...kwXZXXXXXk...",
    "...kXZXXXXXXk...",
    "...kXXXXXXXXk...",
    "....kXXXXXXk....",
    ".....kkkkkk.....",
    "................",
    "................",
]

ITEM_SCROLL = [  # 'X' marks rune area pixels are drawn on top later
    "................",
    "................",
    "..kkkkkkkkkkk...",
    ".kttttttttttHk..",
    ".kHkkkkkkkkkHk..",
    "..khhhhhhhhhk...",
    "..khhhhhhhhhk...",
    "..khhhhhhhhhk...",
    "..khhhhhhhhhk...",
    "..khhhhhhhhhk...",
    "..khhhhhhhhhk...",
    ".kkkkkkkkkkkkk..",
    ".kttttttttttHk..",
    "..kkkkkkkkkkk...",
    "................",
    "................",
]

RUNES = [
    ["X.X.X", ".XXX.", "..X..", "..X.."],
    ["XXXX.", "X..X.", "XXXX.", "X..XX"],
    ["..X..", ".X.X.", "X...X", "XXXXX"],
    ["X...X", ".X.X.", "..X..", "XXXXX"],
    ["XXXXX", "..X..", ".X.X.", "X...X"],
    ["X.X.X", "X.X.X", "XXXXX", "..X.."],
    [".XXX.", "X...X", ".XXX.", "..X.."],
    ["XX.XX", ".X.X.", ".X.X.", "XX.XX"],
]

ITEM_WAND = [  # 'X' tip colour
    "................",
    "................",
    "...........kk...",
    "..........kXXk..",
    ".........kXwXk..",
    ".........kkXk...",
    "........kbkk....",
    ".......kbk......",
    "......kbk.......",
    ".....kbk........",
    "....kyk.........",
    "...kbk..........",
    "..kbk...........",
    "..kk............",
    "................",
    "................",
]

ITEM_RING = [  # 'X' gem
    "................",
    "................",
    "................",
    "................",
    "......kkkk......",
    ".....kXXwXk.....",
    ".....kXXXXk.....",
    "....kykkkkyk....",
    "...kyk....kyk...",
    "...kyk....kYk...",
    "...kyk....kYk...",
    "....kyk..kYk....",
    ".....kyyYYk.....",
    "......kkkk......",
    "................",
    "................",
]

ITEM_RATION = [
    "................",
    "................",
    "................",
    "................",
    "......kkkk......",
    "....kktttbkk....",
    "...kttttttbbk...",
    "..kttyttttyttk..",
    "..kttttttttttk..",
    "..kbbbbbbbbbbk..",
    "..kwwwwwwwwwwk..",
    "..kllllllllllk..",
    "...kkkkkkkkkk...",
    "................",
    "................",
    "................",
]

ITEM_MEAT = [
    "................",
    "................",
    "................",
    "......kkkk......",
    ".....krrrrk.....",
    "....krrmrrrk....",
    "....krmrrrrk....",
    "....krrrrrRk....",
    ".....krrrRk.....",
    "......kRRkk.....",
    ".......khk......",
    "......khkhk.....",
    ".....khk.kk.....",
    ".....kk.........",
    "................",
    "................",
]

ITEM_GOLD = [
    "................",
    "................",
    "................",
    "................",
    "................",
    "................",
    "........kkk.....",
    ".......kyyyk....",
    "....kkkkYYYk....",
    "...kyyyYkkk.....",
    "..kkYYYkyyyk....",
    ".kyyykkkYYYkk...",
    ".kYYYkyyykkyyk..",
    "..kkkkYYYkkYYk..",
    "......kkk..kk...",
    "................",
]

ITEM_DART = [
    "................",
    "................",
    "................",
    "................",
    ".........kk.....",
    "........klk.....",
    ".......klk......",
    "...kk.klk.......",
    "...krkek........",
    "....krk.........",
    "...krkrk........",
    "...kk.kk........",
    "................",
    "................",
    "................",
    "................",
]

ITEM_KNIFE = [
    "................",
    "................",
    "................",
    "................",
    "..........kk....",
    ".........kwk....",
    "........kwlk....",
    ".......kwlk.....",
    "......kwlk......",
    "....kkklk.......",
    ".....kEk........",
    "....kEkk........",
    "....kk..........",
    "................",
    "................",
    "................",
]

ITEM_HEART = [
    "................",
    "................",
    "................",
    "...kkk...kkk....",
    "..kOork.koork...",
    ".kOxoorkooorrk..",
    ".kOxoooooooorRk.",
    ".koooooooooorRk.",
    "..koooooooorRk..",
    "...kooooooorRk..",
    "....koooorRRk...",
    ".....koorRRk....",
    "......korRk.....",
    ".......kRk......",
    "........k.......",
    "................",
]

ITEM_KEY = [
    "................",
    "................",
    "................",
    "................",
    "...kkk..........",
    "..kyyyk.........",
    ".kykkkyk........",
    ".kyk.kykkkkkkk..",
    ".kykkkyyyyyyyyk.",
    "..kyyykkkkykyk..",
    "...kkk....kkk...",
    "................",
    "................",
    "................",
    "................",
    "................",
]

ITEM_SEED = [
    "................",
    "................",
    "................",
    "................",
    "................",
    "........kk......",
    ".......kNnk.....",
    "......kNnGk.....",
    ".....kkkkk......",
    "....kbtbbk......",
    "....ktbbBk......",
    "....kbbBBk......",
    ".....kkkk.......",
    "................",
    "................",
    "................",
]

# ---------------------------------------------------------------------------
# Effects / UI sprites (16x16)
# ---------------------------------------------------------------------------

FX_CURSOR = [
    "kkkkk......kkkkk",
    "kyyyk......kyyyk",
    "kyk..........kyk",
    "kyk..........kyk",
    "kk............kk",
    "................",
    "................",
    "................",
    "................",
    "................",
    "................",
    "kk............kk",
    "kyk..........kyk",
    "kyk..........kyk",
    "kyyyk......kyyyk",
    "kkkkk......kkkkk",
]

FX_HIT = [
    "................",
    "................",
    "................",
    ".......k........",
    "..k...kwk...k...",
    "...k..kwk..k....",
    "....k.kwk.k.....",
    ".....kwwwk......",
    "..kkkwwxwwkkk...",
    ".....kwwwk......",
    "....k.kwk.k.....",
    "...k..kwk..k....",
    "..k...kwk...k...",
    ".......k........",
    "................",
    "................",
]

FX_BOLT = [  # 'X' colour, 'Z' core
    "................",
    "................",
    "................",
    "................",
    "................",
    "......XXXX......",
    ".....XXZZXX.....",
    ".....XZZZZX.....",
    ".....XZZZZX.....",
    ".....XXZZXX.....",
    "......XXXX......",
    "................",
    "................",
    "................",
    "................",
    "................",
]

FX_FLAME_A = [
    "................",
    "................",
    ".......r........",
    "......ror.......",
    "......roor......",
    ".....roOor..r...",
    "..r..rooOor.ro..",
    "..ro.rrOOOorroo.",
    ".roorooOxOOoroor",
    ".roOooOxxxOoooOr",
    "rooOOOxxxxOOOOor",
    "roOOxxxxxxxxOOor",
    ".rooOOxxxxOOOor.",
    "..rrooOOOOoorr..",
    "....rrrrrrrr....",
    "................",
]

FX_GAS = [  # 'X' gas colour, dithered
    "................",
    "....X.X.X.......",
    "...X.X.X.X.X....",
    "..X.X.X.X.X.X...",
    ".X.X.X.X.X.X.X..",
    "X.X.X.X.X.X.X.X.",
    ".X.X.X.X.X.X.X.X",
    "X.X.X.X.X.X.X.X.",
    ".X.X.X.X.X.X.X.X",
    "X.X.X.X.X.X.X.X.",
    ".X.X.X.X.X.X.X.X",
    "..X.X.X.X.X.X.X.",
    "...X.X.X.X.X.X..",
    "....X.X.X.X.X...",
    "......X.X.X.....",
    "................",
]

FX_ALERT = [
    "................",
    ".......kk.......",
    "......kyyk......",
    "......kyyk......",
    "......kyyk......",
    "......kyyk......",
    ".......kk.......",
    "......kyyk......",
    ".......kk.......",
    "................",
    "................",
    "................",
    "................",
    "................",
    "................",
    "................",
]

FX_SLEEP = [
    "................",
    ".........kkkk...",
    "..........kck...",
    ".........kck....",
    "........kkkkk...",
    "....kkk.........",
    ".....kk.........",
    "....kkk.........",
    "................",
    "................",
    "................",
    "................",
    "................",
    "................",
    "................",
    "................",
]

FX_WEB = [
    "l......l......l.",
    ".l.....l.....l..",
    "..l....l....l...",
    "...llllllllll...",
    "...ll..l...ll...",
    "...l.l.l..l.l...",
    "lllllllllllllll.",
    "...l.l.l..l.l...",
    "...ll..l...ll...",
    "...llllllllll...",
    "..l....l....l...",
    ".l.....l.....l..",
    "l......l......l.",
    "................",
    "................",
    "................",
]


def selector32():
    img = Image.new('RGBA', (32, 32), (0, 0, 0, 0))
    y = LEGEND['y'] + (255,)
    k = LEGEND['k'] + (255,)
    for i in range(24):
        for (x0, y0) in ((4 + i, 4), (4 + i, 27), (4, 4 + i), (27, 4 + i)):
            img.putpixel((x0, y0), y)
    for i in range(22):
        for (x0, y0) in ((5 + i, 5), (5 + i, 26), (5, 5 + i), (26, 5 + i)):
            img.putpixel((x0, y0), k)
    return img


POTION_COLOURS = [
    ((206, 52, 52), (255, 140, 130)),     # crimson
    ((62, 102, 204), (140, 180, 255)),    # azure
    ((50, 160, 90), (150, 230, 160)),     # jade
    ((230, 170, 40), (255, 230, 140)),    # amber
    ((146, 74, 176), (210, 150, 236)),    # violet
    ((220, 220, 210), (255, 255, 255)),   # ivory
    ((44, 40, 52), (110, 104, 128)),      # onyx
    ((238, 120, 90), (255, 190, 160)),    # coral
]

WAND_COLOURS = [
    (244, 204, 64),    # sparks
    (110, 206, 232),   # frost
    (146, 74, 176),    # blink
    (238, 124, 40),    # fire
    (78, 168, 70),     # poison
]

RING_COLOURS = [
    (206, 52, 52),     # vitality
    (110, 206, 232),   # evasion
    (78, 168, 70),     # accuracy
    (146, 74, 176),    # shadows
]

BOLT_COLOURS = [
    ((244, 204, 64), (255, 255, 200)),   # spark
    ((110, 206, 232), (230, 250, 255)),  # frost
    ((146, 74, 176), (226, 170, 250)),   # shadow
    ((238, 124, 40), (255, 230, 120)),   # fire
    ((78, 168, 70), (190, 250, 160)),    # poison
]

GAS_COLOURS = [
    (110, 190, 60),    # toxic
    (226, 112, 178),   # paralysis
    (150, 150, 170),   # smoke/steam
]


def item_images():
    """Returns ordered list of (name, image) for items.bmp."""
    out = []

    def add(name, rows, extra=None):
        out.append((name, fit16(grid(rows, extra))))

    add('dagger', ITEM_DAGGER)
    add('sword', ITEM_SWORD)
    add('mace', ITEM_MACE)
    add('axe', ITEM_AXE)
    add('spear', ITEM_SPEAR)
    add('greatsword', ITEM_GREATSWORD)
    add('staff', ITEM_STAFF)
    add('robe', ITEM_ROBE)
    add('leather', ITEM_LEATHER)
    add('chain', ITEM_CHAIN)
    add('plate', ITEM_PLATE)
    for i, (c, hi) in enumerate(POTION_COLOURS):
        add('potion%d' % i, ITEM_POTION, {'X': c, 'Z': hi})
    for i, rune in enumerate(RUNES):
        img = grid(ITEM_SCROLL)
        for ry, row in enumerate(rune):
            for rx, ch in enumerate(row):
                if ch == 'X':
                    img.putpixel((5 + rx, 6 + ry), LEGEND['R'] + (255,))
        out.append(('scroll%d' % i, fit16(img)))
    for i, c in enumerate(WAND_COLOURS):
        add('wand%d' % i, ITEM_WAND, {'X': c})
    for i, c in enumerate(RING_COLOURS):
        add('ring%d' % i, ITEM_RING, {'X': c})
    add('ration', ITEM_RATION)
    add('meat', ITEM_MEAT)
    add('gold', ITEM_GOLD)
    add('dart', ITEM_DART)
    add('knife', ITEM_KNIFE)
    add('heart', ITEM_HEART)
    add('key', ITEM_KEY)
    add('seed', ITEM_SEED)
    return out


def fx_images():
    out = []

    def add(name, rows, extra=None):
        out.append((name, fit16(grid(rows, extra))))

    add('cursor', FX_CURSOR)
    add('hit', FX_HIT)
    for i, (c, core) in enumerate(BOLT_COLOURS):
        add('bolt%d' % i, FX_BOLT, {'X': c, 'Z': core})
    flame = grid(FX_FLAME_A)
    out.append(('flame0', flame))
    out.append(('flame1', flame.transpose(Image.FLIP_LEFT_RIGHT)))
    for i, c in enumerate(GAS_COLOURS):
        add('gas%d' % i, FX_GAS, {'X': c})
    add('alert', FX_ALERT)
    add('sleep', FX_SLEEP)
    add('web', FX_WEB)
    return out


# ---------------------------------------------------------------------------
# Procedural dungeon tiles
# ---------------------------------------------------------------------------

TILE_NAMES = [
    'void', 'floor', 'floor_alt', 'floor_alt2', 'wall_top', 'wall_face',
    'wall_deco', 'door', 'door_open', 'stairs_down', 'stairs_up', 'liquid',
    'grass', 'tall_grass', 'trap', 'trap_used', 'statue', 'embers',
    'pedestal', 'bookshelf', 'liquid2', 'locked_door',
]

ZONES = [
    {   # Cellars: cool blue-grey stone, clear water
        'floor': [(46, 46, 58), (58, 59, 74), (70, 72, 90), (84, 86, 106)],
        'mortar': (32, 31, 40),
        'wall': [(70, 74, 96), (92, 96, 122), (116, 120, 148), (144, 148, 176)],
        'walltop': [(30, 30, 40), (40, 41, 54), (52, 54, 70)],
        'liquid': [(30, 64, 120), (44, 88, 156), (80, 130, 200), (150, 190, 236)],
        'grass': [(40, 90, 44), (64, 130, 56), (110, 176, 80)],
        'wood': [(70, 44, 26), (110, 70, 40), (150, 100, 56)],
        'accent': (196, 140, 60),
        'deco': 'torch',
        'statue': 'statue',
    },
    {   # Mines: warm brown earth, timber supports
        'floor': [(54, 40, 30), (70, 52, 38), (86, 64, 46), (104, 78, 56)],
        'mortar': (36, 26, 20),
        'wall': [(92, 66, 44), (116, 84, 56), (140, 104, 70), (170, 130, 90)],
        'walltop': [(36, 26, 20), (48, 35, 26), (62, 46, 34)],
        'liquid': [(30, 60, 80), (40, 84, 104), (70, 120, 140), (140, 180, 190)],
        'grass': [(70, 84, 40), (100, 116, 50), (150, 160, 70)],
        'wood': [(64, 40, 22), (104, 66, 36), (146, 98, 54)],
        'accent': (120, 200, 230),
        'deco': 'crystal',
        'statue': 'minecart',
    },
    {   # Crypt: violet stone, foul green water
        'floor': [(44, 38, 52), (56, 48, 66), (70, 60, 82), (86, 74, 100)],
        'mortar': (30, 25, 36),
        'wall': [(72, 62, 92), (94, 82, 118), (118, 104, 146), (148, 132, 176)],
        'walltop': [(28, 22, 34), (38, 31, 46), (50, 42, 60)],
        'liquid': [(30, 66, 44), (44, 92, 56), (80, 130, 70), (150, 196, 110)],
        'grass': [(60, 80, 70), (84, 110, 90), (130, 156, 120)],
        'wood': [(54, 36, 40), (86, 56, 60), (120, 82, 84)],
        'accent': (130, 220, 130),
        'deco': 'skull',
        'statue': 'tomb',
    },
    {   # Magma halls: basalt and lava
        'floor': [(40, 30, 30), (54, 40, 38), (68, 50, 46), (84, 62, 56)],
        'mortar': (26, 18, 18),
        'wall': [(70, 46, 42), (92, 60, 52), (118, 78, 64), (146, 100, 80)],
        'walltop': [(26, 18, 18), (36, 25, 24), (48, 34, 32)],
        'liquid': [(150, 30, 20), (210, 70, 20), (246, 140, 40), (255, 220, 120)],
        'grass': [(90, 70, 50), (120, 92, 60), (160, 124, 80)],
        'wood': [(50, 32, 28), (80, 50, 40), (110, 72, 56)],
        'accent': (255, 160, 40),
        'deco': 'vent',
        'statue': 'obelisk',
    },
]

UI_COLOURS = [
    (0, 0, 0),        # 0 placeholder (transparent)
    (18, 14, 22),     # panel fill
    (52, 44, 60),     # panel inner border
    (130, 110, 90),   # panel bright border
    (210, 180, 120),  # panel highlight
    (40, 10, 14),     # bar empty
    (200, 40, 40),    # hp
    (255, 110, 100),  # hp highlight
    (220, 180, 40),   # xp
    (255, 236, 140),  # xp highlight
    (60, 140, 220),   # mana / charge
    (12, 10, 14),     # bar outline
    (90, 200, 90),    # green bar
    (8, 6, 10),       # near black (used for opaque black)
]


class Canvas:
    def __init__(self, seed):
        self.img = Image.new('RGB', (16, 16), (0, 0, 0))
        self.rng = random.Random(seed)

    def px(self, x, y, c):
        if 0 <= x < 16 and 0 <= y < 16:
            self.img.putpixel((x, y), c)

    def get(self, x, y):
        return self.img.getpixel((x, y))

    def rect(self, x0, y0, x1, y1, c):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.px(x, y, c)


def draw_floor(cv, z, variant):
    f = z['floor']
    m = z['mortar']
    cv.rect(0, 0, 15, 15, m)
    # four irregular flagstones
    stones = [(0, 0, 7, 6), (8, 0, 15, 8), (0, 7, 6, 15), (7, 9, 15, 15)]
    if variant == 1:
        stones = [(0, 0, 10, 5), (11, 0, 15, 10), (0, 6, 4, 15), (5, 6, 10, 15), (11, 11, 15, 15)]
    for (x0, y0, x1, y1) in stones:
        base = cv.rng.choice([1, 1, 2])
        for y in range(y0, y1):
            for x in range(x0, x1):
                r = cv.rng.random()
                c = f[base]
                if r < 0.12:
                    c = f[base - 1]
                elif r > 0.9:
                    c = f[min(base + 1, 3)]
                cv.px(x, y, c)
        # bevel highlight
        for x in range(x0, x1):
            cv.px(x, y0, f[min(base + 1, 3)])
        for y in range(y0, y1):
            cv.px(x0, y, f[min(base + 1, 3)])
    if variant == 2:
        # cracks and pebbles
        x, y = cv.rng.randint(3, 6), cv.rng.randint(3, 6)
        for _ in range(9):
            cv.px(x, y, m)
            x += cv.rng.choice([0, 1, 1])
            y += cv.rng.choice([0, 1])
        for _ in range(4):
            px, py = cv.rng.randint(1, 14), cv.rng.randint(1, 14)
            cv.px(px, py, f[3])
            cv.px(px + 1, py + 1, m)


def draw_wall_top(cv, z):
    t = z['walltop']
    for y in range(16):
        for x in range(16):
            r = cv.rng.random()
            cv.px(x, y, t[0] if r < 0.55 else (t[1] if r < 0.9 else t[2]))


def draw_wall_face(cv, z, deco=None):
    w = z['wall']
    m = z['mortar']
    cv.rect(0, 0, 15, 15, m)
    # top lip: the edge of the wall's top surface
    cv.rect(0, 0, 15, 2, z['walltop'][2])
    cv.rect(0, 3, 15, 3, w[3])
    for row in range(3):
        y0 = 4 + row * 4
        off = 0 if row % 2 == 0 else 4
        for bx in range(-1, 3):
            x0 = bx * 8 + off
            shade = cv.rng.choice([1, 1, 2, 0])
            for y in range(y0, y0 + 3):
                for x in range(x0, x0 + 7):
                    if 0 <= x < 16:
                        r = cv.rng.random()
                        c = w[shade]
                        if r < 0.1:
                            c = w[max(shade - 1, 0)]
                        cv.px(x, y, c)
            for x in range(x0, x0 + 7):
                if 0 <= x < 16:
                    cv.px(x, y0, w[min(shade + 1, 3)])
    # bottom shadow
    cv.rect(0, 15, 15, 15, m)
    if deco == 'torch':
        cv.rect(7, 8, 8, 12, z['wood'][1])
        cv.rect(6, 6, 9, 8, z['wood'][2])
        cv.px(7, 4, (255, 220, 120)); cv.px(8, 4, (255, 220, 120))
        cv.px(7, 5, (246, 140, 40)); cv.px(8, 5, (246, 140, 40))
        cv.px(7, 3, (246, 140, 40)); cv.px(8, 2, (210, 70, 20))
    elif deco == 'crystal':
        a = z['accent']
        for (x, y) in [(6, 9), (7, 8), (7, 9), (8, 7), (8, 8), (8, 9), (9, 9), (9, 8), (10, 10)]:
            cv.px(x, y, a)
        cv.px(8, 7, (230, 250, 255))
    elif deco == 'skull':
        b = (222, 212, 182)
        cv.rect(6, 6, 9, 9, b)
        cv.px(6, 8, (20, 16, 24)); cv.px(9, 8, (20, 16, 24))
        cv.px(7, 7, (20, 16, 24)); cv.px(8, 7, (20, 16, 24))
        cv.rect(7, 10, 8, 10, b)
    elif deco == 'vent':
        cv.rect(5, 8, 10, 11, (26, 18, 18))
        for x in range(6, 10, 2):
            cv.px(x, 9, (246, 140, 40))
            cv.px(x + 1, 10, (210, 70, 20))


def draw_door(cv, z, open_):
    draw_wall_face(cv, z)
    wd = z['wood']
    cv.rect(3, 4, 12, 15, z['mortar'])
    if open_:
        f = z['floor']
        cv.rect(4, 5, 11, 15, (16, 14, 20))
        cv.rect(4, 12, 11, 15, f[0])
    else:
        cv.rect(4, 5, 11, 15, wd[1])
        for x in (5, 8, 11):
            for y in range(5, 16):
                cv.px(x, y, wd[0])
        cv.rect(4, 5, 11, 5, wd[2])
        cv.px(10, 10, z['accent'])


def draw_locked_door(cv, z):
    draw_door(cv, z, False)
    for y in range(6, 15):
        cv.px(6, y, (150, 156, 176))
        cv.px(9, y, (150, 156, 176))
    cv.rect(7, 9, 8, 11, (244, 204, 64))


def draw_stairs(cv, z, down):
    draw_floor(cv, z, 0)
    f = z['floor']
    w = z['wall']
    if down:
        cv.rect(1, 1, 14, 14, (14, 12, 18))
        for i in range(4):
            y = 2 + i * 3
            c = w[3 - i] if 3 - i >= 0 else w[0]
            cv.rect(2 + i, y, 13 - i, y + 1, c)
            cv.rect(2 + i, y + 2, 13 - i, y + 2, (20, 18, 26))
    else:
        for i in range(4):
            y = 12 - i * 3
            cv.rect(1 + i, y, 14 - i, y + 2, w[i])
            cv.rect(1 + i, y, 14 - i, y, w[3])
        cv.rect(1, 15, 14, 15, z['mortar'])


def draw_liquid(cv, z, phase):
    l = z['liquid']
    for y in range(16):
        for x in range(16):
            r = cv.rng.random()
            cv.px(x, y, l[1] if r < 0.75 else l[0])
    for i in range(5):
        x = (cv.rng.randint(0, 11) + phase * 3) % 12
        y = cv.rng.randint(1, 14)
        for dx in range(4):
            cv.px(x + dx, y, l[2])
        cv.px(x + 1, y - 1, l[3])


def draw_grass(cv, z, tall):
    g = z['grass']
    draw_floor(cv, z, 0)
    if tall:
        for y in range(16):
            for x in range(16):
                cv.px(x, y, g[0])
        for i in range(26):
            x = cv.rng.randint(0, 15)
            h = cv.rng.randint(5, 11)
            y0 = cv.rng.randint(h, 15)
            for y in range(y0 - h, y0):
                cv.px(x, y, g[1] if y > y0 - h + 2 else g[2])
    else:
        for i in range(70):
            x, y = cv.rng.randint(0, 15), cv.rng.randint(0, 15)
            cv.px(x, y, g[cv.rng.choice([0, 1, 1, 2])])
        for i in range(6):
            x, y = cv.rng.randint(1, 14), cv.rng.randint(2, 15)
            cv.px(x, y, g[1]); cv.px(x, y - 1, g[2]); cv.px(x + 1, y - 2, g[2])


def draw_trap(cv, z, used):
    draw_floor(cv, z, 0)
    c = (150, 150, 160) if used else (214, 70, 60)
    pts = [(5, 4), (6, 4), (7, 4), (8, 4), (9, 4), (10, 4),
           (4, 5), (11, 5), (3, 6), (12, 6), (3, 7), (12, 7), (3, 8), (12, 8), (3, 9), (12, 9),
           (4, 10), (11, 10), (5, 11), (6, 11), (7, 11), (8, 11), (9, 11), (10, 11)]
    for p in pts:
        cv.px(p[0], p[1], c)
    for p in [(7, 6), (8, 6), (6, 7), (9, 7), (6, 8), (9, 8), (7, 9), (8, 9)]:
        cv.px(p[0], p[1], c)


def draw_statue(cv, z):
    draw_floor(cv, z, 0)
    kind = z['statue']
    k = (22, 17, 28)
    if kind == 'statue':
        s = [(120, 120, 136), (160, 160, 176), (200, 200, 214)]
        cv.rect(3, 12, 12, 15, s[0]); cv.rect(3, 12, 12, 12, s[1])
        cv.rect(6, 4, 9, 11, s[1]); cv.rect(5, 6, 10, 9, s[1])
        cv.rect(6, 1, 9, 4, s[2]); cv.rect(6, 5, 6, 11, s[2])
        cv.px(7, 2, s[0]); cv.px(9, 2, s[0])
    elif kind == 'minecart':
        cv.rect(2, 5, 13, 11, (90, 96, 112)); cv.rect(2, 5, 13, 5, (150, 156, 176))
        cv.rect(3, 6, 12, 7, (40, 36, 40))
        cv.px(5, 6, (120, 200, 230)); cv.px(9, 6, (244, 204, 64)); cv.px(7, 5, (244, 204, 64))
        for x in (4, 11):
            cv.rect(x - 1, 12, x + 1, 14, k)
            cv.px(x, 13, (150, 156, 176))
    elif kind == 'tomb':
        s = [(80, 72, 96), (110, 100, 130), (150, 140, 170)]
        cv.rect(2, 3, 13, 14, s[0]); cv.rect(3, 3, 12, 12, s[1]); cv.rect(3, 3, 12, 3, s[2])
        cv.rect(7, 5, 8, 11, s[2]); cv.rect(5, 7, 10, 8, s[2])
    elif kind == 'obelisk':
        s = [(30, 24, 28), (50, 40, 46), (76, 62, 70)]
        cv.rect(4, 13, 11, 15, s[0])
        for y in range(1, 13):
            w = 1 + y // 4
            cv.rect(8 - w, y, 7 + w, y, s[1])
            cv.px(8 - w, y, s[2])
        cv.px(7, 6, (255, 160, 40)); cv.px(8, 7, (255, 160, 40)); cv.px(7, 9, (246, 80, 30))


def draw_embers(cv, z):
    draw_floor(cv, z, 1)
    for i in range(40):
        x, y = cv.rng.randint(0, 15), cv.rng.randint(0, 15)
        cv.px(x, y, (30, 24, 24))
    for i in range(6):
        x, y = cv.rng.randint(1, 14), cv.rng.randint(1, 14)
        cv.px(x, y, (210, 70, 20) if i % 2 else (120, 40, 20))


def draw_pedestal(cv, z):
    draw_floor(cv, z, 0)
    w = z['wall']
    cv.rect(2, 9, 13, 14, w[1]); cv.rect(2, 9, 13, 9, w[3])
    cv.rect(4, 6, 11, 8, w[2]); cv.rect(4, 6, 11, 6, w[3])
    cv.rect(2, 15, 13, 15, z['mortar'])
    cv.px(7, 5, z['accent']); cv.px(8, 5, z['accent'])


def draw_bookshelf(cv, z):
    wd = z['wood']
    cv.rect(0, 0, 15, 15, wd[0])
    cv.rect(1, 1, 14, 14, wd[1])
    books = [(150, 40, 40), (50, 80, 150), (60, 120, 60), (170, 140, 50), (110, 60, 130)]
    for shelf in range(3):
        y0 = 2 + shelf * 5
        x = 2
        while x < 14:
            w = cv.rng.randint(1, 2)
            h = cv.rng.randint(3, 4)
            c = cv.rng.choice(books)
            cv.rect(x, y0 + 4 - h, min(x + w - 1, 13), y0 + 3, c)
            x += w + (1 if cv.rng.random() < 0.3 else 0)
        cv.rect(1, y0 + 4, 14, y0 + 4, wd[2])
    cv.rect(0, 0, 15, 0, z['walltop'][2])


def make_zone_tiles(zi):
    z = ZONES[zi]
    tiles = []
    for ti, name in enumerate(TILE_NAMES):
        cv = Canvas(zi * 1000 + ti * 17 + 3)
        if name == 'void':
            cv.rect(0, 0, 15, 15, (0, 0, 0))
        elif name == 'floor':
            draw_floor(cv, z, 0)
        elif name == 'floor_alt':
            draw_floor(cv, z, 1)
        elif name == 'floor_alt2':
            draw_floor(cv, z, 2)
        elif name == 'wall_top':
            draw_wall_top(cv, z)
        elif name == 'wall_face':
            draw_wall_face(cv, z)
        elif name == 'wall_deco':
            draw_wall_face(cv, z, z['deco'])
        elif name == 'door':
            draw_door(cv, z, False)
        elif name == 'door_open':
            draw_door(cv, z, True)
        elif name == 'locked_door':
            draw_locked_door(cv, z)
        elif name == 'stairs_down':
            draw_stairs(cv, z, True)
        elif name == 'stairs_up':
            draw_stairs(cv, z, False)
        elif name == 'liquid':
            draw_liquid(cv, z, 0)
        elif name == 'liquid2':
            draw_liquid(cv, z, 1)
        elif name == 'grass':
            draw_grass(cv, z, False)
        elif name == 'tall_grass':
            draw_grass(cv, z, True)
        elif name == 'trap':
            draw_trap(cv, z, False)
        elif name == 'trap_used':
            draw_trap(cv, z, True)
        elif name == 'statue':
            draw_statue(cv, z)
        elif name == 'embers':
            draw_embers(cv, z)
        elif name == 'pedestal':
            draw_pedestal(cv, z)
        elif name == 'bookshelf':
            draw_bookshelf(cv, z)
        tiles.append(cv.img)
    return tiles


def dim(c):
    r, g, b = c
    return (int(r * 0.42 + 4), int(g * 0.42 + 4), int(b * 0.48 + 8))


# ---------------------------------------------------------------------------
# UI tiles (8x8)
# ---------------------------------------------------------------------------

UI_TILE_NAMES = [
    'empty', 'fill', 'tl', 't', 'tr', 'l', 'r', 'bl', 'b', 'br', 'black',
] + ['hp%d' % i for i in range(9)] + ['xp%d' % i for i in range(9)] + ['hl']


def make_ui_tiles():
    tiles = []
    C = UI_COLOURS

    def new():
        return Image.new('RGBA', (8, 8), (0, 0, 0, 0))

    def put(img, x, y, ci):
        img.putpixel((x, y), C[ci] + (255,))

    for name in UI_TILE_NAMES:
        img = new()
        if name == 'fill':
            for y in range(8):
                for x in range(8):
                    put(img, x, y, 1)
        elif name == 'black':
            for y in range(8):
                for x in range(8):
                    put(img, x, y, 13)
        elif name in ('tl', 't', 'tr', 'l', 'r', 'bl', 'b', 'br'):
            for y in range(8):
                for x in range(8):
                    put(img, x, y, 1)
            top = name in ('tl', 't', 'tr')
            bot = name in ('bl', 'b', 'br')
            left = name in ('tl', 'l', 'bl')
            right = name in ('tr', 'r', 'br')
            for i in range(8):
                if top:
                    put(img, i, 0, 11); put(img, i, 1, 3); put(img, i, 2, 2)
                if bot:
                    put(img, i, 7, 11); put(img, i, 6, 3); put(img, i, 5, 2)
                if left:
                    put(img, 0, i, 11); put(img, 1, i, 3); put(img, 2, i, 2)
                if right:
                    put(img, 7, i, 11); put(img, 6, i, 3); put(img, 5, i, 2)
            # corners
            if name == 'tl':
                put(img, 0, 0, 0 if False else 11); put(img, 1, 1, 4)
            if name == 'tr':
                put(img, 6, 1, 4)
            if name == 'bl':
                put(img, 1, 6, 4)
            if name == 'br':
                put(img, 6, 6, 4)
        elif name.startswith('hp') or name.startswith('xp'):
            n = int(name[2:])
            fillc, hic = (6, 7) if name.startswith('hp') else (8, 9)
            for x in range(8):
                put(img, x, 1, 11)
                put(img, x, 6, 11)
                for y in range(2, 6):
                    if x < n:
                        put(img, x, y, hic if y == 2 else fillc)
                    else:
                        put(img, x, y, 5)
        elif name == 'hl':
            for y in range(8):
                for x in range(8):
                    put(img, x, y, 2)
        tiles.append(img)
    return tiles


# ---------------------------------------------------------------------------
# Output helpers
# ---------------------------------------------------------------------------

def build_palette(images, max_colors):
    cols = []
    seen = set()
    for img in images:
        rgba = img.convert('RGBA')
        for p in rgba.getdata():
            if p[3] == 0:
                continue
            c = (p[0] >> 3, p[1] >> 3, p[2] >> 3)  # GBA is 15-bit colour
            if c not in seen:
                seen.add(c)
                cols.append(c)
    if len(cols) + 1 > max_colors:
        raise SystemExit('palette overflow: %d colours (max %d)' % (len(cols) + 1, max_colors))
    pal = [(255 >> 3, 0, 255 >> 3)] + cols  # index 0: transparent key
    lookup = {c: i + 1 for i, c in enumerate(cols)}
    return pal, lookup


def to_indexed(img, lookup, transparent_black=False):
    rgba = img.convert('RGBA')
    out = Image.new('P', rgba.size, 0)
    px = rgba.load()
    opx = out.load()
    for y in range(rgba.height):
        for x in range(rgba.width):
            p = px[x, y]
            if p[3] == 0:
                continue
            c = (p[0] >> 3, p[1] >> 3, p[2] >> 3)
            if transparent_black and c == (0, 0, 0):
                continue
            opx[x, y] = lookup[c]
    return out


def save_bmp(name, img, pal, desc):
    flat = []
    for c in pal:
        flat += [c[0] << 3, c[1] << 3, c[2] << 3]
    while len(flat) < 256 * 3:
        flat += [0, 0, 0]
    img.putpalette(flat)
    img.save(os.path.join(OUT, name + '.bmp'))
    with open(os.path.join(OUT, name + '.json'), 'w') as f:
        json.dump(desc, f, indent=4)


def stack(images, w, h):
    sheet = Image.new('RGBA', (w, h * len(images)), (0, 0, 0, 0))
    for i, im in enumerate(images):
        sheet.paste(im, (0, i * h))
    return sheet


def pal_count(pal):
    n = len(pal)
    return ((n + 15) // 16) * 16


def write_enum_header(path, sections):
    lines = ['// Generated by tools/make_assets.py. Do not edit.',
             '#ifndef EMB_ASSET_IDS_H', '#define EMB_ASSET_IDS_H', '', 'namespace emb::gfx', '{']
    for (prefix, names) in sections:
        for i, n in enumerate(names):
            lines.append('    constexpr int %s_%s = %d;' % (prefix, n.upper(), i))
        lines.append('    constexpr int %s_COUNT = %d;' % (prefix, len(names)))
        lines.append('')
    lines += ['}', '', '#endif', '']
    with open(path, 'w') as f:
        f.write('\n'.join(lines))


def main():
    os.makedirs(OUT, exist_ok=True)

    # ---- sprites -------------------------------------------------------
    heroes = []
    hero_names = []
    for name, rows in (('knight', KNIGHT), ('mage', MAGE), ('rogue', ROGUE), ('ranger', RANGER)):
        img = grid(rows)
        heroes += [img, bob(img)]
        hero_names += [name + '0', name + '1']

    mons = []
    mon_names = []
    for name, rows in (('rat', RAT), ('slime', SLIME), ('kobold', KOBOLD), ('bat', BAT),
                       ('goblin', GOBLIN), ('spider', SPIDER), ('skeleton', SKELETON),
                       ('ghost', GHOST), ('cultist', CULTIST), ('imp', IMP),
                       ('salamander', SALAMANDER), ('hellhound', HELLHOUND)):
        img = grid(rows)
        if name == 'bat':
            f2 = Image.new('RGBA', (16, 16), (0, 0, 0, 0))
            f2.paste(img.crop((0, 3, 16, 14)), (0, 5))
            mons += [img, f2]
        elif name == 'ghost':
            f2 = Image.new('RGBA', (16, 16), (0, 0, 0, 0))
            f2.paste(img, (0, -1))
            mons += [img, f2]
        else:
            mons += [img, bob(img)]
        mon_names += [name + '0', name + '1']

    bosses = []
    boss_names = []
    for name, rows in (('slime_king', SLIME_KING), ('golem', GOLEM), ('lich', LICH), ('wyrm', WYRM)):
        img = scale2(grid(rows))
        bosses += [img, bob(img)]
        boss_names += [name + '0', name + '1']

    items = item_images()
    fx = fx_images()
    sel = selector32()

    all_sprite_imgs = heroes + mons + bosses + [i for _, i in items] + [i for _, i in fx] + [sel]
    spal, slook = build_palette(all_sprite_imgs, 240)
    sc = pal_count(spal)

    def sprite_sheet(name, imgs, w, h):
        sheet = stack(imgs, w, h)
        save_bmp(name, to_indexed(sheet, slook), spal,
                 {'type': 'sprite', 'bpp_mode': 'bpp_8', 'height': h, 'colors_count': sc})

    sprite_sheet('spr_heroes', heroes, 16, 16)
    sprite_sheet('spr_monsters', mons, 16, 16)
    sprite_sheet('spr_bosses', bosses, 32, 32)
    sprite_sheet('spr_items', [i for _, i in items], 16, 16)
    sprite_sheet('spr_fx', [i for _, i in fx], 16, 16)
    sprite_sheet('spr_selector', [sel], 32, 32)

    # ---- backgrounds ----------------------------------------------------
    zone_tiles = [make_zone_tiles(z) for z in range(len(ZONES))]
    zone_dim = []
    for tiles in zone_tiles:
        dims = []
        for t in tiles:
            d = Image.new('RGB', (16, 16))
            for y in range(16):
                for x in range(16):
                    d.putpixel((x, y), dim(t.getpixel((x, y))))
            dims.append(d)
        zone_dim.append(dims)
    ui_tiles = make_ui_tiles()

    bg_imgs = []
    for zt, zd in zip(zone_tiles, zone_dim):
        bg_imgs += zt[1:] + zd[1:]
    bg_imgs += ui_tiles
    # UI colours first so they keep a stable place in the palette
    ui_swatch = Image.new('RGBA', (len(UI_COLOURS) - 1, 1))
    for i, c in enumerate(UI_COLOURS[1:]):
        ui_swatch.putpixel((i, 0), c + (255,))
    bpal, blook = build_palette([ui_swatch] + bg_imgs, 256)
    bc = pal_count(bpal)

    def tiles_16_to_8(tiles16):
        """16x16 tiles -> column of 8x8 tiles in TL,TR,BL,BR order."""
        out = []
        for t in tiles16:
            for (x, y) in ((0, 0), (8, 0), (0, 8), (8, 8)):
                out.append(t.crop((x, y, x + 8, y + 8)))
        return out

    for zi in range(len(ZONES)):
        # tile 0 (void) is left fully transparent so the black backdrop shows
        blank = Image.new('RGBA', (16, 16), (0, 0, 0, 0))
        t16 = [blank] + zone_tiles[zi][1:] + [blank] + zone_dim[zi][1:]
        t8 = tiles_16_to_8([t.convert('RGBA') for t in t16])
        sheet = stack(t8, 8, 8)
        save_bmp('bg_zone%d' % zi, to_indexed(sheet, blook), bpal,
                 {'type': 'regular_bg_tiles', 'bpp_mode': 'bpp_8', 'colors_count': bc})

    sheet = stack(ui_tiles, 8, 8)
    save_bmp('bg_ui', to_indexed(sheet, blook), bpal,
             {'type': 'regular_bg_tiles', 'bpp_mode': 'bpp_8', 'colors_count': bc})

    pal_img = Image.new('P', (16, 16), 0)
    save_bmp('bg_palette', pal_img, bpal, {'type': 'bg_palette', 'bpp_mode': 'bpp_8', 'colors_count': bc})

    # ---- text palettes (4bpp, based on the Butano font layout) ----------
    font = Image.open(os.path.join(OUT, 'common_variable_8x8_font.bmp'))
    base = font.getpalette()[:48]
    text_colours = [
        ('white', (255, 255, 255)),
        ('red', (255, 96, 88)),
        ('green', (120, 232, 110)),
        ('yellow', (255, 220, 90)),
        ('grey', (150, 150, 160)),
        ('cyan', (120, 220, 255)),
        ('orange', (255, 160, 70)),
    ]
    for name, c in text_colours:
        p = list(base)
        p[14 * 3:14 * 3 + 3] = list(c)
        img = Image.new('P', (8, 8), 0)
        img.putpalette(p + [0] * (768 - len(p)))
        img.save(os.path.join(OUT, 'pal_text_%s.bmp' % name))
        with open(os.path.join(OUT, 'pal_text_%s.json' % name), 'w') as f:
            json.dump({'type': 'sprite_palette', 'bpp_mode': 'bpp_4'}, f, indent=4)

    write_enum_header(os.path.join(ROOT, 'include', 'emb_gfx_ids.h'), [
        ('HERO', hero_names),
        ('MON', mon_names),
        ('BOSS', boss_names),
        ('ITEM', [n for n, _ in items]),
        ('FX', [n for n, _ in fx]),
        ('TILE', TILE_NAMES),
        ('UI', UI_TILE_NAMES),
    ])

    print('sprite palette colours:', len(spal), 'bg palette colours:', len(bpal))

    if '--preview' in sys.argv:
        prev = Image.new('RGBA', (16 * 24, 16 * 14), (40, 40, 40, 255))
        allimgs = heroes + mons + [b.resize((16, 16)) for b in bosses] + [i for _, i in items] + [i for _, i in fx]
        for i, im in enumerate(allimgs):
            prev.alpha_composite(im.convert('RGBA'), ((i % 24) * 16, (i // 24) * 16))
        for zi in range(len(ZONES)):
            for ti, t in enumerate(zone_tiles[zi]):
                prev.paste(t, (ti * 16, 16 * (10 + zi)))
        prev = prev.resize((prev.width * 3, prev.height * 3), Image.NEAREST)
        prev.save(sys.argv[sys.argv.index('--preview') + 1])


if __name__ == '__main__':
    main()
