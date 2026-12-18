# Архитектура

Коротко: **C++ отвечает за данные и сеть, QML — за то, как это выглядит.**
UI ничего не знает про HTTP, а сетевой код ничего не знает про кнопки.

## Почему QML, а не Qt Widgets + QPropertyAnimation

| | Qt Widgets + QPropertyAnimation | **Qt Quick (QML)** ← выбрано |
|---|---|---|
| Анимации | вручную, каждая — объект в C++ | встроены в язык: `Behavior on x { NumberAnimation {} }` |
| Рисование | CPU (QPainter) | GPU (scene graph), 60 fps без усилий |
| Свой дизайн | стили QSS ограничены | любой вид: тени, размытие, градиенты |
| Логика | C++ | всё равно C++ (QML — только «внешний вид») |

Нам нужен «красивый собственный дизайн с плавными анимациями» — ровно то, для чего сделан QML.
Логику пишем на C++, в QML только раскладка и анимации. `QApplication` (из Widgets) всё же
используем — ради `QSystemTrayIcon` и меню трея.

## Модули

```
audio_player/
├── CMakeLists.txt
├── src/
│   ├── main.cpp                 точка входа: приложение, трей, QML-движок   (этап 1)
│   ├── tray/TrayIcon            иконка в трее и её меню                     (этап 1, 7)
│   ├── core/Settings            настройки (QSettings), client_id            (этап 2)
│   ├── core/TokenStore          токены в системном keyring (QtKeychain)     (этап 2)
│   ├── spotify/SpotifyAuth      OAuth 2.0 + PKCE, обновление токена         (этап 3)
│   ├── spotify/SpotifyApi       HTTP-запросы к api.spotify.com              (этап 4)
│   ├── spotify/Models           struct Track, Album, Device, PlaybackState  (этап 4)
│   ├── player/PlayerController  play/pause/next, опрос состояния            (этап 5)
│   ├── player/LibrespotProcess  запуск librespot как Connect-девайса        (этап 5)
│   ├── player/SpotifyClientProcess  официальный Spotify в фоне (запасной)  (этап 5)
│   ├── library/ListModels       QAbstractListModel: плейлисты, треки        (этап 6)
│   ├── library/LibraryController  плейлисты, «Любимые», альбомы; «играть с трека» (этап 6)
│   ├── library/SearchController   поиск: debounce, недавние запросы         (этап 9)
│   ├── core/CachingNetworkFactory  дисковый кэш обложек для QML            (этап 6)
│   ├── core/CoverColor          «главный цвет» обложки для фона и свечения  (этап 8)
│   ├── core/SingleInstance      одна копия программы (QLocalServer)        (этап 7)
│   ├── core/UnixSignals         Ctrl+C / SIGTERM → штатный выход           (этап 7)
│   ├── platform/TopBarController  место панели вверху, маска окна         (этап 7)
│   └── platform/MprisService    MPRIS: меню GNOME и медиаклавиши (D-Bus)   (этап 7)
└── qml/
    ├── Main.qml                 окно: вход ↔ интерфейс, навигация, всплывающие ошибки
    ├── Theme.qml                синглтон: цвета, шрифты, отступы, длительности анимаций
    ├── Sidebar.qml, PlayerBar.qml           боковая панель и нижний плеер-бар
    ├── HomePage, LibraryPage, PlaylistPage, SearchPage, StatusPage, LoginPage, PlaceholderPage
    ├── Icon, IconButton, SeekBar, CoverImage, Equalizer   мелкие компоненты
    └── TopBar.qml               компактная панель вверху экрана             (этап 7)
```

## Главное окно (этап 6)

```
┌──────────────┬──────────────────────────────────────────────┐
│ Sidebar      │  StackView: HomePage / LibraryPage /          │
│  Главная     │             PlaylistPage / StatusPage         │
│  Поиск       │  (смена страницы — StackView.replace          │
│  Библиотека  │   с анимацией проявления)                     │
│  Плейлисты…  │                                              │
├──────────────┴──────────────────────────────────────────────┤
│ PlayerBar: обложка, название │ ⏮ ▶ ⏭ + прогресс │ устройства, громкость │
└─────────────────────────────────────────────────────────────┘
```

