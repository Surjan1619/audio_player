# TODO: a Spotify player in C++/Qt 6

We go from top to bottom. Each item is a small step that can be done in an evening.
After every stage the program must build and run.

Legend: `[ ]` not done, `[x]` done, 📖 what to read/understand before the step.

---

## Stage 0. Environment

- [x] Install the dependencies (one command, see README → "Building")
- [x] Spotify Premium is available: controlling playback through the Web API will work
- [x] `git init`, first commit (`.gitignore` is already there: secrets and `build/` stay out of git)
- [ ] 📖 Read `docs/ARCHITECTURE.md` in full: 10 minutes, and afterwards it is clear where everything goes

## Stage 1. CMake + Qt skeleton ✅ (built and run 2026-12-17)

- [x] `CMakeLists.txt`: Qt 6 (Core, Gui, Widgets, Qml, Quick), C++20
- [x] `src/main.cpp`: `QApplication` + `QQmlApplicationEngine`
- [x] `qml/Main.qml`: an empty dark window
- [x] `src/tray/TrayIcon`: tray icon with a "Show / Quit" menu
- [x] Closing the window hides it to the tray instead of quitting the program
- [x] Build it locally: `cmake -B build -G Ninja && cmake --build build && ./build/audio_player`
- [ ] Check the tray: the icon at the top right, the "Show / hide window" and "Quit" menu items
- [ ] 📖 Understand every line of `main.cpp` and `CMakeLists.txt` (they have detailed comments)
- [ ] Exercise: add an "About" item to the tray menu that shows a `QMessageBox`

## Stage 2. Settings and secrets

- [x] `Settings` class (a wrapper over `QSettings`): file `~/.config/audio_player/audio_player.conf`
- [x] Store the Spotify `client_id` there (it is not secret, but it still stays out of the repository)
- [x] It can be overridden with the `SPOTIFY_CLIENT_ID` environment variable
- [x] Command-line arguments (`QCommandLineParser`): `--help`, `--client-id <id>`, `--test-keychain`
- [x] `TokenStore` class: keyring via QtKeychain; without it the token lives in memory only (never written to disk)
- [x] Install `qtkeychain-qt6-dev`, rebuild: "QtKeychain found"
- [x] Check: `./build/audio_player --test-keychain` → "Persistent storage: yes", "matches ✔"
- [x] Register the app on developer.spotify.com and save the id: `./build/audio_player --client-id <id>`
- [ ] 📖 Why tokens must not be stored in a plain file, let alone in git (comment in `TokenStore.h`)
- [ ] 📖 Asynchrony: why `TokenStore::load()` returns nothing and emits the `loaded` signal instead

## Stage 3. Spotify authorization (OAuth 2.0 Authorization Code + PKCE)

- [x] Register the app (Redirect URI `http://127.0.0.1:8888/callback`, no client secret needed)
- [x] Install `qt6-networkauth-dev`; `SpotifyAuth` class based on `QOAuth2AuthorizationCodeFlow` + `QOAuthHttpServerReplyHandler`
- [x] Scopes: `user-read-private user-read-playback-state user-modify-playback-state user-read-currently-playing playlist-read-private playlist-modify-private playlist-modify-public user-library-read`
- [x] Open the browser (`QDesktopServices::openUrl`), catch the redirect on a local server, get the tokens
- [x] Save the `refresh_token` in `TokenStore`; at startup quietly refresh the `access_token` (`restoreSession()`)
- [x] Auto-refresh the token a minute before it expires (`setAutoRefresh` + `setRefreshLeadTime(60s)`: Qt does it itself)
- [x] "Log in / Log out" button in the window, the user name from `GET /v1/me`
- [x] **Test 1:** click "Log in" → browser → "Accept" → the window says "logged in as <name>"
- [ ] **Test 2:** close the program (tray → "Quit"), start it again: the name appears by itself, without the browser
- [ ] **Test 3:** "Log out" → restart: logging in is required again
- [ ] 📖 How PKCE works: `code_verifier` → SHA-256 → `code_challenge` (diagram in ARCHITECTURE.md)
- [ ] 📖 How QML learns that `auth.userName` changed: `Q_PROPERTY(... NOTIFY userNameChanged)` → binding in Main.qml
- [x] Commit stages 2–3

