# TODO: a Spotify player in C++/Qt 6

> **Stage 11 changed the direction:** only the floating island is left. The main window, QML, search, library,
> librespot and the background Spotify were removed. Stages 1–5 below mention them as history;
> the code is in git (last version with the main window: `f27adc5`).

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
- [x] Build it locally: `cmake -B build -G Ninja && cmake --build build && ./build/surplay`
- [ ] Check the tray: the icon at the top right, the "Show / hide window" and "Quit" menu items
- [ ] 📖 Understand every line of `main.cpp` and `CMakeLists.txt` (they have detailed comments)
- [ ] Exercise: add an "About" item to the tray menu that shows a `QMessageBox`

## Stage 2. Settings and secrets

- [x] `Settings` class (a wrapper over `QSettings`): file `~/.config/surplay/surplay.conf`
- [x] Store the Spotify `client_id` there (it is not secret, but it still stays out of the repository)
- [x] It can be overridden with the `SPOTIFY_CLIENT_ID` environment variable
- [x] Command-line arguments (`QCommandLineParser`): `--help`, `--client-id <id>`, `--test-keychain`
- [x] `TokenStore` class: keyring via QtKeychain; without it the token lives in memory only (never written to disk)
- [x] Install `qtkeychain-qt6-dev`, rebuild: "QtKeychain found"
- [x] Check: `./build/surplay --test-keychain` → "Persistent storage: yes", "matches ✔"
- [x] Register the app on developer.spotify.com and save the id: `./build/surplay --client-id <id>`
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
  - [x] librespot has its own login, through the browser (`--enable-oauth`), once; after that `credentials.json` in `~/.cache/surplay/surplay/librespot`
        (logging in with our token does not work: Spotify rejects such credentials for Connect with `INVALID_CREDENTIALS`)
  - [x] Restart-loop protection: the crash counter resets only after 30 s of stable running, pauses of 2/4/8/16 s, stop after 5 crashes
  - [x] `PlayerController::setPreferredDeviceName`: auto-transfer to our own device if nothing plays anywhere; ▶ picks it first
  - [x] `--disable-audio-cache` (no audio written to disk), `--disable-discovery` (not visible on the local network)
  - [x] Verified: the librespot browser login works, but **Spotify refuses decryption keys to your account**
        (`error audio key 0 1`, known librespot issue #1649: the Spotify server, not our code; no fix yet)
  - [x] Protection: 3 key refusals in a row → librespot is stopped and disabled in the settings (`librespot/enabled=false`),
        the program works as a remote; re-enable: `./build/surplay --enable-librespot`
  - [x] Fallback: `SpotifyClientProcess`: if librespot does not work, the program starts
        the official Spotify (`/usr/bin/spotify`) in the background and moves playback to it;
        if you already opened Spotify, it uses that one and does not close it; one started by us is closed on exit
  - [x] `xdotool` is installed: the official Spotify window minimizes by itself
  - [ ] From time to time check: update librespot (`cargo install librespot --locked --features pulseaudio-backend`)
        and run with `--enable-librespot`, in case Spotify/librespot fixed it
  - [ ] 📖 `QProcess`: how a program starts another program and reads its output line by line (`onOutput`)
  - [ ] Debugging: `SURPLAY_DEBUG=1 ./build/surplay` gives the full librespot log
- [ ] 📖 Limitations: Premium, DRM, ToS: the "Audio" section in ARCHITECTURE.md

## Stage 6. Main window (removed in stage 11)

## Stage 7. Island + tray

- [x] Tray: track in the tooltip, ⏮ / ⏯ / ⏭, log in / log out, "Show island"
- [x] MPRIS: the GNOME clock menu and media keys; steps aside for the official Spotify
- [x] A single program instance; launching again brings the island into view
- [x] The island: capsule, "Now playing" notification, mini player on hover, device list, volume
- [x] Opens only when the cursor is on the capsule, after 150 ms
- [x] Dragging, sticking to the top edge, hiding into a thin line; the place is remembered
- [x] GNOME: runs through XWayland so the island can be placed
- [ ] KDE / Sway / Hyprland: `LayerShellQt`
- [x] Hotkeys: `surplay --toggle`, `--play-pause`, `--next`, `--previous`, `--like` for GNOME custom shortcuts
- [ ] Moving the island to another monitor

## Stages 8–9. Animations, search and queue (removed in stage 11)

## Stage 10. Packaging and polish

- [ ] An icon in several sizes + a `.desktop` file
- [x] `cmake --install` (`GNUInstallDirs`): `~/.local/bin/surplay`, starts with `surplay` in a terminal
- [x] Autostart (`~/.config/autostart/surplay.desktop`): "Start at login" in the tray menu
- [ ] Logs to a file (`qInstallMessageHandler`)
- [ ] Package: AppImage (`linuxdeploy` + the qt plugin) or Flatpak
- [ ] CI on GitHub Actions: build + tests
- [ ] README with screenshots

---

## Stage 11. Only the island, as light as possible

- [x] Measure: PSS was 104–123 MB, mostly the QML engine and the GPU driver
- [x] The island rewritten with QWidget + QPainter: about 32 MB logged in
- [x] Main window, search, library, librespot and starting Spotify removed
- [x] One request per poll, polling depends on what is visible, no profile request
- [x] Login from the island and the tray; no network at startup no longer logs out
- [x] The login port is open only during the login (it used to be a random port, open all the time)
- [x] Release build by default
- [x] Tests: `test_island`, `test_session` (a fake Spotify)

## Stage 12. A beautiful island again

- [x] Effects back, without QML: spring, running lights, breathing glow, vinyl, sparks, highlight, blurred
      background, visualizer, scrolling titles, ripples
- [x] New: progress around the edge, time bubble over the progress bar, icons that turn into each other
- [x] Like, queue, sleep timer, open in Spotify, copy the link, mute, remaining time, seeking with the wheel
- [x] Calm animations and "Start at login" in the tray menu
- [x] Clicks go through the glow

## Ideas for later
- Lyrics (needs a third-party service)
