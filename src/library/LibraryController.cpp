#include "LibraryController.h"

#include "player/PlayerController.h"
#include "spotify/SpotifyApi.h"
#include "spotify/SpotifyAuth.h"

namespace {
// Pagination limits: 20 × 50 = 1000 playlists, 10 × 100 = 1000 tracks.
// One list rarely holds more, and this saves requests to Spotify.
constexpr int kMaxPlaylistPages = 20;
constexpr int kMaxTrackPages = 10;

QString trackCountText(int n)
{
    // English plural: 1 track, 2 tracks, 21 tracks…
    return QString::number(n) + (n == 1 ? QStringLiteral(" track") : QStringLiteral(" tracks"));
}
}

LibraryController::LibraryController(SpotifyApi &api, SpotifyAuth &auth, PlayerController &player,
                                     QObject *parent)
    : QObject(parent)
    , m_api(api)
    , m_auth(auth)
    , m_player(player)
{
    // Logged in: load the library; logged out: clear it so no one else's data is shown.
    connect(&m_auth, &SpotifyAuth::stateChanged, this, [this] {
        if (m_auth.state() == SpotifyAuth::State::LoggedIn) {
            refresh();
        } else if (m_auth.state() == SpotifyAuth::State::LoggedOut) {
            ++m_playlistsGeneration;
            ++m_tracksGeneration;
            m_playlists.clear();
            m_tracks.clear();
            m_hasCurrent = false;
            emit currentChanged();
        }
    });
}

void LibraryController::refresh()
{
    if (m_auth.state() != SpotifyAuth::State::LoggedIn)
        return;
    m_playlists.clear();
    m_loadingPlaylists = true;
    emit loadingChanged();
    loadPlaylistPage({}, ++m_playlistsGeneration, kMaxPlaylistPages);
}

void LibraryController::loadPlaylistPage(const QString &nextUrl, int generation, int pagesLeft)
{
    m_api.getMyPlaylists(nextUrl, this,
                         [this, generation, pagesLeft](const spotify::Page<spotify::Playlist> &page,
                                                       const spotify::ApiError &error) {
        if (generation != m_playlistsGeneration)
            return;   // stale response
        if (error.isError()) {
            setError(QStringLiteral("Could not load playlists: ") + describe(error));
        } else {
            m_playlists.append(page.items);
            if (!page.next.isEmpty() && pagesLeft > 1) {
                loadPlaylistPage(page.next, generation, pagesLeft - 1);
                return;   // still loading
            }
        }
        m_loadingPlaylists = false;
        emit loadingChanged();
    });
}

void LibraryController::startTracks()
{
    m_tracks.clear();
    setError({});
    m_hasCurrent = true;
    m_loadingTracks = true;
    emit loadingChanged();
    emit currentChanged();
}

void LibraryController::openPlaylist(int row)
{
    if (const spotify::Playlist *p = m_playlists.at(row))
        openPlaylistItem(*p);
}

void LibraryController::openPlaylistItem(const spotify::Playlist &p)
{
    m_source = Source::Playlist;
    m_sourcePlaylistId = p.id;
    m_currentTitle = p.name;
    m_currentSubtitle = (p.ownerName.isEmpty() ? QString() : p.ownerName + QStringLiteral(" · "))
                        + trackCountText(p.trackCount);
    m_currentImageUrl = p.imageUrl;
    m_currentUri = p.uri;
    m_currentTotal = p.trackCount;
    startTracks();
    loadTrackPage({}, ++m_tracksGeneration, kMaxTrackPages);
}

void LibraryController::openAlbum(const spotify::Album &album)
{
    m_source = Source::Album;
    m_sourceAlbum = album;
    m_currentTitle = album.name;
    QStringList parts{ album.artistNames() };
    if (!album.releaseDate.isEmpty())
        parts << album.releaseDate.left(4);   // year only
    if (album.totalTracks > 0)
        parts << trackCountText(album.totalTracks);
    m_currentSubtitle = parts.join(QStringLiteral(" · "));
    m_currentImageUrl = album.imageUrl;
    m_currentUri = album.uri;   // an album is a context too: Spotify continues through it
    m_currentTotal = album.totalTracks;
    startTracks();
    loadTrackPage({}, ++m_tracksGeneration, kMaxTrackPages);
}

void LibraryController::openLikedSongs()
{
    m_source = Source::Liked;
    m_currentTitle = QStringLiteral("Liked Songs");
    m_currentSubtitle = QStringLiteral("Songs you marked with ♥");
    m_currentImageUrl.clear();
    m_currentUri.clear();   // "Liked Songs" has no context_uri: play a list of tracks
    m_currentTotal = 0;
    startTracks();
    loadTrackPage({}, ++m_tracksGeneration, kMaxTrackPages * 2);   // pages of 50
}

QString LibraryController::currentKind() const
{
    switch (m_source) {
    case Source::Liked: return QStringLiteral("liked");
    case Source::Album: return QStringLiteral("album");
    case Source::Playlist: break;
    }
    return QStringLiteral("playlist");
}

void LibraryController::loadTrackPage(const QString &nextUrl, int generation, int pagesLeft)
{
    auto handle = [this, generation, pagesLeft](
                      const spotify::Page<spotify::Track> &page, const spotify::ApiError &error) {
        if (generation != m_tracksGeneration)
            return;
        if (error.isError()) {
            setError(error.httpStatus == 403
                         ? QStringLiteral("Spotify does not allow reading this playlist (403). This happens with "
                                          "playlists made by Spotify itself.")
                         : QStringLiteral("Could not load tracks: ") + describe(error));
        } else {
            if (m_tracks.rowCount() == 0 && m_source == Source::Liked) {
                // For "Liked Songs" the total is known only from the response.
                m_currentTotal = page.total;
                m_currentSubtitle = trackCountText(page.total);
                emit currentChanged();
            }
            m_tracks.append(page.items);
            if (!page.next.isEmpty() && pagesLeft > 1) {
                loadTrackPage(page.next, generation, pagesLeft - 1);
                return;
            }
        }
        m_loadingTracks = false;
        emit loadingChanged();
    };

    switch (m_source) {
    case Source::Liked: m_api.getSavedTracks(nextUrl, this, handle); break;
    case Source::Album: m_api.getAlbumTracks(m_sourceAlbum, nextUrl, this, handle); break;
    case Source::Playlist: m_api.getPlaylistTracks(m_sourcePlaylistId, nextUrl, this, handle); break;
    }
}

void LibraryController::playRow(int row)
{
    const spotify::Track *t = m_tracks.at(row);
    if (!t)
        return;
    if (!m_currentUri.isEmpty())
        m_player.playContext(m_currentUri, t->uri);   // playlist: Spotify continues through it
    else
        m_player.playTracks(m_tracks.uris(), row);    // "Liked Songs": pass the list of tracks
}

void LibraryController::setError(const QString &message)
{
    if (m_errorString == message)
        return;
    m_errorString = message;
    emit errorStringChanged();
}

QString LibraryController::describe(const spotify::ApiError &error)
{
    if (error.httpStatus == 0)
        return QStringLiteral("no connection to the server");
    return QStringLiteral("code %1 %2").arg(error.httpStatus).arg(error.message);
}