- **Theme.qml** — синглтон: все цвета и размеры в одном месте. Регистрируется в CMake
  (`QT_QML_SINGLETON_TYPE`), в QML доступен как `Theme.accent`.
- **Иконки** — векторные (`Icon.qml`: `Shape` + `PathSvg`, пути Material Icons), а не эмодзи:
  чёткие в любом размере и любого цвета.
- **Скруглённые обложки** — `MultiEffect` с маской (`CoverImage.qml`).
- **Списки** — `QAbstractListModel` (`library/ListModels`): ListView создаёт делегаты только для
  видимых строк и при дозагрузке перерисовывает только новые. Треки и плейлисты грузятся
  страницами (`Page<T>` в Models.h, поле `next`), строки появляются по мере прихода.
- **Играть с трека** — `PUT /me/player/play` с `context_uri` плейлиста и `offset.uri` трека:
  дальше Spotify сам идёт по плейлисту. У «Любимых треков» нет context_uri — передаём список `uris`.
- **Кэш обложек** — `QQmlNetworkAccessManagerFactory` + `QNetworkDiskCache`
  (`~/.cache/audio_player/audio_player/covers`, до 200 МБ).
- **Стиль Controls «Basic»** — задаётся в main.cpp: его можно перерисовать полностью.
- **Снимок окна для проверки дизайна**: `./build/audio_player --screenshot shot.png --screenshot-page playlist`
  (также `search:<запрос>` и `search-album:<запрос>` — поиск и первый найденный альбом).
- **Цвет из обложки** — `CoverColor` (C++, `QML_ELEMENT`): обложка через тот же дисковый кэш,
  уменьшение до 48×48, вес пикселя = насыщенность × яркость², побеждает оттенок с наибольшим весом;
  результат подгоняется под тёмную тему. В QML: `CoverColor { id: c; source: url }` → `c.color`.

## Интеграция с рабочим столом (этап 7)

- **Одна копия** — `SingleInstance`: первая копия слушает локальный сокет
  `audio_player-<uid>-<дисплей>`, вторая подключается, шлёт `show` и выходит. Тестовые копии
  (`--screenshot`, `--new-instance`, другой `DISPLAY`) работают рядом.
- **Ctrl+C** — `UnixSignals`: обработчик сигнала пишет байт в `socketpair`, `QSocketNotifier`
  превращает его в Qt-сигнал → `QCoreApplication::quit()` → деструкторы закрывают свой Spotify.
- **MPRIS** — `MprisService` регистрирует `org.mpris.MediaPlayer2.audio_player` (адаптеры
  `QDBusAbstractAdaptor`: свойства и методы становятся D-Bus-интерфейсом). Если на шине есть
  `org.mpris.MediaPlayer2.spotify` (официальный клиент), наш снимается (`QDBusServiceWatcher`).
- **Трей** — что играет в подсказке и меню, ⏮ ⏯ ⏭.
- **Горячие клавиши окна** — `Shortcut` в Main.qml (пробел, Ctrl+←/→, Shift+←/→, Ctrl+↑/↓,
  Ctrl+S, Ctrl+R, Ctrl+F). Поле ввода само забирает печатные клавиши, поэтому пробел в поиске — пробел.

### Как проверять без мыши пользователя

Виртуальный экран со своей мышью: `Xvfb :99 -screen 0 1920x1080x24 &`, затем
`DISPLAY=:99 QT_QPA_PLATFORM=xcb ./build/audio_player` и `DISPLAY=:99 xdotool …`.
MPRIS без официального Spotify — на отдельной шине: `dbus-run-session -- …`.

## Кто с кем общается

```
                 ┌──────────────────────── C++ ──────────────────────────┐
  Браузер ◄──────┤ SpotifyAuth ──токен──► SpotifyApi ◄── PlayerController │
  (вход)         │      │                     │ HTTP            │ сигналы │
                 │ TokenStore          api.spotify.com            ▼         │
                 │ (keyring)                  │ Connect   trackChanged, … │
                 │                            ▼                           │
                 │          librespot / официальный клиент (звук)         │
                 └──────────────────────────────────────┬─────────────────┘
                                                        │ Q_PROPERTY / сигналы
                       ┌─────────────── QML ────────────▼─────────┐
                       │   Main.qml       TopBar.qml     TrayIcon │
                       └──────────────────────────────────────────┘
```

