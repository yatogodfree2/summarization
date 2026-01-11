#!/usr/bin/env python3
"""
Unified pipeline: Транскрипция аудио + генерация структурированного отчета
"""

import sys
import argparse
from pathlib import Path
import json
import logging
from datetime import datetime
import subprocess
import tempfile
import os
import shutil

# Импортируем наши модули
try:
    from transcribe_audio_enhanced import EnhancedTranscriber
    ENHANCED_TRANSCRIBER_AVAILABLE = True
except ImportError:
    try:
        from transcribe_audio import WhisperTranscriber
        ENHANCED_TRANSCRIBER_AVAILABLE = False
    except ImportError:
        raise ImportError("Не удалось импортировать модуль транскрипции")
from summary_generator import OllamaSummarizer

# Настройка логирования
logging.basicConfig(
    level=logging.INFO,
    format='%(asctime)s - %(levelname)s - %(message)s'
)
logger = logging.getLogger(__name__)

class AudioProcessor:
    def __init__(self, 
                 whisper_model='base', 
                 ollama_model='mistral', 
                 ollama_url='http://localhost:11434', 
                 config_path=None,
                 transcription_engine='whisper_openai',
                 openai_api_key=None,
                 use_postprocessing=True):
        """
        Инициализация процессора аудио
        
        Args:
            whisper_model: название модели (для обратной совместимости)
            ollama_model: Ollama модель для суммаризации
            ollama_url: URL Ollama API
            config_path: путь к конфигурации
            transcription_engine: движок транскрипции ('whisper_cpp', 'whisper_openai', 'vosk', 'openai_api')
            openai_api_key: API ключ OpenAI (для openai_api движка)
            use_postprocessing: использовать ли постобработку
        """
        self.whisper_model = whisper_model
        self.ollama_model = ollama_model
        self.ollama_url = ollama_url
        self.config_path = config_path
        self.transcription_engine = transcription_engine
        self.openai_api_key = openai_api_key
        self.use_postprocessing = use_postprocessing
        
        # Инициализируем компоненты
        try:
            if ENHANCED_TRANSCRIBER_AVAILABLE:
                # Используем улучшенный транскрибер
                self.transcriber = EnhancedTranscriber(
                    engine=transcription_engine,
                    model_name=whisper_model,
                    language='ru',
                    n_threads=8,
                    openai_api_key=openai_api_key,
                    use_postprocessing=use_postprocessing
                )
                logger.info(f"Улучшенный транскрибер инициализирован (движок: {transcription_engine}, модель: {whisper_model})")
            else:
                # Fallback на старый транскрибер
                self.transcriber = WhisperTranscriber(whisper_model)
                logger.info(f"Whisper транскрибер инициализирован (модель: {whisper_model})")
        except Exception as e:
            logger.error(f"Ошибка инициализации транскрибера: {e}")
            raise
        
        # Ollama суммаризатор будем инициализировать позже, после транскрипции
        self.summarizer = None
    
    def process_audio_file(self, audio_path: Path, output_dir: Path = None) -> dict:
        """
        Полная обработка аудиофайла: транскрипция + структурированный отчет
        """
        if not audio_path.exists():
            raise FileNotFoundError(f"Аудиофайл не найден: {audio_path}")
        
        # Определяем директорию для вывода
        if output_dir is None:
            # Создаем директорию output с именем аудиофайла (вне папки build)
            project_root = Path(__file__).parent.parent.parent
            output_dir = project_root / 'output' / audio_path.stem
        output_dir.mkdir(parents=True, exist_ok=True)
        
        base_name = audio_path.stem
        transcript_path = output_dir / f"{base_name}.md"
        report_path = output_dir / f"{base_name}.report.md"
        audio_copy_path = output_dir / audio_path.name
        
        logger.info(f"Начинаю обработку аудио: {audio_path}")
        start_time = datetime.now()
        
        try:
            # Копируем исходный аудиофайл в output директорию (если он не там уже)
            if audio_path.resolve() != audio_copy_path.resolve():
                logger.info(f"Копирование аудиофайла в {audio_copy_path}")
                shutil.copy2(audio_path, audio_copy_path)
                logger.info(f"Аудиофайл скопирован: {audio_copy_path}")
            else:
                logger.info(f"Аудиофайл уже находится в целевой директории: {audio_copy_path}")
            
            # Шаг 1: Транскрипция
            logger.info("Шаг 1: Транскрипция аудио...")
            transcript_result = self.transcriber.transcribe_file(audio_path, 'md')
            
            # Сохраняем транскрипцию
            with open(transcript_path, 'w', encoding='utf-8') as f:
                f.write(transcript_result)
            
            logger.info(f"Транскрипция сохранена: {transcript_path}")
            
            # Шаг 2: Генерация структурированного отчета
            logger.info("Шаг 2: Генерация структурированного отчета...")
            
            # Инициализируем суммаризатор
            if self.summarizer is None:
                config_path = Path(self.config_path) if self.config_path else None
                self.summarizer = OllamaSummarizer(self.ollama_model, self.ollama_url, config_path)
            
            # Генерируем отчет
            report_start_time = datetime.now()
            report_data = self.summarizer.generate_structured_report(transcript_result)
            report_end_time = datetime.now()
            report_generation_time = (report_end_time - report_start_time).total_seconds()
            
            # Сохраняем отчет
            self.summarizer.save_structured_report(report_data, report_path)
            
            # Формируем результат
            end_time = datetime.now()
            processing_time = (end_time - start_time).total_seconds()
            
            result = {
                'audio_file': str(audio_path),
                'audio_copy': str(audio_copy_path),
                'transcript_file': str(transcript_path),
                'report_file': str(report_path),
                'processing_time_seconds': round(processing_time, 2),
                'whisper_model': self.whisper_model,
                'transcription_engine': self.transcription_engine if ENHANCED_TRANSCRIBER_AVAILABLE else 'whisper_cpp',
                'ollama_model': self.ollama_model,
                'started_at': start_time.isoformat(),
                'completed_at': end_time.isoformat(),
                'transcript_length': len(transcript_result),
                'report_generation_time': round(report_generation_time, 2),
                'chunks_count': report_data.get('chunks_count', 0)
            }
            
            logger.info(f"Обработка завершена за {processing_time:.2f} сек")
            return result
            
        except Exception as e:
            logger.error(f"Ошибка обработки аудио: {e}")
            raise
    
    def batch_process(self, audio_files: list, output_dir: Path = None) -> list:
        """
        Пакетная обработка нескольких аудиофайлов
        """
        results = []
        
        for audio_file in audio_files:
            try:
                result = self.process_audio_file(Path(audio_file), output_dir)
                results.append(result)
                logger.info(f"✅ Обработан: {audio_file}")
            except Exception as e:
                logger.error(f"❌ Ошибка обработки {audio_file}: {e}")
                results.append({
                    'audio_file': str(audio_file),
                    'error': str(e),
                    'status': 'failed'
                })
        
        return results

