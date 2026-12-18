#pragma once

#include "ListModels.h"
#include "spotify/Models.h"

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

class SpotifyApi;
class SpotifyAuth;
class PlayerController;
class LibraryController;

// Поиск по Spotify для страницы «Поиск».
//
// QML просто пишет в search.query то, что набрано в поле. Запрос уходит не на каждую букву,
// а через 350 мс после того, как печатать перестали («debounce»): так «Metallica» — это один
// запрос, а не девять. Ответы на устаревшие запросы выбрасываются (счётчик поколений).
//
// Недавние запросы хранятся в настройках (~/.config/audio_player/audio_player.conf).
class SearchController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Создаётся в main.cpp")

    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool hasResults READ hasResults NOTIFY resultsChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)
    Q_PROPERTY(TrackListModel *tracks READ tracks CONSTANT)
    Q_PROPERTY(CardListModel *artists READ artists CONSTANT)
    Q_PROPERTY(CardListModel *albums READ albums CONSTANT)
    Q_PROPERTY(CardListModel *playlists READ playlists CONSTANT)
    Q_PROPERTY(QStringList recentQueries READ recentQueries NOTIFY recentQueriesChanged)

public:
    SearchController(SpotifyApi &api, SpotifyAuth &auth, PlayerController &player,
                     LibraryController &library, QObject *parent = nullptr);

    QString query() const { return m_query; }
    void setQuery(const QString &query);
    bool loading() const { return m_loading; }
    bool hasResults() const;
    QString errorString() const { return m_errorString; }
    TrackListModel *tracks() { return &m_tracks; }
    CardListModel *artists() { return &m_artists; }
    CardListModel *albums() { return &m_albums; }
    CardListModel *playlists() { return &m_playlists; }
    QStringList recentQueries() const { return m_recent; }

    Q_INVOKABLE void searchNow();               // Enter в поле: искать сразу, без ожидания
    Q_INVOKABLE void playTrack(int row);        // играть найденные треки начиная с row
    Q_INVOKABLE void playArtist(int row);       // популярное исполнителя (контекст artist)
    Q_INVOKABLE void playAlbum(int row);
    Q_INVOKABLE void playPlaylist(int row);
    Q_INVOKABLE void openAlbum(int row);        // загрузить треки в library → страница плейлиста
    Q_INVOKABLE void openPlaylist(int row);
    Q_INVOKABLE void removeRecent(const QString &query);
    Q_INVOKABLE void clearRecent();

signals:
    void queryChanged();
    void loadingChanged();
    void resultsChanged();
    void errorStringChanged();
    void recentQueriesChanged();

private:
    void run(int limit);
    void applyResults(const spotify::SearchResults &results);
    void clearResults();
    void rememberQuery();   // добавить текущий запрос в «недавние» (когда им воспользовались)
    void setLoading(bool loading);
    void setError(const QString &message);

    SpotifyApi &m_api;
    SpotifyAuth &m_auth;
    PlayerController &m_player;
    LibraryController &m_library;

    QString m_query;
    QTimer m_debounce;
    int m_generation = 0;
    bool m_loading = false;
    QString m_errorString;

    spotify::SearchResults m_results;   // полные данные — по ним открываем альбомы и плейлисты
    TrackListModel m_tracks;
    CardListModel m_artists;
    CardListModel m_albums;
    CardListModel m_playlists;
    QStringList m_recent;
};