## Stage 4. Spotify Web API client

- [x] `SpotifyApi` class (one `QNetworkAccessManager`, header `Authorization: Bearer …`)
- [x] Data structs in `Models.h`: `Track`, `Artist`, `Album`, `Playlist`, `Device`, `PlaybackState`, `UserProfile`
- [x] `GET /v1/me`, `GET /v1/me/player`, `GET /v1/me/player/devices`
- [x] Errors: 401 → refresh the token and retry; 429 → wait `Retry-After`; 204 → "nothing is playing"
- [x] `PlayerController` (read-only for now) + a "Now playing" card in the window, a "Refresh" button
- [x] JSON parsing unit tests (`Qt Test`, sample responses in `tests/data/`): `ctest --test-dir build --output-on-failure`
- [x] **Check:** start music in Spotify on a phone/computer → "Refresh" → the track, cover and device are shown
- [ ] 📖 Asynchrony in Qt: why `getPlaybackState()` returns nothing and calls a callback instead (`SpotifyApi.h`)
- [ ] 📖 `std::optional`: how `PlaybackState` expresses "there may be no track" (ad, podcast)
- [ ] Exercise: show the subscription type (`UserProfile::product`) in the window via `SpotifyApi::getProfile`
- [ ] Exercise: add a test for a `Track` without album images (`images: []` → empty `imageUrl`)

## Stage 5. Player: controls and real audio

