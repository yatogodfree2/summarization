#!/usr/bin/env python3
"""
Скрипт для транскрипции и создания summary для refiment_mixed_stereo.wav
"""

import sys
from pathlib import Path

# Добавляем путь к модулям
project_root = Path(__file__).parent
python_dir = project_root / 'python'
sys.path.insert(0, str(python_dir / 'src'))

from audio_processor import AudioProcessor

def main():
    """Главная функция"""
    # Пути
    audio_file = project_root / 'output' / 'refiment_mixed_stereo' / 'refiment_mixed_stereo.wav'
    output_dir = project_root / 'output' / 'refiment_mixed_stereo'
    config_path = project_root / 'config' / 'enhanced_summary_config.yaml'
    
    # Проверка существования файла
    if not audio_file.exists():
        print(f"❌ Ошибка: Файл не найден: {audio_file}")
        print("Проверьте путь к файлу")
        sys.exit(1)
    
    print(f"🎤 Обработка аудио: {audio_file.name}")
    print()
    
    # Параметры (можно изменить)
    transcription_engine = 'vosk'  # или 'whisper_openai', 'whisper_cpp', 'openai_api'
    whisper_model = 'base'  # не используется для Vosk, но нужно для других движков
    ollama_model = 'llama3.2:3b'  # модель Ollama для генерации summary
    ollama_url = 'http://localhost:11434'
    
    print("⚙️  Параметры:")
    print(f"  Движок транскрипции: {transcription_engine}")
    print(f"  Модель Whisper: {whisper_model}")
    print(f"  Модель Ollama: {ollama_model}")
    print(f"  Ollama URL: {ollama_url}")
    print()
    
    try:
        # Инициализация процессора
        processor = AudioProcessor(
            whisper_model=whisper_model,
            ollama_model=ollama_model,
            ollama_url=ollama_url,
            config_path=str(config_path) if config_path.exists() else None,
            transcription_engine=transcription_engine,
            use_postprocessing=True
        )
        
        # Обработка
        print("🚀 Начало обработки...")
        print()
        
        result = processor.process_audio_file(audio_file, output_dir)
        
        # Вывод результатов
        print()
        print("✅ Обработка завершена!")
        print()
        print("📁 Результаты:")
        print(f"  📝 Транскрипция: {result['transcript_file']}")
        print(f"  📄 Отчет: {result['report_file']}")
        print(f"  🎵 Аудио: {result['audio_copy']}")
        print(f"  ⏱️  Время обработки: {result['processing_time_seconds']} сек")
        print()
        
    except Exception as e:
        print(f"❌ Ошибка: {e}")
        import traceback
        traceback.print_exc()
        sys.exit(1)

if __name__ == "__main__":
    main()