Главное правило Qt: **объекты общаются сигналами и слотами**. `PlayerController` не вызывает
UI напрямую — он испускает `trackChanged()`, а Main.qml, TopBar.qml и трей сами на это реагируют.
Поэтому добавить ещё один «экран» (например MPRIS) можно, не трогая плеер.

## Поток: нажатие «Next»

1. Кнопка в QML: `onClicked: Player.next()`
2. `PlayerController::next()` → `SpotifyApi` → `POST /v1/me/player/next`
3. Сервер Spotify командует активному устройству (librespot или официальный клиент) переключить трек
4. Ближайший опрос `GET /v1/me/player` приносит новый трек
5. `PlayerController` видит, что id трека изменился → `emit trackChanged()`
6. QML-привязки (`text: Player.track.title`) обновляются сами, анимация меняет обложку

## Авторизация: OAuth 2.0 Authorization Code + PKCE

```
 программа                              браузер                accounts.spotify.com
    │ 1. code_verifier  = случайная строка
    │    code_challenge = base64url(sha256(code_verifier))
    │ 2. поднять HTTP-сервер на 127.0.0.1:8888
    │ 3. открыть /authorize?client_id&code_challenge&redirect_uri ──►  вход, «Разрешить»
    │ 4. ◄────────── redirect: http://127.0.0.1:8888/callback?code=XYZ ──┘
    │ 5. POST /api/token  (code + code_verifier) ───────────────────────────────────►
    │ 6. ◄──────────────────────────────── access_token (1 час) + refresh_token
```

- **Client secret не нужен** — в этом смысл PKCE для десктоп-программ: секрет из бинарника всё равно
  можно достать, поэтому вместо него каждый раз генерируется одноразовый `code_verifier`.
- `client_id` не секретный, но хранится в `~/.config/audio_player/`, а не в репозитории.
- `refresh_token` — фактически пароль к аккаунту → только keyring; никогда в файл, лог или git.
- Qt даёт это готовым: `QOAuth2AuthorizationCodeFlow` (PKCE по умолчанию с Qt 6.8) + `QOAuthHttpServerReplyHandler`.

## Звук: откуда он берётся (честно об ограничениях)

Spotify Web API **не отдаёт аудио** — он только командует устройствами Spotify Connect.
Значит, где-то должен работать «настоящий» клиент Spotify:

| Вариант | Как | Плюсы | Минусы |
|---|---|---|---|
| **A. Пульт** (по умолчанию) | управляем уже запущенным официальным клиентом / телефоном / колонкой | полностью в рамках API, ничего ставить не надо | без запущенного клиента звука нет |
| **B. librespot** (сделано, включается сам, если установлен) | программа запускает `librespot` (open-source Connect-девайс на Rust) и переключает воспроизведение на него | полностью свой плеер, официальный клиент не нужен | неофициальный, может сломаться при изменениях протокола Spotify |
| B'. spotifyd | демон поверх librespot | то же, но как системный сервис | то же |
| ✗ Web Playback SDK | только браузер (JS + Widevine DRM) | — | в Qt без встроенного Chromium не работает |

Общие ограничения:
- **Нужен Spotify Premium** — команды `/me/player/*` и librespot работают только с Premium.
  Читать плейлисты/искать можно и без него.
- **DRM**: аудиопотоки зашифрованы; мы их не сохраняем и не перекодируем. librespot проигрывает поток
  так же, как официальный клиент, без записи на диск.
- **Developer Terms / ToS**: Spotify запрещает скачивать/кэшировать контент и делать продукт,
  заменяющий Spotify для других людей. Личный «пульт» на Web API — нормальное применение.
  librespot — серая зона (неофициальный клиент), поэтому он опция, а не обязательная часть.
