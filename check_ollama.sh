#!/bin/bash
#
# Скрипт для проверки и установки модели llama3.2:3b в Ollama
#

GREEN='\033[0;32m'
BLUE='\033[0;34m'
YELLOW='\033[1;33m'
RED='\033[0;31m'
NC='\033[0m'

echo -e "${BLUE}🔍 Проверка Ollama и модели llama3.2:3b${NC}"
echo ""

# Проверка Ollama
if ! command -v ollama &> /dev/null; then
    echo -e "${RED}❌ Ollama не установлен${NC}"
    echo "Установите Ollama: https://ollama.ai"
    exit 1
fi

echo -e "${GREEN}✅ Ollama установлен${NC}"

# Проверка запущенного сервера
if ! curl -s http://localhost:11434/api/tags > /dev/null 2>&1; then
    echo -e "${YELLOW}⚠️  Ollama сервер не запущен${NC}"
    echo "Запустите: ollama serve"
    exit 1
fi

echo -e "${GREEN}✅ Ollama сервер запущен${NC}"
echo ""

# Проверка модели
echo -e "${BLUE}📋 Список установленных моделей:${NC}"
ollama list

echo ""
if ollama list | grep -q "llama3.2:3b"; then
    echo -e "${GREEN}✅ Модель llama3.2:3b уже установлена${NC}"
else
    echo -e "${YELLOW}⚠️  Модель llama3.2:3b не найдена${NC}"
    echo ""
    echo -e "${BLUE}📥 Установка модели llama3.2:3b...${NC}"
    echo "Это может занять некоторое время..."
    ollama pull llama3.2:3b
    echo ""
    echo -e "${GREEN}✅ Модель установлена${NC}"
fi

echo ""
echo -e "${GREEN}✅ Готово к использованию!${NC}"
