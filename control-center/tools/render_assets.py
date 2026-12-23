#!/usr/bin/env python3
"""Render the panel PNGs (glyphs, dock icon, badges) from the browser mockup.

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

# Dock icon: one solid white shape on Sony's 48px icon grid (drawn at 48, 96 on a 4K output) and
# about 32 wide and high like its own dock glyphs. The Dcord face is cut out of the bubble.
_BUBBLE = """<g{at}><path fill="#fff" d="M20 8h8c6.900 0 12 5 12 11.500v3C40 29 34.900 34 28 34h-5.500l-6.200 5.300c-1.300 1.100-3.300.2-3.300-1.500v-5.300
 C9.800 30.300 8 26.800 8 22.500v-3C8 13 13.100 8 20 8Z"/><g fill="#000"><rect x="14.500" y="16" width="4.500" height="7" rx="2.250"/>
 <rect x="24" y="16" width="4.500" height="7" rx="2.250"/><path d="M16.500 27q5 4 10 0" stroke="#000" stroke-width="3" stroke-linecap="round" fill="none"/></g></g>"""
# Muted or deafened: a slashed mic or headset at the lower right, on its own 24px grid.
_VOICE = {
    "muted": ('<rect x="7.500" y="1" width="9" height="13" rx="4.500" fill="#fff"/><path d="M3.500 11a8.500 8.500 0 0 0 17 0M12 19.500V23" stroke="#fff" stroke-width="3" stroke-linecap="round" fill="none"/>',
              "M3 3 21 21"),
    "deaf": ('<path d="M4 15v-3a8 8 0 0 1 16 0v3" stroke="#fff" stroke-width="3" fill="none"/><rect x="1.500" y="13" width="7" height="9.500" rx="2.800" fill="#fff"/><rect x="15.500" y="13" width="7" height="9.500" rx="2.800" fill="#fff"/>',
             "M6 1 15 23"), # steeper, so both cups stay visible
}
# Room at the top right for the badge panel.js draws there (in the image, Sony would tint it).
_BADGE = {"": '<circle cx="39" cy="9.500" r="10"/>', "live": '<rect x="24.500" y="0" width="27" height="18.500" rx="7"/>'}


def dock(voice, badge):
    white = '<rect x="-9" y="-9" width="66" height="66" fill="#fff"/>'
    cut, second = _BADGE[badge], ""
    if voice:
        shape, line = _VOICE[voice]
        slash = lambda color, width: f'<path d="{line}" stroke="{color}" stroke-width="{width}" stroke-linecap="round"/>'
        cut += '<rect x="22.500" y="19" width="32" height="34" rx="11"/>'
        second = (f'<mask id="slash" maskUnits="userSpaceOnUse" x="-9" y="-9" width="66" height="66">{white}{slash("#000", 7)}</mask>'
                  f'<g transform="translate(24 21)"><g mask="url(#slash)">{shape}</g>{slash("#fff", 2.8)}</g>')
    bubble = _BUBBLE.format(at=' transform="translate(-4 .5) scale(.92)"' if voice else ' transform="translate(-2 2)"')
    # The face is black in the mask as well, so it is a hole and not a colour.
    return (f'<svg viewBox="0 0 48 48" style="width:48px;height:48px;display:block;stroke:none"><mask id="cut" maskUnits="userSpaceOnUse" x="0" y="0" width="48" height="48">'
            f'{bubble}<g fill="#000">{cut}</g></mask><rect width="48" height="48" fill="#fff" mask="url(#cut)"/>{second}</svg>')


# Discord's own status shapes: unit-square masks, black parts are cut out.
STATUS = {
    "online": ("#23a55a", ""),
    "idle": ("#f0b232", '<circle cx=".25" cy=".25" r=".375"/>'),
    "dnd": ("#f23f43", '<rect x=".125" y=".375" width=".75" height=".25" rx=".125"/>'),
    "offline": ("#80848e", '<circle cx=".5" cy=".5" r=".25"/>'),
}


def status_svg(color, cut):
    return (f'<svg viewBox="0 0 1 1" style="width:48px;height:48px;display:block;stroke:none"><mask id="s" maskUnits="userSpaceOnUse" x="0" y="0" width="1" height="1">'
            f'<circle cx=".5" cy=".5" r=".5" fill="#fff"/><g fill="#000">{cut}</g></mask><rect width="1" height="1" fill="{color}" mask="url(#s)"/></svg>')


# Live: the in-game overlay's red broadcast mark, a pill so nobody takes it for Do Not Disturb.
LIVE = """<svg viewBox="0 0 22 15" style="width:44px;height:30px;display:block;stroke:none"><rect width="22" height="15" rx="5" fill="#f23f43"/>
<circle cx="11" cy="7.500" r="2.100" fill="#fff"/><path d="M7.200 4.300a5 5 0 0 0 0 6.400M14.800 4.300a5 5 0 0 1 0 6.400M4.600 2.900a8 8 0 0 0 0 9.200M17.400 2.900a8 8 0 0 1 0 9.200"
 stroke="#fff" stroke-width="1.500" stroke-linecap="round" fill="none"/></svg>"""


with sync_playwright() as p:
    browser = p.chromium.launch(executable_path=os.environ.get("CHROMIUM"))
    page = browser.new_page(viewport=dict(width=1280, height=720), device_scale_factor=2, reduced_motion="reduce")
    page.goto(Path(os.environ["MOCKUP"]).resolve().as_uri())
    page.add_style_tag(content="html,body{background:transparent!important;min-height:0}"
                       "#x{display:inline-block;position:absolute;left:0;top:0}#x svg{width:48px;height:48px;display:block}")

    def save(name, html, color=WHITE):
        page.evaluate("([h,c])=>{document.body.innerHTML='<div id=x>'+h+'</div>';x.style.color=c}", [html, color])
        page.wait_for_timeout(40)
        page.locator("#x").screenshot(path=str(OUT / f"{name}.png"), omit_background=True)

    for name, (glyph, color) in GLYPHS.items():
        save(name, page.evaluate("n=>icon(n)", glyph), color)
    for voice in ("", *_VOICE):
        for badge in _BADGE:
            save("-".join(filter(None, ["dock", voice, badge])), dock(voice, badge))
    save("status-live", LIVE)
    for name, shape in STATUS.items():
        save("status-" + name, status_svg(*shape))
    for name, color in {"rooms": WHITE, "rooms-green": GREEN}.items():
        bars = "".join(f'<path d="M{x} {12-n}v{2*n}"/>' for x, n in ((3, 1.5), (7.5, 5), (12, 8.5), (16.5, 5), (21, 1.5)))
        save(name, f'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">{bars}</svg>', color)
    browser.close()
