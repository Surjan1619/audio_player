#include "SearchController.h"

#include "LibraryController.h"
#include "player/PlayerController.h"
#include "spotify/SpotifyApi.h"
#include "spotify/SpotifyAuth.h"

#include <QSettings>

namespace {
constexpr int kDebounceMs = 350;
constexpr int kLimit = 10;         // больше Spotify не даёт приложениям в режиме разработки
constexpr int kFallbackLimit = 5;  // если и 10 откажут (400), пробуем значение по умолчанию
constexpr int kMaxRecent = 8;
const QString kRecentKey = QStringLiteral("search/recent");
}

SearchController::SearchController(SpotifyApi &api, SpotifyAuth &auth, PlayerController &player,
                                   LibraryController &library, QObject *parent)
    : QObject(parent)
    , m_api(api)
    , m_auth(auth)
    , m_player(player)
    , m_library(library)
    , m_recent(QSettings().value(kRecentKey).toStringList())
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(kDebounceMs);
    connect(&m_debounce, &QTimer::timeout, this, [this] { run(kLimit); });
}

void SearchController::setQuery(const QString &query)
{
    if (m_query == query)
        return;
    m_query = query;
    emit queryChanged();

    if (m_query.trimmed().isEmpty()) {
        // Поле очистили — сразу убираем результаты, ждать нечего.
        m_debounce.stop();
        ++m_generation;
        setLoading(false);
        setError({});
        clearResults();
        return;
    }
    m_debounce.start();   // повторный start() перезапускает отсчёт — пока печатают, запроса нет
}

void SearchController::searchNow()
{
    if (m_query.trimmed().isEmpty())
        return;
    m_debounce.stop();
    run(kLimit);
    rememberQuery();
}

void SearchController::run(int limit)
{
    if (m_auth.state() != SpotifyAuth::State::LoggedIn)
        return;
    const int generation = ++m_generation;
    const QString query = m_query.trimmed();
    setLoading(true);
    m_api.search(query, limit, this,
                 [this, generation, limit](const spotify::SearchResults &results,
                                           const spotify::ApiError &error) {
        if (generation != m_generation)
            return;   // пока ждали ответ, запрос уже поменялся
        if (error.httpStatus == 400 && limit > kFallbackLimit) {
            run(kFallbackLimit);   // Spotify уменьшил допустимый limit — пробуем меньше
            return;
        }
        setLoading(false);
        if (error.isError()) {
            setError(error.httpStatus == 0 ? QStringLiteral("Нет связи с сервером")
                                           : QStringLiteral("Поиск не удался: %1").arg(error.message));
            return;
        }
        setError({});
        applyResults(results);
    });
}

void SearchController::applyResults(const spotify::SearchResults &results)
{
    m_results = results;

    m_tracks.clear();
    m_tracks.append(results.tracks);

    QList<Card> artists;
    for (const spotify::Artist &a : results.artists)
        artists.append({ a.id, a.uri, a.name, QStringLiteral("Исполнитель"), a.imageUrl });
    m_artists.setItems(artists);

    QList<Card> albums;
    for (const spotify::Album &a : results.albums) {
        const QString year = a.releaseDate.left(4);
        albums.append({ a.id, a.uri, a.name,
                        a.artistNames() + (year.isEmpty() ? QString() : QStringLiteral(" · ") + year),
                        a.imageUrl });
    }
    m_albums.setItems(albums);

    QList<Card> playlists;
    for (const spotify::Playlist &p : results.playlists)
        playlists.append({ p.id, p.uri, p.name,
                           p.ownerName.isEmpty() ? QStringLiteral("Плейлист") : p.ownerName, p.imageUrl });
    m_playlists.setItems(playlists);

    emit resultsChanged();
}

void SearchController::clearResults()
{
    applyResults({});
}

bool SearchController::hasResults() const
{
    return m_tracks.rowCount() + m_artists.rowCount() + m_albums.rowCount() + m_playlists.rowCount() > 0;
}

// ---------------- Действия ----------------

void SearchController::playTrack(int row)
{
    if (row < 0 || row >= m_results.tracks.size())
        return;
    rememberQuery();
    m_player.playTracks(m_tracks.uris(), row);   // дальше пойдут остальные найденные треки
}

void SearchController::playArtist(int row)
{
    if (row < 0 || row >= m_results.artists.size())
        return;
    rememberQuery();
    m_player.playContext(m_results.artists[row].uri, {});
}

void SearchController::playAlbum(int row)
{
    if (row < 0 || row >= m_results.albums.size())
        return;
    rememberQuery();
    m_player.playContext(m_results.albums[row].uri, {});
}

void SearchController::playPlaylist(int row)
{
    if (row < 0 || row >= m_results.playlists.size())
        return;
    rememberQuery();
    m_player.playContext(m_results.playlists[row].uri, {});
}

void SearchController::openAlbum(int row)
{
    if (row < 0 || row >= m_results.albums.size())
        return;
    rememberQuery();
    m_library.openAlbum(m_results.albums[row]);
}

void SearchController::openPlaylist(int row)
{
    if (row < 0 || row >= m_results.playlists.size())
        return;
    rememberQuery();
    m_library.openPlaylistItem(m_results.playlists[row]);
}

// ---------------- Недавние запросы ----------------

void SearchController::rememberQuery()
{
    const QString q = m_query.trimmed();
    if (q.isEmpty())
        return;
    // Без учёта регистра: «metallica» и «Metallica» — один запрос; свежий — в начало.
    m_recent.removeIf([&](const QString &s) { return s.compare(q, Qt::CaseInsensitive) == 0; });
    m_recent.prepend(q);
    while (m_recent.size() > kMaxRecent)
        m_recent.removeLast();
    QSettings().setValue(kRecentKey, m_recent);
    emit recentQueriesChanged();
}

void SearchController::removeRecent(const QString &query)
{
    if (m_recent.removeAll(query) == 0)
        return;
    QSettings().setValue(kRecentKey, m_recent);
    emit recentQueriesChanged();
}

void SearchController::clearRecent()
{
    m_recent.clear();
    QSettings().remove(kRecentKey);
    emit recentQueriesChanged();
}

void SearchController::setLoading(bool loading)
{
    if (m_loading == loading)
        return;
    m_loading = loading;
    emit loadingChanged();
}

void SearchController::setError(const QString &message)
{
    if (m_errorString == message)
        return;
    m_errorString = message;
    emit errorStringChanged();
}
