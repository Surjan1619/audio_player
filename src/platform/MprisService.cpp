#include "MprisService.h"

#include "player/PlayerController.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QDebug>
#include <QRegularExpression>

namespace {
const QString kServiceName = QStringLiteral("org.mpris.MediaPlayer2.surplay");
const QString kOfficialSpotify = QStringLiteral("org.mpris.MediaPlayer2.spotify");
const QString kObjectPath = QStringLiteral("/org/mpris/MediaPlayer2");
const QString kPlayerInterface = QStringLiteral("org.mpris.MediaPlayer2.Player");
}

// ---------------- MprisService ----------------

MprisService::MprisService(PlayerController &player, QObject *parent)
    : QObject(parent)
    , m_player(player)
{
    // The adaptors are children of this object: Qt exports them when the object is registered on the bus.
    new MprisRootAdaptor(this);
    new MprisPlayerAdaptor(this);

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qWarning() << "MPRIS: no D-Bus session bus, the GNOME widget and media keys will not work";
        return;
    }

    // Watch the official Spotify's MPRIS: it appears → we step aside, it disappears → we register.
    m_officialWatcher = new QDBusServiceWatcher(kOfficialSpotify, bus,
                                                QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(m_officialWatcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            &MprisService::updateRegistration);

    bus.connect(kOfficialSpotify, kObjectPath, QStringLiteral("org.freedesktop.DBus.Properties"),
                QStringLiteral("PropertiesChanged"), this, SIGNAL(officialChanged()));

    connect(&m_player, &PlayerController::stateChanged, this, &MprisService::notifyChanged);
    updateRegistration();
}

MprisService::~MprisService()
{
    // The program is closing: unregister quietly (the bus would do it anyway).
    if (m_registered) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.unregisterService(kServiceName);
        bus.unregisterObject(kObjectPath);
    }
}

void MprisService::updateRegistration()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    const bool officialRunning = bus.interface()->isServiceRegistered(kOfficialSpotify);
    if (officialRunning)
        unregisterFromBus();
    else
        registerOnBus();
}

void MprisService::registerOnBus()
{
    if (m_registered)
        return;
    QDBusConnection bus = QDBusConnection::sessionBus();
    // Object first, then the name: as soon as the name appears, GNOME asks for the properties.
    if (!bus.registerObject(kObjectPath, this)) {
        qWarning() << "MPRIS: could not register the object" << kObjectPath;
        return;
    }
    if (!bus.registerService(kServiceName)) {
        qWarning() << "MPRIS: name" << kServiceName << "is taken (another copy running?)";
        bus.unregisterObject(kObjectPath);
        return;
    }
    m_registered = true;
    m_lastSent.clear();
    qInfo() << "MPRIS enabled: the player shows in the GNOME menu, media keys work";
}

void MprisService::unregisterFromBus()
{
    if (!m_registered)
        return;
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.unregisterService(kServiceName);
    bus.unregisterObject(kObjectPath);
    m_registered = false;
    qInfo() << "MPRIS disabled: the official Spotify controls the player in the GNOME menu";
}

void MprisService::notifyChanged()
{
    if (!m_registered)
        return;

    // Properties GNOME learns about from the PropertiesChanged signal.
    // Position is not included: by the spec it is not announced; it is read when needed.
    const QVariantMap current{
        { QStringLiteral("PlaybackStatus"), playbackStatus() },
        { QStringLiteral("Metadata"), metadata() },
        { QStringLiteral("Volume"), volume() },
        { QStringLiteral("Shuffle"), m_player.shuffle() },
        { QStringLiteral("LoopStatus"), loopStatus() },
    };
    QVariantMap changed;
    for (auto it = current.cbegin(); it != current.cend(); ++it) {
        if (m_lastSent.value(it.key()) != it.value())
            changed.insert(it.key(), it.value());
    }
    if (changed.isEmpty())
        return;
    m_lastSent = current;

    QDBusMessage signal = QDBusMessage::createSignal(
        kObjectPath, QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("PropertiesChanged"));
    signal << kPlayerInterface << changed << QStringList();
    QDBusConnection::sessionBus().send(signal);
}

QString MprisService::playbackStatus() const
{
    if (!m_player.hasPlayback())
        return QStringLiteral("Stopped");
    return m_player.isPlaying() ? QStringLiteral("Playing") : QStringLiteral("Paused");
}

