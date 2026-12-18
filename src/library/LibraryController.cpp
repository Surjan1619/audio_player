#include "LibraryController.h"

#include "player/PlayerController.h"
#include "spotify/SpotifyApi.h"
#include "spotify/SpotifyAuth.h"

namespace {
// Пределы дозагрузки: 20 × 50 = 1000 плейлистов, 10 × 100 = 1000 треков.
// Больше в одном списке почти не бывает, а запросов к Spotify это экономит.
constexpr int kMaxPlaylistPages = 20;
constexpr int kMaxTrackPages = 10;

QString trackCountText(int n)
{
    // Русские окончания: 1 трек, 2–4 трека, 5–20 треков, 21 трек…
    const int mod10 = n % 10, mod100 = n % 100;
    const char *word = (mod10 == 1 && mod100 != 11)                               ? "трек"
                       : (mod10 >= 2 && mod10 <= 4 && (mod100 < 12 || mod100 > 14)) ? "трека"
                                                                                    : "треков";
    return QString::number(n) + ' ' + QString::fromUtf8(word);
}
}

LibraryController::LibraryController(SpotifyApi &api, SpotifyAuth &auth, PlayerController &player,
                                     QObject *parent)
    : QObject(parent)
    , m_api(api)
    , m_auth(auth)
    , m_player(player)
{
    // Вошли — загружаем библиотеку; вышли — очищаем, чтобы не показывать чужие данные.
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
            return;   // устаревший ответ
        if (error.isError()) {
            setError(QStringLiteral("Не удалось загрузить плейлисты: ") + describe(error));
        } else {
            m_playlists.append(page.items);
            if (!page.next.isEmpty() && pagesLeft > 1) {
                loadPlaylistPage(page.next, generation, pagesLeft - 1);
                return;   // ещё грузим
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
        parts << album.releaseDate.left(4);   // только год
    if (album.totalTracks > 0)
        parts << trackCountText(album.totalTracks);
    m_currentSubtitle = parts.join(QStringLiteral(" · "));
    m_currentImageUrl = album.imageUrl;
    m_currentUri = album.uri;   // альбом — тоже контекст: дальше Spotify пойдёт по нему
    m_currentTotal = album.totalTracks;
    startTracks();
    loadTrackPage({}, ++m_tracksGeneration, kMaxTrackPages);
}

void LibraryController::openLikedSongs()
{
    m_source = Source::Liked;
    m_currentTitle = QStringLiteral("Любимые треки");
    m_currentSubtitle = QStringLiteral("Треки, которые вы отметили ♥");
    m_currentImageUrl.clear();
    m_currentUri.clear();   // у «Любимых» нет context_uri — играем списком треков
    m_currentTotal = 0;
    startTracks();
    loadTrackPage({}, ++m_tracksGeneration, kMaxTrackPages * 2);   // страницы по 50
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
                         ? QStringLiteral("Spotify не даёт читать этот плейлист (403). Так бывает с "
                                          "плейлистами, которые составил сам Spotify.")
                         : QStringLiteral("Не удалось загрузить треки: ") + describe(error));
        } else {
            if (m_tracks.rowCount() == 0 && m_source == Source::Liked) {
                // Для «Любимых» общее число узнаём только из ответа.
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
        m_player.playContext(m_currentUri, t->uri);   // плейлист: дальше Spotify пойдёт по нему
    else
        m_player.playTracks(m_tracks.uris(), row);    // «Любимые»: передаём список треков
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
        return QStringLiteral("нет связи с сервером");
    return QStringLiteral("код %1 %2").arg(error.httpStatus).arg(error.message);
}
