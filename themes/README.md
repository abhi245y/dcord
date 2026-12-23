# Dcord themes

One file a colour theme. `tools/themes.py` turns them into `src/themes.h`, which the app, the core and the in-game overlay share.

The folder follows these standards:

- [W3C Design Tokens](https://www.designtokens.org/) format 2025.10, one `*.tokens.json` file a theme.
- A Design Tokens resolver file, `dcord.resolver.json`, which lists the themes in the order the app's picker shows them.
- Role names in surface and `on_` pairs (`accent` and `on_accent`, `danger` and `on_danger`), as in Material Design 3.
- One source with generated output, as with Style Dictionary. Never edit `src/themes.h` by hand.

## Add a theme

1. Copy the file of a theme close to what you want, as `themes/my-theme.tokens.json`.
2. In `$extensions` → `io.github.dcord`, set the next free `id`, a `name`, a `group` (the picker's heading) and a `mode` (`light` or `dark`). Write a short `$description`.
3. Under `role`, set `text`, `dim` and `accent`.
4. Give the page: either `role.ground` for a flat colour, or a top-level `page` gradient with 2 to 5 stops, positions rising from 0 to 1. A gradient also needs `angle` and `veil` in its own `$extensions` → `io.github.dcord`. `angle` is in CSS degrees (180 runs top to bottom). `veil`, from 0 to 1, is how much black (dark) or white (light) is laid over the colours.
5. Edit the `hex` values, then run `python3 tools/themes.py sync` to rewrite `components` to match. `sync` rewrites every token file.
6. List the file in `dcord.resolver.json`. The context name must be the file name without `.tokens.json`.
7. Run `python3 tools/themes.py` to write `src/themes.h`.
8. Run `python3 tools/themes.py check`.

Colours are opaque sRGB. A value may also refer to another colour, such as `{palette.coral}`, with shared colours kept in a `palette` group.

## Derived roles

A theme only has to give the colours above. The script works out every other role (cards, lines, message text, overlay parts and so on) from them; `ROLES` in `tools/themes.py` lists them all.

To override one, add it under `role` with the same name. The given value is used, except that `dim` is adjusted if needed to stay readable (not in theme 0). Theme 0 gives every role, so nothing in it is derived.

## Rules

- **Ids are saved on consoles.** Append only: never reuse or renumber an id. Ids run from 0 with no gaps. Picker order comes from the resolver, not the id.
- **Theme 0 is the default look** and the resolver's default.
- **Names must be original.** No brand, product, game or company names. Names must also be unique.
- **Some colours do not follow the theme:** colours drawn over pictures, the QR card and the LIVE badge.
- **In code, use a role** (`THEME_ACCENT`), never a colour value.

## What the check tests

`python3 tools/themes.py check` fails if:

- a token file or the resolver breaks the format;
- ids have a gap or repeat, theme 0 is not the default, two themes share a name, or a token file is not listed;
- a pair in `NEEDS` misses its WCAG 2 contrast ratio, tested on every gradient stop where the page is involved (theme 0 has a few known exceptions);
- `src/themes.h` is not what the token files now produce.
