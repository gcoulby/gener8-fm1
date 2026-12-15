#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""GENER8's look for the site fm1-base's make_site.py writes: run on its output after it.

  tools/site_theme.py SITE_DIR

- Every page is dark, in the colours of GENER8's own screen (app/app.c C_BG, C_INK, C_GEN and the rest).
- The front page and the manual use Barlow, which the site serves in fonts/.
- The manual gets a sidebar of its sections that stays in view, VitePress style. On a narrow screen it opens from a
  Contents button.
- {{VERSION}} and {{PKG}} in the manual become the version and the package's file name, as make_site.py does for
  the front page. They are read from firmware/gener8-VERSION.fwsc.

- GENER8 is installed from The Firmware Hub or with M-Flasher, never from this site: install/ becomes a page that
  explains both, with a link to each, and m-bootloader, which only fm1-base's installer offered, goes.

The emulator already has a dark palette behind data-theme="dark". This turns it on and gives it GENER8's
colours."""
import html
import re
import sys
from pathlib import Path

# GENER8 on The Firmware Hub, which installs it
HUB = "https://thefirmwarehub.com/#fw-gener8"
MFLASHER = "https://jvitkauskas.github.io/m-apps/flasher/"

# the manual's sidebar groups: a heading, then the section number it starts at
GROUPS = [("Start here", 1), ("Making patches", 4), ("Reference", 8), ("Help", 16)]

# GENER8's screen: C_BG, C_INK, C_GEN (amber), C_TRANS (teal), C_FX (violet), C_MAP, C_WARN. --muted is C_INK_DIM
# lifted to 4.5:1 on the ground.
PALETTE = """
  --g-bg: #0b0b0e; --g-panel: #131317; --g-raise: #1b1b20; --g-rule: #2a2a31; --g-ink: #e9e4da; --g-muted: #a29e96;
  --g-gen: #f0a830; --g-trans: #3cc8b4; --g-fx: #9a7cf0; --g-map: #96b0cc; --g-warn: #ff6050;
