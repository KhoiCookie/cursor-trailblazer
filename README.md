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

- Glow ribbon or classic dots
- Cyan, pink, gold, purple, green or rainbow
- Three lengths and three sizes
- Glowing dot cursor in your chosen color (turn it off with **Dot cursor** in the tray menu)
- App window with live previews, search, details pages and animations
- Tray menu with pause, start with Windows and exit
- Written in C++ with the Win32 API and GDI+, no third-party libraries

## Use

Run either `.exe`. In the app, the window slides in from the top; click the tray icon to bring it back, or right-click it for the quick menu. In the tray edition, click the icon for the menu. Settings are saved in `%APPDATA%\CursorTrailblazer.ini`.

If the app is force-closed (for example from Task Manager) and the dot stays behind, open the app and choose **Exit** to get your normal cursor back.

Known limits:

- Games and apps that draw their own cursor (such as Roblox) keep it instead of the dot.
- The trail may not show over games in exclusive fullscreen, or over the Start menu and some other Windows panels.

## Build

With MinGW-w64 installed (on Linux, or in an MSYS2 shell on Windows):

```sh
sh build.sh
```

## Contributing

Issues and pull requests are welcome. ~~Ideas for a start: custom trail images and sparkles.~~ <- we are working on it :P

## License

The app window uses the [Rubik](https://github.com/googlefonts/rubik) font under the [SIL Open Font License](fonts/OFL.txt). The code is under the [MIT license](LICENSE). This project is not affiliated with or endorsed by osu! or ppy Pty Ltd.
