<h1 align="center">
  <picture>
    <source media="(max-width: 600px)" srcset="READMEmobileheader.png">
    <img alt="Full sized Cursor Trailblazer logo" src="READMEheader.png">
  </picture>
</h1>

<p align="center">
  A lightweight, click-through cursor trail for Windows, inspired by the trail in rhythm games such as osu!.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/claude-%23D97757.svg?style=for-the-badge&logo=claude&logoColor=white" alt="Claude" />
  <img src="https://img.shields.io/badge/c%2B%2B-%2300599C.svg?style=for-the-badge&logo=cplusplus&logoColor=white" alt="C++" />
  <img src="https://img.shields.io/badge/LICENSE-MIT-informational?style=for-the-badge" alt="LICENSE">
  <img src="https://img.shields.io/github/actions/workflow/status/KhoiCookie/cursor-trailblazer/build.yml?style=for-the-badge" alt="BUILD STATUS">
</p>

![readmebanner](preview.png)

## Two editions

| File | What you get |
| --- | --- |
| `CursorTrailblazer.exe` | The app window, plus the tray icon |
| `CursorTrailblazer-Tray.exe` | Tray icon only, like the classic |

They share the same settings. Run one at a time.

## Features

- **Cursor Workshop:** make your own colors, styles and fully custom cursors
- Your own pictures for the cursor, the trail, the particles and the tray icon
- Trail pictures as dots, tiled end to end, or stretched along your path (handy for single-color sprites and patterns), or skip the picture and mix a color ribbon
- A particle system with amount, speed, gravity, lifetime, spread and spin
- Click bursts: little explosions (and an optional ripple) where you click, with separate left and right click amounts
- Favorites: star any cursor and it sits at the top of the home screen
- Type exact slider values: double-click a number and enter it, decimals included
- Share creations as `.cstr` files, or up to 50 at once as a `.cstrpak` pack, with their own file icons
- Glow ribbon or classic dots
- Cyan, pink, gold, purple, green or rainbow
- Three lengths and three sizes
- Glowing dot cursor in your chosen color (turn it off with **Dot cursor** in the tray menu)
- App window with live previews, search, details pages and animations
- Tray menu with pause, start with Windows and exit
- Written in C++ with the Win32 API and GDI+, no third-party libraries

## Cursor Workshop

Hover the **Cursor Workshop** banner and pick one of three editors:

| Editor | What you change |
| --- | --- |
| Color | Hue, saturation, brightness, glow and an optional second tail color |
| Style | A ribbon (with thickness), dot, star or heart, or your own picture as dots, tiles or a stretched strip, plus spacing, taper, fade and glow |
| Full Custom | Cursor, trail and particle pictures, their size and spin, click bursts, and the tray icon |

In the Full Custom **Trail** tab, the **Image | Color** switch picks between your own picture and a plain color ribbon with the color mixer. With a picture, **Layout** decides how it follows the cursor:

| Layout | Best for |
| --- | --- |
| Dotted | Sprites you want stamped one by one, like stars or hearts |
| Tiled | Patterns and chains, repeated end to end along the path |
| Stretched | Single-color streaks and gradients, bent along the path |

The **Particles** tab has an **On/Off** switch for the trickle of particles and a **Click bursts** switch right beside it. Bursts work on their own, even when the trickle is off. Their sliders are Burst, Left click, Right click and Strength, plus a Ripple toggle.

Double-click the number above any slider to type an exact value; press Enter to keep it, or Esc to cancel.

Press **Save!** to keep a creation and use it right away. **Export** saves it as a file for a friend, who adds it with **Import** or by dropping it on the window. A creation needs a name and an author before it can be exported.

Hover any cursor on the home screen and tick the star in its top left corner to make it a favorite. Favorites always sit at the top, and the arrow on each category header opens that category as a full list.

Pictures can be PNG or JPG, up to 10 MB and 1024x1024. A pack can be up to 100 MB.

The app window edition gives `.cstr` and `.cstrpak` files their own icons and opens them on double-click (it adds the file types for your Windows user the first time it runs; no admin rights needed, and nothing is changed when you only use the tray edition). Windows can take a moment, or an Explorer restart, to refresh icons it already cached.

The tray edition can use your creations too (right-click menu), but you make them in the app.

## Use

Run either `.exe`. In the app, the window slides in from the top; click the tray icon to bring it back, or right-click it for the quick menu. In the tray edition, click the icon for the menu. Settings are saved in `%APPDATA%\CursorTrailblazer.ini`, and your creations in `%APPDATA%\CursorTrailblazer\library`.

If the app is force-closed (for example from Task Manager) and the dot or your custom cursor stays behind, open the app and choose **Exit** to get your normal cursor back.

Known limits:

- Games and apps that draw their own cursor (such as Roblox) keep it instead of the dot or your custom cursor.
- The trail may not show over games in exclusive fullscreen, or over the Start menu and some other Windows panels.

## Build

With MinGW-w64 installed (on Linux, or in an MSYS2 shell on Windows):

```sh
sh build.sh
```

## Contributing

Issues and pull requests are welcome. Ideas for a start: more trail shapes, GIF pictures and per-app profiles.

## License

The app window uses the [Rubik](https://github.com/googlefonts/rubik) font under the [SIL Open Font License](fonts/OFL.txt). The code is under the [MIT license](LICENSE). This project is not affiliated with or endorsed by osu! or ppy Pty Ltd.
