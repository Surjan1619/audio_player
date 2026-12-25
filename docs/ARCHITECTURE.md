# Architecture

In short: Surplay is **one small floating window** ("the island") and a tray icon. Music is chosen and
played in Spotify itself (phone, computer, speaker); Surplay shows what is playing and controls it.
The main goal is to be unnoticeable for the computer: little memory, no work when nothing changes.

## Why QWidget + QPainter and not QML

The first versions had a big QML window and a QML bar. For a single small window that is too heavy.
Measured for an empty window (PSS: memory that really belongs to the process):

| Window | PSS |
|---|---|
| Qt Quick (QML) with the GPU | 50 MB |
| Qt Quick, software renderer | 35 MB |
| QWidget + QPainter | 23 MB |
| QWidget + QPainter, without the GTK theme plugin ← chosen | **16 MB** |

The numbers are for an empty window; logged in, with the network, the real program takes about 32 MB
(the QML version took 104–123 MB). The price: animations are written by hand, see "Animations" below.

## What keeps it light

- **No QML engine and no GPU driver** in the process; the window is only as large as the current view.
- **Frames are painted only when needed** (`Island::tick()`): 60 per second while something moves, 40 (mini
  player) or 30 (capsule) while music plays, 5 in the calm mode, **none** when paused or tucked away.
  Measured, share of one core: capsule 3 %, mini player 9 %, calm 0.5 %, paused 0 %.
- **Few requests**: one `GET /me/player` per poll. How often depends on what is visible
  (`PlayerController::setAttention`): 3 s with the mini player open, 5 s for the capsule, 20–30 s when
  tucked away. The device list is requested only when it is opened. Changes are still noticed quickly: we ask
  again when the track should end, on hover, after our own commands, and when the Spotify app
  on this computer reports a change over D-Bus (`MprisService::officialChanged`).
- **One cover in memory**, the 300 px version decoded straight to the size on screen, no disk cache.
- **One `QNetworkAccessManager`** for login, API and covers: each has its own thread and connections.
- **No GTK theme plugin** (`createApplication()` in main.cpp), at most 2 malloc arenas, a Release build by default.
- Surplay does not start Spotify or librespot: the official client alone takes 300–600 MB.

## Modules

```
src/
├── main.cpp                  puts the parts together; --demo shows the island with fake data
├── island/Island             the island: views, mouse, layout, animation (tick)
├── island/IslandPaint        how it looks: everything QPainter
├── island/Effects            spring, sparks, glow, blurred background
├── island/IconPath           vector icons as QPainterPath
├── platform/TopBarController where the island is: placement, dragging, hiding, settings
├── platform/InputShape       lets clicks through the transparent margin (X11 SHAPE)
├── platform/MprisService     MPRIS: GNOME menu and media keys (D-Bus)
├── player/PlayerController   what is playing, commands, polling
├── spotify/SpotifyAuth       OAuth 2.0 + PKCE, token refresh
├── spotify/SpotifyApi        HTTP requests to api.spotify.com
├── spotify/Models            struct Track, Album, Device, PlaybackState
├── tray/TrayIcon             tray icon and its menu (login/logout, show island, quit)
└── core/                     Settings, TokenStore (keyring), CoverLoader, CoverColor,
                              SingleInstance, UnixSignals, LegacyMigration, Autostart
tests/
├── test_models, test_cover_color
├── test_island               views, hovering, clicks, dragging (offscreen, no real window)
└── test_session              login, polling, commands, errors against a fake Spotify on localhost
```

## The island

- Views: `Line` (tucked away), `Compact` (capsule), `Peek` ("Now playing" for 3 s), `Full` (on hover).
  `Island::updateView()` picks one from the current situation; `sizeFor()` gives its size.
- The window always has the size of the mini player with a panel; only the painted capsule changes. Resizing a
  window makes the compositor show it empty for a moment, which looks like a blink. Only the capsule and its
  glow are repainted (`requestFrame()`), and clicks go through the rest (`setInputShape()`).
- Hover counts only on the capsule itself (not in the margin for the shadow) and after 150 ms.
- Dragging starts after 6 px, so clicks still work. The position is saved as a share of the screen width + px
  from the top. Released above the top edge: hidden, a 130×6 line stays.
- Panels below the mini player (devices, queue, sleep timer) are lists of `Island::Row`.
- Wheel: volume, or seeking over the progress bar (sent once the wheel stops); right button: pause; middle button: next track.
- Not logged in: the capsule says so, and a click opens the browser. Errors appear in the capsule for 6 s,
  or as a tray notification when the island is not visible.

## Animations

One timer calls `tick()`, which moves plain numbers; `paintEvent()` then draws everything from them.

