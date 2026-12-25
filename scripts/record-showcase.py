#!/usr/bin/env python3
"""Record a beginner-friendly dual-monitor showcase video for Karta.

Launches an isolated headless Hyprland instance (leaving the outer desktop
untouched), populates distinct demo windows across a landscape monitor
(auto row mode) and a portrait monitor (auto col mode), records both outputs
via wf-recorder, prepends a visual 3-concept intro card, and composites them
into a 1920x1080 studio MP4 plus an optimized README preview GIF.
"""
import argparse
import json
import math
import os
from pathlib import Path
import shlex
import signal
import subprocess
import tempfile
import time
from PIL import Image, ImageDraw, ImageFilter, ImageFont

REPO_ROOT = Path(__file__).resolve().parents[1]

# Studio canvas layout (1920x1080)
FRAME_W, FRAME_H = 1920, 1080
MON_L_W, MON_L_H = 1280, 720
MON_P_W, MON_P_H = 492, 800
MON_L_X, MON_L_Y = 56, 152
MON_P_X, MON_P_Y = 1372, 122
FPS = 60
INTRO_SEC = 2.6
XFADE_SEC = 0.45

SANS_BOLD = "/usr/share/fonts/noto/NotoSans-Bold.ttf"
SANS_MED = "/usr/share/fonts/noto/NotoSans-Medium.ttf"
SANS_REG = "/usr/share/fonts/noto/NotoSans-Regular.ttf"
MONO_EXTRABOLD = "/usr/share/fonts/TTF/JetBrainsMono-ExtraBold.ttf"
MONO_BOLD = "/usr/share/fonts/TTF/JetBrainsMono-Bold.ttf"
MONO_SEMI = "/usr/share/fonts/TTF/JetBrainsMono-SemiBold.ttf"
MONO_REG = "/usr/share/fonts/TTF/JetBrainsMono-Medium.ttf"

# Palette accents (Catppuccin-inspired dark studio)
COL_BLUE = (137, 180, 250)
COL_PURPLE = (203, 166, 247)
COL_TEAL = (148, 226, 213)
COL_GREEN = (166, 227, 161)
COL_PEACH = (250, 179, 135)
COL_GOLD = (249, 226, 175)
COL_PINK = (245, 194, 231)
COL_TEXT = (241, 245, 249)
COL_SUB = (186, 198, 224)
COL_MUTED = (148, 163, 184)


def load_font(path: str, size: int) -> ImageFont.FreeTypeFont:
    fallbacks = (
        path,
        SANS_BOLD,
        MONO_BOLD,
        "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
    )
    for candidate in fallbacks:
        if Path(candidate).is_file():
            return ImageFont.truetype(candidate, size)
    return ImageFont.load_default()


