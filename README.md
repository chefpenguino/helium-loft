# helium-loft

An unofficial, minimal opinionated fork of [Helium](https://github.com/imputnet/helium) for Linux,
inspired by the philosophy of Zen, Dia, and Arc. It starts in Helium's vertical layout by default,
adds spaces and a calmer sidebar, and leaves everything else as Helium ships it.

It is not made by or affiliated with the Helium team, so please report bugs here rather than
upstream.

![Reading space in helium-loft with essentials, pinned tabs, a folder, and an article](docs/hero.webp)

## Spaces

Each space keeps its own tabs, folders, pinned tabs, icon, theme, and new tab page. Switch between
them with a two-finger swipe on the sidebar, by clicking an icon at the bottom, or with
`Ctrl+Alt+←/→` and `Ctrl+Alt+1–9`. While you swipe, the sidebar follows your fingers and the
theme fades into the next space.

![Swiping between Reading, Home, and Work spaces](docs/swipe.webp)

All spaces share one Helium profile, so cookies and logins carry across them. Essentials and
pinned tabs always come back after a restart. Regular tabs return to their spaces as well if
"Continue where you left off" is enabled in Settings → On startup.

If you switch back to Helium's classic top-tab layout, spaces step out of the way and the window
works like standard Helium.

## Sidebar and media player

Essentials sit as a grid of tiles at the top and stay visible in every space. Pinned tabs sit
below them, per space. Click `−` on an active pinned tab to put it to sleep, then `×` to unpin
it. When you navigate away from a pinned page, a `/` appears beside its icon; click the icon to
go back to the original URL.

Tab groups show up as collapsible folders. Point at the sidebar and click Clear to close unpinned
tabs in the current space without touching pinned tabs or other spaces.

When audio plays in a tab you aren't looking at, including one in another space, a compact player
appears at the bottom of the sidebar and expands when you point at it.

![Travel space showing essentials, an active pinned tab, Clear, and the expanded media player](docs/player.webp)

## Themes and icons

Open the menu next to the space name to change its icon (from the built-in set or any searchable
emoji) or edit its theme. Pick one of the ready-made themes, or drag up to three color dots on the
pad and tune each one with the lightness bar beside it.

![Work space with the theme editor open over a dusk landscape](docs/themes.webp)

Brightness and Color adjust the whole theme down to grey. Below them, five dials control Angle
(gradient and light direction), Light and Size (rays of light), Drift (warmer and cooler areas),
and Grain (film-like specks). Colors that would make sidebar text hard to read are changed as
little as possible.

## New tabs

Each space picks a landscape that fits its theme: by day if the theme is light, at dusk or by
night if it is dark. The sixteen landscapes are made from public-domain paintings in large pixels,
with Helium's star in the sky. When you change the theme or switch spaces, the new light spreads
out from the star.

![New tabs in Home, Garden, Music, and Travel spaces](docs/newtabs.webp)

Click the pencil on a new tab, or choose "Change new tab page…" in the space menu, to pick a
specific painting, darken it, show shortcuts, or switch to Plain (just the star over a color made
from the theme). A custom wallpaper set in Helium's own settings takes its place until you pick
something here.

## Right side and auto-hide

Open the space menu and tick "Sidebar on the right" to move it over. Paired with Helium's zen mode
and an unpinned sidebar, the page takes the whole window until your pointer hits the edge.
Swiping, resizing, menus, and popovers work the same on either side.

![Page with auto-hidden sidebar on the left and the floating right sidebar revealed on the right](docs/right.webp)

## Controls

| Action | How |
|---|---|
| New space | Click `+` at the bottom of the sidebar |
| Switch space | Swipe on the sidebar, click a bottom icon, `Ctrl+Alt+←/→`, or `Ctrl+Alt+1–9` |
| Rename space | Double-click the space name |
| Icon, theme, new tab, order, right side, delete | Click `▾` next to the space name |
| Add an essential | Drag a tab into the top tiles, or right-click → Add to Essentials |
| Pin a tab | Drag it above the divider, or right-click → Pin |
| Sleep or unpin a pinned tab | Click `−`, then `×` |
| Return a pinned tab to its saved URL | Click its icon when `/` appears beside it |
| Close unpinned tabs in the space | Point at the sidebar, then click Clear |
| Move a tab to another space | Right-click → Move to space |

## Install

Linux `x86_64` only. The first build isn't out yet.

### Arch Linux and derivatives

```sh
curl -fsSL https://raw.githubusercontent.com/chefpenguino/helium-loft/main/install.sh | bash
```

The script checks that your installed Helium isn't on a newer Chromium major version than the
latest helium-loft build, imports and locally signs the repository key, adds `[helium-loft]` to
`/etc/pacman.conf`, and runs `pacman -Syu helium-loft`. Pacman asks before replacing
`helium-browser-bin`. Restart the browser afterwards so the new binary takes over.

It is a drop-in replacement for `helium-browser-bin` and opens the same profile
(`~/.config/net.imput.helium`), flags (`~/.config/helium-browser-flags.conf`), desktop entry, and
default-browser association. Logins, extensions, and bookmarks stay where they are.

To go back to official Helium at any time, reinstall it with `yay -S helium-browser-bin` (or
`sudo pacman -S helium-browser-bin` on CachyOS). Because helium-loft stores its layout choice
separately (`helium_loft.layout`), Helium keeps its previous layout and everything in your profile
stays intact except which space unpinned tabs belonged to.

### Other distributions

Download the `.AppImage` (or `.tar.xz`) from the
[latest release](https://github.com/chefpenguino/helium-loft/releases/latest). The AppImage uses
the same Helium profile and supports zsync updates.

Crash reporting to Helium's servers is turned off in both packages. Local crash dumps go to
`~/.cache/helium-loft/crashes`.

## Updates

GitHub Actions checks for a new Helium release every six hours, applies these patches, runs the
test suite, and publishes updated packages if everything passes (usually within a day or two of
upstream). If a Chromium or Helium change breaks a patch, the workflow opens an issue and waits
for a manual fix.

The launcher makes no network requests. It checks the Chromium major version recorded in your
profile and refuses to start if a newer Helium has already opened it, so an older Chromium never
touches your data. If a build is more than 16 days old, it shows a desktop notification once a day
to warn that security fixes may be missing.

## Layout

- `patches/`: changes to existing Helium and Chromium files
- `chromium/`: new source files and generated assets copied into the tree
- `helium-linux/`: Helium's Linux build submodule, pinned to a release tag
- `package/`: Arch `PKGBUILD`, launcher script, signing key, and packaging patch
- `install.sh`: installer for Arch Linux
- `scripts/`: local build/run helper, smoke test, and icon/landscape generators
- `.github/`: staged CI builds, testing, publishing, and upstream update checks

## License and credits

GPL-3.0, matching Helium. See [LICENSE](LICENSE).

- Icons: [Solar](https://www.figma.com/community/file/1166831539721848736) by 480 Design
  ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)), with rounded coordinates
- Landscapes: adapted from public-domain paintings whose scans were released under
  [CC0](https://creativecommons.org/publicdomain/zero/1.0/)
  - The Art Institute of Chicago: Childe Hassam, *The Little Pond, Appledore* (1890); Claude Monet,
    *Poppy Field (Giverny)* (1890–91) and *Stacks of Wheat (End of Summer)* (1890–91)
  - The Cleveland Museum of Art: William Merritt Chase, *The Old Road to the Sea* (about 1893);
    Claude Monet, *Low Tide at Pourville, near Dieppe* (1882); Sanford Robinson Gifford, *A Home in
    the Wilderness* (1866)
  - National Gallery of Art, Washington: Claude Monet, *Banks of the Seine, Vétheuil* (1880);
    Martin Johnson Heade, *Sunlight and Shadow: The Newbury Marshes* (about 1871–75); Alfred
    Sisley, *Meadow* (1875); Childe Hassam, *A North East Headland* (1901); Vincent van Gogh,
    *Green Wheat Fields, Auvers* (1890); Caspar David Friedrich, *Northern Landscape, Spring*
    (about 1825); John Frederick Kensett, *Beacon Rock, Newport Harbor* (1857)
  - The Metropolitan Museum of Art: Vincent van Gogh, *Wheat Field with Cypresses* (1889); Elihu
    Vedder, *Cypress and Poppies* (1880–90); Jean-François Millet, *Haystacks: Autumn* (about 1874)
- Emoji names: Unicode ([Unicode License](https://www.unicode.org/license.txt))
- Color-and-grey mixing: [Ardia](https://github.com/ardia-browser/ardia) by Mantra Patel, Apache
  License 2.0
