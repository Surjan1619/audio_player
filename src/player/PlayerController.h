#pragma once

#include "spotify/Models.h"

#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

class SpotifyApi;
class SpotifyAuth;

// «Пульт» плеера — то, что видит UI.
//
// Этап 4 (сейчас): только ЧИТАЕТ состояние — что играет, на каком устройстве, какие устройства есть.
// Этап 5: добавятся команды play/pause/next/… и автоматический опрос раз в секунду.
//
// Данные из SpotifyApi приходят структурами (spotify::PlaybackState), а QML удобнее простые
// свойства — поэтому здесь они «разложены» по отдельным Q_PROPERTY: title, artists, coverUrl…
class PlayerController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Создаётся в main.cpp")

    // Все свойства меняются вместе, поэтому у них один общий сигнал stateChanged.
    Q_PROPERTY(bool hasPlayback READ hasPlayback NOTIFY stateChanged)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY stateChanged)
    Q_PROPERTY(QString title READ title NOTIFY stateChanged)
    Q_PROPERTY(QString artists READ artists NOTIFY stateChanged)
    Q_PROPERTY(QString albumName READ albumName NOTIFY stateChanged)
    Q_PROPERTY(QUrl coverUrl READ coverUrl NOTIFY stateChanged)
    Q_PROPERTY(int progressMs READ progressMs NOTIFY stateChanged)
    Q_PROPERTY(int durationMs READ durationMs NOTIFY stateChanged)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY stateChanged)
    Q_PROPERTY(QStringList deviceNames READ deviceNames NOTIFY devicesChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)

public:
    PlayerController(SpotifyApi &api, SpotifyAuth &auth, QObject *parent = nullptr);

    bool hasPlayback() const { return m_state.has_value(); }
    bool isPlaying() const { return m_state && m_state->isPlaying; }
    QString title() const { return track() ? track()->name : QString(); }
    QString artists() const { return track() ? track()->artistNames() : QString(); }
    QString albumName() const { return track() ? track()->album.name : QString(); }
    QUrl coverUrl() const { return track() ? track()->album.imageUrl : QUrl(); }
    int progressMs() const { return m_state ? m_state->progressMs : 0; }
    int durationMs() const { return track() ? track()->durationMs : 0; }
    QString deviceName() const { return m_state ? m_state->device.name : QString(); }
    QStringList deviceNames() const;
    QString errorString() const { return m_errorString; }

    // Спросить у Spotify текущее состояние и список устройств.
    Q_INVOKABLE void refresh();

signals:
    void stateChanged();
    void devicesChanged();
    void errorStringChanged();

private:
    const spotify::Track *track() const;
    void setError(const QString &message);

    SpotifyApi &m_api;
    SpotifyAuth &m_auth;
    std::optional<spotify::PlaybackState> m_state;   // пусто = ничего не играет
    QList<spotify::Device> m_devices;
    QString m_errorString;
};
