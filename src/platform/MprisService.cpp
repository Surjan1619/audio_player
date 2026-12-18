#include "MprisService.h"

#include "player/PlayerController.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QDebug>
#include <QRegularExpression>

namespace {
const QString kServiceName = QStringLiteral("org.mpris.MediaPlayer2.audio_player");
const QString kOfficialSpotify = QStringLiteral("org.mpris.MediaPlayer2.spotify");
const QString kObjectPath = QStringLiteral("/org/mpris/MediaPlayer2");
const QString kPlayerInterface = QStringLiteral("org.mpris.MediaPlayer2.Player");
}

// ---------------- MprisService ----------------

MprisService::MprisService(PlayerController &player, QObject *parent)
    : QObject(parent)
    , m_player(player)
{
    // Адаптеры — дети этого объекта: при регистрации объекта на шине Qt экспортирует их.
    new MprisRootAdaptor(this);
    new MprisPlayerAdaptor(this);

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qWarning() << "MPRIS: нет шины сессии D-Bus — виджет GNOME и медиаклавиши не будут работать";
        return;
    }

    // Следим за MPRIS официального Spotify: появился → мы уходим, пропал → регистрируемся.
    m_officialWatcher = new QDBusServiceWatcher(kOfficialSpotify, bus,
                                                QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(m_officialWatcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            &MprisService::updateRegistration);

    connect(&m_player, &PlayerController::stateChanged, this, &MprisService::notifyChanged);
    updateRegistration();
}

MprisService::~MprisService()
{
    // Программа закрывается: снимаем регистрацию молча (шина сделала бы это и сама).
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
    // Сначала объект, потом имя: как только имя появится, GNOME сразу спросит свойства.
    if (!bus.registerObject(kObjectPath, this)) {
        qWarning() << "MPRIS: не удалось зарегистрировать объект" << kObjectPath;
        return;
    }
    if (!bus.registerService(kServiceName)) {
        qWarning() << "MPRIS: имя" << kServiceName << "занято (запущена ещё одна копия?)";
        bus.unregisterObject(kObjectPath);
        return;
    }
    m_registered = true;
    m_lastSent.clear();
    qInfo() << "MPRIS включён: плеер виден в меню GNOME, медиаклавиши работают";
}

void MprisService::unregisterFromBus()
{
    if (!m_registered)
        return;
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.unregisterService(kServiceName);
    bus.unregisterObject(kObjectPath);
    m_registered = false;
    qInfo() << "MPRIS выключен: плеером в меню GNOME управляет официальный Spotify";
}

void MprisService::notifyChanged()
{
    if (!m_registered)
        return;

    // Свойства, о которых GNOME узнаёт из сигнала PropertiesChanged.
    // Position сюда не входит: по стандарту о нём не сообщают — его читают, когда нужно.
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
    // trackid — путь D-Bus: только буквы, цифры и «_». id Spotify (base62) подходит как есть,
    // но на всякий случай убираем всё лишнее.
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
        // Исполнителей MPRIS хочет списком строк, а у нас — «A, B».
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

// ---------------- Адаптеры ----------------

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
void MprisPlayerAdaptor::Stop() { m_service->player().pause(); }   // «стоп» у Spotify — это пауза
void MprisPlayerAdaptor::Play() { m_service->player().play(); }

void MprisPlayerAdaptor::Seek(qlonglong offsetUs)
{
    PlayerController &p = m_service->player();
    const qlonglong target = qMax<qlonglong>(0, p.progressMs() + offsetUs / 1000);
    if (p.durationMs() > 0 && target >= p.durationMs()) {
        p.next();   // так требует стандарт: перемотка за конец трека = следующий трек
        return;
    }
    p.seek(int(target));
    emit m_service->seeked(target * 1000);
}

void MprisPlayerAdaptor::SetPosition(const QDBusObjectPath &trackId, qlonglong positionUs)
{
    // Стандарт: если trackId не текущий трек — команда устарела, игнорируем.
    if (trackId != m_service->trackId() || positionUs < 0)
        return;
    m_service->player().seek(int(positionUs / 1000));
    emit m_service->seeked(positionUs);
}