"""

PAGE_CSS = """
:root {""" + PALETTE + """
  --paper: var(--g-bg); --sheet: var(--g-raise); --rule: var(--g-rule); --ink: var(--g-ink); --muted: var(--g-muted);
  --hot: var(--g-gen); --hot-t: rgba(240, 168, 48, .14); --hot-ink: var(--g-gen);
  --cool: var(--g-trans); --cool-t: rgba(60, 200, 180, .08);
  --bar: 56px; --side: 264px;
  color-scheme: dark;
}
body { font: 400 17px/1.65 "Barlow", "Helvetica Neue", Arial, sans-serif; padding: 0; }
h1, h2, h3, .site .home, .sidebar .group { font-family: "Barlow Semi Condensed", "Barlow", sans-serif; }
h1 { font-size: 2.6rem; letter-spacing: .04em; }
h2 { border-top: 1px solid var(--g-rule); padding-top: 1.6rem; margin-top: 3.2rem; font-size: 1.5rem; scroll-margin-top: calc(var(--bar) + 16px); }
h2 .num { color: var(--g-gen); }
a { color: var(--g-gen); text-decoration-color: rgba(240, 168, 48, .45); text-decoration-thickness: 1px; }
a:hover { background: none; text-decoration-color: var(--g-gen); }
strong { color: #fff; }
code { background: var(--g-raise); color: var(--g-ink); border: 1px solid var(--g-rule); }
pre { background: var(--g-panel); border: 1px solid var(--g-rule); }
th { color: var(--g-muted); border-bottom: 1px solid var(--g-rule); }
td { border-bottom-color: var(--g-rule); }
tbody tr:hover td { background: var(--g-panel); }
li::marker { color: var(--g-gen); }
.callout { border-left-color: var(--g-trans); background: var(--cool-t); }
.status, details { background: var(--g-panel); border: 1px solid var(--g-rule); }
figure.shot img { box-shadow: 0 0 0 1px var(--g-rule), 0 8px 28px rgba(0, 0, 0, .5); border-radius: 6px; }
figcaption { color: var(--g-muted); }
.skip { background: var(--g-gen); color: var(--g-bg); }

/* the top bar, across the page and in view */
.page { min-height: 100vh; }
.page > .site { position: sticky; top: 0; z-index: 10; max-width: none; height: var(--bar); margin: 0; padding: 0 24px;
                display: flex; align-items: center; gap: 1rem; border-bottom: 1px solid var(--g-rule);
                background: rgba(11, 11, 14, .86); backdrop-filter: blur(10px); -webkit-backdrop-filter: blur(10px); }
.site .home { color: var(--g-ink); font-size: 1.3rem; letter-spacing: .12em; }
.site .home::before { content: ""; display: inline-block; width: .55em; height: .55em; margin-right: .5em; border-radius: 50%;
                      background: var(--g-gen); box-shadow: 0 0 10px var(--g-gen); vertical-align: .06em; }
.site .home:hover { color: var(--g-gen); }
.site nav { gap: .2rem 1.4rem; font-size: .95rem; }
.site nav a { color: var(--g-muted); text-decoration: none; }
.site nav a:hover { color: var(--g-ink); }
.site nav a[aria-current] { color: var(--g-gen); }
main { padding: 40px 24px 80px; }
"""

HOME_CSS = """
main { max-width: 52rem; padding-top: 72px; }
main > h1 { display: inline-block; font-size: clamp(3rem, 9vw, 5rem); line-height: 1; margin-bottom: 1.2rem; letter-spacing: .08em;
            background: linear-gradient(90deg, var(--g-gen), var(--g-fx) 55%, var(--g-trans)); color: transparent;
            -webkit-background-clip: text; background-clip: text; }
.lede { font-size: 1.2rem; color: var(--g-ink); max-width: 60ch; }
main > ul { list-style: none; padding: 0; display: grid; grid-template-columns: repeat(auto-fit, minmax(15rem, 1fr));
            gap: 14px; margin: 2rem 0; }
main > ul li { max-width: none; margin: 0; padding: 16px 18px; background: var(--g-panel); border: 1px solid var(--g-rule);
               border-radius: 10px; font-size: .97rem; }
main > ul li:hover { border-color: var(--g-gen); }
main > ul li > a:first-child { font-weight: 600; }
"""

MANUAL_CSS = """
.layout { display: grid; grid-template-columns: var(--side) minmax(0, 1fr); }
.sidebar { position: sticky; top: var(--bar); height: calc(100vh - var(--bar)); overflow-y: auto; padding: 28px 20px 40px 24px;
           border-right: 1px solid var(--g-rule); background: var(--g-bg); scrollbar-width: thin; }
.sidebar .group { margin: 1.4rem 0 .4rem; font-size: .8rem; font-weight: 700; letter-spacing: .1em; text-transform: uppercase;
                  color: var(--g-ink); }
.sidebar .group:first-child { margin-top: 0; }
.sidebar ol { list-style: none; padding: 0; margin: 0; }
.sidebar li { margin: 0; max-width: none; }
.sidebar a { display: flex; gap: .6em; padding: 4px 10px; margin-left: -10px; border-radius: 6px; color: var(--g-muted);
             text-decoration: none; font-size: .93rem; line-height: 1.45; }
.sidebar a .n { min-width: 1.4em; color: #5c5c64; font-variant-numeric: tabular-nums; text-align: right; }
.sidebar a:hover { color: var(--g-ink); }
.sidebar a[aria-current] { color: var(--g-gen); background: var(--hot-t); }
.sidebar a[aria-current] .n { color: var(--g-gen); }
main { max-width: 50rem; margin: 0; padding-left: 56px; }
nav.contents { display: none; }
main > h2:first-of-type { margin-top: 2rem; }
.menu { display: none; }
@media (max-width: 960px) {
  .layout { display: block; }
  .menu { display: inline-flex; align-items: center; gap: .5em; font: inherit; font-size: .95rem; color: var(--g-ink);
          background: var(--g-raise); border: 1px solid var(--g-rule); border-radius: 6px; padding: 5px 12px; cursor: pointer; }
  .page > .site .menu { order: -1; }
  .sidebar { position: fixed; z-index: 9; top: var(--bar); left: 0; width: min(var(--side), 85vw); transform: translateX(-100%);
             transition: transform .2s; box-shadow: 0 0 40px rgba(0, 0, 0, .6); visibility: hidden; }
  body.nav-open .sidebar { transform: none; visibility: visible; }
  main { padding-left: 24px; }
}
@media (max-width: 600px) { .site nav { display: none; } }
"""

INSTALL = f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Install GENER8</title>
<link rel="stylesheet" href="../fonts/fonts.css">
<style>
:root {{{PALETTE}}}
body {{ background: var(--g-bg); color: var(--g-ink); font: 1.1rem/1.6 "Barlow", system-ui, sans-serif;
  margin: 0 auto; max-width: 42rem; padding: 2rem 1.2rem 4rem; }}
h1, h2 {{ font-family: "Barlow Semi Condensed", "Barlow", system-ui, sans-serif; line-height: 1.2; }}
h1 {{ color: var(--g-gen); font-size: 2.2rem; margin: 0 0 .5rem; }}
h2 {{ font-size: 1.45rem; margin: 2.4rem 0 .4rem; }}
a {{ color: var(--g-gen); }}
.back {{ color: var(--g-muted); font-size: .95rem; }}
.go {{ display: inline-block; margin: .6rem 0; padding: .55rem 1.1rem; border-radius: .4rem; background: var(--g-gen);
  color: var(--g-bg); font-weight: 600; text-decoration: none; }}
.go:hover {{ filter: brightness(1.1); }}
.note {{ color: var(--g-muted); }}
li {{ margin: .25rem 0; }}
</style>
</head>
<body>
<p><a class="back" href="../">&larr; GENER8</a></p>
<h1>Install GENER8</h1>
<p>There are two ways to put GENER8 on your FM-1. Both work on every FM-1, and both can put your old firmware back.
You install it at your own risk.</p>

<h2>With M-Flasher (recommended)</h2>
<p>M-Flasher is a free desktop app for Windows, macOS and Linux. It saves a full backup of your FM-1 before it writes
anything, so you can always go back to the firmware you had, and it works even if a firmware won't start.</p>
<ol>
<li>Get M-Flasher from its download page and install it.</li>
<li>Download <a href="../firmware/@PKG@">@PKG@</a>, the GENER8 package.</li>
<li>Follow the <a href="../manual/#s1">steps in the manual</a>: back up first, then flash the package.</li>
</ol>
<a class="go" href="{MFLASHER}">Get M-Flasher</a>

<h2>From The Firmware Hub</h2>
<p>The Firmware Hub installs GENER8 straight from the browser, in Chrome or Edge, with nothing to download.</p>
<ol>
<li>Connect the FM-1 to the computer with a USB data cable.</li>
<li>Open GENER8 on the hub and press <strong>Connect FM-1</strong>. The browser asks once to allow MIDI, so allow
it.</li>
<li>Press <strong>Install</strong> on GENER8's card, and don't unplug the cable while it writes.</li>
</ol>
<p class="note">The hub can also put M-VAVE's own firmware back.</p>
<a class="go" href="{HUB}">GENER8 on The Firmware Hub</a>

<p class="note">M-Flasher and The Firmware Hub are community projects, not part of GENER8 and not made by M-VAVE.</p>
</body>
</html>
"""

EMU_CSS = """
:root[data-theme="dark"] {""" + PALETTE + """
  --ground: var(--g-bg); --ink: var(--g-ink); --muted: var(--g-muted); --rule: var(--g-rule); --accent: var(--g-gen);
  --teal: var(--g-trans); --card: var(--g-panel); --bad: var(--g-warn); --focus: var(--g-map);
  --bg: var(--g-bg); --fg: var(--g-ink); --dim: var(--g-muted); --line: var(--g-rule); --on: var(--g-trans); --err: var(--g-warn);
}
"""

# the manual's sidebar: the section it shows is the last one whose heading is above the top bar's edge; Contents opens
# and closes it on a narrow screen
MANUAL_JS = """
(function () {
  var links = Array.prototype.slice.call(document.querySelectorAll('.sidebar a'));
  var heads = links.map(function (a) { return document.getElementById(a.hash.slice(1)); });
  var menu = document.querySelector('.menu');
  var shown = null;
  function show() {
    var edge = 90, at = 0;
    for (var i = 0; i < heads.length; i++) if (heads[i] && heads[i].getBoundingClientRect().top <= edge) at = i;
    if (window.innerHeight + window.scrollY >= document.body.scrollHeight - 2) at = heads.length - 1;
    if (links[at] === shown) return;
    if (shown) shown.removeAttribute('aria-current');
    shown = links[at];
    shown.setAttribute('aria-current', 'location');
    var side = shown.closest('.sidebar'), r = shown.getBoundingClientRect(), s = side.getBoundingClientRect();
    if (r.top < s.top + 40 || r.bottom > s.bottom - 40) side.scrollTop += r.top - s.top - s.height / 3;
  }
  var queued = false;
  window.addEventListener('scroll', function () {
    if (!queued) { queued = true; requestAnimationFrame(function () { queued = false; show(); }); }
  }, { passive: true });
  function open(on) { document.body.classList.toggle('nav-open', on); menu.setAttribute('aria-expanded', on); }
  menu.addEventListener('click', function () { open(!document.body.classList.contains('nav-open')); });
  links.forEach(function (a) { a.addEventListener('click', function () { open(false); }); });
  document.addEventListener('keydown', function (e) { if (e.key === 'Escape') open(false); });
  show();
})();
"""


def once(text, old, new, page):
    if text.count(old) != 1:
        raise SystemExit(f"site_theme: {page}: expected {old!r} once (has make_site.py's page changed?)")
    return text.replace(old, new)


def dark(text, page):
    return once(text, '<html lang="en"', '<html lang="en" data-theme="dark"', page)


def style(text, css, page, fonts=None):
    link = f'<link rel="stylesheet" href="{fonts}">\n' if fonts else ""
    return once(text, "</head>", f"{link}<style>{css}</style>\n</head>", page)


def sidebar(text, page):
    sections = re.findall(r'<h2 id="s(\d+)"><span class="num">\d+</span>(.*?)</h2>', text)
    if not sections:
        raise SystemExit(f"site_theme: {page}: no numbered sections for the sidebar")
    starts = dict((n, g) for g, n in GROUPS)
    out, open_list = [], False
    for num, title in sections:
        if int(num) in starts:
            if open_list:
                out.append("</ol>")
            out.append(f'<p class="group">{html.escape(starts[int(num)])}</p><ol>')
            open_list = True
        elif not open_list:
            out.append("<ol>")
            open_list = True
        out.append(f'<li><a href="#s{num}"><span class="n">{num}</span><span>{title}</span></a></li>')
    out.append("</ol>")
    aside = ('<aside class="sidebar" id="sidebar"><nav aria-label="Manual">' + "".join(out) + "</nav></aside>\n")
    menu = ('<button class="menu" type="button" aria-controls="sidebar" aria-expanded="false">'
            '<span aria-hidden="true">&#9776;</span> Contents</button>')
    text = once(text, '<header class="site">', '<header class="site">' + menu, page)
    text = once(text, '<main id="content"', '<div class="layout">\n' + aside + '<main id="content"', page)
    text = once(text, "</main>", "</main>\n</div>", page)
    return once(text, "</body>", f"<script>{MANUAL_JS}</script>\n</body>", page)


def main(site):
    site = Path(site)
    pkgs = sorted((site / "firmware").glob("gener8-*.fwsc"))
    if len(pkgs) != 1:
        raise SystemExit(f"site_theme: expected one gener8-*.fwsc in {site / 'firmware'}, found {len(pkgs)}")
    pkg = pkgs[0].name
    version = pkg[len("gener8-"):-len(".fwsc")]

    (site / "install" / "index.html").write_text(INSTALL.replace("@PKG@", pkg), encoding="utf-8")
    for p in (site / "firmware").glob("m-bootloader*"):
        p.unlink()

    p = site / "index.html"
    t = p.read_text(encoding="utf-8")
    p.write_text(style(dark(t, p), PAGE_CSS + HOME_CSS, p, "fonts/fonts.css"), encoding="utf-8")

    p = site / "manual" / "index.html"
    t = p.read_text(encoding="utf-8").replace("{{VERSION}}", version).replace("{{PKG}}", pkg)
    t = sidebar(style(dark(t, p), PAGE_CSS + MANUAL_CSS, p, "../fonts/fonts.css"), p)
    p.write_text(t, encoding="utf-8")

    for p, css in ((site / "emu" / "index.html", EMU_CSS), (site / "emu" / "live.html", EMU_CSS)):
        if p.exists():
            t = p.read_text(encoding="utf-8")
            t = re.sub(r"<html([^>]*?)\s+data-theme=\"[a-z]+\"", r"<html\1", t)
            p.write_text(style(dark(t, p), css, p), encoding="utf-8")
    print(f"site_theme: {site}: dark, the manual's sidebar, install/ explains M-Flasher and the hub ({version}, {pkg})")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
