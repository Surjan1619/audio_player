# TODO — Spotify-плеер на C++/Qt 6

Двигаемся сверху вниз. Каждый пункт — маленький шаг, который можно сделать за вечер.
После каждого этапа программа должна собираться и запускаться.

Обозначения: `[ ]` — не сделано, `[x]` — сделано, 📖 — что почитать/понять перед шагом.

---

## Этап 0. Окружение

- [x] Поставить зависимости (одна команда, см. README → «Сборка»)
- [x] Spotify Premium есть — управление воспроизведением через Web API будет работать
- [x] `git init`, первый коммит (`.gitignore` уже есть — секреты и `build/` в git не попадут)
- [ ] 📖 Прочитать `docs/ARCHITECTURE.md` целиком — 10 минут, зато потом понятно, куда что класть

## Этап 1. Каркас CMake + Qt ✅ (собран и запущен 2026-12-17)

- [x] `CMakeLists.txt`: Qt 6 (Core, Gui, Widgets, Qml, Quick), C++20
- [x] `src/main.cpp`: `QApplication` + `QQmlApplicationEngine`
- [x] `qml/Main.qml`: пустое тёмное окно
- [x] `src/tray/TrayIcon`: иконка в трее с меню «Показать / Выйти»
- [x] Закрытие окна прячет его в трей, а не завершает программу
- [x] Собрать у себя: `cmake -B build -G Ninja && cmake --build build && ./build/audio_player`
- [ ] Проверить трей: зелёная иконка справа вверху, меню «Показать / спрятать», «Выйти»
- [ ] 📖 Разобраться в каждой строке `main.cpp` и `CMakeLists.txt` (там подробные комментарии)
- [ ] Упражнение: добавить в меню трея пункт «О программе», который показывает `QMessageBox`

## Этап 2. Настройки и секреты

- [x] Класс `Settings` (обёртка над `QSettings`) — файл `~/.config/audio_player/audio_player.conf`
- [x] Хранить там `client_id` Spotify (он не секретный, но в репозиторий всё равно не кладём)
- [x] Можно переопределить через переменную окружения `SPOTIFY_CLIENT_ID`
- [x] Аргументы командной строки (`QCommandLineParser`): `--help`, `--client-id <id>`, `--test-keychain`
- [x] Класс `TokenStore` — keyring через QtKeychain; без него токен только в памяти (на диск не пишется)
- [x] Поставить `qtkeychain-qt6-dev`, пересобрать — «QtKeychain найден»
- [x] Проверить: `./build/audio_player --test-keychain` → «Постоянное хранилище: да», «совпадает ✔»
- [x] Зарегистрировать приложение на developer.spotify.com и сохранить id: `./build/audio_player --client-id <id>`
- [ ] 📖 Почему токены нельзя хранить в обычном файле и тем более в git (комментарий в `TokenStore.h`)
- [ ] 📖 Асинхронность: почему `TokenStore::load()` ничего не возвращает, а испускает сигнал `loaded`

## Этап 3. Авторизация Spotify (OAuth 2.0 Authorization Code + PKCE)

- [x] Зарегистрировать приложение (Redirect URI `http://127.0.0.1:8888/callback`, client secret не нужен)
- [x] Поставить `qt6-networkauth-dev`, класс `SpotifyAuth` на базе `QOAuth2AuthorizationCodeFlow` + `QOAuthHttpServerReplyHandler`
- [x] Scopes: `user-read-private user-read-playback-state user-modify-playback-state user-read-currently-playing playlist-read-private playlist-modify-private playlist-modify-public user-library-read`
- [x] Открыть браузер (`QDesktopServices::openUrl`), поймать redirect на локальном сервере, получить токены
- [x] Сохранять `refresh_token` в `TokenStore`; при старте — тихо обновлять `access_token` (`restoreSession()`)
- [x] Автообновление токена за минуту до истечения (`setAutoRefresh` + `setRefreshLeadTime(60s)` — Qt делает сам)
- [x] Кнопка «Войти / Выйти» в окне, имя пользователя из `GET /v1/me`
- [x] **Тест 1:** нажать «Войти» → браузер → «Принять» → в окне «вы вошли как <имя>»
- [ ] **Тест 2:** закрыть программу (трей → «Выйти»), запустить снова — имя появляется само, без браузера
- [ ] **Тест 3:** «Выйти» → перезапуск — снова нужно входить
- [ ] 📖 Как работает PKCE: `code_verifier` → SHA-256 → `code_challenge` (схема в ARCHITECTURE.md)
- [ ] 📖 Как QML узнаёт, что `auth.userName` изменился: `Q_PROPERTY(... NOTIFY userNameChanged)` → привязка в Main.qml
- [x] Закоммитить этапы 2–3