- **Size**: a damped spring (`SpringSize`). If the target changes on the way, the speed carries over.
- **Eased values**: view opacity, button highlights, the volume bar, play ↔ pause icon: `value += (target − value)·(1 − e^(−dt/τ))`.
- **"Music is playing" effects**: `m_spin` counts seconds of playing, multiplied by `m_play` (0…1), so the ring, the
  vinyl, the breathing glow and the visualizer speed up and slow down smoothly.
- **One-shots**: `m_flash`, `m_shine`, `m_likePop` count seconds since the event (a new track, a like).
- **Glow** (`SoftOutline`): the blur is computed once for a small square, which is then stretched along the sides.
- **Blurred background**: the cover scaled down to 9×9 and back up; the texture drifts slowly.
- The edge of the capsule shows the progress of the track, and the tucked-away line does too.
- The window margin holds the glow and sparks; `setInputShape()` makes the mouse go through it.

## Likes and the queue

`GET /me/library/contains` runs once per track (not while tucked away), `PUT` / `DELETE /me/library` on a click;
the queue is requested only when its panel is open. The heart needs the `user-library-modify` permission: logins
made before it was added have to log out and in once (the island says so).

## Desktop integration

- **Single instance**: `SingleInstance`: the first copy listens on a local socket, the second one
  connects, passes a command (`show`, or `next`, `like`… from `surplay --next`) and exits.
- **Ctrl+C / SIGTERM**: `UnixSignals`: the handler writes a byte into a `socketpair`, a `QSocketNotifier`
  turns it into a Qt signal → `QCoreApplication::quit()`.
- **MPRIS**: `org.mpris.MediaPlayer2.surplay`. While the official client
  (`org.mpris.MediaPlayer2.spotify`) is on the bus, ours unregisters and only listens to its changes.

### How to test without the user's mouse

- `ctest --test-dir build -j4` needs neither a screen nor the network.
- A virtual screen: `Xvfb :99 -screen 0 1920x1080x24 &`, then
  `DISPLAY=:99 QT_QPA_PLATFORM=xcb ./build/surplay --demo` and `DISPLAY=:99 xdotool …`.
- Never run two logged-in copies: Spotify may replace the refresh token, and they would log each other out.
- Memory: `grep Pss: /proc/$(pgrep -x surplay)/smaps_rollup`.

## Flow: pressing "Next"

1. `Island` emits `nextRequested()`; main.cpp connects it to `PlayerController::next()`
2. `SpotifyApi` → `POST /v1/me/player/next`; Spotify tells the active device to switch tracks
3. 0.25 s and 1 s later `GET /v1/me/player` brings the new track → `emit stateChanged()`
4. main.cpp passes the new `IslandState` to the island, the title to the tray and the cover URL to `CoverLoader`

The main Qt rule: **objects talk through signals and slots**. `PlayerController` knows nothing about the island,
and the island knows nothing about Spotify; only main.cpp knows both.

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
- Port 8888 is open only while the browser login is in progress.
- No network at startup: the token is kept and tried again every 30 s. Only when Spotify answers
  `invalid_grant` (access revoked) is it deleted.
- Qt provides this ready-made: `QOAuth2AuthorizationCodeFlow` (PKCE by default since Qt 6.8) + `QOAuthHttpServerReplyHandler`.

## Audio and limitations

The Spotify Web API **does not serve audio**: it only commands Spotify Connect devices, so Spotify has to be
open somewhere. Surplay is only a remote.

- **Spotify Premium is required**: the `/me/player/*` commands do not work without it.
- **Development mode**: an app in the Developer Dashboard works only for users added in its settings.
- The Web API does not push events, so the state is **polled**.
- **Too many requests** (429 + `Retry-After`): `SpotifyApi` sends nothing until that time is over.
  A long ban can last for hours, so do not add polling lightly.

## Wayland and the island

The current system: **Ubuntu 26.04, GNOME 50, Wayland**. This matters:

- On Wayland a program **cannot place its window at (0,0)** or "above all" by itself: the compositor decides.
- For panels there is the **wlr-layer-shell** protocol (the `LayerShellQt` library). KDE, Sway and
  Hyprland support it, **but GNOME does not**.
- Tray: Ubuntu has the `ubuntu-appindicators` extension enabled, so `QSystemTrayIcon` is shown.
  Plain GNOME without this extension has no tray.

How it is done on GNOME: `TopBarController::shouldUseXWayland()` runs before `QApplication` is created and sets
`QT_QPA_PLATFORM=xcb`, so the program runs through **XWayland**. The island has the flags
`Tool | Frameless | StaysOnTop | DoesNotAcceptFocus | BypassWindowManagerHint`. The last one makes the window
override-redirect: GNOME does not manage it, so the position is exact and it is on all workspaces.
To undo: `QT_QPA_PLATFORM=wayland surplay` (then it cannot be moved).

## Threads

Everything runs on **one main thread** (the Qt event loop). Networking in Qt is asynchronous: requests do not block the UI,
so separate threads are not needed.
