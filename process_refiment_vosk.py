#!/usr/bin/env python3
"""
Скрипт для транскрипции и создания summary с использованием Vosk
"""

import sys
import os
from pathlib import Path

# Добавляем путь к модулям
project_root = Path(__file__).parent
python_dir = project_root / 'python'
sys.path.insert(0, str(python_dir / 'src'))

from audio_processor import AudioProcessor

def check_vosk_setup():
    """Проверка установки Vosk и модели"""
    try:
        import vosk
        print("✅ Vosk библиотека установлена")
    except ImportError:
        print("❌ Vosk не установлен")
        print("Установите: pip install vosk")
        print("Или запустите: ./setup_vosk.sh")
        return False
    
    # Проверка модели
    model_path = os.getenv('VOSK_MODEL_PATH')
    if not model_path:
        # Проверяем стандартные пути
        home = Path.home()
        possible_paths = [
            home / 'vosk-models' / 'vosk-model-ru-0.42',
            home / 'vosk-models' / 'vosk-model-small-ru-0.22',
            Path('/usr/share/vosk-models/vosk-model-ru-0.42'),
            Path('/usr/share/vosk-models/vosk-model-small-ru-0.22'),
        ]
        
        for path in possible_paths:
            if path.exists():
                model_path = str(path)
                os.environ['VOSK_MODEL_PATH'] = model_path
                print(f"✅ Модель найдена: {model_path}")
                return True
        
        print("❌ Модель Vosk не найдена")
        print("Скачайте русскую модель:")
        print("  wget https://alphacephei.com/vosk/models/vosk-model-small-ru-0.22.zip")
        print("  unzip vosk-model-small-ru-0.22.zip -d ~/vosk-models/")
        print("Или запустите: ./setup_vosk.sh")
        return False
    else:
        if Path(model_path).exists():
            print(f"✅ Модель найдена: {model_path}")
            return True
        else:
            print(f"❌ Модель не найдена по пути: {model_path}")
            return False

def main():
    """Главная функция"""
    print("🎤 Транскрипция с использованием Vosk")
    print("=" * 50)
    print()
    
    # Проверка Vosk
    if not check_vosk_setup():
        sys.exit(1)
    
    print()
    
    # Пути
    audio_file = project_root / 'output' / 'refiment_mixed_stereo' / 'refiment_mixed_stereo.wav'
    output_dir = project_root / 'output' / 'refiment_mixed_stereo'
    config_path = project_root / 'config' / 'enhanced_summary_config.yaml'
    
    # Проверка существования файла
    if not audio_file.exists():
        print(f"❌ Ошибка: Файл не найден: {audio_file}")
        print("Проверьте путь к файлу")
        sys.exit(1)
    
    print(f"📁 Аудиофайл: {audio_file.name}")
    print()
    
    # Параметры для Vosk
    transcription_engine = 'vosk'
    whisper_model = 'base'  # не используется для Vosk
    ollama_model = 'llama3.2:3b'  # модель Ollama для генерации summary
    ollama_url = 'http://localhost:11434'
    
    print("⚙️  Параметры:")
    print(f"  Движок транскрипции: {transcription_engine}")
    print(f"  Модель Ollama: {ollama_model}")
    print(f"  Ollama URL: {ollama_url}")
    print()
    
    try:
        # Инициализация процессора
        print("🔧 Инициализация Vosk транскрибера...")
        processor = AudioProcessor(
            whisper_model=whisper_model,
            ollama_model=ollama_model,
            ollama_url=ollama_url,
            config_path=str(config_path) if config_path.exists() else None,
            transcription_engine=transcription_engine,
            use_postprocessing=True
        )
        
        print("✅ Транскрибер готов")
        print()
        
        # Обработка
        print("🚀 Начало обработки...")
        print()
        
        result = processor.process_audio_file(audio_file, output_dir)
        
        # Вывод результатов
        print()
        print("=" * 50)
        print("✅ Обработка завершена!")
        print("=" * 50)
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