## Этап 4. Клиент Spotify Web API

- [x] Класс `SpotifyApi` (один `QNetworkAccessManager`, заголовок `Authorization: Bearer …`)
- [x] Структуры данных в `Models.h`: `Track`, `Artist`, `Album`, `Playlist`, `Device`, `PlaybackState`, `UserProfile`
- [x] `GET /v1/me`, `GET /v1/me/player`, `GET /v1/me/player/devices`
- [x] Ошибки: 401 → обновить токен и повторить; 429 → подождать `Retry-After`; 204 → «ничего не играет»
- [x] `PlayerController` (пока только чтение) + карточка «Сейчас играет» в окне, кнопка «Обновить»
- [x] Юнит-тесты парсинга JSON (`Qt Test`, примеры ответов в `tests/data/`): `ctest --test-dir build --output-on-failure`
- [x] **Проверить:** включить музыку в Spotify на телефоне/компьютере → «Обновить» → видно трек, обложку, устройство
- [ ] 📖 Асинхронность в Qt: почему `getPlaybackState()` ничего не возвращает, а вызывает callback (`SpotifyApi.h`)
- [ ] 📖 `std::optional`: как в `PlaybackState` записано «трека может не быть» (реклама, подкаст)
- [ ] Упражнение: показать в окне тип подписки (`UserProfile::product`) через `SpotifyApi::getProfile`
- [ ] Упражнение: добавить тест для `Track` без альбомных картинок (`images: []` → пустой `imageUrl`)

## Этап 5. Плеер: управление и реальный звук

