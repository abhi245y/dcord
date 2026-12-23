#!/usr/bin/env python3
"""Render the panel PNGs (glyphs, avatars, dock icon) from the browser mockup.

Dev-time only; the PNGs in assets/ are committed. MOCKUP is the mockup's index.html. Set CHROMIUM if Playwright's
own browser is missing.
"""
import os
from pathlib import Path
from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "assets"
WHITE, RED, GREEN = "#f8f9ff", "#ff8585", "#5ce698"
GLYPHS = {n: (n, WHITE) for n in (
    "back next mic muted headset deaf live chat settings speaker hash bell off send").split()}
GLYPHS |= {"leave": ("leave", RED), "speaker-off": ("speakerOff", "#ff9292"),
           "speaker-green": ("speaker", GREEN)}
AVATARS = "nova rin kai you mountain".split()

# Dock icon: solid white glyph on a 48px grid, like Sony's own dock glyphs.
# The Dcord face is cut out of the front bubble; a gap separates the back one.
DOCK = """<svg viewBox="0 0 48 48" style="width:48px;height:48px;display:block;stroke:none">
<defs>
 <path id="front" d="M17.5 8.5h7C32 8.5 36 13.4 36 20.4S32 32.3 24.5 32.3h-8.2c-1.6 0-2.4.5-3.5 1.6
  l-2.7 2.9c-1.6 1.7-4 .6-3.7-1.6l.5-4.6C5.2 28 4.5 24.5 4.5 20.4 4.5 13.4 10 8.5 17.5 8.500Z"/>
 <mask id="face" maskUnits="userSpaceOnUse" x="0" y="0" width="48" height="48"><rect width="48" height="48" fill="#fff"/>
  <rect x="13.3" y="15.6" width="3.8" height="5.6" rx="1.9" fill="#000"/>
  <rect x="24.3" y="15.6" width="3.8" height="5.6" rx="1.9" fill="#000"/>
  <path d="M16.8 24.600q3.9 3.3 7.8 0" stroke="#000" stroke-width="2.6" stroke-linecap="round" fill="none"/></mask>
 <mask id="gap" maskUnits="userSpaceOnUse" x="0" y="0" width="48" height="48"><rect width="48" height="48" fill="#fff"/>
  <use href="#front" fill="#000" stroke="#000" stroke-width="5" stroke-linejoin="round"/></mask>
</defs>
<use href="#front" fill="#fff" mask="url(#face)"/>
<path mask="url(#gap)" fill="#fff" d="M30 17.500h7c4.5 0 7.5 4 7.5 9.3 0 3-.6 5.2-1.7 6.900l.5 3.600c.3 2-1.8 3-3.3 1.6
 l-2.3-2.300c-.8-.8-1.5-1-2.7-1H31c-4.5 0-7-3-7-8.800S26 17.5 30 17.500Z"/>
</svg>"""

# Dock states: a slashed mic or headset takes the back bubble's place, live leaves a gap
# at the top right, where panel.js draws the red dot (in the image, Sony would tint it).
# Sony's own badges only offer lamps, battery and "new", so these are whole icons.
_front = DOCK.split("<defs>")[1].split("</defs>")[0]
# Steeper through the headset, so both cups stay visible.
_LINE = {"": "", "muted": "M2.500 2.500 21.500 21.500", "deaf": "M6.500 .5 14.500 23.500"}
_SLASH = '<path d="{}" stroke="{}" stroke-width="{}" stroke-linecap="round"/>'
_STATE = {
    "": "",
    "muted": '<rect x="7.500" y="1" width="9" height="13.500" rx="4.500" fill="#fff"/><path d="M3.500 11a8.500 8.500 0 0 0 17 0M12 19.500V22.500" stroke="#fff" stroke-width="2.600" stroke-linecap="round" fill="none"/>',
    "deaf": '<path d="M4 15v-3a8 8 0 0 1 16 0v3" stroke="#fff" stroke-width="2.600" fill="none"/><rect x="2" y="13" width="6.500" height="9" rx="2.500" fill="#fff"/><rect x="15.500" y="13" width="6.500" height="9" rx="2.500" fill="#fff"/>',
}


