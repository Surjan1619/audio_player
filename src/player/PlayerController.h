#pragma once

#include "spotify/Models.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

#include <functional>
#include <QtQml/qqmlregistration.h>

class SpotifyApi;
class SpotifyAuth;
namespace spotify { struct ApiError; }   // объявлена в SpotifyApi.h; здесь хватает «предварительного» объявления

// «Пульт» плеера — то, с чем работает UI (главное окно, позже — верхняя панель и трей).
//
// Что делает:
//   • раз в несколько секунд спрашивает у Spotify, что играет (Web API сам событий не присылает);
//   • между опросами сам «двигает» прогресс трека, чтобы полоска шла плавно;
//   • выполняет команды: play/pause, next/previous, перемотка, громкость, смена устройства.
//
// Команды «оптимистичные»: интерфейс меняется сразу (например, ⏸ → ▶), а через полсекунды
// мы перепроверяем настоящее состояние у Spotify. Так кнопки ощущаются мгновенными.
class PlayerController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Создаётся в main.cpp")

    // Свойства трека и устройства меняются вместе → общий сигнал stateChanged.
    Q_PROPERTY(bool hasPlayback READ hasPlayback NOTIFY stateChanged)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY stateChanged)
    Q_PROPERTY(QString title READ title NOTIFY stateChanged)
    Q_PROPERTY(QString trackUri READ trackUri NOTIFY stateChanged)   // чтобы подсветить трек в списке
    Q_PROPERTY(QString artists READ artists NOTIFY stateChanged)
    Q_PROPERTY(QString albumName READ albumName NOTIFY stateChanged)
    Q_PROPERTY(QUrl coverUrl READ coverUrl NOTIFY stateChanged)
    Q_PROPERTY(int durationMs READ durationMs NOTIFY stateChanged)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY stateChanged)
    Q_PROPERTY(int volume READ volume NOTIFY stateChanged)
    Q_PROPERTY(bool shuffle READ shuffle NOTIFY stateChanged)
    Q_PROPERTY(QString repeatMode READ repeatMode NOTIFY stateChanged)   // "off", "context", "track"   // -1 = устройство не даёт менять громкость
    // Прогресс меняется несколько раз в секунду — отдельный сигнал, чтобы не перерисовывать всё.
    Q_PROPERTY(int progressMs READ progressMs NOTIFY progressChanged)
    // Список устройств для QML: [{id, name, type, isActive}, …]
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)
    // true — команда (▶, играть плейлист) ждёт, пока появится устройство (Spotify в фоне запускается)
    Q_PROPERTY(bool waitingForDevice READ waitingForDevice NOTIFY waitingForDeviceChanged)

public:
    PlayerController(SpotifyApi &api, SpotifyAuth &auth, QObject *parent = nullptr);

    bool hasPlayback() const { return m_state.has_value(); }
    bool isPlaying() const { return m_state && m_state->isPlaying; }
    QString title() const { return track() ? track()->name : QString(); }
    QString trackUri() const { return track() ? track()->uri : QString(); }
    QString artists() const { return track() ? track()->artistNames() : QString(); }
    QString albumName() const { return track() ? track()->album.name : QString(); }
    QUrl coverUrl() const { return track() ? track()->album.imageUrl : QUrl(); }
    int durationMs() const { return track() ? track()->durationMs : 0; }
    QString deviceName() const { return m_state ? m_state->device.name : QString(); }
    // -1, если громкость неизвестна или устройство не разрешает её менять (supports_volume: false)
    int volume() const
    {
        return (m_state && m_state->device.supportsVolume) ? m_state->device.volumePercent : -1;
    }
    bool shuffle() const { return m_state && m_state->shuffle; }
    QString repeatMode() const
    {
        return (m_state && !m_state->repeat.isEmpty()) ? m_state->repeat : QStringLiteral("off");
    }
    int progressMs() const;
    QVariantList devices() const;
    QString errorString() const { return m_errorString; }
    bool waitingForDevice() const { return bool(m_pendingCommand); }

    // Спросить у Spotify текущее состояние и список устройств.
    Q_INVOKABLE void refresh();

    // «Своё» устройство — librespot на этом компьютере. Когда оно появится в списке, а нигде
    // ничего не играет, воспроизведение переносится на него (без автозапуска музыки).
    // Если что-то уже играет на телефоне — не перехватываем: пользователь переключит сам.
    void setPreferredDeviceName(const QString &name);

    // Команды
    Q_INVOKABLE void togglePlay();
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void seek(int positionMs);
    Q_INVOKABLE void setVolume(int percent);
    Q_INVOKABLE void transferTo(const QString &deviceId);
    Q_INVOKABLE void setShuffle(bool on);
    Q_INVOKABLE void toggleShuffle() { setShuffle(!shuffle()); }
    Q_INVOKABLE void setRepeatMode(const QString &mode);
    // Повтор по кругу, как в Spotify: выкл → плейлист → трек → выкл.
    Q_INVOKABLE void cycleRepeat();
    Q_INVOKABLE void seekBy(int deltaMs);   // перемотка относительно текущего места (←/→)
    Q_INVOKABLE void changeVolumeBy(int delta);
    // Играть плейлист (contextUri = "spotify:playlist:…") с трека trackUri.
    Q_INVOKABLE void playContext(const QString &contextUri, const QString &trackUri);
    // Играть список треков с позиции index (для «Любимых треков»).
    Q_INVOKABLE void playTracks(const QStringList &uris, int index);

signals:
    void stateChanged();
    void progressChanged();
    void devicesChanged();
    void errorStringChanged();
    void waitingForDeviceChanged();
    void trackChanged();   // сменился трек (по id) — пригодится для анимации обложки и уведомлений

private:
    const spotify::Track *track() const;
    void applyState(const std::optional<spotify::PlaybackState> &state);
    void refreshSoon();   // перепроверить состояние вскоре после команды
    void onCommandFinished(const spotify::ApiError &error);   // общий обработчик ответа на команду
    void setError(const QString &message);
    void onLoginStateChanged();
    void maybeTransferToPreferred();
    QString preferredDeviceId() const;   // id «своего» устройства, если оно сейчас в списке
    // На какое устройство отправить новую музыку: пусто = на активное; иначе «своё» или первое.
    // false — устройств нет вообще (ошибка уже показана).
    bool pickTargetDevice(QString *deviceId);
    // Устройств ещё нет, но «своё» скоро появится (Spotify в фоне запускается)?
    // Тогда запоминаем команду и выполняем её, как только устройство появится в списке.
    bool deferUntilDevice(std::function<void()> command);
    void setPendingCommand(std::function<void()> command);

    SpotifyApi &m_api;
    SpotifyAuth &m_auth;

    std::optional<spotify::PlaybackState> m_state;   // пусто = ничего не играет
    QList<spotify::Device> m_devices;
    QString m_errorString;
    QString m_preferredDeviceName;
    bool m_autoTransferDone = false;   // переносим автоматически только один раз за сессию

    // Прогресс: m_state->progressMs — значение на момент последнего ответа Spotify,
    // m_progressClock — сколько времени прошло с тех пор. Текущая позиция = их сумма (если играет).
    QElapsedTimer m_progressClock;

    QTimer m_pollTimer;       // опрос Spotify
    QTimer m_progressTimer;   // перерисовка прогресса
    QTimer m_refreshSoonTimer;
    QTimer m_followUpTimer;   // повторная перепроверка через секунду после команды

    // Отложенная команда (см. deferUntilDevice) и сколько её ждать, прежде чем сдаться.
    std::function<void()> m_pendingCommand;
    QTimer m_pendingTimeout;
};
