# hill-climb-racing-psp

[English](README.md) | [Русский](README.ru.md)

[![CI Build](https://github.com/Coosiks/hill-climb-racing-psp/actions/workflows/build.yml/badge.svg)](https://github.com/Coosiks/hill-climb-racing-psp/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/Coosiks/hill-climb-racing-psp?label=release)](https://github.com/Coosiks/hill-climb-racing-psp/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

Неофициальный открытый нативный **C++11** фанатский порт *Hill Climb Racing (v1.30.0)* для **Sony PlayStation Portable (PSP)** и **PC (Windows и Linux / SDL2 / OpenGL)**.

> [!IMPORTANT]
> **Это нативный движок на C++11, а не `.so`-лоадер или эмулятор.** Физика работает на **Box2D 2.3.1** (с бэкпортом лимитов подвески `b2WheelJoint` из 2.4.1), а графика и звук на PSP используют аппаратные API **`sceGu` / `sceAudio`** напрямую на процессоре MIPS R4000 / Allegrex. Оригинальные ассеты в репозиторий не включены — см. [Подготовка ассетов (BYO-APK)](#5-подготовка-ассетов-byo-apk).

### Процедурные превью движка и физики
*Снимки получены через `tools/render_snapshots` с процедурными плейсхолдер-текстурами и геометрией Box2D (без проприетарных ассетов):*

| Трассы, мосты, пещеры и вязкая грязь | 10 откалиброванных машин и рэгдоллы |
| :---: | :---: |
| ![Stages Showcase](docs/images/stages_showcase.png) | <details><summary>Развернуть физическую сетку всех 10 машин</summary><br>![All 10 Vehicles Physics](docs/images/vehicles_physics.png)</details> |

---

## 1. Ключевые технические показатели (TL;DR)

| Направление | Характеристики и верифицированные гарантии |
| :--- | :--- |
| **Целевые платформы** | PSP-1000/2000/3000/Street/Go (MIPS R4000, 24 МБ user RAM, 2 МБ VRAM) + PC (Windows и Linux / SDL2 / OpenGL) |
| **Производительность и память** | **60 FPS** на PSP-1000, **0 аллокаций в куче и 0 обращений к диску в игровом цикле** (`test_psp_budgets`), `<= 55` активных тел Box2D |
| **Рендеринг и аудио** | Батчинг-рендерер `sceGu` 2D, свиззлированные POT-текстуры `.tex` (`RGBA8888` / `RGBA4444` / `RGBA5551`), матовый консольный UI (`480×272`), lock-free SPSC потоковый WAV-микшер (22050 Гц моно) |
| **Сохранения и инструменты** | Атомарные бинарные сохранения (`HCRS v2` с CRC32 и миграцией `v1 -> v2`), чанковый рельеф и пакеты `.stg`, headless PNG-генератор снимков (`render_snapshots`), **5 parity-тестов без ассетов в CI + 1 локальный asset-тест (всего 6)** |

---

## 2. Контент (20 машин × 20 трасс)

- **20 машин (`config/vehicles.cfg`):**
  `Hill Climber` (Jeep), `Motocross Bike`, `Monster Truck`, `Race Car`, `Tractor`, `Hippie Van`, `Quad Bike`, `Tourist Bus`, `One Wheeler`, `Finger Screw`, `Police Car`, `Ambulance`, `Electric Car`, `Super Diesel 4x4`, `Rally Car`, `Dune Buggy`, `Truck`, `Minibike`, `Bigfinger`, `Dragster` — с многотельными рэгдоллами водителя и пассажиров (`DriverRig`), каркасами безопасности, выверенной геометрией подвески и центра масс, индивидуальным расходом топлива, двухслойным звуком и 4 слотами тюнинга.
- **20 трасс (`config/stages.cfg`):**
  `Countryside`, `Desert`, `Arctic`, `Moon`, `Highway`, `Cave`, `Mars`, `Forest`, `Mountain`, `Mudpool`, `Xmas`, `Alien Planet`, `Arctic Cave`, `Volcano`, `Beach`, `Rollercoaster`, `Night`, `Rooftops`, `Haunted`, `Northpole` — детерминированные генераторы рельефа на `double`, висячие мосты, потолки пещер и сосульки, горизонтальные ванны `Mud`/`Lava`/`Water`, разрушаемые деревья и снеговики, мёртвые петли (`Rollercoaster`), налобный фонарь (`Night`), крыши с дымоходами (`Rooftops`), зомби/молнии/плащ вампира (`Haunted`), сани и подарки (`Northpole`) и скомпилированные пакеты `.stg`.

### Что нового в `v2.0.0`
- **Система бонусов и уровней трасс 1:1:** прогрессивные дистанционные пороги (`Stage Level`, цель `%dm / %dm` в HUD, катящаяся выплата монет), а также трюковые и событийные бонусы (`AIR TIME`, `BIG AIR TIME`, `INSANE AIR TIME`, `FLIP`, `BACK FLIP`, `NECK FLIP`, `LOOP`, `WHEELIE`, `PRESENT DELIVERED!`).
- **Матовый консольный UI (`480×272`):** обновлённый гараж (`STAGE` / `VEHICLE` / `TUNE`) с суперсэмплированными иконками `4×`, чистый HUD, меню паузы с переключателем **`HUD PEDALS`** и экран итогов `DRIVER DOWN` / `OUT OF FUEL`.
- **Формат сохранений `HCRS v2`:** автоматическая миграция `v1 -> v2` с сохранением рекордов, прогресса уровней по каждой карте и флага отображения педалей HUD.
- **Костюм вампира и бесшовный плащ (`Haunted`):** 1:1 8-узловая модель плаща с единой непрерывной сеткой `TRIANGLE_STRIP` и 8-битной альфой `RGBA8888`.

---

## 3. Архитектура

```text
+-------------------------------------------------------------------+
|                   Игровой цикл (фиксированные 60 Гц)              |
+---------------------------------+---------------------------------+
                                  |
         +------------------------+------------------------+
         |                                                 |
+--------v----------------+                       +--------v----------------+
|    Физика и мир         |                       |   Графика и аудио       |
| - Box2D 2.3.1 + лимиты  |                       | - Батчинг Renderer2D    |
| - Чанковый рельеф       |                       | - Swizzled .tex / Font  |
| - PlayerCar и DriverRig |                       | - Lock-Free SPSC Audio  |
+--------+----------------+                       +--------+----------------+
         |                                                 |
+--------v-------------------------------------------------v--------+
|                 Слой абстракции платформы (PAL)                   |
|           (System, Config, PlayerInfo HCRS + CRC32)               |
+------------------------+------------------------+-----------------+
                         |                        |
             +-----------v----------+   +---------v-----------+
             |    Платформа PSP     |   |    Платформа PC     |
             | sceGu / sceAudio /   |   | SDL2 / OpenGL /     |
             | sceCtrl / MS I/O     |   | Headless Snapshots  |
             +----------------------+   +---------------------+
```

- `src/core/`: `System` (частота 333 МГц на PSP, eDRAM, ввод), `Config` (парсер INI без аллокаций), `Game` (конечный автомат и HUD), `PlayerInfo` (атомарные сохранения `HCRS` с CRC32).
- `src/physics/`: `PhysicsWorld` (`b2World` + `b2ContactListener`), `Terrain` (чанковый рельеф и мосты), `PlayerCar` (подвеска, мотор, управление в воздухе), `DriverRig` (многотельный рэгдолл).
- `src/graphics/`: `Renderer2D` (батчинг `sceGu` / OpenGL), `Texture` (свиззлированные POT `.tex`), `Font` (растровый шрифт HUD), `StageParallax`, `ParticleSystem`.
- `src/audio/`: `AudioEngine` (lock-free SPSC кольцевой буфер для потокового WAV и SFX).
- `vendor/Box2D/`: Box2D 2.3.1 с бэкпортом линейных лимитов `b2WheelJoint` (см. [docs/VENDOR_PATCHES.md](docs/VENDOR_PATCHES.md)).

---

## 4. Сборка проекта

### 4.1 Сборка и тесты на PC (Linux / WSL2)
Требуются: `cmake >= 3.10`, компилятор C++11, `libsdl2-dev`, `libgl-dev`.

```bash
sudo apt-get update && sudo apt-get install -y build-essential cmake libsdl2-dev libgl-dev

cmake -B build-pc -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build-pc -j2

# Прогон 5 parity-тестов без ассетов (режим CI)
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ctest --test-dir build-pc -LE assets --output-on-failure -j2

# Прогон всех 6 parity-тестов локально (5 без ассетов + 1 asset-тест; требует assets/ из раздела 5)
ctest --test-dir build-pc --output-on-failure -j2

# Запуск игры
./build-pc/hcr_pc
```

### 4.2 Сборка под Windows (MSVC / CMake)
Требуются: `cmake >= 3.10`, Visual Studio (MSVC) или MinGW-w64 и `SDL2-devel-*-VC.zip` (с заголовками в `include/SDL2/` или `vcpkg install sdl2:x64-windows`):

```powershell
cmake -B build-pc-win -S . -A x64 -DCMAKE_PREFIX_PATH="C:\path\to\SDL2"
cmake --build build-pc-win --config Release -j 2
ctest --test-dir build-pc-win -C Release -LE assets --output-on-failure -j 2
.\build-pc-win\Release\hcr_pc.exe
```

### 4.3 Сборка под PSP (PSPSDK)
Требуется тулчейн `pspdev` (`/opt/pspdev`) и опционально Python 3 + `Pillow`:

```bash
# Обычная сборка (использует локальные assets/ для XMB или процедурный fallback)
./tools/build_psp.sh

# Строго asset-free сборка для публичного релиза (процедурные ICON0.PNG / PIC1.PNG)
PROCEDURAL_XMB=1 MAKEFLAGS=-j2 ./tools/build_psp.sh
```

> [!NOTE]
> Публичные релизные сборки `EBOOT.PBP` на GitHub строятся через CI с флагом `PROCEDURAL_XMB=1` и вшивают чистые clean-room процедурные `ICON0.PNG` / `PIC1.PNG` без оригинальной графики.

---

## 5. Подготовка ассетов (BYO-APK)

В репозитории и публичных релизах **нет и не будет** оригинальных текстур, звуков или бинарников Fingersoft. Ресурсы извлекаются пользователем локально из собственной легально полученной Android-установки *Hill Climb Racing* **v1.30.0** (требуются `Pillow` и `ffmpeg` или `oggdec`; рекламные и web-файлы из APK пропускаются автоматически):

```bash
python3 tools/convert_assets.py --apk <путь_к_вашему_hcr_1.30.0.apk> --out assets
```

---

## 6. Установка на PSP / PPSSPP и управление

Скопируйте на карту памяти (`ms0:/PSP/GAME/HCR/`):

```text
ms0:/PSP/GAME/HCR/
├── EBOOT.PBP
├── config/
│   ├── physics.cfg
│   ├── stages.cfg
│   └── vehicles.cfg
└── assets/        <- папка, полученная локально через tools/convert_assets.py
```

Запускайте через XMB (**Game -> Memory Stick -> Hill Climb Racing**) на прошивках ARK-4 / PRO / ME или в эмуляторе **PPSSPP**.

### Управление (сверено с `src/core/System.cpp`)

| Действие | Кнопка PSP | Клавиатура PC |
| :--- | :--- | :--- |
| **Газ / Вперёд в меню** | `R-Trigger` / `Cross` / `D-pad Right` | `E` / `PageDown` / `Space` / `Enter` / `D` / `Right` |
| **Тормоз / Назад в меню** | `L-Trigger` / `Square` / `D-pad Left` | `Q` / `PageUp` / `A` / `Left` |
| **Навигация в меню** | `D-pad Up/Down/Left/Right` | `W/S/A/D` или стрелки |
| **Выбор / Подтвердить** | `Cross` | `Space` / `Enter` |
| **Назад / Выход** | `Circle` | `Backspace` |
| **Пауза** | `Start` | `Escape` / `P` / `Pause` |
| **4-й слот / Select** | `Select` | `Tab` |
| **Быстрый апгрейд (1–4)** | `Triangle` / `Square` / `Circle` / `Select` | `1` (`I`), `2` (`J`), `3` (`K`), `4` (`L`) |

---

## 7. Документация

- [Дорожная карта 10×10](docs/ROADMAP_10x10.md)
- [Архитектура](docs/architecture.md)
- [Руководство по сборке](docs/build.md)
- [Калибровка и эталонные метрики](docs/reference.md)
- [Патчи сторонних библиотек (Box2D)](docs/VENDOR_PATCHES.md)
- [История изменений](CHANGELOG.md)
- [Правила участия (Contributing)](CONTRIBUTING.md)
- [Кодекс поведения](CODE_OF_CONDUCT.md)
- [Политика безопасности](SECURITY.md)
- [Уведомления о сторонних библиотеках](THIRD_PARTY_NOTICES.md)

---

## 8. Правовая информация и отказ от ответственности

Проект является **неофициальным открытым фанатским портом на C++11** для PSP и PC, использующим схему Bring-Your-Own-Assets (BYO-APK) с легально полученной пользователем Android-версией *Hill Climb Racing* v1.30.0. Проект **не аффилирован с Fingersoft Ltd. и не одобрен ею.** Все оригинальные торговые марки и игровые ассеты принадлежат **Fingersoft Ltd.** Исходный код порта распространяется под лицензией [MIT](LICENSE).
