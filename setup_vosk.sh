#!/bin/bash
#
# Скрипт для установки Vosk и русской модели
#

set -e

GREEN='\033[0;32m'
BLUE='\033[0;34m'
YELLOW='\033[1;33m'
NC='\033[0m'

echo -e "${BLUE}🔧 Установка Vosk для транскрипции${NC}"
echo ""

# Проверка Python
if ! command -v python3 &> /dev/null; then
    echo -e "${YELLOW}❌ Python3 не найден${NC}"
    exit 1
fi

# Установка Vosk
echo -e "${BLUE}📦 Установка библиотеки Vosk...${NC}"
cd python

if [ -d "venv" ]; then
    source venv/bin/activate
elif [ -d "../venv" ]; then
    source ../venv/bin/activate
fi

pip install vosk 2>&1 | grep -v "already satisfied" || true

echo -e "${GREEN}✅ Vosk установлен${NC}"
echo ""

# Проверка модели
MODEL_DIR="$HOME/vosk-models"
MODEL_NAME="vosk-model-small-ru-0.22"
MODEL_URL="https://alphacephei.com/vosk/models/${MODEL_NAME}.zip"
MODEL_PATH="$MODEL_DIR/$MODEL_NAME"

echo -e "${BLUE}📥 Проверка русской модели Vosk...${NC}"

if [ -d "$MODEL_PATH" ]; then
    echo -e "${GREEN}✅ Модель уже установлена: $MODEL_PATH${NC}"
else
    echo -e "${YELLOW}⚠️  Модель не найдена. Скачивание...${NC}"
    
    # Создаем директорию
    mkdir -p "$MODEL_DIR"
    cd "$MODEL_DIR"
    
    # Скачиваем модель
    echo "Скачивание модели (это может занять время)..."
    wget -q --show-progress "$MODEL_URL" -O "${MODEL_NAME}.zip"
    
    # Распаковываем
    echo "Распаковка модели..."
    unzip -q "${MODEL_NAME}.zip"
    rm "${MODEL_NAME}.zip"
    
    echo -e "${GREEN}✅ Модель установлена: $MODEL_PATH${NC}"
fi

echo ""
echo -e "${GREEN}✅ Vosk готов к использованию!${NC}"
echo ""
echo -e "${BLUE}📝 Для использования установите переменную окружения:${NC}"
echo "export VOSK_MODEL_PATH=$MODEL_PATH"
echo ""
echo "Или добавьте в ~/.bashrc:"
echo "echo 'export VOSK_MODEL_PATH=$MODEL_PATH' >> ~/.bashrc"
