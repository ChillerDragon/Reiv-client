# REIV Client

REIV — модифицированный клиент на базе [DDNet 20.3](https://github.com/ddnet/ddnet/commit/b25971f3b19d7dac5a46e78217dd42e1515e3213). Это независимый проект. Текущая версия клиента — **0.27 Alpha**, предварительная сборка для Windows x64.

В REIV переработаны меню, игровой интерфейс и профили. Есть настраиваемые индикаторы, колёса команд, эффекты и оформление чата.

## Установка

1. Откройте **Releases** и скачайте `REIV-0.27-alpha-Windows-x64.zip`.
2. Распакуйте архив целиком в отдельную папку.
3. Запустите `DDNet.exe` из этой папки. Сохраните рядом каталог `data` и библиотеки DLL.

Используйте отдельную копию настроек, если одновременно играете через другой клиент DDNet. Приложение может обращаться к сервисам DDNet и REIV. Авторизация, профили, синхронизация и обновления зависят от внешних сервисов. Работа этих функций в предварительной сборке не гарантирована. Серверная часть сервисов REIV в этот репозиторий не входит.

## Сборка под Windows x64

Нужны Git, Visual Studio 2022 с инструментами C++ и Windows SDK, CMake, Ninja, Python 3 и Rust с Cargo для MSVC. Для Vulkan может потребоваться Vulkan SDK. Откройте x64 Native Tools Command Prompt в корне клонированного репозитория.

```bat
git submodule update --init --recursive
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCLIENT=ON -DSERVER=OFF -DTOOLS=OFF -DDOWNLOAD_GTEST=OFF -DPREFER_BUNDLED_LIBS=ON -DDISCORD=ON -DSTEAM=OFF -DVIDEORECORDER=ON -DVULKAN=ON
cmake --build build --target game-client
```

Если Vulkan SDK недоступен, можно выбрать `-DVULKAN=OFF`. Для запуска используйте `build\DDNet.exe` вместе с ресурсами. Архив исходников с GitHub не содержит содержимое подмодуля. Для сборки рекомендуется Git-клон.

[Инструкции исходного проекта](DDNET-README.md) · [Сборка](docs/BUILDING.md) · [Лицензии](license.txt) · [Сторонние компоненты](THIRD_PARTY.md)

## Происхождение

Исходники изменены относительно DDNet. Авторы исходной игры и движка указаны в [license.txt](license.txt). Сохранены уведомления об авторских правах и лицензиях в каталогах ресурсов и библиотек.