- **Режим разработки**: новое приложение в Developer Dashboard работает только для пользователей,
  явно добавленных в его настройках. Для себя — достаточно. Правила Spotify меняются —
  сверяйся с https://developer.spotify.com/documentation/web-api перед этапом 3.
- Web API не присылает события → состояние приходится **опрашивать** (раз в 1–2 с) и следить за лимитом (ответ 429).

### Как устроен вариант B в коде

```
SpotifyAuth ──вошли──► LibrespotProcess::start()
                          │ QProcess: ~/.cargo/bin/librespot --name "Audio Player (<host>)"
                          │           --backend pulseaudio --disable-audio-cache --disable-discovery
                          │           --enable-oauth  (первый раз сам открывает браузер для входа)
                          ▼
                 librespot входит в Spotify ──► «Authenticated as …» ──► state = Running
                          │ сохраняет ~/.cache/audio_player/audio_player/librespot/credentials.json
                          ▼
PlayerController видит «Audio Player (<host>)» в /me/player/devices
                          └──► transferPlayback(id, play=false) — если нигде больше ничего не играет
```

Если librespot падает — перезапуск с паузой 1, 2, 4, 8 с; после 5 падений подряд сдаёмся и показываем ошибку.
Вход у librespot свой (браузер, один раз), а не наш токен: учётные данные из токена стороннего
приложения Spotify не пускает в Connect (`INVALID_CREDENTIALS`). Если сохранённый вход отклонён —
удаляем `credentials.json`, и следующий запуск снова попросит войти в браузере.

