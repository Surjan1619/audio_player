#pragma once

#include "ListModels.h"
#include "spotify/Models.h"

#include <QObject>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

class SpotifyApi;
class SpotifyAuth;
class PlayerController;
namespace spotify { struct ApiError; }

// The "library" for the UI: your playlists, "Liked Songs" and the tracks of the open playlist.
//
// QML only shows the models and calls methods:
//   library.openPlaylist(row)  → load the playlist's tracks into library.tracks
//   library.playRow(row)       → play the open playlist from this track
//
// Loading is paged: the first page is shown right away, the rest load
// afterwards (up to a sensible limit), rows appear in the list as they arrive.
class LibraryController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")

    Q_PROPERTY(PlaylistListModel *playlists READ playlists CONSTANT)
    Q_PROPERTY(TrackListModel *tracks READ tracks CONSTANT)
    Q_PROPERTY(bool loadingPlaylists READ loadingPlaylists NOTIFY loadingChanged)
    Q_PROPERTY(bool loadingTracks READ loadingTracks NOTIFY loadingChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)

    // The currently open track list (a playlist or "Liked Songs")
    Q_PROPERTY(bool hasCurrent READ hasCurrent NOTIFY currentChanged)
    Q_PROPERTY(bool currentIsLiked READ currentIsLiked NOTIFY currentChanged)
    // What is open: "playlist", "liked" or "album", for the header label.
    Q_PROPERTY(QString currentKind READ currentKind NOTIFY currentChanged)
    Q_PROPERTY(QString currentTitle READ currentTitle NOTIFY currentChanged)
    Q_PROPERTY(QString currentSubtitle READ currentSubtitle NOTIFY currentChanged)
    Q_PROPERTY(QUrl currentImageUrl READ currentImageUrl NOTIFY currentChanged)
    Q_PROPERTY(QString currentUri READ currentUri NOTIFY currentChanged)
    Q_PROPERTY(int currentTotal READ currentTotal NOTIFY currentChanged)

public:
    LibraryController(SpotifyApi &api, SpotifyAuth &auth, PlayerController &player,
                      QObject *parent = nullptr);

    PlaylistListModel *playlists() { return &m_playlists; }
    TrackListModel *tracks() { return &m_tracks; }
    bool loadingPlaylists() const { return m_loadingPlaylists; }
    bool loadingTracks() const { return m_loadingTracks; }
    QString errorString() const { return m_errorString; }

    bool hasCurrent() const { return m_hasCurrent; }
    bool currentIsLiked() const { return m_source == Source::Liked; }
    QString currentKind() const;
    QString currentTitle() const { return m_currentTitle; }
    QString currentSubtitle() const { return m_currentSubtitle; }
    QUrl currentImageUrl() const { return m_currentImageUrl; }
    QString currentUri() const { return m_currentUri; }
    int currentTotal() const { return m_currentTotal; }

    Q_INVOKABLE void refresh();               // re-read the playlist list
    Q_INVOKABLE void openPlaylist(int row);   // a row of the playlists model
    Q_INVOKABLE void openLikedSongs();
    Q_INVOKABLE void playRow(int row);        // play the open list from track row

    // Open a playlist or album found by search (they are not in the playlists model).
    void openPlaylistItem(const spotify::Playlist &playlist);
    void openAlbum(const spotify::Album &album);

signals:
    void loadingChanged();
    void errorStringChanged();
    void currentChanged();

private:
    void loadPlaylistPage(const QString &nextUrl, int generation, int pagesLeft);
    void loadTrackPage(const QString &nextUrl, int generation, int pagesLeft);
    void startTracks();   // shared preparation before loading a new track list
    void setError(const QString &message);
    static QString describe(const spotify::ApiError &error);

    SpotifyApi &m_api;
    SpotifyAuth &m_auth;
    PlayerController &m_player;

    PlaylistListModel m_playlists;
    TrackListModel m_tracks;
    bool m_loadingPlaylists = false;
    bool m_loadingTracks = false;
    QString m_errorString;

    // Load "generation": if the user opened another playlist while the previous one was loading,
    // responses for the old one (with a stale number) are simply discarded.
    int m_playlistsGeneration = 0;
    int m_tracksGeneration = 0;

    // Where the tracks of the open list come from.
    enum class Source { Playlist, Liked, Album };
    Source m_source = Source::Playlist;
    QString m_sourcePlaylistId;
    spotify::Album m_sourceAlbum;

    bool m_hasCurrent = false;
    QString m_currentTitle;
    QString m_currentSubtitle;
    QUrl m_currentImageUrl;
    QString m_currentUri;
    int m_currentTotal = 0;
};
