#!/bin/bash
#
# Скрипт для транскрипции и создания summary для refiment_mixed_stereo.wav
#

set -e  # Остановка при ошибке

# Цвета для вывода
GREEN='\033[0;32m'
BLUE='\033[0;34m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# Путь к проекту
PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
AUDIO_FILE="$PROJECT_ROOT/output/refiment_mixed_stereo/refiment_mixed_stereo.wav"
PYTHON_DIR="$PROJECT_ROOT/python"
OUTPUT_DIR="$PROJECT_ROOT/output/refiment_mixed_stereo"

echo -e "${BLUE}🎤 Обработка аудио: refiment_mixed_stereo.wav${NC}"
echo ""

# Проверка существования файла
if [ ! -f "$AUDIO_FILE" ]; then
    echo -e "${YELLOW}⚠️  Файл не найден: $AUDIO_FILE${NC}"
    echo "Проверьте путь к файлу"
    exit 1
fi

echo -e "${GREEN}✅ Файл найден: $AUDIO_FILE${NC}"
echo ""

# Переход в директорию Python
cd "$PYTHON_DIR"

# Проверка виртуального окружения
if [ -d "venv" ]; then
    echo -e "${BLUE}📦 Активация виртуального окружения...${NC}"
    source venv/bin/activate
elif [ -d "../venv" ]; then
    echo -e "${BLUE}📦 Активация виртуального окружения...${NC}"
    source ../venv/bin/activate
fi

# Параметры по умолчанию
TRANSCRIPTION_ENGINE="${TRANSCRIPTION_ENGINE:-whisper_openai}"
WHISPER_MODEL="${WHISPER_MODEL:-large-v3}"
OLLAMA_MODEL="${OLLAMA_MODEL:-llama3.2:3b}"
OLLAMA_URL="${OLLAMA_URL:-http://localhost:11434}"
CONFIG_PATH="${CONFIG_PATH:-../config/enhanced_summary_config.yaml}"

echo -e "${BLUE}⚙️  Параметры:${NC}"
echo "  Движок транскрипции: $TRANSCRIPTION_ENGINE"
echo "  Модель Whisper: $WHISPER_MODEL"
echo "  Модель Ollama: $OLLAMA_MODEL"
echo "  Ollama URL: $OLLAMA_URL"
echo ""

# Запуск обработки
echo -e "${GREEN}🚀 Начало обработки...${NC}"
echo ""

python src/audio_processor.py "$AUDIO_FILE" \
    --transcription-engine "$TRANSCRIPTION_ENGINE" \
    --whisper-model "$WHISPER_MODEL" \
    --ollama-model "$OLLAMA_MODEL" \
    --ollama-url "$OLLAMA_URL" \
    --config "$CONFIG_PATH" \
    --output-dir "$OUTPUT_DIR"

echo ""
echo -e "${GREEN}✅ Обработка завершена!${NC}"
echo ""
echo -e "${BLUE}📁 Результаты сохранены в:${NC}"
echo "  $OUTPUT_DIR"
echo ""
echo -e "${BLUE}📄 Файлы:${NC}"
echo "  - refiment_mixed_stereo.md (транскрипция)"
echo "  - refiment_mixed_stereo.report.md (структурированный отчет)"
echo "  - refiment_mixed_stereo.wav (копия аудио)"
echo ""