def main():
    """Главная функция"""
    parser = argparse.ArgumentParser(description='Полная обработка аудио: транскрипция + структурированный отчет')
    parser.add_argument('audio_file', nargs='+', help='Путь к аудиофайлу(ам)')
    parser.add_argument('-o', '--output-dir', help='Директория для сохранения результатов (по умолчанию: output/<имя_файла>)')
    parser.add_argument('--whisper-model', default='base', 
                       choices=['tiny', 'base', 'small', 'medium', 'large', 'large-v3'],
                       help='Whisper модель для транскрипции')
    parser.add_argument('--transcription-engine', 
                       choices=['whisper_cpp', 'whisper_openai', 'vosk', 'openai_api'],
                       default='whisper_openai',
                       help='Движок транскрипции (по умолчанию: whisper_openai - лучшая точность)')
    parser.add_argument('--openai-api-key', 
                       help='OpenAI API ключ (для openai_api движка)')
    parser.add_argument('--no-postprocessing', action='store_true',
                       help='Отключить постобработку транскрипции')
    parser.add_argument('--ollama-model', default='mistral', 
                       help='Ollama модель для отчета')
    parser.add_argument('--ollama-url', default='http://localhost:11434', 
                       help='Ollama API URL')
    parser.add_argument('--config', help='Путь к YAML файлу конфигурации промптов')
    parser.add_argument('--batch', action='store_true', 
                       help='Режим пакетной обработки')
    
    args = parser.parse_args()
    
    # Директория для вывода
    output_dir = None
    if args.output_dir:
        output_dir = Path(args.output_dir)
        output_dir.mkdir(exist_ok=True)
    
    try:
        # Инициализация процессора
        processor = AudioProcessor(
            whisper_model=args.whisper_model,
            ollama_model=args.ollama_model,
            ollama_url=args.ollama_url,
            config_path=args.config,
            transcription_engine=args.transcription_engine,
            openai_api_key=args.openai_api_key,
            use_postprocessing=not args.no_postprocessing
        )
        
        # Обработка
        if args.batch or len(args.audio_file) > 1:
            # Пакетная обработка
            logger.info(f"Пакетная обработка {len(args.audio_file)} файлов...")
            results = processor.batch_process(args.audio_file, output_dir)
            
            # Вывод статистики
            successful = sum(1 for r in results if 'error' not in r)
            failed = len(results) - successful
            
            print(f"\n📊 Результаты пакетной обработки:")
            print(f"✅ Успешно: {successful}")
            print(f"❌ Ошибок: {failed}")
            
            if failed > 0:
                print(f"\n❌ Ошибки:")
                for result in results:
                    if 'error' in result:
                        print(f"  - {result['audio_file']}: {result['error']}")
            
        else:
            # Обработка одного файла
            result = processor.process_audio_file(Path(args.audio_file[0]), output_dir)
            
            # Вывод информации
            print(f"✅ Обработка завершена!")
            print(f"🎵 Аудиофайл: {result['audio_copy']}")
            print(f"📁 Транскрипция: {result['transcript_file']}")
            print(f"📄 Отчет: {result['report_file']}")
            print(f"⏱️ Общее время: {result['processing_time_seconds']} сек")
            print(f"🎯 Модель транскрипции: {result.get('transcription_engine', result.get('whisper_model', 'unknown'))}")
            print(f"🤖 Ollama: {result['ollama_model']}")
            print(f"📝 Длина транскрипции: {result['transcript_length']} символов")
        
    except Exception as e:
        logger.error(f"Ошибка: {e}")
        sys.exit(1)

if __name__ == "__main__":
    main()
