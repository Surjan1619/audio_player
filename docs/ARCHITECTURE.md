# Architecture

In short: **C++ handles the data and the network, QML handles how it looks.**
The UI knows nothing about HTTP, and the network code knows nothing about buttons.

## Why QML and not Qt Widgets + QPropertyAnimation

| | Qt Widgets + QPropertyAnimation | **Qt Quick (QML)** ← chosen |
|---|---|---|
| Animations | by hand, each one a C++ object | built into the language: `Behavior on x { NumberAnimation {} }` |
| Rendering | CPU (QPainter) | GPU (scene graph), 60 fps effortlessly |
| Custom design | QSS styles are limited | any look: shadows, blur, gradients |
| Logic | C++ | still C++ (QML is only the "look") |

We want a "beautiful custom design with smooth animations", which is exactly what QML is made for.
The logic is written in C++; QML holds only layout and animations. `QApplication` (from Widgets) is still
used, for `QSystemTrayIcon` and the tray menu.

## Modules

```
audio_player/
├── CMakeLists.txt
├── src/
│   ├── main.cpp                 entry point: application, tray, QML engine    (stage 1)
│   ├── tray/TrayIcon            tray icon and its menu                        (stages 1, 7)
│   ├── core/Settings            settings (QSettings), client_id               (stage 2)
│   ├── core/TokenStore          tokens in the system keyring (QtKeychain)     (stage 2)
│   ├── spotify/SpotifyAuth      OAuth 2.0 + PKCE, token refresh               (stage 3)
│   ├── spotify/SpotifyApi       HTTP requests to api.spotify.com              (stage 4)
│   ├── spotify/Models           struct Track, Album, Device, PlaybackState    (stage 4)
│   ├── player/PlayerController  play/pause/next, state polling                (stage 5)
│   ├── player/LibrespotProcess  running librespot as a Connect device         (stage 5)
│   ├── player/SpotifyClientProcess  official Spotify in the background (fallback) (stage 5)
│   ├── library/ListModels       QAbstractListModel: playlists, tracks         (stage 6)
│   ├── library/LibraryController  playlists, "Liked Songs", albums; "play from track" (stage 6)
│   ├── library/SearchController   search: debounce, recent queries            (stage 9)
│   ├── core/CachingNetworkFactory  disk cache of covers for QML               (stage 6)
│   ├── core/CoverColor          the "main colour" of a cover for backgrounds and glow (stage 8)
│   ├── core/FrameMonitor        stutter detector (--debug-frames)             (stage 8)
│   ├── core/SingleInstance      a single program instance (QLocalServer)      (stage 7)
│   ├── core/UnixSignals         Ctrl+C / SIGTERM → graceful exit              (stage 7)
│   ├── core/LegacyMigration     moves settings/cache of the old "audio_player" name to "surplay" (stage 10)
│   ├── platform/TopBarController  top bar placement, window mask              (stage 7)
│   └── platform/MprisService    MPRIS: GNOME menu and media keys (D-Bus)      (stage 7)
└── qml/
    ├── Main.qml                 window: login ↔ interface, navigation, pop-up errors
    ├── Theme.qml                singleton: colours, fonts, spacing, animation durations
    ├── Sidebar.qml, PlayerBar.qml           sidebar and bottom player bar
    ├── HomePage, LibraryPage, PlaylistPage, SearchPage, StatusPage, LoginPage, PlaceholderPage
    ├── Icon, IconButton, SeekBar, CoverImage, CrossfadeCover, Equalizer   small components
    └── TopBar.qml               compact bar at the top of the screen          (stage 7)
```

## Main window (stage 6)

```
┌──────────────┬──────────────────────────────────────────────┐
│ Sidebar      │  StackView: HomePage / LibraryPage /          │
│  Home        │             PlaylistPage / StatusPage         │
│  Search      │  (page change: StackView.replace              │
│  Library     │   with a fade-in animation)                   │
│  Playlists…  │                                              │
├──────────────┴──────────────────────────────────────────────┤
│ PlayerBar: cover, title │ ⏮ ▶ ⏭ + progress │ devices, volume │
└─────────────────────────────────────────────────────────────┘
```

- **Theme.qml** is a singleton: all colours and sizes in one place. It is registered in CMake
  (`QT_QML_SINGLETON_TYPE`) and available in QML as `Theme.accent`.
- **Icons** are vector (`Icon.qml`: `Shape` + `PathSvg`, Material Icons paths), not emoji:
  sharp at any size and in any colour.
- **Rounded covers**: `MultiEffect` with a mask (`CoverImage.qml`).
- **Lists**: `QAbstractListModel` (`library/ListModels`): ListView creates delegates only for
  visible rows and redraws only the new ones when more rows load. Tracks and playlists load
  in pages (`Page<T>` in Models.h, the `next` field), rows appear as they arrive.
