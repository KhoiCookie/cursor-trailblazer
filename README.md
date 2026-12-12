<h1 align="center">
  <img src="icon.png" width="40" alt="" align="top">
  Cursor Trailblazer
</h1>

A lightweight, click-through cursor trail for Windows, inspired by the trail in rhythm games such as osu!.

![Trail styles](preview.png)

## Features

- Glow ribbon or classic dots
- Cyan, pink, gold, purple, green or rainbow
- Three lengths and three sizes
- Glowing dot cursor in your chosen color (turn it off with **Dot cursor** in the tray menu)
- Tray menu with pause, start with Windows and exit
- Written in C++ with the Win32 API, no other libraries

## Use

Run `CursorTrailblazer.exe`, then click the tray icon to change settings. They are saved in `%APPDATA%\CursorTrailblazer.ini`.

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

Issues and pull requests are welcome. Ideas for a start: custom trail images, sparkles and a settings window.

## License

[MIT](LICENSE). This project is not affiliated with or endorsed by osu! or ppy Pty Ltd.
