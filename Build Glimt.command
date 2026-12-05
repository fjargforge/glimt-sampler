#!/bin/bash
# Двойной клик: скачивает JUCE, собирает Glimt и кладёт Glimt.vst3 в папку output
cd "$(dirname "$0")" || exit 1

echo "=== Glimt: сборка VST3 ==="

if ! xcode-select -p >/dev/null 2>&1; then
    echo "Нужны Xcode Command Line Tools. Сейчас откроется установщик."
    xcode-select --install
    read -r -p "Когда установка закончится, нажми Enter... "
fi

CMAKE="cmake"
if ! command -v cmake >/dev/null 2>&1; then
    CMAKE="$PWD/tools/cmake/CMake.app/Contents/bin/cmake"
    if [ ! -x "$CMAKE" ]; then
        echo "Скачиваю CMake..."
        mkdir -p tools
        curl -L --fail -o tools/cmake.tar.gz \
            https://github.com/Kitware/CMake/releases/download/v3.30.5/cmake-3.30.5-macos-universal.tar.gz || { echo "Не удалось скачать CMake"; read -r; exit 1; }
        tar -xzf tools/cmake.tar.gz -C tools
        mv tools/cmake-3.30.5-macos-universal tools/cmake
        rm -f tools/cmake.tar.gz
    fi
fi

# JUCE лежит не в папке проекта, а в кэше пользователя: замена папки glimt его не стирает,
# и скачивается он один раз на компьютер (curl с полосой прогресса, докачкой и повторами)
JUCE_VER="8.0.4"
JUCE_CACHE="$HOME/Library/Caches/Glimt"
JUCE_DIR="$JUCE_CACHE/JUCE-$JUCE_VER"
if [ ! -f "$JUCE_DIR/CMakeLists.txt" ]; then
    echo "Скачиваю JUCE $JUCE_VER (около 100 МБ, один раз)..."
    mkdir -p "$JUCE_CACHE"
    ZIP="$JUCE_CACHE/JUCE-$JUCE_VER.zip"
    ok=0
    for attempt in 1 2 3 4 5; do
        if curl -L --fail --progress-bar --connect-timeout 20 --speed-limit 1000 --speed-time 30 \
                -C - -o "$ZIP" "https://github.com/juce-framework/JUCE/archive/refs/tags/$JUCE_VER.zip"; then
            ok=1; break
        fi
        echo "Связь оборвалась, пробую ещё раз ($attempt из 5)..."
        sleep 3
    done
    if [ "$ok" != 1 ] || ! unzip -tq "$ZIP" >/dev/null 2>&1; then
        rm -f "$ZIP"
        echo "Не удалось скачать JUCE. Проверь интернет (или VPN) и запусти ещё раз."
        read -r; exit 1
    fi
    echo "Распаковываю JUCE..."
    rm -rf "$JUCE_CACHE/tmp" && mkdir -p "$JUCE_CACHE/tmp"
    unzip -q "$ZIP" -d "$JUCE_CACHE/tmp" || { echo "Не удалось распаковать JUCE"; read -r; exit 1; }
    rm -rf "$JUCE_DIR"
    mv "$JUCE_CACHE/tmp/JUCE-$JUCE_VER" "$JUCE_DIR"
    rm -rf "$JUCE_CACHE/tmp" "$ZIP"
fi

echo "Собираю..."
"$CMAKE" -B build -DCMAKE_BUILD_TYPE=Release -DFETCHCONTENT_SOURCE_DIR_JUCE="$JUCE_DIR" || { echo "Ошибка настройки"; read -r; exit 1; }
"$CMAKE" --build build --config Release -j "$(sysctl -n hw.ncpu)" || { echo "Ошибка сборки, пришли текст выше"; read -r; exit 1; }

rm -rf output
mkdir -p output
cp -R build/Glimt_artefacts/Release/VST3/Glimt.vst3 output/
codesign --force --deep --sign - output/Glimt.vst3 >/dev/null 2>&1

echo ""
echo "Готово: output/Glimt.vst3"
echo "Закинь его в ~/Library/Audio/Plug-Ins/VST3/ и сделай Re-scan в REAPER."
open output
read -r -p "Нажми Enter, чтобы закрыть окно... "
