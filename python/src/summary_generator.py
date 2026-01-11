#!/usr/bin/env python3
"""
Генератор summary для транскрипций с поддержкой разбиения на чанки
Использует Ollama с моделью llama3.2:3b для генерации summary
"""

import re
import json
import logging
import requests
from pathlib import Path
from typing import List, Dict, Optional
from datetime import datetime
import yaml

# Настройка логирования
logging.basicConfig(
    level=logging.INFO,
    format='%(asctime)s - %(levelname)s - %(message)s'
)
logger = logging.getLogger(__name__)


class OllamaSummarizer:
    """Класс для генерации summary через Ollama с поддержкой чанков"""
    
    def __init__(self, model: str = "llama3.2:3b", ollama_url: str = "http://localhost:11434", 
                 config_path: Optional[Path] = None):
        """
        Инициализация суммаризатора
        
        Args:
            model: Название модели Ollama (по умолчанию llama3.2:3b)
            ollama_url: URL Ollama сервера
            config_path: Путь к конфигурационному файлу YAML
        """
        self.model = model
        self.ollama_url = ollama_url.rstrip('/')
        self.config = self._load_config(config_path)
        
        # Настройки чанкинга из конфига или по умолчанию
        # Уменьшаем размер чанков, чтобы поместиться в контекстное окно модели
        # Учитываем, что Ollama может использовать 4096 токенов по умолчанию
        chunking_config = self.config.get('chunking', {})
        self.max_chunk_tokens = chunking_config.get('max_tokens', 3000)
        self.overlap_ratio = chunking_config.get('overlap_ratio', 0.1)
        self.min_chunk_size = chunking_config.get('min_chunk_size', 1000)
        
        # Настройки модели
        model_settings = self.config.get('model_settings', {})
        self.temperature = model_settings.get('temperature', 0.3)
        self.top_p = model_settings.get('top_p', 0.9)
        self.num_predict = model_settings.get('num_predict', 3000)
        self.num_ctx = model_settings.get('num_ctx', 128000)
        
        # Промпты
        self.system_prompt = self.config.get('system_prompt', 
            "Ты - профессиональный бизнес-аналитик, который создает качественные структурированные отчеты из транскрипций встреч.")
        self.user_prompt_template = self.config.get('user_prompt_template', 
            "Проанализируй следующую транскрипцию и создай краткое summary:\n\n{transcript}")
        
        # Настройки вывода
        output_config = self.config.get('output', {})
        self.save_chunks = output_config.get('save_chunks', True)
        
        logger.info(f"OllamaSummarizer инициализирован: model={model}, url={ollama_url}")
    
    def _load_config(self, config_path: Optional[Path]) -> Dict:
        """Загрузка конфигурации из YAML файла"""
        default_config = {
            'chunking': {
                'max_tokens': 3000,
                'overlap_ratio': 0.1,
                'min_chunk_size': 1000
            },
            'model_settings': {
                'temperature': 0.3,
                'top_p': 0.9,
                'num_predict': 3000,
                'num_ctx': 8192,
                'model': 'llama3.2:3b'
            },
            'system_prompt': "Ты - профессиональный бизнес-аналитик, который создает качественные структурированные отчеты из транскрипций встреч.",
            'user_prompt_template': "Проанализируй следующую транскрипцию и создай краткое summary:\n\n{transcript}",
            'output': {
                'include_chunk_summaries': True,
                'include_processing_stats': True,
                'format': 'structured_markdown',
                'save_chunks': True
            }
        }
        
        if config_path and config_path.exists():
            try:
                with open(config_path, 'r', encoding='utf-8') as f:
                    config = yaml.safe_load(f)
                    # Объединяем с дефолтными значениями
                    default_config.update(config)
                    logger.info(f"Конфигурация загружена из {config_path}")
            except Exception as e:
                logger.warning(f"Ошибка загрузки конфигурации: {e}, используются значения по умолчанию")
        
        return default_config
    
    def extract_full_text_section(self, markdown_content: str) -> str:
        """
        Извлекает секцию "Полный текст" из markdown файла

        Args:
            markdown_content: Содержимое markdown файла

        Returns:
            Текст из секции "Полный текст"
        """
        # Ищем начало секции "Полный текст"
        # Паттерн для заголовка: ## 📄 Полный текст или ## Полный текст
        # Эмодзи может быть любым или отсутствовать
        pattern = r'##\s*[^\n]*Полный\s+текст\s*\n\n'
        match = re.search(pattern, markdown_content, re.IGNORECASE | re.MULTILINE)
        
        if not match:
            logger.warning("Секция 'Полный текст' не найдена, используем весь текст")
            return markdown_content
        
        # Находим начало текста после заголовка
        start_pos = match.end()
        
        # Ищем следующий заголовок уровня 2 (##) или конец файла
        next_header_pattern = r'\n##\s+'
        next_match = re.search(next_header_pattern, markdown_content[start_pos:])
        
        if next_match:
            end_pos = start_pos + next_match.start()
            full_text = markdown_content[start_pos:end_pos].strip()
        else:
            # Если следующего заголовка нет, берем до конца файла
            full_text = markdown_content[start_pos:].strip()
        
        logger.info(f"Извлечено {len(full_text)} символов из секции 'Полный текст'")
        return full_text
    
    def split_into_chunks(self, text: str) -> List[Dict[str, any]]:
        """
        Разбивает текст на чанки с учетом перекрытия
        
        Args:
            text: Текст для разбиения
            
        Returns:
            Список словарей с чанками и метаданными
        """
        # Простая оценка токенов: примерно 1 токен = 4 символа для русского текста
        # Это приблизительная оценка, но достаточная для наших целей
        chars_per_token = 4
        max_chunk_chars = self.max_chunk_tokens * chars_per_token
        overlap_chars = int(max_chunk_chars * self.overlap_ratio)
        
        chunks = []
        text_length = len(text)
        
        if text_length <= max_chunk_chars:
            # Текст помещается в один чанк
            chunks.append({
                'id': 1,
                'text': text,
                'start': 0,
                'end': text_length,
                'overlap_start': None,
                'overlap_end': None
            })
            logger.info(f"Текст разбит на 1 чанк (длина: {text_length} символов)")
            return chunks
        
        # Разбиваем на чанки с перекрытием
        start = 0
        chunk_id = 1
        
        while start < text_length:
            # Определяем конец текущего чанка
            end = min(start + max_chunk_chars, text_length)
            
            # Если это не последний чанк, добавляем перекрытие
            if end < text_length:
                # Пытаемся найти границу предложения для более естественного разбиения
                # Ищем точку, восклицательный или вопросительный знак с пробелом после
                sentence_end = re.search(r'[.!?]\s+', text[end-overlap_chars:end])
                if sentence_end:
                    end = end - overlap_chars + sentence_end.end()
            
            chunk_text = text[start:end]
            
            # Определяем перекрытия
            overlap_start = None
            overlap_end = None
            if chunk_id > 1:
                overlap_start = 0
            if end < text_length:
                overlap_end = len(chunk_text)
            
            chunks.append({
                'id': chunk_id,
                'text': chunk_text,
                'start': start,
                'end': end,
                'overlap_start': overlap_start,
                'overlap_end': overlap_end
            })
            
            # Переходим к следующему чанку с учетом перекрытия
            if end < text_length:
                start = end - overlap_chars
                # Убеждаемся, что не ушли назад
                if start <= chunks[-2]['end'] if len(chunks) > 1 else 0:
                    start = chunks[-1]['start'] + max_chunk_chars - overlap_chars
            else:
                break
            
            chunk_id += 1
        
        logger.info(f"Текст разбит на {len(chunks)} чанков")
        return chunks
    
    def generate_chunk_summary(self, chunk_text: str, chunk_id: int) -> str:
        """
        Генерирует summary для одного чанка через Ollama
        
        Args:
            chunk_text: Текст чанка
            chunk_id: ID чанка
            
        Returns:
            Сгенерированное summary
        """
        logger.info(f"Генерация summary для чанка {chunk_id}...")
        
        # Формируем промпт для чанка
        chunk_prompt = f"Создай краткое summary следующего фрагмента транскрипции встречи. Выдели ключевые моменты, темы и важную информацию:\n\n{chunk_text}"
        
        try:
            response = requests.post(
                f"{self.ollama_url}/api/generate",
                json={
                    "model": self.model,
                    "prompt": chunk_prompt,
                    "system": self.system_prompt,
                    "stream": False,
                    "options": {
                        "temperature": self.temperature,
                        "top_p": self.top_p,
                        "num_predict": self.num_predict,
                        "num_ctx": self.num_ctx  # Устанавливаем размер контекста
                    }
                },
                timeout=300  # 5 минут таймаут
            )
            
            response.raise_for_status()
            result = response.json()
            
            summary = result.get('response', '').strip()
            logger.info(f"Summary для чанка {chunk_id} сгенерирован (длина: {len(summary)} символов)")
            return summary
            
        except requests.exceptions.RequestException as e:
            logger.error(f"Ошибка при генерации summary для чанка {chunk_id}: {e}")
            raise
    
    def generate_final_summary(self, chunk_summaries: List[str]) -> str:
        """
        Генерирует финальное summary на основе всех чанков
        
        Args:
            chunk_summaries: Список summary для каждого чанка
            
        Returns:
            Финальное summary
        """
        logger.info("Генерация финального summary на основе всех чанков...")
        
        # Объединяем все summary чанков
        combined_summaries = "\n\n".join([
            f"### Summary чанка {i+1}\n{summary}"
            for i, summary in enumerate(chunk_summaries)
        ])
        
        # Формируем промпт для финального summary
        final_prompt = f"""На основе следующих summary отдельных частей транскрипции встречи, создай единое структурированное summary в формате Markdown.

SUMMARY ЧАСТЕЙ:
{combined_summaries}

Создай финальное summary со следующими разделами:

## Основные темы обсуждения
Перечисли ключевые темы, которые обсуждались

## Ключевые выводы и решения
Важные выводы, решения, консенсус

## Цели и задачи
Поставленные цели и задачи, если они были определены

## Действия и следующие шаги
Конкретные действия, ответственные, сроки (если упоминались)

## Важные детали и цифры
Ключевые данные, метрики, факты, цифры

## Открытые вопросы
Нерешенные вопросы, требующие дальнейшего обсуждения

Отвечай на русском языке. Будь лаконичным но информативным."""
        
        try:
            response = requests.post(
                f"{self.ollama_url}/api/generate",
                json={
                    "model": self.model,
                    "prompt": final_prompt,
                    "system": self.system_prompt,
                    "stream": False,
                    "options": {
                        "temperature": self.temperature,
                        "top_p": self.top_p,
                        "num_predict": self.num_predict * 2,  # Больше токенов для финального summary
                        "num_ctx": self.num_ctx  # Устанавливаем размер контекста
                    }
                },
                timeout=600  # 10 минут таймаут
            )
            
            response.raise_for_status()
            result = response.json()
            
            final_summary = result.get('response', '').strip()
            logger.info(f"Финальное summary сгенерировано (длина: {len(final_summary)} символов)")
            return final_summary
            
        except requests.exceptions.RequestException as e:
            logger.error(f"Ошибка при генерации финального summary: {e}")
            raise
    
    def generate_summary_from_markdown(self, markdown_path: Path) -> Dict[str, any]:
        """
        Генерирует summary из markdown файла транскрипции
        
        Args:
            markdown_path: Путь к markdown файлу с транскрипцией
            
        Returns:
            Словарь с результатами: summary, chunk_summaries, stats
        """
        logger.info(f"Обработка файла: {markdown_path}")
        
        # Читаем markdown файл
        try:
            with open(markdown_path, 'r', encoding='utf-8') as f:
                markdown_content = f.read()
        except Exception as e:
            logger.error(f"Ошибка чтения файла {markdown_path}: {e}")
            raise
        
        # Извлекаем секцию "Полный текст"
        full_text = self.extract_full_text_section(markdown_content)
        
        if not full_text:
            raise ValueError("Секция 'Полный текст' пуста или не найдена")
        
        # Разбиваем на чанки
        chunks = self.split_into_chunks(full_text)
        
        # Генерируем summary для каждого чанка
        chunk_summaries = []
        chunk_data_list = []  # Сохраняем данные о чанках для сохранения
        
        for chunk in chunks:
            try:
                summary = self.generate_chunk_summary(chunk['text'], chunk['id'])
                chunk_summaries.append(summary)
                
                # Сохраняем данные чанка
                chunk_data_list.append({
                    'id': chunk['id'],
                    'text': chunk['text'],
                    'summary': summary,
                    'start': chunk['start'],
                    'end': chunk['end'],
                    'length': len(chunk['text'])
                })
            except Exception as e:
                logger.error(f"Ошибка при обработке чанка {chunk['id']}: {e}")
                # Продолжаем с другими чанками
                continue
        
        if not chunk_summaries:
            raise ValueError("Не удалось сгенерировать summary ни для одного чанка")
        
        # Генерируем финальное summary
        final_summary = self.generate_final_summary(chunk_summaries)
        
        # Формируем результат
        result = {
            'final_summary': final_summary,
            'chunk_summaries': chunk_summaries,
            'chunks_data': chunk_data_list,  # Добавляем данные о чанках
            'chunks_count': len(chunks),
            'total_chars': len(full_text),
            'timestamp': datetime.now().isoformat()
        }
        
        logger.info(f"Summary успешно сгенерирован: {len(chunks)} чанков, финальное summary: {len(final_summary)} символов")
        return result
    
    def save_summary(self, summary_data: Dict[str, any], output_path: Path, 
                     save_chunks: bool = True):
        """
        Сохраняет summary в файл
        
        Args:
            summary_data: Данные summary
            output_path: Путь для сохранения
            save_chunks: Сохранять ли чанки в отдельные файлы
        """
        try:
            # Сохраняем финальное summary
            with open(output_path, 'w', encoding='utf-8') as f:
                f.write(summary_data['final_summary'])
            
            logger.info(f"Summary сохранен: {output_path}")
            
            # Сохраняем метаданные
            metadata_path = output_path.with_suffix('.metadata.json')
            with open(metadata_path, 'w', encoding='utf-8') as f:
                json.dump({
                    'chunks_count': summary_data['chunks_count'],
                    'total_chars': summary_data['total_chars'],
                    'timestamp': summary_data['timestamp']
                }, f, ensure_ascii=False, indent=2)
            
            # Сохраняем чанки, если они есть и включено сохранение
            if save_chunks and 'chunks_data' in summary_data:
                self._save_chunks(summary_data['chunks_data'], output_path)
            
        except Exception as e:
            logger.error(f"Ошибка сохранения summary: {e}")
            raise
    
    def _save_chunks(self, chunks_data: List[Dict], output_path: Path):
        """
        Сохраняет чанки в отдельные файлы и общий файл с чанками
        
        Args:
            chunks_data: Список данных о чанках
            output_path: Базовый путь для сохранения
        """
        try:
            # Создаем директорию для чанков
            chunks_dir = output_path.parent / f"{output_path.stem}_chunks"
            chunks_dir.mkdir(exist_ok=True)
            
            # Сохраняем общий файл со всеми чанками
            chunks_file = chunks_dir / f"{output_path.stem}_all_chunks.md"
            with open(chunks_file, 'w', encoding='utf-8') as f:
                f.write(f"# Чанки транскрипции\n\n")
                f.write(f"Всего чанков: {len(chunks_data)}\n\n")
                f.write("---\n\n")
                
                for chunk in chunks_data:
                    f.write(f"## Чанк {chunk['id']}\n\n")
                    f.write(f"**Позиция:** {chunk['start']}-{chunk['end']} символов\n")
                    f.write(f"**Длина:** {chunk['length']} символов\n\n")
                    f.write("### Исходный текст:\n\n")
                    f.write(f"{chunk['text']}\n\n")
                    f.write("### Summary:\n\n")
                    f.write(f"{chunk['summary']}\n\n")
                    f.write("---\n\n")
            
            logger.info(f"Чанки сохранены в: {chunks_file}")
            
            # Сохраняем каждый чанк в отдельный файл
            for chunk in chunks_data:
                chunk_file = chunks_dir / f"chunk_{chunk['id']:03d}.md"
                with open(chunk_file, 'w', encoding='utf-8') as f:
                    f.write(f"# Чанк {chunk['id']}\n\n")
                    f.write(f"**Позиция:** {chunk['start']}-{chunk['end']} символов\n")
                    f.write(f"**Длина:** {chunk['length']} символов\n\n")
                    f.write("## Исходный текст\n\n")
                    f.write(f"{chunk['text']}\n\n")
                    f.write("## Summary\n\n")
                    f.write(f"{chunk['summary']}\n")
                
                # Также сохраняем summary отдельно
                summary_file = chunks_dir / f"chunk_{chunk['id']:03d}_summary.md"
                with open(summary_file, 'w', encoding='utf-8') as f:
                    f.write(f"# Summary чанка {chunk['id']}\n\n")
                    f.write(f"{chunk['summary']}\n")
            
            logger.info(f"Сохранено {len(chunks_data)} чанков в {chunks_dir}")
            
        except Exception as e:
            logger.error(f"Ошибка сохранения чанков: {e}")
            # Не прерываем выполнение, если не удалось сохранить чанки
    
    def generate_structured_report(self, transcript_text: str) -> Dict[str, any]:
        """
        Генерирует структурированный отчет из текста транскрипции
        (для обратной совместимости с audio_processor.py)
        
        Args:
            transcript_text: Текст транскрипции
            
        Returns:
            Словарь с результатами
        """
        # Извлекаем секцию "Полный текст" если это markdown
        full_text = self.extract_full_text_section(transcript_text)
        
        # Разбиваем на чанки
        chunks = self.split_into_chunks(full_text)
        
        # Генерируем summary для каждого чанка
        chunk_summaries = []
        chunk_data_list = []
        
        for chunk in chunks:
            try:
                summary = self.generate_chunk_summary(chunk['text'], chunk['id'])
                chunk_summaries.append(summary)
                
                # Сохраняем данные чанка
                chunk_data_list.append({
                    'id': chunk['id'],
                    'text': chunk['text'],
                    'summary': summary,
                    'start': chunk['start'],
                    'end': chunk['end'],
                    'length': len(chunk['text'])
                })
            except Exception as e:
                logger.error(f"Ошибка при обработке чанка {chunk['id']}: {e}")
                continue
        
        if not chunk_summaries:
            raise ValueError("Не удалось сгенерировать summary ни для одного чанка")
        
        # Генерируем финальное summary
        final_summary = self.generate_final_summary(chunk_summaries)
        
        return {
            'final_summary': final_summary,
            'chunk_summaries': chunk_summaries,
            'chunks_data': chunk_data_list,
            'chunks_count': len(chunks),
            'total_chars': len(full_text),
            'timestamp': datetime.now().isoformat()
        }
    
    def save_structured_report(self, report_data: Dict[str, any], output_path: Path,
                              save_chunks: bool = True):
        """
        Сохраняет структурированный отчет
        (для обратной совместимости с audio_processor.py)
        
        Args:
            report_data: Данные отчета
            output_path: Путь для сохранения
            save_chunks: Сохранять ли чанки в отдельные файлы
        """
        self.save_summary(report_data, output_path, save_chunks=save_chunks)