# Discord's own status shapes: unit-square masks, black parts are cut out.
STATUS = {
    "online": ("#23a55a", ""),
    "idle": ("#f0b232", '<circle cx=".25" cy=".25" r=".375"/>'),
    "dnd": ("#f23f43", '<rect x=".125" y=".375" width=".75" height=".25" rx=".125"/>'),
    "offline": ("#80848e", '<circle cx=".5" cy=".5" r=".25"/>'),
    "streaming": ("#593695", '<path d="M.35 .25L.78 .5L.35 .75Z"/>'),
}


def status_svg(color, cut):
    return (f'<svg viewBox="0 0 1 1" style="width:48px;height:48px;display:block;stroke:none"><mask id="s" maskUnits="userSpaceOnUse" x="0" y="0" width="1" height="1">'
            f'<circle cx=".5" cy=".5" r=".5" fill="#fff"/><g fill="#000">{cut}</g></mask><rect width="1" height="1" fill="{color}" mask="url(#s)"/></svg>')


def dock_state(voice):
    cut = '<rect x="20" y="17.500" width="30" height="32" rx="11" fill="#000"/>' if voice else '<use href="#front" fill="#000" stroke="#000" stroke-width="5"/>'
    dot_gap = '<circle cx="39" cy="9.500" r="10" fill="#000"/>'
    back = DOCK.split('<path mask="url(#gap)"')[1].split("/>")[0]
    second = (f'<g transform="translate(21 19.500) scale(1.04)"><g mask="url(#slash)">{_STATE[voice]}</g>{_SLASH.format(_LINE[voice], "#fff", 2.4)}</g>'
              if voice else f'<path mask="url(#gap)"{back}/>')
    return f"""<svg viewBox="0 0 48 48" style="width:48px;height:48px;display:block;stroke:none"><defs>{_front}
<mask id="cut" maskUnits="userSpaceOnUse" x="0" y="0" width="48" height="48"><rect width="48" height="48" fill="#fff"/>{cut if voice else ""}{dot_gap}</mask>
<mask id="slash" maskUnits="userSpaceOnUse" x="-2" y="-2" width="28" height="28"><rect x="-2" y="-2" width="28" height="28" fill="#fff"/>{_SLASH.format(_LINE[voice], "#000", 6) if voice else ""}</mask></defs>
<g mask="url(#cut)"><g transform="{"translate(-2 -4) scale(.92)" if voice else ""}"><use href="#front" fill="#fff" mask="url(#face)"/></g>{"" if voice else second}</g>{second if voice else ""}</svg>"""


with sync_playwright() as p:
    browser = p.chromium.launch(executable_path=os.environ.get("CHROMIUM"))
    page = browser.new_page(viewport=dict(width=1280, height=720), device_scale_factor=2, reduced_motion="reduce")
    page.goto(Path(os.environ["MOCKUP"]).resolve().as_uri())
    page.add_style_tag(content="html,body{background:transparent!important;min-height:0}"
                       "#x{display:inline-block;position:absolute;left:0;top:0}#x svg{width:48px;height:48px;display:block}"
                       "#x .avatar{width:88px;height:88px;display:block}")

    def save(name, html, color=WHITE):
        page.evaluate("([h,c])=>{document.body.innerHTML='<div id=x>'+h+'</div>';x.style.color=c}", [html, color])
        page.wait_for_timeout(40)
        page.locator("#x").screenshot(path=str(OUT / f"{name}.png"), omit_background=True)

    for name, (glyph, color) in GLYPHS.items():
        save(name, page.evaluate("n=>icon(n)", glyph), color)
    for name in AVATARS:
        save(name, page.evaluate("n=>avatar(n)", name))
    for voice in (None, *_STATE):
        save("-".join(filter(None, ["dock", voice])), dock_state(voice))
    for name, shape in STATUS.items():
        save("status-" + name, status_svg(*shape))
    for name, color in {"rooms": WHITE, "rooms-green": GREEN}.items():
        bars = "".join(f'<path d="M{x} {12-n}v{2*n}"/>' for x, n in ((3, 1.5), (7.5, 5), (12, 8.5), (16.5, 5), (21, 1.5)))
        save(name, f'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">{bars}</svg>', color)
    browser.close()
