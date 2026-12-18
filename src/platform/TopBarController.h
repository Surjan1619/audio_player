#pragma once

#include <QObject>
#include <QPointer>
#include <QRect>
#include <QtQml/qqmlregistration.h>

#include <QWindow>   // полный тип нужен: QWindow* — параметр Q_INVOKABLE-метода

// Помощник для панели-«острова» вверху по центру экрана (TopBar.qml).
//
// Что QML сам сделать не может, а этот класс может:
//   • поставить окно точно по центру сверху, под системной панелью GNOME
//     (берём «доступную» область экрана — без панели GNOME — и её верхний край);
//   • задать маску окна: окно панели больше видимой капсулы (запас под раскрытие и тень),
//     а прозрачные края не должны перехватывать клики — маска говорит системе,
//     какая часть окна «существует» для мыши;
//   • помнить, включена ли панель (QSettings, ключ topbar/enabled).
//
// Wayland и GNOME: на Wayland программа не может выбирать позицию своего окна, а GNOME не
// поддерживает протокол панелей (wlr-layer-shell). Поэтому в сессии GNOME main.cpp запускает
// программу через XWayland (QT_QPA_PLATFORM=xcb), где позиция и «поверх всех» работают.
class TopBarController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Создаётся в main.cpp")

    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)
    // true — окно можно поставить куда нужно (X11/XWayland); на «чистом» Wayland — нет.
    Q_PROPERTY(bool canPlaceWindows READ canPlaceWindows CONSTANT)

public:
    explicit TopBarController(QObject *parent = nullptr);

    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    bool canPlaceWindows() const;

    // QML вызывает один раз, когда окно панели создано: дальше мы сами держим его
    // по центру сверху (и при смене экрана/разрешения).
    Q_INVOKABLE void attach(QWindow *window);
    // Маска в координатах окна. Пустой прямоугольник — снять маску.
    Q_INVOKABLE void setMask(const QRect &rect);

    // Окно свернули сами или его «свернул» GNOME, потому что переключили рабочий стол?
    // В X11 оба случая выглядят одинаково (состояние Iconic), поэтому сравниваем рабочий
    // стол окна (_NET_WM_DESKTOP) с текущим (_NET_CURRENT_DESKTOP). Не X11 — true.
    Q_INVOKABLE bool isOnCurrentWorkspace(QWindow *window) const;

    // Нужно ли запускать программу через XWayland, чтобы панель встала на место.
    // Вызывается в main.cpp ДО создания QApplication (там решается платформа Qt).
    static bool shouldUseXWayland();

signals:
    void enabledChanged();

private:
    void place();

    QPointer<QWindow> m_window;
    bool m_enabled = true;
};