def main():
    """CLI интерфейс для генерации summary"""
    import argparse
    
    parser = argparse.ArgumentParser(description='Генерация summary из транскрипции')
    parser.add_argument('input', type=Path, help='Путь к markdown файлу с транскрипцией')
    parser.add_argument('-o', '--output', type=Path, help='Путь для сохранения summary (по умолчанию: input.summary.md)')
    parser.add_argument('-m', '--model', default='llama3.2:3b', help='Модель Ollama (по умолчанию: llama3.2:3b)')
    parser.add_argument('-u', '--ollama-url', default='http://localhost:11434', help='URL Ollama сервера')
    parser.add_argument('-c', '--config', type=Path, help='Путь к конфигурационному файлу YAML')
    
    args = parser.parse_args()
    
    # Определяем путь для сохранения
    if args.output:
        output_path = args.output
    else:
        output_path = args.input.with_suffix('.summary.md')
    
    # Создаем суммаризатор
    summarizer = OllamaSummarizer(
        model=args.model,
        ollama_url=args.ollama_url,
        config_path=args.config
    )
    
    # Генерируем summary
    try:
        result = summarizer.generate_summary_from_markdown(args.input)
        # Используем настройку из конфига для сохранения чанков
        summarizer.save_summary(result, output_path, save_chunks=summarizer.save_chunks)
        print(f"✓ Summary успешно сгенерирован: {output_path}")
        print(f"  Чанков обработано: {result['chunks_count']}")
        print(f"  Длина финального summary: {len(result['final_summary'])} символов")
        if summarizer.save_chunks and 'chunks_data' in result:
            chunks_dir = output_path.parent / f"{output_path.stem}_chunks"
            print(f"  Чанки сохранены в: {chunks_dir}")
    except Exception as e:
        logger.error(f"Ошибка: {e}")
        return 1
    
    return 0


if __name__ == '__main__':
    exit(main())
