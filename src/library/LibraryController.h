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

// «Библиотека» для UI: ваши плейлисты, «Любимые треки» и треки открытого плейлиста.
//
// QML только показывает модели и вызывает методы:
//   library.openPlaylist(row)  → загрузить треки плейлиста в library.tracks
//   library.playRow(row)       → играть открытый плейлист с этого трека
//
// Загрузка постраничная: первая страница показывается сразу, остальные дозагружаются
// следом (до разумного предела), строки появляются в списке по мере прихода.
class LibraryController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Создаётся в main.cpp")

    Q_PROPERTY(PlaylistListModel *playlists READ playlists CONSTANT)
    Q_PROPERTY(TrackListModel *tracks READ tracks CONSTANT)
    Q_PROPERTY(bool loadingPlaylists READ loadingPlaylists NOTIFY loadingChanged)
    Q_PROPERTY(bool loadingTracks READ loadingTracks NOTIFY loadingChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)

    // Открытый сейчас список треков (плейлист или «Любимые треки»)
    Q_PROPERTY(bool hasCurrent READ hasCurrent NOTIFY currentChanged)
    Q_PROPERTY(bool currentIsLiked READ currentIsLiked NOTIFY currentChanged)
    // Что открыто: "playlist", "liked" или "album" — для подписи в шапке.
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

    Q_INVOKABLE void refresh();               // перечитать список плейлистов
    Q_INVOKABLE void openPlaylist(int row);   // строка из модели playlists
    Q_INVOKABLE void openLikedSongs();
    Q_INVOKABLE void playRow(int row);        // играть открытый список с трека row

    // Открыть плейлист или альбом, найденный поиском (их нет в модели playlists).
    void openPlaylistItem(const spotify::Playlist &playlist);
    void openAlbum(const spotify::Album &album);

signals:
    void loadingChanged();
    void errorStringChanged();
    void currentChanged();

private:
    void loadPlaylistPage(const QString &nextUrl, int generation, int pagesLeft);
    void loadTrackPage(const QString &nextUrl, int generation, int pagesLeft);
    void startTracks();   // общая подготовка перед загрузкой нового списка треков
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

    // «Поколение» загрузки: если пользователь открыл другой плейлист, пока грузился прежний,
    // ответы для старого (с устаревшим номером) просто выбрасываются.
    int m_playlistsGeneration = 0;
    int m_tracksGeneration = 0;

    // Откуда треки открытого списка.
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