- **Play from a track**: `PUT /me/player/play` with the playlist's `context_uri` and the track's `offset.uri`:
  Spotify then continues through the playlist by itself. "Liked Songs" has no context_uri, so a list of `uris` is passed.
- **Cover cache**: `QQmlNetworkAccessManagerFactory` + `QNetworkDiskCache`
  (`~/.cache/surplay/surplay/covers`, up to 200 MB).
- **The "Basic" Controls style** is set in main.cpp: it can be fully restyled.
- **Window screenshot for checking the design**: `./build/surplay --screenshot shot.png --screenshot-page playlist`
  (also `search:<query>` and `search-album:<query>`: search and the first album found).
- **Colour from the cover**: `CoverColor` (C++, `QML_ELEMENT`): the cover goes through the same disk cache,
  is scaled down to 48×48, a pixel's weight = saturation × brightness², the hue with the largest weight wins;
  the result is adjusted to the dark theme. In QML: `CoverColor { id: c; source: url }` → `c.color`.

## Desktop integration (stage 7)

- **Single instance**: `SingleInstance`: the first copy listens on the local socket
  `surplay-<uid>-<display>`, the second one connects, sends `show` and exits. Test copies
  (`--screenshot`, `--new-instance`, another `DISPLAY`) run alongside.
- **Ctrl+C**: `UnixSignals`: the signal handler writes a byte into a `socketpair`, a `QSocketNotifier`
  turns it into a Qt signal → `QCoreApplication::quit()` → the destructors close our Spotify.
- **MPRIS**: `MprisService` registers `org.mpris.MediaPlayer2.surplay` (`QDBusAbstractAdaptor`
  adaptors: properties and methods become a D-Bus interface). If `org.mpris.MediaPlayer2.spotify`
  (the official client) is on the bus, ours unregisters (`QDBusServiceWatcher`).
- **Tray**: what is playing in the tooltip and the menu, ⏮ ⏯ ⏭.
- **Window shortcuts**: `Shortcut` in Main.qml (Space, Ctrl+←/→, Shift+←/→, Ctrl+↑/↓,
  Ctrl+S, Ctrl+R, Ctrl+F). A text field takes printable keys itself, so Space in search types a space.

### How to test without the user's mouse

A virtual screen with its own mouse: `Xvfb :99 -screen 0 1920x1080x24 &`, then
`DISPLAY=:99 QT_QPA_PLATFORM=xcb ./build/surplay` and `DISPLAY=:99 xdotool …`.
MPRIS without the official Spotify: on a separate bus, `dbus-run-session -- …`.

## Who talks to whom

```
                 ┌──────────────────────── C++ ──────────────────────────┐
  Browser ◄──────┤ SpotifyAuth ──token──► SpotifyApi ◄── PlayerController │
  (login)        │      │                     │ HTTP            │ signals │
                 │ TokenStore          api.spotify.com            ▼         │
                 │ (keyring)                  │ Connect   trackChanged, … │
                 │                            ▼                           │
                 │          librespot / official client (audio)           │
                 └──────────────────────────────────────┬─────────────────┘
                                                        │ Q_PROPERTY / signals
                       ┌─────────────── QML ────────────▼─────────┐
                       │   Main.qml       TopBar.qml     TrayIcon │
                       └──────────────────────────────────────────┘
```

The main Qt rule: **objects talk through signals and slots**. `PlayerController` does not call
the UI directly: it emits `trackChanged()`, and Main.qml, TopBar.qml and the tray react to it themselves.
So another "screen" (such as MPRIS) can be added without touching the player.

## Flow: pressing "Next"

1. A button in QML: `onClicked: Player.next()`
2. `PlayerController::next()` → `SpotifyApi` → `POST /v1/me/player/next`
3. The Spotify server tells the active device (librespot or the official client) to switch tracks
4. The next poll of `GET /v1/me/player` brings the new track
5. `PlayerController` sees that the track id changed → `emit trackChanged()`
6. QML bindings (`text: Player.track.title`) update themselves, an animation changes the cover

## Authorization: OAuth 2.0 Authorization Code + PKCE

```
 program                                browser                accounts.spotify.com
    │ 1. code_verifier  = random string
    │    code_challenge = base64url(sha256(code_verifier))
    │ 2. start an HTTP server on 127.0.0.1:8888
    │ 3. open /authorize?client_id&code_challenge&redirect_uri ──►  login, "Allow"
    │ 4. ◄────────── redirect: http://127.0.0.1:8888/callback?code=XYZ ──┘
    │ 5. POST /api/token  (code + code_verifier) ───────────────────────────────────►
    │ 6. ◄──────────────────────────────── access_token (1 hour) + refresh_token
```

