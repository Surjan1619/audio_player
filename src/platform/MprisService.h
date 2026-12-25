#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

class PlayerController;
class QDBusServiceWatcher;

// MPRIS is the Linux standard for "how a player tells the desktop about itself" over D-Bus.
// Thanks to it GNOME shows the player in the clock menu (cover, title, ⏮ ⏯ ⏭),
// and keyboard and headset media keys control the music.
//
// Layout: the name org.mpris.MediaPlayer2.surplay and the object /org/mpris/MediaPlayer2
// are registered on the session bus, with two interfaces implemented by the "adaptors" below. An adaptor in Qt
// is a shim object: its Q_PROPERTY and public slots become D-Bus properties and methods.
//
// The official Spotify registers its own MPRIS. If it is running, ours is not needed (otherwise the menu
// would show two identical players), so we watch its name on the bus and turn on
// only when it is absent (e.g. music plays on the phone and Spotify is not running here).
// While it runs, it tells the whole desktop about every change, so we listen and refresh right
// away (officialChanged) instead of polling more often.
class MprisService : public QObject
{
    Q_OBJECT

public:
    explicit MprisService(PlayerController &player, QObject *parent = nullptr);
    ~MprisService() override;

    PlayerController &player() { return m_player; }

    // For the adaptors: current values in MPRIS format.
    QString playbackStatus() const;
    QVariantMap metadata() const;
    qlonglong positionUs() const;
    double volume() const;
    QDBusObjectPath trackId() const;
    QString loopStatus() const;   // "None", "Track", "Playlist"

signals:
    void raiseRequested();
    void quitRequested();
    void officialChanged();   // the Spotify app on this computer: another track, pause, volume…
    void seeked(qlonglong positionUs);   // → the D-Bus Seeked signal

private:
    void updateRegistration();
    void registerOnBus();
    void unregisterFromBus();
    void notifyChanged();   // send PropertiesChanged (only the properties that changed)

    PlayerController &m_player;
    QDBusServiceWatcher *m_officialWatcher = nullptr;
    bool m_registered = false;
    QVariantMap m_lastSent;   // what we reported last time, to send only the difference
};

// The org.mpris.MediaPlayer2 interface: "the application as a whole".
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
    QString identity() const { return QStringLiteral("Surplay"); }
    QStringList supportedUriSchemes() const { return {}; }
    QStringList supportedMimeTypes() const { return {}; }

public slots:
    void Raise();
    void Quit();

private:
    MprisService *m_service;
};

// The org.mpris.MediaPlayer2.Player interface: "what is playing and the buttons".
// Time in MPRIS is in microseconds (Spotify uses milliseconds, hence * 1000).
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
    void setRate(double) {}   // Spotify cannot change playback speed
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
    void OpenUri(const QString &) {}   // opening links is not supported yet

signals:
    void Seeked(qlonglong positionUs);

private:
    MprisService *m_service;
};
