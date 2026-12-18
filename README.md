# OpenBonk NX (Nintendo Switch)

Порт Android-версии **OpenBonk** (Unity `2023.2.22f1` / IL2CPP `arm64-v8a`) на **Nintendo Switch** (Horizon OS) на базе загрузчика `bouncemasters_nx`.

> **Важно:** репозиторий содержит только код загрузчика и патчи. Игровые файлы (`.so` и `assets/`) в него не входят — их нужно взять из собственной копии Android APK OpenBonk.

---

## Что работает

- Запуск 3D-сцены и основной геймплей
- Звук (FMOD / OpenSL)
- Расширенная GPU-арена (`640 MB`) и overcommit-память (`768 MB` pool) для длинных забегов без вылетов по OOM
- Оптимизация под Switch: разрешение `854×480` (или `960×540`), отключены тени, MSAA и мягкие частицы, добавлен кратковременный авто-буст CPU на загрузках сцен
- Полная поддержка геймпада (D-Pad и левый стик в меню, правый стик на камеру) + тачскрин в портативе, экранный курсор убран

## Известные ограничения

- **Пауза на `+`** в геймплее пока требует доработки (не срабатывает в части экранов)
- **Сохранения (`PlayerPrefs`)** пока отключены (в Unity 2023.2 используется `ManagedSpanWrapper&`)
- Watchdog (`diag_watchdog_start()`) отключён во избежание зависаний системы

---

## Управление

| Кнопка / Стик | Действие |
| :--- | :--- |
| Левый стик / D-Pad | Движение и навигация в меню |
| Правый стик | Камера (без инверсии по Y) |
| **A** | Действие (сундук, кувшин, портал) и подтверждение в меню |
| **B** | Отмена / Назад |
| **ZR** | Прыжок |
| **ZL** | Скольжение / способность |
| **+** | Пауза *(в доработке)* |
| **X / Y** | Не назначены |
| Тачскрин | Работает в портативном режиме |

---

## Где взять файлы

1. **`openbonk_nx.nro`**
   - Открой этот репозиторий на GitHub → вкладка **Actions** → последний успешный запуск сборки → раздел **Artifacts**.
   - Скачай архив и достань из него файл `openbonk_nx.nro`.

2. **`libmain.so`, `libunity.so`, `libil2cpp.so` и папка `assets/`**
   - Возьми Android `.apk` файл **OpenBonk** (`com.megabonk.nativeport.splittest`, `arm64-v8a`), собранный из [martin2844/OpenBonk](https://github.com/martin2844/OpenBonk).
   - Переименуй `.apk` в `.zip` (или открой любым архиватором) и распакуй нужные файлы:
     - `lib/arm64-v8a/libmain.so`
     - `lib/arm64-v8a/libunity.so`
     - `lib/arm64-v8a/libil2cpp.so`
     - всю папку `assets/` целиком (в ней должна быть `bin/Data/Managed/Metadata/global-metadata.dat`)

   *Если у тебя split-архив (`.apks` / `.xapk`), то `.so`-файлы лежат внутри `split_config.arm64_v8a.apk`, а папка `assets/` — внутри `base.apk`.*

---

## Установка на SD-карту Switch

Создай папку `sdmc:/switch/openbonk_nx/` и сложи туда файлы так:

```text
sdmc:/switch/openbonk_nx/
├── openbonk_nx.nro
├── libmain.so
├── libunity.so
├── libil2cpp.so
└── assets/
    └── bin/
        └── Data/
            └── Managed/
                └── Metadata/
                    └── global-metadata.dat
```

---

## Запуск

1. Запускай **строго через Title Override** — зажми **`R`** и открой любую установленную игру, чтобы зайти в Homebrew Menu с полным доступом к оперативной памяти (~3.1 ГБ).
   *(В режиме Альбома / Applet Mode игра не запустится из-за нехватки памяти.)*
2. Выбери `openbonk_nx` и запусти.

### Совет для стабильного FPS
В портативе игра хорошо идёт на `854×480` / `960×540`. Если хочется ещё более плавного кадра и быстрых загрузок, можно задать в **`sys-clk`** профиль для донорной игры:
- **CPU:** `1581 MHz`
- **GPU:** `460 MHz`
- **MEM:** `1600 MHz`

---

## Сборка из исходников

Сборка настроена через GitHub Actions (или локально с установленным `devkitPro` / `devkitA64` / `libnx`):

```bash
make -j$(nproc)
```

### Основные файлы в `source/`

- `config.h` — настройки сборки (`DEBUG_LOG`, `OB_BRINGUP`, разрешение `BM_FORCE_SCREEN_W` / `BM_FORCE_SCREEN_H`)
- `main.c` — инициализация системы, overcommit-памяти (`oc_setup`), загрузка `.so`, отключение `cpu_boost(0)` перед игровым циклом
- `bm_offsets.h` и `bm_patches.c` — адреса и патчи для `libunity.so` (включая `Choreographer`, `WaitVSync`, звук FMOD/OpenSL)
- `bm_managed.h` — адреса функций в `libil2cpp.so` (`Time`, `Screen`, `Input`, `MyInputManager`)
- `bm_input.c` — маппинг кнопок/стиков/D-Pad, отключение теней/MSAA/мягких частиц и авто-буст CPU на загрузках
- `nx_pointer.c` — обработка тачскрина (экранный курсор отключён)
- `android_native_unity.c` — настройка `NWindow` и связь с `nx_pointer`
- `bm_gpuarena.c` — выделенная GPU-арена (`640 MB`)
- `libc_shim.c` — обёртки файловой системы и кэш чтения с SD-карты
- `diag.c` — диагностика и запись логов (`debug.log`, `stall.log`)