- [x] Команды в `SpotifyApi`: play, pause, next, previous, seek, volume, transferPlayback
- [x] `PlayerController`: `togglePlay()`, `next()`, `previous()`, `seek()`, `setVolume()`, `transferTo(deviceId)`
- [x] Опрос `GET /me/player`: раз в 2 с, когда играет, раз в 5 с — на паузе; между опросами прогресс «тикает» локально (`QElapsedTimer`)
- [x] Оптимистичные команды: ⏸/▶ меняется сразу, через 0,5 с — перепроверка у Spotify
- [x] Сигналы `stateChanged`, `progressChanged`, `devicesChanged`, `trackChanged`
- [x] В карточке: кнопки ⏮ ⏯ ⏭, ползунок перемотки, громкость, список устройств (клик — перенести воспроизведение)
- [x] Понятные ошибки: 404 «нет активного устройства», 403 «Spotify не разрешил команду»
- [x] **Проверить:** ⏯, ⏭, ⏮, перемотка, громкость, переключение между телефоном и компьютером
- [ ] 📖 `QElapsedTimer` + `progressMs()`: как прогресс идёт плавно без запроса к сети каждые 250 мс
- [ ] 📖 Почему в слайдере `Connections` вместо привязки `value: player.progressMs` (комментарий в `NowPlayingCard.qml`)
- [x] **Звук, вариант B:** свой Connect-девайс через `librespot` — программа играет сама, без телефона
  - [x] Rust из apt (`cargo rustc libasound2-dev libpulse-dev`), `cargo install librespot --locked --features pulseaudio-backend` → `~/.cargo/bin/librespot` (0.8.0)
  - [x] Класс `LibrespotProcess` (`QProcess`): запуск после входа, остановка при выходе, перезапуск с паузой 1/2/4/8 с
  - [x] Вход librespot — свой, через браузер (`--enable-oauth`), один раз; дальше — `credentials.json` в `~/.cache/audio_player/audio_player/librespot`
        (попытка входить нашим токеном не работает: Spotify отклоняет такие данные для Connect с `INVALID_CREDENTIALS`)
  - [x] Защита от цикла перезапусков: счётчик падений обнуляется только после 30 с стабильной работы, паузы 2/4/8/16 с, после 5 падений — стоп
  - [x] `PlayerController::setPreferredDeviceName`: автоперенос на своё устройство, если нигде ничего не играет; ▶ выбирает его первым
  - [x] `--disable-audio-cache` (аудио на диск не пишем), `--disable-discovery` (не светимся в локальной сети)
  - [x] Проверено: вход librespot через браузер работает, но **Spotify отказывает вашему аккаунту в ключах расшифровки**
        (`error audio key 0 1`, известная проблема librespot #1649 — сервер Spotify, не наш код, исправления пока нет)
  - [x] Защита: 3 отказа в ключе подряд → librespot останавливается и выключается в настройках (`librespot/enabled=false`),
        программа работает как пульт; включить снова: `./build/audio_player --enable-librespot`
  - [x] Запасной путь: `SpotifyClientProcess` — если librespot не работает, программа сама запускает
        официальный Spotify (`/usr/bin/spotify`) в фоне и переносит на него воспроизведение;
        если Spotify уже открыт вами — использует его и не закрывает; запущенный нами закрывается при выходе
  - [x] `xdotool` установлен — окно официального Spotify сворачивается само
  - [ ] Время от времени проверять: обновить librespot (`cargo install librespot --locked --features pulseaudio-backend`)
        и запустить с `--enable-librespot` — вдруг Spotify/librespot починили
  - [ ] 📖 `QProcess`: как программа запускает другую программу и читает её вывод построчно (`onOutput`)
  - [ ] Отладка: `AUDIO_PLAYER_DEBUG=1 ./build/audio_player` — полный лог librespot
- [ ] 📖 Ограничения: Premium, DRM, ToS — раздел «Звук» в ARCHITECTURE.md

## Этап 6. Главное окно (QML) ✅

- [x] Тема: `Theme.qml` (синглтон) — цвета, шрифты, отступы, длительности анимаций в одном месте
- [x] Каркас: боковая панель (Главная / Поиск / Библиотека) + контент (`StackView`) + нижний плеер-бар
- [x] Экспорт C++-объектов в QML (`QML_ELEMENT`): `PlayerController`, `SpotifyAuth`, `LibraryController`
- [x] Плеер-бар: обложка, название, исполнитель, слайдер прогресса, громкость, кнопки, список устройств
- [x] Загрузка обложек с кэшем на диске (`QNetworkDiskCache`, `CachingNetworkFactory`)
- [x] Экран «Библиотека»: плейлисты сеткой карточек (`QAbstractListModel` → `GridView`), ▶ на карточке
- [x] Экран плейлиста и «Любимые треки»: шапка с обложкой, треки, двойной клик — играть,
      текущий трек подсвечен «эквалайзером»
- [x] Экран входа с анимированным фоном, «Главная» с карточкой «Сейчас играет», «Состояние»
- [x] Векторные иконки (`Icon.qml`), скруглённые обложки (`MultiEffect`), анимации смены страниц
- [x] Тесты разбора страниц плейлистов и треков (поле `item` нового API и `track` старого)
- [ ] **Проверить руками:** двойной клик по треку → играет; ▶ на карточке; смена устройства в плеер-баре
- [x] Цвет шапки из настоящей обложки (`CoverColor`, тест `test_cover_color`)
- [ ] Своя рамка окна (frameless) — по желанию, позже
- [x] «Поиск» — готов (этап 9)

## Этап 7. Верхняя панель + трей

- [x] Трей: название трека в подсказке, пункты ⏮ / ⏯ / ⏭ в меню (прячутся, когда ничего не играет)
- [ ] Клик по иконке — показать/спрятать главное окно
- [x] **MPRIS** (`MprisService`, D-Bus `org.mpris.MediaPlayer2.audio_player`): плеер в меню часов GNOME,
      медиаклавиши, перемешивание/повтор. Если работает MPRIS официального Spotify — наш уступает ему место
      (иначе в меню было бы два одинаковых плеера)
- [x] Одна копия программы (`SingleInstance`, `QLocalServer`): повторный запуск поднимает окно
- [x] Ctrl+C / SIGTERM — штатный выход (`UnixSignals`), свой Spotify в фоне закрывается
- [x] ▶, нажатая пока Spotify в фоне запускается, ждёт устройство и срабатывает сама (до 30 с)
- [x] Горячие клавиши в окне: пробел, Ctrl+←/→, Shift+←/→ (±10 с), Ctrl+↑/↓, Ctrl+S, Ctrl+R, Ctrl+F
- [x] Панель-«остров» `TopBar.qml` вверху по центру экрана: свёрнута — капсула с крутящейся обложкой,
      бегущим названием и «эквалайзером»; при наведении пружинисто раскрывается в мини-плеер
      (обложка, прогресс, ⏮ ▶ ⏭); при смене трека «вздрагивает» и вспыхивает свечением
- [x] Клик по обложке в раскрытой панели — открыть главное окно
- [x] Маска окна: прозрачные края панели не перехватывают клики (`TopBarController::setMask`)
- [x] Пункт трея «Панель вверху экрана» (галочка, запоминается в `topbar/enabled`)
- [ ] **Проверить руками:** наведение/раскрытие, кнопки в панели, клики «сквозь» прозрачные края
- [ ] Позиционирование (см. ARCHITECTURE.md → «Wayland и верхняя панель»):
  - [ ] KDE / Sway / Hyprland: `LayerShellQt` (протокол wlr-layer-shell) — настоящая панель с резервированием места
  - [x] GNOME: программа сама переходит на XWayland (`QT_QPA_PLATFORM=xcb`), панель —
        окно с `BypassWindowManagerHint` под системной полосой GNOME (проверено: +680+38, override-redirect)
  - [ ] (позже, опционально) маленькое GNOME Shell расширение, которое общается с плеером по D-Bus
- [ ] Горячая клавиша показать/спрятать панель (GNOME «Свои сочетания клавиш» → `audio_player --toggle-bar`; single-instance уже есть — осталось передать команду)

## Этап 8. Анимации и темы

- [ ] Переходы между экранами (`StackView` с кастомными `pushEnter/popExit`)
- [ ] Плавная смена обложки (cross-fade двух `Image`)
- [x] Бегущая строка для длинных названий в TopBar
- [x] Hover/press-эффекты на кнопках (`Behavior on scale`, `ColorAnimation`)
- [x] Цвет фона от обложки (`CoverColor`): шапка плейлиста, «Сейчас играет», свечение панели
- [ ] Появление/скрытие TopBar (выезд сверху, `NumberAnimation on y`)
- [ ] Светлая/тёмная тема, переключатель в настройках
- [x] Свёрнутое окно прячется (иначе XWayland продолжал рисовать в него кадры)

## Этап 9. Поиск и очередь (поиск ✅)

- [x] `GET /v1/search?type=track,album,artist,playlist`, debounce 350 мс, limit 10 (больше Spotify не даёт dev-приложениям)
- [x] Экран поиска: недавние запросы, треки (5 + «Показать все»), ленты исполнителей / альбомов / плейлистов
- [x] Страница альбома (`GET /albums/{id}/tracks`) — открывается из поиска
- [x] Кнопки 🔀 перемешать и 🔁 повтор (выкл → плейлист → трек) в плеер-баре
- [ ] Страница исполнителя (сейчас клик по исполнителю играет его «популярное»)
- [ ] WebP-обложки (мозаики плейлистов Spotify): `sudo apt install qt6-image-formats-plugins`
- [ ] Быстрый поиск из TopBar (кнопка «+» → поле → результаты)
- [ ] Действия над треком: «Играть сейчас», «В очередь» (`POST /v1/me/player/queue`), «Добавить в плейлист» (`POST /v1/playlists/{id}/items`)
- [ ] Просмотр очереди (`GET /v1/me/player/queue`)
- [ ] Уведомление (`QSystemTrayIcon::showMessage`) «Добавлено в очередь»

## Этап 10. Упаковка и полировка

- [ ] Иконка в нескольких размерах + `.desktop`-файл
- [ ] `cmake --install` (`GNUInstallDirs`)
- [ ] Автозапуск (`~/.config/autostart/audio_player.desktop`) — опция в настройках
- [ ] Логи в файл (`qInstallMessageHandler`)
- [ ] Пакет: AppImage (`linuxdeploy` + qt-плагин) или Flatpak
- [ ] CI на GitHub Actions: сборка + тесты
- [ ] README со скриншотами

---

## Идеи на потом
- Тексты песен (стороннее API), визуализатор (только с librespot — у него можно взять PCM через pipe-бэкенд)
- Мини-режим главного окна
- Локальные файлы (`QMediaPlayer`) как второй источник музыки