- [x] Commands in `SpotifyApi`: play, pause, next, previous, seek, volume, transferPlayback
- [x] `PlayerController`: `togglePlay()`, `next()`, `previous()`, `seek()`, `setVolume()`, `transferTo(deviceId)`
- [x] Polling `GET /me/player`: every 2 s while playing, every 5 s when paused; between polls the progress "ticks" locally (`QElapsedTimer`)
- [x] Optimistic commands: ⏸/▶ changes at once, re-checked with Spotify after 0.5 s
- [x] Signals `stateChanged`, `progressChanged`, `devicesChanged`, `trackChanged`
- [x] In the card: ⏮ ⏯ ⏭ buttons, seek slider, volume, device list (click to move playback)
- [x] Clear errors: 404 "no active device", 403 "Spotify did not allow the command"
- [x] **Check:** ⏯, ⏭, ⏮, seeking, volume, switching between phone and computer
- [ ] 📖 `QElapsedTimer` + `progressMs()`: how the progress moves smoothly without a network request every 250 ms
- [ ] 📖 Why the slider uses `Connections` instead of a `value: player.progressMs` binding (comment in `NowPlayingCard.qml`)
- [x] **Audio, option B:** own Connect device through `librespot`: the program plays by itself, without a phone
  - [x] Rust from apt (`cargo rustc libasound2-dev libpulse-dev`), `cargo install librespot --locked --features pulseaudio-backend` → `~/.cargo/bin/librespot` (0.8.0)
  - [x] `LibrespotProcess` class (`QProcess`): started after login, stopped on logout, restarted after 1/2/4/8 s pauses
  - [x] librespot has its own login, through the browser (`--enable-oauth`), once; after that `credentials.json` in `~/.cache/audio_player/audio_player/librespot`
        (logging in with our token does not work: Spotify rejects such credentials for Connect with `INVALID_CREDENTIALS`)
  - [x] Restart-loop protection: the crash counter resets only after 30 s of stable running, pauses of 2/4/8/16 s, stop after 5 crashes
  - [x] `PlayerController::setPreferredDeviceName`: auto-transfer to our own device if nothing plays anywhere; ▶ picks it first
  - [x] `--disable-audio-cache` (no audio written to disk), `--disable-discovery` (not visible on the local network)
  - [x] Verified: the librespot browser login works, but **Spotify refuses decryption keys to your account**
        (`error audio key 0 1`, known librespot issue #1649: the Spotify server, not our code; no fix yet)
  - [x] Protection: 3 key refusals in a row → librespot is stopped and disabled in the settings (`librespot/enabled=false`),
        the program works as a remote; re-enable: `./build/audio_player --enable-librespot`
  - [x] Fallback: `SpotifyClientProcess`: if librespot does not work, the program starts
        the official Spotify (`/usr/bin/spotify`) in the background and moves playback to it;
        if you already opened Spotify, it uses that one and does not close it; one started by us is closed on exit
  - [x] `xdotool` is installed: the official Spotify window minimizes by itself
  - [ ] From time to time check: update librespot (`cargo install librespot --locked --features pulseaudio-backend`)
        and run with `--enable-librespot`, in case Spotify/librespot fixed it
  - [ ] 📖 `QProcess`: how a program starts another program and reads its output line by line (`onOutput`)
  - [ ] Debugging: `AUDIO_PLAYER_DEBUG=1 ./build/audio_player` gives the full librespot log
- [ ] 📖 Limitations: Premium, DRM, ToS: the "Audio" section in ARCHITECTURE.md

## Stage 6. Main window (QML) ✅

- [x] Theme: `Theme.qml` (singleton): colours, fonts, spacing, animation durations in one place
- [x] Layout: sidebar (Home / Search / Library) + content (`StackView`) + bottom player bar
- [x] Exposing C++ objects to QML (`QML_ELEMENT`): `PlayerController`, `SpotifyAuth`, `LibraryController`
- [x] Player bar: cover, title, artist, progress slider, volume, buttons, device list
- [x] Loading covers with a disk cache (`QNetworkDiskCache`, `CachingNetworkFactory`)
- [x] "Library" screen: playlists as a grid of cards (`QAbstractListModel` → `GridView`), ▶ on a card
- [x] Playlist and "Liked Songs" screen: header with the cover, tracks, double-click to play,
      the current track is marked with an "equalizer"
- [x] Login screen with an animated background, "Home" with a "Now playing" card, "Status"
- [x] Vector icons (`Icon.qml`), rounded covers (`MultiEffect`), page change animations
- [x] Tests for parsing playlist and track pages (the new API's `item` field and the old `track`)
- [ ] **Check by hand:** double-click a track → it plays; ▶ on a card; changing the device in the player bar
- [x] Header colour from the real cover (`CoverColor`, test `test_cover_color`)
- [ ] Custom window frame (frameless): optional, later
- [x] "Search" is ready (stage 9)

## Stage 7. Top bar + tray

- [x] Tray: track title in the tooltip, ⏮ / ⏯ / ⏭ items in the menu (hidden when nothing is playing)
- [ ] Clicking the icon shows/hides the main window
- [x] **MPRIS** (`MprisService`, D-Bus `org.mpris.MediaPlayer2.audio_player`): the player in the GNOME clock menu,
      media keys, shuffle/repeat. If the official Spotify's MPRIS is running, ours steps aside
      (otherwise the menu would show two identical players)
- [x] A single program instance (`SingleInstance`, `QLocalServer`): launching again raises the window
- [x] Ctrl+C / SIGTERM: graceful exit (`UnixSignals`), our background Spotify is closed
- [x] ▶ pressed while the background Spotify is starting waits for the device and fires by itself (up to 30 s)
- [x] Keyboard shortcuts in the window: Space, Ctrl+←/→, Shift+←/→ (±10 s), Ctrl+↑/↓, Ctrl+S, Ctrl+R, Ctrl+F
- [x] The "island" bar `TopBar.qml` at the top centre of the screen: collapsed, a capsule with a spinning cover,
      a scrolling title and an "equalizer"; on hover it springs open into a mini player
      (cover, progress, ⏮ ▶ ⏭); on a track change it "twitches" and flashes a glow
- [x] Clicking the cover in the expanded bar opens the main window
- [x] Bar: 🔀 and 🔁, volume (slider and mouse wheel right on the capsule), the device and a device list
      with switching, right button: pause, middle button: next track
- [x] Bar: on a track change it expands by itself for 3 s, a "Now playing" notification
- [x] Bar, effects: a spinning coloured ring, sparks and a highlight on a track change, a blurred cover
      as the background, a "visualizer", a "ripple" from buttons, springy resizing
- [x] Window mask: the transparent edges of the bar do not catch clicks (`TopBarController::setMask`)
- [x] Tray item "Top bar" (check mark, remembered in `topbar/enabled`)
- [ ] **Check by hand:** hover/expand, the buttons in the bar, clicks "through" the transparent edges
- [ ] Positioning (see ARCHITECTURE.md → "Wayland and the top bar"):
  - [ ] KDE / Sway / Hyprland: `LayerShellQt` (the wlr-layer-shell protocol), a real panel with reserved space
  - [x] GNOME: the program switches to XWayland by itself (`QT_QPA_PLATFORM=xcb`); the bar is
        a window with `BypassWindowManagerHint` below the GNOME system bar (verified: +680+38, override-redirect)
  - [ ] (later, optional) a small GNOME Shell extension that talks to the player over D-Bus
- [ ] A hotkey to show/hide the bar (GNOME "Custom Shortcuts" → `audio_player --toggle-bar`; single-instance already exists, the command just has to be passed on)

## Stage 8. Animations and themes

- [ ] Transitions between screens (`StackView` with custom `pushEnter/popExit`)
- [x] Smooth cover change (`CrossfadeCover`: two images, the new one fades in once loaded)
- [x] Scrolling text for long titles in the TopBar
- [x] Hover/press effects on buttons (`Behavior on scale`, `ColorAnimation`)
- [x] Background colour from the cover (`CoverColor`): playlist header, "Now playing", bar glow
- [ ] Showing/hiding the TopBar (sliding in from the top, `NumberAnimation on y`)
- [ ] Light/dark theme, a switch in the settings
- [x] A minimized window is hidden (otherwise XWayland kept rendering frames into it); when switching to
      another workspace it is not (GNOME marks such a window as minimized too)
- [x] The bar stuttered while the main window was covered/minimized: XWayland gave the invisible window 1 frame/s,
      and Qt with vsync waited for it and blocked the whole GUI thread → vsync is disabled on XWayland
- [x] Stutter detector `--debug-frames`: long frames (measured on the render thread) and a busy GUI thread

## Stage 9. Search and queue (search ✅)

- [x] `GET /v1/search?type=track,album,artist,playlist`, debounce 350 ms, limit 10 (Spotify allows no more for dev apps)
- [x] Search screen: recent queries, tracks (5 + "Show all"), strips of artists / albums / playlists
- [x] Album page (`GET /albums/{id}/tracks`), opened from search
- [x] 🔀 shuffle and 🔁 repeat buttons (off → playlist → track) in the player bar
- [ ] Artist page (currently clicking an artist plays their top tracks)
- [ ] WebP covers (Spotify playlist mosaics): `sudo apt install qt6-image-formats-plugins`
- [ ] Quick search from the TopBar ("+" button → field → results)
- [ ] Track actions: "Play now", "Add to queue" (`POST /v1/me/player/queue`), "Add to playlist" (`POST /v1/playlists/{id}/items`)
- [ ] Queue view (`GET /v1/me/player/queue`)
- [ ] A notification (`QSystemTrayIcon::showMessage`) "Added to queue"

## Stage 10. Packaging and polish

- [ ] An icon in several sizes + a `.desktop` file
- [ ] `cmake --install` (`GNUInstallDirs`)
- [ ] Autostart (`~/.config/autostart/audio_player.desktop`) as an option in the settings
- [ ] Logs to a file (`qInstallMessageHandler`)
- [ ] Package: AppImage (`linuxdeploy` + the qt plugin) or Flatpak
- [ ] CI on GitHub Actions: build + tests
- [ ] README with screenshots

---

## Ideas for later
- Lyrics (a third-party API), a visualizer (only with librespot: PCM can be taken from it through the pipe backend)
- A mini mode for the main window
- Local files (`QMediaPlayer`) as a second music source