QDBusObjectPath MprisService::trackId() const
{
    // trackid is a D-Bus path: only letters, digits and "_". A Spotify id (base62) fits as is,
    // but strip anything extra just in case.
    QString id = m_player.trackUri().section(QLatin1Char(':'), -1);
    id.remove(QRegularExpression(QStringLiteral("[^A-Za-z0-9_]")));
    if (id.isEmpty())
        return QDBusObjectPath(QStringLiteral("/org/mpris/MediaPlayer2/TrackList/NoTrack"));
    return QDBusObjectPath(QStringLiteral("/org/mpris/MediaPlayer2/track/") + id);
}

QVariantMap MprisService::metadata() const
{
    if (m_player.title().isEmpty())
        return {};
    QVariantMap map{
        { QStringLiteral("mpris:trackid"), QVariant::fromValue(trackId()) },
        { QStringLiteral("mpris:length"), qlonglong(m_player.durationMs()) * 1000 },
        { QStringLiteral("xesam:title"), m_player.title() },
        // MPRIS wants artists as a list of strings, while we have "A, B".
        { QStringLiteral("xesam:artist"), m_player.artists().split(QStringLiteral(", ")) },
        { QStringLiteral("xesam:album"), m_player.albumName() },
    };
    if (m_player.coverUrl().isValid())
        map.insert(QStringLiteral("mpris:artUrl"), m_player.coverUrl().toString());
    return map;
}

qlonglong MprisService::positionUs() const
{
    return qlonglong(m_player.progressMs()) * 1000;
}

QString MprisService::loopStatus() const
{
    const QString mode = m_player.repeatMode();
    return mode == QLatin1String("track")     ? QStringLiteral("Track")
           : mode == QLatin1String("context") ? QStringLiteral("Playlist")
                                              : QStringLiteral("None");
}

double MprisService::volume() const
{
    const int v = m_player.volume();
    return v < 0 ? 1.0 : v / 100.0;
}

// ---------------- Adaptors ----------------

MprisRootAdaptor::MprisRootAdaptor(MprisService *service)
    : QDBusAbstractAdaptor(service)
    , m_service(service)
{
}

void MprisRootAdaptor::Raise() { emit m_service->raiseRequested(); }
void MprisRootAdaptor::Quit() { emit m_service->quitRequested(); }

MprisPlayerAdaptor::MprisPlayerAdaptor(MprisService *service)
    : QDBusAbstractAdaptor(service)
    , m_service(service)
{
    connect(service, &MprisService::seeked, this, &MprisPlayerAdaptor::Seeked);
}

void MprisPlayerAdaptor::setVolume(double value)
{
    m_service->player().setVolume(qRound(qBound(0.0, value, 1.0) * 100));
}

bool MprisPlayerAdaptor::shuffle() const { return m_service->player().shuffle(); }
void MprisPlayerAdaptor::setShuffle(bool on) { m_service->player().setShuffle(on); }

void MprisPlayerAdaptor::setLoopStatus(const QString &status)
{
    m_service->player().setRepeatMode(status == QLatin1String("Track")      ? QStringLiteral("track")
                                      : status == QLatin1String("Playlist") ? QStringLiteral("context")
                                                                            : QStringLiteral("off"));
}

void MprisPlayerAdaptor::Next() { m_service->player().next(); }
void MprisPlayerAdaptor::Previous() { m_service->player().previous(); }
void MprisPlayerAdaptor::Pause() { m_service->player().pause(); }
void MprisPlayerAdaptor::PlayPause() { m_service->player().togglePlay(); }
void MprisPlayerAdaptor::Stop() { m_service->player().pause(); }   // "stop" for Spotify is a pause
void MprisPlayerAdaptor::Play() { m_service->player().play(); }

void MprisPlayerAdaptor::Seek(qlonglong offsetUs)
{
    PlayerController &p = m_service->player();
    const qlonglong target = qMax<qlonglong>(0, p.progressMs() + offsetUs / 1000);
    if (p.durationMs() > 0 && target >= p.durationMs()) {
        p.next();   // required by the spec: seeking past the end of the track = next track
        return;
    }
    p.seek(int(target));
    emit m_service->seeked(target * 1000);
}

void MprisPlayerAdaptor::SetPosition(const QDBusObjectPath &trackId, qlonglong positionUs)
{
    // The spec: if trackId is not the current track, the command is stale; ignore it.
    if (trackId != m_service->trackId() || positionUs < 0)
        return;
    m_service->player().seek(int(positionUs / 1000));
    emit m_service->seeked(positionUs);
}
