#pragma once

// The program used to be called "audio_player"; now it is "surplay".
// Qt derives the settings and cache folders from the application name, so after the rename
// the program would look in new, empty folders and "forget" the client_id, recent searches,
// cached covers and the librespot login.
//
// migrateLegacyFiles() moves the old folders to the new places, once:
//   ~/.config/audio_player/audio_player.conf  →  ~/.config/surplay/surplay.conf
//   ~/.cache/audio_player/audio_player/       →  ~/.cache/surplay/surplay/
// If the new location already exists, nothing is touched (the migration already happened).
//
// It must run at the very start of main(), before anything reads QSettings
// (TopBarController::shouldUseXWayland() does that even before QApplication exists).
// The refresh token in the keyring is migrated separately, in TokenStore::load().
void migrateLegacyFiles();
