#!/bin/bash

# Quick Build Script for Audio System with Mixer
# Author: AI Audio Summarizer Project

echo "=========================================="
echo "  Audio System Build Script"
echo "=========================================="

PROJECT_DIR="/home/yatogodfree/Projects/summarization/cpp"
BUILD_DIR="/home/yatogodfree/Projects/summarization/build"
BIN_DIR="$PROJECT_DIR/bin"

# Создание директорий
mkdir -p "$BUILD_DIR"
mkdir -p "$BIN_DIR"

cd "$PROJECT_DIR"

echo ""
echo "[1/3] Сборка аудио системы с микшером через CMake..."

# Сборка через CMake
cd "$BUILD_DIR"
if cmake .. && make; then
    echo ""
    echo "[OK] Сборка завершена успешно!"
else
    echo ""
    echo "[ERROR] Ошибка сборки через CMake. Пробуем прямую сборку..."
    cd "$PROJECT_DIR"
    if make clean && make; then
        echo "[OK] Прямая сборка завершена успешно!"
    else
        echo "[ERROR] Ошибка сборки. Проверьте зависимости."
        echo "Установите зависимости: sudo apt-get install libpulse-dev libboost-all-dev"
        exit 1
    fi
fi

echo ""
echo "[2/3] Копирование исполняемых файлов..."

# Копирование исполняемых файлов
cp "$BUILD_DIR/audio_mixer_example" "$BIN_DIR/" 2>/dev/null || echo "[WARNING] audio_mixer_example не скопирован"
cp "$BUILD_DIR/duplex_audio_capture" "$BIN_DIR/" 2>/dev/null || echo "[WARNING] duplex_audio_capture не скопирован"
cp "$BUILD_DIR/audio_capture" "$BIN_DIR/" 2>/dev/null || echo "[WARNING] audio_capture не скопирован"

echo ""
echo "[3/3] Проверка исполняемых файлов..."

# Проверка наличия исполняемых файлов
if [ -f "$BIN_DIR/audio_mixer_example" ]; then
    echo "[OK] audio_mixer_example создан"
else
    echo "[ERROR] audio_mixer_example не найден"
fi

if [ -f "$BIN_DIR/duplex_audio_capture" ]; then
    echo "[OK] duplex_audio_capture создан"
else
    echo "[WARNING] duplex_audio_capture не найден"
fi

if [ -f "$BIN_DIR/audio_capture" ]; then
    echo "[OK] audio_capture создан"
else
    echo "[WARNING] audio_capture не найден"
fi

echo ""
echo "=========================================="
echo "  Сборка завершена!"
echo "=========================================="
echo ""
echo "Исполняемые файлы:"
echo "  - $BIN_DIR/audio_mixer_example"
echo "  - $BIN_DIR/duplex_audio_capture"
echo "  - $BIN_DIR/audio_capture"
echo ""
echo "Использование:"
echo "  # Тест микшера"
echo "  $BIN_DIR/audio_mixer_example"
echo ""
echo "  # Использование скрипта audio_recorder.sh"
echo "  ./audio_recorder.sh --duplex -i 1 -o 2 --input-file mic.wav --output-file speakers.wav --mixed-file mixed.wav --enable-mixer -t 10"
echo ""
echo "  # Показать устройства"
echo "  ./audio_recorder.sh --list"
