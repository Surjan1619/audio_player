# Surplay

A personal desktop Spotify client in **C++20 + Qt 6 (QML)** for Linux: its own main window with animations,
a compact bar at the top of the screen and a tray icon. Audio goes through Spotify Connect
(the official client or `librespot`); control goes through the Spotify Web API.

- Step-by-step work plan: [TODO.md](TODO.md)
- How everything works: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)

> **Spotify Premium** is required to control playback. The limitations
> (DRM, Spotify rules, Wayland) are described in detail in ARCHITECTURE.md.

## Building (Ubuntu 26.04)

Dependencies for stage 1:

```bash
sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-declarative-dev qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-templates qml6-module-qtquick-window qml6-module-qtqml-workerscript qt6-wayland
```

Build and run:

```bash
cmake -B build -G Ninja
```

```bash
cmake --build build
```

```bash
./build/surplay
```

Install it as a normal program, so it starts by typing its name in any terminal:

```bash
cmake --install build
```

```bash
surplay
```

`cmake --install` copies the binary to `~/.local/bin/surplay` (already in `PATH` on Ubuntu, no sudo).
After changing the code, run `cmake --build build && cmake --install build` again to update it.
`surplay --help` lists the options.

A dark window and a tray icon (top right) appear. The close button hides the window to the tray;
"Quit" in the icon menu exits the program.

Needed later (install as you go through the stages):

| Package | Stage | Why |
|---|---|---|
| `qtkeychain-qt6-dev` | 2 | store tokens in GNOME Keyring |
| `qt6-networkauth-dev` | 3 | OAuth 2.0 + PKCE |
| `qt6-svg-dev` | 6 | SVG icons |
| `liblayershellqtinterface-dev` | 7 | top bar on KDE/wlroots (does not work on GNOME) |
| `librespot` (`cargo install librespot`) | 5 | own Connect device, audio without the official client |

## Secrets

The repository does not and must not contain a client secret or tokens:
- PKCE does not need a client secret at all;
- `client_id` lives in `~/.config/surplay/surplay.conf` or the `SPOTIFY_CLIENT_ID` variable;
- tokens live in the system keyring (QtKeychain).