- **No client secret is needed**: that is the point of PKCE for desktop programs. A secret could be
  extracted from the binary anyway, so a one-time `code_verifier` is generated each time instead.
- `client_id` is not secret, but it is stored in `~/.config/surplay/`, not in the repository.
- `refresh_token` is effectively the account password → keyring only; never in a file, a log or git.
- Qt provides this ready-made: `QOAuth2AuthorizationCodeFlow` (PKCE by default since Qt 6.8) + `QOAuthHttpServerReplyHandler`.

## Audio: where it comes from (honestly about the limitations)

The Spotify Web API **does not serve audio**: it only commands Spotify Connect devices.
So a "real" Spotify client has to run somewhere:

| Option | How | Pros | Cons |
|---|---|---|---|
| **A. Remote** (default) | control an already running official client / phone / speaker | fully within the API, nothing to install | no audio without a running client |
| **B. librespot** (done, turns on by itself if installed) | the program runs `librespot` (an open-source Connect device in Rust) and moves playback to it | a fully own player, no official client needed | unofficial, may break when the Spotify protocol changes |
| B'. spotifyd | a daemon on top of librespot | the same, but as a system service | the same |
| ✗ Web Playback SDK | browser only (JS + Widevine DRM) | — | does not work in Qt without an embedded Chromium |

General limitations:
- **Spotify Premium is required**: the `/me/player/*` commands and librespot work only with Premium.
  Reading playlists and searching work without it.
- **DRM**: audio streams are encrypted; we neither save nor re-encode them. librespot plays the stream
  the same way the official client does, without writing it to disk.
- **Developer Terms / ToS**: Spotify forbids downloading/caching content and building a product
  that replaces Spotify for other people. A personal "remote" on the Web API is a normal use.
  librespot is a grey area (an unofficial client), so it is an option, not a required part.
- **Development mode**: a new app in the Developer Dashboard works only for users
  explicitly added in its settings. That is enough for yourself. Spotify's rules change:
  check https://developer.spotify.com/documentation/web-api before stage 3.
- The Web API does not push events → the state has to be **polled** (every 1–2 s), watching the rate limit (429 response).

### How option B is implemented

```
SpotifyAuth ──logged in──► LibrespotProcess::start()
                          │ QProcess: ~/.cargo/bin/librespot --name "Surplay (<host>)"
                          │           --backend pulseaudio --disable-audio-cache --disable-discovery
                          │           --enable-oauth  (the first time it opens the browser to log in)
                          ▼
                 librespot logs in to Spotify ──► "Authenticated as …" ──► state = Running
                          │ saves ~/.cache/surplay/surplay/librespot/credentials.json
                          ▼
PlayerController sees "Surplay (<host>)" in /me/player/devices
                          └──► transferPlayback(id, play=false), if nothing else is playing anywhere
```

If librespot crashes, it is restarted after a 1, 2, 4, 8 s pause; after 5 crashes in a row we give up and show an error.
librespot has its own login (browser, once), not our token: Spotify does not let credentials from a third-party
app's token into Connect (`INVALID_CREDENTIALS`). If the saved login is rejected,
`credentials.json` is deleted, and the next start asks to log in through the browser again.

