#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

class PlayerController;
class QDBusServiceWatcher;

// MPRIS — стандарт Linux «как плееру рассказать о себе рабочему столу» через D-Bus.
// Благодаря ему GNOME показывает плеер в меню часов (обложка, название, ⏮ ⏯ ⏭),
// а медиаклавиши клавиатуры и наушников управляют музыкой.
//
// Устройство: на шине сессии регистрируется имя org.mpris.MediaPlayer2.audio_player и объект
// /org/mpris/MediaPlayer2 с двумя интерфейсами — их реализуют «адаптеры» ниже. Адаптер в Qt —
// это объект-прослойка: его Q_PROPERTY и public slots становятся свойствами и методами D-Bus.
//
// Официальный Spotify регистрирует свой MPRIS. Если он работает — наш не нужен (иначе в меню
// было бы два одинаковых плеера), поэтому мы следим за его именем на шине и включаемся,
// только когда его нет (например, музыка играет на телефоне, а Spotify в фоне не запущен).
class MprisService : public QObject
{
    Q_OBJECT

public:
    explicit MprisService(PlayerController &player, QObject *parent = nullptr);
    ~MprisService() override;

    PlayerController &player() { return m_player; }

    // Для адаптеров: текущие значения в формате MPRIS.
    QString playbackStatus() const;
    QVariantMap metadata() const;
    qlonglong positionUs() const;
    double volume() const;
    QDBusObjectPath trackId() const;
    QString loopStatus() const;   // "None", "Track", "Playlist"

signals:
    void raiseRequested();
    void quitRequested();
    void seeked(qlonglong positionUs);   // → сигнал D-Bus Seeked

private:
    void updateRegistration();
    void registerOnBus();
    void unregisterFromBus();
    void notifyChanged();   // разослать PropertiesChanged (только изменившиеся свойства)

    PlayerController &m_player;
    QDBusServiceWatcher *m_officialWatcher = nullptr;
    bool m_registered = false;
    QVariantMap m_lastSent;   // что мы сообщили в прошлый раз — чтобы слать только разницу
};

// Интерфейс org.mpris.MediaPlayer2 — «приложение в целом».
class MprisRootAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ canQuit)
    Q_PROPERTY(bool CanRaise READ canRaise)
    Q_PROPERTY(bool HasTrackList READ hasTrackList)
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QStringList SupportedUriSchemes READ supportedUriSchemes)
    Q_PROPERTY(QStringList SupportedMimeTypes READ supportedMimeTypes)

public:
    explicit MprisRootAdaptor(MprisService *service);

    bool canQuit() const { return true; }
    bool canRaise() const { return true; }
    bool hasTrackList() const { return false; }
    QString identity() const { return QStringLiteral("Audio Player"); }
    QStringList supportedUriSchemes() const { return {}; }
    QStringList supportedMimeTypes() const { return {}; }

public slots:
    void Raise();
    void Quit();

private:
    MprisService *m_service;
};

// Интерфейс org.mpris.MediaPlayer2.Player — «что играет и кнопки».
// Время в MPRIS — в микросекундах (у Spotify — в миллисекундах, отсюда * 1000).
class MprisPlayerAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
    Q_PROPERTY(double Rate READ rate WRITE setRate)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(double Volume READ volume WRITE setVolume)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(bool Shuffle READ shuffle WRITE setShuffle)
    Q_PROPERTY(QString LoopStatus READ loopStatus WRITE setLoopStatus)
    Q_PROPERTY(double MinimumRate READ rate)
    Q_PROPERTY(double MaximumRate READ rate)
    Q_PROPERTY(bool CanGoNext READ canControl)
    Q_PROPERTY(bool CanGoPrevious READ canControl)
    Q_PROPERTY(bool CanPlay READ canControl)
    Q_PROPERTY(bool CanPause READ canControl)
    Q_PROPERTY(bool CanSeek READ canControl)
    Q_PROPERTY(bool CanControl READ canControl)

public:
    explicit MprisPlayerAdaptor(MprisService *service);

    QString playbackStatus() const { return m_service->playbackStatus(); }
    double rate() const { return 1.0; }
    void setRate(double) {}   // скорость воспроизведения Spotify менять не умеет
    QVariantMap metadata() const { return m_service->metadata(); }
    double volume() const { return m_service->volume(); }
    void setVolume(double value);
    qlonglong position() const { return m_service->positionUs(); }
    bool canControl() const { return true; }
    bool shuffle() const;
    void setShuffle(bool on);
    QString loopStatus() const { return m_service->loopStatus(); }
    void setLoopStatus(const QString &status);

public slots:
    void Next();
    void Previous();
    void Pause();
    void PlayPause();
    void Stop();
    void Play();
    void Seek(qlonglong offsetUs);
    void SetPosition(const QDBusObjectPath &trackId, qlonglong positionUs);
    void OpenUri(const QString &) {}   // открывать ссылки пока не умеем

signals:
    void Seeked(qlonglong positionUs);

private:
    MprisService *m_service;
};
