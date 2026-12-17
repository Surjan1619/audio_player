# Audio Player

Личный десктопный клиент Spotify на **C++20 + Qt 6 (QML)** для Linux: своё главное окно с анимациями,
компактная панель вверху экрана и иконка в трее. Звук идёт через Spotify Connect
(официальный клиент или `librespot`), управление — через Spotify Web API.

- План работ по шагам: [TODO.md](TODO.md)
- Как всё устроено: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)

> Нужен **Spotify Premium** для управления воспроизведением. Подробно об ограничениях
> (DRM, правила Spotify, Wayland) — в ARCHITECTURE.md.

## Сборка (Ubuntu 26.04)

Зависимости для этапа 1:

```bash
sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-declarative-dev qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-templates qml6-module-qtquick-window qml6-module-qtqml-workerscript qt6-wayland
```

Сборка и запуск:

```bash
cmake -B build -G Ninja
```

```bash
cmake --build build
```

```bash
./build/audio_player
```

Появится тёмное окно и зелёная иконка в трее (справа вверху). Крестик прячет окно в трей,
«Выйти» в меню иконки завершает программу.

Понадобится позже (ставить по мере прохождения этапов):

| Пакет | Этап | Зачем |
|---|---|---|
| `qtkeychain-qt6-dev` | 2 | хранить токены в GNOME Keyring |
| `qt6-networkauth-dev` | 3 | OAuth 2.0 + PKCE |
| `qt6-svg-dev` | 6 | SVG-иконки |
| `liblayershellqtinterface-dev` | 7 | верхняя панель на KDE/wlroots (в GNOME не работает) |
| `librespot` (`cargo install librespot`) | 5 | свой Connect-девайс, звук без официального клиента |

## Секреты

В репозитории нет и не должно быть ни client secret, ни токенов:
- PKCE не требует client secret вообще;
- `client_id` — в `~/.config/audio_player/audio_player.conf` или переменной `SPOTIFY_CLIENT_ID`;
- токены — в системном keyring (QtKeychain).
