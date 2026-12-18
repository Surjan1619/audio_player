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

// Spotify search for the "Search" page.
//
// QML just writes what is typed in the field into search.query. A request is not sent on every letter,
// but 350 ms after typing stops ("debounce"): so "Metallica" is one
// request, not nine. Answers to stale queries are discarded (a generation counter).
//
// Recent queries are stored in the settings (~/.config/audio_player/audio_player.conf).
class SearchController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")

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

    Q_INVOKABLE void searchNow();               // Enter in the field: search right away, no delay
    Q_INVOKABLE void playTrack(int row);        // play the found tracks starting at row
    Q_INVOKABLE void playArtist(int row);       // the artist's top tracks (artist context)
    Q_INVOKABLE void playAlbum(int row);
    Q_INVOKABLE void playPlaylist(int row);
    Q_INVOKABLE void openAlbum(int row);        // load the tracks into library → playlist page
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
    void rememberQuery();   // add the current query to "recent" (when it was used)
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

    spotify::SearchResults m_results;   // full data: used to open albums and playlists
    TrackListModel m_tracks;
    CardListModel m_artists;
    CardListModel m_albums;
    CardListModel m_playlists;
    QStringList m_recent;
};