**Known issue:** for some accounts Spotify refuses decryption keys to librespot
(`error audio key 0 1`, librespot issue #1649; reproduced on the author's account in December 2026). Then no
track plays. After 3 such refusals in a row `LibrespotProcess` stops librespot and disables it in the
settings; the program stays a remote (option A). Re-enable: `--enable-librespot`.

**Fallback: the official client in the background** (`src/player/SpotifyClientProcess.*`). If librespot is not
installed, disabled or crashed, `main.cpp` starts the installed `/usr/bin/spotify` and points
`PlayerController` at the device named after the computer, where playback is moved. The audio is played by the
official client (within Spotify's rules), control is our window. The price: +300–600 MB of memory (Chromium).
The `--minimized` flag does not work on Linux, so the window is minimized with `xdotool` if it is installed
(Spotify runs through XWayland). A Spotify started by the user is left alone; one started by us is closed on exit.

## Wayland and the top bar

The current system: **Ubuntu 26.04, GNOME 50, Wayland**. This matters:

- On Wayland a program **cannot place its window at (0,0)** or "above all" by itself: the compositor decides.
- For panels there is the **wlr-layer-shell** protocol (the `LayerShellQt` library). KDE, Sway and
  Hyprland support it, **but GNOME does not**.
- Tray: Ubuntu has the `ubuntu-appindicators` extension enabled, so `QSystemTrayIcon` is shown.
  Plain GNOME without this extension has no tray.

The plan for the TopBar:
1. At startup `TopBarPlacement` looks at `XDG_SESSION_TYPE`/`XDG_CURRENT_DESKTOP`.
2. layer-shell available (KDE, wlroots) → a real panel: anchored at the top, reserves space.
3. GNOME → the TopBar through **XWayland**: Qt has one platform per process, so either the whole process runs
   with `QT_QPA_PLATFORM=xcb`, or the TopBar is a separate small process. On XWayland `move(0,0)`
   and `Qt::WindowStaysOnTopHint` work.
4. Plus **MPRIS**: GNOME itself draws a media widget in the clock menu of the top bar and handles media keys.
   That gives "control from the top bar" for free, in the most native way.
5. Later, optionally, our own GNOME Shell extension with buttons right in the system bar, talking to us over D-Bus.

### How it is done now (GNOME)

- `TopBarController::shouldUseXWayland()`, before `QApplication` is created: a Wayland session + GNOME +
  the bar enabled + `QT_QPA_PLATFORM` not set → `QT_QPA_PLATFORM=xcb`. The whole program
  runs through XWayland (GNOME has `xwayland-native-scaling` enabled, so there is no blur).
  To undo: `QT_QPA_PLATFORM=wayland ./build/surplay`.
- `TopBar.qml` is a separate `Window` (`transientParent: null`, so it does not hide with the main one), with the flags
  `Tool | Frameless | StaysOnTop | DoesNotAcceptFocus | BypassWindowManagerHint`. The last one makes the window
  override-redirect: GNOME does not manage it, so the position is exact, there is no "is ready" notification, and the window is on all
  workspaces.
- `TopBarController::attach()` places the window at the centre of the top edge of `QScreen::availableGeometry()`
  (that is, below the GNOME bar) and repositions it when the screen changes.
- The window is larger than the capsule (room for expanding and the shadow), so `setMask()` keeps only the
  capsule "tangible": when expanding the mask grows at once, when collapsing it shrinks after the animation.
- Three modes: `compact` (the capsule), `peek` (a "Now playing" notification for 3 s after a track change)
  and `full` (a mini player on hover; clicking the device slides out the device list below).
  The capsule size is the function `targetSize()` of these states; width/height are animated with `OutBack`
  (a slight overshoot, like a spring).
- Mouse on the capsule: wheel controls the volume (5 % steps, touchpad input accumulates up to a "notch"), right button pauses,
  middle button skips to the next track.
- Effects: `RotationAnimator` for the "vinyl", scrolling text, `RectangularShadow` for the shadow and the
  coloured glow, a `Shape` with a `ConicalGradient` for the spinning ring, a `ParticleSystem` for sparks
  (runs only during a flash), `MultiEffect` for the blurred cover and the capsule shape mask,
  `CrossfadeCover` for the smooth cover change. The colour of all effects comes from the cover (`CoverColor`).
- Continuous animations run only while the bar is visible and music is playing. Measured on Xvfb
  with all effects: a bar frame takes 1.9 ms on average.

### Why no vsync (the main cause of the bar stutter)

XWayland holds back the frames of an X11 window that is not visible (covered by other windows or minimized):
the presentation confirmation arrives once a second. Qt with vsync waits for it on the render thread, the GUI
thread waits for the render thread, and the whole program, the bar included, freezes for a second, once a second.
The stutter detector on real GNOME showed main window frames of exactly 1000 ms; a test window
covered by another window did the same (an alpha channel does not help). So for XWayland inside a
Wayland session `main.cpp` sets `QSurfaceFormat::setSwapInterval(0)`: a frame does not wait, and Qt paces
the animations itself (~100 fps, as with vsync). Restore vsync: `SURPLAY_VSYNC=1`.

### How to find stutters

`./build/surplay --debug-frames` (or `SURPLAY_DEBUG_FRAMES=1`) prints only hitches
to the terminal, as `[stutter]` lines: a frame that took longer than 50 ms from `beforeSynchronizing` to `frameSwapped`
(measured on the render thread), and a GUI thread busy for longer than 80 ms. Next to it is the state of the main window
(visible / minimized / hidden). `--debug-bar-cycle` expands and collapses the bar every 0.7 s, for measurements.
Screenshots of the bar modes: `--screenshot shot.png --screenshot-page topbar-expanded | topbar-devices | topbar-peek`.

## Threads

Everything runs on **one main thread** (the Qt event loop). Networking in Qt is asynchronous: requests do not block the UI,
so separate threads are not needed. librespot is a separate **process** (`QProcess`), not a thread.