def draw_studio_base() -> Image.Image:
    """Create the shared 1920x1080 dark-aurora background with subtle dot grid."""
    img = Image.new("RGBA", (FRAME_W, FRAME_H), (11, 14, 23, 255))

    glow = Image.new("RGBA", (FRAME_W, FRAME_H), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    gd.ellipse((60, 100, 1360, 960), fill=(59, 130, 246, 28))
    gd.ellipse((1180, 60, 1940, 980), fill=(168, 85, 247, 26))
    gd.ellipse((520, 620, 1460, 1180), fill=(20, 184, 166, 20))
    glow = glow.filter(ImageFilter.GaussianBlur(radius=95))
    img = Image.alpha_composite(img, glow)

    dots = Image.new("RGBA", (FRAME_W, FRAME_H), (0, 0, 0, 0))
    dd = ImageDraw.Draw(dots)
    for y in range(20, FRAME_H, 36):
        for x in range(20, FRAME_W, 36):
            dd.point((x, y), fill=(180, 198, 255, 18))
    return Image.alpha_composite(img, dots)


def generate_wallpaper(path: Path, width: int, height: int, seed_shift: float = 0.0) -> None:
    """Create a dark-aurora gradient wallpaper with subtle dot grid."""
    base = Image.new("RGB", (width, height), (13, 16, 27))
    px = base.load()
    for y in range(height):
        ty = y / max(1, height - 1)
        r = int(12 + 12 * ty)
        g = int(15 + 14 * ty)
        b = int(28 + 22 * ty)
        for x in range(width):
            px[x, y] = (r, g, b)

    glow = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(glow)
    blobs = [
        (width * (0.18 + seed_shift * 0.1), height * 0.22, int(width * 0.42), (56, 130, 246, 105)),
        (width * (0.82 - seed_shift * 0.1), height * 0.28, int(width * 0.38), (139, 92, 246, 95)),
        (width * 0.55, height * 0.80, int(width * 0.45), (6, 182, 212, 80)),
        (width * 0.25, height * 0.78, int(width * 0.30), (236, 72, 153, 52)),
    ]
    for cx, cy, rad, color in blobs:
        draw.ellipse((cx - rad, cy - rad, cx + rad, cy + rad), fill=color)
    glow = glow.filter(ImageFilter.GaussianBlur(radius=max(width, height) // 7))

    combined = Image.alpha_composite(base.convert("RGBA"), glow)

    dots = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    dd = ImageDraw.Draw(dots)
    step = 28
    for y in range(step // 2, height, step):
        for x in range(step // 2, width, step):
            dd.point((x, y), fill=(180, 198, 255, 22))
    combined = Image.alpha_composite(combined, dots)
    combined.convert("RGB").save(path, "PNG")


def tint(accent: tuple[int, int, int], base: tuple[int, int, int] = (20, 26, 44), ratio: float = 0.18) -> tuple[int, int, int, int]:
    return (
        int(base[0] + (accent[0] - base[0]) * ratio),
        int(base[1] + (accent[1] - base[1]) * ratio),
        int(base[2] + (accent[2] - base[2]) * ratio),
        255,
    )


def draw_centered_text(
    draw: ImageDraw.ImageDraw,
    cx: float,
    y: float,
    text: str,
    font: ImageFont.FreeTypeFont,
    fill: tuple[int, int, int, int],
) -> None:
    tb = draw.textbbox((0, 0), text, font=font)
    tw = tb[2] - tb[0]
    draw.text((cx - tw / 2.0, y), text, font=font, fill=fill)


def generate_intro_card(path: Path) -> None:
    """Create a 1920x1080 beginner concept card explaining Karta's 3 core ideas."""
    img = draw_studio_base()
    draw = ImageDraw.Draw(img, "RGBA")

    f_badge = load_font(MONO_SEMI, 15)
    f_hero = load_font(SANS_BOLD, 62)
    f_hero_sub = load_font(SANS_MED, 24)
    f_tag = load_font(MONO_BOLD, 14)
    f_card_title = load_font(SANS_BOLD, 26)
    f_card_body = load_font(SANS_REG, 18)
    f_mini = load_font(MONO_BOLD, 13)
    f_mini_sm = load_font(MONO_SEMI, 11)
    f_key = load_font(MONO_BOLD, 16)
    f_leg = load_font(SANS_MED, 17)
    f_foot = load_font(SANS_MED, 18)

    # Top badge
    badge_text = "HYPRLAND LAYOUT PLUGIN  ·  BEGINNER WALKTHROUGH"
    bb = draw.textbbox((0, 0), badge_text, font=f_badge)
    bw = bb[2] - bb[0] + 40
    bx1 = (FRAME_W - bw) // 2
    draw.rounded_rectangle(
        (bx1, 66, bx1 + bw, 102),
        radius=18,
        fill=(24, 32, 54, 235),
        outline=(*COL_BLUE, 135),
        width=1,
    )
    draw_centered_text(draw, FRAME_W / 2, 74, badge_text, f_badge, (*COL_BLUE, 255))

    # Hero title & subtitle
    draw_centered_text(draw, FRAME_W / 2, 124, "Karta", f_hero, (*COL_TEXT, 255))
    draw_centered_text(
        draw,
        FRAME_W / 2,
        208,
        "Scrollable window lanes, overlapping card stacks & 2D multi-monitor workspaces",
        f_hero_sub,
        (*COL_SUB, 240),
    )

    # 3 Concept Cards
    card_w, card_h, gap = 556, 476, 36
    start_x = (FRAME_W - (3 * card_w + 2 * gap)) // 2
    card_y = 290

    cards_meta = [
        (
            "01 · SCROLLING LANES",
            "1. Scrolling Lanes",
            "Windows line up on a scrolling track",
            "instead of shrinking into tiny tiles.",
            "Auto row (← →) on landscape · auto col (↑ ↓) on portrait",
            COL_BLUE,
        ),
        (
            "02 · CARD STACKS",
            "2. Overlapping Card Stacks",
            "Merge 3+ windows into one stack and",
            "they fan out like cards with edge labels.",
            "Active card pops to front · cycle with Super + J / K",
            COL_PURPLE,
        ),
        (
            "03 · 2D KARTA WORKSPACES",
            "3. 2D Karta Workspaces",
            "Each karta syncs all your monitors as",
            "one desktop page in a 2D row grid.",
            "Live thumbnail HUD on switch · Overview to browse",
            COL_TEAL,
        ),
    ]

    for idx, (tag, title, line1, line2, note, accent) in enumerate(cards_meta):
        cx1 = start_x + idx * (card_w + gap)
        cy1 = card_y
        cx2 = cx1 + card_w
        cy2 = cy1 + card_h

        # Soft card shadow
        shadow = Image.new("RGBA", (FRAME_W, FRAME_H), (0, 0, 0, 0))
        sd = ImageDraw.Draw(shadow)
        sd.rounded_rectangle((cx1 - 4, cy1 + 8, cx2 + 4, cy2 + 16), radius=24, fill=(0, 0, 0, 140))
        shadow = shadow.filter(ImageFilter.GaussianBlur(radius=16))
        img = Image.alpha_composite(img, shadow)
        draw = ImageDraw.Draw(img, "RGBA")

        draw.rounded_rectangle(
            (cx1, cy1, cx2, cy2),
            radius=22,
            fill=(19, 24, 40, 240),
            outline=(*accent, 115),
            width=2,
        )

        # Tag pill
        tb = draw.textbbox((0, 0), tag, font=f_tag)
        tw = tb[2] - tb[0] + 26
        draw.rounded_rectangle(
            (cx1 + 26, cy1 + 24, cx1 + 26 + tw, cy1 + 52),
            radius=14,
            fill=tint(accent, (19, 24, 40), 0.16),
            outline=tint(accent, (19, 24, 40), 0.60),
            width=1,
        )
        draw.text((cx1 + 39, cy1 + 30), tag, font=f_tag, fill=(*accent, 255))

        # Illustration box
        ix1, iy1, ix2, iy2 = cx1 + 26, cy1 + 70, cx2 - 26, cy1 + 286
        draw.rounded_rectangle(
            (ix1, iy1, ix2, iy2),
            radius=16,
            fill=(13, 17, 29, 255),
            outline=(71, 85, 105, 95),
            width=1,
        )

        if idx == 0:
            # Illustration 1: Landscape row + Portrait col
            lx1, ly1, lx2, ly2 = ix1 + 22, iy1 + 30, ix1 + 324, iy2 - 34
            draw.rounded_rectangle((lx1, ly1, lx2, ly2), radius=10, fill=(22, 28, 46, 255), outline=(*COL_BLUE, 130), width=2)
            draw.text((lx1 + 10, ly1 - 22), "LANDSCAPE · ROW  ← →", font=f_mini_sm, fill=(*COL_BLUE, 235))
            # 2 visible windows + 1 peeking off right edge
            draw.rounded_rectangle((lx1 + 10, ly1 + 12, lx1 + 132, ly2 - 12), radius=8, fill=(40, 56, 92, 255), outline=(*COL_BLUE, 255), width=2)
            draw_centered_text(draw, lx1 + 71, ly1 + 66, "Win 1", f_mini, (*COL_TEXT, 255))
            draw.rounded_rectangle((lx1 + 142, ly1 + 12, lx1 + 264, ly2 - 12), radius=8, fill=(29, 36, 58, 255), outline=(100, 116, 139, 170), width=1)
            draw_centered_text(draw, lx1 + 203, ly1 + 66, "Win 2", f_mini, (*COL_SUB, 230))
            draw.rounded_rectangle((lx1 + 274, ly1 + 12, lx2 - 4, ly2 - 12), radius=6, fill=(24, 30, 48, 200), outline=(100, 116, 139, 100), width=1)
            draw.text((lx1 + 279, ly1 + 66), "3", font=f_mini, fill=(*COL_MUTED, 190))

            # Portrait monitor on right
            px1, py1, px2, py2 = ix2 - 134, iy1 + 26, ix2 - 22, iy2 - 16
            draw.rounded_rectangle((px1, py1, px2, py2), radius=10, fill=(22, 28, 46, 255), outline=(*COL_PURPLE, 145), width=2)
            draw.text((px1 - 2, iy1 + 6), "PORTRAIT · COL ↑↓", font=f_mini_sm, fill=(*COL_PURPLE, 235))
            draw.rounded_rectangle((px1 + 10, py1 + 10, px2 - 10, py1 + 74), radius=7, fill=(48, 39, 74, 255), outline=(*COL_PURPLE, 240), width=2)
            draw_centered_text(draw, (px1 + px2) / 2, py1 + 34, "Docs", f_mini_sm, (*COL_TEXT, 255))
            draw.rounded_rectangle((px1 + 10, py1 + 84, px2 - 10, py1 + 144), radius=7, fill=(29, 36, 58, 255), outline=(100, 116, 139, 165), width=1)
            draw_centered_text(draw, (px1 + px2) / 2, py1 + 107, "Logs", f_mini_sm, (*COL_SUB, 225))
            draw.rounded_rectangle((px1 + 10, py1 + 152, px2 - 10, py2 - 6), radius=5, fill=(24, 30, 48, 190), outline=(100, 116, 139, 95), width=1)

        elif idx == 1:
            # Illustration 2: 3 overlapping fanned cards in a stack
            sx1, sx2 = ix1 + 78, ix2 - 78
            # Card 1 (top background peeking)
            draw.rounded_rectangle((sx1 + 22, iy1 + 18, sx2 - 22, iy1 + 110), radius=10, fill=(30, 37, 58, 245), outline=(148, 163, 184, 150), width=1)
            draw.rounded_rectangle((sx1 + 34, iy1 + 26, sx1 + 148, iy1 + 46), radius=6, fill=(17, 22, 36, 235))
            draw.text((sx1 + 42, iy1 + 29), "1 · Editor", font=f_mini_sm, fill=(*COL_SUB, 240))
            # Card 3 (bottom background peeking)
            draw.rounded_rectangle((sx1 + 34, iy2 - 82, sx2 - 34, iy2 - 18), radius=10, fill=(27, 34, 52, 240), outline=(148, 163, 184, 130), width=1)
            draw.rounded_rectangle((sx1 + 46, iy2 - 44, sx1 + 154, iy2 - 24), radius=6, fill=(17, 22, 36, 235))
            draw.text((sx1 + 54, iy2 - 41), "3 · Shell", font=f_mini_sm, fill=(*COL_SUB, 225))
            # Card 2 (active foreground 61.8% full width)
            draw.rounded_rectangle((sx1, iy1 + 54, sx2, iy2 - 50), radius=12, fill=(42, 47, 78, 255), outline=(*COL_PURPLE, 255), width=2)
            draw.rounded_rectangle((sx1 + 14, iy1 + 66, sx1 + 108, iy1 + 88), radius=6, fill=(*COL_PURPLE, 255))
            draw.text((sx1 + 23, iy1 + 70), "ACTIVE", font=f_mini_sm, fill=(17, 17, 27, 255))
            draw.text((sx1 + 120, iy1 + 69), "2 · System Metrics", font=f_mini, fill=(*COL_TEXT, 255))
            draw.text((sx1 + 18, iy1 + 104), "61.8% height · full width", font=f_mini_sm, fill=(*COL_SUB, 220))
            draw.text((sx1 + 18, iy1 + 124), "Neighbors stay visible & clickable", font=f_mini_sm, fill=(*COL_MUTED, 210))

        else:
            # Illustration 3: 2D Karta Workspace Grid with active vertical spine
            gx, gy = ix1 + 54, iy1 + 28
            cw, ch, ggap = 122, 68, 14
            # Row 1: [1] (gold active), [2], [+]
            draw.rounded_rectangle((gx, gy, gx + cw, gy + ch), radius=9, fill=(36, 52, 78, 255), outline=(*COL_GOLD, 255), width=2)
            draw.text((gx + 10, gy + 8), "1 · Main", font=f_mini_sm, fill=(*COL_TEXT, 255))
            draw.rounded_rectangle((gx + 10, gy + 28, gx + 76, gy + 58), radius=4, fill=(56, 78, 118, 220))
            draw.rounded_rectangle((gx + 82, gy + 28, gx + 112, gy + 58), radius=4, fill=(68, 56, 108, 220))

            r1x2 = gx + cw + ggap
            draw.rounded_rectangle((r1x2, gy, r1x2 + cw, gy + ch), radius=9, fill=(26, 34, 54, 255), outline=(100, 116, 139, 170), width=1)
            draw.text((r1x2 + 10, gy + 8), "2 · Tests", font=f_mini_sm, fill=(*COL_SUB, 240))
            draw.rounded_rectangle((r1x2 + 10, gy + 28, r1x2 + 76, gy + 58), radius=4, fill=(42, 66, 62, 220))
            draw.rounded_rectangle((r1x2 + 82, gy + 28, r1x2 + 112, gy + 58), radius=4, fill=(64, 62, 46, 220))

            r1x3 = r1x2 + cw + ggap
            draw.rounded_rectangle((r1x3, gy, r1x3 + cw, gy + ch), radius=9, fill=(20, 26, 42, 180), outline=(100, 116, 139, 130), width=1)
            draw_centered_text(draw, r1x3 + cw / 2, gy + 22, "+ New", f_mini, (*COL_MUTED, 230))

            # Row 2 aligned directly under active [1]: [3] and [+]
            r2y = gy + ch + ggap
            draw.rounded_rectangle((gx, r2y, gx + cw, r2y + ch), radius=9, fill=(26, 34, 54, 255), outline=(*COL_TEAL, 165), width=1)
            draw.text((gx + 10, r2y + 8), "3 · Ops", font=f_mini_sm, fill=(*COL_SUB, 240))
            draw.rounded_rectangle((gx + 10, r2y + 28, gx + 76, r2y + 58), radius=4, fill=(72, 44, 64, 220))
            draw.rounded_rectangle((gx + 82, r2y + 28, gx + 112, r2y + 58), radius=4, fill=(72, 54, 44, 220))

            draw.rounded_rectangle((r1x2, r2y, r1x2 + cw, r2y + ch), radius=9, fill=(20, 26, 42, 180), outline=(100, 116, 139, 110), width=1)
            draw_centered_text(draw, r1x2 + cw / 2, r2y + 22, "+ Row", f_mini, (*COL_MUTED, 210))

            # Labels for rows
            draw.text((ix1 + 14, gy + 26), "R1", font=f_mini_sm, fill=(*COL_TEAL, 215))
            draw.text((ix1 + 14, r2y + 26), "R2", font=f_mini_sm, fill=(*COL_TEAL, 215))
            draw_centered_text(
                draw,
                (ix1 + ix2) / 2,
                iy2 - 26,
                "← → inside row   ·   ↑ ↓ between rows (both monitors sync)",
                f_mini_sm,
                (*COL_TEAL, 235),
            )

        # Card text
        draw.text((cx1 + 28, cy1 + 306), title, font=f_card_title, fill=(*COL_TEXT, 255))
        draw.text((cx1 + 28, cy1 + 348), line1, font=f_card_body, fill=(*COL_SUB, 240))
        draw.text((cx1 + 28, cy1 + 375), line2, font=f_card_body, fill=(*COL_SUB, 240))
        draw.line((cx1 + 28, cy1 + 418, cx2 - 28, cy1 + 418), fill=(148, 163, 184, 42), width=1)
        draw.text((cx1 + 28, cy1 + 432), note, font=f_mini_sm, fill=(*accent, 235))

    # Bottom 4-Rule Keybinding Algebra Strip
    strip_items = [
        ("Super", "Navigate (HJKL / NM,.)", COL_BLUE),
        ("+ Alt", "Carry window", COL_TEAL),
        ("+ Ctrl", "Physical monitor", COL_PURPLE),
        ("+ Shift", "Swap in place", COL_PEACH),
    ]
    pill_y1, pill_y2 = 824, 888
    pill_w = 1480
    pill_x1 = (FRAME_W - pill_w) // 2
    draw.rounded_rectangle(
        (pill_x1, pill_y1, pill_x1 + pill_w, pill_y2),
        radius=32,
        fill=(20, 26, 44, 240),
        outline=(137, 180, 250, 110),
        width=1,
    )

    slot_w = pill_w / len(strip_items)
    for i, (ktext, desc, col) in enumerate(strip_items):
        sx = pill_x1 + i * slot_w
        if i > 0:
            draw.line((sx, pill_y1 + 16, sx, pill_y2 - 16), fill=(148, 163, 184, 48), width=1)
        kb = draw.textbbox((0, 0), ktext, font=f_key)
        kw = kb[2] - kb[0] + 24
        db = draw.textbbox((0, 0), desc, font=f_leg)
        dw = db[2] - db[0]
        total = kw + 14 + dw
        kx1 = sx + (slot_w - total) / 2
        draw.rounded_rectangle(
            (kx1, pill_y1 + 14, kx1 + kw, pill_y2 - 14),
            radius=12,
            fill=tint(col, (20, 26, 44), 0.20),
            outline=tint(col, (20, 26, 44), 0.78),
            width=1,
        )
        draw.text((kx1 + 12, pill_y1 + 21), ktext, font=f_key, fill=(*col, 255))
        draw.text((kx1 + kw + 14, pill_y1 + 20), desc, font=f_leg, fill=(*COL_TEXT, 240))

    draw_centered_text(
        draw,
        FRAME_W / 2,
        936,
        "Live 6-step dual-monitor walkthrough  —  Landscape (auto row) + Portrait (auto col)",
        f_foot,
        (*COL_MUTED, 235),
    )

    img.convert("RGB").save(path, "PNG")


def generate_studio_backdrop(path: Path) -> None:
    """Create the 1920x1080 studio frame with monitor bezels and header branding."""
    img = draw_studio_base()
    draw = ImageDraw.Draw(img, "RGBA")

    # Subtle horizontal separator under top bar
    draw.line((56, 82, FRAME_W - 56, 82), fill=(148, 163, 184, 38), width=1)

    f_title = load_font(SANS_BOLD, 31)
    f_sub = load_font(SANS_MED, 16)
    f_label = load_font(MONO_SEMI, 13)

    # Accent bar + title
    draw.rounded_rectangle((56, 26, 65, 58), radius=4, fill=(*COL_BLUE, 255))
    draw.text((79, 21), "Karta", font=f_title, fill=(*COL_TEXT, 255))
    title_w = draw.textbbox((0, 0), "Karta", font=f_title)[2]
    draw.text(
        (79 + title_w + 22, 33),
        "Scrolling Lanes · Card Stacks · 2D Karta Workspaces · Overview",
        font=f_sub,
        fill=(*COL_MUTED, 235),
    )

    def draw_monitor_frame(x: int, y: int, w: int, h: int, label: str, accent: tuple[int, int, int]) -> None:
        shadow = Image.new("RGBA", (FRAME_W, FRAME_H), (0, 0, 0, 0))
        sd = ImageDraw.Draw(shadow)
        sd.rounded_rectangle((x - 8, y - 4, x + w + 8, y + h + 14), radius=18, fill=(0, 0, 0, 165))
        shadow = shadow.filter(ImageFilter.GaussianBlur(radius=18))
        nonlocal img, draw
        img = Image.alpha_composite(img, shadow)
        draw = ImageDraw.Draw(img, "RGBA")

        draw.rounded_rectangle(
            (x - 3, y - 3, x + w + 3, y + h + 3),
            radius=12,
            fill=(30, 36, 54, 255),
            outline=(*accent, 120),
            width=2,
        )
        draw.rectangle((x, y, x + w, y + h), fill=(12, 15, 25, 255))

        draw.ellipse((x + 2, y - 22, x + 10, y - 14), fill=(*accent, 255))
        draw.text((x + 18, y - 26), label, font=f_label, fill=(*COL_SUB, 240))

    draw_monitor_frame(
        MON_L_X,
        MON_L_Y,
        MON_L_W,
        MON_L_H,
        "MONITOR 1  ·  LANDSCAPE 1280×720  ·  AUTO ROW (← →)",
        COL_BLUE,
    )
    draw_monitor_frame(
        MON_P_X,
        MON_P_Y,
        MON_P_W,
        MON_P_H,
        "MONITOR 2  ·  PORTRAIT 492×800  ·  AUTO COL (↑ ↓)",
        COL_PURPLE,
    )

    img.convert("RGB").save(path, "PNG")


def keycap_color(token: str) -> tuple[int, int, int]:
    t = token.strip().lower()
    if t == "alt":
        return COL_TEAL
    if t == "ctrl":
        return COL_PURPLE
    if t == "shift":
        return COL_PEACH
    if t in ("super", "win"):
        return COL_BLUE
    return COL_TEXT


def generate_hud_overlay(
    path: Path,
    chapter_idx: int,
    chapter_total: int,
    chapter_title: str,
    keys: str,
    headline: str,
    detail: str,
    progress: float,
) -> None:
    """Create a transparent 1920x1080 beginner-friendly HUD overlay for a beat."""
    img = Image.new("RGBA", (FRAME_W, FRAME_H), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img, "RGBA")

    f_chap = load_font(MONO_SEMI, 14)
    f_key = load_font(MONO_BOLD, 19)
    f_plus = load_font(MONO_SEMI, 17)
    f_head = load_font(SANS_BOLD, 22)
    f_det = load_font(SANS_REG, 16)

    # Top-right step pill + progress dots
    chap_text = f"STEP {chapter_idx}/{chapter_total}  ·  {chapter_title.upper()}"
    tb = draw.textbbox((0, 0), chap_text, font=f_chap)
    tw = tb[2] - tb[0]
    px2 = FRAME_W - 56
    px1 = px2 - tw - 34
    draw.rounded_rectangle(
        (px1, 26, px2, 58),
        radius=16,
        fill=(28, 36, 58, 232),
        outline=(*COL_BLUE, 130),
        width=1,
    )
    draw.text((px1 + 17, 34), chap_text, font=f_chap, fill=(226, 232, 240, 255))

    dot_gap = 15
    dots_right = px1 - 20
    for i in range(chapter_total):
        cx = dots_right - (chapter_total - 1 - i) * dot_gap
        cy = 42
        if i + 1 == chapter_idx:
            draw.ellipse((cx - 4.5, cy - 4.5, cx + 4.5, cy + 4.5), fill=(*COL_BLUE, 255))
        elif i + 1 < chapter_idx:
            draw.ellipse((cx - 3.5, cy - 3.5, cx + 3.5, cy + 3.5), fill=(*COL_BLUE, 140))
        else:
            draw.ellipse((cx - 3, cy - 3, cx + 3, cy + 3), fill=(100, 116, 139, 105))

    # Measure keycap groups (supports "Super + H / L" or "Ctrl + Super + L  ·  Super + J / K")
    groups = [g.strip() for g in keys.split("·")]
    parsed_groups = [[tok.strip() for tok in g.split("+")] for g in groups]

    def measure_key_area() -> int:
        total = 0
        for gi, toks in enumerate(parsed_groups):
            if gi > 0:
                total += 28
            for ti, tok in enumerate(toks):
                if ti > 0:
                    total += 18
                kb = draw.textbbox((0, 0), tok, font=f_key)
                total += (kb[2] - kb[0]) + 22
        return total

    key_area_w = measure_key_area()
    hb = draw.textbbox((0, 0), headline, font=f_head)
    hw = hb[2] - hb[0]
    db = draw.textbbox((0, 0), detail, font=f_det)
    dw = db[2] - db[0]
    text_w = max(hw, dw)

    pill_h = 84
    pad_l, pad_r = 22, 30
    divider_gap = 40
    total_w = min(FRAME_W - 112, pad_l + key_area_w + divider_gap + text_w + pad_r)
    pill_x1 = (FRAME_W - total_w) // 2
    pill_y1 = 956
    pill_x2 = pill_x1 + total_w
    pill_y2 = pill_y1 + pill_h

    draw.rounded_rectangle(
        (pill_x1, pill_y1, pill_x2, pill_y2),
        radius=24,
        fill=(20, 26, 44, 242),
        outline=(*COL_BLUE, 145),
        width=2,
    )

    # Render individual colored keycaps
    cur_x = pill_x1 + pad_l
    cap_h = 44
    cap_y1 = pill_y1 + (pill_h - cap_h) // 2
    cap_y2 = cap_y1 + cap_h
    for gi, toks in enumerate(parsed_groups):
        if gi > 0:
            draw.text((cur_x + 9, cap_y1 + 10), "·", font=f_plus, fill=(*COL_MUTED, 210))
            cur_x += 28
        for ti, tok in enumerate(toks):
            if ti > 0:
                draw.text((cur_x + 4, cap_y1 + 11), "+", font=f_plus, fill=(*COL_MUTED, 200))
                cur_x += 18
            kb = draw.textbbox((0, 0), tok, font=f_key)
            kw = (kb[2] - kb[0]) + 22
            kh = kb[3] - kb[1]
            col = keycap_color(tok)
            is_mod = col != COL_TEXT
            fill_c = tint(col, (20, 26, 44), 0.22) if is_mod else (42, 52, 82, 255)
            out_c = tint(col, (20, 26, 44), 0.80) if is_mod else (148, 163, 184, 210)
            draw.rounded_rectangle(
                (cur_x, cap_y1, cur_x + kw, cap_y2),
                radius=11,
                fill=fill_c,
                outline=out_c,
                width=1,
            )
            draw.text((cur_x + 11, cap_y1 + (cap_h - kh) // 2 - 3), tok, font=f_key, fill=(*col, 255))
            cur_x += kw

    # Vertical divider
    div_x = cur_x + divider_gap // 2
    draw.line((div_x, pill_y1 + 16, div_x, pill_y2 - 16), fill=(148, 163, 184, 65), width=1)

    # 2-line beginner explanation
    text_x = cur_x + divider_gap
    draw.text((text_x, pill_y1 + 14), headline, font=f_head, fill=(*COL_TEXT, 255))
    draw.text((text_x, pill_y1 + 48), detail, font=f_det, fill=(*COL_SUB, 235))

    # Bottom timeline progress bar
    bar_x1, bar_x2, bar_y = 56, FRAME_W - 56, FRAME_H - 14
    draw.rounded_rectangle((bar_x1, bar_y, bar_x2, bar_y + 4), radius=2, fill=(51, 65, 85, 125))
    fill_x2 = int(bar_x1 + (bar_x2 - bar_x1) * max(0.02, min(1.0, progress)))
    draw.rounded_rectangle((bar_x1, bar_y, fill_x2, bar_y + 4), radius=2, fill=(*COL_BLUE, 230))

    img.save(path, "PNG")


PANEL_SCRIPT = r'''#!/usr/bin/env python3
import os, sys, time, math, signal

kind = sys.argv[1]
ESC = "\033["
RESET = ESC + "0m"
BOLD = ESC + "1m"
DIM = ESC + "2m"

def fg(r, g, b): return f"\033[38;2;{r};{g};{b}m"
def bg(r, g, b): return f"\033[48;2;{r};{g};{b}m"

PALETTES = {
    "editor":       ((137, 180, 250), "  CODE   ", "src/layout/karta/core.cpp",   "KARTA 1"),
    "metrics":      ((148, 226, 213), " METRICS ", "Karta Live Status",           "60 Hz"),
    "fetch":        ((203, 166, 247), "  SHELL  ", "karta · Hyprland 0.57",       "fish"),
    "git":          ((250, 179, 135), "   GIT   ", "karta · main",                "HEAD"),
    "docs":         ((245, 194, 231), "  GUIDE  ", "3-Layer Mental Model",        "docs"),
    "logs":         ((116, 199, 236), " EVENTS  ", "Layout & Focus Stream",       "live"),
    "karta2_code":  ((166, 227, 161), " PREVIEW ", "Row 1 · Page 2 · Renderer",   "KARTA 2"),
    "karta2_test":  ((249, 226, 175), "  TESTS  ", "Row 1 · Page 2 · ctest",      "PASS"),
    "karta3_ops":   ((243, 139, 168), " RELEASE ", "Row 2 · Page 1 · Features",   "KARTA 3"),
    "karta3_notes": ((250, 179, 135), "  NOTES  ", "Row 2 · Quick Tips",          "tips"),
}

accent, badge, title, right = PALETTES[kind]
ar, ag, ab = accent

def trunc(s, n):
    if n <= 0:
        return ""
    return s if len(s) <= n else (s[: max(1, n - 1)] + "…")

def render_screen(lines_out, rows):
    trimmed = lines_out[:rows]
    win_title = f"{badge.strip()} · {title}"
    sys.stdout.write(f"\033]2;{win_title}\007\033[?25l\033[H\033[2J" + "\r\n".join(trimmed))
    sys.stdout.flush()

def make_header(cols):
    max_title = max(6, cols - len(badge) - len(right) - 4)
    t = trunc(title, max_title)
    pad = max(1, cols - len(badge) - len(t) - len(right) - 2)
    h1 = f"{bg(ar,ag,ab)}{fg(17,17,27)}{BOLD}{badge}{RESET} {fg(ar,ag,ab)}{BOLD}{t}{RESET}{' ' * pad}{DIM}{fg(186,194,222)}{right}{RESET}"
    h2 = f"{fg(ar,ag,ab)}{'━' * cols}{RESET}"
    return [h1, h2]

def render_editor(cols, rows):
    out = make_header(cols) + [""]
    code_lines = [
        (142, "namespace KartaLayout {", "kw"),
        (143, "", ""),
        (144, "void WorkspaceController::switchTo(int id) {", "fn"),
        (145, "  // Align every row on the active spine", "cmt"),
        (146, "  auto lanes = projectLanePositions(kartas, id);", "call"),
        (147, "", ""),
        (148, "  // Move all monitors together in lockstep", "cmt"),
        (149, "  for (auto& [mon, ws] : target->members()) {", "code"),
        (150, "    activateWorkspace(mon, ws, slideDir);", "call"),
        (151, "    syncAutoOrientation(mon); // row / col", "cmt"),
        (152, "  }", "code"),
        (153, "", ""),
        (154, "  minimap_.showCenteredLiveHud(id);", "call"),
        (155, "}", "fn"),
        (156, "", ""),
        (157, "bool Stack::usesCardDeck() const noexcept {", "fn"),
        (158, "  return windows_.size() >= 3 || expanded_;", "kw"),
        (159, "}", "fn"),
    ]
    avail = max(1, rows - len(out) - 2)
    max_code = max(8, cols - 8)
    for ln, text, tok in code_lines[:avail]:
        t = trunc(text, max_code)
        num = f"{fg(108,112,134)}{ln:4d} │ {RESET}"
        color = {
            "cmt": fg(127, 132, 156),
            "kw": fg(203, 166, 247),
            "fn": fg(137, 180, 250) + BOLD,
            "call": fg(166, 227, 161),
        }.get(tok, fg(205, 214, 244))
        out.append(f"{num}{color}{t}{RESET}")
    out.append("")
    status = trunc("  core.cpp  ·  Karta 1 (Row 1)  ·  Ln 150", max(8, cols - 10))
    out.append(f"{bg(49,50,68)}{fg(137,180,250)}{BOLD} NORMAL {RESET}{bg(30,30,46)}{fg(205,214,244)}{status}{RESET}")
    return out

def render_metrics(cols, rows, tick):
    out = make_header(cols) + [""]
    bar_w = max(8, min(28, cols - 22))
    def bar(label, val, col_rgb):
        filled = int(bar_w * val)
        r, g, b = col_rgb
        bstr = f"{fg(r,g,b)}{'█' * filled}{fg(69,71,90)}{'░' * (bar_w - filled)}{RESET}"
        return f"  {fg(186,194,222)}{label:<10}{RESET} {bstr} {fg(r,g,b)}{BOLD}{int(val*100):3d}%{RESET}"

    out.append(f"  {fg(148,226,213)}{BOLD}SYSTEM TELEMETRY{RESET}")
    out.append("")
    out.append(bar("CPU Core 0", 0.34 + 0.07 * math.sin(tick * 0.7), (148, 226, 213)))
    out.append(bar("CPU Core 1", 0.28 + 0.08 * math.cos(tick * 0.9), (137, 180, 250)))
    out.append(bar("GPU Render", 0.42 + 0.05 * math.sin(tick * 0.5 + 1.0), (203, 166, 247)))
    out.append(bar("RAM Usage",  0.31, (166, 227, 161)))
    out.append("")
    out.append(f"  {fg(148,226,213)}{BOLD}KARTA STATUS{RESET}")
    kv = [
        ("Layout",    "karta (Hyprland 0.57 Lua)", (205,214,244)),
        ("Monitors",  "Landscape row + Portrait col", (137,180,250)),
        ("Card Deck", "3+ windows auto-fan (61.8%)", (203,166,247)),
        ("Karta Map", "Centered HUD + active spine", (249,226,175)),
        ("Cleanup",   "Empty kartas auto-recycle", (166,227,161)),
    ]
    for k, v, (r, g, b) in kv:
        v_t = trunc(v, max(8, cols - 15))
        out.append(f"  {fg(166,173,200)}{k:<10}:{RESET} {fg(r,g,b)}{v_t}{RESET}")
    return out

def render_fetch(cols, rows):
    out = make_header(cols) + [""]
    art = [
        "  ▄▄▄▄▄▄▄▄▄▄▄▄▄▄  ",
        " █ ┌────┐┌────┐ █ ",
        " █ │ K1 ││ K2 │ █ ",
        " █ └────┘└────┘ █ ",
        " █ ┌────┐       █ ",
        " █ │ K3 │ +Row  █ ",
        " █ └────┘       █ ",
        "  ▀▀▀▀▀▀▀▀▀▀▀▀▀▀  ",
    ]
    info = [
        (f"{fg(203,166,247)}{BOLD}karta{RESET}@{fg(137,180,250)}hyprland{RESET}", 20),
        (f"{fg(108,112,134)}{'─' * min(22, max(8, cols - 22))}{RESET}", 22),
        (f"{fg(203,166,247)}Install {RESET} hyprpm add + enable", 28),
        (f"{fg(203,166,247)}Config  {RESET} general.layout = 'karta'", 30),
        (f"{fg(203,166,247)}Lanes   {RESET} Auto row / col", 23),
        (f"{fg(203,166,247)}Stacks  {RESET} 3+ card deck", 22),
        (f"{fg(203,166,247)}Kartas  {RESET} 2D rows · synced", 24),
        (f"{fg(203,166,247)}Overview{RESET} Live preview + map", 25),
    ]
    for a, (b, _) in zip(art, info):
        out.append(f"{fg(137,180,250)}{a}{RESET} {b}")
    out.append("")
    swatches = [(243,139,168),(250,179,135),(249,226,175),(166,227,161),(148,226,213),(137,180,250),(203,166,247)]
    out.append("  " + " ".join(f"{bg(r,g,b)}   {RESET}" for r,g,b in swatches))
    out.append("")
    out.append(f"  {fg(166,227,161)}❯{RESET} {fg(205,214,244)}hyprpm add https://github.com/86kkd/karta.git{RESET}")
    out.append(f"  {fg(166,227,161)}❯{RESET} {fg(205,214,244)}hyprpm enable karta{RESET}")
    return out

def render_git(cols, rows):
    out = make_header(cols) + [""]
    commits = [
        ("9c90f5b", "stabilize fullsize stack geometry"),
        ("cb59274", "align lane previews on active spine"),
        ("2d44988", "workspace navigation lane model"),
        ("e186025", "compact tile positions after removal"),
        ("936c7a9", "sync pointer when focusing monitor"),
        ("a000d54", "minimap follows focused monitor"),
        ("bdb23c1", "live thumbnail cards in karta map"),
    ]
    out.append(f"  {fg(250,179,135)}{BOLD}RECENT HIGHLIGHTS{RESET}")
    max_msg = max(8, cols - 13)
    for sha, msg in commits[:max(3, rows - 11)]:
        out.append(f"  {fg(250,179,135)}* {sha}{RESET} {fg(205,214,244)}{trunc(msg, max_msg)}{RESET}")
    out.append("")
    out.append(f"  {fg(250,179,135)}{BOLD}QUICK LUA BINDINGS{RESET}")
    for line in [
        "  hl.plugin.karta.move_focus('r')",
        "  hl.plugin.karta.move_window('l')",
        "  hl.plugin.karta.switch_workspace('d')",
        "  hl.plugin.karta.toggle_overview()",
    ]:
        out.append(f"{fg(186,194,222)}{trunc(line, cols - 1)}{RESET}")
    return out

def render_docs(cols, rows):
    out = make_header(cols) + [""]
    out.append(f"  {fg(245,194,231)}{BOLD}# 3-Layer Model{RESET}")
    for line in [
        "  ┌──────────────────────┐",
        "  │  2D Karta Workspace  │",
        "  │ (All monitors sync)  │",
        "  └──────────┬───────────┘",
        "       ┌─────┴─────┐",
        "       ▼           ▼",
        "   Landscape    Portrait",
        "   Auto ROW     Auto COL",
        "   (← / →)      (↑ / ↓)",
    ]:
        out.append(f"{fg(205,214,244)}{trunc(line, cols - 1)}{RESET}")
    out.append("")
    out.append(f"  {fg(245,194,231)}{BOLD}## 4-Rule Keys{RESET}")
    for k, desc in [
        ("Super + HJKL",       "Focus window"),
        ("Super + Alt",        "Carry window"),
        ("Super + Shift",      "Swap stack"),
        ("Ctrl + Super",       "Monitor"),
        ("Super + NM,.",       "2D karta"),
        ("Super + F / I",      "Expand / Map"),
    ]:
        out.append(f"  {fg(137,180,250)}{k:<14}{RESET} {fg(186,194,222)}{trunc(desc, max(6, cols - 18))}{RESET}")
    return out

def render_logs(cols, rows, tick):
    out = make_header(cols) + [""]
    events = [
        ("01", "LANE",     "DEMO-L auto row (← →)"),
        ("02", "LANE",     "DEMO-P auto col (↑ ↓)"),
        ("03", "STACK",    "3 wins -> card deck"),
        ("04", "SWAP",     "stack[0] <-> stack[1]"),
        ("05", "EXPAND",   "stack fullsize 90%"),
        ("06", "MONITOR",  "send win -> Portrait"),
        ("07", "KARTA",    "Row 1 -> Row 2 (spine)"),
        ("08", "CARRY",    "move win -> Karta 2"),
        ("09", "OVERVIEW", "live minimap follows"),
        ("10", "ACCEPT",   "jump & restore focus"),
    ]
    out.append(f"  {fg(116,199,236)}{BOLD}WALKTHROUGH STEPS{RESET}")
    out.append("")
    shift = int(tick) % len(events)
    ordered = events[shift:] + events[:shift]
    max_msg = max(6, cols - 15)
    for num, tag, msg in ordered[:max(1, rows - len(out))]:
        out.append(f" {fg(108,112,134)}#{num}{RESET} {fg(116,199,236)}{BOLD}{tag:<8}{RESET} {fg(205,214,244)}{trunc(msg, max_msg)}{RESET}")
    return out

def render_karta2_code(cols, rows):
    out = make_header(cols) + [""]
    out.append(f"  {bg(166,227,161)}{fg(17,17,27)}{BOLD} KARTA 2 · ROW 1, PAGE 2 {RESET}")
    out.append("")
    lines = [
        (88,  "// Overview draws live window surfaces", "cmt"),
        (89,  "// without changing real tiled sizes.", "cmt"),
        (90,  "void OverviewRenderer::drawScene(", "fn"),
        (91,  "    const SceneMonitor& scene,", "code"),
        (92,  "    const Minimap::RenderMap& map) {", "code"),
        (93,  "  drawLiveThumbnails(scene);", "call"),
        (94,  "  drawSlidingFocusRing(scene.selected);", "call"),
        (95,  "  if (map.followsFocusedMonitor)", "kw"),
        (96,  "    drawCompactMinimap(map);", "call"),
        (97,  "}", "fn"),
    ]
    max_code = max(8, cols - 8)
    for ln, text, tok in lines[:max(1, rows - len(out) - 1)]:
        t = trunc(text, max_code)
        num = f"{fg(108,112,134)}{ln:4d} │ {RESET}"
        color = {
            "cmt": fg(127, 132, 156),
            "kw": fg(166, 227, 161),
            "fn": fg(148, 226, 213) + BOLD,
            "call": fg(249, 226, 175),
        }.get(tok, fg(205, 214, 244))
        out.append(f"{num}{color}{t}{RESET}")
    return out

def render_karta2_test(cols, rows):
    out = make_header(cols) + [""]
    out.append(f"  {bg(249,226,175)}{fg(17,17,27)}{BOLD} KARTA 2 · PORTRAIT {RESET}")
    out.append("")
    tests = [
        ("core_logic_tests",     "PASS", "0.01s"),
        ("layout_logic_tests",   "PASS", "0.02s"),
        ("minimap_spine_tests",  "PASS", "0.01s"),
        ("overview_session",     "PASS", "0.01s"),
        ("karta_keybinds.lua",   "PASS", "0.01s"),
        ("karta_transfer",       "PASS", "2.40s"),
    ]
    for name, res, dur in tests:
        out.append(f"  {fg(166,227,161)}✓{RESET} {fg(205,214,244)}{trunc(name, max(8, cols - 5))}{RESET}")
        out.append(f"    {fg(166,227,161)}{res:<7}{RESET} {fg(108,112,134)}{dur}{RESET}")
    out.append("")
    out.append(f"  {bg(166,227,161)}{fg(17,17,27)}{BOLD} ALL CHECKS PASSING {RESET}")
    return out

def render_karta3_ops(cols, rows):
    out = make_header(cols) + [""]
    out.append(f"  {bg(243,139,168)}{fg(17,17,27)}{BOLD} KARTA 3 · ROW 2, PAGE 1 {RESET}")
    out.append("")
    steps = [
        ("Workspace Rows",   "2D",   "Left/Right in row · Up/Down across rows"),
        ("Active Spine",     "SYNC", "Active pages align vertically — clean slides"),
        ("Live Karta HUD",   "1.5s", "Centered live thumbnails on desktop switch"),
        ("Smart Minimap",    "LIVE", "Bottom-center map follows focus across screens"),
        ("Auto Recycle",     "AUTO", "Empty kartas clean up when you leave"),
    ]
    max_desc = max(8, cols - 27)
    for label, state, desc in steps:
        out.append(
            f"  {fg(243,139,168)}●{RESET} {fg(205,214,244)}{BOLD}{label:<15}{RESET} "
            f"{bg(69,71,90)}{fg(243,139,168)} {state:<4} {RESET} {fg(166,173,200)}{trunc(desc, max_desc)}{RESET}"
        )
    return out

def render_karta3_notes(cols, rows):
    out = make_header(cols) + [""]
    out.append(f"  {bg(250,179,135)}{fg(17,17,27)}{BOLD} ROW 2 · BEGINNER TIPS {RESET}")
    out.append("")
    notes = [
        ("Start Simple",  "Learn Super + HJKL first; add Alt to move"),
        ("Card Decks",    "Just merge a 3rd window into any stack"),
        ("2D Rows",       "Use Row 1 for code, Row 2 for ops/docs"),
        ("Safe Overview", "Browse freely; cancel restores everything"),
    ]
    for title_n, body in notes:
        out.append(f"  {fg(250,179,135)}▸ {BOLD}{trunc(title_n, max(8, cols - 5))}{RESET}")
        out.append(f"    {fg(186,194,222)}{trunc(body, max(8, cols - 5))}{RESET}")
    return out

resized = False
def on_winch(signum, frame):
    global resized
    resized = True
signal.signal(signal.SIGWINCH, on_winch)

tick = 0.0
while True:
    resized = False
    sz = os.get_terminal_size()
    cols, rows = max(20, sz.columns), max(8, sz.lines)
    if kind == "editor": lines_out = render_editor(cols, rows)
    elif kind == "metrics": lines_out = render_metrics(cols, rows, tick)
    elif kind == "fetch": lines_out = render_fetch(cols, rows)
    elif kind == "git": lines_out = render_git(cols, rows)
    elif kind == "docs": lines_out = render_docs(cols, rows)
    elif kind == "logs": lines_out = render_logs(cols, rows, tick)
    elif kind == "karta2_code": lines_out = render_karta2_code(cols, rows)
    elif kind == "karta2_test": lines_out = render_karta2_test(cols, rows)
    elif kind == "karta3_ops": lines_out = render_karta3_ops(cols, rows)
    elif kind == "karta3_notes": lines_out = render_karta3_notes(cols, rows)
    else: lines_out = make_header(cols)
    render_screen(lines_out, rows)
    deadline = time.monotonic() + (1.2 if kind in ("metrics", "logs") else 2.0)
    while time.monotonic() < deadline and not resized:
        time.sleep(0.08)
    if not resized:
        tick += 1.0
'''


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--plugin", type=Path, default=REPO_ROOT / "Release/karta.so")
    parser.add_argument("--mp4", type=Path, default=REPO_ROOT / "videos/karta-showcase.mp4")
    parser.add_argument("--gif", type=Path, default=REPO_ROOT / "videos/karta-showcase.gif")
    parser.add_argument("--gif-width", type=int, default=800)
    parser.add_argument("--gif-fps", type=int, default=8)
    parser.add_argument("--keep-tmp", action="store_true")
    args = parser.parse_args()

    plugin = args.plugin.resolve()
    assert plugin.is_file(), f"Missing plugin: {plugin}"
    args.mp4.parent.mkdir(parents=True, exist_ok=True)

    run = Path(tempfile.mkdtemp(prefix="karta-showcase-"))
    print(f"Working dir: {run}", flush=True)

    # 1. Prepare visual assets & helper scripts
    wp_l = run / "wp_landscape.png"
    wp_p = run / "wp_portrait.png"
    intro_card = run / "intro_card.png"
    backdrop = run / "backdrop.png"
    generate_wallpaper(wp_l, MON_L_W, MON_L_H, seed_shift=0.0)
    generate_wallpaper(wp_p, MON_P_W, MON_P_H, seed_shift=0.8)
    generate_intro_card(intro_card)
    generate_studio_backdrop(backdrop)

    panel_py = run / "panel.py"
    panel_py.write_text(PANEL_SCRIPT)
    panel_py.chmod(0o755)

    kitty_conf = run / "kitty.conf"
    kitty_conf.write_text(
        "font_family JetBrainsMono Nerd Font\n"
        "font_size 11.0\n"
        "window_padding_width 12\n"
        "background #181825\n"
        "foreground #cdd6f4\n"
        "background_opacity 0.93\n"
        "confirm_os_window_close 0\n"
        "enable_audio_bell no\n"
        "cursor_blink_interval 0\n"
        "shell_integration disabled\n"
    )

    hypr_cfg = run / "hyprland.lua"
    hypr_cfg.write_text(
        f"hl.plugin.load({json.dumps(str(plugin))})\n"
        "hl.config({\n"
        "  general = {\n"
        "    layout = 'karta',\n"
        "    gaps_in = 8,\n"
        "    gaps_out = 16,\n"
        "    border_size = 3,\n"
        "    ['col.active_border'] = 'rgb(89b4fa)',\n"
        "    ['col.inactive_border'] = 'rgb(45475a)',\n"
        "  },\n"
        "  decoration = {\n"
        "    rounding = 12,\n"
        "    active_opacity = 1.0,\n"
        "    inactive_opacity = 0.94,\n"
        "    shadow = { enabled = true, range = 18, render_power = 3, color = 'rgb(080a12)' },\n"
        "    blur = { enabled = true, size = 6, passes = 2 },\n"
        "  },\n"
        "  animations = {\n"
        "    enabled = true,\n"
        "  },\n"
        "  input = { follow_mouse = 0 },\n"
        "  cursor = { inactive_timeout = 1, hide_on_key_press = true },\n"
        "  misc = {\n"
        "    disable_hyprland_logo = true,\n"
        "    disable_splash_rendering = true,\n"
        "    background_color = 'rgb(0d101b)',\n"
        "  },\n"
        "  plugin = {\n"
        "    karta = {\n"
        "      column_default_width = '2',\n"
        "      karta_map = 1,\n"
        "      focus_wrap = 0,\n"
        "    },\n"
        "  },\n"
        "})\n"
        "hl.curve('smooth', { type = 'bezier', points = { {0.22, 1.0}, {0.36, 1.0} } })\n"
        "hl.animation({ leaf = 'windows', enabled = 1, speed = 5, bezier = 'smooth', style = 'slide' })\n"
        "hl.animation({ leaf = 'windowsMove', enabled = 1, speed = 5, bezier = 'smooth', style = 'slide' })\n"
        "hl.animation({ leaf = 'workspaces', enabled = 1, speed = 5, bezier = 'smooth', style = 'slide' })\n"
        "hl.animation({ leaf = 'fade', enabled = 1, speed = 4, bezier = 'smooth' })\n"
    )

    env = dict(os.environ)
    env.pop("HYPRLAND_INSTANCE_SIGNATURE", None)

    instance = None
    wl_socket = None
    awww_proc = None
    rec_l = None
    rec_p = None
    beats = []  # (t_start, chapter_idx, chapter_title, keys, headline, detail)

    def ctl(*words: str) -> str:
        assert instance and instance != os.environ.get("HYPRLAND_INSTANCE_SIGNATURE")
        return subprocess.check_output(["hyprctl", "-i", instance, *words], text=True)

    def lua(code: str) -> None:
        res = ctl("eval", code)
        assert not res.lower().startswith("error"), f"Lua error for {code}: {res}"

    def query(name: str):
        return json.loads(ctl(name, "-j"))

    def karta(name: str, arg=None, wait: float = 0.65) -> None:
        call = f"hl.plugin.karta.{name}({json.dumps(arg) if arg is not None else ''})"
        lua(call)
        time.sleep(wait)

    WINDOW_TITLES = {
        "editor": "Code - core.cpp",
        "metrics": "System Metrics",
        "fetch": "Shell - karta",
        "git": "Git - main",
        "docs": "Guide - Karta Model",
        "logs": "Event Stream",
        "karta2_code": "Overview Renderer",
        "karta2_test": "Test Suite",
        "karta3_ops": "Release Features",
        "karta3_notes": "Beginner Tips",
    }

    def launch(cls: str, kind: str) -> str:
        win_title = WINDOW_TITLES.get(kind, kind)
        cmd = f"kitty --config {kitty_conf} --class {cls} --title {shlex.quote(win_title)} python3 {panel_py} {kind}"
        lua(f"hl.dispatch(hl.dsp.exec_cmd({json.dumps(cmd)}))")
        for _ in range(100):
            client = next((c for c in query("clients") if c["class"] == cls), None)
            if client:
                time.sleep(0.35)
                return client["address"]
            time.sleep(0.08)
        raise RuntimeError(f"Window did not appear: {cls}")

    def focus_win(address: str, wait: float = 0.25) -> None:
        lua(f"hl.dispatch(hl.dsp.focus({{window={json.dumps('address:' + address)}}}))")
        time.sleep(wait)

    hypr_log = (run / "hyprland.log").open("w")
    hypr_proc = subprocess.Popen(["Hyprland", "-c", str(hypr_cfg)], env=env, stdout=hypr_log, stderr=hypr_log)

    try:
        for _ in range(100):
            instances = json.loads(subprocess.check_output(["hyprctl", "instances", "-j"], text=True))
            found = next((i for i in instances if i["pid"] == hypr_proc.pid), None)
            if found:
                instance = found["instance"]
                wl_socket = found.get("wl_socket")
                break
            assert hypr_proc.poll() is None, "Nested Hyprland exited unexpectedly"
            time.sleep(0.1)
        assert instance and wl_socket, "Failed to discover nested Hyprland"
        time.sleep(0.5)
        errs = ctl("configerrors").strip()
        assert not errs, f"Config errors: {errs}"

        # Create Landscape + Portrait headless outputs and remove initial WL-1
        ctl("output", "create", "headless", "DEMO-L")
        ctl("output", "create", "headless", "DEMO-P")
        lua(f'hl.monitor({{output="DEMO-L",mode="{MON_L_W}x{MON_L_H}@{FPS}",position="0x0",scale=1}})')
        lua(f'hl.monitor({{output="DEMO-P",mode="{MON_P_W}x{MON_P_H}@{FPS}",position="{MON_L_W}x0",scale=1}})')
        time.sleep(0.5)
        for m in query("monitors"):
            if m["name"] not in ("DEMO-L", "DEMO-P"):
                ctl("output", "remove", m["name"])
        time.sleep(0.5)

        nested_env = dict(env, WAYLAND_DISPLAY=wl_socket, HYPRLAND_INSTANCE_SIGNATURE=instance)

        awww_proc = subprocess.Popen(
            ["awww-daemon"],
            env=nested_env,
            stdout=open(run / "awww.log", "w"),
            stderr=subprocess.STDOUT,
        )
        time.sleep(0.8)
        subprocess.run(["awww", "img", "-o", "DEMO-L", str(wp_l), "--transition-type", "none"], env=nested_env, check=False)
        subprocess.run(["awww", "img", "-o", "DEMO-P", str(wp_p), "--transition-type", "none"], env=nested_env, check=False)
        time.sleep(0.5)

        # Populate Karta 1 (Row 1, Page 1) first so it is never empty/recycled
        lua('hl.dispatch(hl.dsp.focus({monitor="DEMO-P"}))')
        w_docs = launch("guide", "docs")
        launch("events", "logs")
        focus_win(w_docs, wait=0.2)

        lua('hl.dispatch(hl.dsp.focus({monitor="DEMO-L"}))')
        w_editor = launch("code", "editor")
        w_metrics = launch("metrics", "metrics")
        w_fetch = launch("shell", "fetch")
        launch("git", "git")
        focus_win(w_editor, wait=0.3)

        # Populate Karta 2 (Row 1, Page 2)
        karta("switch_workspace", "r", wait=0.5)
        launch("preview", "karta2_code")
        lua('hl.dispatch(hl.dsp.focus({monitor="DEMO-P"}))')
        launch("tests", "karta2_test")
        time.sleep(0.75)

        # Return to Karta 1, then populate Karta 3 (Row 2, Page 1) for 2D rows
        lua('hl.dispatch(hl.dsp.focus({monitor="DEMO-L"}))')
        karta("switch_workspace", "l", wait=0.5)
        karta("switch_workspace", "d", wait=0.5)
        launch("release", "karta3_ops")
        lua('hl.dispatch(hl.dsp.focus({monitor="DEMO-P"}))')
        launch("notes", "karta3_notes")
        time.sleep(0.75)

        # Return to Karta 1 and wait for setup Karta Map HUD to fade cleanly
        lua('hl.dispatch(hl.dsp.focus({monitor="DEMO-L"}))')
        karta("switch_workspace", "u", wait=0.5)
        focus_win(w_editor, wait=0.35)
        ctl("dismissnotify", "-1")
        time.sleep(1.8)

        # Start synchronized dual-output recording
        raw_l = run / "raw_l.mp4"
        raw_p = run / "raw_p.mp4"
        rec_l = subprocess.Popen(
            ["wf-recorder", "-o", "DEMO-L", "-r", str(FPS), "-p", "crf=15", "-f", str(raw_l)],
            env=nested_env,
            stdout=open(run / "rec_l.log", "w"),
            stderr=subprocess.STDOUT,
        )
        rec_p = subprocess.Popen(
            ["wf-recorder", "-o", "DEMO-P", "-r", str(FPS), "-p", "crf=15", "-f", str(raw_p)],
            env=nested_env,
            stdout=open(run / "rec_p.log", "w"),
            stderr=subprocess.STDOUT,
        )
        t0 = time.monotonic()

        def beat(chap_idx: int, chap_title: str, keys: str, headline: str, detail: str) -> None:
            beats.append((time.monotonic() - t0, chap_idx, chap_title, keys, headline, detail))

        time.sleep(0.55)

        # ---- STEP 1: Scrolling Lanes (Auto Row / Auto Col) ----
        beat(
            1,
            "Scrolling Lanes",
            "Super + H / L",
            "Scroll windows horizontally on Landscape (auto row)",
            "Windows line up side-by-side instead of shrinking into tiny tiles",
        )
        time.sleep(0.80)
        karta("move_focus", "r", wait=0.80)
        karta("move_focus", "r", wait=0.80)
        karta("move_focus", "r", wait=0.80)

        beat(
            1,
            "Scrolling Lanes",
            "Ctrl + Super + L · Super + J / K",
            "Jump to Portrait and scroll vertically (auto column)",
            "Tall monitors automatically switch to vertical scrolling — cursor follows",
        )
        karta("focus_monitor", "r", wait=0.80)
        karta("move_focus", "d", wait=0.80)
        karta("move_focus", "u", wait=0.80)
        karta("focus_monitor", "l", wait=0.65)

        # ---- STEP 2: Overlapping Card Stacks ----
        beat(
            2,
            "Card Stacks",
            "Super + Alt + H",
            "Merge 3+ windows into a fanned card stack",
            "Add Alt to carry windows — 3+ stacked windows automatically become cards",
        )
        focus_win(w_metrics, wait=0.35)
        karta("move_window", "l", wait=0.90)  # 2-window vertical split
        focus_win(w_fetch, wait=0.35)
        karta("move_window", "l", wait=1.15)  # 3-window overlapping card deck!

        beat(
            2,
            "Card Stacks",
            "Super + J / K",
            "Cycle cards inside the stack — active pops to front",
            "Focused window takes 61.8% while background cards peek with edge labels",
        )
        karta("move_focus", "u", wait=0.95)
        karta("move_focus", "u", wait=0.95)
        karta("move_focus", "d", wait=0.95)

        # ---- STEP 3: Swap & Expand ----
        beat(
            3,
            "Swap & Expand",
            "Super + Shift + L / H",
            "Swap active windows across neighboring stacks in place",
            "Trades windows cleanly while preserving each stack's size and cards",
        )
        karta("swap_window", "r", wait=1.15)
        karta("swap_window", "l", wait=0.95)

        beat(
            3,
            "Swap & Expand",
            "Super + F",
            "Expand the focused stack to fill the monitor",
            "Stays inside Karta's scrolling lane — press Super + F again to restore",
        )
        karta("toggle_fullscreen", wait=1.45)
        karta("toggle_fullscreen", wait=1.00)

        # ---- STEP 4: Direct Cross-Monitor Transfer ----
        beat(
            4,
            "Cross-Monitor",
            "Ctrl + Super + Alt + L",
            "Send a window straight to another monitor",
            "Moves directly to Portrait and adapts from row layout to column layout",
        )
        karta("move_focus", "r", wait=0.45)
        karta("move_window_to_monitor", "r", wait=1.45)

        beat(
            4,
            "Cross-Monitor",
            "Ctrl + Super + Alt + H",
            "Pull the window right back to Landscape",
            "Focus and pointer stay glued to your window across monitors",
        )
        karta("move_window_to_monitor", "l", wait=1.15)

        # ---- STEP 5: 2D Karta Workspaces & Active-Spine Live Map ----
        beat(
            5,
            "2D Karta Map",
            "Super + N / M / , / .",
            "Switch all monitors together across 2D workspace rows",
            "Left/Right moves inside a row · Up/Down jumps rows along the center spine",
        )
        karta("switch_workspace", "r", wait=1.55)  # Row 1: Karta 1 -> Karta 2 (Row 2 Karta 3 aligns below!)
        karta("switch_workspace", "d", wait=1.55)  # Pure vertical slide down -> Row 2 Karta 3
        karta("switch_workspace", "u", wait=1.35)  # Pure vertical slide up -> Row 1 remembered Karta 2
        karta("switch_workspace", "l", wait=1.25)  # Horizontal slide left -> Row 1 Karta 1

        beat(
            5,
            "2D Karta Map",
            "Super + Alt + .",
            "Carry the focused window into an adjacent karta",
            "All monitors follow in lockstep while centered live thumbnails show the move",
        )
        karta("move_window_to_workspace", "r", wait=1.95)

        # ---- STEP 6: Interactive Overview & Smart Minimap ----
        beat(
            6,
            "Overview",
            "Super + I",
            "Open Overview to preview stacks without moving windows",
            "Real window geometry stays untouched · compact live minimap appears below",
        )
        karta("toggle_overview", wait=1.50)

        beat(
            6,
            "Overview",
            "Super + H / L",
            "Glide focus across stacks — minimap follows active monitor",
            "Selection outline slides smoothly from Landscape right over to Portrait",
        )
        karta("move_focus", "l", wait=1.05)
        karta("move_focus", "r", wait=1.05)
        karta("move_focus", "r", wait=1.55)  # Minimap hops onto Portrait!
        karta("move_focus", "l", wait=1.15)  # Minimap hops back onto Landscape!

        beat(
            6,
            "Overview",
            "Super + N / M / ,",
            "Preview other kartas live in Overview (or click the map)",
            "Switch rows or pages in preview — cancel anytime to return safely",
        )
        karta("switch_workspace", "d", wait=1.35)
        karta("switch_workspace", "u", wait=1.20)
        karta("switch_workspace", "l", wait=1.30)

        beat(
            6,
            "Overview",
            "Super + I",
            "Accept to land directly on your chosen karta & window",
            "Or simply release Super after navigating to auto-commit",
        )
        karta("toggle_overview", wait=1.80)

        total_dur = time.monotonic() - t0
        print(f"Recorded live choreography duration: {total_dur:.2f}s ({len(beats)} beats)", flush=True)

        rec_l.send_signal(signal.SIGINT)
        rec_p.send_signal(signal.SIGINT)
        rec_l.wait(timeout=8)
        rec_p.wait(timeout=8)
        rec_l = rec_p = None

    finally:
        for proc in (rec_l, rec_p):
            if proc and proc.poll() is None:
                proc.send_signal(signal.SIGINT)
                try:
                    proc.wait(timeout=4)
                except subprocess.TimeoutExpired:
                    proc.kill()
        if awww_proc and awww_proc.poll() is None:
            awww_proc.terminate()
        hypr_proc.terminate()
        try:
            hypr_proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            hypr_proc.kill()
        hypr_log.close()

    def probe_dur(p: Path) -> float:
        out = subprocess.check_output(
            ["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "default=nw=1:nk=1", str(p)],
            text=True,
        ).strip()
        return float(out)

    dur_l = probe_dur(raw_l)
    dur_p = probe_dur(raw_p)
    trim_start = 0.50
    live_dur = max(dur_l, dur_p, total_dur - 0.10) - trim_start
    print(f"Raw durations: L={dur_l:.2f}s, P={dur_p:.2f}s, total={total_dur:.2f}s -> live clip {live_dur:.2f}s", flush=True)

    # Render crisp beginner HUD overlays for each beat
    hud_inputs = []
    hud_windows = []
    for idx, (ts, chap_idx, chap_title, keys, headline, detail) in enumerate(beats):
        t_begin = max(0.0, ts - trim_start)
        t_end = (beats[idx + 1][0] - trim_start) if idx + 1 < len(beats) else live_dur
        t_end = min(live_dur, max(t_begin + 0.25, t_end))
        prog = (t_begin + t_end) / 2.0 / max(0.1, live_dur)
        hud_png = run / f"hud_{idx:02d}.png"
        generate_hud_overlay(hud_png, chap_idx, 6, chap_title, keys, headline, detail, prog)
        hud_inputs.append(hud_png)
        hud_windows.append((t_begin, t_end))

    # Build ffmpeg filter_complex:
    # [0] intro_card, [1] backdrop, [2] raw_l, [3] raw_p, [4..N] HUD overlays
    cmd = [
        "ffmpeg", "-y", "-hide_banner", "-loglevel", "warning",
        "-loop", "1", "-t", f"{INTRO_SEC:.3f}", "-framerate", str(FPS), "-i", str(intro_card),
        "-loop", "1", "-t", f"{live_dur:.3f}", "-framerate", str(FPS), "-i", str(backdrop),
        "-ss", f"{trim_start:.3f}", "-t", f"{live_dur:.3f}", "-i", str(raw_l),
        "-ss", f"{trim_start:.3f}", "-t", f"{live_dur:.3f}", "-i", str(raw_p),
    ]
    for hp in hud_inputs:
        cmd += ["-i", str(hp)]

    filters = [
        f"[0:v]fps={FPS},format=rgba,fade=t=in:st=0:d=0.35[intro]",
        f"[1:v]fps={FPS},format=rgba[bg]",
        f"[2:v]tpad=stop_mode=clone:stop_duration=4.0,fps={FPS},scale={MON_L_W}:{MON_L_H},setsar=1,format=rgba[ml]",
        f"[3:v]tpad=stop_mode=clone:stop_duration=4.0,fps={FPS},scale={MON_P_W}:{MON_P_H},setsar=1,format=rgba[mp]",
        f"[bg][ml]overlay={MON_L_X}:{MON_L_Y}:shortest=1[s1]",
        f"[s1][mp]overlay={MON_P_X}:{MON_P_Y}:shortest=1[s2]",
    ]
    prev = "s2"
    for i, (t1, t2) in enumerate(hud_windows):
        inp = i + 4
        nxt = f"h{i}"
        filters.append(f"[{prev}][{inp}:v]overlay=0:0:enable='between(t,{t1:.3f},{t2:.3f})'[{nxt}]")
        prev = nxt

    xfade_offset = max(0.2, INTRO_SEC - XFADE_SEC)
    total_out_dur = INTRO_SEC + live_dur - XFADE_SEC
    fade_out_t = max(1.0, total_out_dur - 0.65)
    filters.append(
        f"[intro][{prev}]xfade=transition=fade:duration={XFADE_SEC:.3f}:offset={xfade_offset:.3f},"
        f"fade=t=out:st={fade_out_t:.3f}:d=0.65,format=yuv420p[vout]"
    )

    cmd += [
        "-filter_complex", ";".join(filters),
        "-map", "[vout]",
        "-c:v", "libx264", "-preset", "slow", "-crf", "19",
        "-movflags", "+faststart",
        str(args.mp4),
    ]
    print("Compositing 1920x1080 MP4 with concept intro card...", flush=True)
    subprocess.check_call(cmd)

    # Generate compact, crisp palette-optimized README preview GIF (< 10 MB for GitHub proxy)
    palette = run / "palette.png"
    gif_vf = f"fps={args.gif_fps},scale={args.gif_width}:-1:flags=lanczos"
    print(f"Generating optimized README GIF ({args.gif_width}px @ {args.gif_fps}fps)...", flush=True)
    subprocess.check_call([
        "ffmpeg", "-y", "-hide_banner", "-loglevel", "warning",
        "-i", str(args.mp4),
        "-vf", f"{gif_vf},palettegen=max_colors=128:stats_mode=diff",
        "-frames:v", "1", "-update", "1",
        str(palette),
    ])
    subprocess.check_call([
        "ffmpeg", "-y", "-hide_banner", "-loglevel", "warning",
        "-i", str(args.mp4), "-i", str(palette),
        "-lavfi", f"{gif_vf}[x];[x][1:v]paletteuse=dither=bayer:bayer_scale=3:diff_mode=rectangle",
        str(args.gif),
    ])

    # Extract review keyframes (intro + 1 per beat) for visual inspection
    frames_dir = run / "review_frames"
    frames_dir.mkdir(exist_ok=True)
    subprocess.check_call([
        "ffmpeg", "-y", "-hide_banner", "-loglevel", "error",
        "-ss", "1.200", "-i", str(args.mp4),
        "-frames:v", "1", str(frames_dir / "intro_concept_card.png"),
    ])
    for beat_idx, ((t1, t2), (_, chap_idx, _, _, _, _)) in enumerate(zip(hud_windows, beats)):
        sample_t = min(total_out_dur - 0.25, xfade_offset + t1 + min(1.25, (t2 - t1) * 0.60))
        subprocess.check_call([
            "ffmpeg", "-y", "-hide_banner", "-loglevel", "error",
            "-ss", f"{sample_t:.3f}", "-i", str(args.mp4),
            "-frames:v", "1", str(frames_dir / f"beat{beat_idx:02d}_chap{chap_idx}.png"),
        ])

    mp4_mb = args.mp4.stat().st_size / (1024 * 1024)
    gif_mb = args.gif.stat().st_size / (1024 * 1024)
    print(f"DONE! MP4: {args.mp4} ({mp4_mb:.2f} MB), GIF: {args.gif} ({gif_mb:.2f} MB)", flush=True)
    print(f"Review frames: {frames_dir}", flush=True)


if __name__ == "__main__":
    main()
