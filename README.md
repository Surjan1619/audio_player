# Surplay

A small floating Spotify "island" for Linux in **C++20 + Qt 6**: it shows what is playing and controls it.
Tracks are chosen in Spotify itself (phone or computer). Made to be light: about 32 MB of memory when logged in,
no CPU at all when paused or tucked away.

| Action | What it does |
|---|---|
| Hover | opens the mini player: progress, volume, buttons |
| Heart | adds the track to "Liked Songs" or removes it |
| Click the cover | opens the track in Spotify |
| Speaker chip / list / moon | devices / what plays next / sleep timer |
| Mouse wheel | volume; over the progress bar: seek by 5 s |
| Right button / middle button | pause / next track |
| Press and drag | moves the island; the place is remembered |
| Drag up past the top edge | tucks it away into a thin line; drag the line down to bring it back |
| Tray icon | what is playing, copy the track link, calm animations, start at login, log in / out, quit |

Keyboard shortcuts: GNOME Settings → Keyboard → Custom Shortcuts, with one of these commands:
`surplay --play-pause`, `--next`, `--previous`, `--like`, `--toggle` (tuck the island away or bring it back).

- Step-by-step work plan: [TODO.md](TODO.md)
- How everything works: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)

> **Spotify Premium** is required to control playback. The limitations
> (DRM, Spotify rules, Wayland) are described in detail in ARCHITECTURE.md.

## Building (Ubuntu 26.04)

Dependencies:

```bash
sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-networkauth-dev qtkeychain-qt6-dev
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

First run: create an app at https://developer.spotify.com/dashboard with the Redirect URI
`http://127.0.0.1:8888/callback`, save its ID with `surplay --client-id <id>`, then click the island to log in.

Tests: `ctest --test-dir build -j4 --output-on-failure`. A look at the island without logging in:
`./build/surplay --demo`.

## Secrets

The repository does not and must not contain a client secret or tokens:
- PKCE does not need a client secret at all;
- `client_id` lives in `~/.config/surplay/surplay.conf` or the `SPOTIFY_CLIENT_ID` variable;
- tokens live in the system keyring (QtKeychain).
