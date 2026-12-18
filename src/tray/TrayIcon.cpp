#include "TrayIcon.h"

#include <QAction>
#include <QMenu>
#include <QSignalBlocker>
#include <QPainter>
#include <QPixmap>

TrayIcon::TrayIcon(QObject *parent)
    : QSystemTrayIcon(parent)
    , m_menu(new QMenu)   // у QMenu нет родителя-виджета, поэтому удаляем сами в деструкторе
{
    setIcon(makeIcon());
    setToolTip("Audio Player");

    // Меню по правому клику. Сверху — что играет и кнопки управления (видны, когда есть трек).
    m_nowPlayingAction = m_menu->addAction(QString());
    m_nowPlayingAction->setEnabled(false);   // просто надпись, нажимать нечего
    m_previousAction = m_menu->addAction("⏮  Предыдущий", this, &TrayIcon::previousRequested);
    m_playPauseAction = m_menu->addAction("▶  Играть", this, &TrayIcon::playPauseRequested);
    m_nextAction = m_menu->addAction("⏭  Следующий", this, &TrayIcon::nextRequested);
    m_controlsSeparator = m_menu->addSeparator();
    setNowPlaying({}, {}, false);

    m_menu->addAction("Показать / спрятать окно", this, &TrayIcon::toggleWindowRequested);
    // Пункт с галочкой: включить/выключить панель вверху экрана.
    m_topBarAction = m_menu->addAction("Панель вверху экрана");
    m_topBarAction->setCheckable(true);
    connect(m_topBarAction, &QAction::toggled, this, &TrayIcon::topBarToggled);
    m_menu->addSeparator();
    m_menu->addAction("Выйти", this, &TrayIcon::quitRequested);
    setContextMenu(m_menu);

    // Левый клик по иконке. Внимание: в GNOME через AppIndicator левый клик
    // обычно тоже открывает меню, и сигнал activated может не прийти — это нормально.
    connect(this, &QSystemTrayIcon::activated, this, &TrayIcon::onActivated);
}

TrayIcon::~TrayIcon()
{
    delete m_menu;
}

void TrayIcon::setTopBarChecked(bool checked)
{
    const QSignalBlocker blocker(m_topBarAction);   // не отправлять topBarToggled в ответ
    m_topBarAction->setChecked(checked);
}

void TrayIcon::setNowPlaying(const QString &title, const QString &artists, bool isPlaying)
{
    const bool hasTrack = !title.isEmpty();
    for (QAction *a : { m_nowPlayingAction, m_previousAction, m_playPauseAction, m_nextAction,
                        m_controlsSeparator })
        a->setVisible(hasTrack);

    if (!hasTrack) {
        setToolTip("Audio Player");
        return;
    }
    const QString line = artists.isEmpty() ? title : title + QStringLiteral(" — ") + artists;
    // Длинные названия в меню обрезаем, чтобы меню не растягивалось на пол-экрана.
    m_nowPlayingAction->setText(line.size() > 60 ? line.left(57) + QStringLiteral("…") : line);
    m_playPauseAction->setText(isPlaying ? "⏸  Пауза" : "▶  Играть");
    setToolTip((isPlaying ? QStringLiteral("▶ ") : QStringLiteral("⏸ ")) + line);
}

void TrayIcon::onActivated(QSystemTrayIcon::ActivationReason reason)
{
    if (reason == QSystemTrayIcon::Trigger)
        emit toggleWindowRequested();
}

// Рисуем иконку кодом, чтобы на первом этапе не зависеть от файлов и SVG-плагина.
// Позже заменим на нормальную иконку из resources/icons/.
QIcon TrayIcon::makeIcon()
{
    QPixmap pix(64, 64);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#8f72ff"));          // фиолетовый круг — цвет акцента из Theme.qml
    p.drawEllipse(4, 4, 56, 56);

    p.setBrush(QColor("#ffffff"));          // белый треугольник «play»
    const QPointF play[] = { {26, 18}, {26, 46}, {48, 32} };
    p.drawPolygon(play, 3);

    return QIcon(pix);
}
