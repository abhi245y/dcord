#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Makes the guide's theme gallery: one picture a theme, one of all themes, and the page.

    python3 tools/theme_gallery.py <pages> <overlay>

<pages>/<id>/ holds the app's pictures (make -C app host-snapshots, then
DCORD_THEME=<id> hui_snapshots app/assets <pages>/<id>) and <overlay>/<id>.png the overlay's
(overlay/tools/preview.py). Both show made-up people and servers only. Needs Pillow.
"""
import json
import os
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(__file__))
import themes  # noqa: E402

GUIDE = os.path.join(os.path.dirname(__file__), "..", "guide")
PAGES = ("01-Dcord-home-after-settings", "01-Dcord-tab-servers", "01-Dcord-chat", "01-Dcord-voice-room", "01-Dcord-settings-voice")
INTRO = """# Themes

A theme changes the colours of the app, of the overlay in games, and of the controller's light bar while Dcord is in front. It also has its own stock pictures for servers, voice rooms and people that have no picture of their own. To choose one, go to **Settings**, **Appearance**, **Theme**. The screenshots on this page use made-up people and servers.

![All 38 themes](../screenshots/themes/all.webp)
"""
GROUPS = {
    "Dcord": "This group has the default theme, Dcord, and 10 themes made for Dcord.",
    "Solid": "These 4 themes each have one flat page colour.",
    "Colour blends": "These 23 themes have a page with a soft gradient.",
}


def grid(pictures, columns, w, gap):
    h, rows = w * 9 // 16, -(-len(pictures) // columns)
    out = Image.new("RGB", (columns * (w + gap) - gap, rows * (h + gap) - gap), (24, 25, 28))
    for i, path in enumerate(pictures):
        with Image.open(path) as im:
            out.paste(im.convert("RGB").resize((w, h), Image.LANCZOS), (i % columns * (w + gap), i // columns * (h + gap)))
    return out


def main(pages, overlay):
    everything = themes.load_all()
    out = os.path.join(GUIDE, "screenshots", "themes")
    os.makedirs(out, exist_ok=True)
    text, group = [INTRO], None
    for t in everything:
        with open(os.path.join(themes.DIR, t["file"]), encoding="utf-8") as f:
            about = json.load(f)["$description"]
        slug = t["file"].removesuffix(".tokens.json")
        shots = [os.path.join(pages, str(t["id"]), p + ".png") for p in PAGES] + [os.path.join(overlay, "%d.png" % t["id"])]
        grid(shots, 2, 800, 8).save(os.path.join(out, slug + ".webp"), quality=80, method=6)
        if t["group"] != group:
            group = t["group"]
            text.append("## %s\n\n%s\n" % (group, GROUPS[group]))
        text.append("### %s\n\n%s\n\n![%s: Home, servers, a chat, a voice room, Settings and the overlay](../screenshots/themes/%s.webp)\n" % (
            t["name"], about, t["name"], slug))
    grid([os.path.join(pages, str(t["id"]), PAGES[0] + ".png") for t in everything], 6, 400, 6).save(
        os.path.join(out, "all.webp"), quality=80, method=6)
    os.makedirs(os.path.join(GUIDE, "themes"), exist_ok=True)
    with open(os.path.join(GUIDE, "themes", "index.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(text))


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(*sys.argv[1:])