**Известная проблема:** некоторым аккаунтам Spotify отказывает в ключах расшифровки для librespot
(`error audio key 0 1`, librespot issue #1649; проверено на аккаунте автора в декабре 2026). Тогда ни один
трек не играет. После 3 таких отказов подряд `LibrespotProcess` останавливает librespot и выключает его в
настройках; программа остаётся пультом (вариант A). Включить снова: `--enable-librespot`.

**Запасной путь — официальный клиент в фоне** (`src/player/SpotifyClientProcess.*`). Если librespot не
установлен, выключен или упал, `main.cpp` запускает установленный `/usr/bin/spotify` и указывает
`PlayerController` на устройство с именем компьютера — туда и переносится воспроизведение. Звук играет
официальный клиент (в рамках правил Spotify), управление — наше окно. Цена: +300–600 МБ памяти (Chromium).
Флаг `--minimized` на Linux не работает, поэтому окно сворачивается через `xdotool`, если он установлен
(Spotify идёт через XWayland). Spotify, запущенный пользователем, не трогаем; запущенный нами — закрываем при выходе.

## Wayland и верхняя панель

Текущая система: **Ubuntu 26.04, GNOME 50, Wayland**. Это важно:

- На Wayland программа **не может сама поставить окно в точку (0,0)** и «поверх всех» — решает композитор.
- Для панелей есть протокол **wlr-layer-shell** (библиотека `LayerShellQt`). Его поддерживают KDE, Sway,
  Hyprland — **но не GNOME**.
- Трей: в Ubuntu включено расширение `ubuntu-appindicators`, поэтому `QSystemTrayIcon` показывается.
  В «чистом» GNOME без этого расширения трея нет.

План для TopBar:
1. `TopBarPlacement` при старте смотрит `XDG_SESSION_TYPE`/`XDG_CURRENT_DESKTOP`.
2. Есть layer-shell (KDE, wlroots) → настоящая панель: якорь сверху, резервирует место.
3. GNOME → TopBar через **XWayland**: платформа Qt одна на процесс, поэтому либо весь процесс запускается
   с `QT_QPA_PLATFORM=xcb`, либо TopBar — отдельный маленький процесс. На XWayland работают `move(0,0)`
   и `Qt::WindowStaysOnTopHint`.
4. Плюс **MPRIS**: GNOME сам рисует медиа-виджет в меню часов верхней панели и обрабатывает медиаклавиши.
   Это бесплатно даёт «управление из верхней полосы» самым родным способом.
5. Позже, по желанию, — своё GNOME Shell расширение с кнопками прямо в системной панели, говорящее с нами по D-Bus.

### Как сделано сейчас (GNOME)

- `TopBarController::shouldUseXWayland()` — до создания `QApplication`: сессия Wayland + GNOME +
  панель включена + переменная `QT_QPA_PLATFORM` не задана → `QT_QPA_PLATFORM=xcb`. Вся программа
  работает через XWayland (в GNOME включено `xwayland-native-scaling`, поэтому без размытия).
  Отменить: `QT_QPA_PLATFORM=wayland ./build/audio_player`.
- `TopBar.qml` — отдельное `Window` (`transientParent: null`, чтобы не пряталось с главным), флаги
  `Tool | Frameless | StaysOnTop | DoesNotAcceptFocus | BypassWindowManagerHint`. Последний делает окно
  override-redirect: GNOME им не управляет — позиция точная, нет уведомления «готово», окно на всех
  рабочих столах.
- `TopBarController::attach()` ставит окно по центру верхнего края `QScreen::availableGeometry()`
  (то есть под полосой GNOME) и переставляет при смене экрана.
- Окно больше капсулы (запас под раскрытие и тень), поэтому `setMask()` оставляет «осязаемой» только
  капсулу: при раскрытии маска сразу растёт, при сворачивании — уменьшается после анимации.
- Три вида: `compact` (капсула), `peek` (уведомление «Сейчас играет» на 3 с после смены трека)
  и `full` (мини-плеер при наведении; по клику на устройство снизу выезжает список устройств).
  Размер капсулы — функция `targetSize()` от этих состояний; ширина/высота анимируются `OutBack`
  (лёгкий «перелёт» — пружина).
- Мышь по капсуле: колесо — громкость (шаг 5 %, тачпад копится до «щелчка»), правая кнопка — пауза,
  средняя — следующий трек.
- Эффекты: `RotationAnimator` для «пластинки», бегущая строка, `RectangularShadow` для тени и
  цветного свечения, `Shape` с `ConicalGradient` — вращающееся кольцо, `ParticleSystem` — искры
  (запускается только на время вспышки), `MultiEffect` — размытая обложка и маска формы капсулы,
  `CrossfadeCover` — плавная смена обложки. Цвет всех эффектов — из обложки (`CoverColor`).
- Непрерывные анимации работают только пока панель видна и музыка играет. Замер на Xvfb
  со всеми эффектами: кадр панели в среднем 1,9 мс.

### Почему без vsync (главная причина тормозов панели)

XWayland придерживает кадры X11-окна, которого не видно (закрыто другими окнами или свёрнуто):
подтверждение вывода приходит раз в секунду. Qt с vsync ждёт его в потоке отрисовки, а основной
поток ждёт поток отрисовки — и вся программа, вместе с панелью, замирает на секунду, раз в секунду.
Датчик рывков на реальном GNOME показывал кадры главного окна ровно по 1000 мс; тестовое окно,
накрытое другим окном, — то же самое (альфа-канал не помогает). Поэтому в XWayland внутри
Wayland-сессии `main.cpp` ставит `QSurfaceFormat::setSwapInterval(0)`: кадр не ждёт, темп анимаций
Qt держит сам (~100 кадров/с, как и с vsync). Вернуть vsync: `AUDIO_PLAYER_VSYNC=1`.

### Как искать рывки

`./build/audio_player --debug-frames` (или `AUDIO_PLAYER_DEBUG_FRAMES=1`) пишет в терминал только
заминки: кадр, который от `beforeSynchronizing` до `frameSwapped` шёл дольше 50 мс (меряется в потоке
отрисовки), и основной поток, занятый дольше 80 мс. Рядом — состояние главного окна (видно / свёрнуто /
спрятано). `--debug-bar-cycle` раскрывает и сворачивает панель каждые 0,7 с — для замеров.
Снимки видов панели: `--screenshot shot.png --screenshot-page topbar-expanded | topbar-devices | topbar-peek`.

## Потоки выполнения

Всё работает в **одном главном потоке** (event loop Qt). Сеть в Qt асинхронная — запросы не блокируют UI,
поэтому отдельные потоки не нужны. librespot — отдельный **процесс** (`QProcess`), а не поток.
